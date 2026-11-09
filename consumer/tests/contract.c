/*
 * xkq-contract - C consumer of the installed xkq package (plan 01-04; plan 01-08 adds more
 * subcommands to this executable). The consumer is the oracle: it checks the core against
 * values derived by hand from fixtures/l0/diag-l0.spec, never against the core's own output.
 *
 *   xkq-contract smoke --content PATH
 *     exit 0 pass; 1 an assertion failed (prints FAIL-REASON: smoke.FIELD);
 *     2 usage, unreadable content or a refusal (prints REFUSED: ID).
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xkq/xkq.h"

#ifndef XKQ_BUILD_ID
#error "XKQ_BUILD_ID must be defined (consumer/CMakeLists.txt requires it non-empty)"
#endif

/* ---- counting allocator: fresh allocations are returned as-is (not filled) ---- */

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

#define FAIL(field)                          \
  do {                                       \
    printf("FAIL-REASON: smoke.%s\n", field); \
    return 1;                                \
  } while (0)

/* Samples of toy frame F for audio_num/audio_den = 400/3 (spec: floor((F+1)*400/3) - floor(F*400/3)). */
static uint32_t expected_samples(uint64_t f) { return (uint32_t)(((f + 1u) * 400u) / 3u - (f * 400u) / 3u); }

static int read_file(const char *path, uint8_t *buf, uint32_t cap, uint32_t *size) {
  FILE *fp = fopen(path, "rb");
  size_t n;
  if (fp == NULL) return 0;
  n = fread(buf, 1u, cap, fp);
  fclose(fp);
  *size = (uint32_t)n;
  return 1;
}

static int smoke(const char *content_path) {
  uint8_t content[256];
  uint32_t content_size = 0u;
  counting cnt = {0u, 0u, 0u};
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
  alloc.ctx = &cnt;
  alloc.alloc = count_alloc;
  alloc.free = count_free;

  st = xkq_create("diag-l0", &alloc, &m, &refusal);
  if (st != XKQ_OK) {
    printf("REFUSED: %s\n", refusal != NULL ? refusal : xkq_status_name(st));
    return 2;
  }
  st = xkq_load(m, content, content_size, 0x0123456789abcdefull, &refusal);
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

int main(int argc, char **argv) {
  if (argc == 4 && strcmp(argv[1], "smoke") == 0 && strcmp(argv[2], "--content") == 0) {
    return smoke(argv[3]);
  }
  fprintf(stderr, "usage: xkq-contract smoke --content PATH\n");
  return 2;
}
