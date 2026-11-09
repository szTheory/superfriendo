/*
 * xkq-contract - C consumer of the installed xkq package (plan 01-04 created it with `smoke`;
 * plan 01-08 adds the refusal, allocation-failure and lifecycle cases). The consumer is the
 * oracle: it checks the core against values derived by hand from fixtures/l0/diag-l0.spec and
 * against the behavioural contract in include/xkq/xkq.h, never against the core's own output.
 *
 *   xkq-contract smoke --content PATH
 *   xkq-contract refusal-twin --content PATH [--diverge-control]
 *   xkq-contract alloc-sweep --content PATH [--hook counting|never-fail|never-free] [--expect-fail TOKEN]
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

#include "xkq/xkq.h"

#ifndef XKQ_BUILD_ID
#error "XKQ_BUILD_ID must be defined (consumer/CMakeLists.txt requires it non-empty)"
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

typedef struct hook {
  uint64_t calls;      /* alloc calls since the last arm, failed ones included (the ordinal counter) */
  uint64_t allocs;     /* successful allocations */
  uint64_t frees;
  uint64_t live_bytes;
  uint64_t fail_at;    /* 1-based ordinal of the alloc call to fail; 0 = never */
  uint64_t injected;   /* allocations this hook actually failed */
  int mode;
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
  h->calls += 1u;
  if (h->mode != HOOK_NEVER_FAIL && h->fail_at != 0u && h->calls == h->fail_at) {
    h->injected += 1u;
    return NULL;
  }
  p = malloc(bytes);
  if (p != NULL) {
    h->allocs += 1u;
    h->live_bytes += bytes;
  }
  return p;
}

static void hook_free_fn(void *ctx, void *ptr, uint32_t bytes) {
  hook *h = (hook *)ctx;
  if (ptr == NULL) return;
  /* never-free withholds only the accounting; the memory is really released so the control
   * itself leaks nothing. The destroy-time live-bytes check is what must notice. */
  if (h->mode != HOOK_NEVER_FREE) {
    h->frees += 1u;
    h->live_bytes -= bytes;
  }
  free(ptr);
}

static xkq_allocator mk_alloc(hook *h) {
  xkq_allocator a;
  a.ctx = h;
  a.alloc = hook_alloc_fn;
  a.free = hook_free_fn;
  return a;
}

static int hook_same(const hook *a, const hook *b) {
  return a->calls == b->calls && a->allocs == b->allocs && a->frees == b->frees &&
         a->live_bytes == b->live_bytes;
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
  xkq_allocator alloc;
  xkq_machine *m = NULL;
  const char *refusal = NULL;
  xkq_status st;
  xkq_progress p;
  xkq_progress last;
  xkq_video_desc vd;
  xkq_audio_desc ad;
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

  st = xkq_create("diag-l0", &alloc, &m, &refusal);
  if (st != XKQ_OK) {
    printf("REFUSED: %s\n", refusal != NULL ? refusal : xkq_status_name(st));
    return 2;
  }
  st = xkq_load(m, content, content_size, SEED, &refusal);
  if (st != XKQ_OK) {
    printf("REFUSED: %s\n", refusal != NULL ? refusal : xkq_status_name(st));
    (void)xkq_destroy(&m);
    return 2;
  }

  for (i = 0u; i < 16u; i++) {
    st = xkq_advance(m, 4u, &p);
    if (st != XKQ_OK) FAIL("advance");
    last = p;
    if (p.ticks != 4u * (uint64_t)(i + 1u)) FAIL("ticks");
    if (p.frames != (uint64_t)(i + 1u)) FAIL("frames");
    if (p.time_consumed != 4u) FAIL("time_consumed");

    /* video: size query, then copy; idle machine, so a 32x16 frame of zero pixels */
    st = xkq_read_video(m, &vd, NULL, 0u, &needed);
    if (st != XKQ_OK) FAIL("video_query");
    if (needed != 32u * 16u * 2u || vd.width != 32u || vd.height != 16u) FAIL("video_size");
    vbuf = (uint8_t *)malloc(needed);
    if (vbuf == NULL) FAIL("oom");
    st = xkq_read_video(m, &vd, vbuf, needed, &needed);
    if (st != XKQ_OK) FAIL("video_copy");
    if (vd.format != XKQ_VIDEO_FORMAT_15BIT_LE || vd.stride != 64u || vd.field != 0u || vd.reserved != 0u ||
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
    st = xkq_read_audio(m, &ad, NULL, 0u, &needed);
    if (st != XKQ_OK) FAIL("audio_query");
    if (ad.samples != expected_samples(i) || needed != ad.samples * 4u) FAIL("audio_samples");
    if (ad.rate != 8000u || ad.channels != 2u || ad.format != XKQ_AUDIO_FORMAT_S16LE_STEREO ||
        ad.time_consumed != 4u) {
      FAIL("audio_desc");
    }
    abuf = (uint8_t *)malloc(needed > 0u ? needed : 1u);
    if (abuf == NULL) FAIL("oom");
    st = xkq_read_audio(m, &ad, abuf, needed, &needed);
    if (st != XKQ_OK) FAIL("audio_copy");
    for (k = 0u; k < needed; k++) {
      if (abuf[k] != 0u) FAIL("audio_silence");
    }
    free(abuf);
    abuf = NULL;
    audio_total += ad.samples;
  }
  if (last.audio_samples_total != audio_total || audio_total != 2133u) FAIL("audio_total");

  st = xkq_destroy(&m);
  if (st != XKQ_OK || m != NULL) FAIL("destroy");

  printf("build_id=%s\n", XKQ_BUILD_ID);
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

/* ============================================================== snapshots and twins ======== */

#define SNAP_VIDEO_MAX 2048u /* 32 x 32 x 2 bytes, the largest diag-l0 frame */
#define SNAP_AUDIO_MAX 8192u

/* Everything observable after one advance: the progress record, the copied-out video (descriptor
 * and bytes) and audio, and each call's status. Compared member by member (no padding reads). */
typedef struct snap {
  xkq_status st_adv;
  xkq_progress progress;
  xkq_status st_video;
  xkq_video_desc vd;
  uint32_t vneeded;
  uint8_t video[SNAP_VIDEO_MAX];
  xkq_status st_audio;
  xkq_audio_desc ad;
  uint32_t aneeded;
  uint8_t audio[SNAP_AUDIO_MAX];
} snap;

static void take_snap(xkq_machine *m, uint64_t units, snap *s) {
  uint32_t need = 0u;
  xkq_status st;
  memset(s, 0, sizeof *s);
  s->st_adv = xkq_advance(m, units, &s->progress);
  if (s->st_adv != XKQ_OK) return;
  s->st_video = xkq_read_video(m, &s->vd, NULL, 0u, &need);
  if (s->st_video == XKQ_OK) {
    if (need > SNAP_VIDEO_MAX) fail_exit("contract.snap", "video needs %" PRIu32 " bytes", need);
    st = xkq_read_video(m, &s->vd, s->video, need, &s->vneeded);
    if (st != XKQ_OK) fail_exit("contract.snap", "video copy returned %s", xkq_status_name(st));
  }
  s->st_audio = xkq_read_audio(m, &s->ad, NULL, 0u, &need);
  if (s->st_audio == XKQ_OK) {
    if (need > SNAP_AUDIO_MAX) fail_exit("contract.snap", "audio needs %" PRIu32 " bytes", need);
    st = xkq_read_audio(m, &s->ad, s->audio, need, &s->aneeded);
    if (st != XKQ_OK) fail_exit("contract.snap", "audio copy returned %s", xkq_status_name(st));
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
static void advance_twins(xkq_machine *a, xkq_machine *b, uint64_t total, uint64_t step, const char *token,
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
static xkq_machine *make_session(hook *h, const uint8_t *content, uint32_t size) {
  xkq_allocator al = mk_alloc(h);
  xkq_machine *m = NULL;
  xkq_progress p;
  if (xkq_create("diag-l0", &al, &m, NULL) != XKQ_OK) fail_exit("contract.setup", "create failed");
  if (xkq_load(m, content, size, SEED, NULL) != XKQ_OK) fail_exit("contract.setup", "load of the good content failed");
  if (xkq_set_input(m, 0u, 0x0001u, 2u) != XKQ_OK) fail_exit("contract.setup", "set_input failed");
  if (xkq_advance(m, 4u, &p) != XKQ_OK || xkq_advance(m, 4u, &p) != XKQ_OK) {
    fail_exit("contract.setup", "advance failed");
  }
  return m;
}

static void destroy_checked(xkq_machine **m, const hook *h, const char *token) {
  if (xkq_destroy(m) != XKQ_OK || *m != NULL) fail_exit(token, "destroy failed or did not clear the pointer");
  if (h->live_bytes != 0u || h->allocs != h->frees) {
    fail_exit(token, "allocator not balanced after destroy: allocs=%" PRIu64 " frees=%" PRIu64 " live=%" PRIu64,
              h->allocs, h->frees, h->live_bytes);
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
  xkq_machine *a;
  xkq_machine *b;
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
    xkq_status st;
    if (diverge && i == 0u) {
      /* control: A gets a SUCCESSFUL load of a valid variant at the refusal point */
      st = xkq_load(a, variant, 32u, SEED, &refusal);
      if (st != XKQ_OK) fail_exit("refusal.wrong-id", "control: the valid variant load returned %s", xkq_status_name(st));
    } else {
      st = xkq_load(a, c->bytes, c->size, SEED, &refusal);
      if ((st != XKQ_UNSUPPORTED && st != XKQ_INVALID_ARGUMENT) || refusal == NULL || strcmp(refusal, c->id) != 0) {
        fail_exit("refusal.wrong-id", "%s: status %s refusal '%s', expected refusal '%s'", c->name, xkq_status_name(st),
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
    xkq_allocator al;
    xkq_machine *out = NULL;
    const char *refusal = NULL;
    xkq_status st;
    hook_init(&h, HOOK_COUNTING);
    al = mk_alloc(&h);
    st = xkq_create("unknown-profile", &al, &out, &refusal);
    if (st != XKQ_UNSUPPORTED || refusal == NULL || strcmp(refusal, "profile.unsupported") != 0) {
      fail_exit("refusal.wrong-id", "unknown profile: status %s refusal '%s'", xkq_status_name(st),
                refusal != NULL ? refusal : "(null)");
    }
    if (out != NULL || h.calls != 0u || h.allocs != 0u || h.live_bytes != 0u) {
      fail_exit("refusal.state-changed", "unknown profile: out=%p hook calls=%" PRIu64, (void *)out, h.calls);
    }
    printf("refused: %s requested=%s supported=%s\n", refusal, "unknown-profile", XKQ_SUPPORTED_PROFILES);
    printf("CASE create-unknown-profile ok\n");
  }

  /* A refused load on a fresh unloaded instance leaves it unloaded. */
  {
    hook h;
    xkq_allocator al;
    xkq_machine *m = NULL;
    const char *refusal = NULL;
    xkq_progress p;
    xkq_video_desc vd;
    xkq_audio_desc ad;
    uint32_t needed;
    hook_init(&h, HOOK_COUNTING);
    al = mk_alloc(&h);
    if (xkq_create("diag-l0", &al, &m, NULL) != XKQ_OK) fail_exit("contract.setup", "create failed");
    if (xkq_load(m, badmagic, 32u, SEED, &refusal) != XKQ_UNSUPPORTED || refusal == NULL ||
        strcmp(refusal, "content.magic") != 0) {
      fail_exit("refusal.wrong-id", "unloaded: bad magic was not refused as content.magic");
    }
    if (xkq_advance(m, 4u, &p) != XKQ_BAD_STATE || xkq_set_input(m, 0u, 1u, 0u) != XKQ_BAD_STATE ||
        xkq_read_video(m, &vd, NULL, 0u, &needed) != XKQ_BAD_STATE ||
        xkq_read_audio(m, &ad, NULL, 0u, &needed) != XKQ_BAD_STATE) {
      fail_exit("refusal.state-changed", "unloaded: a refused load left the instance usable");
    }
    /* and it can still be loaded afterwards */
    if (xkq_load(m, good, good_size, SEED, &refusal) != XKQ_OK || xkq_advance(m, 4u, &p) != XKQ_OK) {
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
  if (h->live_bytes != 0u || h->allocs != h->frees) {
    fail_exit("alloc.leak", "%s: allocs=%" PRIu64 " frees=%" PRIu64 " live=%" PRIu64, where, h->allocs, h->frees,
              h->live_bytes);
  }
}

static int alloc_sweep(const uint8_t *good, uint32_t good_size, int mode) {
  hook h;
  xkq_allocator al;
  xkq_machine *m = NULL;
  xkq_progress p;
  xkq_video_desc vd;
  xkq_audio_desc ad;
  uint8_t vbuf[SNAP_VIDEO_MAX];
  uint8_t abuf[SNAP_AUDIO_MAX];
  uint32_t needed;
  uint64_t n_create;
  uint64_t n_load;
  uint64_t n;
  uint32_t i;
  hook c0;
  xkq_status st;

  if (good_size != 32u) {
    fprintf(stderr, "the good content must be 32 bytes, got %" PRIu32 "\n", good_size);
    return 2;
  }

  /* Step 1: observe. Count the allocations inside create and inside load; prove advance and every
   * read leave the counters alone (D-34) and that destroy returns live bytes to zero. */
  hook_init(&h, mode);
  al = mk_alloc(&h);
  hook_arm(&h, 0u);
  st = xkq_create("diag-l0", &al, &m, NULL);
  if (st != XKQ_OK) fail_exit("alloc.status", "observation create returned %s", xkq_status_name(st));
  n_create = h.calls;
  hook_arm(&h, 0u);
  st = xkq_load(m, good, good_size, SEED, NULL);
  if (st != XKQ_OK) fail_exit("alloc.status", "observation load returned %s", xkq_status_name(st));
  n_load = h.calls;
  c0 = h;
  for (i = 0u; i < 4u; i++) {
    if (xkq_advance(m, 4u, &p) != XKQ_OK) fail_exit("alloc.status", "observation advance failed");
    if (xkq_set_input(m, 0u, 0x0003u, p.ticks) != XKQ_OK) fail_exit("alloc.status", "observation set_input failed");
    if (xkq_read_video(m, &vd, NULL, 0u, &needed) != XKQ_OK || needed > sizeof vbuf ||
        xkq_read_video(m, &vd, vbuf, needed, &needed) != XKQ_OK) {
      fail_exit("alloc.status", "observation video read failed");
    }
    if (xkq_read_audio(m, &ad, NULL, 0u, &needed) != XKQ_OK || needed > sizeof abuf ||
        xkq_read_audio(m, &ad, abuf, needed, &needed) != XKQ_OK) {
      fail_exit("alloc.status", "observation audio read failed");
    }
    if (!hook_same(&c0, &h)) {
      fail_exit("alloc.reads-allocate", "the machine called a hook after load: calls %" PRIu64 "->%" PRIu64 ", allocs %" PRIu64
                "->%" PRIu64 " (D-34: allocate only in create and load)",
                c0.calls, h.calls, c0.allocs, h.allocs);
    }
  }
  if (xkq_destroy(&m) != XKQ_OK || m != NULL) fail_exit("alloc.status", "observation destroy failed");
  alloc_balanced(&h, "after destroy in the observation run");
  printf("OBSERVED create=%" PRIu64 " load=%" PRIu64 " allocations; advance and reads allocate nothing\n", n_create, n_load);

  /* Step 2: create sweep. The n-th allocation inside create fails. */
  for (n = 1u; n <= n_create; n++) {
    uint64_t inj0;
    hook before;
    const char *refusal = NULL;
    xkq_machine *out = NULL;
    hook_arm(&h, n);
    inj0 = h.injected;
    before = h;
    st = xkq_create("diag-l0", &al, &out, &refusal);
    if (h.injected != inj0 + 1u) {
      if (st == XKQ_OK) (void)xkq_destroy(&out);
      fail_exit("alloc.no-failure-observed", "create ordinal %" PRIu64 " was not failed by the hook (status %s)", n,
                xkq_status_name(st));
    }
    if (st != XKQ_RESOURCE_EXHAUSTED || out != NULL || refusal != NULL) {
      fail_exit("alloc.status", "create ordinal %" PRIu64 ": status %s out=%p", n, xkq_status_name(st), (void *)out);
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
    xkq_machine *a;
    xkq_machine *b;
    const char *refusal = NULL;
    hook_init(&h, mode);
    hook_init(&hb, HOOK_COUNTING);
    a = make_session(&h, good, good_size);
    b = make_session(&hb, good, good_size);
    advance_twins(a, b, 8u, 4u, "alloc.session-changed", "before the failed load");
    hook_arm(&h, n);
    inj0 = h.injected;
    before = h;
    st = xkq_load(a, good, good_size, SEED, &refusal);
    if (h.injected != inj0 + 1u) {
      fail_exit("alloc.no-failure-observed", "load ordinal %" PRIu64 " was not failed by the hook (status %s)", n,
                xkq_status_name(st));
    }
    if (st != XKQ_RESOURCE_EXHAUSTED || refusal != NULL) {
      fail_exit("alloc.status", "load ordinal %" PRIu64 ": status %s refusal %s", n, xkq_status_name(st),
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

/* ============================================================================== main ===== */

static int usage(void) {
  fprintf(stderr,
          "usage: xkq-contract smoke --content PATH\n"
          "       xkq-contract refusal-twin --content PATH [--diverge-control]\n"
          "       xkq-contract alloc-sweep --content PATH [--hook counting|never-fail|never-free] [--expect-fail TOKEN]\n");
  return 2;
}

int main(int argc, char **argv) {
  const char *sub;
  const char *content_path = NULL;
  int diverge = 0;
  int mode = HOOK_COUNTING;
  int a;
  uint8_t content[256];
  uint32_t content_size = 0u;

  if (argc < 2) return usage();
  sub = argv[1];
  a = 2;
  for (; a < argc; a++) {
    if (strcmp(argv[a], "--content") == 0 && a + 1 < argc) {
      content_path = argv[++a];
    } else if (strcmp(argv[a], "--diverge-control") == 0 && strcmp(sub, "refusal-twin") == 0) {
      diverge = 1;
    } else if (strcmp(argv[a], "--hook") == 0 && a + 1 < argc && strcmp(sub, "alloc-sweep") == 0) {
      const char *v = argv[++a];
      if (strcmp(v, "counting") == 0) mode = HOOK_COUNTING;
      else if (strcmp(v, "never-fail") == 0) mode = HOOK_NEVER_FAIL;
      else if (strcmp(v, "never-free") == 0) mode = HOOK_NEVER_FREE;
      else return usage();
    } else if (strcmp(argv[a], "--expect-fail") == 0 && a + 1 < argc && strcmp(sub, "alloc-sweep") == 0) {
      g_expect_fail = argv[++a];
    } else {
      return usage();
    }
  }
  if (content_path == NULL) return usage();
  if (strcmp(sub, "smoke") == 0) return smoke(content_path);
  if (!read_file(content_path, content, (uint32_t)sizeof content, &content_size)) {
    fprintf(stderr, "cannot read content: %s\n", content_path);
    return 2;
  }
  if (strcmp(sub, "refusal-twin") == 0) return refusal_twin(content, content_size, diverge);
  if (strcmp(sub, "alloc-sweep") == 0) return alloc_sweep(content, content_size, mode);
  return usage();
}
