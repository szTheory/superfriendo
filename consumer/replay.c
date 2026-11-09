/*
 * xkq-replay - replays an input recording through the installed xkq facade (plan 01-05, RUN-02).
 *
 *   xkq-replay --content PATH --recording PATH [--profile ID] [--expect-refusal ID]
 *
 * The recording is parsed HERE (consumer/recording.c); the core only receives (port, state, at).
 * Each replay is create -> load(seed from the recording) -> run -> destroy with no carried state.
 * Drive loop: for T = 0, 4, 8, ... below end, queue every event with at below T+units that is not
 * queued yet, advance(units = min(4, end - T)), then read progress, video (size query, then copy;
 * only when the advance completed a frame) and audio (size query, then copy).
 *
 * Exit: 0 pass; 1 a facade call failed or an assertion failed (FAIL-REASON: TOKEN);
 *       2 a refusal (REFUSED: ID, no run started) or usage; 3 internal.
 * With --expect-refusal ID the program exits 0 only if the run is refused with exactly ID.
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recording.h"
#include "xkq/xkq.h"

#ifndef XKQ_BUILD_ID
#error "XKQ_BUILD_ID must be defined (consumer/CMakeLists.txt requires it non-empty)"
#endif

#define STEP_UNITS 4u
#define CONTENT_MAX 4096u

/* ---- counting allocator: the leak oracle (LeakSanitizer is unavailable on macOS) ---- */

typedef struct counting {
  uint64_t allocs;
  uint64_t frees;
  uint64_t live_bytes;
} counting;

static void *count_alloc(void *ctx, uint32_t bytes) {
  counting *c = (counting *)ctx;
  void *p = malloc(bytes);
  if (p != NULL) {
    c->allocs += 1u;
    c->live_bytes += bytes;
  }
  return p;
}

static void count_free(void *ctx, void *ptr, uint32_t bytes) {
  counting *c = (counting *)ctx;
  if (ptr != NULL) {
    c->frees += 1u;
    c->live_bytes -= bytes;
  }
  free(ptr);
}

static rec_recording g_rec; /* about 64 KiB; static to keep it off the stack */

/* Read a whole file into a bounded heap buffer. Returns NULL if unreadable or larger than `cap`. */
static uint8_t *read_file(const char *path, size_t cap, size_t *size) {
  FILE *fp = fopen(path, "rb");
  uint8_t *buf;
  size_t n;
  if (fp == NULL) return NULL;
  buf = (uint8_t *)malloc(cap + 1u);
  if (buf == NULL) {
    fclose(fp);
    return NULL;
  }
  n = fread(buf, 1u, cap + 1u, fp);
  fclose(fp);
  if (n > cap) {
    free(buf);
    return NULL;
  }
  *size = n;
  return buf;
}

static int facade_fail(const char *what, xkq_status st) {
  printf("FAIL-REASON: facade.%s %s\n", xkq_status_name(st), what);
  return 1;
}

static int refuse(const char *id, const char *expect) {
  printf("REFUSED: %s\n", id);
  if (expect != NULL) {
    if (strcmp(expect, id) == 0) return 0;
    printf("FAIL-REASON: refusal.mismatch expected %s\n", expect);
    return 1;
  }
  return 2;
}

static int usage(void) {
  fprintf(stderr, "usage: xkq-replay --content PATH --recording PATH [--profile ID] [--expect-refusal ID]\n");
  return 2;
}

static int run(const rec_recording *rec, const uint8_t *content, uint32_t content_size) {
  counting cnt = {0u, 0u, 0u};
  xkq_allocator alloc;
  xkq_machine *m = NULL;
  const char *refusal = NULL;
  xkq_status st;
  xkq_progress p;
  uint64_t t;
  uint32_t next_event = 0u;
  uint64_t video_frames = 0u;
  uint64_t audio_chunks = 0u;
  uint64_t audio_samples = 0u;
  uint64_t prev_frames = 0u;

  memset(&p, 0, sizeof p);
  alloc.ctx = &cnt;
  alloc.alloc = count_alloc;
  alloc.free = count_free;

  st = xkq_create(rec->profile, &alloc, &m, &refusal);
  if (st != XKQ_OK) {
    if (st == XKQ_UNSUPPORTED) return facade_fail("create refused", st);
    return facade_fail("create", st);
  }
  st = xkq_load(m, content, content_size, rec->seed, &refusal);
  if (st != XKQ_OK) {
    printf("content refused: %s\n", refusal != NULL ? refusal : "?");
    (void)xkq_destroy(&m);
    return facade_fail("load", st);
  }

  for (t = 0u; t < rec->end; t += STEP_UNITS) {
    uint64_t units = rec->end - t < STEP_UNITS ? rec->end - t : STEP_UNITS;
    xkq_video_desc vd;
    xkq_audio_desc ad;
    uint32_t needed = 0u;
    uint8_t *buf;

    while (next_event < rec->event_count && rec->events[next_event].at < t + units) {
      st = xkq_set_input(m, rec->events[next_event].port, rec->events[next_event].state,
                         rec->events[next_event].at);
      if (st != XKQ_OK) {
        (void)xkq_destroy(&m);
        return facade_fail("set_input", st);
      }
      next_event += 1u;
    }
    st = xkq_advance(m, units, &p);
    if (st != XKQ_OK) {
      (void)xkq_destroy(&m);
      return facade_fail("advance", st);
    }

    if (p.frames != prev_frames) { /* the last advance completed a frame, so a video read is valid */
      st = xkq_read_video(m, &vd, NULL, 0u, &needed);
      if (st != XKQ_OK) {
        (void)xkq_destroy(&m);
        return facade_fail("read_video size", st);
      }
      buf = (uint8_t *)malloc(needed > 0u ? needed : 1u);
      if (buf == NULL) {
        (void)xkq_destroy(&m);
        printf("FAIL-REASON: consumer.oom\n");
        return 1;
      }
      st = xkq_read_video(m, &vd, buf, needed, &needed);
      free(buf);
      if (st != XKQ_OK) {
        (void)xkq_destroy(&m);
        return facade_fail("read_video copy", st);
      }
      video_frames += 1u;
      prev_frames = p.frames;
    }

    st = xkq_read_audio(m, &ad, NULL, 0u, &needed);
    if (st != XKQ_OK) {
      (void)xkq_destroy(&m);
      return facade_fail("read_audio size", st);
    }
    buf = (uint8_t *)malloc(needed > 0u ? needed : 1u);
    if (buf == NULL) {
      (void)xkq_destroy(&m);
      printf("FAIL-REASON: consumer.oom\n");
      return 1;
    }
    st = xkq_read_audio(m, &ad, buf, needed, &needed);
    free(buf);
    if (st != XKQ_OK) {
      (void)xkq_destroy(&m);
      return facade_fail("read_audio copy", st);
    }
    audio_chunks += 1u;
    audio_samples += ad.samples;
  }

  st = xkq_destroy(&m);
  if (st != XKQ_OK || m != NULL) return facade_fail("destroy", st);
  if (cnt.live_bytes != 0u || cnt.allocs != cnt.frees) {
    printf("FAIL-REASON: facade.leak live_bytes=%" PRIu64 "\n", cnt.live_bytes);
    return 1;
  }

  printf("build_id=%s\n", XKQ_BUILD_ID);
  printf("progress.ticks=%" PRIu64 "\n", p.ticks);
  printf("progress.frames=%" PRIu64 "\n", p.frames);
  printf("progress.events_applied=%" PRIu64 "\n", p.events_applied);
  printf("progress.latch_xor=%016" PRIx64 "\n", p.latch_xor);
  printf("progress.scratch_lo=%016" PRIx64 "\n", p.scratch_lo);
  printf("progress.scratch_hi=%016" PRIx64 "\n", p.scratch_hi);
  printf("progress.audio_samples_total=%" PRIu64 "\n", p.audio_samples_total);
  printf("progress.time_consumed=%" PRIu64 "\n", p.time_consumed);
  printf("video.frames=%" PRIu64 "\n", video_frames);
  printf("audio.chunks=%" PRIu64 "\n", audio_chunks);
  printf("audio.samples_total=%" PRIu64 "\n", audio_samples);
  return 0;
}

int main(int argc, char **argv) {
  const char *content_path = NULL;
  const char *rec_path = NULL;
  const char *profile = "diag-l0";
  const char *expect = NULL;
  uint8_t *rec_bytes;
  uint8_t *content;
  size_t rec_len = 0u;
  size_t content_len = 0u;
  const char *err;
  int i;
  int rc;

  for (i = 1; i < argc; i += 2) {
    if (i + 1 >= argc) return usage();
    if (strcmp(argv[i], "--content") == 0) {
      content_path = argv[i + 1];
    } else if (strcmp(argv[i], "--recording") == 0) {
      rec_path = argv[i + 1];
    } else if (strcmp(argv[i], "--profile") == 0) {
      profile = argv[i + 1];
    } else if (strcmp(argv[i], "--expect-refusal") == 0) {
      expect = argv[i + 1];
    } else {
      return usage();
    }
  }
  if (content_path == NULL || rec_path == NULL) return usage();

  rec_bytes = read_file(rec_path, REC_MAX_FILE, &rec_len);
  if (rec_bytes == NULL) {
    /* an unreadable file is usage; one over the size cap is the limit refusal */
    FILE *fp = fopen(rec_path, "rb");
    if (fp == NULL) {
      fprintf(stderr, "cannot read recording: %s\n", rec_path);
      return 2;
    }
    fclose(fp);
    return refuse("recording.limit", expect);
  }
  err = rec_parse(rec_bytes, rec_len, &g_rec);
  free(rec_bytes);
  if (err != NULL) return refuse(err, expect);
  if (strcmp(g_rec.profile, profile) != 0 || strcmp(g_rec.time_unit, "tick") != 0) {
    return refuse("recording.profile", expect); /* another profile, or a unit diag-l0 does not use */
  }

  content = read_file(content_path, CONTENT_MAX, &content_len);
  if (content == NULL) {
    fprintf(stderr, "cannot read content (or larger than %u bytes): %s\n", (unsigned)CONTENT_MAX, content_path);
    return 2;
  }
  err = rec_check_content(&g_rec, content, content_len);
  if (err != NULL) {
    free(content);
    return refuse(err, expect);
  }

  rc = run(&g_rec, content, (uint32_t)content_len);
  free(content);
  if (expect != NULL && rc == 0) {
    printf("FAIL-REASON: refusal.none expected %s but the run completed\n", expect);
    return 1;
  }
  return rc;
}
