/* consumer/trace.h - S0 trace mode of the runner (plan 11-06, DBG-01; format superfriendo-trace-v0, docs/runner.md "Trace mode").
 *
 * Included once by replay.c (static functions, no translation unit of its own, so the four-file runner source lists
 * stay as they are). Trace mode is trace-only: it never also runs the normal output path. It keeps the normal chunk and
 * input-queue grid (replay_grid.h) and loops superfriendo_advance(1) inside each chunk; a step is one call, NOT an instruction.
 * Inside a chunk the loop stops when the clock reaches the chunk target or the frame count changes (the normal run's single
 * call returns early at a frame boundary, so its next chunk starts there). State is compared only at chunk ends: the
 * state_sha256 column is the SHA-256 of the domain `superfriendo-state-v0` plus NUL and the snapshot payload slice (offset 64,
 * 528408 bytes), the same figure a --snapshot-at file at that chunk gives. */
#ifndef SUPERFRIENDO_TRACE_H
#define SUPERFRIENDO_TRACE_H

#define TRACE_DEFAULT_CAP 100000u
#define TRACE_HARD_CAP 1000000u
#define TRACE_RING_RECORDS 32u /* SUPERFRIENDO_TRACE_RECORDS of the core: the retained window */
#define TRACE_PAYLOAD_OFFSET 64u
#define TRACE_PAYLOAD_BYTES 528408u
#define TRACE_FORMAT_LINE "superfriendo-trace-v0"

static const uint8_t DOMAIN_STATE[] = "superfriendo-state-v0";

/* Test-only: advance this many units per step instead of 1 (0 = off). It exists so that a step with more than 32 bus
 * records (a DMA burst) can be produced and the ovf marker checked end to end; the shipped step is always one unit. */
static uint64_t g_trace_step_units = 0u;

typedef struct trace_options {
  const char *path;
  uint64_t cap;
  uint64_t hash_every;
} trace_options;

static int trace_exists(const char *path) {
  FILE *fp = fopen(path, "rb");
  if (fp == NULL) return 0;
  fclose(fp);
  return 1;
}

/* The state hash of the machine at a chunk end: domain, then the payload slice of the snapshot. */
static int trace_state_hash(const superfriendo_machine *m, uint8_t *buf, char hex[65]) {
  uint32_t needed = 0u;
  sha256_ctx c;
  superfriendo_status st = superfriendo_snapshot(m, buf, SUPERFRIENDO_S0_SNAPSHOT_BYTES, &needed);
  if (st != SUPERFRIENDO_OK || needed != SUPERFRIENDO_S0_SNAPSHOT_BYTES) {
    printf("FAIL-REASON: trace.state-hash snapshot status=%s needed=%u\n", superfriendo_status_name(st), (unsigned)needed);
    return 0;
  }
  digest_begin(&c, DOMAIN_STATE, sizeof DOMAIN_STATE);
  sha256_update(&c, buf + TRACE_PAYLOAD_OFFSET, TRACE_PAYLOAD_BYTES);
  digest_finish_hex(&c, hex);
  return 1;
}

/* Write the trace of one S0 run. Returns 0 on success, 2 on a refusal (REFUSED: ID printed), 1 on failure. */
static int trace_run(const rec_recording *rec, const uint8_t *content, uint32_t content_size,
                     const trace_options *opt, const char *content_hash, const char *recording_hash) {
  counting cnt = {0u, 0u, 0u, -1};
  superfriendo_allocator alloc;
  superfriendo_machine *m = NULL;
  const char *refusal = NULL;
  superfriendo_status st;
  superfriendo_progress p;
  FILE *fp;
  char stage[PATH_MAX + 8];
  uint8_t *snap = NULL;
  uint64_t step = 0u;
  uint64_t chunks = 0u;
  uint64_t ovf_steps = 0u;
  uint64_t next_event = 0u;
  int rc = 1;
  int ok = 1;

  if (strlen(opt->path) + 7u >= sizeof stage) {
    printf("REFUSED: trace.destination\n");
    return 2;
  }
  if (trace_exists(opt->path)) {
    printf("REFUSED: trace.destination\n");
    return 2;
  }
  strcpy(stage, opt->path);
  strcat(stage, ".stage");
  memset(&p, 0, sizeof p);
  cnt.fill = g_alloc_fill;
  alloc.ctx = &cnt;
  alloc.alloc = count_alloc;
  alloc.free = count_free;
  st = superfriendo_create(rec->profile, &alloc, &m, &refusal);
  if (st != SUPERFRIENDO_OK) return facade_fail("create", st);
  st = superfriendo_load(m, content, content_size, rec->seed, &refusal);
  if (st != SUPERFRIENDO_OK) {
    printf("content refused: %s\n", refusal != NULL ? refusal : "?");
    (void)superfriendo_destroy(&m);
    return facade_fail("load", st);
  }
  snap = (uint8_t *)malloc(SUPERFRIENDO_S0_SNAPSHOT_BYTES);
  fp = fopen(stage, "wb");
  if (snap == NULL || fp == NULL) {
    printf("FAIL-REASON: trace.write could not open the stage file\n");
    if (fp != NULL) {
      fclose(fp);
      (void)remove(stage);
    }
    free(snap);
    (void)superfriendo_destroy(&m);
    return 1;
  }
  fprintf(fp, TRACE_FORMAT_LINE "\n");
  fprintf(fp,
          "content_sha256=%s\trecording_sha256=%s\tprofile=%s\tchunk=%u\tlookahead=%u\tcap=%" PRIu64
          "\thash_every=%" PRIu64 "\n",
          content_hash, recording_hash, rec->profile, (unsigned)S0_ADVANCE_CHUNK, (unsigned)S0_INPUT_LOOKAHEAD, opt->cap,
          opt->hash_every);
  fprintf(fp, "step\tclock\tkind\tticks\tevents\tframes\trecords\tovf\tchunk\tstate_sha256\trec\n");

  while (ok != 0 && p.ticks < rec->end) {
    uint64_t current = p.ticks;
    uint64_t remaining = rec->end - current;
    uint64_t units = remaining < (uint64_t)S0_ADVANCE_CHUNK ? remaining : (uint64_t)S0_ADVANCE_CHUNK;
    uint64_t target = current + units;
    uint64_t queue_until = target + (uint64_t)S0_INPUT_LOOKAHEAD;
    uint64_t chunk_frames = p.frames;
    int chunk_end = 0;
    while (next_event < rec->event_count && rec->events[next_event].at <= queue_until) {
      if (rec->events[next_event].at < current) {
        printf("FAIL-REASON: s0.recording-late-input at=%" PRIu64 " current=%" PRIu64 "\n", rec->events[next_event].at,
               current);
        ok = 0;
        break;
      }
      st = superfriendo_set_input(m, rec->events[next_event].port, rec->events[next_event].state, rec->events[next_event].at);
      if (st != SUPERFRIENDO_OK) {
        (void)facade_fail("set_input", st);
        ok = 0;
        break;
      }
      next_event += 1u;
    }
    while (ok != 0 && chunk_end == 0) {
      uint64_t clock0 = p.ticks;
      uint64_t c0 = 0u;
      uint64_t d0 = 0u;
      uint64_t c1 = 0u;
      uint64_t d1 = 0u;
      uint64_t r;
      uint64_t d;
      uint64_t first;
      uint64_t k;
      uint64_t step_units = 1u;
      const char *kind;
      char label[24];
      char hash[65];
      if (step >= opt->cap) {
        printf("REFUSED: trace.cap\n");
        rc = 2;
        ok = 0;
        break;
      }
      if (g_trace_step_units > 1u) {
        uint64_t left = target > clock0 ? target - clock0 : 1u;
        step_units = g_trace_step_units < left ? g_trace_step_units : left;
      }
      if (superfriendo_trace_count(m, &c0, &d0) != SUPERFRIENDO_OK) {
        printf("FAIL-REASON: trace.counters\n");
        ok = 0;
        break;
      }
      st = superfriendo_advance(m, step_units, &p);
      if (st != SUPERFRIENDO_OK) {
        (void)facade_fail("advance", st);
        ok = 0;
        break;
      }
      if (superfriendo_trace_count(m, &c1, &d1) != SUPERFRIENDO_OK || c1 < c0 || d1 < d0) {
        printf("FAIL-REASON: trace.counters\n");
        ok = 0;
        break;
      }
      if (p.ticks <= clock0 || p.ticks - clock0 != p.time_consumed || p.frames < chunk_frames ||
          p.frames - chunk_frames > 1u || p.ticks > target + (uint64_t)S0_INPUT_LOOKAHEAD) {
        printf("FAIL-REASON: trace.progress-contract clock=%" PRIu64 " ticks=%" PRIu64 " frames=%" PRIu64 "\n", clock0,
               p.ticks, p.frames);
        ok = 0;
        break;
      }
      r = c1 - c0;
      d = d1 - d0;
      if (r == 0u) kind = "idle";
      else if (d == 0u) kind = "cpu";
      else if (r == 2u * d) kind = "dma";
      else kind = "mixed";
      chunk_end = p.ticks >= target || p.frames != chunk_frames;
      strcpy(label, "-");
      strcpy(hash, "-");
      if (chunk_end != 0) {
        chunks += 1u;
        snprintf(label, sizeof label, "%" PRIu64, chunks);
        if (opt->hash_every != 0u && chunks % opt->hash_every == 0u && !trace_state_hash(m, snap, hash)) {
          ok = 0;
          break;
        }
      }
      if (r > (uint64_t)TRACE_RING_RECORDS) ovf_steps += 1u;
      fprintf(fp, "%" PRIu64 "\t%" PRIu64 "\t%s\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%u\t%s\t%s\t", step,
              clock0, kind, p.ticks, p.events_applied, p.frames, r, r > (uint64_t)TRACE_RING_RECORDS ? 1u : 0u, label,
              hash);
      if (r == 0u) {
        fputc('-', fp);
      } else {
        first = r > (uint64_t)TRACE_RING_RECORDS ? c1 - (uint64_t)TRACE_RING_RECORDS : c0;
        for (k = first; k < c1; k++) {
          superfriendo_trace_record tr;
          if (superfriendo_trace_read(m, k, &tr) != SUPERFRIENDO_OK) {
            printf("FAIL-REASON: trace.read ordinal=%" PRIu64 "\n", k);
            ok = 0;
            break;
          }
          fprintf(fp, "%s%" PRIx64 ":%08" PRIx32 ":%08" PRIx32 ":%" PRIx32 ":%" PRIx32, k == first ? "" : ",",
                  tr.t_start, tr.w0, tr.w1, tr.cost, tr.stall);
        }
      }
      fputc('\n', fp);
      step += 1u;
    }
  }
  if (ok != 0) {
    fprintf(fp, "end\tsteps=%" PRIu64 "\tchunks=%" PRIu64 "\tovf_steps=%" PRIu64 "\tticks=%" PRIu64 "\n", step, chunks,
            ovf_steps, p.ticks);
    if (fflush(fp) != 0 || ferror(fp) != 0) ok = 0;
  }
  if (fclose(fp) != 0) ok = 0;
  if (ok != 0) {
    if (rename(stage, opt->path) != 0) {
      printf("FAIL-REASON: trace.write could not rename the stage file\n");
      ok = 0;
    } else {
      rc = 0;
    }
  } else if (rc == 1 && trace_exists(stage) == 0) {
    printf("FAIL-REASON: trace.write the stage file is gone\n");
  }
  if (rc != 0) (void)remove(stage);
  free(snap);
  (void)superfriendo_destroy(&m);
  if (rc == 0) {
    printf("trace.steps=%" PRIu64 "\n", step);
    printf("trace.chunks=%" PRIu64 "\n", chunks);
    printf("trace.ovf_steps=%" PRIu64 "\n", ovf_steps);
    printf("trace.ticks=%" PRIu64 "\n", p.ticks);
  }
  return rc;
}

#endif /* SUPERFRIENDO_TRACE_H */
