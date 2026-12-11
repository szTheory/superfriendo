/*
 * expect.c - expectation parser and evaluator (plan 01-06). See expect.h for the grammar.
 * Harness side only. Every bound is explicit; the parser never indexes past a checked length.
 */
#include "expect.h"

#include <inttypes.h>
#include <string.h>

#define E_SYNTAX "expect.syntax"

enum { OP_EQ, OP_GE, OP_IN };
enum {
  K_PROGRESS,
  K_VIDEO_FRAMES,
  K_AUDIO_CHUNKS,
  K_AUDIO_SAMPLES_TOTAL,
  K_AUDIO_NONZERO_TOTAL,
  K_AUDIO_DISTINCT,
  K_VW,
  K_VH,
  K_VPX,
  K_ASAMPLES,
  K_ANONZERO,
  K_AFSC,
  K_GUEST_REPORT,
  K_GUEST_WRAM
};

static const char *const PROGRESS_NAMES[8] = {"ticks",     "frames",    "events_applied",      "latch_xor",
                                              "scratch_lo", "scratch_hi", "audio_samples_total", "time_consumed"};
static const char *const GUEST_REPORT_NAMES[9] = {"version", "verdict", "failure_bits", "manual_input", "auto_input",
                                                   "event_flags", "nmi_count", "irq_count", "ppu_tile_result"};

void expect_init(expect *e) { memset(e, 0, sizeof *e); }

/* ---- number and token parsing ---- */

static int hex_val(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

/* Canonical number: decimal without sign or leading zeros, or 0x + 1..16 lowercase hex digits. */
static int parse_number(const char *s, size_t n, uint64_t *out) {
  uint64_t v = 0u;
  size_t i;
  if (n == 0u) return -1;
  if (n > 2u && s[0] == '0' && s[1] == 'x') {
    if (n - 2u > 16u) return -1;
    for (i = 2u; i < n; i++) {
      int d = hex_val(s[i]);
      if (d < 0) return -1;
      v = (v << 4) | (uint64_t)d;
    }
    *out = v;
    return 0;
  }
  if (n > 1u && s[0] == '0') return -1;
  for (i = 0u; i < n; i++) {
    unsigned d;
    if (s[i] < '0' || s[i] > '9') return -1;
    d = (unsigned)(s[i] - '0');
    if (v > (UINT64_MAX - d) / 10u) return -1;
    v = v * 10u + d;
  }
  *out = v;
  return 0;
}

/* A small decimal below `limit`. */
static int parse_small(const char *s, size_t n, uint32_t limit, uint32_t *out) {
  uint64_t v;
  if (parse_number(s, n, &v) != 0 || (n > 1u && s[0] == '0' && s[1] == 'x') || v >= limit) return -1;
  *out = (uint32_t)v;
  return 0;
}

static int valid_id(const char *s, size_t n) {
  size_t i;
  if (n == 0u || n > EXPECT_ID_MAX) return 0;
  for (i = 0u; i < n; i++) {
    if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '-')) return 0;
  }
  return 1;
}

/* FIELD: video.fN.w | video.fN.h | video.fN.px(X,Y) | audio.fN.NAME | progress.NAME | totals. */
static int parse_field(const char *s, size_t n, expect_assert *a) {
  uint32_t k;
  if (n == 0u || n >= sizeof a->field) return -1;
  memcpy(a->field, s, n);
  a->field[n] = '\0';

  if (n > 9u && memcmp(s, "progress.", 9u) == 0) {
    for (k = 0u; k < 8u; k++) {
      if (strlen(PROGRESS_NAMES[k]) == n - 9u && memcmp(s + 9, PROGRESS_NAMES[k], n - 9u) == 0) {
        a->kind = K_PROGRESS;
        a->index = k;
        return 0;
      }
    }
    return -1;
  }
  if (n > 11u && memcmp(s, "guest.wram.", 11u) == 0) {
    size_t dot = 11u;
    uint32_t addr = 0u;
    uint32_t width = 0u;
    size_t i;
    while (dot < n && s[dot] != '.') dot++;
    if (dot == 11u || dot - 11u > 5u || dot + 2u != n) return -1;
    for (i = 11u; i < dot; i++) {
      int d = hex_val(s[i]);
      if (d < 0) return -1;
      addr = (addr << 4) | (uint32_t)d;
    }
    if (s[dot + 1u] < '1' || s[dot + 1u] > '4') return -1;
    width = (uint32_t)(s[dot + 1u] - '0');
    if (addr >= EXPECT_WRAM_BYTES || addr + width > EXPECT_WRAM_BYTES) return -1;
    a->kind = K_GUEST_WRAM;
    a->x = addr;
    a->y = width;
    return 0;
  }
  if (n > 13u && memcmp(s, "guest.report.", 13u) == 0) {
    for (k = 0u; k < 9u; k++) {
      if (strlen(GUEST_REPORT_NAMES[k]) == n - 13u && memcmp(s + 13, GUEST_REPORT_NAMES[k], n - 13u) == 0) {
        a->kind = K_GUEST_REPORT;
        a->index = k;
        return 0;
      }
    }
    return -1;
  }
  if (n == 12u && memcmp(s, "video.frames", 12u) == 0) { a->kind = K_VIDEO_FRAMES; return 0; }
  if (n == 12u && memcmp(s, "audio.chunks", 12u) == 0) { a->kind = K_AUDIO_CHUNKS; return 0; }
  if (n == 19u && memcmp(s, "audio.samples_total", 19u) == 0) { a->kind = K_AUDIO_SAMPLES_TOTAL; return 0; }
  if (n == 19u && memcmp(s, "audio.nonzero_total", 19u) == 0) { a->kind = K_AUDIO_NONZERO_TOTAL; return 0; }
  if (n == 21u && memcmp(s, "audio.distinct_values", 21u) == 0) { a->kind = K_AUDIO_DISTINCT; return 0; }

  if ((n > 8u && memcmp(s, "video.f", 7u) == 0) || (n > 8u && memcmp(s, "audio.f", 7u) == 0)) {
    int is_video = s[0] == 'v';
    size_t dot = 7u;
    while (dot < n && s[dot] != '.') dot++;
    if (dot == 7u || dot >= n) return -1;
    if (parse_small(s + 7, dot - 7u, is_video ? EXPECT_MAX_PX_FRAME : EXPECT_MAX_FRAMES, &a->index) != 0) {
      return -1;
    }
    s += dot + 1u;
    n -= dot + 1u;
    if (is_video) {
      if (n == 1u && s[0] == 'w' && a->index < EXPECT_MAX_FRAMES) { a->kind = K_VW; return 0; }
      if (n == 1u && s[0] == 'h' && a->index < EXPECT_MAX_FRAMES) { a->kind = K_VH; return 0; }
      if (n > 6u && memcmp(s, "px(", 3u) == 0 && s[n - 1u] == ')') {
        size_t comma = 3u;
        while (comma < n && s[comma] != ',') comma++;
        if (comma >= n - 1u) return -1;
        if (parse_small(s + 3, comma - 3u, 65536u, &a->x) != 0) return -1;
        if (parse_small(s + comma + 1u, n - 1u - (comma + 1u), 65536u, &a->y) != 0) return -1;
        a->kind = K_VPX;
        return 0;
      }
      return -1;
    }
    if (n == 7u && memcmp(s, "samples", 7u) == 0) { a->kind = K_ASAMPLES; return 0; }
    if (n == 7u && memcmp(s, "nonzero", 7u) == 0) { a->kind = K_ANONZERO; return 0; }
    if (n == 17u && memcmp(s, "first_sign_change", 17u) == 0) { a->kind = K_AFSC; return 0; }
    return -1;
  }
  return -1;
}

static int parse_value(const char *s, size_t n, expect_assert *a) {
  if (a->op != OP_IN) return parse_number(s, n, &a->a);
  {
    size_t comma = 1u;
    if (n < 5u || s[0] != '[' || s[n - 1u] != ']') return -1;
    while (comma < n && s[comma] != ',') comma++;
    if (comma >= n - 1u) return -1;
    if (parse_number(s + 1, comma - 1u, &a->a) != 0) return -1;
    if (parse_number(s + comma + 1u, n - 1u - (comma + 1u), &a->b) != 0) return -1;
    return a->a <= a->b ? 0 : -1;
  }
}

static const char *parse_line(expect *e, const char *line, size_t len) {
  const char *tok[5];
  size_t tlen[5];
  size_t i = 0u;
  size_t start = 0u;
  unsigned nt = 0u;
  expect_assert *a;
  uint32_t j;

  for (i = 0u; i <= len; i++) {
    if (i == len || line[i] == ' ') {
      if (nt >= 5u || i == start) return E_SYNTAX; /* too many tokens, or an empty token */
      tok[nt] = line + start;
      tlen[nt] = i - start;
      nt += 1u;
      start = i + 1u;
    }
  }
  if (nt != 5u || tlen[0] != 6u || memcmp(tok[0], "assert", 6u) != 0) return E_SYNTAX;
  if (e->count >= EXPECT_MAX_ASSERTS) return E_SYNTAX;
  if (!valid_id(tok[1], tlen[1])) return E_SYNTAX;
  for (j = 0u; j < e->count; j++) {
    if (strlen(e->asserts[j].id) == tlen[1] && memcmp(e->asserts[j].id, tok[1], tlen[1]) == 0) return E_SYNTAX;
  }
  a = &e->asserts[e->count];
  memset(a, 0, sizeof *a);
  memcpy(a->id, tok[1], tlen[1]);
  a->id[tlen[1]] = '\0';
  if (parse_field(tok[2], tlen[2], a) != 0) return E_SYNTAX;
  if (tlen[3] == 2u && memcmp(tok[3], "==", 2u) == 0) a->op = OP_EQ;
  else if (tlen[3] == 2u && memcmp(tok[3], ">=", 2u) == 0) a->op = OP_GE;
  else if (tlen[3] == 2u && memcmp(tok[3], "in", 2u) == 0) a->op = OP_IN;
  else return E_SYNTAX;
  if (parse_value(tok[4], tlen[4], a) != 0) return E_SYNTAX;
  e->count += 1u;
  return NULL;
}

const char *expect_parse(expect *e, const char *text, size_t len) {
  size_t pos = 0u;
  if (len > EXPECT_MAX_FILE) return E_SYNTAX;
  while (pos < len) {
    size_t end = pos;
    const char *err;
    size_t ll;
    while (end < len && text[end] != '\n') end++;
    ll = end - pos;
    if (ll > EXPECT_MAX_LINE) return E_SYNTAX;
    if (memchr(text + pos, '\r', ll) != NULL || memchr(text + pos, '\0', ll) != NULL ||
        memchr(text + pos, '\t', ll) != NULL) {
      return E_SYNTAX;
    }
    if (ll > 0u && text[pos] != '#') {
      err = parse_line(e, text + pos, ll);
      if (err != NULL) return err;
    }
    pos = end + 1u;
  }
  return e->count == 0u ? E_SYNTAX : NULL; /* a file with no assertion would judge nothing */
}

/* ---- observations ---- */

void expect_video_frame(expect *e, uint64_t index, const superfriendo_video_desc *d, const uint8_t *px, uint32_t len) {
  uint32_t j;
  e->video_frames += 1u; /* the total counts every frame; only the per-frame w/h capture is bounded */
  if (index < EXPECT_MAX_FRAMES) {
    e->frame[index].have = 1;
    e->frame[index].w = d->width;
    e->frame[index].h = d->height;
  }
  for (j = 0u; j < e->count; j++) {
    expect_assert *a = &e->asserts[j];
    uint64_t off;
    if (a->kind != K_VPX || a->index != index) continue;
    if (a->x >= d->width || a->y >= d->height || d->format != SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE) continue;
    off = (uint64_t)a->y * d->stride + 2u * (uint64_t)a->x;
    if (off + 2u > len) continue;
    a->px_val = (uint64_t)px[off] | ((uint64_t)px[off + 1u] << 8); /* little-endian u16 */
    a->px_have = 1;
  }
}

static int sign_of(int16_t v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }

static void note_distinct(expect *e, int16_t v) {
  uint32_t i;
  for (i = 0u; i < e->distinct_count; i++) {
    if (e->distinct[i] == v) return;
  }
  if (e->distinct_count < EXPECT_DISTINCT_CAP) e->distinct[e->distinct_count++] = v;
}

const char *expect_audio_chunk(expect *e, uint64_t index, const superfriendo_audio_desc *d, const uint8_t *data,
                               uint32_t len) {
  uint64_t n;
  uint64_t i;
  uint64_t nonzero = 0u;
  uint64_t fsc = 0u;
  int first_sign = 0;
  uint64_t payload_samples;

  if (d == NULL) return "audio-descriptor";
  if (d->channels != 2u) return "audio-channels";
  if (d->format != SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO) return "audio-format";
  if (len != 0u && data == NULL) return "audio-payload";
  if (len % 4u != 0u) return "audio-payload";

  /* Use division to compare sample count to the byte length. Multiplying an untrusted count by
   * four can wrap if the descriptor's count type is widened in a future ABI revision. */
  payload_samples = (uint64_t)len / 4u;
  n = d->samples;
  if (n > payload_samples) return "audio-truncated";
  if (n < payload_samples) return "audio-count";
  if (index != e->audio_chunks) return "audio-index";
  if (e->audio_samples_total > UINT64_MAX - n || e->audio_nonzero_total > UINT64_MAX - n ||
      e->audio_chunks == UINT64_MAX) return "audio-range";

  for (i = 0u; i < n; i++) {
    int16_t l = (int16_t)(uint16_t)((uint16_t)data[4u * i] | ((uint16_t)data[4u * i + 1u] << 8));
    int16_t r = (int16_t)(uint16_t)((uint16_t)data[4u * i + 2u] | ((uint16_t)data[4u * i + 3u] << 8));
    if (l != 0 || r != 0) nonzero += 1u;
    if (i == 0u) first_sign = sign_of(l);
    else if (fsc == 0u && sign_of(l) != first_sign) fsc = i;
    note_distinct(e, l);
    note_distinct(e, r);
  }
  e->audio_samples_total += n;
  e->audio_nonzero_total += nonzero;
  e->audio_chunks += 1u;
  if (index < EXPECT_MAX_FRAMES) {
    e->chunk[index].have = 1;
    e->chunk[index].samples = d->samples;
    e->chunk[index].nonzero = nonzero;
    e->chunk[index].first_sign_change = fsc;
  }
  return NULL;
}

void expect_seed_resumed(expect *e, uint64_t video_frames, uint64_t audio_chunks, uint64_t audio_samples_total) {
  e->video_frames = video_frames;
  e->audio_chunks = audio_chunks;
  e->audio_samples_total = audio_samples_total;
}

void expect_final_progress(expect *e, const superfriendo_progress *p) {
  e->progress[0] = p->ticks;
  e->progress[1] = p->frames;
  e->progress[2] = p->events_applied;
  e->progress[3] = p->latch_xor;
  e->progress[4] = p->scratch_lo;
  e->progress[5] = p->scratch_hi;
  e->progress[6] = p->audio_samples_total;
  e->progress[7] = p->time_consumed;
  e->have_progress = 1;
}

void expect_guest_report(expect *e, const uint8_t *report, uint32_t len) {
  if (report == NULL || len != SUPERFRIENDO_S0_REPORT_BYTES) {
    e->have_guest_report = 0;
    return;
  }
  memcpy(e->guest_report, report, SUPERFRIENDO_S0_REPORT_BYTES);
  e->have_guest_report = 1;
}

int expect_has_guest_semantic(const expect *e) {
  uint32_t i;
  if (expect_has_guest_verdict(e)) return 1;
  for (i = 0u; i < e->count; i++) {
    if (e->asserts[i].kind == K_GUEST_WRAM) return 1;
  }
  return 0;
}

int expect_collect_wram(expect *e, expect_wram_reader read, void *ctx) {
  uint32_t i;
  int bad = 0;
  for (i = 0u; i < e->count; i++) {
    expect_assert *a = &e->asserts[i];
    uint8_t b[4];
    uint32_t k;
    uint64_t v = 0u;
    if (a->kind != K_GUEST_WRAM) continue;
    if (read(ctx, a->x, b, a->y) != 0) {
      bad = 1;
      continue;
    }
    for (k = 0u; k < a->y; k++) v |= (uint64_t)b[k] << (8u * k);
    a->px_val = v;
    a->px_have = 1;
  }
  return bad;
}

int expect_has_guest_verdict(const expect *e) {
  uint32_t i;
  for (i = 0u; i < e->count; i++) {
    if (e->asserts[i].kind == K_GUEST_REPORT && e->asserts[i].index == 1u) return 1;
  }
  return 0;
}

/* ---- evaluation ---- */

/* Fetch the observed value of an assertion's field; 0 if the run never produced it. */
static int observed(const expect *e, const expect_assert *a, uint64_t *v) {
  switch (a->kind) {
    case K_PROGRESS: if (!e->have_progress) return 0; *v = e->progress[a->index]; return 1;
    case K_GUEST_REPORT:
      if (!e->have_guest_report) return 0;
      switch (a->index) {
        case 0u: *v = e->guest_report[0]; return 1;
        case 1u: *v = (uint64_t)e->guest_report[1] | ((uint64_t)e->guest_report[2] << 8); return 1;
        case 2u: *v = (uint64_t)e->guest_report[3] | ((uint64_t)e->guest_report[4] << 8); return 1;
        case 3u: *v = (uint64_t)e->guest_report[5] | ((uint64_t)e->guest_report[6] << 8); return 1;
        case 4u: *v = (uint64_t)e->guest_report[7] | ((uint64_t)e->guest_report[8] << 8); return 1;
        case 5u: *v = (uint64_t)e->guest_report[9] | ((uint64_t)e->guest_report[10] << 8); return 1;
        case 6u: *v = (uint64_t)e->guest_report[11] | ((uint64_t)e->guest_report[12] << 8); return 1;
        case 7u: *v = (uint64_t)e->guest_report[13] | ((uint64_t)e->guest_report[14] << 8); return 1;
        case 8u: *v = e->guest_report[15]; return 1;
        default: return 0;
      }
    case K_VIDEO_FRAMES: *v = e->video_frames; return 1;
    case K_AUDIO_CHUNKS: *v = e->audio_chunks; return 1;
    case K_AUDIO_SAMPLES_TOTAL: *v = e->audio_samples_total; return 1;
    case K_AUDIO_NONZERO_TOTAL: *v = e->audio_nonzero_total; return 1;
    case K_AUDIO_DISTINCT: *v = e->distinct_count; return 1;
    case K_VW: if (!e->frame[a->index].have) return 0; *v = e->frame[a->index].w; return 1;
    case K_VH: if (!e->frame[a->index].have) return 0; *v = e->frame[a->index].h; return 1;
    case K_GUEST_WRAM:
    case K_VPX: if (!a->px_have) return 0; *v = a->px_val; return 1;
    case K_ASAMPLES: if (!e->chunk[a->index].have) return 0; *v = e->chunk[a->index].samples; return 1;
    case K_ANONZERO: if (!e->chunk[a->index].have) return 0; *v = e->chunk[a->index].nonzero; return 1;
    case K_AFSC: if (!e->chunk[a->index].have) return 0; *v = e->chunk[a->index].first_sign_change; return 1;
    default: return 0;
  }
}

unsigned expect_evaluate(const expect *e, FILE *out) {
  unsigned failed = 0u;
  uint32_t j;
  for (j = 0u; j < e->count; j++) {
    const expect_assert *a = &e->asserts[j];
    uint64_t v = 0u;
    int have = observed(e, a, &v);
    int ok = 0;
    if (have) {
      if (a->op == OP_EQ) ok = v == a->a;
      else if (a->op == OP_GE) ok = v >= a->a;
      else ok = v >= a->a && v <= a->b;
    }
    if (ok) {
      if (out != NULL) fprintf(out, "ASSERT-OK %s\n", a->id);
      continue;
    }
    failed += 1u;
    if (out != NULL) fprintf(out, "ASSERT-FAIL %s\n", a->id);
    if (!have) {
      if (out != NULL) fprintf(out, "assert-detail %s %s was not observed\n", a->id, a->field);
    } else if (a->op == OP_IN) {
      if (out != NULL) {
        fprintf(out, "assert-detail %s %s got %" PRIu64 " expected in [%" PRIu64 ",%" PRIu64 "]\n", a->id,
                a->field, v, a->a, a->b);
      }
    } else {
      if (out != NULL) {
        fprintf(out, "assert-detail %s %s got %" PRIu64 " expected %s %" PRIu64 "\n", a->id, a->field, v,
                a->op == OP_EQ ? "==" : ">=", a->a);
      }
    }
  }
  return failed;
}
