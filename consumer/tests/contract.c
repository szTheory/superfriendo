/*
 * superfriendo-contract - C consumer of the installed superfriendo package (plan 01-04 created it with `smoke`;
 * plan 01-08 adds the refusal, allocation-failure and lifecycle cases). The consumer is the
 * oracle: it checks the core against values derived by hand from fixtures/l0/diag-l0.spec and
 * against the behavioural contract in include/superfriendo/superfriendo.h, never against the core's own output.
 *
 *   superfriendo-contract smoke --content PATH
 *   superfriendo-contract refusal-twin --content PATH [--diverge-control]
 *   superfriendo-contract alloc-sweep --content PATH [--hook counting|never-fail|never-free] [--expect-fail TOKEN]
 *   superfriendo-contract case NAME --content PATH       one lifecycle or buffer-contract case
 *   superfriendo-contract s0-case NAME --content PASS.sfc [--other-content PATH]  installed S0 boundary case
 *
 * Exit: 0 pass; 1 an assertion failed (prints FAIL-REASON: TOKEN detail); 2 usage, unreadable
 * content or a refusal of the good content (smoke prints REFUSED: ID).
 * `--expect-fail TOKEN` (alloc-sweep) inverts the result: exit 0 only when exactly that token
 * is produced (it then prints EXPECTED-FAIL: TOKEN instead of FAIL-REASON: TOKEN).
 * The counting hook is the only leak oracle: LeakSanitizer is unsupported on macOS and is never
 * enabled (no ASAN detect_leaks setting anywhere).
 */
#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "superfriendo/superfriendo.h"

#ifndef SUPERFRIENDO_BUILD_ID
#error "SUPERFRIENDO_BUILD_ID must be defined (consumer/CMakeLists.txt requires it non-empty)"
#endif

#define SEED 0x0123456789abcdefull

/* ---- failure reporting ---- */

static const char *g_expect_fail = NULL;

/* Reports a failed assertion and exits. With --expect-fail TOKEN the exit status is inverted for
 * exactly that token. */
static _Noreturn void fail_exit(const char *token, const char *fmt, ...) {
  va_list ap;
  int expected = (g_expect_fail != NULL && strcmp(g_expect_fail, token) == 0);
  printf("%s: %s ", expected ? "EXPECTED-FAIL" : "FAIL-REASON", token);
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  printf("\n");
  exit(expected ? 0 : 1);
}

/* ---- counting allocator hook with failure injection ---- */

enum { HOOK_COUNTING = 0, HOOK_NEVER_FAIL = 1, HOOK_NEVER_FREE = 2 };
enum { HOOK_TRACKED_PTRS = 16 };

typedef struct hook {
  uint64_t calls;      /* alloc calls since the last arm, failed ones included (the ordinal counter) */
  uint64_t allocs;     /* successful allocations */
  uint64_t frees;
  uint64_t live_bytes;
  uint64_t fail_at;    /* 1-based ordinal of the alloc call to fail; 0 = never */
  uint64_t injected;   /* allocations this hook actually failed */
  uint64_t free_size_mismatches;
  void *ptrs[HOOK_TRACKED_PTRS];
  uint32_t sizes[HOOK_TRACKED_PTRS];
  int mode;
  int poison_allocations;
  uint8_t poison_byte;
} hook;

static void hook_init(hook *h, int mode) {
  memset(h, 0, sizeof *h);
  h->mode = mode;
}

/* Starts a new ordinal window: the next alloc call is ordinal 1. */
static void hook_arm(hook *h, uint64_t fail_at) {
  h->calls = 0u;
  h->fail_at = fail_at;
}

static void *hook_alloc_fn(void *ctx, uint32_t bytes) {
  hook *h = (hook *)ctx;
  void *p;
  uint32_t i;
  h->calls += 1u;
  if (h->mode != HOOK_NEVER_FAIL && h->fail_at != 0u && h->calls == h->fail_at) {
    h->injected += 1u;
    return NULL;
  }
  p = malloc(bytes);
  if (p != NULL) {
    if (h->poison_allocations) memset(p, h->poison_byte, bytes);
    for (i = 0u; i < HOOK_TRACKED_PTRS; i++) {
      if (h->ptrs[i] == NULL) break;
    }
    if (i == HOOK_TRACKED_PTRS) {
      h->free_size_mismatches += 1u;
    } else {
      h->ptrs[i] = p;
      h->sizes[i] = bytes;
    }
    h->allocs += 1u;
    h->live_bytes += bytes;
  }
  return p;
}

static void hook_free_fn(void *ctx, void *ptr, uint32_t bytes) {
  hook *h = (hook *)ctx;
  uint32_t i;
  if (ptr == NULL) return;
  for (i = 0u; i < HOOK_TRACKED_PTRS; i++) {
    if (h->ptrs[i] == ptr) break;
  }
  if (i == HOOK_TRACKED_PTRS) {
    h->free_size_mismatches += 1u;
  } else {
    if (h->sizes[i] != bytes) h->free_size_mismatches += 1u;
    if (h->mode != HOOK_NEVER_FREE) {
      if (h->live_bytes < h->sizes[i]) h->free_size_mismatches += 1u;
      else h->live_bytes -= h->sizes[i];
    }
    h->ptrs[i] = NULL;
    h->sizes[i] = 0u;
  }
  /* never-free withholds only the accounting; the memory is really released so the control
   * itself leaks nothing. The destroy-time live-bytes check is what must notice. */
  if (h->mode != HOOK_NEVER_FREE) {
    h->frees += 1u;
  }
  free(ptr);
}

static uint32_t hook_active_ptrs(const hook *h) {
  uint32_t i;
  uint32_t n = 0u;
  for (i = 0u; i < HOOK_TRACKED_PTRS; i++) if (h->ptrs[i] != NULL) n += 1u;
  return n;
}

static superfriendo_allocator mk_alloc(hook *h) {
  superfriendo_allocator a;
  a.ctx = h;
  a.alloc = hook_alloc_fn;
  a.free = hook_free_fn;
  return a;
}

static int hook_same(const hook *a, const hook *b) {
  return a->calls == b->calls && a->allocs == b->allocs && a->frees == b->frees &&
         a->live_bytes == b->live_bytes && a->free_size_mismatches == b->free_size_mismatches;
}

/* ---- file input ---- */

static int read_file(const char *path, uint8_t *buf, uint32_t cap, uint32_t *size) {
  FILE *fp = fopen(path, "rb");
  size_t n;
  if (fp == NULL) return 0;
  n = fread(buf, 1u, cap, fp);
  fclose(fp);
  *size = (uint32_t)n;
  return 1;
}

/* ================================================================================ smoke ==== */

#define FAIL(field)                          \
  do {                                       \
    printf("FAIL-REASON: smoke.%s\n", field); \
    return 1;                                \
  } while (0)

/* Samples of toy frame F for audio_num/audio_den = 400/3 (spec: floor((F+1)*400/3) - floor(F*400/3)). */
static uint32_t expected_samples(uint64_t f) { return (uint32_t)(((f + 1u) * 400u) / 3u - (f * 400u) / 3u); }

static int smoke(const char *content_path) {
  uint8_t content[256];
  uint32_t content_size = 0u;
  hook cnt;
  superfriendo_allocator alloc;
  superfriendo_machine *m = NULL;
  const char *refusal = NULL;
  superfriendo_status st;
  superfriendo_progress p;
  superfriendo_progress last;
  superfriendo_video_desc vd;
  superfriendo_audio_desc ad;
  uint8_t *vbuf = NULL;
  uint8_t *abuf = NULL;
  uint32_t needed = 0u;
  uint32_t i;
  uint32_t k;
  uint64_t video_frames = 0u;
  uint64_t audio_total = 0u;

  if (!read_file(content_path, content, (uint32_t)sizeof content, &content_size)) {
    fprintf(stderr, "cannot read content: %s\n", content_path);
    return 2;
  }
  memset(&last, 0, sizeof last);
  hook_init(&cnt, HOOK_COUNTING);
  alloc = mk_alloc(&cnt);

  st = superfriendo_create("diag-l0", &alloc, &m, &refusal);
  if (st != SUPERFRIENDO_OK) {
    printf("REFUSED: %s\n", refusal != NULL ? refusal : superfriendo_status_name(st));
    return 2;
  }
  st = superfriendo_load(m, content, content_size, SEED, &refusal);
  if (st != SUPERFRIENDO_OK) {
    printf("REFUSED: %s\n", refusal != NULL ? refusal : superfriendo_status_name(st));
    (void)superfriendo_destroy(&m);
    return 2;
  }

  for (i = 0u; i < 16u; i++) {
    st = superfriendo_advance(m, 4u, &p);
    if (st != SUPERFRIENDO_OK) FAIL("advance");
    last = p;
    if (p.ticks != 4u * (uint64_t)(i + 1u)) FAIL("ticks");
    if (p.frames != (uint64_t)(i + 1u)) FAIL("frames");
    if (p.time_consumed != 4u) FAIL("time_consumed");

    /* video: size query, then copy; idle machine, so a 32x16 frame of zero pixels */
    st = superfriendo_read_video(m, &vd, NULL, 0u, &needed);
    if (st != SUPERFRIENDO_OK) FAIL("video_query");
    if (needed != 32u * 16u * 2u || vd.width != 32u || vd.height != 16u) FAIL("video_size");
    vbuf = (uint8_t *)malloc(needed);
    if (vbuf == NULL) FAIL("oom");
    st = superfriendo_read_video(m, &vd, vbuf, needed, &needed);
    if (st != SUPERFRIENDO_OK) FAIL("video_copy");
    if (vd.format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE || vd.stride != 64u || vd.field != 0u ||
        vd.region != SUPERFRIENDO_VIDEO_REGION_NONE ||
        vd.time_consumed != 4u) {
      FAIL("video_desc");
    }
    for (k = 0u; k < needed; k++) {
      if (vbuf[k] != 0u) FAIL("video_pixels");
    }
    free(vbuf);
    vbuf = NULL;
    video_frames += 1u;

    /* audio: size query, then copy; silent while idle, count follows the 133/133/134 pattern */
    st = superfriendo_read_audio(m, &ad, NULL, 0u, &needed);
    if (st != SUPERFRIENDO_OK) FAIL("audio_query");
    if (ad.samples != expected_samples(i) || needed != ad.samples * 4u) FAIL("audio_samples");
    if (ad.rate != 8000u || ad.channels != 2u || ad.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO ||
        ad.time_consumed != 4u) {
      FAIL("audio_desc");
    }
    abuf = (uint8_t *)malloc(needed > 0u ? needed : 1u);
    if (abuf == NULL) FAIL("oom");
    st = superfriendo_read_audio(m, &ad, abuf, needed, &needed);
    if (st != SUPERFRIENDO_OK) FAIL("audio_copy");
    for (k = 0u; k < needed; k++) {
      if (abuf[k] != 0u) FAIL("audio_silence");
    }
    free(abuf);
    abuf = NULL;
    audio_total += ad.samples;
  }
  if (last.audio_samples_total != audio_total || audio_total != 2133u) FAIL("audio_total");

  st = superfriendo_destroy(&m);
  if (st != SUPERFRIENDO_OK || m != NULL) FAIL("destroy");

  printf("build_id=%s\n", SUPERFRIENDO_BUILD_ID);
  printf("SMOKE ticks=%" PRIu64 " frames=%" PRIu64 " events=%" PRIu64 " video_frames=%" PRIu64
         " live_bytes=%" PRIu64 "\n",
         last.ticks, last.frames, last.events_applied, video_frames, cnt.live_bytes);
  if (last.ticks != 64u) FAIL("ticks");
  if (last.frames != 16u) FAIL("frames");
  if (last.events_applied != 0u) FAIL("events");
  if (video_frames != 16u) FAIL("video_frames");
  if (cnt.live_bytes != 0u || cnt.allocs != cnt.frees) FAIL("live_bytes");
  return 0;
}

/* S0 guest content is build-only output. This consumer reads a bounded file and never
 * embeds the generated cartridge bytes in the installed executable. */
static uint8_t *read_s0_file(const char *path, uint32_t *size) {
  FILE *fp;
  long length;
  uint8_t *bytes;
  size_t got;
  if (path == NULL || size == NULL) return NULL;
  fp = fopen(path, "rb");
  if (fp == NULL) return NULL;
  if (fseek(fp, 0L, SEEK_END) != 0) { fclose(fp); return NULL; }
  length = ftell(fp);
  if (length <= 0L || length > (long)SUPERFRIENDO_S0_MAX_CONTENT_BYTES ||
      fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    return NULL;
  }
  bytes = (uint8_t *)malloc((size_t)length);
  if (bytes == NULL) { fclose(fp); return NULL; }
  got = fread(bytes, 1u, (size_t)length, fp);
  if (got != (size_t)length || ferror(fp)) {
    fclose(fp);
    free(bytes);
    return NULL;
  }
  if (fclose(fp) != 0) {
    free(bytes);
    return NULL;
  }
  *size = (uint32_t)length;
  return bytes;
}

static uint32_t report_u16le(const uint8_t *report, uint32_t offset) {
  return (uint32_t)report[offset] | ((uint32_t)report[offset + 1u] << 8);
}

static int s0_bytes_filled(const void *data, size_t size, uint8_t value) {
  const uint8_t *bytes = (const uint8_t *)data;
  size_t i;
  for (i = 0u; i < size; i++) if (bytes[i] != value) return 0;
  return 1;
}

/* Independent candidate oracle: epoch 0 and 4000/2684659 samples per master clock. */
static uint64_t s0_audio_reference_total(uint64_t master_clock) {
  uint64_t whole = master_clock / 2684659ull;
  uint64_t fraction = master_clock % 2684659ull;
  return whole * 4000ull + (fraction * 4000ull) / 2684659ull;
}

static int s0_guest(const char *content_path, const char *expected) {
  uint8_t *content;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  uint8_t repeat[SUPERFRIENDO_S0_REPORT_BYTES];
  uint8_t audio[1024];
  uint8_t audio_repeat[1024];
  uint32_t content_size = 0u;
  uint32_t needed;
  uint32_t repeat_needed;
  uint32_t audio_needed;
  uint32_t audio_copy_needed;
  hook h;
  superfriendo_allocator al;
  superfriendo_machine *m = NULL;
  superfriendo_status st;
  superfriendo_progress p;
  superfriendo_audio_desc ad;
  superfriendo_video_desc vd;
  const char *refusal = NULL;
  uint32_t verdict;
  uint32_t failure_bits;
  const char *semantic;
  uint64_t expected_samples;
  uint64_t expected_start;
  uint64_t expected_chunk;
  uint32_t i;

  if (expected == NULL || (strcmp(expected, "pass") != 0 && strcmp(expected, "fail") != 0)) return 2;
  content = read_s0_file(content_path, &content_size);
  if (content == NULL) { fprintf(stderr, "cannot read S0 content: %s\n", content_path); return 2; }
  hook_init(&h, HOOK_COUNTING);
  al = mk_alloc(&h);
  st = superfriendo_create("s0-ntsc-lorom", &al, &m, &refusal);
  if (st != SUPERFRIENDO_OK || m == NULL) fail_exit("s0.assertions", "S0 create returned %s (%s)",
                                            superfriendo_status_name(st), refusal != NULL ? refusal : "no refusal");
  st = superfriendo_load(m, content, content_size, SEED, &refusal);
  if (st != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 load returned %s (%s)",
                              superfriendo_status_name(st), refusal != NULL ? refusal : "no refusal");
  /* Match the S0 guest's explicit S-1 timestamped pad input used by the
     installed replay: candidate V-Blank 46969, auto-read start 47353. */
  st = superfriendo_set_input(m, 0u, 0x0A52u, 47352u);
  if (st != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 input queue returned %s", superfriendo_status_name(st));
  if (superfriendo_advance(m, 100u, &p) != SUPERFRIENDO_OK || p.ticks < 100u || p.events_applied != 0u) {
    fail_exit("s0.assertions", "accepted future input was counted before its timestamp");
  }
  memset(&vd, 0xC3, sizeof vd);
  needed = 0xDEADBEEFu;
  if (superfriendo_read_video(m, &vd, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE ||
      !s0_bytes_filled(&vd, sizeof vd, 0xC3u) || needed != 0xDEADBEEFu) {
    fail_exit("s0.assertions", "video was observable before an S0 frame");
  }
  if (superfriendo_advance(m, 89900u, &p) != SUPERFRIENDO_OK || p.ticks < 90000u || p.time_consumed < 89900u ||
      p.time_consumed >= p.ticks || p.frames != 0u || p.events_applied != 1u ||
      p.latch_xor != 0u || p.scratch_lo != 0u ||
      p.scratch_hi != 0u) {
    fail_exit("s0.assertions", "S0 progress fields do not report actual master-clock execution");
  }
  expected_samples = s0_audio_reference_total(p.ticks);
  expected_start = s0_audio_reference_total(p.ticks - p.time_consumed);
  if (p.audio_samples_total != expected_samples || expected_samples < expected_start) {
    fail_exit("s0.audio-count", "S0 cumulative samples got=%" PRIu64 " expected=%" PRIu64,
              p.audio_samples_total, expected_samples);
  }
  memset(&vd, 0xC3, sizeof vd);
  needed = 0xDEADBEEFu;
  if (superfriendo_read_video(m, &vd, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE ||
      !s0_bytes_filled(&vd, sizeof vd, 0xC3u) || needed != 0xDEADBEEFu) {
    fail_exit("s0.assertions", "video was observable before a completed S0 frame");
  }
  expected_chunk = expected_samples - expected_start;
  if (expected_chunk > UINT32_MAX / 4u || expected_chunk * 4u > sizeof audio) {
    fail_exit("s0.audio-range", "S0 audio test chunk exceeds its bounded buffer");
  }
  audio_needed = 0xDEADBEEFu;
  st = superfriendo_read_audio(m, &ad, NULL, 0u, &audio_needed);
  if (st != SUPERFRIENDO_OK || audio_needed != expected_chunk * 4u || ad.rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ ||
      ad.channels != 2u || ad.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO || ad.samples != expected_chunk ||
      ad.time_consumed != p.time_consumed) {
    fail_exit("s0.audio-count", "S0 chunk query samples=%u bytes=%" PRIu32 " expected=%" PRIu64,
              ad.samples, audio_needed, expected_chunk);
  }
  memset(audio, 0xC3, sizeof audio);
  audio_copy_needed = 0xDEADBEEFu;
  st = superfriendo_read_audio(m, &ad, audio, audio_needed, &audio_copy_needed);
  if (st != SUPERFRIENDO_OK || audio_copy_needed != audio_needed) {
    fail_exit("s0.audio-truncated", "S0 audio copy returned %s / %" PRIu32,
              superfriendo_status_name(st), audio_copy_needed);
  }
  for (i = 0u; i < audio_copy_needed; i++) {
    if (audio[i] != 0u) fail_exit("s0.audio-nonsilent", "S0 silent sample byte %" PRIu32 " was nonzero", i);
  }
  memset(audio_repeat, 0xC3, sizeof audio_repeat);
  repeat_needed = 0xDEADBEEFu;
  st = superfriendo_read_audio(m, &ad, audio_repeat, audio_needed, &repeat_needed);
  if (st != SUPERFRIENDO_OK || repeat_needed != audio_copy_needed ||
      memcmp(audio, audio_repeat, audio_copy_needed) != 0) {
    fail_exit("s0.audio-count", "repeated S0 audio reads changed the silent bytes");
  }
  needed = 0xDEADBEEFu;
  st = superfriendo_read_report(m, NULL, 0u, &needed);
  if (st != SUPERFRIENDO_OK || needed != SUPERFRIENDO_S0_REPORT_BYTES) fail_exit("s0.assertions", "report size query returned %s / %" PRIu32,
                                                                superfriendo_status_name(st), needed);
  memset(report, 0xEE, sizeof report);
  st = superfriendo_read_report(m, report, sizeof report, &needed);
  if (st != SUPERFRIENDO_OK || needed != SUPERFRIENDO_S0_REPORT_BYTES) fail_exit("s0.assertions", "report copy returned %s",
                                                                superfriendo_status_name(st));
  repeat_needed = 0xDEADBEEFu;
  st = superfriendo_read_report(m, repeat, sizeof repeat, &repeat_needed);
  if (st != SUPERFRIENDO_OK || repeat_needed != needed || memcmp(report, repeat, sizeof report) != 0) {
    fail_exit("s0.assertions", "guest report copy-out is not idempotent");
  }
  if (report[0] != SUPERFRIENDO_S0_REPORT_VERSION) fail_exit("s0.assertions", "guest report version is %u", report[0]);
  verdict = report_u16le(report, 1u);
  failure_bits = report_u16le(report, 3u);
  if (report_u16le(report, 5u) != 0x0A52u || report_u16le(report, 7u) != 0x0A52u || report[15] != 1u) {
    fail_exit("s0.assertions", "manual/auto input captures or DMA PPU completion result differed");
  }
  if (report_u16le(report, 9u) != 2u || report_u16le(report, 11u) != 1u || report_u16le(report, 13u) != 1u) {
    fail_exit("s0.assertions", "guest did not report NMI=1 IRQ=1 event_flags=2 (NMI then IRQ)");
  }
  if (strcmp(expected, "pass") == 0) {
    if (verdict != 0x600Du || failure_bits != 0u) fail_exit("s0.assertions", "expected guest PASS, got %04" PRIx32 "/%04" PRIx32,
                                                             verdict, failure_bits);
    semantic = "PASS";
  } else {
    if (verdict != 0xDEADu || failure_bits != 1u) fail_exit("s0.assertions", "expected guest FAIL, got %04" PRIx32 "/%04" PRIx32,
                                                            verdict, failure_bits);
    semantic = "FAIL";
  }
  printf("GUEST-RESULT=%s version=%u verdict=%04" PRIx32 " failure_bits=%04" PRIx32 " master_clocks=%" PRIu64 "\n",
         semantic, report[0], verdict, failure_bits, p.ticks);
  st = superfriendo_destroy(&m);
  if (st != SUPERFRIENDO_OK || m != NULL || h.live_bytes != 0u || h.allocs != h.frees) {
    fail_exit("s0.assertions", "destroy did not release the S0 session allocations");
  }
  free(content);
  return 0;
}

/* ============================================================== snapshots and twins ======== */

#define SNAP_VIDEO_MAX 2048u /* 32 x 32 x 2 bytes, the largest diag-l0 frame */
#define SNAP_AUDIO_MAX 8192u

/* Everything observable after one advance: the progress record, the copied-out video (descriptor
 * and bytes) and audio, and each call's status. Compared member by member (no padding reads). */
typedef struct snap {
  superfriendo_status st_adv;
  superfriendo_progress progress;
  superfriendo_status st_video;
  superfriendo_video_desc vd;
  uint32_t vneeded;
  uint8_t video[SNAP_VIDEO_MAX];
  superfriendo_status st_audio;
  superfriendo_audio_desc ad;
  uint32_t aneeded;
  uint8_t audio[SNAP_AUDIO_MAX];
} snap;

static void take_snap(superfriendo_machine *m, uint64_t units, snap *s) {
  uint32_t need = 0u;
  superfriendo_status st;
  memset(s, 0, sizeof *s);
  s->st_adv = superfriendo_advance(m, units, &s->progress);
  if (s->st_adv != SUPERFRIENDO_OK) return;
  s->st_video = superfriendo_read_video(m, &s->vd, NULL, 0u, &need);
  if (s->st_video == SUPERFRIENDO_OK) {
    if (need > SNAP_VIDEO_MAX) fail_exit("contract.snap", "video needs %" PRIu32 " bytes", need);
    st = superfriendo_read_video(m, &s->vd, s->video, need, &s->vneeded);
    if (st != SUPERFRIENDO_OK) fail_exit("contract.snap", "video copy returned %s", superfriendo_status_name(st));
  }
  s->st_audio = superfriendo_read_audio(m, &s->ad, NULL, 0u, &need);
  if (s->st_audio == SUPERFRIENDO_OK) {
    if (need > SNAP_AUDIO_MAX) fail_exit("contract.snap", "audio needs %" PRIu32 " bytes", need);
    st = superfriendo_read_audio(m, &s->ad, s->audio, need, &s->aneeded);
    if (st != SUPERFRIENDO_OK) fail_exit("contract.snap", "audio copy returned %s", superfriendo_status_name(st));
  }
}

/* Name of the first member that differs, or NULL when the two snapshots are byte-identical. */
static const char *snap_diff(const snap *a, const snap *b) {
  if (a->st_adv != b->st_adv) return "advance status";
  if (memcmp(&a->progress, &b->progress, sizeof a->progress) != 0) return "progress";
  if (a->st_video != b->st_video) return "video status";
  if (memcmp(&a->vd, &b->vd, sizeof a->vd) != 0) return "video descriptor";
  if (a->vneeded != b->vneeded) return "video needed";
  if (memcmp(a->video, b->video, sizeof a->video) != 0) return "video bytes";
  if (a->st_audio != b->st_audio) return "audio status";
  if (memcmp(&a->ad, &b->ad, sizeof a->ad) != 0) return "audio descriptor";
  if (a->aneeded != b->aneeded) return "audio needed";
  if (memcmp(a->audio, b->audio, sizeof a->audio) != 0) return "audio bytes";
  return NULL;
}

static snap g_snap_a;
static snap g_snap_b;

/* Advances twins A and B by `total` units in `step`-unit calls and requires identical snapshots.
 * A mismatch ends the run with `token`. */
static void advance_twins(superfriendo_machine *a, superfriendo_machine *b, uint64_t total, uint64_t step, const char *token,
                          const char *what) {
  uint64_t done;
  for (done = 0u; done < total; done += step) {
    const char *d;
    take_snap(a, step, &g_snap_a);
    take_snap(b, step, &g_snap_b);
    d = snap_diff(&g_snap_a, &g_snap_b);
    if (d != NULL) fail_exit(token, "%s: twins differ in %s after %" PRIu64 " more units", what, d, done + step);
  }
}

/* A fresh machine loaded with the good content, a deterministic input queued, and advanced 8 ticks
 * in two 4-tick steps: the common starting point of both twin tests. */
static superfriendo_machine *make_session(hook *h, const uint8_t *content, uint32_t size) {
  superfriendo_allocator al = mk_alloc(h);
  superfriendo_machine *m = NULL;
  superfriendo_progress p;
  if (superfriendo_create("diag-l0", &al, &m, NULL) != SUPERFRIENDO_OK) fail_exit("contract.setup", "create failed");
  if (superfriendo_load(m, content, size, SEED, NULL) != SUPERFRIENDO_OK) fail_exit("contract.setup", "load of the good content failed");
  if (superfriendo_set_input(m, 0u, 0x0001u, 2u) != SUPERFRIENDO_OK) fail_exit("contract.setup", "set_input failed");
  if (superfriendo_advance(m, 4u, &p) != SUPERFRIENDO_OK || superfriendo_advance(m, 4u, &p) != SUPERFRIENDO_OK) {
    fail_exit("contract.setup", "advance failed");
  }
  return m;
}

static void destroy_checked(superfriendo_machine **m, const hook *h, const char *token) {
  if (superfriendo_destroy(m) != SUPERFRIENDO_OK || *m != NULL) fail_exit(token, "destroy failed or did not clear the pointer");
  if (h->live_bytes != 0u || h->allocs != h->frees || h->free_size_mismatches != 0u || hook_active_ptrs(h) != 0u) {
    fail_exit(token, "allocator not balanced after destroy: allocs=%" PRIu64 " frees=%" PRIu64 " live=%" PRIu64
                     " size_mismatches=%" PRIu64 " active=%" PRIu32,
              h->allocs, h->frees, h->live_bytes, h->free_size_mismatches, hook_active_ptrs(h));
  }
}

/* ================================================================================ refusal ==== */

static uint8_t g_rom[32768];

typedef struct cause {
  const char *name;
  const char *id;
  const uint8_t *bytes;
  uint32_t size;
} cause;

static int refusal_twin(const uint8_t *good, uint32_t good_size, int diverge) {
  uint8_t over[33];
  uint8_t badmagic[32];
  uint8_t kind2[32];
  uint8_t reserved[32];
  uint8_t variant[32];
  cause causes[6];
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  uint32_t i;
  uint32_t k;

  if (good_size != 32u) {
    fprintf(stderr, "the good content must be 32 bytes, got %" PRIu32 "\n", good_size);
    return 2;
  }
  memcpy(over, good, 32u);
  over[32] = 0x00u;
  memcpy(badmagic, good, 32u);
  badmagic[0] ^= 0xFFu;
  memcpy(kind2, good, 32u);
  kind2[9] = 2u;
  memcpy(reserved, good, 32u);
  reserved[28] = 1u;
  memcpy(variant, good, 32u); /* a VALID variant: ticks_per_frame 4 -> 8 (offset 10), same size */
  variant[10] = 8u;
  /* ROM-shaped blob: 32 KiB with a LoROM-style complement/checksum pair at 0x7FDC..0x7FDF
   * (complement 0xEDCB, checksum 0x1234, little-endian). Original filler, not any real ROM. */
  for (k = 0u; k < sizeof g_rom; k++) g_rom[k] = (uint8_t)(k * 7u + 3u);
  g_rom[0x7FDCu] = 0xCBu;
  g_rom[0x7FDDu] = 0xEDu;
  g_rom[0x7FDEu] = 0x34u;
  g_rom[0x7FDFu] = 0x12u;

  causes[0].name = "truncated";  causes[0].id = "content.size";     causes[0].bytes = good;     causes[0].size = 31u;
  causes[1].name = "oversized";  causes[1].id = "content.size";     causes[1].bytes = over;     causes[1].size = 33u;
  causes[2].name = "rom-shaped"; causes[2].id = "content.size";     causes[2].bytes = g_rom;    causes[2].size = (uint32_t)sizeof g_rom;
  causes[3].name = "bad-magic";  causes[3].id = "content.magic";    causes[3].bytes = badmagic; causes[3].size = 32u;
  causes[4].name = "wrong-kind"; causes[4].id = "content.kind";     causes[4].bytes = kind2;    causes[4].size = 32u;
  causes[5].name = "reserved";   causes[5].id = "content.reserved"; causes[5].bytes = reserved; causes[5].size = 32u;

  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = make_session(&ha, good, good_size);
  b = make_session(&hb, good, good_size);
  advance_twins(a, b, 8u, 4u, "refusal.state-changed", "before any refused call");

  for (i = 0u; i < 6u; i++) {
    const cause *c = &causes[i];
    const char *refusal = NULL;
    hook before = ha;
    superfriendo_status st;
    if (diverge && i == 0u) {
      /* control: A gets a SUCCESSFUL load of a valid variant at the refusal point */
      st = superfriendo_load(a, variant, 32u, SEED, &refusal);
      if (st != SUPERFRIENDO_OK) fail_exit("refusal.wrong-id", "control: the valid variant load returned %s", superfriendo_status_name(st));
    } else {
      st = superfriendo_load(a, c->bytes, c->size, SEED, &refusal);
      if ((st != SUPERFRIENDO_UNSUPPORTED && st != SUPERFRIENDO_INVALID_ARGUMENT) || refusal == NULL || strcmp(refusal, c->id) != 0) {
        fail_exit("refusal.wrong-id", "%s: status %s refusal '%s', expected refusal '%s'", c->name, superfriendo_status_name(st),
                  refusal != NULL ? refusal : "(null)", c->id);
      }
    }
    advance_twins(a, b, 8u, 4u, "refusal.state-changed", c->name);
    if (!hook_same(&before, &ha)) {
      fail_exit("refusal.state-changed", "%s: allocator counters changed across the load call (calls %" PRIu64 "->%" PRIu64
                ", live %" PRIu64 "->%" PRIu64 ")",
                c->name, before.calls, ha.calls, before.live_bytes, ha.live_bytes);
    }
    printf("CASE load-refused-%s ok\n", c->name);
  }
  destroy_checked(&a, &ha, "refusal.state-changed");
  destroy_checked(&b, &hb, "refusal.state-changed");

  /* Unknown profile at create: UNSUPPORTED, static refusal id, *out untouched, no allocation. */
  {
    hook h;
    superfriendo_allocator al;
    superfriendo_machine *out = NULL;
    const char *refusal = NULL;
    superfriendo_status st;
    hook_init(&h, HOOK_COUNTING);
    al = mk_alloc(&h);
    st = superfriendo_create("unknown-profile", &al, &out, &refusal);
    if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "profile.unsupported") != 0) {
      fail_exit("refusal.wrong-id", "unknown profile: status %s refusal '%s'", superfriendo_status_name(st),
                refusal != NULL ? refusal : "(null)");
    }
    if (out != NULL || h.calls != 0u || h.allocs != 0u || h.live_bytes != 0u) {
      fail_exit("refusal.state-changed", "unknown profile: out=%p hook calls=%" PRIu64, (void *)out, h.calls);
    }
    printf("refused: %s requested=%s supported=%s\n", refusal, "unknown-profile", SUPERFRIENDO_SUPPORTED_PROFILES);
    printf("CASE create-unknown-profile ok\n");
  }

  /* A refused load on a fresh unloaded instance leaves it unloaded. */
  {
    hook h;
    superfriendo_allocator al;
    superfriendo_machine *m = NULL;
    const char *refusal = NULL;
    superfriendo_progress p;
    superfriendo_video_desc vd;
    superfriendo_audio_desc ad;
    uint32_t needed;
    hook_init(&h, HOOK_COUNTING);
    al = mk_alloc(&h);
    if (superfriendo_create("diag-l0", &al, &m, NULL) != SUPERFRIENDO_OK) fail_exit("contract.setup", "create failed");
    if (superfriendo_load(m, badmagic, 32u, SEED, &refusal) != SUPERFRIENDO_UNSUPPORTED || refusal == NULL ||
        strcmp(refusal, "content.magic") != 0) {
      fail_exit("refusal.wrong-id", "unloaded: bad magic was not refused as content.magic");
    }
    if (superfriendo_advance(m, 4u, &p) != SUPERFRIENDO_BAD_STATE || superfriendo_set_input(m, 0u, 1u, 0u) != SUPERFRIENDO_BAD_STATE ||
        superfriendo_read_video(m, &vd, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE ||
        superfriendo_read_audio(m, &ad, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE) {
      fail_exit("refusal.state-changed", "unloaded: a refused load left the instance usable");
    }
    /* and it can still be loaded afterwards */
    if (superfriendo_load(m, good, good_size, SEED, &refusal) != SUPERFRIENDO_OK || superfriendo_advance(m, 4u, &p) != SUPERFRIENDO_OK) {
      fail_exit("refusal.state-changed", "unloaded: a good load after the refusal did not work");
    }
    destroy_checked(&m, &h, "refusal.state-changed");
    printf("CASE load-refused-stays-unloaded ok\n");
  }
  printf("REFUSAL-TWIN ok causes=6 profile=1 unloaded=1\n");
  return 0;
}

/* ============================================================================ alloc sweep ==== */

static void alloc_balanced(const hook *h, const char *where) {
  if (h->live_bytes != 0u || h->allocs != h->frees || h->free_size_mismatches != 0u || hook_active_ptrs(h) != 0u) {
    fail_exit("alloc.leak", "%s: allocs=%" PRIu64 " frees=%" PRIu64 " live=%" PRIu64
                           " size_mismatches=%" PRIu64 " active=%" PRIu32,
              where, h->allocs, h->frees, h->live_bytes, h->free_size_mismatches, hook_active_ptrs(h));
  }
}

static int alloc_sweep(const uint8_t *good, uint32_t good_size, int mode) {
  hook h;
  superfriendo_allocator al;
  superfriendo_machine *m = NULL;
  superfriendo_progress p;
  superfriendo_video_desc vd;
  superfriendo_audio_desc ad;
  uint8_t vbuf[SNAP_VIDEO_MAX];
  uint8_t abuf[SNAP_AUDIO_MAX];
  uint32_t needed;
  uint64_t n_create;
  uint64_t n_load;
  uint64_t n;
  uint32_t i;
  hook c0;
  superfriendo_status st;

  if (good_size != 32u) {
    fprintf(stderr, "the good content must be 32 bytes, got %" PRIu32 "\n", good_size);
    return 2;
  }

  /* Step 1: observe. Count the allocations inside create and inside load; prove advance and every
   * read leave the counters alone (D-34) and that destroy returns live bytes to zero. */
  hook_init(&h, mode);
  al = mk_alloc(&h);
  hook_arm(&h, 0u);
  st = superfriendo_create("diag-l0", &al, &m, NULL);
  if (st != SUPERFRIENDO_OK) fail_exit("alloc.status", "observation create returned %s", superfriendo_status_name(st));
  n_create = h.calls;
  hook_arm(&h, 0u);
  st = superfriendo_load(m, good, good_size, SEED, NULL);
  if (st != SUPERFRIENDO_OK) fail_exit("alloc.status", "observation load returned %s", superfriendo_status_name(st));
  n_load = h.calls;
  c0 = h;
  for (i = 0u; i < 4u; i++) {
    if (superfriendo_advance(m, 4u, &p) != SUPERFRIENDO_OK) fail_exit("alloc.status", "observation advance failed");
    if (superfriendo_set_input(m, 0u, 0x0003u, p.ticks) != SUPERFRIENDO_OK) fail_exit("alloc.status", "observation set_input failed");
    if (superfriendo_read_video(m, &vd, NULL, 0u, &needed) != SUPERFRIENDO_OK || needed > sizeof vbuf ||
        superfriendo_read_video(m, &vd, vbuf, needed, &needed) != SUPERFRIENDO_OK) {
      fail_exit("alloc.status", "observation video read failed");
    }
    if (superfriendo_read_audio(m, &ad, NULL, 0u, &needed) != SUPERFRIENDO_OK || needed > sizeof abuf ||
        superfriendo_read_audio(m, &ad, abuf, needed, &needed) != SUPERFRIENDO_OK) {
      fail_exit("alloc.status", "observation audio read failed");
    }
    if (!hook_same(&c0, &h)) {
      fail_exit("alloc.reads-allocate", "the machine called a hook after load: calls %" PRIu64 "->%" PRIu64 ", allocs %" PRIu64
                "->%" PRIu64 " (D-34: allocate only in create and load)",
                c0.calls, h.calls, c0.allocs, h.allocs);
    }
  }
  if (superfriendo_destroy(&m) != SUPERFRIENDO_OK || m != NULL) fail_exit("alloc.status", "observation destroy failed");
  alloc_balanced(&h, "after destroy in the observation run");
  printf("OBSERVED create=%" PRIu64 " load=%" PRIu64 " allocations; advance and reads allocate nothing\n", n_create, n_load);

  /* Step 2: create sweep. The n-th allocation inside create fails. */
  for (n = 1u; n <= n_create; n++) {
    uint64_t inj0;
    hook before;
    const char *refusal = NULL;
    superfriendo_machine *out = NULL;
    hook_arm(&h, n);
    inj0 = h.injected;
    before = h;
    st = superfriendo_create("diag-l0", &al, &out, &refusal);
    if (h.injected != inj0 + 1u) {
      if (st == SUPERFRIENDO_OK) (void)superfriendo_destroy(&out);
      fail_exit("alloc.no-failure-observed", "create ordinal %" PRIu64 " was not failed by the hook (status %s)", n,
                superfriendo_status_name(st));
    }
    if (st != SUPERFRIENDO_RESOURCE_EXHAUSTED || out != NULL || refusal != NULL) {
      fail_exit("alloc.status", "create ordinal %" PRIu64 ": status %s out=%p", n, superfriendo_status_name(st), (void *)out);
    }
    if (h.live_bytes != before.live_bytes || h.allocs != before.allocs || h.frees != before.frees) {
      fail_exit("alloc.leak", "create ordinal %" PRIu64 " changed the allocator balance: live %" PRIu64 "->%" PRIu64, n,
                before.live_bytes, h.live_bytes);
    }
    alloc_balanced(&h, "after a failed create");
    printf("ORDINAL create %" PRIu64 " ok\n", n);
  }

  /* Step 3: load sweep. The n-th allocation inside a SECOND load fails; the session must stay
   * byte-identical to a twin that never saw the call. */
  for (n = 1u; n <= n_load; n++) {
    hook hb;
    hook before;
    uint64_t inj0;
    superfriendo_machine *a;
    superfriendo_machine *b;
    const char *refusal = NULL;
    hook_init(&h, mode);
    hook_init(&hb, HOOK_COUNTING);
    a = make_session(&h, good, good_size);
    b = make_session(&hb, good, good_size);
    advance_twins(a, b, 8u, 4u, "alloc.session-changed", "before the failed load");
    hook_arm(&h, n);
    inj0 = h.injected;
    before = h;
    st = superfriendo_load(a, good, good_size, SEED, &refusal);
    if (h.injected != inj0 + 1u) {
      fail_exit("alloc.no-failure-observed", "load ordinal %" PRIu64 " was not failed by the hook (status %s)", n,
                superfriendo_status_name(st));
    }
    if (st != SUPERFRIENDO_RESOURCE_EXHAUSTED || refusal != NULL) {
      fail_exit("alloc.status", "load ordinal %" PRIu64 ": status %s refusal %s", n, superfriendo_status_name(st),
                refusal != NULL ? refusal : "(null)");
    }
    if (h.live_bytes != before.live_bytes || h.allocs != before.allocs || h.frees != before.frees) {
      fail_exit("alloc.leak", "load ordinal %" PRIu64 " changed the allocator balance: live %" PRIu64 "->%" PRIu64
                ", allocs %" PRIu64 "->%" PRIu64, n, before.live_bytes, h.live_bytes, before.allocs, h.allocs);
    }
    hook_arm(&h, 0u);
    advance_twins(a, b, 8u, 4u, "alloc.session-changed", "after the failed load");
    destroy_checked(&a, &h, "alloc.leak");
    destroy_checked(&b, &hb, "alloc.leak");
    printf("ORDINAL load %" PRIu64 " ok\n", n);
  }

  if (n_create + n_load == 0u) fail_exit("alloc.no-failure-observed", "create and load made no allocation, nothing was swept");
  printf("ALLOC-SWEEP ok create_ordinals=%" PRIu64 " load_ordinals=%" PRIu64 " live_bytes=0\n", n_create, n_load);
  if (g_expect_fail != NULL) {
    fail_exit("alloc.expected-failure-absent", "--expect-fail %s was given but the sweep passed", g_expect_fail);
  }
  return 0;
}

/* ====================================================================== lifecycle cases ==== */

static const char *g_case = "?";

static _Noreturn void case_fail(const char *what, int line) {
  char token[96];
  snprintf(token, sizeof token, "contract.%s", g_case);
  fail_exit(token, "line %d: %s", line, what);
}

#define CHECK(c)                              \
  do {                                        \
    if (!(c)) case_fail(#c, __LINE__);        \
  } while (0)

#define SENTINEL_BYTE 0xC3u
#define SENT(x) memset(&(x), SENTINEL_BYTE, sizeof(x))

static int is_filled(const void *p, size_t n, uint8_t v) {
  const uint8_t *b = (const uint8_t *)p;
  size_t i;
  for (i = 0u; i < n; i++) {
    if (b[i] != v) return 0;
  }
  return 1;
}

#define UNTOUCHED(x) is_filled(&(x), sizeof(x), SENTINEL_BYTE)

static _Alignas(16) unsigned char g_sentinel_object[16];

static superfriendo_machine *new_machine(hook *h) {
  superfriendo_allocator al = mk_alloc(h);
  superfriendo_machine *m = NULL;
  CHECK(superfriendo_create("diag-l0", &al, &m, NULL) == SUPERFRIENDO_OK);
  CHECK(m != NULL);
  return m;
}

static superfriendo_machine *new_loaded(hook *h, const uint8_t *c, uint32_t n) {
  superfriendo_machine *m = new_machine(h);
  CHECK(superfriendo_load(m, c, n, SEED, NULL) == SUPERFRIENDO_OK);
  return m;
}

static void finish(superfriendo_machine **m, hook *h) {
  CHECK(superfriendo_destroy(m) == SUPERFRIENDO_OK);
  CHECK(*m == NULL);
  CHECK(h->live_bytes == 0u && h->allocs == h->frees && h->free_size_mismatches == 0u && hook_active_ptrs(h) == 0u);
}

/* ---- S0 public-boundary contract cases ---- */

static superfriendo_machine *new_s0_machine(hook *h) {
  superfriendo_allocator al = mk_alloc(h);
  superfriendo_machine *m = NULL;
  superfriendo_status st = superfriendo_create("s0-ntsc-lorom", &al, &m, NULL);
  if (st != SUPERFRIENDO_OK || m == NULL) fail_exit("s0.assertions", "S0 create returned %s", superfriendo_status_name(st));
  return m;
}

static superfriendo_machine *new_s0_loaded(hook *h, const uint8_t *bytes, uint32_t size) {
  superfriendo_machine *m = new_s0_machine(h);
  superfriendo_status st = superfriendo_load(m, bytes, size, SEED, NULL);
  if (st != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 load returned %s", superfriendo_status_name(st));
  return m;
}

static superfriendo_machine *new_s0_seed_loaded(hook *h, const uint8_t *bytes, uint32_t size, uint64_t seed) {
  superfriendo_machine *m = new_s0_machine(h);
  superfriendo_status st = superfriendo_load(m, bytes, size, seed, NULL);
  if (st != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 load returned %s", superfriendo_status_name(st));
  return m;
}

static void s0_finish(superfriendo_machine **m, hook *h) {
  superfriendo_status st = superfriendo_destroy(m);
  if (st != SUPERFRIENDO_OK || *m != NULL || h->live_bytes != 0u || h->allocs != h->frees ||
      h->free_size_mismatches != 0u || hook_active_ptrs(h) != 0u) {
    fail_exit("s0.assertions", "S0 destroy/free-size accounting failed: status=%s allocs=%" PRIu64
                               " frees=%" PRIu64 " live=%" PRIu64 " size_mismatches=%" PRIu64
                               " active=%" PRIu32,
              superfriendo_status_name(st), h->allocs, h->frees, h->live_bytes, h->free_size_mismatches,
              hook_active_ptrs(h));
  }
}

static void s0_queue_test_pad(superfriendo_machine *m) {
  superfriendo_status st = superfriendo_set_input(m, 0u, 0x0A52u, 47352u);
  if (st != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 test input queue returned %s", superfriendo_status_name(st));
}

static int s0_progress_equal(const superfriendo_progress *a, const superfriendo_progress *b) {
  return a->ticks == b->ticks && a->frames == b->frames && a->events_applied == b->events_applied &&
         a->latch_xor == b->latch_xor && a->scratch_lo == b->scratch_lo && a->scratch_hi == b->scratch_hi &&
         a->audio_samples_total == b->audio_samples_total && a->time_consumed == b->time_consumed;
}

static void s0_read_report(const superfriendo_machine *m, uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES]) {
  uint32_t needed = 0xDEADBEEFu;
  superfriendo_status st = superfriendo_read_report(m, NULL, 0u, &needed);
  if (st != SUPERFRIENDO_OK || needed != SUPERFRIENDO_S0_REPORT_BYTES) {
    fail_exit("s0.assertions", "S0 report query returned %s / %" PRIu32, superfriendo_status_name(st), needed);
  }
  needed = 0xDEADBEEFu;
  st = superfriendo_read_report(m, report, SUPERFRIENDO_S0_REPORT_BYTES, &needed);
  if (st != SUPERFRIENDO_OK || needed != SUPERFRIENDO_S0_REPORT_BYTES) {
    fail_exit("s0.assertions", "S0 report copy returned %s / %" PRIu32, superfriendo_status_name(st), needed);
  }
}

static int s0_video_desc_equal(const superfriendo_video_desc *a, const superfriendo_video_desc *b) {
  return a->width == b->width && a->height == b->height && a->format == b->format && a->stride == b->stride &&
         a->field == b->field && a->region == b->region && a->time_consumed == b->time_consumed;
}

/* Compare caller-visible machine observations after equal work, including the actual guest-owned
 * WRAM report and independently counted silent S0 sample chunks. */
static void s0_advance_twins(superfriendo_machine *a, superfriendo_machine *b, uint64_t units, const char *where) {
  superfriendo_progress pa;
  superfriendo_progress pb;
  superfriendo_video_desc va;
  superfriendo_video_desc vb;
  superfriendo_audio_desc aa;
  superfriendo_audio_desc ab;
  uint8_t ra[SUPERFRIENDO_S0_REPORT_BYTES];
  uint8_t rb[SUPERFRIENDO_S0_REPORT_BYTES];
  uint8_t *video_a = NULL;
  uint8_t *video_b = NULL;
  uint8_t audio_a[8192];
  uint8_t audio_b[8192];
  uint32_t video_na = 0xDEADBEEFu;
  uint32_t video_nb = 0xDEADBEEFu;
  uint32_t video_copy_a = 0xDEADBEEFu;
  uint32_t video_copy_b = 0xDEADBEEFu;
  uint32_t na = 0xDEADBEEFu;
  uint32_t nb = 0xDEADBEEFu;
  uint32_t copy_a = 0xDEADBEEFu;
  uint32_t copy_b = 0xDEADBEEFu;
  uint64_t samples_a;
  uint64_t samples_b;
  uint64_t start_a;
  uint64_t start_b;
  uint64_t bytes_a;
  uint64_t bytes_b;
  uint32_t i;
  superfriendo_status sa = superfriendo_advance(a, units, &pa);
  superfriendo_status sb = superfriendo_advance(b, units, &pb);
  if (sa != SUPERFRIENDO_OK || sb != SUPERFRIENDO_OK || !s0_progress_equal(&pa, &pb)) {
    fail_exit("s0.assertions", "%s: progress differs after equal S0 advance (%s/%s, ticks=%" PRIu64 "/%" PRIu64 ")",
              where, superfriendo_status_name(sa), superfriendo_status_name(sb), pa.ticks, pb.ticks);
  }
  memset(&va, SENTINEL_BYTE, sizeof va);
  memset(&vb, SENTINEL_BYTE, sizeof vb);
  sa = superfriendo_read_video(a, &va, NULL, 0u, &video_na);
  sb = superfriendo_read_video(b, &vb, NULL, 0u, &video_nb);
  if (sa != sb || video_na != video_nb || !s0_video_desc_equal(&va, &vb) ||
      (sa != SUPERFRIENDO_OK && sa != SUPERFRIENDO_BAD_STATE)) {
    fail_exit("s0.view-state", "%s: video query status, descriptor, or size differed (%s/%s, bytes=%" PRIu32 "/%" PRIu32 ")",
              where, superfriendo_status_name(sa), superfriendo_status_name(sb), video_na, video_nb);
  }
  if (sa == SUPERFRIENDO_OK) {
    if (video_na == 0u || video_na > 1024u * 1024u) {
      fail_exit("s0.view-state", "%s: implausible S0 video copy size %" PRIu32, where, video_na);
    }
    video_a = (uint8_t *)malloc(video_na);
    video_b = (uint8_t *)malloc(video_nb);
    if (video_a == NULL || video_b == NULL) fail_exit("s0.assertions", "%s: test video allocation failed", where);
    memset(video_a, SENTINEL_BYTE, video_na);
    memset(video_b, SENTINEL_BYTE, video_nb);
    sa = superfriendo_read_video(a, &va, video_a, video_na, &video_copy_a);
    sb = superfriendo_read_video(b, &vb, video_b, video_nb, &video_copy_b);
    if (strcmp(where, "stream-alias-control") == 0 && video_na != 0u) video_a[0] ^= 1u;
    if (sa != SUPERFRIENDO_OK || sb != SUPERFRIENDO_OK || video_copy_a != video_na || video_copy_b != video_nb ||
        !s0_video_desc_equal(&va, &vb) || memcmp(video_a, video_b, video_na) != 0) {
      fail_exit("s0.view-state", "%s: video copy status, descriptor, size, or raw bytes differed", where);
    }
  }
  s0_read_report(a, ra);
  s0_read_report(b, rb);
  if (memcmp(ra, rb, sizeof ra) != 0) fail_exit("s0.assertions", "%s: actual WRAM reports differ", where);
  sa = superfriendo_read_audio(a, &aa, NULL, 0u, &na);
  sb = superfriendo_read_audio(b, &ab, NULL, 0u, &nb);
  samples_a = s0_audio_reference_total(pa.ticks);
  samples_b = s0_audio_reference_total(pb.ticks);
  start_a = s0_audio_reference_total(pa.ticks - pa.time_consumed);
  start_b = s0_audio_reference_total(pb.ticks - pb.time_consumed);
  if (samples_a < start_a || samples_b < start_b) {
    fail_exit("s0.audio-count", "%s: independent audio total regressed", where);
  }
  bytes_a = (samples_a - start_a) * 4u;
  bytes_b = (samples_b - start_b) * 4u;
  if (sa != SUPERFRIENDO_OK || sb != SUPERFRIENDO_OK || bytes_a > sizeof audio_a || bytes_b > sizeof audio_b ||
      na != bytes_a || nb != bytes_b || pa.audio_samples_total != samples_a || pb.audio_samples_total != samples_b ||
      aa.rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ || ab.rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ || aa.channels != 2u || ab.channels != 2u ||
      aa.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO || ab.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO ||
      aa.samples != samples_a - start_a || ab.samples != samples_b - start_b ||
      aa.time_consumed != pa.time_consumed || ab.time_consumed != pb.time_consumed) {
    fail_exit("s0.audio-count", "%s: audio descriptors differ from the independent actual-interval count", where);
  }
  sa = superfriendo_read_audio(a, &aa, audio_a, na, &copy_a);
  sb = superfriendo_read_audio(b, &ab, audio_b, nb, &copy_b);
  if (sa != SUPERFRIENDO_OK || sb != SUPERFRIENDO_OK || copy_a != na || copy_b != nb ||
      memcmp(audio_a, audio_b, copy_a) != 0) {
    fail_exit("s0.audio-count", "%s: equal S0 advances returned different audio bytes", where);
  }
  for (i = 0u; i < copy_a; i++) {
    if (audio_a[i] != 0u) fail_exit("s0.audio-nonsilent", "%s: silent S0 byte %" PRIu32 " was nonzero", where, i);
  }

  /* Poison caller-owned observation buffers and re-read before the next advance. This detects
   * accidental aliasing between copied output and retained machine state. */
  memset(ra, SENTINEL_BYTE, sizeof ra);
  s0_read_report(a, ra);
  if (memcmp(ra, rb, sizeof ra) != 0) fail_exit("s0.assertions", "%s: report depended on a caller buffer", where);
  memset(audio_a, SENTINEL_BYTE, copy_a);
  if (superfriendo_read_audio(a, &aa, audio_a, na, &copy_a) != SUPERFRIENDO_OK || copy_a != na || memcmp(audio_a, audio_b, na) != 0) {
    fail_exit("s0.audio-count", "%s: audio depended on a caller buffer", where);
  }
  if (video_a != NULL) {
    memset(video_a, SENTINEL_BYTE, video_na);
    if (superfriendo_read_video(a, &va, video_a, video_na, &video_copy_a) != SUPERFRIENDO_OK || video_copy_a != video_na ||
        memcmp(video_a, video_b, video_na) != 0) {
      fail_exit("s0.view-state", "%s: video depended on a caller buffer", where);
    }
  }
  free(video_a);
  free(video_b);
}

static void s0_expect_report(const uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES], uint16_t verdict, uint16_t failure_bits,
                             const char *where) {
  if (report[0] != SUPERFRIENDO_S0_REPORT_VERSION || report_u16le(report, 1u) != verdict ||
      report_u16le(report, 3u) != failure_bits) {
    fail_exit("s0.assertions", "%s: unexpected guest WRAM report v%u %04" PRIx32 "/%04" PRIx32, where,
              report[0], report_u16le(report, 1u), report_u16le(report, 3u));
  }
  if (report_u16le(report, 5u) != 0x0A52u || report_u16le(report, 7u) != 0x0A52u || report[15] != 1u) {
    fail_exit("s0.assertions", "%s: manual/auto input captures or DMA PPU completion result differed", where);
  }
  if (report_u16le(report, 9u) != 2u || report_u16le(report, 11u) != 1u || report_u16le(report, 13u) != 1u) {
    fail_exit("s0.assertions", "%s: guest NMI/IRQ report is not one each in NMI-first order", where);
  }
}

static void s0_case_report_before_load(void) {
  hook h;
  superfriendo_machine *m;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  uint32_t needed = 0xDEADBEEFu;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_machine(&h);
  memset(report, SENTINEL_BYTE, sizeof report);
  if (superfriendo_read_report(m, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE || needed != 0xDEADBEEFu ||
      superfriendo_read_report(m, report, sizeof report, &needed) != SUPERFRIENDO_BAD_STATE || needed != 0xDEADBEEFu ||
      !is_filled(report, sizeof report, SENTINEL_BYTE)) {
    fail_exit("s0.assertions", "report before load changed caller outputs or returned the wrong status");
  }
  s0_finish(&m, &h);
}

static void s0_case_report_size_query(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint32_t needed = 0xDEADBEEFu;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 10000u, &(superfriendo_progress){0}) != SUPERFRIENDO_OK ||
      superfriendo_read_report(m, NULL, 0u, &needed) != SUPERFRIENDO_OK || needed != SUPERFRIENDO_S0_REPORT_BYTES) {
    fail_exit("s0.assertions", "report size query did not publish exactly the fixed report size");
  }
  s0_finish(&m, &h);
}

static void s0_case_report_null_capacity(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint32_t needed = 0xDEADBEEFu;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 10000u, &(superfriendo_progress){0}) != SUPERFRIENDO_OK ||
      superfriendo_read_report(m, NULL, 1u, &needed) != SUPERFRIENDO_INVALID_ARGUMENT || needed != 0xDEADBEEFu) {
    fail_exit("s0.assertions", "null report buffer with capacity did not preserve needed");
  }
  s0_finish(&m, &h);
}

static void s0_case_report_undersized(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  uint32_t needed = 0xDEADBEEFu;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 10000u, &(superfriendo_progress){0}) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 advance failed");
  memset(report, SENTINEL_BYTE, sizeof report);
  if (superfriendo_read_report(m, report, SUPERFRIENDO_S0_REPORT_BYTES - 1u, &needed) != SUPERFRIENDO_BUFFER_TOO_SMALL ||
      needed != SUPERFRIENDO_S0_REPORT_BYTES || !is_filled(report, sizeof report, SENTINEL_BYTE)) {
    fail_exit("s0.assertions", "undersized report copy did not report size while preserving buffer");
  }
  s0_finish(&m, &h);
}

static void s0_case_report_idempotent(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint8_t first[SUPERFRIENDO_S0_REPORT_BYTES];
  uint8_t second[SUPERFRIENDO_S0_REPORT_BYTES];
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 10000u, &(superfriendo_progress){0}) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 advance failed");
  s0_read_report(m, first);
  s0_read_report(m, second);
  if (memcmp(first, second, sizeof first) != 0) fail_exit("s0.assertions", "repeated report reads were not idempotent");
  s0_finish(&m, &h);
}

static void s0_case_wram_before_load(void) {
  hook h;
  superfriendo_machine *m;
  uint8_t buf[4];
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_machine(&h);
  memset(buf, SENTINEL_BYTE, sizeof buf);
  if (superfriendo_read_wram(m, 0u, buf, sizeof buf) != SUPERFRIENDO_BAD_STATE || !is_filled(buf, sizeof buf, SENTINEL_BYTE)) {
    fail_exit("s0.assertions", "wram read before load changed the buffer or returned the wrong status");
  }
  s0_finish(&m, &h);
}

static void s0_case_wram_bounds(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  uint8_t win[SUPERFRIENDO_S0_REPORT_BYTES];
  uint8_t buf[4];
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 200000u, &(superfriendo_progress){0}) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 advance failed");
  s0_read_report(m, report);
  /* the report block is WRAM $7E:1F00, so a WRAM window at offset 0x1F00 must equal it */
  if (superfriendo_read_wram(m, 0x1F00u, win, sizeof win) != SUPERFRIENDO_OK || memcmp(win, report, sizeof win) != 0) {
    fail_exit("s0.assertions", "wram window at 0x1F00 differs from the guest report");
  }
  memset(buf, SENTINEL_BYTE, sizeof buf);
  if (superfriendo_read_wram(m, SUPERFRIENDO_S0_WRAM_BYTES - 4u, buf, 4u) != SUPERFRIENDO_OK) {
    fail_exit("s0.assertions", "wram read of the last four bytes was refused");
  }
  memset(buf, SENTINEL_BYTE, sizeof buf);
  if (superfriendo_read_wram(m, SUPERFRIENDO_S0_WRAM_BYTES - 3u, buf, 4u) != SUPERFRIENDO_INVALID_ARGUMENT ||
      superfriendo_read_wram(m, SUPERFRIENDO_S0_WRAM_BYTES, buf, 1u) != SUPERFRIENDO_INVALID_ARGUMENT ||
      superfriendo_read_wram(m, 0xFFFFFFFFu, buf, 4u) != SUPERFRIENDO_INVALID_ARGUMENT ||
      superfriendo_read_wram(m, 0u, buf, 0u) != SUPERFRIENDO_INVALID_ARGUMENT ||
      superfriendo_read_wram(m, 0u, NULL, 4u) != SUPERFRIENDO_INVALID_ARGUMENT ||
      superfriendo_read_wram(NULL, 0u, buf, 4u) != SUPERFRIENDO_INVALID_ARGUMENT ||
      !is_filled(buf, sizeof buf, SENTINEL_BYTE)) {
    fail_exit("s0.assertions", "wram read accepted a bad range or argument, or touched the buffer");
  }
  s0_finish(&m, &h);
}

static void s0_case_unloaded_lifecycle(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress progress;
  superfriendo_video_desc video;
  superfriendo_audio_desc audio;
  uint32_t needed = 0xDEADBEEFu;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_machine(&h);
  SENT(progress);
  if (superfriendo_advance(m, 1u, &progress) != SUPERFRIENDO_BAD_STATE || !UNTOUCHED(progress)) {
    fail_exit("s0.assertions", "advance before S0 load changed progress or returned the wrong status");
  }
  SENT(video);
  needed = 0xDEADBEEFu;
  if (superfriendo_read_video(m, &video, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE || !UNTOUCHED(video) ||
      needed != 0xDEADBEEFu) {
    fail_exit("s0.assertions", "video read before S0 load changed outputs or returned the wrong status");
  }
  SENT(audio);
  needed = 0xDEADBEEFu;
  if (superfriendo_read_audio(m, &audio, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE || !UNTOUCHED(audio) ||
      needed != 0xDEADBEEFu) {
    fail_exit("s0.assertions", "audio read before S0 load changed outputs or returned the wrong status");
  }
  if (superfriendo_load(m, good, size, SEED, NULL) != SUPERFRIENDO_OK || superfriendo_advance(m, 1u, &progress) != SUPERFRIENDO_OK ||
      progress.ticks == 0u) {
    fail_exit("s0.assertions", "S0 load/advance after pre-load refusals did not work");
  }
  SENT(video);
  needed = 0xDEADBEEFu;
  if (superfriendo_read_video(m, &video, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE || !UNTOUCHED(video) ||
      needed != 0xDEADBEEFu) {
    fail_exit("s0.assertions", "S0 video became readable before the first completed frame");
  }
  s0_finish(&m, &h);
}

static void s0_case_advance_null_output(const uint8_t *good, uint32_t size) {
  hook ha;
  hook hb;
  hook before;
  superfriendo_machine *a;
  superfriendo_machine *b;
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = new_s0_loaded(&ha, good, size);
  b = new_s0_loaded(&hb, good, size);
  s0_queue_test_pad(a);
  s0_queue_test_pad(b);
  s0_advance_twins(a, b, 10000u, "before null progress output");
  before = ha;
  if (superfriendo_advance(a, 1u, NULL) != SUPERFRIENDO_INVALID_ARGUMENT || !hook_same(&before, &ha)) {
    fail_exit("s0.assertions", "null S0 progress output was not refused without allocator changes");
  }
  s0_advance_twins(a, b, 1u, "after null progress output");
  s0_advance_twins(a, b, 90000u, "continued after null progress output");
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

static void s0_case_video_copy_boundaries(const uint8_t *good, uint32_t size) {
  hook h;
  hook before_reads;
  superfriendo_machine *m;
  superfriendo_progress progress;
  superfriendo_video_desc queried;
  superfriendo_video_desc desc;
  uint32_t needed = 0xDEADBEEFu;
  uint32_t copied = 0xDEADBEEFu;
  uint8_t *video;
  uint8_t *repeat;
  superfriendo_status st;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 100000u, &progress) != SUPERFRIENDO_OK || progress.frames == 0u) {
    fail_exit("s0.assertions", "S0 did not complete a frame for video copy-out checks");
  }
  SENT(queried);
  if (superfriendo_read_video(m, &queried, NULL, 0u, &needed) != SUPERFRIENDO_OK || needed == 0u ||
      queried.width == 0u || queried.height == 0u || queried.stride != queried.width * 2u ||
      queried.format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE || queried.field != SUPERFRIENDO_VIDEO_FIELD_NONINTERLACED ||
      queried.region != SUPERFRIENDO_VIDEO_REGION_NTSC || needed != queried.stride * queried.height ||
      needed > 1024u * 1024u) {
    fail_exit("s0.view-state", "S0 video size query returned an invalid public descriptor or size");
  }
  video = (uint8_t *)malloc(needed);
  repeat = (uint8_t *)malloc(needed);
  if (video == NULL || repeat == NULL) fail_exit("s0.assertions", "video test buffers could not be allocated");
  memset(video, SENTINEL_BYTE, needed);
  memset(repeat, SENTINEL_BYTE, needed);
  before_reads = h;
  SENT(desc);
  needed = 0xDEADBEEFu;
  st = superfriendo_read_video(m, &desc, NULL, 1u, &needed);
  if (st != SUPERFRIENDO_INVALID_ARGUMENT || !UNTOUCHED(desc) || needed != 0xDEADBEEFu) {
    fail_exit("s0.view-state", "null S0 video buffer with capacity changed a sentinel or returned the wrong status");
  }
  SENT(desc);
  needed = 0xDEADBEEFu;
  st = superfriendo_read_video(m, &desc, video, queried.stride * queried.height - 1u, &needed);
  if (st != SUPERFRIENDO_BUFFER_TOO_SMALL || needed != queried.stride * queried.height || !UNTOUCHED(desc) ||
      !is_filled(video, queried.stride * queried.height, SENTINEL_BYTE)) {
    fail_exit("s0.view-state", "undersized S0 video copy changed its descriptor or buffer sentinel");
  }
  copied = 0xDEADBEEFu;
  if (superfriendo_read_video(m, &desc, video, needed, &copied) != SUPERFRIENDO_OK || copied != needed ||
      !s0_video_desc_equal(&queried, &desc)) {
    fail_exit("s0.view-state", "exact S0 video copy did not return its queried descriptor and size");
  }
  if (superfriendo_read_video(m, &desc, repeat, copied, &needed) != SUPERFRIENDO_OK || needed != copied ||
      !s0_video_desc_equal(&queried, &desc) || memcmp(video, repeat, copied) != 0) {
    fail_exit("s0.view-state", "repeated S0 video copies changed descriptor or raw bytes");
  }
  if (!hook_same(&before_reads, &h)) fail_exit("s0.assertions", "S0 video copy-out called the machine allocator");
  free(video);
  free(repeat);
  s0_finish(&m, &h);
}

static void s0_case_audio_copy_boundaries(const uint8_t *good, uint32_t size) {
  hook h;
  hook before_reads;
  superfriendo_machine *m;
  superfriendo_progress progress;
  superfriendo_audio_desc queried;
  superfriendo_audio_desc desc;
  uint8_t audio[8192];
  uint8_t repeat[8192];
  uint32_t needed = 0xDEADBEEFu;
  uint32_t copied = 0xDEADBEEFu;
  uint64_t samples;
  uint64_t start;
  uint32_t i;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 100000u, &progress) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 advance failed for audio copy-out checks");
  samples = s0_audio_reference_total(progress.ticks);
  start = s0_audio_reference_total(progress.ticks - progress.time_consumed);
  SENT(queried);
  if (superfriendo_read_audio(m, &queried, NULL, 0u, &needed) != SUPERFRIENDO_OK || samples < start || samples == start ||
      needed != (samples - start) * 4u || queried.samples != samples - start ||
      queried.rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ || queried.channels != 2u ||
      queried.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO || queried.time_consumed != progress.time_consumed ||
      needed > sizeof audio) {
    fail_exit("s0.audio-count", "S0 audio size query did not match the independent silent-count interval");
  }
  memset(audio, SENTINEL_BYTE, sizeof audio);
  memset(repeat, SENTINEL_BYTE, sizeof repeat);
  before_reads = h;
  SENT(desc);
  needed = 0xDEADBEEFu;
  if (superfriendo_read_audio(m, &desc, NULL, 1u, &needed) != SUPERFRIENDO_INVALID_ARGUMENT || !UNTOUCHED(desc) ||
      needed != 0xDEADBEEFu) {
    fail_exit("s0.audio-count", "null S0 audio buffer with capacity changed a sentinel or returned the wrong status");
  }
  SENT(desc);
  needed = 0xDEADBEEFu;
  if (superfriendo_read_audio(m, &desc, audio, queried.samples * 4u - 1u, &needed) != SUPERFRIENDO_BUFFER_TOO_SMALL ||
      needed != queried.samples * 4u || !UNTOUCHED(desc) || !is_filled(audio, needed, SENTINEL_BYTE)) {
    fail_exit("s0.audio-count", "undersized S0 audio copy changed its descriptor or buffer sentinel");
  }
  copied = 0xDEADBEEFu;
  if (superfriendo_read_audio(m, &desc, audio, needed, &copied) != SUPERFRIENDO_OK || copied != needed ||
      desc.rate != queried.rate || desc.channels != queried.channels || desc.format != queried.format ||
      desc.samples != queried.samples || desc.time_consumed != queried.time_consumed) {
    fail_exit("s0.audio-count", "exact S0 audio copy did not return its queried descriptor and size");
  }
  if (superfriendo_read_audio(m, &desc, repeat, copied, &needed) != SUPERFRIENDO_OK || needed != copied ||
      memcmp(audio, repeat, copied) != 0) {
    fail_exit("s0.audio-count", "repeated S0 audio copies changed raw bytes");
  }
  for (i = 0u; i < copied; i++) if (audio[i] != 0u) fail_exit("s0.audio-nonsilent", "counted-silent S0 byte was nonzero");
  if (!hook_same(&before_reads, &h)) fail_exit("s0.assertions", "S0 audio copy-out called the machine allocator");
  s0_finish(&m, &h);
}

static void s0_case_audio_zero_length_null(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress progress;
  superfriendo_audio_desc desc;
  uint32_t needed = 0xDEADBEEFu;
  uint8_t byte = SENTINEL_BYTE;
  uint64_t samples;
  uint64_t start;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 1u, &progress) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "S0 one-clock advance failed");
  samples = s0_audio_reference_total(progress.ticks);
  start = s0_audio_reference_total(progress.ticks - progress.time_consumed);
  SENT(desc);
  if (samples != start || superfriendo_read_audio(m, &desc, NULL, 0u, &needed) != SUPERFRIENDO_OK || needed != 0u ||
      desc.samples != 0u || desc.rate != SUPERFRIENDO_S0_AUDIO_RATE_HZ || desc.channels != 2u ||
      desc.format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO) {
    fail_exit("s0.audio-count", "zero-sample S0 NULL size query was not a valid empty chunk");
  }
  SENT(desc);
  needed = 0xDEADBEEFu;
  if (superfriendo_read_audio(m, &desc, NULL, 1u, &needed) != SUPERFRIENDO_INVALID_ARGUMENT || !UNTOUCHED(desc) ||
      needed != 0xDEADBEEFu) {
    fail_exit("s0.audio-count", "zero-sample S0 NULL buffer with positive capacity changed outputs");
  }
  needed = 0xDEADBEEFu;
  if (superfriendo_read_audio(m, &desc, &byte, 0u, &needed) != SUPERFRIENDO_OK || needed != 0u || desc.samples != 0u ||
      byte != SENTINEL_BYTE) {
    fail_exit("s0.audio-count", "zero-byte S0 exact copy failed or changed the caller's sentinel byte");
  }
  s0_finish(&m, &h);
}

static void s0_case_refusal(const uint8_t *good, uint32_t good_size, const uint8_t *bad, uint32_t bad_size,
                            const char *expected_id, const char *name) {
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  hook before;
  const char *refusal = NULL;
  superfriendo_status st;
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = new_s0_loaded(&ha, good, good_size);
  b = new_s0_loaded(&hb, good, good_size);
  s0_queue_test_pad(a);
  s0_queue_test_pad(b);
  s0_advance_twins(a, b, 10000u, "before refused reload");
  before = ha;
  st = superfriendo_load(a, bad, bad_size, SEED, &refusal);
  if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, expected_id) != 0) {
    fail_exit("s0.assertions", "%s: status=%s refusal=%s expected=%s", name, superfriendo_status_name(st),
              refusal != NULL ? refusal : "(null)", expected_id);
  }
  if (!hook_same(&before, &ha)) fail_exit("s0.assertions", "%s: rejected content called the allocator", name);
  s0_advance_twins(a, b, 10000u, name);
  s0_advance_twins(a, b, 90000u, "continuation after refused content");
  {
    uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
    s0_read_report(a, report);
    s0_expect_report(report, 0x600Du, 0u, "continuation after refused content");
  }
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

static void s0_case_state_change_control(const uint8_t *good, uint32_t good_size, const uint8_t *other,
                                        uint32_t other_size) {
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = new_s0_loaded(&ha, good, good_size);
  b = new_s0_loaded(&hb, good, good_size);
  s0_queue_test_pad(a);
  s0_queue_test_pad(b);
  if (superfriendo_load(a, other, other_size, SEED, NULL) != SUPERFRIENDO_OK)
    fail_exit("s0.assertions", "state-change control replacement load failed");
  s0_advance_twins(a, b, 90000u, "state-change-control");
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

static void s0_case_instance_isolation(const uint8_t *good, uint32_t good_size, const uint8_t *other,
                                      uint32_t other_size) {
  hook ha;
  hook hb;
  hook hr;
  superfriendo_machine *a;
  superfriendo_machine *b;
  superfriendo_machine *b_reference;
  superfriendo_progress p;
  uint8_t report_a[SUPERFRIENDO_S0_REPORT_BYTES];
  uint8_t report_b[SUPERFRIENDO_S0_REPORT_BYTES];
  uint32_t input_a = 0x0A52u;
  uint32_t input_b = 0x0357u;
  const uint64_t seed_b = 0xFEDCBA9876543210ull;

  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  hook_init(&hr, HOOK_COUNTING);
  a = new_s0_seed_loaded(&ha, good, good_size, SEED);
  b = new_s0_seed_loaded(&hb, other, other_size, seed_b);
  b_reference = new_s0_seed_loaded(&hr, other, other_size, seed_b);
  if (superfriendo_set_input(a, 0u, input_a, 47352u) != SUPERFRIENDO_OK ||
      superfriendo_set_input(b, 0u, input_b, 52000u) != SUPERFRIENDO_OK ||
      superfriendo_set_input(b_reference, 0u, input_b, 52000u) != SUPERFRIENDO_OK) {
    fail_exit("s0.assertions", "interleaved instances rejected deterministic input");
  }
  input_a = 0u;
  input_b = 0u; /* superfriendo_set_input stores the values and timestamps, not pointers to caller storage. */

  if (superfriendo_advance(a, 18001u, &p) != SUPERFRIENDO_OK || p.time_consumed < 18001u) {
    fail_exit("s0.assertions", "instance A failed its first unequal advance");
  }
  s0_advance_twins(b, b_reference, 7001u, "instance B after A advance 1");
  if (superfriendo_advance(a, 24003u, &p) != SUPERFRIENDO_OK || p.time_consumed < 24003u) {
    fail_exit("s0.assertions", "instance A failed its second unequal advance");
  }
  s0_advance_twins(b, b_reference, 19003u, "instance B after A advance 2");
  if (superfriendo_advance(a, 48000u, &p) != SUPERFRIENDO_OK || p.time_consumed < 48000u) {
    fail_exit("s0.assertions", "instance A failed its final unequal advance");
  }
  s0_advance_twins(b, b_reference, 66000u, "instance B after A advance 3");

  s0_read_report(a, report_a);
  s0_expect_report(report_a, 0x600Du, 0u, "interleaved instance A");
  s0_read_report(b, report_b);
  if (memcmp(report_a, report_b, sizeof report_a) == 0) {
    fail_exit("s0.assertions", "interleaved instances with distinct content/input reported identical guest state");
  }
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
  s0_finish(&b_reference, &hr);
}

static void s0_case_fresh_repeat_poison(const uint8_t *good, uint32_t size) {
  static const uint64_t seeds[] = {0x22u, 0x38u, 0x4Au, 0x86u, 0x93u};
  /* One clock before each seed's first modeled auto-read start (derived independently from
   * poweron-v1 phase0 and the candidate 224*1364 + 384 schedule). */
  static const uint64_t input_at[] = {46246u, 51309u, 46621u, 44994u, 47907u};
  uint32_t n;
  for (n = 0u; n < (uint32_t)(sizeof seeds / sizeof seeds[0]); n++) {
    hook hp;
    hook hr;
    superfriendo_machine *poisoned;
    superfriendo_machine *reference;
    uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
    uint32_t input = 0x0A52u;
    hook_init(&hp, HOOK_COUNTING);
    hook_init(&hr, HOOK_COUNTING);
    hp.poison_allocations = 1;
    hp.poison_byte = (uint8_t)(0x5Au + n * 29u);
    poisoned = new_s0_seed_loaded(&hp, good, size, seeds[n]);
    reference = new_s0_seed_loaded(&hr, good, size, seeds[n]);
    if (superfriendo_set_input(poisoned, 0u, input, input_at[n]) != SUPERFRIENDO_OK ||
        superfriendo_set_input(reference, 0u, input, input_at[n]) != SUPERFRIENDO_OK) {
      fail_exit("s0.assertions", "fresh repeat seed %" PRIu32 " rejected the input event", n);
    }
    input = 0u;
    s0_advance_twins(poisoned, reference, 90000u, "fresh repeat with poisoned allocation");
    s0_read_report(poisoned, report);
    if (report_u16le(report, 1u) != 0x600Du || report_u16le(report, 3u) != 0u) {
      fail_exit("s0.assertions", "fresh repeat seed=%016" PRIx64 " report=%04" PRIx32 "/%04" PRIx32
                                " manual=%04" PRIx32 " auto=%04" PRIx32 " ppu=%u flags=%04" PRIx32
                                " nmi=%04" PRIx32 " irq=%04" PRIx32,
                seeds[n], report_u16le(report, 1u), report_u16le(report, 3u), report_u16le(report, 5u),
                report_u16le(report, 7u), report[15], report_u16le(report, 9u), report_u16le(report, 11u),
                report_u16le(report, 13u));
    }
    s0_expect_report(report, 0x600Du, 0u, "fresh repeat with poisoned allocation");
    s0_finish(&poisoned, &hp);
    s0_finish(&reference, &hr);
  }
}

static void s0_case_allocation_create(const uint8_t *good, uint32_t size, int skip_injection_control) {
  hook ha;
  hook hb;
  hook before;
  superfriendo_machine *a;
  superfriendo_machine *b;
  superfriendo_machine *out = (superfriendo_machine *)(void *)g_sentinel_object;
  const char *refusal = (const char *)(const void *)g_sentinel_object;
  superfriendo_allocator al;
  uint64_t injected;
  superfriendo_status st;
  hook_init(&ha, skip_injection_control ? HOOK_NEVER_FAIL : HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = new_s0_loaded(&ha, good, size);
  b = new_s0_loaded(&hb, good, size);
  s0_queue_test_pad(a);
  s0_queue_test_pad(b);
  s0_advance_twins(a, b, 10000u, "before injected create failure");
  al = mk_alloc(&ha);
  hook_arm(&ha, 1u);
  before = ha;
  injected = ha.injected;
  st = superfriendo_create("s0-ntsc-lorom", &al, &out, &refusal);
  if (st != SUPERFRIENDO_RESOURCE_EXHAUSTED || out != (superfriendo_machine *)(void *)g_sentinel_object ||
      refusal != (const char *)(const void *)g_sentinel_object || ha.injected != injected + 1u || ha.calls != 1u) {
    fail_exit("s0.assertions", "create failure injection was vacuous or changed out (status=%s out=%p injected=%" PRIu64 ")",
              superfriendo_status_name(st), (void *)out, ha.injected - injected);
  }
  if (ha.allocs != before.allocs || ha.frees != before.frees || ha.live_bytes != before.live_bytes ||
      ha.free_size_mismatches != before.free_size_mismatches) {
    fail_exit("s0.assertions", "failed create changed owned allocation accounting");
  }
  hook_arm(&ha, 0u);
  s0_advance_twins(a, b, 90000u, "after injected create failure");
  {
    uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
    s0_read_report(a, report);
    s0_expect_report(report, 0x600Du, 0u, "after injected create failure");
  }
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

static void s0_case_allocation_load(const uint8_t *good, uint32_t good_size, const uint8_t *replacement,
                                   uint32_t replacement_size, int skip_injection_control) {
  hook ha;
  hook hb;
  hook before;
  superfriendo_machine *a;
  superfriendo_machine *b;
  const char *refusal = (const char *)(const void *)g_sentinel_object;
  uint64_t injected;
  superfriendo_status st;
  hook_init(&ha, skip_injection_control ? HOOK_NEVER_FAIL : HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = new_s0_loaded(&ha, good, good_size);
  b = new_s0_loaded(&hb, good, good_size);
  s0_queue_test_pad(a);
  s0_queue_test_pad(b);
  s0_advance_twins(a, b, 10000u, "before injected load failure");
  hook_arm(&ha, 1u);
  before = ha;
  injected = ha.injected;
  st = superfriendo_load(a, replacement, replacement_size, SEED, &refusal);
  if (st != SUPERFRIENDO_RESOURCE_EXHAUSTED || refusal != (const char *)(const void *)g_sentinel_object ||
      ha.injected != injected + 1u || ha.calls != 1u) {
    fail_exit("s0.assertions", "load failure injection was vacuous or returned %s", superfriendo_status_name(st));
  }
  if (ha.allocs != before.allocs || ha.frees != before.frees || ha.live_bytes != before.live_bytes ||
      ha.free_size_mismatches != before.free_size_mismatches || hook_active_ptrs(&ha) != hook_active_ptrs(&before)) {
    fail_exit("s0.assertions", "failed load changed owned allocation accounting");
  }
  hook_arm(&ha, 0u);
  s0_advance_twins(a, b, 90000u, "after injected load failure");
  {
    uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
    s0_read_report(a, report);
    s0_expect_report(report, 0x600Du, 0u, "after injected load failure");
  }
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

static void s0_case_copy_immutability(uint8_t *good, uint32_t size) {
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = new_s0_loaded(&ha, good, size);
  b = new_s0_loaded(&hb, good, size);
  s0_queue_test_pad(a);
  s0_queue_test_pad(b);
  good[0] ^= 0xFFu;
  s0_advance_twins(a, b, 90000u, "after caller content mutation");
  s0_read_report(a, report);
  s0_expect_report(report, 0x600Du, 0u, "caller content mutation");
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

static void s0_case_successful_reload(const uint8_t *good, uint32_t good_size, const uint8_t *replacement,
                                    uint32_t replacement_size) {
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = new_s0_loaded(&ha, good, good_size);
  b = new_s0_loaded(&hb, good, good_size);
  if (superfriendo_load(a, replacement, replacement_size, SEED, NULL) != SUPERFRIENDO_OK ||
      superfriendo_load(b, replacement, replacement_size, SEED, NULL) != SUPERFRIENDO_OK || ha.frees != 1u || hb.frees != 1u) {
    fail_exit("s0.assertions", "successful replacement load did not free the old owned content exactly once");
  }
  s0_queue_test_pad(a);
  s0_queue_test_pad(b);
  s0_advance_twins(a, b, 90000u, "after successful replacement load");
  s0_read_report(a, report);
  s0_expect_report(report, 0xDEADu, 1u, "successful replacement load");
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

/* Plan 11-01 tracer through the installed header: the facade pair superfriendo_snapshot / superfriendo_restore. Machine A (seed 1) advances 100
 * chunks of 1364 master clocks and is snapshotted; the size query reports the hand-derived 528476 bytes (64 header + 528408
 * payload + 4 trailer) and the buffer begins 58 4B 51 53 02 00 00 00. Machine B (a different seed) restores it: the returned
 * progress equals A's last progress, B's snapshot equals A's byte for byte, and the three allocator counters do not move
 * during snapshot and restore. Negative control: one flipped payload bit is UNSUPPORTED with snapshot.crc, every output but
 * the refusal id is untouched, and B's snapshot is unchanged. Three further equal advances keep progress, video and audio
 * equal (s0_advance_twins) and the snapshots equal. The refusal ladder and the hostile-field cases are plan 11-02. */
static void s0_case_snapshot_roundtrip(const uint8_t *good, uint32_t size) {
  enum { SNAP_BYTES = 528476 };
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  superfriendo_progress pa;
  superfriendo_progress pr;
  uint8_t *snap_a = (uint8_t *)malloc(SNAP_BYTES);
  uint8_t *snap_b = (uint8_t *)malloc(SNAP_BYTES);
  uint8_t *snap_c = (uint8_t *)malloc(SNAP_BYTES);
  uint32_t needed = 0xDEADBEEFu;
  uint64_t allocs_before;
  uint64_t frees_before;
  const char *refusal = NULL;
  superfriendo_status st;
  uint32_t i;
  if (snap_a == NULL || snap_b == NULL || snap_c == NULL) fail_exit("s0.assertions", "snapshot buffers");
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = new_s0_seed_loaded(&ha, good, size, 1u);
  b = new_s0_seed_loaded(&hb, good, size, 0xFEEDFACECAFEBEEFull);
  memset(&pa, 0, sizeof pa);
  for (i = 0u; i < 100u; i++) {
    if (superfriendo_advance(a, 1364u, &pa) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "snapshot-roundtrip advance %" PRIu32, i);
  }
  allocs_before = ha.allocs + hb.allocs;
  frees_before = ha.frees + hb.frees;
  st = superfriendo_snapshot(a, NULL, 0u, &needed);
  if (st != SUPERFRIENDO_OK || needed != (uint32_t)SNAP_BYTES) fail_exit("s0.assertions", "snapshot size query %s needed=%" PRIu32, superfriendo_status_name(st), needed);
  needed = 0u;
  st = superfriendo_snapshot(a, snap_a, (uint32_t)SNAP_BYTES, &needed);
  if (st != SUPERFRIENDO_OK || needed != (uint32_t)SNAP_BYTES) fail_exit("s0.assertions", "snapshot returned %s", superfriendo_status_name(st));
  if (snap_a[0] != 0x58u || snap_a[1] != 0x4Bu || snap_a[2] != 0x51u || snap_a[3] != 0x53u || snap_a[4] != 2u ||
      snap_a[5] != 0u || snap_a[6] != 0u || snap_a[7] != 0u) {
    fail_exit("s0.assertions", "snapshot header does not begin 58 4B 51 53 02 00 00 00");
  }
  memset(&pr, 0xAB, sizeof pr);
  st = superfriendo_restore(b, snap_a, (uint32_t)SNAP_BYTES, &refusal, &pr);
  if (st != SUPERFRIENDO_OK || refusal != NULL || !s0_progress_equal(&pa, &pr)) {
    fail_exit("s0.assertions", "restore returned %s or progress differs (ticks %" PRIu64 " vs %" PRIu64 ")",
              superfriendo_status_name(st), pr.ticks, pa.ticks);
  }
  st = superfriendo_snapshot(b, snap_b, (uint32_t)SNAP_BYTES, &needed);
  if (st != SUPERFRIENDO_OK || memcmp(snap_a, snap_b, SNAP_BYTES) != 0) fail_exit("s0.assertions", "restored machine snapshots differently");
  memcpy(snap_c, snap_a, SNAP_BYTES);
  snap_c[64u + 131296u + 5000u] ^= 0x10u;
  memset(&pr, 0xAB, sizeof pr);
  refusal = NULL;
  st = superfriendo_restore(b, snap_c, (uint32_t)SNAP_BYTES, &refusal, &pr);
  if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "snapshot.crc") != 0 || pr.ticks != 0xABABABABABABABABull) {
    fail_exit("s0.assertions", "flipped snapshot was not refused as snapshot.crc (%s)", superfriendo_status_name(st));
  }
  st = superfriendo_snapshot(b, snap_c, (uint32_t)SNAP_BYTES, &needed);
  if (st != SUPERFRIENDO_OK || memcmp(snap_a, snap_c, SNAP_BYTES) != 0) fail_exit("s0.assertions", "refused restore changed the machine");
  if (ha.allocs + hb.allocs != allocs_before || ha.frees + hb.frees != frees_before) {
    fail_exit("s0.assertions", "snapshot or restore called an allocator hook");
  }
  for (i = 0u; i < 3u; i++) s0_advance_twins(a, b, 1364u, "after restore");
  if (superfriendo_snapshot(a, snap_a, (uint32_t)SNAP_BYTES, &needed) != SUPERFRIENDO_OK ||
      superfriendo_snapshot(b, snap_b, (uint32_t)SNAP_BYTES, &needed) != SUPERFRIENDO_OK || memcmp(snap_a, snap_b, SNAP_BYTES) != 0) {
    fail_exit("s0.assertions", "snapshots differ after the equal advances");
  }
  free(snap_a);
  free(snap_b);
  free(snap_c);
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

/* ---- Plan 11-02: installed-consumer cases for superfriendo_snapshot and superfriendo_restore ----
 * Hand-derived constants: the S0 snapshot is 528476 bytes (64 header + 528408 payload + 4 trailer, derived in plan 11-01). Payload
 * offsets used below come from consumer/state_layout.h (plan 11-01): WRAM 224, VRAM 246420, ARAM 429120, snes_line 131300; the CPU fault
 * word is at payload offset 56 + 52 = 108. Header: magic 0..3, version 4, zero bytes 5..7, header_len 8..11, profile 12..35, content
 * size 36..39, content CRC 40..43, advanced 44..47, last_audio 48..51, last_master_delta 52..59, payload_len 60..63. The CRC-32C below
 * is an independent table-driven implementation (the core's is bitwise); both give 0xE3069283 for "123456789". */
enum { S0_SNAP_BYTES = 528476 };

static uint32_t s0_snap_crc32c(const uint8_t *bytes, uint32_t count) {
  static uint32_t table[256];
  static int ready;
  uint32_t crc = 0xFFFFFFFFu;
  uint32_t i;
  if (!ready) {
    uint32_t n;
    for (n = 0u; n < 256u; n++) {
      uint32_t c = n;
      uint32_t k;
      for (k = 0u; k < 8u; k++) c = (c & 1u) ? (0x82F63B78u ^ (c >> 1)) : (c >> 1);
      table[n] = c;
    }
    ready = 1;
  }
  for (i = 0u; i < count; i++) crc = table[(crc ^ bytes[i]) & 0xFFu] ^ (crc >> 8);
  return crc ^ 0xFFFFFFFFu;
}

static void s0_snap_recrc(uint8_t *buf) {
  uint32_t crc = s0_snap_crc32c(buf, (uint32_t)S0_SNAP_BYTES - 4u);
  buf[S0_SNAP_BYTES - 4] = (uint8_t)crc;
  buf[S0_SNAP_BYTES - 3] = (uint8_t)(crc >> 8);
  buf[S0_SNAP_BYTES - 2] = (uint8_t)(crc >> 16);
  buf[S0_SNAP_BYTES - 1] = (uint8_t)(crc >> 24);
}

/* A loaded machine advanced three 1364-clock chunks (clock above 0, so the facade scalars are non-trivial). */
static superfriendo_machine *s0_snap_machine(hook *h, const uint8_t *good, uint32_t size, uint64_t seed, uint32_t chunks) {
  superfriendo_machine *m = new_s0_seed_loaded(h, good, size, seed);
  superfriendo_progress p;
  uint32_t i;
  for (i = 0u; i < chunks; i++) {
    if (superfriendo_advance(m, 1364u, &p) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "snapshot case advance %" PRIu32, i);
  }
  return m;
}

static uint8_t *s0_snap_take(const superfriendo_machine *m) {
  uint8_t *buf = (uint8_t *)malloc((size_t)S0_SNAP_BYTES);
  uint32_t needed = 0u;
  if (buf == NULL) fail_exit("s0.assertions", "snapshot buffer");
  if (superfriendo_snapshot(m, buf, (uint32_t)S0_SNAP_BYTES, &needed) != SUPERFRIENDO_OK || needed != (uint32_t)S0_SNAP_BYTES)
    fail_exit("s0.assertions", "snapshot failed");
  return buf;
}

static void s0_snap_expect_refusal(superfriendo_machine *m, const uint8_t *snap, uint32_t size, const char *want, const char *what) {
  superfriendo_progress pr;
  const char *refusal = NULL;
  superfriendo_status st;
  memset(&pr, 0xAB, sizeof pr);
  st = superfriendo_restore(m, snap, size, &refusal, &pr);
  if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, want) != 0 || pr.ticks != 0xABABABABABABABABull ||
      pr.audio_samples_total != 0xABABABABABABABABull) {
    fail_exit("s0.assertions", "%s: restore returned %s refusal=%s (expected UNSUPPORTED %s, progress untouched)", what,
              superfriendo_status_name(st), refusal == NULL ? "(null)" : refusal, want);
  }
}

/* Size query: buf NULL with capacity 0 returns OK and writes only *needed = 528476. */
static void s0_case_snapshot_size_query(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint32_t needed = 0xDEADBEEFu;
  superfriendo_status st;
  hook_init(&h, HOOK_COUNTING);
  m = s0_snap_machine(&h, good, size, 1u, 3u);
  st = superfriendo_snapshot(m, NULL, 0u, &needed);
  if (st != SUPERFRIENDO_OK || needed != (uint32_t)S0_SNAP_BYTES) fail_exit("s0.assertions", "size query %s needed=%" PRIu32, superfriendo_status_name(st), needed);
  needed = 0xDEADBEEFu;
  st = superfriendo_snapshot(m, NULL, 0u, &needed);
  if (st != SUPERFRIENDO_OK || needed != (uint32_t)S0_SNAP_BYTES) fail_exit("s0.assertions", "second size query is not idempotent");
  s0_finish(&m, &h);
}

/* Capacity one byte short: BUFFER_TOO_SMALL, *needed written, the buffer (filled with 0xEE) untouched. */
static void s0_case_snapshot_too_small(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint8_t *buf = (uint8_t *)malloc((size_t)S0_SNAP_BYTES);
  uint32_t needed = 0xDEADBEEFu;
  superfriendo_status st;
  uint32_t i;
  if (buf == NULL) fail_exit("s0.assertions", "buffer");
  memset(buf, 0xEE, (size_t)S0_SNAP_BYTES);
  hook_init(&h, HOOK_COUNTING);
  m = s0_snap_machine(&h, good, size, 1u, 3u);
  st = superfriendo_snapshot(m, buf, (uint32_t)S0_SNAP_BYTES - 1u, &needed);
  if (st != SUPERFRIENDO_BUFFER_TOO_SMALL || needed != (uint32_t)S0_SNAP_BYTES) fail_exit("s0.assertions", "short capacity returned %s", superfriendo_status_name(st));
  for (i = 0u; i < (uint32_t)S0_SNAP_BYTES; i++) {
    if (buf[i] != 0xEEu) fail_exit("s0.assertions", "a too-small snapshot call wrote byte %" PRIu32, i);
  }
  needed = 0u;
  st = superfriendo_snapshot(m, buf, 0u, &needed);
  if (st != SUPERFRIENDO_BUFFER_TOO_SMALL || needed != (uint32_t)S0_SNAP_BYTES) fail_exit("s0.assertions", "zero capacity with a buffer returned %s", superfriendo_status_name(st));
  st = superfriendo_snapshot(m, buf, (uint32_t)S0_SNAP_BYTES, &needed);
  if (st != SUPERFRIENDO_OK || buf[0] != 0x58u) fail_exit("s0.assertions", "exact capacity returned %s", superfriendo_status_name(st));
  free(buf);
  s0_finish(&m, &h);
}

/* NULL rules of both entries: m NULL, needed NULL, buf NULL with capacity above 0 are INVALID_ARGUMENT; restore with NULL m, NULL
 * bytes or NULL progress is INVALID_ARGUMENT; restore with a NULL refusal pointer on a good snapshot is OK. */
static void s0_case_snapshot_null_rules(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint8_t *snap;
  uint32_t needed = 0xDEADBEEFu;
  superfriendo_progress pr;
  const char *refusal = "untouched";
  hook_init(&h, HOOK_COUNTING);
  m = s0_snap_machine(&h, good, size, 1u, 3u);
  snap = s0_snap_take(m);
  if (superfriendo_snapshot(NULL, snap, (uint32_t)S0_SNAP_BYTES, &needed) != SUPERFRIENDO_INVALID_ARGUMENT) fail_exit("s0.assertions", "snapshot NULL machine");
  if (superfriendo_snapshot(m, snap, (uint32_t)S0_SNAP_BYTES, NULL) != SUPERFRIENDO_INVALID_ARGUMENT) fail_exit("s0.assertions", "snapshot NULL needed");
  if (superfriendo_snapshot(m, NULL, 16u, &needed) != SUPERFRIENDO_INVALID_ARGUMENT || needed != 0xDEADBEEFu) fail_exit("s0.assertions", "snapshot NULL buffer with capacity");
  memset(&pr, 0xAB, sizeof pr);
  if (superfriendo_restore(NULL, snap, (uint32_t)S0_SNAP_BYTES, &refusal, &pr) != SUPERFRIENDO_INVALID_ARGUMENT) fail_exit("s0.assertions", "restore NULL machine");
  if (superfriendo_restore(m, NULL, (uint32_t)S0_SNAP_BYTES, &refusal, &pr) != SUPERFRIENDO_INVALID_ARGUMENT) fail_exit("s0.assertions", "restore NULL bytes");
  if (superfriendo_restore(m, snap, (uint32_t)S0_SNAP_BYTES, &refusal, NULL) != SUPERFRIENDO_INVALID_ARGUMENT) fail_exit("s0.assertions", "restore NULL progress");
  if (strcmp(refusal, "untouched") != 0 || pr.ticks != 0xABABABABABABABABull) fail_exit("s0.assertions", "an INVALID_ARGUMENT restore wrote an output");
  if (superfriendo_restore(m, snap, (uint32_t)S0_SNAP_BYTES, NULL, &pr) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "restore with a NULL refusal pointer");
  free(snap);
  s0_finish(&m, &h);
}

/* L0 machines: snapshot is UNSUPPORTED; restore is UNSUPPORTED with refusal snapshot.profile and the progress untouched. */
static void s0_case_snapshot_l0_unsupported(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_allocator al;
  superfriendo_machine *l0 = NULL;
  superfriendo_machine *s0;
  uint8_t *snap;
  uint32_t needed = 0xDEADBEEFu;
  hook h0;
  hook_init(&h, HOOK_COUNTING);
  hook_init(&h0, HOOK_COUNTING);
  s0 = s0_snap_machine(&h, good, size, 1u, 3u);
  snap = s0_snap_take(s0);
  al = mk_alloc(&h0);
  if (superfriendo_create("diag-l0", &al, &l0, NULL) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 create");
  if (superfriendo_snapshot(l0, NULL, 0u, &needed) != SUPERFRIENDO_UNSUPPORTED || needed != 0xDEADBEEFu) fail_exit("s0.assertions", "L0 snapshot size query");
  s0_snap_expect_refusal(l0, snap, (uint32_t)S0_SNAP_BYTES, "snapshot.profile", "L0 restore");
  if (superfriendo_destroy(&l0) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 destroy");
  free(snap);
  s0_finish(&s0, &h);
}

/* Trace read before load, on L0 and with NULL arguments (plan 11-06). Before load both calls are BAD_STATE and write nothing; L0 is
 * UNSUPPORTED for both; a NULL machine or output is INVALID_ARGUMENT. A loaded machine that has not advanced holds no record:
 * the count is 0 and ordinal 0 is refused with the output untouched. */
static void s0_case_trace_read_before_load(const uint8_t *good, uint32_t size) {
  hook h;
  hook h0;
  hook hl;
  superfriendo_machine *m;
  superfriendo_machine *l0 = NULL;
  superfriendo_machine *loaded;
  superfriendo_allocator al;
  superfriendo_trace_record rec;
  uint64_t records = 0xDEADBEEFu;
  uint64_t dma = 0xDEADBEEFu;
  memset(&rec, 0xAB, sizeof rec);
  hook_init(&h, HOOK_COUNTING);
  hook_init(&h0, HOOK_COUNTING);
  hook_init(&hl, HOOK_COUNTING);
  m = new_s0_machine(&h);
  if (superfriendo_trace_count(m, &records, &dma) != SUPERFRIENDO_BAD_STATE || records != 0xDEADBEEFu || dma != 0xDEADBEEFu)
    fail_exit("s0.assertions", "trace count before load");
  if (superfriendo_trace_read(m, 0u, &rec) != SUPERFRIENDO_BAD_STATE || rec.t_start != 0xABABABABABABABABull)
    fail_exit("s0.assertions", "trace read before load");
  if (superfriendo_trace_count(NULL, &records, &dma) != SUPERFRIENDO_INVALID_ARGUMENT || superfriendo_trace_count(m, NULL, &dma) != SUPERFRIENDO_INVALID_ARGUMENT ||
      superfriendo_trace_count(m, &records, NULL) != SUPERFRIENDO_INVALID_ARGUMENT)
    fail_exit("s0.assertions", "trace count NULL rules");
  if (superfriendo_trace_read(NULL, 0u, &rec) != SUPERFRIENDO_INVALID_ARGUMENT || superfriendo_trace_read(m, 0u, NULL) != SUPERFRIENDO_INVALID_ARGUMENT)
    fail_exit("s0.assertions", "trace read NULL rules");
  s0_finish(&m, &h);
  al = mk_alloc(&h0);
  if (superfriendo_create("diag-l0", &al, &l0, NULL) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 create");
  if (superfriendo_trace_count(l0, &records, &dma) != SUPERFRIENDO_UNSUPPORTED || records != 0xDEADBEEFu)
    fail_exit("s0.assertions", "trace count on L0");
  if (superfriendo_trace_read(l0, 0u, &rec) != SUPERFRIENDO_UNSUPPORTED || rec.t_start != 0xABABABABABABABABull)
    fail_exit("s0.assertions", "trace read on L0");
  if (superfriendo_destroy(&l0) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 destroy");
  loaded = new_s0_seed_loaded(&hl, good, size, 1u);
  if (superfriendo_trace_count(loaded, &records, &dma) != SUPERFRIENDO_OK || records != 0u || dma != 0u)
    fail_exit("s0.assertions", "trace count after load");
  if (superfriendo_trace_read(loaded, 0u, &rec) != SUPERFRIENDO_INVALID_ARGUMENT || rec.t_start != 0xABABABABABABABABull)
    fail_exit("s0.assertions", "trace read of an empty ring");
  s0_finish(&loaded, &hl);
}

/* Trace read window (plan 11-06). Hand derivation: the first advance(1) of a powered-on machine runs the seven-cycle reset sequence,
 * six accesses of 8 clocks and one internal cycle of 6, so 54 clocks and 7 records, ordinal 7 not yet appended. After three
 * 1364-clock advances the machine has made at least 4092 / 12 = 341 accesses (no access costs more than 12 clocks), so the ring
 * has wrapped and the window is the last 32 ordinals: count - 32 .. count - 1 are readable and contiguous in time (each starts
 * when the previous one ended; no stall precedes a record in the first three chunks of this guest, which the check allows for
 * by adding the record's own stall field), count - 33 and count are INVALID_ARGUMENT with the output untouched, and neither
 * call changes the machine: two snapshots around the reads are byte-identical. */
static void s0_case_trace_read_window(const uint8_t *good, uint32_t size) {
  hook h;
  hook h1;
  superfriendo_machine *m;
  superfriendo_machine *one;
  superfriendo_progress p;
  superfriendo_trace_record rec;
  superfriendo_trace_record prev;
  uint64_t records = 0u;
  uint64_t dma = 0u;
  uint64_t records2 = 0u;
  uint64_t dma2 = 0u;
  uint64_t n;
  uint8_t *before;
  uint8_t *after;
  hook_init(&h, HOOK_COUNTING);
  hook_init(&h1, HOOK_COUNTING);
  one = new_s0_seed_loaded(&h1, good, size, 1u);
  if (superfriendo_advance(one, 1u, &p) != SUPERFRIENDO_OK || p.ticks != 54u) fail_exit("s0.assertions", "first advance(1) ended at %" PRIu64 ", derived 54", p.ticks);
  if (superfriendo_trace_count(one, &records, &dma) != SUPERFRIENDO_OK || records != 7u || dma != 0u)
    fail_exit("s0.assertions", "first advance(1) left %" PRIu64 " records, derived 7", records);
  memset(&rec, 0xAB, sizeof rec);
  if (superfriendo_trace_read(one, 7u, &rec) != SUPERFRIENDO_INVALID_ARGUMENT || rec.t_start != 0xABABABABABABABABull)
    fail_exit("s0.assertions", "ordinal 7 before it is appended");
  if (superfriendo_trace_read(one, 0u, &rec) != SUPERFRIENDO_OK || rec.t_start != 0u || rec.cost != 8u)
    fail_exit("s0.assertions", "ordinal 0 of the reset sequence");
  s0_finish(&one, &h1);
  m = s0_snap_machine(&h, good, size, 1u, 3u);
  before = s0_snap_take(m);
  if (superfriendo_trace_count(m, &records, &dma) != SUPERFRIENDO_OK || records < 341u) fail_exit("s0.assertions", "records after three chunks: %" PRIu64, records);
  memset(&rec, 0xAB, sizeof rec);
  if (superfriendo_trace_read(m, records - 33u, &rec) != SUPERFRIENDO_INVALID_ARGUMENT || rec.t_start != 0xABABABABABABABABull)
    fail_exit("s0.assertions", "the evicted ordinal was readable");
  if (superfriendo_trace_read(m, records, &rec) != SUPERFRIENDO_INVALID_ARGUMENT || rec.t_start != 0xABABABABABABABABull)
    fail_exit("s0.assertions", "the count ordinal was readable");
  if (superfriendo_trace_read(m, UINT64_MAX, &rec) != SUPERFRIENDO_INVALID_ARGUMENT || rec.t_start != 0xABABABABABABABABull)
    fail_exit("s0.assertions", "the largest ordinal was readable");
  for (n = records - 32u; n < records; n++) {
    if (superfriendo_trace_read(m, n, &rec) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "ordinal %" PRIu64 " of the window was refused", n);
    if (n > records - 32u && rec.t_start != prev.t_start + (uint64_t)prev.cost + (uint64_t)rec.stall)
      fail_exit("s0.assertions", "ordinal %" PRIu64 " does not start when the previous cycle ended", n);
    prev = rec;
  }
  if (superfriendo_trace_count(m, &records2, &dma2) != SUPERFRIENDO_OK || records2 != records || dma2 != dma)
    fail_exit("s0.assertions", "the reads changed the counters");
  after = s0_snap_take(m);
  if (memcmp(before, after, (size_t)S0_SNAP_BYTES) != 0) fail_exit("s0.assertions", "the trace reads changed the machine");
  free(before);
  free(after);
  s0_finish(&m, &h);
}

/* First-fault provenance (Phase 31). Before load the read is BAD_STATE with the output untouched. */
static void s0_case_fault_before_load(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_fault_info fi;
  (void)good;
  (void)size;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_machine(&h);
  memset(&fi, 0xAB, sizeof fi);
  if (superfriendo_read_fault(m, &fi) != SUPERFRIENDO_BAD_STATE || !is_filled(&fi, sizeof fi, 0xABu))
    fail_exit("s0.assertions", "fault read before load");
  s0_finish(&m, &h);
}

/* NULL machine or output is INVALID_ARGUMENT with nothing written. */
static void s0_case_fault_null_rules(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_fault_info fi;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  memset(&fi, 0xAB, sizeof fi);
  if (superfriendo_read_fault(NULL, &fi) != SUPERFRIENDO_INVALID_ARGUMENT || !is_filled(&fi, sizeof fi, 0xABu))
    fail_exit("s0.assertions", "fault read NULL machine");
  if (superfriendo_read_fault(m, NULL) != SUPERFRIENDO_INVALID_ARGUMENT) fail_exit("s0.assertions", "fault read NULL output");
  s0_finish(&m, &h);
}

/* A loaded machine that has not faulted reports OK and an all-zero record. */
static void s0_case_fault_zero(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_fault_info fi;
  superfriendo_progress p;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  if (superfriendo_advance(m, 1364u, &p) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "fault-zero advance");
  memset(&fi, 0xAB, sizeof fi);
  if (superfriendo_read_fault(m, &fi) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "fault read on a clean machine");
  if (fi.code != 0u || fi.stage != 0u || fi.pc != 0u || fi.pbr != 0u || fi.opcode != 0u || fi.clock != 0u)
    fail_exit("s0.assertions", "a clean machine reported a non-zero fault record");
  s0_finish(&m, &h);
}

/* L0 is UNSUPPORTED with the output untouched. */
static void s0_case_fault_l0_unsupported(const uint8_t *good, uint32_t size) {
  hook h0;
  superfriendo_machine *l0 = NULL;
  superfriendo_allocator al;
  superfriendo_fault_info fi;
  (void)good;
  (void)size;
  hook_init(&h0, HOOK_COUNTING);
  al = mk_alloc(&h0);
  if (superfriendo_create("diag-l0", &al, &l0, NULL) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 create");
  memset(&fi, 0xAB, sizeof fi);
  if (superfriendo_read_fault(l0, &fi) != SUPERFRIENDO_UNSUPPORTED || !is_filled(&fi, sizeof fi, 0xABu))
    fail_exit("s0.assertions", "fault read on L0");
  if (superfriendo_destroy(&l0) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 destroy");
}

/* The read allocates nothing: the counting hook records no call across successful and refused reads. */
static void s0_case_fault_no_allocation(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_fault_info fi;
  uint64_t calls;
  uint64_t allocs;
  uint64_t frees;
  hook_init(&h, HOOK_COUNTING);
  m = s0_snap_machine(&h, good, size, 1u, 3u);
  calls = h.calls;
  allocs = h.allocs;
  frees = h.frees;
  if (superfriendo_read_fault(m, &fi) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "fault read for the allocation check");
  (void)superfriendo_read_fault(NULL, &fi);
  (void)superfriendo_read_fault(m, NULL);
  if (h.calls != calls || h.allocs != allocs || h.frees != frees)
    fail_exit("s0.assertions", "superfriendo_read_fault called an allocator hook (calls %" PRIu64 " allocs %" PRIu64 " frees %" PRIu64 ")",
              h.calls - calls, h.allocs - allocs, h.frees - frees);
  s0_finish(&m, &h);
}

/* After a snapshot/restore the record is all zero (it is never serialized). */
static void s0_case_fault_restore_zero(const uint8_t *good, uint32_t size) {
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  uint8_t *snap;
  superfriendo_progress pr;
  const char *refusal = NULL;
  superfriendo_fault_info fi;
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = s0_snap_machine(&ha, good, size, 1u, 3u);
  b = s0_snap_machine(&hb, good, size, 2u, 5u);
  snap = s0_snap_take(a);
  if (superfriendo_restore(b, snap, (uint32_t)S0_SNAP_BYTES, &refusal, &pr) != SUPERFRIENDO_OK)
    fail_exit("s0.assertions", "fault-restore-zero restore");
  memset(&fi, 0xAB, sizeof fi);
  if (superfriendo_read_fault(b, &fi) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "fault read after restore");
  if (fi.code != 0u || fi.stage != 0u || fi.pc != 0u || fi.pbr != 0u || fi.opcode != 0u || fi.clock != 0u)
    fail_exit("s0.assertions", "a restored machine reported a non-zero fault record");
  free(snap);
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

/* Admission provenance (Phase 53). A loaded S0 LoROM reports the declared values through the public API. */
static void s0_case_admission_declared(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_admission_info ai;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  memset(&ai, 0xAB, sizeof ai);
  if (superfriendo_read_admission(m, &ai) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "admission read on a loaded machine");
  if (ai.source_bytes != 32768u || ai.mapped_bytes != 32768u || ai.mapping != 0u)
    fail_exit("s0.assertions", "declared admission bytes/mapping: source=%" PRIu32 " mapped=%" PRIu32 " mapping=%" PRIu32,
              ai.source_bytes, ai.mapped_bytes, ai.mapping);
  if (ai.mapping_source != SUPERFRIENDO_ADMISSION_SOURCE_DECLARED || ai.region_source != SUPERFRIENDO_ADMISSION_SOURCE_DECLARED ||
      ai.size_source != SUPERFRIENDO_ADMISSION_SOURCE_DECLARED)
    fail_exit("s0.assertions", "declared admission sources: mapping=%" PRIu32 " region=%" PRIu32 " size=%" PRIu32,
              ai.mapping_source, ai.region_source, ai.size_source);
  s0_finish(&m, &h);
}

/* SIZE-04 (Phase 55): a 512-byte copier prefix is stripped before every size and header gate, so the 32 KiB copier
 * image is admitted and the descriptor reports the stripped content length (32768) and the same effective span. */
static void s0_case_copier_admitted(const uint8_t *good, uint32_t good_size, const uint8_t *other, uint32_t other_size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_admission_info ai;
  (void)good;
  (void)good_size;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, other, other_size);
  memset(&ai, 0xAB, sizeof ai);
  if (superfriendo_read_admission(m, &ai) != SUPERFRIENDO_OK)
    fail_exit("s0.assertions", "copier-admitted: admission read on a loaded machine");
  if (ai.source_bytes != 32768u || ai.mapped_bytes != 32768u || ai.mapping != 0u)
    fail_exit("s0.assertions", "copier-admitted: source=%" PRIu32 " mapped=%" PRIu32 " mapping=%" PRIu32,
              ai.source_bytes, ai.mapped_bytes, ai.mapping);
  s0_finish(&m, &h);
}

/* Before load the admission read is BAD_STATE with the output untouched. */
static void s0_case_admission_before_load(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_admission_info ai;
  (void)good;
  (void)size;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_machine(&h);
  memset(&ai, 0xAB, sizeof ai);
  if (superfriendo_read_admission(m, &ai) != SUPERFRIENDO_BAD_STATE || !is_filled(&ai, sizeof ai, 0xABu))
    fail_exit("s0.assertions", "admission read before load");
  s0_finish(&m, &h);
}

/* NULL machine or output is INVALID_ARGUMENT with nothing written. */
static void s0_case_admission_null_rules(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_admission_info ai;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  memset(&ai, 0xAB, sizeof ai);
  if (superfriendo_read_admission(NULL, &ai) != SUPERFRIENDO_INVALID_ARGUMENT || !is_filled(&ai, sizeof ai, 0xABu))
    fail_exit("s0.assertions", "admission read NULL machine");
  if (superfriendo_read_admission(m, NULL) != SUPERFRIENDO_INVALID_ARGUMENT) fail_exit("s0.assertions", "admission read NULL output");
  s0_finish(&m, &h);
}

/* L0 is UNSUPPORTED with the output untouched. */
static void s0_case_admission_l0_unsupported(const uint8_t *good, uint32_t size) {
  hook h0;
  superfriendo_machine *l0 = NULL;
  superfriendo_allocator al;
  superfriendo_admission_info ai;
  (void)good;
  (void)size;
  hook_init(&h0, HOOK_COUNTING);
  al = mk_alloc(&h0);
  if (superfriendo_create("diag-l0", &al, &l0, NULL) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 create");
  memset(&ai, 0xAB, sizeof ai);
  if (superfriendo_read_admission(l0, &ai) != SUPERFRIENDO_UNSUPPORTED || !is_filled(&ai, sizeof ai, 0xABu))
    fail_exit("s0.assertions", "admission read on L0");
  if (superfriendo_destroy(&l0) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 destroy");
}

/* The read allocates nothing: the counting hook records no call across successful and refused reads. */
static void s0_case_admission_no_allocation(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_admission_info ai;
  uint64_t calls;
  uint64_t allocs;
  uint64_t frees;
  hook_init(&h, HOOK_COUNTING);
  m = s0_snap_machine(&h, good, size, 1u, 3u);
  calls = h.calls;
  allocs = h.allocs;
  frees = h.frees;
  if (superfriendo_read_admission(m, &ai) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "admission read for the allocation check");
  (void)superfriendo_read_admission(NULL, &ai);
  (void)superfriendo_read_admission(m, NULL);
  if (h.calls != calls || h.allocs != allocs || h.frees != frees)
    fail_exit("s0.assertions",
              "superfriendo_read_admission called an allocator hook (calls %" PRIu64 " allocs %" PRIu64 " frees %" PRIu64 ")",
              h.calls - calls, h.allocs - allocs, h.frees - frees);
  s0_finish(&m, &h);
}

/* After a snapshot/restore the record is all zero (it is never serialized). */
static void s0_case_admission_restore_zero(const uint8_t *good, uint32_t size) {
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  uint8_t *snap;
  superfriendo_progress pr;
  const char *refusal = NULL;
  superfriendo_admission_info ai;
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = s0_snap_machine(&ha, good, size, 1u, 3u);
  b = s0_snap_machine(&hb, good, size, 2u, 5u);
  snap = s0_snap_take(a);
  if (superfriendo_read_admission(a, &ai) != SUPERFRIENDO_OK || ai.source_bytes == 0u)
    fail_exit("s0.assertions", "admission read before restore");
  if (superfriendo_restore(b, snap, (uint32_t)S0_SNAP_BYTES, &refusal, &pr) != SUPERFRIENDO_OK)
    fail_exit("s0.assertions", "admission-restore-zero restore");
  memset(&ai, 0xAB, sizeof ai);
  if (superfriendo_read_admission(b, &ai) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "admission read after restore");
  if (ai.source_bytes != 0u || ai.mapped_bytes != 0u || ai.mapping != 0u || ai.mapping_source != 0u || ai.region_source != 0u ||
      ai.size_source != 0u)
    fail_exit("s0.assertions", "a restored machine reported a non-zero admission record");
  free(snap);
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

/* Live observation (Phase 69; OBS-03). Before load the read is BAD_STATE with the output untouched. */
static void s0_case_observation_before_load(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_observation ob;
  (void)good;
  (void)size;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_machine(&h);
  memset(&ob, 0xAB, sizeof ob);
  if (superfriendo_read_observation(m, &ob) != SUPERFRIENDO_BAD_STATE || !is_filled(&ob, sizeof ob, 0xABu))
    fail_exit("s0.assertions", "observation read before load");
  s0_finish(&m, &h);
}

/* NULL machine or output is INVALID_ARGUMENT with nothing written. */
static void s0_case_observation_null_rules(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_observation ob;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_loaded(&h, good, size);
  memset(&ob, 0xAB, sizeof ob);
  if (superfriendo_read_observation(NULL, &ob) != SUPERFRIENDO_INVALID_ARGUMENT || !is_filled(&ob, sizeof ob, 0xABu))
    fail_exit("s0.assertions", "observation read NULL machine");
  if (superfriendo_read_observation(m, NULL) != SUPERFRIENDO_INVALID_ARGUMENT)
    fail_exit("s0.assertions", "observation read NULL output");
  s0_finish(&m, &h);
}

/* L0 is UNSUPPORTED with the output untouched. */
static void s0_case_observation_l0_unsupported(const uint8_t *good, uint32_t size) {
  hook h0;
  superfriendo_machine *l0 = NULL;
  superfriendo_allocator al;
  superfriendo_observation ob;
  (void)good;
  (void)size;
  hook_init(&h0, HOOK_COUNTING);
  al = mk_alloc(&h0);
  if (superfriendo_create("diag-l0", &al, &l0, NULL) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 create");
  memset(&ob, 0xAB, sizeof ob);
  if (superfriendo_read_observation(l0, &ob) != SUPERFRIENDO_UNSUPPORTED || !is_filled(&ob, sizeof ob, 0xABu))
    fail_exit("s0.assertions", "observation read on L0");
  if (superfriendo_destroy(&l0) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "L0 destroy");
}

/* The read allocates nothing: the counting hook records no call across successful and refused reads. */
static void s0_case_observation_no_allocation(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_observation ob;
  uint64_t calls;
  uint64_t allocs;
  uint64_t frees;
  hook_init(&h, HOOK_COUNTING);
  m = s0_snap_machine(&h, good, size, 1u, 3u);
  calls = h.calls;
  allocs = h.allocs;
  frees = h.frees;
  if (superfriendo_read_observation(m, &ob) != SUPERFRIENDO_OK)
    fail_exit("s0.assertions", "observation read for the allocation check");
  (void)superfriendo_read_observation(m, &ob);
  (void)superfriendo_read_observation(NULL, &ob);
  (void)superfriendo_read_observation(m, NULL);
  if (h.calls != calls || h.allocs != allocs || h.frees != frees)
    fail_exit("s0.assertions",
              "superfriendo_read_observation called an allocator hook (calls %" PRIu64 " allocs %" PRIu64 " frees %" PRIu64 ")",
              h.calls - calls, h.allocs - allocs, h.frees - frees);
  s0_finish(&m, &h);
}

/* Before load: snapshot (size query and full) and restore are BAD_STATE and write no output. */
static void s0_case_snapshot_before_load(const uint8_t *good, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint8_t *snap;
  hook hs;
  superfriendo_machine *src;
  uint32_t needed = 0xDEADBEEFu;
  uint8_t buf[8];
  hook_init(&h, HOOK_COUNTING);
  hook_init(&hs, HOOK_COUNTING);
  m = new_s0_machine(&h);
  src = s0_snap_machine(&hs, good, size, 1u, 3u);
  snap = s0_snap_take(src);
  if (superfriendo_snapshot(m, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE || needed != 0xDEADBEEFu) fail_exit("s0.assertions", "snapshot size query before load");
  if (superfriendo_snapshot(m, buf, (uint32_t)sizeof buf, &needed) != SUPERFRIENDO_BAD_STATE || needed != 0xDEADBEEFu) fail_exit("s0.assertions", "snapshot before load");
  free(snap);
  s0_finish(&m, &h);
  s0_finish(&src, &hs);
}

static void s0_case_restore_before_load(const uint8_t *good, uint32_t size) {
  hook h;
  hook hs;
  superfriendo_machine *m;
  superfriendo_machine *src;
  uint8_t *snap;
  superfriendo_progress pr;
  const char *refusal = "untouched";
  hook_init(&h, HOOK_COUNTING);
  hook_init(&hs, HOOK_COUNTING);
  m = new_s0_machine(&h);
  src = s0_snap_machine(&hs, good, size, 1u, 3u);
  snap = s0_snap_take(src);
  memset(&pr, 0xAB, sizeof pr);
  if (superfriendo_restore(m, snap, (uint32_t)S0_SNAP_BYTES, &refusal, &pr) != SUPERFRIENDO_BAD_STATE) fail_exit("s0.assertions", "restore before load");
  if (strcmp(refusal, "untouched") != 0 || pr.ticks != 0xABABABABABABABABull) fail_exit("s0.assertions", "restore before load wrote an output");
  free(snap);
  s0_finish(&m, &h);
  s0_finish(&src, &hs);
}

/* A snapshot of a machine loaded with the PASS image restored into a machine loaded with the FAIL image (another content): UNSUPPORTED
 * with snapshot.content, progress untouched, and the destination's own snapshot is byte-identical before and after. */
static void s0_case_restore_wrong_content(const uint8_t *good, uint32_t size, const uint8_t *other, uint32_t other_size) {
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  uint8_t *snap_a;
  uint8_t *before;
  uint8_t *after;
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = s0_snap_machine(&ha, good, size, 1u, 3u);
  b = s0_snap_machine(&hb, other, other_size, 1u, 3u);
  snap_a = s0_snap_take(a);
  before = s0_snap_take(b);
  s0_snap_expect_refusal(b, snap_a, (uint32_t)S0_SNAP_BYTES, "snapshot.content", "wrong content");
  after = s0_snap_take(b);
  if (memcmp(before, after, (size_t)S0_SNAP_BYTES) != 0) fail_exit("s0.assertions", "a wrong-content restore changed the machine");
  free(snap_a);
  free(before);
  free(after);
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

/* One flipped byte per region. Predicted ids, written before the run: without recomputing the trailer CRC the CRC gate runs first, so a
 * flip in the header (byte 44), WRAM (payload 224 + 100), VRAM (246420 + 7), ARAM (429120 + 1000) or the trailer (last byte) is
 * snapshot.crc. With the CRC recomputed: byte 0 snapshot.magic, byte 4 (set to 1, what earlier builds wrote, or to 3)
 * snapshot.version, byte 5 snapshot.reserved, byte 8
 * snapshot.length, byte 12 snapshot.profile, byte 40 snapshot.content, byte 44 set to 2 snapshot.facade, payload 108 (CPU fault) set to 1
 * snapshot.fault, the snes_line word set to 272 snapshot.field. A WRAM, VRAM or ARAM flip with the CRC recomputed is data and is
 * ACCEPTED (control: the harness can accept; the restored machine's snapshot then shows exactly that flipped byte). */
static void s0_case_restore_flip_regions(const uint8_t *good, uint32_t size) {
  enum { HDR = 64 };
  hook h;
  hook h2;
  superfriendo_machine *a;
  superfriendo_machine *b;
  uint8_t *snap;
  uint8_t *edited = (uint8_t *)malloc((size_t)S0_SNAP_BYTES);
  uint8_t *check;
  uint32_t i;
  static const uint32_t crc_flips[5] = {44u, (uint32_t)HDR + 224u + 100u, (uint32_t)HDR + 246420u + 7u, (uint32_t)HDR + 429120u + 1000u,
                                        (uint32_t)S0_SNAP_BYTES - 1u};
  struct {
    uint32_t at;
    uint8_t value;
    const char *id;
  } edits[] = {{0u, 0x59u, "snapshot.magic"},      {4u, 1u, "snapshot.version"},    {4u, 3u, "snapshot.version"},
               {5u, 1u, "snapshot.reserved"},      {8u, 65u, "snapshot.length"},    {12u, 'x', "snapshot.profile"},
               {40u, 0xFFu, "snapshot.content"},   {44u, 2u, "snapshot.facade"},    {(uint32_t)HDR + 108u, 1u, "snapshot.fault"}};
  if (edited == NULL) fail_exit("s0.assertions", "buffer");
  hook_init(&h, HOOK_COUNTING);
  hook_init(&h2, HOOK_COUNTING);
  a = s0_snap_machine(&h, good, size, 1u, 3u);
  b = s0_snap_machine(&h2, good, size, 2u, 5u);
  snap = s0_snap_take(a);
  for (i = 0u; i < 5u; i++) {
    memcpy(edited, snap, (size_t)S0_SNAP_BYTES);
    edited[crc_flips[i]] ^= 0x10u;
    s0_snap_expect_refusal(b, edited, (uint32_t)S0_SNAP_BYTES, "snapshot.crc", "flip without recomputed CRC");
  }
  for (i = 0u; i < (uint32_t)(sizeof edits / sizeof edits[0]); i++) {
    memcpy(edited, snap, (size_t)S0_SNAP_BYTES);
    edited[edits[i].at] = edits[i].value;
    s0_snap_recrc(edited);
    s0_snap_expect_refusal(b, edited, (uint32_t)S0_SNAP_BYTES, edits[i].id, edits[i].id);
  }
  /* snes_line = 272 (payload 131300, a 32-bit word): low byte 0x10, next byte 0x01 */
  memcpy(edited, snap, (size_t)S0_SNAP_BYTES);
  edited[HDR + 131300 + 1] = 1u;
  edited[HDR + 131300] = 0x10u;
  s0_snap_recrc(edited);
  s0_snap_expect_refusal(b, edited, (uint32_t)S0_SNAP_BYTES, "snapshot.field", "snes_line 272");
  /* data flips with a valid CRC are accepted, and the byte is really copied */
  memcpy(edited, snap, (size_t)S0_SNAP_BYTES);
  edited[HDR + 429120 + 1000] ^= 0x10u;
  s0_snap_recrc(edited);
  if (memcmp(edited, snap, (size_t)S0_SNAP_BYTES) == 0) fail_exit("s0.assertions", "the data flip did not change the snapshot");
  {
    superfriendo_progress pr;
    const char *refusal = NULL;
    if (superfriendo_restore(b, edited, (uint32_t)S0_SNAP_BYTES, &refusal, &pr) != SUPERFRIENDO_OK || refusal != NULL)
      fail_exit("s0.assertions", "a data flip with a valid CRC was refused (%s)", refusal == NULL ? "(null)" : refusal);
  }
  check = s0_snap_take(b);
  if (memcmp(check, edited, (size_t)S0_SNAP_BYTES) != 0) fail_exit("s0.assertions", "the accepted data flip was not restored byte for byte");
  free(check);
  free(snap);
  free(edited);
  s0_finish(&a, &h);
  s0_finish(&b, &h2);
}

/* Refusal twin: B and T are identical machines (seed 2, advanced 120000 clocks in one request, so a frame is published). Refused
 * restores of three kinds go to B; B's snapshot equals T's before and after and, advanced equally, B and T give equal progress, video
 * and audio and report (s0_advance_twins). */
static void s0_case_restore_refusal_twin(const uint8_t *good, uint32_t size) {
  hook ha;
  hook hb;
  hook ht;
  superfriendo_machine *a;
  superfriendo_machine *b;
  superfriendo_machine *t;
  uint8_t *snap;
  uint8_t *edited = (uint8_t *)malloc((size_t)S0_SNAP_BYTES);
  uint8_t *sb;
  uint8_t *st_;
  superfriendo_progress p;
  if (edited == NULL) fail_exit("s0.assertions", "buffer");
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  hook_init(&ht, HOOK_COUNTING);
  a = s0_snap_machine(&ha, good, size, 1u, 3u);
  b = new_s0_seed_loaded(&hb, good, size, 2u);
  t = new_s0_seed_loaded(&ht, good, size, 2u);
  if (superfriendo_advance(b, 120000u, &p) != SUPERFRIENDO_OK || superfriendo_advance(t, 120000u, &p) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "twin advance");
  snap = s0_snap_take(a);
  memcpy(edited, snap, (size_t)S0_SNAP_BYTES);
  edited[64 + 5000] ^= 0x10u;
  s0_snap_expect_refusal(b, edited, (uint32_t)S0_SNAP_BYTES, "snapshot.crc", "twin crc");
  memcpy(edited, snap, (size_t)S0_SNAP_BYTES);
  edited[64 + 131300 + 1] = 1u;
  edited[64 + 131300] = 0x10u;
  s0_snap_recrc(edited);
  s0_snap_expect_refusal(b, edited, (uint32_t)S0_SNAP_BYTES, "snapshot.field", "twin field");
  s0_snap_expect_refusal(b, snap, (uint32_t)S0_SNAP_BYTES - 1u, "snapshot.length", "twin short");
  sb = s0_snap_take(b);
  st_ = s0_snap_take(t);
  if (memcmp(sb, st_, (size_t)S0_SNAP_BYTES) != 0) fail_exit("s0.assertions", "refused restores changed machine B");
  s0_advance_twins(b, t, 4093u, "after refused restores");
  free(sb);
  free(st_);
  free(snap);
  free(edited);
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
  s0_finish(&t, &ht);
}

/* Neither entry calls an allocator hook: counting hooks (calls, allocations and frees) do not move across a size query, a full
 * snapshot, a too-small call, a successful restore and three refused restores. */
static void s0_case_snapshot_no_allocation(const uint8_t *good, uint32_t size) {
  hook ha;
  hook hb;
  superfriendo_machine *a;
  superfriendo_machine *b;
  uint8_t *snap = (uint8_t *)malloc((size_t)S0_SNAP_BYTES);
  uint8_t *edited = (uint8_t *)malloc((size_t)S0_SNAP_BYTES);
  uint32_t needed = 0u;
  superfriendo_progress pr;
  const char *refusal = NULL;
  uint64_t calls;
  uint64_t allocs;
  uint64_t frees;
  if (snap == NULL || edited == NULL) fail_exit("s0.assertions", "buffer");
  hook_init(&ha, HOOK_COUNTING);
  hook_init(&hb, HOOK_COUNTING);
  a = s0_snap_machine(&ha, good, size, 1u, 3u);
  b = s0_snap_machine(&hb, good, size, 2u, 5u);
  calls = ha.calls + hb.calls;
  allocs = ha.allocs + hb.allocs;
  frees = ha.frees + hb.frees;
  (void)superfriendo_snapshot(a, NULL, 0u, &needed);
  (void)superfriendo_snapshot(a, snap, (uint32_t)S0_SNAP_BYTES - 1u, &needed);
  if (superfriendo_snapshot(a, snap, (uint32_t)S0_SNAP_BYTES, &needed) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "snapshot");
  memcpy(edited, snap, (size_t)S0_SNAP_BYTES);
  edited[64 + 5000] ^= 0x10u;
  (void)superfriendo_restore(b, edited, (uint32_t)S0_SNAP_BYTES, &refusal, &pr);
  (void)superfriendo_restore(b, snap, (uint32_t)S0_SNAP_BYTES - 1u, &refusal, &pr);
  edited[0] = 0u;
  s0_snap_recrc(edited);
  (void)superfriendo_restore(b, edited, (uint32_t)S0_SNAP_BYTES, &refusal, &pr);
  if (superfriendo_restore(b, snap, (uint32_t)S0_SNAP_BYTES, &refusal, &pr) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "restore");
  if (ha.calls + hb.calls != calls || ha.allocs + hb.allocs != allocs || ha.frees + hb.frees != frees) {
    fail_exit("s0.assertions", "snapshot or restore called an allocator hook (calls %" PRIu64 " allocs %" PRIu64 " frees %" PRIu64 ")",
              (ha.calls + hb.calls) - calls, (ha.allocs + hb.allocs) - allocs, (ha.frees + hb.frees) - frees);
  }
  free(snap);
  free(edited);
  s0_finish(&a, &ha);
  s0_finish(&b, &hb);
}

/* A 64 KiB HiROM image built in memory: fill 0x55, header at 0xFFC0 (map 0x21, type 0, size code 6, SRAM 0, region 1,
 * checksum 0x1234 with complement 0xEDCB, reset 0x8000). No file and no ledger row are involved. */
static void s0_build_hirom64(uint8_t *img) {
  uint32_t i;
  for (i = 0u; i < 0x10000u; i++) img[i] = 0x55u;
  img[0xFFD5u] = 0x21u;
  img[0xFFD6u] = 0x00u;
  img[0xFFD7u] = 0x06u;
  img[0xFFD8u] = 0x00u;
  img[0xFFD9u] = 0x01u;
  img[0xFFDCu] = 0xCBu;
  img[0xFFDDu] = 0xEDu;
  img[0xFFDEu] = 0x34u;
  img[0xFFDFu] = 0x12u;
  img[0xFFFCu] = 0x00u;
  img[0xFFFDu] = 0x80u;
}

static void s0_case_create_cart_profiles(const uint8_t *good, uint32_t good_size, int old_supported_control) {
  hook hl;
  hook hh;
  hook hs;
  superfriendo_machine *ml = NULL;
  superfriendo_machine *mh = NULL;
  superfriendo_machine *ms = NULL;
  superfriendo_allocator al;
  superfriendo_status st;
  const char *refusal = NULL;
  uint8_t *hirom = (uint8_t *)malloc(0x10000u);
  uint32_t needed = 0xDEADBEEFu;
  uint8_t dummy[16];
  superfriendo_progress pr;
  const char *expected_list = old_supported_control ? "diag-l0,s0-ntsc-lorom" : "diag-l0,s0-ntsc-lorom,s0-ntsc-hirom,s0-ntsc-lorom-sram";
  if (hirom == NULL) fail_exit("s0.assertions", "buffer");
  s0_build_hirom64(hirom);
  memset(dummy, 0, sizeof dummy);
  /* both profiles create with the same allocation count and a zero live-byte balance after destroy */
  hook_init(&hl, HOOK_COUNTING);
  hook_init(&hh, HOOK_COUNTING);
  al = mk_alloc(&hl);
  if (superfriendo_create("s0-ntsc-lorom", &al, &ml, &refusal) != SUPERFRIENDO_OK || ml == NULL)
    fail_exit("s0.assertions", "create s0-ntsc-lorom failed");
  al = mk_alloc(&hh);
  if (superfriendo_create("s0-ntsc-hirom", &al, &mh, &refusal) != SUPERFRIENDO_OK || mh == NULL)
    fail_exit("s0.assertions", "create s0-ntsc-hirom failed");
  if (hl.allocs != hh.allocs || hl.calls != hh.calls || hl.live_bytes != hh.live_bytes || hl.allocs == 0u)
    fail_exit("s0.assertions", "profiles differ in allocation count (%" PRIu64 " vs %" PRIu64 ")", hl.allocs, hh.allocs);
  /* the battery profile creates with the same allocation count too */
  hook_init(&hs, HOOK_COUNTING);
  al = mk_alloc(&hs);
  if (superfriendo_create("s0-ntsc-lorom-sram", &al, &ms, &refusal) != SUPERFRIENDO_OK || ms == NULL)
    fail_exit("s0.assertions", "create s0-ntsc-lorom-sram failed");
  if (hs.allocs != hl.allocs || hs.calls != hl.calls || hs.live_bytes != hl.live_bytes)
    fail_exit("s0.assertions", "battery profile differs in allocation count (%" PRIu64 " vs %" PRIu64 ")", hs.allocs, hl.allocs);
  /* the supported list printed for an unknown id is the three-profile list */
  {
    hook hu;
    superfriendo_machine *out = NULL;
    hook_init(&hu, HOOK_COUNTING);
    al = mk_alloc(&hu);
    st = superfriendo_create("unknown-profile", &al, &out, &refusal);
    if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "profile.unsupported") != 0 || out != NULL)
      fail_exit("s0.assertions", "unknown profile was not refused as profile.unsupported");
    printf("refused: %s requested=%s supported=%s\n", refusal, "unknown-profile", SUPERFRIENDO_SUPPORTED_PROFILES);
    if (strcmp(SUPERFRIENDO_SUPPORTED_PROFILES, expected_list) != 0)
      fail_exit("s0.assertions", "supported profiles are '%s', expected '%s'", SUPERFRIENDO_SUPPORTED_PROFILES, expected_list);
  }
  /* a HiROM image under the LoROM profile and the 32 KiB diagnostic image under the HiROM profile are refused, unloaded.
   * Phase 56, HEADER-02: the LoROM profile sees the structural HiROM header at 0xFFC0 and refuses the mapping mismatch. */
  refusal = NULL;
  st = superfriendo_load(ml, hirom, 0x10000u, SEED, &refusal);
  if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "snes.mapping-profile-mismatch") != 0)
    fail_exit("s0.assertions", "HiROM image under s0-ntsc-lorom: %s '%s'", superfriendo_status_name(st), refusal != NULL ? refusal : "(null)");
  if (superfriendo_snapshot(ml, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE) fail_exit("s0.assertions", "refused load left the LoROM session loaded");
  refusal = NULL;
  st = superfriendo_load(mh, good, good_size, SEED, &refusal);
  if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "snes.header-truncated") != 0)
    fail_exit("s0.assertions", "diagnostic image under s0-ntsc-hirom: %s '%s'", superfriendo_status_name(st), refusal != NULL ? refusal : "(null)");
  if (superfriendo_snapshot(mh, NULL, 0u, &needed) != SUPERFRIENDO_BAD_STATE) fail_exit("s0.assertions", "refused load left the HiROM session loaded");
  /* loaded LoROM: the size query is OK; loaded HiROM: UNSUPPORTED before the size query, *needed untouched */
  if (superfriendo_load(ml, good, good_size, SEED, &refusal) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "LoROM load of the diagnostic image failed");
  if (superfriendo_snapshot(ml, NULL, 0u, &needed) != SUPERFRIENDO_OK || needed != SUPERFRIENDO_S0_SNAPSHOT_BYTES)
    fail_exit("s0.assertions", "LoROM snapshot size query did not answer OK with the format size");
  needed = 0xDEADBEEFu;
  if (superfriendo_load(mh, hirom, 0x10000u, SEED, &refusal) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "HiROM load of the in-memory image failed");
  if (superfriendo_snapshot(mh, NULL, 0u, &needed) != SUPERFRIENDO_UNSUPPORTED || needed != 0xDEADBEEFu)
    fail_exit("s0.assertions", "HiROM snapshot size query was not UNSUPPORTED with *needed untouched");
  /* restore is refused as snapshot.profile before any length check (a 16-byte buffer would be snapshot.length otherwise) */
  refusal = NULL;
  st = superfriendo_restore(mh, dummy, (uint32_t)sizeof dummy, &refusal, &pr);
  if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "snapshot.profile") != 0)
    fail_exit("s0.assertions", "HiROM restore: %s '%s'", superfriendo_status_name(st), refusal != NULL ? refusal : "(null)");
  /* battery profile status smoke (plan 12-04): the 32 KiB diagnostic image with type 0x02 and RAM size byte 1 is accepted under the
   * battery profile only; the full power-cycle cases follow in plan 12-05 */
  if (good_size == 0x8000u && !old_supported_control) {
    uint8_t *bimg = (uint8_t *)malloc(good_size);
    uint8_t file[2100];
    uint32_t sneeded = 0xDEADBEEFu;
    if (bimg == NULL) fail_exit("s0.assertions", "buffer");
    memcpy(bimg, good, good_size);
    bimg[0x7FD6u] = 0x02u;
    bimg[0x7FD8u] = 0x01u;
    if (superfriendo_sram_export(ms, NULL, 0u, &sneeded) != SUPERFRIENDO_BAD_STATE || sneeded != 0xDEADBEEFu)
      fail_exit("s0.assertions", "battery export before load was not BAD_STATE");
    refusal = NULL;
    if (superfriendo_load(ml, bimg, good_size, SEED, &refusal) != SUPERFRIENDO_UNSUPPORTED || refusal == NULL ||
        strcmp(refusal, "snes.cartridge-unsupported") != 0)
      fail_exit("s0.assertions", "SRAM image under s0-ntsc-lorom: '%s'", refusal != NULL ? refusal : "(null)");
    if (superfriendo_load(ms, bimg, good_size, SEED, &refusal) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "battery load failed");
    if (superfriendo_sram_export(ms, NULL, 0u, &sneeded) != SUPERFRIENDO_OK || sneeded != 2100u)
      fail_exit("s0.assertions", "battery export size query: %u", (unsigned)sneeded);
    if (superfriendo_sram_export(ms, file, 2099u, &sneeded) != SUPERFRIENDO_BUFFER_TOO_SMALL || sneeded != 2100u)
      fail_exit("s0.assertions", "battery export with a short buffer was not BUFFER_TOO_SMALL");
    if (superfriendo_sram_export(ms, file, sizeof file, &sneeded) != SUPERFRIENDO_OK || sneeded != 2100u || file[0] != 0x58u || file[4] != 1u)
      fail_exit("s0.assertions", "battery export did not write the file");
    refusal = NULL;
    if (superfriendo_sram_import(ms, file, sizeof file, &refusal) != SUPERFRIENDO_OK || refusal != NULL)
      fail_exit("s0.assertions", "battery import of its own export failed");
    file[0] ^= 1u;
    if (superfriendo_sram_import(ms, file, sizeof file, &refusal) != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "sram.crc") != 0)
      fail_exit("s0.assertions", "damaged file was not refused as sram.crc");
    if (superfriendo_sram_export(ml, NULL, 0u, &sneeded) != SUPERFRIENDO_UNSUPPORTED) fail_exit("s0.assertions", "export on a no-battery profile was not UNSUPPORTED");
    if (superfriendo_snapshot(ms, NULL, 0u, &sneeded) != SUPERFRIENDO_UNSUPPORTED || sneeded != 2100u)
      fail_exit("s0.assertions", "battery snapshot size query was not UNSUPPORTED with *needed untouched");
    refusal = NULL;
    st = superfriendo_restore(ms, dummy, (uint32_t)sizeof dummy, &refusal, &pr);
    if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "snapshot.sram-unsupported") != 0)
      fail_exit("s0.assertions", "battery restore: %s '%s'", superfriendo_status_name(st), refusal != NULL ? refusal : "(null)");
    free(bimg);
  }
  /* destroy balances for all three */
  if (superfriendo_destroy(&ml) != SUPERFRIENDO_OK || superfriendo_destroy(&mh) != SUPERFRIENDO_OK || superfriendo_destroy(&ms) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "destroy failed");
  if (hl.live_bytes != 0u || hh.live_bytes != 0u || hs.live_bytes != 0u || hl.allocs != hl.frees || hh.allocs != hh.frees ||
      hs.allocs != hs.frees)
    fail_exit("s0.assertions", "profile sessions left live allocations");
  free(hirom);
}

/* ---- plan 12-03: the generated 128 KiB HiROM guest through the facade (file-backed; dispatched before the 32768-byte check) ----
 * The expectations are hand-written literals (pass 0x600d / 0, fail twin 0xdead / 0x0008); nothing is read from the image. */
static int s0_is_cart_case(const char *name) {
  return name != NULL && (strcmp(name, "hirom-guest-pass") == 0 || strcmp(name, "hirom-guest-fail") == 0 ||
                          strcmp(name, "hirom-under-lorom") == 0 ||
                          strcmp(name, "hirom-guest-wrong-expectation-control") == 0);
}

static void s0_hirom_guest_run(const uint8_t *img, uint32_t size, uint32_t want_verdict, uint32_t want_bits) {
  hook h;
  superfriendo_allocator al;
  superfriendo_machine *m = NULL;
  superfriendo_status st;
  const char *refusal = NULL;
  superfriendo_progress p;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  uint64_t total = 0u;
  const uint64_t watchdog = 3u * 1364u * 262u; /* 3 frames of master clock */
  uint32_t verdict = 0u;
  hook_init(&h, HOOK_COUNTING);
  al = mk_alloc(&h);
  st = superfriendo_create("s0-ntsc-hirom", &al, &m, &refusal);
  if (st != SUPERFRIENDO_OK || m == NULL) fail_exit("s0.assertions", "HiROM create returned %s", superfriendo_status_name(st));
  st = superfriendo_load(m, img, size, SEED, &refusal);
  if (st != SUPERFRIENDO_OK)
    fail_exit("s0.assertions", "HiROM guest load returned %s (%s)", superfriendo_status_name(st), refusal != NULL ? refusal : "no refusal");
  while (total < watchdog) {
    st = superfriendo_advance(m, 8192u, &p);
    if (st != SUPERFRIENDO_OK) fail_exit("s0.assertions", "HiROM guest advance returned %s", superfriendo_status_name(st));
    total += p.time_consumed;
    s0_read_report(m, report);
    verdict = (uint32_t)report[1] | ((uint32_t)report[2] << 8);
    if (verdict == 0x600Du || verdict == 0xDEADu) break;
  }
  if (verdict != 0x600Du && verdict != 0xDEADu)
    fail_exit("s0.assertions", "guest.timeout: no verdict within 3 frames (%" PRIu64 " clocks)", total);
  {
    uint32_t bits = (uint32_t)report[3] | ((uint32_t)report[4] << 8);
    if (report[0] != 1u || verdict != want_verdict || bits != want_bits)
      fail_exit("s0.assertions", "HiROM guest report version=%u verdict=%04x failure_bits=%04x, expected version 1 verdict %04x bits %04x",
                (unsigned)report[0], (unsigned)verdict, (unsigned)bits, (unsigned)want_verdict, (unsigned)want_bits);
  }
  s0_finish(&m, &h);
}

static void s0_hirom_under_lorom(const uint8_t *img, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  superfriendo_status st;
  const char *refusal = NULL;
  superfriendo_progress p;
  hook_init(&h, HOOK_COUNTING);
  m = new_s0_machine(&h);
  st = superfriendo_load(m, img, size, SEED, &refusal);
  if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, "snes.mapping-profile-mismatch") != 0)
    fail_exit("s0.assertions", "HiROM guest under s0-ntsc-lorom: %s '%s'", superfriendo_status_name(st), refusal != NULL ? refusal : "(null)");
  st = superfriendo_advance(m, 8192u, &p);
  if (st != SUPERFRIENDO_BAD_STATE) fail_exit("s0.assertions", "advance after the refused load returned %s, expected BAD_STATE", superfriendo_status_name(st));
  s0_finish(&m, &h);
}

static int s0_cart_contract_case(const char *name, const uint8_t *img, uint32_t size) {
  if (img == NULL || size != 131072u) {
    fprintf(stderr, "HiROM contract cases require the generated 128 KiB image\n");
    return 2;
  }
  if (strcmp(name, "hirom-guest-pass") == 0) s0_hirom_guest_run(img, size, 0x600Du, 0u);
  else if (strcmp(name, "hirom-guest-fail") == 0) s0_hirom_guest_run(img, size, 0xDEADu, 0x0008u);
  else if (strcmp(name, "hirom-guest-wrong-expectation-control") == 0) s0_hirom_guest_run(img, size, 0x600Du, 0u); /* fed the fail twin */
  else s0_hirom_under_lorom(img, size);
  printf("CASE s0-%s ok\n", name);
  return 0;
}

/* ---- plan 12-05: the generated SRAM guest through the facade (battery profile s0-ntsc-lorom-sram) ----
 * --content is the SRAM PASS image (32768 bytes); --other-content is the fail twin (sram-fail-twin) or the S0 diagnostic PASS image
 * (sram-facade-status, sram-snapshot-refused). Every expected number is a hand-written literal: boot kind 1 (blank) or 2
 * (written), sum 0xFC00 (eight 256-byte permutation blocks: 8 * 32640 = 261120 = 0x3FC00), verdict 0x600d or 0xdead, failure bits
 * 0x0001 blank, 0x0002 sum, 0x0004 pattern, 0x0008 mirror, 0x0010 discriminator, file total 2100 (48 + 2048 + 4). The CRC-32C below
 * is written here and shares nothing with the library. */
#define SG_PROFILE "s0-ntsc-lorom-sram"
#define SG_FILE 2100u
#define SG_WATCHDOG (8u * 357368u) /* 8 frames of master clock */

static int s0_is_sram_case(const char *name) {
  static const char *const names[] = {"sram-power-cycle",
                                      "sram-reload-same-machine",
                                      "sram-no-import",
                                      "sram-flipped-byte",
                                      "sram-fail-twin",
                                      "sram-wrong-size-files",
                                      "sram-facade-status",
                                      "sram-snapshot-refused",
                                      "sram-power-cycle-wrong-expectation-control",
                                      "sram-wrong-size-files-wrong-id-control"};
  size_t i;
  if (name == NULL) return 0;
  for (i = 0u; i < sizeof names / sizeof names[0]; i++)
    if (strcmp(name, names[i]) == 0) return 1;
  return 0;
}

static uint32_t sg_crc(const uint8_t *p, uint32_t n) {
  uint32_t crc = 0xFFFFFFFFu;
  uint32_t i;
  uint32_t k;
  for (i = 0u; i < n; i++) {
    crc ^= (uint32_t)p[i];
    for (k = 0u; k < 8u; k++) crc = (crc & 1u) != 0u ? (crc >> 1) ^ 0x82F63B78u : crc >> 1;
  }
  return crc ^ 0xFFFFFFFFu;
}

static void sg_crc_selfcheck(void) {
  static const uint8_t digits[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  if (sg_crc(digits, 9u) != 0xE3069283u) fail_exit("s0.assertions", "independent CRC-32C of 123456789 is not 0xE3069283");
}

static void sg_put32(uint8_t *p, uint32_t at, uint32_t v) {
  p[at] = (uint8_t)(v & 0xFFu);
  p[at + 1u] = (uint8_t)((v >> 8) & 0xFFu);
  p[at + 2u] = (uint8_t)((v >> 16) & 0xFFu);
  p[at + 3u] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t sg_get32(const uint8_t *p, uint32_t at) {
  return (uint32_t)p[at] | ((uint32_t)p[at + 1u] << 8) | ((uint32_t)p[at + 2u] << 16) | ((uint32_t)p[at + 3u] << 24);
}

static void sg_reseal(uint8_t *file, uint32_t n) { sg_put32(file, n - 4u, sg_crc(file, n - 4u)); }

static uint32_t sg_pat(uint32_t i) { return (i & 0xFFu) ^ 0xA5u; }

typedef struct sg_rep {
  uint32_t version, verdict, bits, kind, sum;
} sg_rep;

static superfriendo_machine *sg_create(hook *h, const char *profile) {
  superfriendo_allocator al;
  superfriendo_machine *m = NULL;
  superfriendo_status st;
  hook_init(h, HOOK_COUNTING);
  al = mk_alloc(h);
  st = superfriendo_create(profile, &al, &m, NULL);
  if (st != SUPERFRIENDO_OK || m == NULL) fail_exit("s0.assertions", "create %s returned %s", profile, superfriendo_status_name(st));
  return m;
}

static superfriendo_machine *sg_new(hook *h, const uint8_t *img, uint32_t size, uint64_t seed) {
  superfriendo_machine *m = sg_create(h, SG_PROFILE);
  const char *refusal = NULL;
  superfriendo_status st = superfriendo_load(m, img, size, seed, &refusal);
  if (st != SUPERFRIENDO_OK) fail_exit("s0.assertions", "SRAM guest load returned %s (%s)", superfriendo_status_name(st), refusal != NULL ? refusal : "no refusal");
  return m;
}

/* Advances in 8192-clock chunks until the verdict word is final, with a watchdog of 8 frames; a run past it is guest.timeout. */
static void sg_run(superfriendo_machine *m, sg_rep *r) {
  uint64_t total = 0u;
  uint8_t rp[SUPERFRIENDO_S0_REPORT_BYTES];
  uint32_t verdict = 0u;
  superfriendo_progress p;
  while (total < SG_WATCHDOG) {
    superfriendo_status st = superfriendo_advance(m, 8192u, &p);
    if (st != SUPERFRIENDO_OK) fail_exit("s0.assertions", "SRAM guest advance returned %s", superfriendo_status_name(st));
    total += p.time_consumed;
    s0_read_report(m, rp);
    verdict = (uint32_t)rp[1] | ((uint32_t)rp[2] << 8);
    if ((verdict == 0x600Du || verdict == 0xDEADu) && rp[0] == 1u) break;
    verdict = 0u;
  }
  if (verdict == 0u) fail_exit("s0.assertions", "guest.timeout: no verdict within 8 frames (%" PRIu64 " clocks)", total);
  r->version = rp[0];
  r->verdict = verdict;
  r->bits = (uint32_t)rp[3] | ((uint32_t)rp[4] << 8);
  r->kind = (uint32_t)rp[5] | ((uint32_t)rp[6] << 8);
  r->sum = (uint32_t)rp[7] | ((uint32_t)rp[8] << 8);
}

static void sg_want(const sg_rep *r, const char *what, uint32_t verdict, uint32_t bits, uint32_t kind, uint32_t sum) {
  if (r->version != 1u || r->verdict != verdict || r->bits != bits || r->kind != kind || r->sum != sum)
    fail_exit("s0.assertions", "%s: version=%u verdict=%04x bits=%04x kind=%u sum=%04x, expected verdict %04x bits %04x kind %u sum %04x", what,
              (unsigned)r->version, (unsigned)r->verdict, (unsigned)r->bits, (unsigned)r->kind, (unsigned)r->sum, (unsigned)verdict,
              (unsigned)bits, (unsigned)kind, (unsigned)sum);
}

/* Size query, then the exact export; payload equals the independent pattern when `pattern` is set, trailer equals the independent CRC. */
static void sg_export(const superfriendo_machine *m, uint8_t *out, int pattern, const char *where) {
  uint32_t needed = 0xDEADBEEFu;
  uint32_t i;
  superfriendo_status st = superfriendo_sram_export(m, NULL, 0u, &needed);
  if (st != SUPERFRIENDO_OK || needed != SG_FILE) fail_exit("s0.assertions", "%s: export size query %s needed=%u", where, superfriendo_status_name(st), (unsigned)needed);
  needed = 0xDEADBEEFu;
  st = superfriendo_sram_export(m, out, SG_FILE, &needed);
  if (st != SUPERFRIENDO_OK || needed != SG_FILE) fail_exit("s0.assertions", "%s: export %s needed=%u", where, superfriendo_status_name(st), (unsigned)needed);
  if (pattern)
    for (i = 0u; i < 2048u; i++)
      if (out[48u + i] != (uint8_t)sg_pat(i)) fail_exit("s0.assertions", "%s: exported payload byte %u is %02x, expected %02x", where, (unsigned)i, (unsigned)out[48u + i], (unsigned)sg_pat(i));
  if (sg_get32(out, SG_FILE - 4u) != sg_crc(out, SG_FILE - 4u)) fail_exit("s0.assertions", "%s: export trailer differs from the independent CRC-32C", where);
}

static void sg_import_ok(superfriendo_machine *m, const uint8_t *file, uint32_t n, const char *where) {
  const char *refusal = "untouched";
  superfriendo_status st = superfriendo_sram_import(m, file, n, &refusal);
  if (st != SUPERFRIENDO_OK || refusal != NULL) fail_exit("s0.assertions", "%s: import returned %s '%s'", where, superfriendo_status_name(st), refusal != NULL ? refusal : "(null)");
}

static void sg_check_image(const uint8_t *img, uint32_t size) {
  if (img == NULL || size != 32768u) {
    fprintf(stderr, "SRAM contract cases require the generated 32 KiB SRAM image\n");
    exit(2);
  }
  sg_crc_selfcheck();
}

/* Boot 1 on a blank machine, export, destroy; boot 2 on a NEW machine (another seed) with the file imported before the first advance. */
static void s0_sram_power_cycle(const uint8_t *img, uint32_t size, uint32_t want_sum) {
  hook h1;
  hook h2;
  superfriendo_machine *m;
  uint8_t file[SG_FILE];
  sg_rep r;
  m = sg_new(&h1, img, size, SEED);
  sg_run(m, &r);
  sg_want(&r, "boot 1", 0x600Du, 0u, 1u, want_sum);
  sg_export(m, file, 1, "boot 1");
  s0_finish(&m, &h1);
  m = sg_new(&h2, img, size, 0x0FEDCBA987654321ull);
  sg_import_ok(m, file, SG_FILE, "boot 2");
  sg_run(m, &r);
  sg_want(&r, "boot 2", 0x600Du, 0u, 2u, want_sum);
  s0_finish(&m, &h2);
}

static void s0_sram_reload_same_machine(const uint8_t *img, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint8_t file[SG_FILE];
  sg_rep r;
  uint32_t i;
  m = sg_new(&h, img, size, SEED);
  sg_run(m, &r);
  sg_want(&r, "boot 1", 0x600Du, 0u, 1u, 0xFC00u);
  /* a reload of the SAME machine with a new seed and no import: the array is zero before the run (zero-fill proof) and the guest reads blank */
  if (superfriendo_load(m, img, size, 0x0FEDCBA987654321ull, NULL) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "reload failed");
  sg_export(m, file, 0, "after reload");
  for (i = 0u; i < 2048u; i++)
    if (file[48u + i] != 0u) fail_exit("s0.assertions", "reload left cartridge RAM byte %u non-zero (%02x)", (unsigned)i, (unsigned)file[48u + i]);
  sg_run(m, &r);
  sg_want(&r, "reload", 0x600Du, 0u, 1u, 0xFC00u);
  s0_finish(&m, &h);
}

static void s0_sram_no_import(const uint8_t *img, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  sg_rep r;
  m = sg_new(&h, img, size, SEED);
  sg_run(m, &r);
  sg_want(&r, "boot 1", 0x600Du, 0u, 1u, 0xFC00u);
  s0_finish(&m, &h);
  m = sg_new(&h, img, size, 0x0FEDCBA987654321ull); /* boot 2 without the file: the power cycle lost the data */
  sg_run(m, &r);
  sg_want(&r, "boot 2 without import", 0x600Du, 0u, 1u, 0xFC00u);
  s0_finish(&m, &h);
}

static void s0_sram_flipped_byte(const uint8_t *img, uint32_t size) {
  hook h;
  superfriendo_machine *m;
  uint8_t file[SG_FILE];
  sg_rep r;
  m = sg_new(&h, img, size, SEED);
  sg_run(m, &r);
  sg_export(m, file, 1, "boot 1");
  s0_finish(&m, &h);
  /* p(100) = 100 xor 0xA5 = 0xC1; the changed file has a valid trailer, so the import accepts it and the guest judges it */
  if (file[48u + 100u] != 0xC1u) fail_exit("s0.assertions", "payload byte 100 is %02x, expected c1", (unsigned)file[48u + 100u]);
  file[48u + 100u] = 0xC0u;
  sg_reseal(file, SG_FILE);
  m = sg_new(&h, img, size, 0x0FEDCBA987654321ull);
  sg_import_ok(m, file, SG_FILE, "flipped byte");
  sg_run(m, &r);
  sg_want(&r, "flipped byte", 0xDEADu, 0x0006u, 2u, 0xFBFFu);
  s0_finish(&m, &h);
}

static void s0_sram_fail_twin(const uint8_t *twin, uint32_t twin_size) {
  hook h;
  superfriendo_machine *m;
  sg_rep r;
  m = sg_new(&h, twin, twin_size, SEED);
  sg_run(m, &r);
  sg_want(&r, "fail twin", 0xDEADu, 0x0002u, 1u, 0xFC00u);
  s0_finish(&m, &h);
}

/* Refusal rows: `want_len_id` is the id expected for the length-0 file (sram.length; the control passes sram.size). */
static void sg_refuse(superfriendo_machine *m, const uint8_t *bytes, uint32_t n, const char *id, const uint8_t *before, const char *row) {
  const char *refusal = NULL;
  uint8_t after[SG_FILE];
  superfriendo_status st = superfriendo_sram_import(m, bytes, n, &refusal);
  if (st != SUPERFRIENDO_UNSUPPORTED || refusal == NULL || strcmp(refusal, id) != 0)
    fail_exit("s0.assertions", "%s: import returned %s '%s', expected UNSUPPORTED '%s'", row, superfriendo_status_name(st), refusal != NULL ? refusal : "(null)", id);
  sg_export(m, after, 1, row);
  if (memcmp(after, before, SG_FILE) != 0) fail_exit("s0.assertions", "%s: a refused import changed the machine", row);
}

static void s0_sram_wrong_size_files(const uint8_t *img, uint32_t size, const char *want_len_id) {
  hook h1;
  hook h2;
  superfriendo_machine *m;
  uint8_t good[SG_FILE];
  uint8_t before[SG_FILE];
  uint8_t work[4148];
  static const uint32_t lengths[] = {51u, 52u, 2099u, 2101u};
  sg_rep r;
  uint32_t i;
  const char *refusal = "untouched";
  m = sg_new(&h1, img, size, SEED);
  sg_run(m, &r);
  sg_export(m, good, 1, "boot 1");
  s0_finish(&m, &h1);
  m = sg_new(&h2, img, size, 0x0FEDCBA987654321ull);
  sg_import_ok(m, good, SG_FILE, "baseline import");
  sg_export(m, before, 1, "baseline");
  sg_refuse(m, good, 0u, want_len_id, before, "length 0 with a non-NULL pointer");
  memset(work, 0, sizeof work);
  memcpy(work, good, SG_FILE);
  for (i = 0u; i < sizeof lengths / sizeof lengths[0]; i++) sg_refuse(m, work, lengths[i], "sram.length", before, "wrong length");
  /* header claiming 4096 bytes of RAM over the 2048-byte body, trailer recomputed: the length matches the cartridge, the size does not */
  memcpy(work, good, SG_FILE);
  sg_put32(work, 36u, 4096u);
  sg_reseal(work, SG_FILE);
  sg_refuse(m, work, SG_FILE, "sram.size", before, "header size 4096 over a 2048 body");
  memcpy(work, good, SG_FILE);
  sg_put32(work, 36u, 3000u);
  sg_reseal(work, SG_FILE);
  sg_refuse(m, work, SG_FILE, "sram.size", before, "header size 3000");
  /* a 4148-byte file (header and body of 4096) does not fit a 2 KiB cartridge: length first */
  memset(work, 0, sizeof work);
  memcpy(work, good, 48u);
  sg_put32(work, 36u, 4096u);
  sg_reseal(work, 4148u);
  sg_refuse(m, work, 4148u, "sram.length", before, "4148-byte file on a 2 KiB cartridge");
  /* one-byte flips without recomputing the trailer: header, payload, trailer */
  memcpy(work, good, SG_FILE);
  work[6] ^= 1u;
  sg_refuse(m, work, SG_FILE, "sram.crc", before, "header flip");
  memcpy(work, good, SG_FILE);
  work[48u + 10u] ^= 1u;
  sg_refuse(m, work, SG_FILE, "sram.crc", before, "payload flip");
  memcpy(work, good, SG_FILE);
  work[SG_FILE - 1u] ^= 1u;
  sg_refuse(m, work, SG_FILE, "sram.crc", before, "trailer flip");
  /* NULL bytes is an argument error, the refusal id is untouched */
  if (superfriendo_sram_import(m, NULL, SG_FILE, &refusal) != SUPERFRIENDO_INVALID_ARGUMENT || strcmp(refusal, "untouched") != 0)
    fail_exit("s0.assertions", "import with NULL bytes was not INVALID_ARGUMENT with the id untouched");
  s0_finish(&m, &h2);
}

static void sg_expect_status(superfriendo_status got, superfriendo_status want, const char *row) {
  if (got != want) fail_exit("s0.assertions", "%s: returned %s, expected %s", row, superfriendo_status_name(got), superfriendo_status_name(want));
}

/* The status table through the real facade. `diag` is the S0 diagnostic PASS image (no battery RAM). */
static void s0_sram_facade_status(const uint8_t *img, uint32_t size, const uint8_t *diag, uint32_t diag_size) {
  hook h;
  superfriendo_machine *m;
  uint32_t needed = 0xDEADBEEFu;
  const char *refusal = "untouched";
  uint8_t file[SG_FILE];
  uint8_t second[SG_FILE];
  uint8_t sentinel[SG_FILE];
  superfriendo_progress p;
  uint32_t i;
  if (diag == NULL || diag_size != 32768u) {
    fprintf(stderr, "sram-facade-status needs --other-content with the S0 diagnostic PASS image\n");
    exit(2);
  }
  memset(file, 0x5A, sizeof file);
  /* L0: both UNSUPPORTED, import names sram.unsupported */
  m = sg_create(&h, "diag-l0");
  sg_expect_status(superfriendo_sram_export(m, NULL, 0u, &needed), SUPERFRIENDO_UNSUPPORTED, "L0 export");
  if (needed != 0xDEADBEEFu) fail_exit("s0.assertions", "L0 export touched *needed");
  sg_expect_status(superfriendo_sram_import(m, file, SG_FILE, &refusal), SUPERFRIENDO_UNSUPPORTED, "L0 import");
  if (refusal == NULL || strcmp(refusal, "sram.unsupported") != 0) fail_exit("s0.assertions", "L0 import refusal id");
  s0_finish(&m, &h);
  /* battery profile before load: both BAD_STATE, outputs untouched */
  refusal = "untouched";
  m = sg_create(&h, SG_PROFILE);
  sg_expect_status(superfriendo_sram_export(m, NULL, 0u, &needed), SUPERFRIENDO_BAD_STATE, "export before load");
  sg_expect_status(superfriendo_sram_import(m, file, SG_FILE, &refusal), SUPERFRIENDO_BAD_STATE, "import before load");
  if (needed != 0xDEADBEEFu || strcmp(refusal, "untouched") != 0) fail_exit("s0.assertions", "before-load calls touched an output");
  /* a loaded no-SRAM cartridge under the battery profile: both UNSUPPORTED */
  if (superfriendo_load(m, diag, diag_size, SEED, NULL) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "no-RAM cartridge load under the battery profile failed");
  sg_expect_status(superfriendo_sram_export(m, NULL, 0u, &needed), SUPERFRIENDO_UNSUPPORTED, "no-RAM export");
  refusal = NULL;
  sg_expect_status(superfriendo_sram_import(m, file, SG_FILE, &refusal), SUPERFRIENDO_UNSUPPORTED, "no-RAM import");
  if (refusal == NULL || strcmp(refusal, "sram.unsupported") != 0) fail_exit("s0.assertions", "no-RAM import refusal id");
  s0_finish(&m, &h);
  /* a loaded machine under the confirmed profile: both UNSUPPORTED */
  m = new_s0_loaded(&h, diag, diag_size);
  sg_expect_status(superfriendo_sram_export(m, NULL, 0u, &needed), SUPERFRIENDO_UNSUPPORTED, "confirmed-profile export");
  refusal = NULL;
  sg_expect_status(superfriendo_sram_import(m, file, SG_FILE, &refusal), SUPERFRIENDO_UNSUPPORTED, "confirmed-profile import");
  if (refusal == NULL || strcmp(refusal, "sram.unsupported") != 0) fail_exit("s0.assertions", "confirmed-profile import refusal id");
  s0_finish(&m, &h);
  /* the SRAM cartridge */
  m = sg_new(&h, img, size, SEED);
  needed = 0xDEADBEEFu;
  sg_expect_status(superfriendo_sram_export(m, NULL, 0u, NULL), SUPERFRIENDO_INVALID_ARGUMENT, "export with NULL needed");
  sg_expect_status(superfriendo_sram_export(m, NULL, 5u, &needed), SUPERFRIENDO_INVALID_ARGUMENT, "export with a NULL buffer and capacity 5");
  if (needed != 0xDEADBEEFu) fail_exit("s0.assertions", "invalid export touched *needed");
  sg_expect_status(superfriendo_sram_export(m, NULL, 0u, &needed), SUPERFRIENDO_OK, "size query");
  if (needed != SG_FILE) fail_exit("s0.assertions", "size query answered %u", (unsigned)needed);
  memset(sentinel, 0x77, sizeof sentinel);
  needed = 0xDEADBEEFu;
  sg_expect_status(superfriendo_sram_export(m, sentinel, 2099u, &needed), SUPERFRIENDO_BUFFER_TOO_SMALL, "undersized buffer");
  if (needed != SG_FILE) fail_exit("s0.assertions", "undersized export answered %u", (unsigned)needed);
  for (i = 0u; i < SG_FILE; i++)
    if (sentinel[i] != 0x77u) fail_exit("s0.assertions", "undersized export wrote byte %u", (unsigned)i);
  sg_export(m, file, 0, "exact buffer");
  sg_export(m, second, 0, "second export");
  if (memcmp(file, second, SG_FILE) != 0) fail_exit("s0.assertions", "two exports differ");
  sg_import_ok(m, file, SG_FILE, "import of its own export at clock 0");
  if (superfriendo_advance(m, 8192u, &p) != SUPERFRIENDO_OK) fail_exit("s0.assertions", "advance failed");
  refusal = "untouched";
  sg_expect_status(superfriendo_sram_import(m, file, SG_FILE, &refusal), SUPERFRIENDO_BAD_STATE, "import after the first advance");
  if (strcmp(refusal, "untouched") != 0) fail_exit("s0.assertions", "BAD_STATE import touched the refusal id");
  s0_finish(&m, &h);
}

static void s0_sram_snapshot_refused(const uint8_t *img, uint32_t size, const uint8_t *diag, uint32_t diag_size) {
  hook h1;
  hook h2;
  superfriendo_machine *m;
  superfriendo_machine *ml;
  uint8_t *snap;
  uint8_t *foreign;
  uint8_t before[SG_FILE];
  uint8_t after[SG_FILE];
  uint32_t needed = 0xDEADBEEFu;
  uint32_t i;
  const char *refusal = NULL;
  superfriendo_progress p;
  sg_rep r;
  if (diag == NULL || diag_size != 32768u) {
    fprintf(stderr, "sram-snapshot-refused needs --other-content with the S0 diagnostic PASS image\n");
    exit(2);
  }
  snap = (uint8_t *)malloc(SUPERFRIENDO_S0_SNAPSHOT_BYTES);
  foreign = (uint8_t *)malloc(SUPERFRIENDO_S0_SNAPSHOT_BYTES);
  if (snap == NULL || foreign == NULL) fail_exit("s0.assertions", "buffer");
  memset(snap, 0x77, SUPERFRIENDO_S0_SNAPSHOT_BYTES);
  /* a snapshot of a loaded confirmed-profile machine: the foreign bytes a restore would receive */
  hook_init(&h2, HOOK_COUNTING);
  ml = new_s0_loaded(&h2, diag, diag_size);
  needed = 0u;
  sg_expect_status(superfriendo_snapshot(ml, foreign, SUPERFRIENDO_S0_SNAPSHOT_BYTES, &needed), SUPERFRIENDO_OK, "snapshot of the confirmed profile");
  if (needed != SUPERFRIENDO_S0_SNAPSHOT_BYTES) fail_exit("s0.assertions", "snapshot size %u", (unsigned)needed);
  s0_finish(&ml, &h2);
  m = sg_new(&h1, img, size, SEED);
  sg_run(m, &r);
  sg_want(&r, "boot 1", 0x600Du, 0u, 1u, 0xFC00u);
  sg_export(m, before, 1, "before");
  needed = 0xDEADBEEFu;
  sg_expect_status(superfriendo_snapshot(m, NULL, 0u, &needed), SUPERFRIENDO_UNSUPPORTED, "snapshot size query");
  if (needed != 0xDEADBEEFu) fail_exit("s0.assertions", "snapshot size query touched *needed");
  sg_expect_status(superfriendo_snapshot(m, snap, SUPERFRIENDO_S0_SNAPSHOT_BYTES, &needed), SUPERFRIENDO_UNSUPPORTED, "snapshot with a full buffer");
  if (needed != 0xDEADBEEFu) fail_exit("s0.assertions", "snapshot touched *needed");
  for (i = 0u; i < SUPERFRIENDO_S0_SNAPSHOT_BYTES; i++)
    if (snap[i] != 0x77u) fail_exit("s0.assertions", "refused snapshot wrote byte %u", (unsigned)i);
  sg_expect_status(superfriendo_restore(m, foreign, SUPERFRIENDO_S0_SNAPSHOT_BYTES, &refusal, &p), SUPERFRIENDO_UNSUPPORTED, "restore of a foreign snapshot");
  if (refusal == NULL || strcmp(refusal, "snapshot.sram-unsupported") != 0)
    fail_exit("s0.assertions", "restore refusal is '%s'", refusal != NULL ? refusal : "(null)");
  sg_export(m, after, 1, "after");
  if (memcmp(before, after, SG_FILE) != 0) fail_exit("s0.assertions", "a refused snapshot call changed the cartridge RAM");
  s0_finish(&m, &h1);
  free(foreign);
  free(snap);
}

static int s0_sram_contract_case(const char *name, const uint8_t *img, uint32_t size, const uint8_t *other, uint32_t other_size) {
  sg_check_image(img, size);
  if (strcmp(name, "sram-power-cycle") == 0) s0_sram_power_cycle(img, size, 0xFC00u);
  else if (strcmp(name, "sram-power-cycle-wrong-expectation-control") == 0) s0_sram_power_cycle(img, size, 0xFC01u);
  else if (strcmp(name, "sram-reload-same-machine") == 0) s0_sram_reload_same_machine(img, size);
  else if (strcmp(name, "sram-no-import") == 0) s0_sram_no_import(img, size);
  else if (strcmp(name, "sram-flipped-byte") == 0) s0_sram_flipped_byte(img, size);
  else if (strcmp(name, "sram-fail-twin") == 0) {
    if (other == NULL || other_size != 32768u) {
      fprintf(stderr, "sram-fail-twin needs --other-content with the SRAM fail twin\n");
      return 2;
    }
    s0_sram_fail_twin(other, other_size);
  } else if (strcmp(name, "sram-wrong-size-files") == 0) s0_sram_wrong_size_files(img, size, "sram.length");
  else if (strcmp(name, "sram-wrong-size-files-wrong-id-control") == 0) s0_sram_wrong_size_files(img, size, "sram.size");
  else if (strcmp(name, "sram-facade-status") == 0) s0_sram_facade_status(img, size, other, other_size);
  else s0_sram_snapshot_refused(img, size, other, other_size);
  printf("CASE s0-%s ok\n", name);
  return 0;
}

static int s0_contract_case(const char *name, uint8_t *good, uint32_t good_size, const uint8_t *other,
                            uint32_t other_size) {
  if (s0_is_cart_case(name)) return s0_cart_contract_case(name, good, good_size); /* before the 32768-byte check */
  if (s0_is_sram_case(name)) return s0_sram_contract_case(name, good, good_size, other, other_size);
  if (name == NULL || good == NULL || good_size != 32768u) {
    fprintf(stderr, "S0 contract cases require a generated 32 KiB PASS image\n");
    return 2;
  }
  if (strcmp(name, "report-before-load") == 0) s0_case_report_before_load();
  else if (strcmp(name, "create-cart-profiles") == 0) s0_case_create_cart_profiles(good, good_size, 0);
  else if (strcmp(name, "create-cart-profiles-old-supported-control") == 0) s0_case_create_cart_profiles(good, good_size, 1);
  else if (strcmp(name, "report-size-query") == 0) s0_case_report_size_query(good, good_size);
  else if (strcmp(name, "report-null-capacity") == 0) s0_case_report_null_capacity(good, good_size);
  else if (strcmp(name, "snapshot-roundtrip") == 0) s0_case_snapshot_roundtrip(good, good_size);
  else if (strcmp(name, "snapshot-size-query") == 0) s0_case_snapshot_size_query(good, good_size);
  else if (strcmp(name, "snapshot-too-small") == 0) s0_case_snapshot_too_small(good, good_size);
  else if (strcmp(name, "snapshot-null-rules") == 0) s0_case_snapshot_null_rules(good, good_size);
  else if (strcmp(name, "snapshot-l0-unsupported") == 0) s0_case_snapshot_l0_unsupported(good, good_size);
  else if (strcmp(name, "snapshot-before-load") == 0) s0_case_snapshot_before_load(good, good_size);
  else if (strcmp(name, "trace-read-before-load") == 0) s0_case_trace_read_before_load(good, good_size);
  else if (strcmp(name, "trace-read-window") == 0) s0_case_trace_read_window(good, good_size);
  else if (strcmp(name, "fault-before-load") == 0) s0_case_fault_before_load(good, good_size);
  else if (strcmp(name, "fault-null-rules") == 0) s0_case_fault_null_rules(good, good_size);
  else if (strcmp(name, "fault-zero") == 0) s0_case_fault_zero(good, good_size);
  else if (strcmp(name, "fault-l0-unsupported") == 0) s0_case_fault_l0_unsupported(good, good_size);
  else if (strcmp(name, "fault-no-allocation") == 0) s0_case_fault_no_allocation(good, good_size);
  else if (strcmp(name, "fault-restore-zero") == 0) s0_case_fault_restore_zero(good, good_size);
  else if (strcmp(name, "admission-declared") == 0) s0_case_admission_declared(good, good_size);
  else if (strcmp(name, "admission-before-load") == 0) s0_case_admission_before_load(good, good_size);
  else if (strcmp(name, "admission-null-rules") == 0) s0_case_admission_null_rules(good, good_size);
  else if (strcmp(name, "admission-l0-unsupported") == 0) s0_case_admission_l0_unsupported(good, good_size);
  else if (strcmp(name, "admission-no-allocation") == 0) s0_case_admission_no_allocation(good, good_size);
  else if (strcmp(name, "admission-restore-zero") == 0) s0_case_admission_restore_zero(good, good_size);
  else if (strcmp(name, "observation-before-load") == 0) s0_case_observation_before_load(good, good_size);
  else if (strcmp(name, "observation-null-rules") == 0) s0_case_observation_null_rules(good, good_size);
  else if (strcmp(name, "observation-l0-unsupported") == 0) s0_case_observation_l0_unsupported(good, good_size);
  else if (strcmp(name, "observation-no-allocation") == 0) s0_case_observation_no_allocation(good, good_size);
  else if (strcmp(name, "restore-before-load") == 0) s0_case_restore_before_load(good, good_size);
  else if (strcmp(name, "restore-wrong-content") == 0 && other != NULL)
    s0_case_restore_wrong_content(good, good_size, other, other_size);
  else if (strcmp(name, "restore-flip-regions") == 0) s0_case_restore_flip_regions(good, good_size);
  else if (strcmp(name, "restore-refusal-twin") == 0) s0_case_restore_refusal_twin(good, good_size);
  else if (strcmp(name, "snapshot-no-allocation") == 0) s0_case_snapshot_no_allocation(good, good_size);
  else if (strcmp(name, "report-undersized") == 0) s0_case_report_undersized(good, good_size);
  else if (strcmp(name, "report-idempotent") == 0) s0_case_report_idempotent(good, good_size);
  else if (strcmp(name, "wram-before-load") == 0) s0_case_wram_before_load();
  else if (strcmp(name, "wram-bounds") == 0) s0_case_wram_bounds(good, good_size);
  else if (strcmp(name, "unloaded-lifecycle") == 0) s0_case_unloaded_lifecycle(good, good_size);
  else if (strcmp(name, "advance-null-output") == 0) s0_case_advance_null_output(good, good_size);
  else if (strcmp(name, "video-copy-boundaries") == 0) s0_case_video_copy_boundaries(good, good_size);
  else if (strcmp(name, "audio-copy-boundaries") == 0) s0_case_audio_copy_boundaries(good, good_size);
  else if (strcmp(name, "audio-zero-length-null") == 0) s0_case_audio_zero_length_null(good, good_size);
  else if (strcmp(name, "copy-immutability") == 0) s0_case_copy_immutability(good, good_size);
  else if (strcmp(name, "allocation-create") == 0) s0_case_allocation_create(good, good_size, 0);
  else if (strcmp(name, "allocation-create-skipped-control") == 0) s0_case_allocation_create(good, good_size, 1);
  else if (strcmp(name, "allocation-load") == 0 && other != NULL)
    s0_case_allocation_load(good, good_size, other, other_size, 0);
  else if (strcmp(name, "allocation-load-skipped-control") == 0 && other != NULL)
    s0_case_allocation_load(good, good_size, other, other_size, 1);
  else if (strcmp(name, "instance-isolation") == 0 && other != NULL)
    s0_case_instance_isolation(good, good_size, other, other_size);
  else if (strcmp(name, "fresh-repeat-poison") == 0)
    s0_case_fresh_repeat_poison(good, good_size);
  else if (strcmp(name, "state-change-control") == 0 && other != NULL)
    s0_case_state_change_control(good, good_size, other, other_size);
  else if (strcmp(name, "stream-alias-control") == 0) {
    hook ha;
    hook hb;
    superfriendo_machine *a;
    superfriendo_machine *b;
    hook_init(&ha, HOOK_COUNTING);
    hook_init(&hb, HOOK_COUNTING);
    a = new_s0_loaded(&ha, good, good_size);
    b = new_s0_loaded(&hb, good, good_size);
    s0_advance_twins(a, b, 110000u, "stream-alias-control");
    s0_finish(&a, &ha);
    s0_finish(&b, &hb);
  }
  else if (strcmp(name, "reload-success") == 0 && other != NULL)
    s0_case_successful_reload(good, good_size, other, other_size);
  else if (strcmp(name, "copier-admitted") == 0 && other != NULL)
    s0_case_copier_admitted(good, good_size, other, other_size);
  else if (strcmp(name, "refusal-nonpow2") == 0 && other != NULL)
    s0_case_refusal(good, good_size, other, other_size, "snes.declared-size-mismatch", name);
  else if (strcmp(name, "refusal-region-ambiguous") == 0 && other != NULL)
    s0_case_refusal(good, good_size, other, other_size, "snes.region-ambiguous", name);
  else if (strcmp(name, "refusal-truncated") == 0)
    s0_case_refusal(good, good_size, good, good_size - 1u, "snes.size-too-small", name);
  else if (strcmp(name, "refusal-unsupported-chip") == 0 && other != NULL)
    s0_case_refusal(good, good_size, other, other_size, "snes.cartridge-unsupported", name);
  else if (strcmp(name, "refusal-sram") == 0 && other != NULL)
    s0_case_refusal(good, good_size, other, other_size, "snes.sram-unsupported", name);
  else {
    fprintf(stderr, "unknown or incomplete S0 contract case: %s\n", name != NULL ? name : "(null)");
    return 2;
  }
  printf("CASE s0-%s ok\n", name);
  return 0;
}

static void case_destroy_null_ptr_ok(const uint8_t *c, uint32_t n) {
  superfriendo_machine *p = NULL;
  (void)c;
  (void)n;
  CHECK(superfriendo_destroy(&p) == SUPERFRIENDO_OK);
  CHECK(p == NULL);
}

static void case_destroy_null_invalid(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  hook_init(&h, HOOK_COUNTING);
  CHECK(superfriendo_destroy(NULL) == SUPERFRIENDO_INVALID_ARGUMENT);
  m = new_loaded(&h, c, n);
  CHECK(h.live_bytes != 0u);
  CHECK(superfriendo_destroy(&m) == SUPERFRIENDO_OK);
  CHECK(m == NULL); /* destroy clears the caller's pointer */
  CHECK(h.live_bytes == 0u && h.allocs == h.frees);
  CHECK(superfriendo_destroy(&m) == SUPERFRIENDO_OK); /* now the OK no-op */
}

static void case_create_null_allocator_invalid(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_allocator al;
  superfriendo_allocator no_alloc;
  superfriendo_allocator no_free;
  superfriendo_machine *sentinel = (superfriendo_machine *)(void *)g_sentinel_object;
  superfriendo_machine *out;
  const char *ref;
  const char *ref_sentinel = (const char *)(void *)g_sentinel_object;
  superfriendo_machine *m = NULL;
  (void)c;
  (void)n;
  hook_init(&h, HOOK_COUNTING);
  al = mk_alloc(&h);
  no_alloc = al;
  no_alloc.alloc = NULL;
  no_free = al;
  no_free.free = NULL;

  out = sentinel;
  ref = ref_sentinel;
  CHECK(superfriendo_create("diag-l0", NULL, &out, &ref) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(out == sentinel && ref == ref_sentinel);
  CHECK(superfriendo_create("diag-l0", &no_alloc, &out, &ref) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(out == sentinel && ref == ref_sentinel);
  CHECK(superfriendo_create("diag-l0", &no_free, &out, &ref) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(out == sentinel && ref == ref_sentinel);
  CHECK(superfriendo_create(NULL, &al, &out, &ref) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(out == sentinel && ref == ref_sentinel);
  CHECK(superfriendo_create("diag-l0", &al, NULL, &ref) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(ref == ref_sentinel);
  CHECK(h.calls == 0u && h.allocs == 0u); /* nothing was allocated by any refused call */
  /* a NULL refusal_id out-parameter is allowed */
  CHECK(superfriendo_create("diag-l0", &al, &m, NULL) == SUPERFRIENDO_OK);
  finish(&m, &h);
}

/* The installed profile registry accepts the S0 cartridge target as a distinct machine kind. */
static void case_s0_profile(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_allocator al;
  superfriendo_machine *m = NULL;
  (void)c;
  (void)n;
  hook_init(&h, HOOK_COUNTING);
  al = mk_alloc(&h);
  CHECK(superfriendo_create("s0-ntsc-lorom", &al, &m, NULL) == SUPERFRIENDO_OK);
  CHECK(m != NULL);
  finish(&m, &h);
}

static void case_read_report_unsupported_l0(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  uint8_t report[SUPERFRIENDO_S0_REPORT_BYTES];
  uint32_t needed = 0xDEADBEEFu;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  memset(report, 0xEE, sizeof report);
  CHECK(superfriendo_read_report(m, NULL, 0u, &needed) == SUPERFRIENDO_UNSUPPORTED);
  CHECK(needed == 0xDEADBEEFu);
  CHECK(superfriendo_read_report(m, report, sizeof report, &needed) == SUPERFRIENDO_UNSUPPORTED);
  CHECK(needed == 0xDEADBEEFu && is_filled(report, sizeof report, 0xEEu));
  finish(&m, &h);
}

static void case_advance_before_load_bad_state(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  superfriendo_video_desc vd;
  superfriendo_audio_desc ad;
  uint32_t needed;
  hook_init(&h, HOOK_COUNTING);
  m = new_machine(&h);
  SENT(p);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_BAD_STATE);
  CHECK(UNTOUCHED(p));
  CHECK(superfriendo_set_input(m, 0u, 1u, 0u) == SUPERFRIENDO_BAD_STATE);
  SENT(vd);
  SENT(ad);
  needed = 0xDEADBEEFu;
  CHECK(superfriendo_read_video(m, &vd, NULL, 0u, &needed) == SUPERFRIENDO_BAD_STATE);
  CHECK(UNTOUCHED(vd) && needed == 0xDEADBEEFu);
  CHECK(superfriendo_read_audio(m, &ad, NULL, 0u, &needed) == SUPERFRIENDO_BAD_STATE);
  CHECK(UNTOUCHED(ad) && needed == 0xDEADBEEFu);
  /* the refused calls did not disturb the lifecycle: load, then advance works */
  CHECK(superfriendo_load(m, c, n, SEED, NULL) == SUPERFRIENDO_OK);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK && p.ticks == 4u);
  finish(&m, &h);
}

static void case_video_before_frame_bad_state(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  superfriendo_video_desc vd;
  superfriendo_audio_desc ad;
  uint32_t needed;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  SENT(vd);
  SENT(ad);
  needed = 0xDEADBEEFu;
  /* loaded, no advance yet: both reads are BAD_STATE */
  CHECK(superfriendo_read_video(m, &vd, NULL, 0u, &needed) == SUPERFRIENDO_BAD_STATE);
  CHECK(UNTOUCHED(vd) && needed == 0xDEADBEEFu);
  CHECK(superfriendo_read_audio(m, &ad, NULL, 0u, &needed) == SUPERFRIENDO_BAD_STATE);
  CHECK(UNTOUCHED(ad) && needed == 0xDEADBEEFu);
  /* one tick completes no frame (ticks_per_frame is 4): video BAD_STATE, audio is an empty chunk */
  CHECK(superfriendo_advance(m, 1u, &p) == SUPERFRIENDO_OK);
  CHECK(superfriendo_read_video(m, &vd, NULL, 0u, &needed) == SUPERFRIENDO_BAD_STATE);
  CHECK(UNTOUCHED(vd) && needed == 0xDEADBEEFu);
  CHECK(superfriendo_read_audio(m, &ad, NULL, 0u, &needed) == SUPERFRIENDO_OK);
  CHECK(ad.samples == 0u && needed == 0u);
  /* three more ticks reach tick 4: a frame completed */
  CHECK(superfriendo_advance(m, 3u, &p) == SUPERFRIENDO_OK && p.frames == 1u);
  CHECK(superfriendo_read_video(m, &vd, NULL, 0u, &needed) == SUPERFRIENDO_OK);
  /* and one more tick completes none again */
  CHECK(superfriendo_advance(m, 1u, &p) == SUPERFRIENDO_OK && p.frames == 1u);
  SENT(vd);
  needed = 0xDEADBEEFu;
  CHECK(superfriendo_read_video(m, &vd, NULL, 0u, &needed) == SUPERFRIENDO_BAD_STATE);
  CHECK(UNTOUCHED(vd) && needed == 0xDEADBEEFu);
  finish(&m, &h);
}

static void case_read_size_query(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  superfriendo_video_desc vd;
  superfriendo_audio_desc ad;
  uint32_t needed;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK);
  /* hand-derived from the spec: 32 x 16 frame at 2 bytes per pixel; frame 0 holds floor(400/3) = 133 samples */
  SENT(vd);
  needed = 0xDEADBEEFu;
  CHECK(superfriendo_read_video(m, &vd, NULL, 0u, &needed) == SUPERFRIENDO_OK);
  CHECK(needed == 1024u && vd.width == 32u && vd.height == 16u && vd.stride == 64u);
  CHECK(vd.format == SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE && vd.field == 0u && vd.region == SUPERFRIENDO_VIDEO_REGION_NONE &&
        vd.time_consumed == 4u);
  SENT(ad);
  needed = 0xDEADBEEFu;
  CHECK(superfriendo_read_audio(m, &ad, NULL, 0u, &needed) == SUPERFRIENDO_OK);
  CHECK(needed == 532u && ad.samples == 133u && ad.rate == 8000u && ad.channels == 2u);
  CHECK(ad.format == SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO && ad.time_consumed == 4u);
  finish(&m, &h);
}

static void case_read_null_with_capacity_invalid(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  superfriendo_video_desc vd;
  superfriendo_audio_desc ad;
  uint32_t needed;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK);
  SENT(vd);
  SENT(ad);
  needed = 0xDEADBEEFu;
  CHECK(superfriendo_read_video(m, &vd, NULL, 1u, &needed) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(UNTOUCHED(vd) && needed == 0xDEADBEEFu);
  CHECK(superfriendo_read_audio(m, &ad, NULL, 1u, &needed) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(UNTOUCHED(ad) && needed == 0xDEADBEEFu);
  CHECK(superfriendo_read_video(m, NULL, NULL, 0u, &needed) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(superfriendo_read_video(m, &vd, NULL, 0u, NULL) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(superfriendo_read_audio(NULL, &ad, NULL, 0u, &needed) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(UNTOUCHED(vd) && UNTOUCHED(ad) && needed == 0xDEADBEEFu);
  finish(&m, &h);
}

static void case_read_too_small(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  superfriendo_video_desc vd;
  superfriendo_audio_desc ad;
  uint8_t vbuf[SNAP_VIDEO_MAX];
  uint8_t abuf[SNAP_AUDIO_MAX];
  uint32_t needed;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK);
  /* video needs 1024 bytes, audio 532 (see read_size_query) */
  memset(vbuf, 0xEE, sizeof vbuf);
  memset(abuf, 0xEE, sizeof abuf);
  SENT(vd);
  SENT(ad);
  needed = 0u;
  CHECK(superfriendo_read_video(m, &vd, vbuf, 1023u, &needed) == SUPERFRIENDO_BUFFER_TOO_SMALL);
  CHECK(needed == 1024u && UNTOUCHED(vd) && is_filled(vbuf, sizeof vbuf, 0xEEu));
  needed = 0u;
  CHECK(superfriendo_read_video(m, &vd, vbuf, 0u, &needed) == SUPERFRIENDO_BUFFER_TOO_SMALL); /* non-NULL buffer, capacity 0 */
  CHECK(needed == 1024u && UNTOUCHED(vd) && is_filled(vbuf, sizeof vbuf, 0xEEu));
  needed = 0u;
  CHECK(superfriendo_read_audio(m, &ad, abuf, 531u, &needed) == SUPERFRIENDO_BUFFER_TOO_SMALL);
  CHECK(needed == 532u && UNTOUCHED(ad) && is_filled(abuf, sizeof abuf, 0xEEu));
  /* the machine is unchanged: exact-size reads still work and the progress did not move */
  CHECK(superfriendo_read_video(m, &vd, vbuf, 1024u, &needed) == SUPERFRIENDO_OK && needed == 1024u);
  CHECK(superfriendo_read_audio(m, &ad, abuf, 532u, &needed) == SUPERFRIENDO_OK && needed == 532u);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK && p.ticks == 8u);
  finish(&m, &h);
}

static void case_read_idempotent(const uint8_t *c, uint32_t n) {
  hook h;
  hook before;
  superfriendo_machine *m;
  superfriendo_progress p;
  superfriendo_video_desc vd1;
  superfriendo_video_desc vd2;
  superfriendo_audio_desc ad1;
  superfriendo_audio_desc ad2;
  uint8_t v1[SNAP_VIDEO_MAX];
  uint8_t v2[SNAP_VIDEO_MAX];
  uint8_t a1[SNAP_AUDIO_MAX];
  uint8_t a2[SNAP_AUDIO_MAX];
  uint32_t nv1;
  uint32_t nv2;
  uint32_t na1;
  uint32_t na2;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  /* input 0x0085 from tick 1: bit 7 selects the tall 32 x 32 frame, cells 0 and 2 are lit, audio is a tone */
  CHECK(superfriendo_set_input(m, 0u, 0x0085u, 1u) == SUPERFRIENDO_OK);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK);
  before = h;
  memset(v1, 0, sizeof v1);
  memset(v2, 0xFF, sizeof v2); /* different fill: a read that skipped bytes would show it */
  memset(a1, 0, sizeof a1);
  memset(a2, 0xFF, sizeof a2);
  CHECK(superfriendo_read_video(m, &vd1, v1, sizeof v1, &nv1) == SUPERFRIENDO_OK);
  CHECK(superfriendo_read_video(m, &vd2, v2, sizeof v2, &nv2) == SUPERFRIENDO_OK);
  CHECK(superfriendo_read_audio(m, &ad1, a1, sizeof a1, &na1) == SUPERFRIENDO_OK);
  CHECK(superfriendo_read_audio(m, &ad2, a2, sizeof a2, &na2) == SUPERFRIENDO_OK);
  CHECK(nv1 == 2048u && nv1 == nv2 && vd1.height == 32u && vd1.width == 32u);
  CHECK(memcmp(&vd1, &vd2, sizeof vd1) == 0 && memcmp(v1, v2, nv1) == 0);
  CHECK(na1 == na2 && na1 == 532u && memcmp(&ad1, &ad2, sizeof ad1) == 0 && memcmp(a1, a2, na1) == 0);
  /* spec: cell 0 (top-left) is lit 0x7FFF, cell 1 is dark, cell 2 is lit; the tone is non-silent */
  CHECK(v1[0] == 0xFFu && v1[1] == 0x7Fu);
  CHECK(v1[2 * 8u] == 0x00u && v1[2 * 8u + 1u] == 0x00u);
  CHECK(v1[2 * 16u] == 0xFFu && v1[2 * 16u + 1u] == 0x7Fu);
  CHECK(!is_filled(a1, na1, 0u));
  CHECK(hook_same(&before, &h)); /* reads never call a hook */
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK && p.ticks == 8u); /* and never advance the machine */
  finish(&m, &h);
}

static void case_set_input_past_invalid(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK);
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK && p.ticks == 8u);
  CHECK(superfriendo_set_input(m, 0u, 1u, 7u) == SUPERFRIENDO_INVALID_ARGUMENT); /* before the current tick */
  CHECK(superfriendo_set_input(m, 0u, 1u, 0u) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(superfriendo_set_input(m, 0u, 1u, 8u) == SUPERFRIENDO_OK);               /* the current tick is allowed */
  CHECK(superfriendo_set_input(m, 0u, 2u, 8u) == SUPERFRIENDO_INVALID_ARGUMENT); /* not strictly after the queued event */
  CHECK(superfriendo_set_input(m, 0u, 2u, 7u) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(superfriendo_set_input(m, 0u, 3u, 9u) == SUPERFRIENDO_OK);
  /* the refused calls queued nothing: exactly the two accepted events are applied */
  CHECK(superfriendo_advance(m, 4u, &p) == SUPERFRIENDO_OK);
  CHECK(p.events_applied == 2u);
  finish(&m, &h);
}

static void case_set_input_port_unsupported(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  /* the header says port must be 0 and state at most 0xFFFF; a violation is INVALID_ARGUMENT */
  CHECK(superfriendo_set_input(m, 1u, 1u, 0u) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(superfriendo_set_input(m, 0xFFFFFFFFu, 1u, 0u) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(superfriendo_set_input(m, 0u, 0x10000u, 0u) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(superfriendo_set_input(m, 0u, 0xFFFFu, 0u) == SUPERFRIENDO_OK);
  CHECK(superfriendo_set_input(NULL, 0u, 1u, 1u) == SUPERFRIENDO_INVALID_ARGUMENT);
  /* only the valid event took effect: one tick with latch 0xFFFF gives latch_xor = 0xFFFF (spec step 2) */
  CHECK(superfriendo_advance(m, 1u, &p) == SUPERFRIENDO_OK);
  CHECK(p.events_applied == 1u && p.latch_xor == 0xFFFFu);
  finish(&m, &h);
}

static void case_set_input_queue_full_bad_state(const uint8_t *c, uint32_t n) {
  /* The case name is the plan's. The header (the contract this test enforces) makes a full queue
   * RESOURCE_EXHAUSTED, not BAD_STATE: 16 events are pending, the 17th is refused. */
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  uint32_t i;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  for (i = 0u; i < 16u; i++) CHECK(superfriendo_set_input(m, 0u, i + 1u, i) == SUPERFRIENDO_OK);
  CHECK(superfriendo_set_input(m, 0u, 0x20u, 16u) == SUPERFRIENDO_RESOURCE_EXHAUSTED);
  CHECK(superfriendo_set_input(m, 0u, 0x20u, 17u) == SUPERFRIENDO_RESOURCE_EXHAUSTED);
  /* the refused 17th was not queued: 16 events apply over 16 ticks, and the drained queue accepts again */
  CHECK(superfriendo_advance(m, 16u, &p) == SUPERFRIENDO_OK);
  CHECK(p.events_applied == 16u);
  CHECK(superfriendo_set_input(m, 0u, 0x20u, 16u) == SUPERFRIENDO_OK);
  finish(&m, &h);
}

static void case_advance_units_invalid(const uint8_t *c, uint32_t n) {
  hook h;
  superfriendo_machine *m;
  superfriendo_progress p;
  hook_init(&h, HOOK_COUNTING);
  m = new_loaded(&h, c, n);
  SENT(p);
  CHECK(superfriendo_advance(m, 0u, &p) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(UNTOUCHED(p));
  CHECK(superfriendo_advance(m, 65u, &p) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(UNTOUCHED(p));
  CHECK(superfriendo_advance(m, UINT64_MAX, &p) == SUPERFRIENDO_INVALID_ARGUMENT);
  CHECK(UNTOUCHED(p));
  CHECK(superfriendo_advance(m, 4u, NULL) == SUPERFRIENDO_INVALID_ARGUMENT);
  /* progress did not move: 64 units is the maximum and brings the machine to tick 64, frame 16 */
  CHECK(superfriendo_advance(m, 64u, &p) == SUPERFRIENDO_OK);
  CHECK(p.ticks == 64u && p.frames == 16u && p.time_consumed == 64u);
  CHECK(superfriendo_advance(m, 1u, &p) == SUPERFRIENDO_OK && p.ticks == 65u);
  finish(&m, &h);
}

static void case_status_names(const uint8_t *c, uint32_t n) {
  const char *names[6];
  superfriendo_status s;
  int i;
  int j;
  (void)c;
  (void)n;
  for (s = 0; s < 6; s++) {
    names[s] = superfriendo_status_name(s);
    CHECK(names[s] != NULL);
  }
  CHECK(strcmp(names[0], "OK") == 0 && strcmp(names[1], "INVALID_ARGUMENT") == 0);
  CHECK(strcmp(names[2], "UNSUPPORTED") == 0 && strcmp(names[3], "BUFFER_TOO_SMALL") == 0);
  CHECK(strcmp(names[4], "RESOURCE_EXHAUSTED") == 0 && strcmp(names[5], "BAD_STATE") == 0);
  for (i = 0; i < 6; i++) {
    for (j = i + 1; j < 6; j++) CHECK(strcmp(names[i], names[j]) != 0);
  }
  /* an unknown status has one fixed name, distinct from every real one */
  CHECK(superfriendo_status_name(6) != NULL && superfriendo_status_name(-1) != NULL && superfriendo_status_name(999) != NULL);
  CHECK(strcmp(superfriendo_status_name(6), superfriendo_status_name(-1)) == 0 && strcmp(superfriendo_status_name(6), superfriendo_status_name(999)) == 0);
  for (i = 0; i < 6; i++) CHECK(strcmp(names[i], superfriendo_status_name(6)) != 0);
}

typedef struct case_entry {
  const char *name;
  void (*fn)(const uint8_t *, uint32_t);
} case_entry;

static const case_entry g_cases[] = {
    {"destroy_null_ptr_ok", case_destroy_null_ptr_ok},
    {"destroy_null_invalid", case_destroy_null_invalid},
    {"create_null_allocator_invalid", case_create_null_allocator_invalid},
    {"s0_profile", case_s0_profile},
    {"read_report_unsupported_l0", case_read_report_unsupported_l0},
    {"advance_before_load_bad_state", case_advance_before_load_bad_state},
    {"video_before_frame_bad_state", case_video_before_frame_bad_state},
    {"read_size_query", case_read_size_query},
    {"read_null_with_capacity_invalid", case_read_null_with_capacity_invalid},
    {"read_too_small", case_read_too_small},
    {"read_idempotent", case_read_idempotent},
    {"set_input_past_invalid", case_set_input_past_invalid},
    {"set_input_port_unsupported", case_set_input_port_unsupported},
    {"set_input_queue_full_bad_state", case_set_input_queue_full_bad_state},
    {"advance_units_invalid", case_advance_units_invalid},
    {"status_names", case_status_names},
};

static int run_case(const char *name, const uint8_t *c, uint32_t n) {
  size_t i;
  for (i = 0u; i < sizeof g_cases / sizeof g_cases[0]; i++) {
    if (strcmp(g_cases[i].name, name) == 0) {
      g_case = g_cases[i].name;
      g_cases[i].fn(c, n);
      printf("CASE %s ok\n", name);
      return 0;
    }
  }
  fprintf(stderr, "unknown case: %s\n", name);
  return 2;
}

/* ============================================================================== main ===== */

static int usage(void) {
  fprintf(stderr,
          "usage: superfriendo-contract smoke --content PATH\n"
          "       superfriendo-contract refusal-twin --content PATH [--diverge-control]\n"
          "       superfriendo-contract alloc-sweep --content PATH [--hook counting|never-fail|never-free] [--expect-fail TOKEN]\n"
          "       superfriendo-contract s0-guest --content PATH --expect pass|fail\n"
          "       superfriendo-contract s0-case NAME --content PASS.sfc [--other-content PATH] [--expect-fail TOKEN]\n"
          "       superfriendo-contract case NAME --content PATH\n");
  return 2;
}

int main(int argc, char **argv) {
  const char *sub;
  const char *content_path = NULL;
  const char *other_content_path = NULL;
  const char *case_name = NULL;
  const char *expected = NULL;
  int diverge = 0;
  int mode = HOOK_COUNTING;
  int a;
  uint8_t content[256];
  uint32_t content_size = 0u;

  if (argc < 2) return usage();
  sub = argv[1];
  a = 2;
  if (strcmp(sub, "case") == 0 || strcmp(sub, "s0-case") == 0) {
    if (argc < 3) return usage();
    case_name = argv[2];
    a = 3;
  }
  for (; a < argc; a++) {
    if (strcmp(argv[a], "--content") == 0 && a + 1 < argc) {
      content_path = argv[++a];
    } else if (strcmp(argv[a], "--other-content") == 0 && a + 1 < argc && strcmp(sub, "s0-case") == 0) {
      other_content_path = argv[++a];
    } else if (strcmp(argv[a], "--expect") == 0 && a + 1 < argc && strcmp(sub, "s0-guest") == 0) {
      expected = argv[++a];
    } else if (strcmp(argv[a], "--diverge-control") == 0 && strcmp(sub, "refusal-twin") == 0) {
      diverge = 1;
    } else if (strcmp(argv[a], "--hook") == 0 && a + 1 < argc && strcmp(sub, "alloc-sweep") == 0) {
      const char *v = argv[++a];
      if (strcmp(v, "counting") == 0) mode = HOOK_COUNTING;
      else if (strcmp(v, "never-fail") == 0) mode = HOOK_NEVER_FAIL;
      else if (strcmp(v, "never-free") == 0) mode = HOOK_NEVER_FREE;
      else return usage();
    } else if (strcmp(argv[a], "--expect-fail") == 0 && a + 1 < argc &&
               (strcmp(sub, "alloc-sweep") == 0 || strcmp(sub, "s0-case") == 0)) {
      g_expect_fail = argv[++a];
    } else {
      return usage();
    }
  }
  if (content_path == NULL) return usage();
  if (strcmp(sub, "smoke") == 0) return smoke(content_path);
  if (strcmp(sub, "s0-guest") == 0) {
    if (expected == NULL) return usage();
    return s0_guest(content_path, expected);
  }
  if (strcmp(sub, "s0-case") == 0) {
    uint8_t *good;
    uint8_t *other = NULL;
    uint32_t good_size = 0u;
    uint32_t other_size = 0u;
    int result;
    if (case_name == NULL) return usage();
    good = read_s0_file(content_path, &good_size);
    if (good == NULL) { fprintf(stderr, "cannot read S0 content: %s\n", content_path); return 2; }
    if (other_content_path != NULL) {
      other = read_s0_file(other_content_path, &other_size);
      if (other == NULL) {
        fprintf(stderr, "cannot read other S0 content: %s\n", other_content_path);
        free(good);
        return 2;
      }
    }
    result = s0_contract_case(case_name, good, good_size, other, other_size);
    free(other);
    free(good);
    return result;
  }
  if (!read_file(content_path, content, (uint32_t)sizeof content, &content_size)) {
    fprintf(stderr, "cannot read content: %s\n", content_path);
    return 2;
  }
  if (strcmp(sub, "refusal-twin") == 0) return refusal_twin(content, content_size, diverge);
  if (strcmp(sub, "alloc-sweep") == 0) return alloc_sweep(content, content_size, mode);
  if (strcmp(sub, "case") == 0) return run_case(case_name, content, content_size);
  return usage();
}
