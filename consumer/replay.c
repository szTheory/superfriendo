/*
 * xkq-replay - replays an input recording through the installed xkq facade (plan 01-05, RUN-02).
 *
 *   xkq-replay --content PATH --recording PATH [--profile ID] [--expect-refusal ID] [--vectors PATH]
 *              [--expect PATH] [--alloc-fill HEX]
 *   xkq-replay [--vectors PATH] --sha256-selftest-only
 *
 * At startup the SHA-256 helper is proven against the vectors file (default: sha256.vectors next
 * to this executable, copied there by CMake); a mismatch is `FAIL-REASON: sha256.vector`, exit 1.
 * With --expect PATH the hand-derived assertions in that file (consumer/expect.h) judge the run
 * FIRST: `ASSERT-OK ID` / `ASSERT-FAIL ID` lines, then, if any failed, `FAIL-REASON: l0.assertions`
 * or `s0.assertions` and exit 1 before any digest is printed. A malformed expectation file is
 * `REFUSED: expect.syntax` (exit 2, no run). S0 requires a guest.report.verdict expectation.
 * After the counts and assertions the run prints three SEPARATE digests, computed here and never in the core
 * (D-19): progress, video, audio. Each is SHA-256 over the registry domain string including its
 * trailing NUL, then every item in order: the descriptor serialized field by field little-endian,
 * then the payload bytes (progress: the 8 u64 fields after each advance; video: one item per
 * frame read; audio: one item per advance). They are repeatability observations only.
 *
 * --alloc-fill HEX (two hex digits) makes the counting allocator fill every fresh allocation with that
 * byte before returning it (plan 01-07, D-37b allocator-poison differential). Run lines printed before
 * the progress lines: seed=HEX16 and seed_source=recording; L0 keeps its original power-on label,
 * while S0 prints the candidate power-on/model, IPL, silent-audio and APU-port assumptions.
 *
 * The recording is parsed HERE (consumer/recording.c); the core only receives (port, state, at).
 * Each replay is create -> load(seed from the recording) -> run -> destroy with no carried state.
 * L0 keeps its four-tick loop. S0 advances at most one candidate scanline at a time based on the
 * returned absolute master-clock progress, queues events through the next target plus one bounded
 * instruction quantum before advancing, then reads progress, video and audio independently.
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

#include "expect.h"
#include "recording.h"
#include "sha256.h"
#include "xkq/xkq.h"

#ifndef XKQ_BUILD_ID
#error "XKQ_BUILD_ID must be defined (consumer/CMakeLists.txt requires it non-empty)"
#endif

#define STEP_UNITS 4u
#define S0_ADVANCE_CHUNK 1364u /* one candidate scanline, so one call cannot complete multiple fields */
#define S0_INPUT_LOOKAHEAD 256u /* bounded one-instruction horizon; see docs/decisions/phase3-timing.md */
#define CONTENT_MAX_L0 4096u

/* ---- counting allocator: the leak oracle (LeakSanitizer is unavailable on macOS) ---- */

typedef struct counting {
  uint64_t allocs;
  uint64_t frees;
  uint64_t live_bytes;
  int fill; /* -1: leave allocations as malloc returns them, else the byte to fill them with */
} counting;

static void *count_alloc(void *ctx, uint32_t bytes) {
  counting *c = (counting *)ctx;
  void *p = malloc(bytes);
  if (p != NULL) {
    c->allocs += 1u;
    c->live_bytes += bytes;
    if (c->fill >= 0) memset(p, c->fill, bytes);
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

/* Domain-separation prefixes of docs/identifiers.tsv (digest_domain_*), trailing NUL included. */
static const uint8_t DOMAIN_PROGRESS[] = "xkq-progress-v0";
static const uint8_t DOMAIN_VIDEO[] = "xkq-video-v0";
static const uint8_t DOMAIN_AUDIO[] = "xkq-audio-v0";

static void digest_begin(sha256_ctx *c, const uint8_t *domain, size_t len_with_nul) {
  sha256_init(c);
  sha256_update(c, domain, len_with_nul); /* sizeof of a string literal array counts the NUL */
}

static void digest_print(const char *name, sha256_ctx *c) {
  uint8_t d[32];
  char hex[65];
  sha256_final(c, d);
  sha256_hex(d, hex);
  printf("digest.%s=%s (repeatability observation)\n", name, hex);
}

static int g_alloc_fill = -1; /* --alloc-fill: -1 means off */
static rec_recording g_rec;   /* about 64 KiB; static to keep it off the stack */
static expect g_exp;        /* assertions and the observations they are judged against */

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

static int refuse(const char *id, const char *want) {
  printf("REFUSED: %s\n", id);
  if (want != NULL) {
    if (strcmp(want, id) == 0) return 0;
    printf("FAIL-REASON: refusal.mismatch expected %s\n", want);
    return 1;
  }
  return 2;
}

static int is_l0_recording(const rec_recording *rec) {
  return strcmp(rec->profile, "diag-l0") == 0 && strcmp(rec->time_unit, "tick") == 0;
}

static int is_s0_recording(const rec_recording *rec) {
  return strcmp(rec->profile, "s0-ntsc-lorom") == 0 && strcmp(rec->time_unit, "master-clock") == 0;
}

enum {
  AUDIO_MUTATION_NONE = 0,
  AUDIO_MUTATION_MISSING = 1,
  AUDIO_MUTATION_TRUNCATED = 2,
  AUDIO_MUTATION_COUNT = 3,
  AUDIO_MUTATION_CHANNELS = 4,
  AUDIO_MUTATION_FORMAT = 5,
  AUDIO_MUTATION_EXTRA = 6,
  AUDIO_MUTATION_MAX_COUNT = 7,
  AUDIO_MUTATION_ZERO_NULL = 8
};

/* Independent host oracle from phase3-timing.md: epoch 0, 4000/2684659 sample frames per master clock. */
#define S0_ORACLE_SAMPLE_NUMERATOR 4000ull
#define S0_ORACLE_SAMPLE_DENOMINATOR 2684659ull

static int s0_audio_oracle_total(uint64_t master_clock, uint64_t *out) {
  uint64_t whole = master_clock / S0_ORACLE_SAMPLE_DENOMINATOR;
  uint64_t fraction = master_clock % S0_ORACLE_SAMPLE_DENOMINATOR;
  uint64_t total;
  uint64_t fractional_samples;
  if (whole > UINT64_MAX / S0_ORACLE_SAMPLE_NUMERATOR) return 0;
  total = whole * S0_ORACLE_SAMPLE_NUMERATOR;
  fractional_samples = (fraction * S0_ORACLE_SAMPLE_NUMERATOR) / S0_ORACLE_SAMPLE_DENOMINATOR;
  if (total > UINT64_MAX - fractional_samples) return 0;
  *out = total + fractional_samples;
  return 1;
}

static const char *s0_audio_chunk_error(const xkq_audio_desc *desc, uint64_t expected_samples,
                                        uint64_t expected_time, const uint8_t *bytes,
                                        uint32_t byte_count, int present) {
  uint64_t expected_bytes;
  uint32_t i;
  if (present == 0) return "s0.audio-missing";
  if ((uint64_t)desc->samples != expected_samples) return "s0.audio-count";
  if (expected_samples > UINT64_MAX / 4u) return "s0.audio-range";
  expected_bytes = expected_samples * 4u;
  if (expected_bytes > UINT32_MAX) return "s0.audio-range";
  if ((uint64_t)byte_count < expected_bytes) return "s0.audio-truncated";
  if ((uint64_t)byte_count > expected_bytes) return "s0.audio-count";
  if (expected_bytes != 0u && bytes == NULL) return "s0.audio-missing";
  if (desc->rate != XKQ_S0_AUDIO_RATE_HZ || desc->channels != 2u ||
      desc->format != XKQ_AUDIO_FORMAT_S16LE_STEREO) return "s0.audio-format";
  if (desc->time_consumed != expected_time) return "s0.audio-time";
  for (i = 0u; i < byte_count; i++) {
    if (bytes[i] != 0u) return "s0.audio-nonsilent";
  }
  return NULL;
}

static int s0_video_unavailable(const xkq_machine *m, const char *stage) {
  xkq_video_desc desc;
  xkq_video_desc before;
  uint32_t needed = 0xDEADBEEFu;
  xkq_status st;
  memset(&desc, 0xA5, sizeof desc);
  before = desc;
  st = xkq_read_video(m, &desc, NULL, 0u, &needed);
  if (st != XKQ_BAD_STATE || needed != 0xDEADBEEFu || memcmp(&desc, &before, sizeof desc) != 0) {
    printf("FAIL-REASON: s0.video-before-frame stage=%s status=%s needed=%u\n", stage,
           xkq_status_name(st), (unsigned)needed);
    return 1;
  }
  return 0;
}

static int s0_read_video_checked(const xkq_machine *m, xkq_video_desc *out_desc, uint8_t **out_buf,
                                 uint32_t *out_needed) {
  xkq_video_desc query_desc;
  xkq_video_desc query_again;
  xkq_video_desc small_desc;
  xkq_video_desc small_before;
  xkq_video_desc copy_desc;
  xkq_video_desc repeat_desc;
  uint8_t *buf;
  uint8_t *repeat;
  uint32_t needed = 0u;
  uint32_t again_needed = 0xDEADBEEFu;
  uint32_t small_needed = 0xDEADBEEFu;
  uint32_t copy_needed = 0u;
  uint32_t repeat_needed = 0u;
  uint32_t i;
  xkq_status st;

  st = xkq_read_video(m, &query_desc, NULL, 0u, &needed);
  if (st != XKQ_OK) return facade_fail("read_video size", st);
  if (query_desc.width != 256u || query_desc.height != 224u || query_desc.stride != 512u ||
      query_desc.format != XKQ_VIDEO_FORMAT_15BIT_LE || query_desc.field != XKQ_VIDEO_FIELD_NONINTERLACED ||
      query_desc.region != XKQ_VIDEO_REGION_NTSC || query_desc.time_consumed == 0u ||
      needed != query_desc.stride * query_desc.height) {
    printf("FAIL-REASON: s0.video-descriptor inconsistent metadata or size\n");
    return 1;
  }
  st = xkq_read_video(m, &query_again, NULL, 0u, &again_needed);
  if (st != XKQ_OK || again_needed != needed || memcmp(&query_desc, &query_again, sizeof query_desc) != 0) {
    printf("FAIL-REASON: s0.video-size-query not idempotent status=%s needed=%u expected=%u\n",
           xkq_status_name(st), (unsigned)again_needed, (unsigned)needed);
    return 1;
  }

  buf = (uint8_t *)malloc(needed);
  if (buf == NULL) {
    printf("FAIL-REASON: consumer.oom\n");
    return 1;
  }
  memset(buf, 0xA5, needed);
  memset(&small_desc, 0x5A, sizeof small_desc);
  small_before = small_desc;
  st = xkq_read_video(m, &small_desc, buf, needed - 1u, &small_needed);
  if (st != XKQ_BUFFER_TOO_SMALL || small_needed != needed ||
      memcmp(&small_desc, &small_before, sizeof small_desc) != 0) {
    free(buf);
    printf("FAIL-REASON: s0.video-undersized status=%s needed=%u expected=%u\n", xkq_status_name(st),
           (unsigned)small_needed, (unsigned)needed);
    return 1;
  }
  for (i = 0u; i < needed; i++) {
    if (buf[i] != 0xA5u) {
      free(buf);
      printf("FAIL-REASON: s0.video-undersized modified caller buffer byte=%u\n", (unsigned)i);
      return 1;
    }
  }
  memset(&copy_desc, 0xC3, sizeof copy_desc);
  st = xkq_read_video(m, &copy_desc, buf, needed, &copy_needed);
  if (st != XKQ_OK || copy_needed != needed || memcmp(&query_desc, &copy_desc, sizeof query_desc) != 0) {
    free(buf);
    printf("FAIL-REASON: s0.video-copy status=%s needed=%u expected=%u\n", xkq_status_name(st),
           (unsigned)copy_needed, (unsigned)needed);
    return 1;
  }
  repeat = (uint8_t *)malloc(needed);
  if (repeat == NULL) {
    free(buf);
    printf("FAIL-REASON: consumer.oom\n");
    return 1;
  }
  st = xkq_read_video(m, &repeat_desc, repeat, needed, &repeat_needed);
  if (st != XKQ_OK || repeat_needed != needed || memcmp(&copy_desc, &repeat_desc, sizeof copy_desc) != 0 ||
      memcmp(buf, repeat, needed) != 0) {
    free(repeat);
    free(buf);
    printf("FAIL-REASON: s0.video-repeat-read not idempotent status=%s\n", xkq_status_name(st));
    return 1;
  }
  free(repeat);
  *out_desc = copy_desc;
  *out_buf = buf;
  *out_needed = needed;
  return 0;
}

static int usage(void) {
  fprintf(stderr,
          "usage: xkq-replay --content PATH --recording PATH [--profile ID] [--expect-refusal ID] [--vectors PATH]\n"
          "                  [--expect PATH] [--alloc-fill HEX] [--test-audio-mutation missing|truncated|count|channels|format|extra|max-count|zero-null]\n"
          "       xkq-replay [--vectors PATH] --sha256-selftest-only\n");
  return 2;
}

/* Prove the SHA-256 helper against the independent vectors before any digest is trusted (D-20). */
static int sha256_startup_selftest(const char *vectors, int announce) {
  unsigned bad_line = 0u;
  unsigned checked = 0u;
  int rc = sha256_selftest(vectors, &bad_line, &checked);
  if (rc == 0) {
    if (announce) printf("sha256-selftest: %u vectors ok\n", checked);
    return 0;
  }
  if (rc == 1) {
    printf("FAIL-REASON: sha256.vector line %u of %s does not match\n", bad_line, vectors);
    return 1;
  }
  fprintf(stderr, "cannot use vectors file %s (unreadable, empty or malformed at line %u)\n", vectors, bad_line);
  return 2;
}

static int run(const rec_recording *rec, const uint8_t *content, uint32_t content_size, expect *ex,
               int judge, int audio_mutation) {
  counting cnt = {0u, 0u, 0u, -1};
  xkq_allocator alloc;
  xkq_machine *m = NULL;
  const char *refusal = NULL;
  xkq_status st;
  xkq_progress p;
  uint8_t guest_report[XKQ_S0_REPORT_BYTES];
  uint32_t guest_report_needed = 0u;
  uint64_t t;
  int s0 = is_s0_recording(rec);
  uint32_t next_event = 0u;
  uint64_t video_frames = 0u;
  uint64_t audio_chunks = 0u;
  uint64_t audio_samples = 0u;
  uint64_t audio_bytes = 0u;
  uint64_t audio_boundary_clock = 0u;
  uint64_t audio_boundary_samples = 0u;
  uint64_t audio_observed_boundary_samples = 0u;
  uint64_t prev_frames = 0u;
  int audio_mutation_applied = 0;
  sha256_ctx dig_progress, dig_video, dig_audio;

  digest_begin(&dig_progress, DOMAIN_PROGRESS, sizeof DOMAIN_PROGRESS);
  digest_begin(&dig_video, DOMAIN_VIDEO, sizeof DOMAIN_VIDEO);
  digest_begin(&dig_audio, DOMAIN_AUDIO, sizeof DOMAIN_AUDIO);
  memset(&p, 0, sizeof p);
  cnt.fill = g_alloc_fill;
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

  if (s0 != 0 && s0_video_unavailable(m, "before-first-advance") != 0) {
    (void)xkq_destroy(&m);
    return 1;
  }

  t = 0u;
  while (s0 ? p.ticks < rec->end : t < rec->end) {
    uint64_t current = s0 ? p.ticks : t;
    uint64_t remaining = rec->end - current;
    uint64_t chunk = s0 ? (uint64_t)S0_ADVANCE_CHUNK : (uint64_t)STEP_UNITS;
    uint64_t units = remaining < chunk ? remaining : chunk;
    uint64_t requested_target = current + units;
    uint64_t queue_until = requested_target + (s0 ? (uint64_t)S0_INPUT_LOOKAHEAD : 0u);
    uint64_t expected_audio_start = 0u;
    uint64_t expected_audio_end = 0u;
    uint64_t expected_audio_chunk = 0u;
    uint64_t expected_audio_bytes = 0u;
    uint64_t next_audio_boundary_clock = audio_boundary_clock;
    uint64_t next_audio_boundary_samples = audio_boundary_samples;
    xkq_video_desc vd;
    xkq_audio_desc ad;
    uint32_t needed = 0u;
    uint32_t copy_needed = 0u;
    uint32_t observed_bytes = 0u;
    uint8_t *buf;
    int completed_frame = 0;
    int audio_present = 1;

    while (next_event < rec->event_count &&
           (s0 ? rec->events[next_event].at <= queue_until : rec->events[next_event].at < t + units)) {
      if (s0 != 0 && rec->events[next_event].at < current) {
        printf("FAIL-REASON: s0.recording-late-input at=%" PRIu64 " current=%" PRIu64 "\n",
               rec->events[next_event].at, current);
        (void)xkq_destroy(&m);
        return 1;
      }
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
    if (s0 != 0 &&
        (p.ticks < current || p.ticks - current != p.time_consumed || p.frames < prev_frames ||
         p.frames - prev_frames > 1u || p.ticks > requested_target + (uint64_t)S0_INPUT_LOOKAHEAD)) {
      printf("FAIL-REASON: s0.progress-contract current=%" PRIu64 " requested=%" PRIu64
             " actual=%" PRIu64 " previous_frames=%" PRIu64 " frames=%" PRIu64 " delta=%" PRIu64 "\n",
             current, requested_target, p.ticks, prev_frames, p.frames, p.time_consumed);
      (void)xkq_destroy(&m);
      return 1;
    }
    completed_frame = p.frames != prev_frames;
    if (s0 != 0) {
      if (s0_audio_oracle_total(current, &expected_audio_start) == 0 ||
          s0_audio_oracle_total(p.ticks, &expected_audio_end) == 0 || expected_audio_end < expected_audio_start) {
        printf("FAIL-REASON: s0.audio-range current=%" PRIu64 " actual=%" PRIu64 "\n", current, p.ticks);
        (void)xkq_destroy(&m);
        return 1;
      }
      expected_audio_chunk = expected_audio_end - expected_audio_start;
      if (p.audio_samples_total != expected_audio_end) {
        printf("FAIL-REASON: s0.audio-count ticks=%" PRIu64 " got=%" PRIu64 " expected=%" PRIu64 "\n",
               p.ticks, p.audio_samples_total, expected_audio_end);
        (void)xkq_destroy(&m);
        return 1;
      }
      if (expected_audio_chunk > UINT32_MAX / 4u) {
        printf("FAIL-REASON: s0.audio-range chunk-samples=%" PRIu64 "\n", expected_audio_chunk);
        (void)xkq_destroy(&m);
        return 1;
      }
      expected_audio_bytes = expected_audio_chunk * 4u;
    }
    sha256_update_u64le(&dig_progress, p.ticks);
    sha256_update_u64le(&dig_progress, p.frames);
    sha256_update_u64le(&dig_progress, p.events_applied);
    sha256_update_u64le(&dig_progress, p.latch_xor);
    sha256_update_u64le(&dig_progress, p.scratch_lo);
    sha256_update_u64le(&dig_progress, p.scratch_hi);
    sha256_update_u64le(&dig_progress, p.audio_samples_total);
    sha256_update_u64le(&dig_progress, p.time_consumed);

    if (p.frames != prev_frames) { /* the last advance completed exactly one frame */
      if (s0 != 0) {
        if (s0_read_video_checked(m, &vd, &buf, &needed) != 0) {
          (void)xkq_destroy(&m);
          return 1;
        }
        if (vd.time_consumed > UINT64_MAX - audio_boundary_clock) {
          printf("FAIL-REASON: s0.audio-range frame-boundary overflow\n");
          free(buf);
          (void)xkq_destroy(&m);
          return 1;
        }
        next_audio_boundary_clock = audio_boundary_clock + vd.time_consumed;
        if (next_audio_boundary_clock < current || next_audio_boundary_clock > p.ticks ||
            s0_audio_oracle_total(next_audio_boundary_clock, &next_audio_boundary_samples) == 0 ||
            next_audio_boundary_samples < audio_boundary_samples) {
          printf("FAIL-REASON: s0.audio-frame-time boundary=%" PRIu64 " current=%" PRIu64
                 " progress=%" PRIu64 "\n", next_audio_boundary_clock, current, p.ticks);
          free(buf);
          (void)xkq_destroy(&m);
          return 1;
        }
      } else {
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
        if (st != XKQ_OK) {
          free(buf);
          (void)xkq_destroy(&m);
          return facade_fail("read_video copy", st);
        }
      }
      sha256_update_u32le(&dig_video, vd.width);
      sha256_update_u32le(&dig_video, vd.height);
      sha256_update_u32le(&dig_video, vd.format);
      sha256_update_u32le(&dig_video, vd.stride);
      sha256_update_u32le(&dig_video, vd.field);
      sha256_update_u32le(&dig_video, vd.region);
      sha256_update_u64le(&dig_video, vd.time_consumed);
      sha256_update(&dig_video, buf, needed);
      expect_video_frame(ex, video_frames, &vd, buf, needed);
      if (s0 != 0) {
        printf("video.frame.%" PRIu64 " width=%u height=%u stride=%u format=%u field=%u region=%u"
               " time_consumed=%" PRIu64 " bytes=%u\n",
               video_frames, (unsigned)vd.width, (unsigned)vd.height, (unsigned)vd.stride, (unsigned)vd.format,
               (unsigned)vd.field, (unsigned)vd.region, vd.time_consumed, (unsigned)needed);
      }
      free(buf);
      video_frames += 1u;
      prev_frames = p.frames;
    } else if (s0 != 0 && s0_video_unavailable(m, "advance-without-frame") != 0) {
      (void)xkq_destroy(&m);
      return 1;
    }

    {
      xkq_audio_desc query_desc;
      uint32_t query_needed = 0u;
      int inject = s0 != 0 && audio_mutation != AUDIO_MUTATION_NONE && audio_mutation_applied == 0 &&
                   (audio_mutation == AUDIO_MUTATION_ZERO_NULL ? expected_audio_chunk == 0u :
                                                                  expected_audio_chunk != 0u);
      const char *audio_error;
      const uint8_t *audio_data;
      st = xkq_read_audio(m, &ad, NULL, 0u, &query_needed);
      if (st != XKQ_OK) {
        (void)xkq_destroy(&m);
        return facade_fail("read_audio size", st);
      }
      query_desc = ad;
      if (s0 != 0 && query_needed != expected_audio_bytes) {
        printf("FAIL-REASON: %s\n", (uint64_t)query_needed < expected_audio_bytes ?
               "s0.audio-truncated" : "s0.audio-count");
        printf("audio-detail size-query got=%u expected=%" PRIu64 "\n", (unsigned)query_needed,
               expected_audio_bytes);
        (void)xkq_destroy(&m);
        return 1;
      }
      buf = (uint8_t *)malloc(query_needed > 0u ? query_needed : 1u);
      if (buf == NULL) {
        (void)xkq_destroy(&m);
        printf("FAIL-REASON: consumer.oom\n");
        return 1;
      }
      memset(buf, 0xA5, query_needed > 0u ? query_needed : 1u);
      copy_needed = query_needed;
      if (inject != 0 && audio_mutation == AUDIO_MUTATION_MISSING) {
        audio_present = 0;
        observed_bytes = 0u;
        audio_mutation_applied = 1;
      } else if (inject != 0 && audio_mutation == AUDIO_MUTATION_TRUNCATED && query_needed > 0u) {
        uint32_t i;
        xkq_audio_desc before = ad;
        uint32_t small_needed = 0xDEADBEEFu;
        st = xkq_read_audio(m, &ad, buf, query_needed - 1u, &small_needed);
        if (st != XKQ_BUFFER_TOO_SMALL || small_needed != query_needed ||
            memcmp(&ad, &before, sizeof ad) != 0) {
          free(buf);
          (void)xkq_destroy(&m);
          printf("FAIL-REASON: s0.audio-control truncated buffer refusal contract failed\n");
          return 1;
        }
        for (i = 0u; i < query_needed; i++) {
          if (buf[i] != 0xA5u) {
            free(buf);
            (void)xkq_destroy(&m);
            printf("FAIL-REASON: s0.audio-control undersized read touched output bytes\n");
            return 1;
          }
        }
        observed_bytes = query_needed - 1u;
        audio_mutation_applied = 1;
      } else {
        st = xkq_read_audio(m, &ad, buf, query_needed, &copy_needed);
        if (st != XKQ_OK) {
          free(buf);
          (void)xkq_destroy(&m);
          if (s0 != 0 && st == XKQ_BUFFER_TOO_SMALL) {
            printf("FAIL-REASON: s0.audio-truncated\n");
            return 1;
          }
          return facade_fail("read_audio copy", st);
        }
        if (s0 != 0 && memcmp(&ad, &query_desc, sizeof ad) != 0) {
          free(buf);
          (void)xkq_destroy(&m);
          printf("FAIL-REASON: s0.audio-count descriptor changed between query and copy\n");
          return 1;
        }
        observed_bytes = copy_needed;
        if (inject != 0 && audio_mutation == AUDIO_MUTATION_COUNT) {
          ad.samples += 1u;
          audio_mutation_applied = 1;
        }
      }
      if (s0 != 0) {
        audio_error = s0_audio_chunk_error(&ad, expected_audio_chunk, p.time_consumed,
                                           buf, observed_bytes, audio_present);
        if (audio_error != NULL) {
          printf("FAIL-REASON: %s\n", audio_error);
          printf("audio-detail chunk=%" PRIu64 " samples=%u expected-samples=%" PRIu64
                 " bytes=%u expected-bytes=%" PRIu64 " time=%" PRIu64 " expected-time=%" PRIu64 "\n",
                 audio_chunks, (unsigned)ad.samples, expected_audio_chunk, (unsigned)observed_bytes,
                 expected_audio_bytes, ad.time_consumed, p.time_consumed);
          free(buf);
          (void)xkq_destroy(&m);
          return 1;
        }
      }
      audio_data = buf;
      if (s0 == 0 && audio_mutation != AUDIO_MUTATION_NONE && audio_mutation_applied == 0) {
        switch (audio_mutation) {
          case AUDIO_MUTATION_MISSING:
            audio_data = NULL;
            observed_bytes = 0u;
            break;
          case AUDIO_MUTATION_TRUNCATED:
            if (copy_needed < 4u) {
              free(buf);
              (void)xkq_destroy(&m);
              printf("FAIL-REASON: l0.audio-control cannot truncate an empty chunk\n");
              return 1;
            }
            observed_bytes = copy_needed - 4u;
            break;
          case AUDIO_MUTATION_COUNT:
            ad.samples += 1u;
            break;
          case AUDIO_MUTATION_CHANNELS:
            ad.channels = 1u;
            break;
          case AUDIO_MUTATION_FORMAT:
            ad.format = 0u;
            break;
          case AUDIO_MUTATION_EXTRA:
            if (ad.samples == 0u) {
              free(buf);
              (void)xkq_destroy(&m);
              printf("FAIL-REASON: l0.audio-control cannot add payload to an empty chunk\n");
              return 1;
            }
            ad.samples -= 1u;
            break;
          case AUDIO_MUTATION_MAX_COUNT:
            ad.samples = UINT32_MAX;
            break;
          case AUDIO_MUTATION_ZERO_NULL:
          case AUDIO_MUTATION_NONE:
            break;
        }
        audio_mutation_applied = 1;
      }
      if (s0 != 0 && inject != 0 && audio_mutation == AUDIO_MUTATION_ZERO_NULL) {
        audio_data = NULL;
        audio_mutation_applied = 1;
      }
      if (s0 != 0 && inject != 0 && audio_mutation == AUDIO_MUTATION_ZERO_NULL &&
          (audio_mutation_applied == 0 || audio_data != NULL || observed_bytes != 0u || ad.samples != 0u)) {
        free(buf);
        (void)xkq_destroy(&m);
        printf("FAIL-REASON: s0.audio-control zero-null mutation was not applied to a valid empty chunk\n");
        return 1;
      }
      if (audio_samples > UINT64_MAX - ad.samples || audio_bytes > UINT64_MAX - observed_bytes) {
        free(buf);
        (void)xkq_destroy(&m);
        printf("FAIL-REASON: %s.audio-range aggregate overflow\n", s0 != 0 ? "s0" : "l0");
        return 1;
      }
      audio_error = expect_audio_chunk(ex, audio_chunks, &ad, audio_data, observed_bytes);
      if (audio_error != NULL) {
        printf("FAIL-REASON: %s.%s\n", s0 != 0 ? "s0" : "l0", audio_error);
        printf("audio-detail chunk=%" PRIu64 " samples=%u channels=%u format=%u bytes=%u\n",
               audio_chunks, (unsigned)ad.samples, (unsigned)ad.channels, (unsigned)ad.format,
               (unsigned)observed_bytes);
        free(buf);
        (void)xkq_destroy(&m);
        return 1;
      }
      if (s0 != 0 && inject != 0 && audio_mutation == AUDIO_MUTATION_ZERO_NULL) {
        printf("AUDIO-OBSERVED zero-null data=NULL bytes=0 samples=0 accepted=1\n");
      }
      sha256_update_u32le(&dig_audio, ad.rate);
      sha256_update_u32le(&dig_audio, ad.channels);
      sha256_update_u32le(&dig_audio, ad.format);
      sha256_update_u32le(&dig_audio, ad.samples);
      sha256_update_u64le(&dig_audio, ad.time_consumed);
      sha256_update(&dig_audio, buf, observed_bytes);
      free(buf);
      audio_chunks += 1u;
      audio_samples += ad.samples;
      audio_bytes += observed_bytes;
      if (s0 != 0) {
        if (expected_audio_chunk == 0u) {
          printf("audio.zero-chunk chunk=%" PRIu64 " samples=%u bytes=%u time_consumed=%" PRIu64
                 " ticks=%" PRIu64 "\n", audio_chunks - 1u, (unsigned)ad.samples,
                 (unsigned)observed_bytes, ad.time_consumed, p.ticks);
        }
        if (audio_samples < p.audio_samples_total) {
          printf("FAIL-REASON: s0.audio-missing\n");
          printf("audio-detail aggregate=%" PRIu64 " progress=%" PRIu64 "\n",
                 audio_samples, p.audio_samples_total);
          (void)xkq_destroy(&m);
          return 1;
        }
        if (audio_samples != p.audio_samples_total) {
          printf("FAIL-REASON: s0.audio-count\n");
          printf("audio-detail aggregate=%" PRIu64 " progress=%" PRIu64 "\n",
                 audio_samples, p.audio_samples_total);
          (void)xkq_destroy(&m);
          return 1;
        }
        if (completed_frame != 0) {
          uint64_t post_boundary_samples;
          uint64_t observed_boundary_total;
          uint64_t expected_frame_samples;
          uint64_t observed_frame_samples;
          if (p.ticks < next_audio_boundary_clock || expected_audio_end < next_audio_boundary_samples ||
              audio_samples < expected_audio_end - next_audio_boundary_samples) {
            printf("FAIL-REASON: s0.audio-frame-time\n");
            (void)xkq_destroy(&m);
            return 1;
          }
          post_boundary_samples = expected_audio_end - next_audio_boundary_samples;
          observed_boundary_total = audio_samples - post_boundary_samples;
          if (observed_boundary_total < audio_observed_boundary_samples) {
            printf("FAIL-REASON: s0.audio-count frame boundary total regressed\n");
            (void)xkq_destroy(&m);
            return 1;
          }
          expected_frame_samples = next_audio_boundary_samples - audio_boundary_samples;
          observed_frame_samples = observed_boundary_total - audio_observed_boundary_samples;
          if (observed_boundary_total != next_audio_boundary_samples ||
              observed_frame_samples != expected_frame_samples) {
            printf("FAIL-REASON: s0.audio-count frame=%" PRIu64 " got=%" PRIu64
                   " expected=%" PRIu64 "\n", video_frames - 1u, observed_frame_samples,
                   expected_frame_samples);
            (void)xkq_destroy(&m);
            return 1;
          }
          printf("audio.frame.%" PRIu64 " observed=%" PRIu64 " expected=%" PRIu64
                 " observed_cumulative=%" PRIu64 " expected_cumulative=%" PRIu64
                 " interval_clocks=%" PRIu64 " boundary_clock=%" PRIu64
                 " progress_ticks=%" PRIu64 " progress_samples=%" PRIu64
                 " after_boundary_samples=%" PRIu64 " overshoot_clocks=%" PRIu64 "\n",
                 video_frames - 1u, observed_frame_samples, expected_frame_samples, observed_boundary_total,
                 next_audio_boundary_samples, next_audio_boundary_clock - audio_boundary_clock,
                 next_audio_boundary_clock, p.ticks, audio_samples, post_boundary_samples,
                 p.ticks - next_audio_boundary_clock);
          audio_boundary_clock = next_audio_boundary_clock;
          audio_boundary_samples = next_audio_boundary_samples;
          audio_observed_boundary_samples = observed_boundary_total;
        }
      }
    }
    if (s0 != 0) {
      if (p.ticks <= current) {
        printf("FAIL-REASON: s0.progress-no-advance requested_target=%" PRIu64 " actual=%" PRIu64 "\n",
               requested_target, p.ticks);
        (void)xkq_destroy(&m);
        return 1;
      }
    } else {
      t += STEP_UNITS;
    }
  }

  if (audio_mutation == AUDIO_MUTATION_ZERO_NULL && audio_mutation_applied == 0) {
    (void)xkq_destroy(&m);
    printf("FAIL-REASON: s0.audio-control zero-null mutation was never applied\n");
    return 1;
  }

  if (s0 != 0) {
    st = xkq_read_report(m, NULL, 0u, &guest_report_needed);
    if (st != XKQ_OK || guest_report_needed != XKQ_S0_REPORT_BYTES) {
      (void)xkq_destroy(&m);
      if (st != XKQ_OK) return facade_fail("read_report size", st);
      printf("FAIL-REASON: s0.report-size expected=%u got=%u\n", (unsigned)XKQ_S0_REPORT_BYTES,
             (unsigned)guest_report_needed);
      return 1;
    }
    st = xkq_read_report(m, guest_report, sizeof guest_report, &guest_report_needed);
    if (st != XKQ_OK || guest_report_needed != XKQ_S0_REPORT_BYTES) {
      (void)xkq_destroy(&m);
      if (st != XKQ_OK) return facade_fail("read_report copy", st);
      printf("FAIL-REASON: s0.report-size copied=%u expected=%u\n", (unsigned)guest_report_needed,
             (unsigned)XKQ_S0_REPORT_BYTES);
      return 1;
    }
    expect_guest_report(ex, guest_report, guest_report_needed);
  }

  st = xkq_destroy(&m);
  if (st != XKQ_OK || m != NULL) return facade_fail("destroy", st);
  if (cnt.live_bytes != 0u || cnt.allocs != cnt.frees) {
    printf("FAIL-REASON: facade.leak live_bytes=%" PRIu64 "\n", cnt.live_bytes);
    return 1;
  }

  printf("build_id=%s\n", XKQ_BUILD_ID);
  printf("seed=%016" PRIx64 "\n", rec->seed);
  printf("seed_source=recording\n");
  if (s0 != 0) {
    printf("profile=%s\n", rec->profile);
    printf("profile_status=candidate-not-qualified\n");
    printf("power_on_policy=poweron-v1\n");
    printf("power_on_model=s0-phase0-tag3-beam-map\n");
    printf("ipl=not-executed\n");
    printf("audio=silent-count-model\n");
    printf("apu-port-shortcut=open-bus\n");
    printf("recording.requested_end=%" PRIu64 "\n", rec->end);
    printf("guest.report.version=%u\n", (unsigned)guest_report[0]);
    printf("guest.report.verdict=%04x\n", (unsigned)((uint16_t)guest_report[1] | ((uint16_t)guest_report[2] << 8)));
    printf("guest.report.failure_bits=%04x\n",
           (unsigned)((uint16_t)guest_report[3] | ((uint16_t)guest_report[4] << 8)));
  } else {
    printf("power_on_policy=l0-splitmix64-v0\n");
  }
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
  printf("audio.bytes_total=%" PRIu64 "\n", audio_bytes);
  expect_final_progress(ex, &p);
  if (judge && expect_evaluate(ex, stdout) != 0u) { /* semantic judgement first; no digest after a failure */
    printf("FAIL-REASON: %s.assertions\n", s0 != 0 ? "s0" : "l0");
    return 1;
  }
  digest_print("progress", &dig_progress);
  digest_print("video", &dig_video);
  digest_print("audio", &dig_audio);
  return 0;
}

int main(int argc, char **argv) {
  const char *content_path = NULL;
  const char *rec_path = NULL;
  const char *profile = "diag-l0";
  const char *want_refusal = NULL;
  const char *vectors = NULL;
  const char *expect_path = NULL;
  int selftest_only = 0;
  char vectors_default[4096];
  uint8_t *rec_bytes;
  uint8_t *content;
  size_t rec_len = 0u;
  size_t content_len = 0u;
  size_t content_cap = CONTENT_MAX_L0;
  const char *err;
  int i;
  int rc;
  int s0 = 0;
  int audio_mutation = AUDIO_MUTATION_NONE;

  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--sha256-selftest-only") == 0) {
      selftest_only = 1;
      continue;
    }
    if (i + 1 >= argc) return usage();
    if (strcmp(argv[i], "--content") == 0) {
      content_path = argv[i + 1];
    } else if (strcmp(argv[i], "--recording") == 0) {
      rec_path = argv[i + 1];
    } else if (strcmp(argv[i], "--profile") == 0) {
      profile = argv[i + 1];
    } else if (strcmp(argv[i], "--expect-refusal") == 0) {
      want_refusal = argv[i + 1];
    } else if (strcmp(argv[i], "--expect") == 0) {
      expect_path = argv[i + 1];
    } else if (strcmp(argv[i], "--alloc-fill") == 0) {
      const char *h = argv[i + 1];
      int v = 0;
      int k;
      if (strlen(h) != 2u) return usage();
      for (k = 0; k < 2; k++) {
        char ch = h[k];
        int d;
        if (ch >= '0' && ch <= '9') d = ch - '0';
        else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
        else return usage();
        v = v * 16 + d;
      }
      g_alloc_fill = v;
    } else if (strcmp(argv[i], "--test-audio-mutation") == 0) {
      if (strcmp(argv[i + 1], "missing") == 0) audio_mutation = AUDIO_MUTATION_MISSING;
      else if (strcmp(argv[i + 1], "truncated") == 0) audio_mutation = AUDIO_MUTATION_TRUNCATED;
      else if (strcmp(argv[i + 1], "count") == 0) audio_mutation = AUDIO_MUTATION_COUNT;
      else if (strcmp(argv[i + 1], "channels") == 0) audio_mutation = AUDIO_MUTATION_CHANNELS;
      else if (strcmp(argv[i + 1], "format") == 0) audio_mutation = AUDIO_MUTATION_FORMAT;
      else if (strcmp(argv[i + 1], "extra") == 0) audio_mutation = AUDIO_MUTATION_EXTRA;
      else if (strcmp(argv[i + 1], "max-count") == 0) audio_mutation = AUDIO_MUTATION_MAX_COUNT;
      else if (strcmp(argv[i + 1], "zero-null") == 0) audio_mutation = AUDIO_MUTATION_ZERO_NULL;
      else return usage();
    } else if (strcmp(argv[i], "--vectors") == 0) {
      vectors = argv[i + 1];
    } else {
      return usage();
    }
    i += 1;
  }

  if (vectors == NULL) { /* the copy CMake places next to this executable */
    const char *slash = strrchr(argv[0], '/');
    size_t dir = slash == NULL ? 0u : (size_t)(slash - argv[0]) + 1u;
    if (dir + sizeof "sha256.vectors" > sizeof vectors_default) return usage();
    memcpy(vectors_default, argv[0], dir);
    memcpy(vectors_default + dir, "sha256.vectors", sizeof "sha256.vectors");
    vectors = vectors_default;
  }
  rc = sha256_startup_selftest(vectors, selftest_only);
  if (rc != 0 || selftest_only) return rc;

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
    return refuse("recording.limit", want_refusal);
  }
  err = rec_parse(rec_bytes, rec_len, &g_rec);
  free(rec_bytes);
  if (err != NULL) return refuse(err, want_refusal);
  if (strcmp(g_rec.profile, profile) != 0) return refuse("recording.profile", want_refusal);
  if (is_l0_recording(&g_rec)) {
    s0 = 0;
  } else if (is_s0_recording(&g_rec)) {
    s0 = 1;
    content_cap = (size_t)XKQ_S0_MAX_CONTENT_BYTES;
    if (expect_path == NULL) return refuse("expect.missing", want_refusal);
  } else {
    return refuse("recording.profile", want_refusal); /* unsupported profile/unit pairing */
  }
  if (audio_mutation >= AUDIO_MUTATION_CHANNELS && audio_mutation <= AUDIO_MUTATION_MAX_COUNT && s0 != 0)
    return usage();
  if (audio_mutation == AUDIO_MUTATION_ZERO_NULL && s0 == 0) return usage();

  expect_init(&g_exp);
  if (expect_path != NULL) {
    size_t exp_len = 0u;
    uint8_t *exp_bytes = read_file(expect_path, EXPECT_MAX_FILE, &exp_len);
    if (exp_bytes == NULL) {
      FILE *fp = fopen(expect_path, "rb");
      if (fp == NULL) {
        if (s0 != 0) return refuse("expect.missing", want_refusal);
        fprintf(stderr, "cannot read expectations: %s\n", expect_path);
        return 2;
      }
      fclose(fp);
      return refuse("expect.syntax", want_refusal); /* over the size cap */
    }
    err = expect_parse(&g_exp, (const char *)exp_bytes, exp_len);
    free(exp_bytes);
    if (err != NULL) return refuse(err, want_refusal);
    if (s0 != 0 && !expect_has_guest_verdict(&g_exp)) return refuse("expect.guest-verdict", want_refusal);
  }

  content = read_file(content_path, content_cap, &content_len);
  if (content == NULL) {
    fprintf(stderr, "cannot read content (or larger than %u bytes): %s\n", (unsigned)content_cap, content_path);
    return 2;
  }
  err = rec_check_content(&g_rec, content, content_len);
  if (err != NULL) {
    free(content);
    return refuse(err, want_refusal);
  }

  rc = run(&g_rec, content, (uint32_t)content_len, &g_exp, expect_path != NULL, audio_mutation);
  free(content);
  if (want_refusal != NULL && rc == 0) {
    printf("FAIL-REASON: refusal.none expected %s but the run completed\n", want_refusal);
    return 1;
  }
  return rc;
}
