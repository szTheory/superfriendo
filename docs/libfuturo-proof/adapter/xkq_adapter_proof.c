/*
 * SCRATCH, NON-QUALIFYING, NOT PART OF THE PRODUCT. Newly authored for Superfriendo Phase 5 (LFU-01, LFU-02).
 * Host program: drives the profile "xkq-s0-ntsc-lorom-v0" ONLY through the public libfuturo lf_* API.
 * No side channel into the adapter or the xkq machine exists in this program.
 *   run CONTENT SEEDHEX END EVENT_AT EVENT_STATE OUTDIR
 *   controls CONTENT SEEDHEX
 */
#define _POSIX_C_SOURCE 200809L
#include <libfuturo/libfuturo.h>

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sha256.h" /* Superfriendo consumer/sha256.c, read-only */

#define PROFILE "xkq-s0-ntsc-lorom-v0"
#define CHUNK 1364U
#define W 256U
#define H 224U
#define STRIDE (W * 3U)
#define VBYTES (STRIDE * H)
#define AVALUES 128U

static const uint8_t DOMAIN_AUDIO[] = "xkq-audio-v0"; /* sizeof includes the NUL, as in the reference runner */

static uint8_t *read_file(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  uint8_t *buf = NULL;
  long n = 0;
  if (f == NULL) { return NULL; }
  if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
  buf = malloc((size_t)n + 1U);
  if (buf == NULL || fread(buf, 1U, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return NULL; }
  fclose(f);
  *size = (size_t)n;
  return buf;
}


/* ---- counting allocator with one armed failure ordinal (the lf_create_options hooks) ---- */
typedef struct counting {
  uint64_t calls;
  uint64_t fail_at; /* 1-based ordinal of the call that returns NULL; 0 = never */
  int64_t live;
} counting;

typedef struct header { size_t pad[2]; } header; /* keeps 16-byte alignment */

static void *c_alloc(void *ctx, size_t bytes) {
  counting *c = ctx;
  uint8_t *p = NULL;
  c->calls += 1U;
  if (c->fail_at != 0U && c->calls == c->fail_at) { return NULL; }
  p = malloc(bytes + sizeof(header));
  if (p == NULL) { return NULL; }
  c->live += 1;
  return p + sizeof(header);
}
static void c_free(void *ctx, void *ptr) {
  counting *c = ctx;
  if (ptr == NULL) { return; }
  c->live -= 1;
  free((uint8_t *)ptr - sizeof(header));
}

typedef struct stepper {
  lf_instance *inst;
  uint64_t ticks;
  uint64_t video_frames;
  uint64_t audio_total;
  uint8_t *video; /* RGB24 of the last frame */
  int16_t audio[AVALUES];
  lf_run_result res;
} stepper;

static lf_status step(stepper *s, uint32_t units) {
  lf_run_request rq;
  memset(&rq, 0, sizeof rq);
  memset(&s->res, 0, sizeof s->res);
  s->res.struct_size = sizeof s->res;
  rq.struct_size = sizeof rq;
  rq.work_units = units;
  rq.video_data = s->video;
  rq.video_capacity_bytes = VBYTES;
  rq.video_stride_bytes = STRIDE;
  rq.audio_data = s->audio;
  rq.audio_capacity_samples = AVALUES;
  return lf_advance(s->inst, &rq, &s->res);
}

static int make_config(char *out, size_t cap, const char *seedhex) {
  return snprintf(out, cap, "xkq-s0-seed-%s", seedhex) > 0;
}

static lf_status load_content(lf_instance *inst, const uint8_t *content, size_t size, const char *config) {
  lf_load_request rq;
  lf_load_result res;
  memset(&rq, 0, sizeof rq);
  memset(&res, 0, sizeof res);
  rq.struct_size = sizeof rq;
  rq.content_data = content;
  rq.content_size_bytes = size;
  rq.configuration_id = config;
  res.struct_size = sizeof res;
  return lf_load(inst, &rq, &res);
}

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8U); }

/* inverse of the RGB24 profile rule: value >> 3 per channel gives the original 5-bit field */
static void recon15(const uint8_t *rgb, uint8_t *out) {
  uint32_t i;
  for (i = 0U; i < W * H; ++i) {
    put16(out + 2U * i, (uint32_t)(rgb[3U * i] >> 3U) | ((uint32_t)(rgb[3U * i + 1U] >> 3U) << 5U) |
                            ((uint32_t)(rgb[3U * i + 2U] >> 3U) << 10U));
  }
}

static int cmd_run(int argc, char **argv) {
  const char *content_path, *seedhex, *outdir;
  uint64_t end, at;
  uint32_t state;
  size_t csize = 0U;
  uint8_t *content;
  lf_instance *inst = NULL;
  stepper s;
  char config[64], path[1024];
  FILE *fv, *fa, *fp, *fr;
  sha256_ctx dig_audio;
  uint8_t *recon;
  uint64_t index = 0U;
  int sent = 0;
  lf_status st;
  uint8_t d[32];
  char hex[65];
  if (argc != 8) { return 2; }
  content_path = argv[2]; seedhex = argv[3]; end = strtoull(argv[4], NULL, 10);
  at = strtoull(argv[5], NULL, 10); state = (uint32_t)strtoul(argv[6], NULL, 16); outdir = argv[7];
  content = read_file(content_path, &csize);
  if (content == NULL) { fprintf(stderr, "ENV: cannot read content\n"); return 2; }
  make_config(config, sizeof config, seedhex);
  memset(&s, 0, sizeof s);
  s.video = malloc(VBYTES);
  recon = malloc(2U * W * H);
  if (s.video == NULL || recon == NULL) { return 2; }
  if ((st = lf_create(PROFILE, NULL, &inst)) != LF_OK) { printf("FAIL create %d\n", (int)st); return 1; }
  s.inst = inst;
  if ((st = load_content(inst, content, csize, config)) != LF_OK) { printf("FAIL load %d\n", (int)st); return 1; }
  snprintf(path, sizeof path, "%s/video.recon15", outdir); fv = fopen(path, "wb");
  snprintf(path, sizeof path, "%s/audio.s16le", outdir); fa = fopen(path, "wb");
  snprintf(path, sizeof path, "%s/lfobs.tsv", outdir); fp = fopen(path, "wb");
  snprintf(path, sizeof path, "%s/video.rgb24", outdir); fr = fopen(path, "wb");
  if (fv == NULL || fa == NULL || fp == NULL || fr == NULL) { return 2; }
  sha256_init(&dig_audio);
  sha256_update(&dig_audio, DOMAIN_AUDIO, sizeof DOMAIN_AUDIO);
  while (s.ticks < end) {
    uint64_t remaining = end - s.ticks;
    uint32_t units = remaining < CHUNK ? (uint32_t)remaining : CHUNK;
    uint32_t i, nvals;
    uint8_t ab[AVALUES * 2U];
    if (!sent && s.ticks <= at && at < s.ticks + units) { /* PR-input: unit that contains the event time */
      lf_input in;
      in.struct_size = sizeof in; in.buttons = state;
      if ((st = lf_set_input(inst, &in)) != LF_OK) { printf("FAIL set_input %d\n", (int)st); return 1; }
      sent = 1;
    }
    if ((st = step(&s, units)) != LF_OK) { printf("FAIL advance %d\n", (int)st); return 1; }
    if (s.res.cumulative_units <= s.ticks || s.res.stop_reason != LF_STOP_BUDGET_REACHED || s.res.audio_valid != 1U) {
      printf("FAIL result contract\n"); return 1;
    }
    s.ticks = s.res.cumulative_units;
    nvals = (uint32_t)s.res.audio_produced_samples;
    for (i = 0U; i < nvals; ++i) { put16(ab + 2U * i, (uint16_t)s.audio[i]); }
    fwrite(ab, 1U, 2U * nvals, fa);
    s.audio_total += nvals / 2U;
    sha256_update_u32le(&dig_audio, 32000U); /* rate: profile constant, not observed per chunk */
    sha256_update_u32le(&dig_audio, 2U);     /* channels: profile constant */
    sha256_update_u32le(&dig_audio, 1U);     /* format S16LE stereo: profile constant */
    sha256_update_u32le(&dig_audio, nvals / 2U);
    sha256_update_u64le(&dig_audio, s.res.actual_units);
    sha256_update(&dig_audio, ab, 2U * nvals);
    if (s.res.video_valid) {
      s.video_frames += 1U;
      fwrite(s.video, 1U, VBYTES, fr);
      recon15(s.video, recon);
      fwrite(recon, 1U, 2U * W * H, fv);
    }
    fprintf(fp, "%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%u\n", index, s.ticks,
            s.video_frames, s.audio_total, (uint64_t)s.res.actual_units, (unsigned)s.res.overshoot_units);
    index += 1U;
  }
  fclose(fv); fclose(fa); fclose(fp); fclose(fr);
  sha256_final(&dig_audio, d);
  sha256_hex(d, hex);
  printf("lf.audio_digest_reconstructed=%s\n", hex);
  printf("lf.chunks=%" PRIu64 " ticks=%" PRIu64 " video_frames=%" PRIu64 " audio_frames=%" PRIu64 "\n", index, s.ticks,
         s.video_frames, s.audio_total);
  if (lf_destroy(&inst) != LF_OK || inst != NULL) { return 1; }
  free(s.video); free(recon); free(content);
  return 0;
}

/* ---- controls ---- */
static int g_fail = 0;
static void verdict(const char *name, int ok, const char *detail) {
  printf("CONTROL %s %s%s%s\n", name, ok ? "PASS" : "FAIL", detail[0] != '\0' ? " " : "", detail);
  if (!ok) { g_fail = 1; }
}

/* one deterministic observation: advance n chunks and return running hash of ticks/audio/video bytes */
static int observe(stepper *s, unsigned chunks, sha256_ctx *h) {
  unsigned i;
  for (i = 0U; i < chunks; ++i) {
    uint8_t ab[AVALUES * 2U];
    uint32_t k;
    if (step(s, CHUNK) != LF_OK) { return 0; }
    s->ticks = s->res.cumulative_units;
    sha256_update_u64le(h, s->ticks);
    for (k = 0U; k < s->res.audio_produced_samples; ++k) { put16(ab + 2U * k, (uint16_t)s->audio[k]); }
    sha256_update(h, ab, 2U * s->res.audio_produced_samples);
    if (s->res.video_valid) { sha256_update(h, s->video, VBYTES); }
  }
  return 1;
}

static void final_hex(sha256_ctx *h, char hex[65]) {
  uint8_t d[32];
  sha256_final(h, d);
  sha256_hex(d, hex);
}

static int cmd_controls(int argc, char **argv) {
  size_t csize = 0U;
  uint8_t *content;
  char config[64], detail[160];
  counting cnt;
  lf_create_options opt;
  lf_instance *inst = NULL, *twin = NULL;
  stepper a, b;
  lf_status st;
  lf_profile prof;
  uint32_t sup = 0U;
  uint8_t junk[100];
  uint64_t n_alloc = 0U, k;
  if (argc != 4) { return 2; }
  content = read_file(argv[2], &csize);
  if (content == NULL) { fprintf(stderr, "ENV: cannot read content\n"); return 2; }
  make_config(config, sizeof config, argv[3]);
  memset(junk, 0, sizeof junk);
  memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
  a.video = malloc(VBYTES); b.video = malloc(VBYTES);

  /* profile and configuration refusals */
  memset(&prof, 0, sizeof prof); prof.struct_size = sizeof prof;
  verdict("profile-known", lf_get_profile(PROFILE, NULL, &prof) == LF_OK && prof.video_format == LF_VIDEO_RGB24, "");
  st = lf_create("xkq-s1-pal-hirom-v0", NULL, &inst);
  verdict("create-unsupported-profile-refused", st == LF_INVALID_ARGUMENT && inst == NULL, "");
  memset(&prof, 0, sizeof prof); prof.struct_size = sizeof prof;
  st = lf_get_profile("xkq-s1-pal-hirom-v0", NULL, &prof);
  verdict("get-profile-unsupported-profile-refused", st == LF_INVALID_ARGUMENT, "");
  memset(&prof, 0, sizeof prof); prof.struct_size = sizeof prof;
  st = lf_get_profile(PROFILE, "xkq-s0-seed-XYZ", &prof);
  verdict("get-profile-bad-configuration-refused", st == LF_UNSUPPORTED, "");
  st = lf_get_capability(PROFILE, NULL, LF_CAP_SNAPSHOT, &sup);
  verdict("capability-snapshot-unsupported", st == LF_UNSUPPORTED && sup == 0U, "");

  /* unloaded and refused loads */
  if (lf_create(PROFILE, NULL, &inst) != LF_OK) { return 1; }
  a.inst = inst;
  verdict("advance-before-load-refused", step(&a, CHUNK) == LF_INVALID_ARGUMENT, "");
  st = load_content(inst, junk, sizeof junk, config);
  snprintf(detail, sizeof detail, "status=%d", (int)st);
  verdict("unsupported-content-refused", st == LF_UNSUPPORTED || st == LF_INVALID_ARGUMENT, detail);
  verdict("refused-load-on-unloaded-stays-unloaded", step(&a, CHUNK) == LF_INVALID_ARGUMENT, "");
  st = load_content(inst, content, csize, "xkq-s0-seed-nothex");
  verdict("bad-configuration-load-refused", st == LF_UNSUPPORTED, "");
  verdict("input-mask-out-of-range-refused", ({ lf_input in; in.struct_size = sizeof in; in.buttons = 0x1000U;
                                                  lf_set_input(inst, &in) == LF_INVALID_ARGUMENT; }), "");
  verdict("media-copy-unsupported", ({ uint8_t m[8]; lf_media_info mi; mi.struct_size = sizeof mi;
                                       lf_copy_media(inst, m, sizeof m, &mi) == LF_UNSUPPORTED; }), "");
  lf_destroy(&inst);

  /* failed load preserves the receiver: A (good load, 20 chunks, refused loads, 20 chunks) == B (40 chunks) */
  {
    sha256_ctx ha, hb;
    char xa[65], xb[65];
    int ok;
    sha256_init(&ha); sha256_init(&hb);
    lf_create(PROFILE, NULL, &inst); a.inst = inst; a.ticks = 0U;
    lf_create(PROFILE, NULL, &twin); b.inst = twin; b.ticks = 0U;
    ok = load_content(inst, content, csize, config) == LF_OK && load_content(twin, content, csize, config) == LF_OK;
    ok = ok && observe(&a, 20U, &ha);
    ok = ok && load_content(inst, junk, sizeof junk, config) != LF_OK;
    ok = ok && load_content(inst, content, csize, "bad-config") != LF_OK;
    ok = ok && observe(&a, 20U, &ha) && observe(&b, 40U, &hb);
    final_hex(&ha, xa); final_hex(&hb, xb);
    snprintf(detail, sizeof detail, "ticks=%" PRIu64 " twin=%" PRIu64, a.ticks, b.ticks);
    verdict("failed-load-preserves-receiver", ok && strcmp(xa, xb) == 0 && a.ticks == b.ticks, detail);
    /* preflight rejections leave ticks and output untouched */
    {
      uint64_t before = a.ticks;
      lf_run_request rq;
      lf_run_result rr;
      memset(&rq, 0, sizeof rq); memset(&rr, 0, sizeof rr);
      rq.struct_size = sizeof rq; rr.struct_size = sizeof rr;
      rq.work_units = CHUNK + 1U; rq.video_data = a.video; rq.video_capacity_bytes = VBYTES;
      rq.video_stride_bytes = STRIDE; rq.audio_data = a.audio; rq.audio_capacity_samples = AVALUES;
      verdict("work-limit-preflight", lf_advance(inst, &rq, &rr) == LF_LIMIT_EXCEEDED, "");
      rq.work_units = CHUNK; rq.video_capacity_bytes = VBYTES - 1U;
      verdict("video-capacity-preflight", lf_advance(inst, &rq, &rr) == LF_BUFFER_TOO_SMALL, "");
      rq.video_capacity_bytes = VBYTES; rq.video_stride_bytes = STRIDE - 1U;
      verdict("video-stride-preflight", lf_advance(inst, &rq, &rr) == LF_INVALID_ARGUMENT, "");
      rq.video_stride_bytes = STRIDE; rq.audio_capacity_samples = AVALUES - 1U;
      verdict("audio-capacity-preflight", lf_advance(inst, &rq, &rr) == LF_BUFFER_TOO_SMALL, "");
      verdict("preflight-rejections-do-not-advance", step(&a, 0U) == LF_OK && a.res.cumulative_units == before, "");
    }
    lf_destroy(&inst); lf_destroy(&twin);
  }

  /* allocation-failure injection at every observed ordinal of create + load + destroy */
  memset(&cnt, 0, sizeof cnt);
  memset(&opt, 0, sizeof opt);
  opt.struct_size = sizeof opt; opt.allocate = c_alloc; opt.deallocate = c_free; opt.allocator_context = &cnt;
  if (lf_create(PROFILE, &opt, &inst) != LF_OK || load_content(inst, content, csize, config) != LF_OK) { return 1; }
  n_alloc = cnt.calls;
  lf_destroy(&inst);
  snprintf(detail, sizeof detail, "observed_ordinals=%" PRIu64 " live_after=%" PRId64, n_alloc, cnt.live);
  verdict("allocation-ordinals-observed-and-released", n_alloc >= 2U && cnt.live == 0, detail);
  for (k = 1U; k <= n_alloc; ++k) {
    int ok = 0;
    memset(&cnt, 0, sizeof cnt);
    cnt.fail_at = k;
    inst = NULL;
    st = lf_create(PROFILE, &opt, &inst);
    if (st == LF_RESOURCE_EXHAUSTED) {
      ok = inst == NULL && cnt.live == 0;
    } else if (st == LF_OK) {
      st = load_content(inst, content, csize, config);
      ok = st == LF_RESOURCE_EXHAUSTED;
      if (ok) { a.inst = inst; a.ticks = 0U; ok = step(&a, CHUNK) == LF_INVALID_ARGUMENT; } /* still unloaded */
      lf_destroy(&inst);
      ok = ok && cnt.live == 0;
    }
    snprintf(detail, sizeof detail, "ordinal=%" PRIu64 " live=%" PRId64, k, cnt.live);
    {
      char name[64];
      snprintf(name, sizeof name, "alloc-failure-ordinal-%" PRIu64, k);
      verdict(name, ok, detail);
    }
  }
  /* reload allocation failure preserves the running session */
  {
    sha256_ctx ha, hb;
    char xa[65], xb[65];
    int ok;
    sha256_init(&ha); sha256_init(&hb);
    memset(&cnt, 0, sizeof cnt);
    lf_create(PROFILE, &opt, &inst); a.inst = inst; a.ticks = 0U;
    lf_create(PROFILE, NULL, &twin); b.inst = twin; b.ticks = 0U;
    ok = load_content(inst, content, csize, config) == LF_OK && load_content(twin, content, csize, config) == LF_OK;
    ok = ok && observe(&a, 20U, &ha);
    cnt.fail_at = cnt.calls + 1U;
    ok = ok && load_content(inst, content, csize, config) == LF_RESOURCE_EXHAUSTED;
    cnt.fail_at = 0U;
    ok = ok && observe(&a, 20U, &ha) && observe(&b, 40U, &hb);
    final_hex(&ha, xa); final_hex(&hb, xb);
    verdict("reload-allocation-failure-preserves-receiver", ok && strcmp(xa, xb) == 0, "");
    lf_destroy(&inst); lf_destroy(&twin);
    verdict("no-leak-after-reload-failure", cnt.live == 0, "");
  }
  free(a.video); free(b.video); free(content);
  return g_fail;
}

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "run") == 0) { return cmd_run(argc, argv); }
  if (argc >= 2 && strcmp(argv[1], "controls") == 0) { return cmd_controls(argc, argv); }
  fprintf(stderr, "usage: xkq_adapter_proof run CONTENT SEEDHEX END EVENT_AT EVENT_STATE OUTDIR | controls CONTENT SEEDHEX\n");
  return 2;
}
