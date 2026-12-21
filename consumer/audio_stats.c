/*
 * audio_stats.c - the dependency-free audio measurement helper (Phase 73, AUD-01).
 *
 * Implements the streaming accumulator, the one AUDIO-STATS formatter and the gated 13-case
 * selftest declared in audio_stats.h. Only standard headers; no allocation, no <stdlib.h>, no
 * <string.h>. All arithmetic is integer and every product is guarded so a hostile stream yields
 * the named audio-stats.range refusal instead of undefined behaviour (T-73-01).
 */
#include "audio_stats.h"

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

void audio_stats_init(audio_stats_accumulator *st) {
  st->frames = 0u;
  st->samples = 0u;
  st->sum = 0;
  st->sum_squares = 0u;
  st->clip_count = 0u;
  st->nonuniform = 0u;
  st->peak = 0;
  st->prev = 0;
  st->have_prev = 0;
}

/* floor(sqrt(v)) for v small enough that r*r never overflows (the caller keeps v <= 32768^2). */
static uint64_t integer_sqrt(uint64_t v) {
  uint64_t r = 0u;
  uint64_t bit = (uint64_t)1u << 62;
  while (bit > v) bit >>= 2;
  while (bit != 0u) {
    if (v >= r + bit) {
      v -= r + bit;
      r = (r >> 1) + bit;
    } else {
      r >>= 1;
    }
    bit >>= 2;
  }
  return r;
}

const char *audio_stats_update(audio_stats_accumulator *st, const uint8_t *bytes, size_t len) {
  size_t i;
  if (len % 4u != 0u) return "audio-stats.range";
  if (len == 0u) return NULL;
  if (bytes == NULL) return "audio-stats.range";
  for (i = 0u; i + 4u <= len; i += 4u) {
    int k;
    for (k = 0; k < 2; k++) {
      uint16_t raw = (uint16_t)((uint16_t)bytes[i + (size_t)k * 2u] |
                                ((uint16_t)bytes[i + (size_t)k * 2u + 1u] << 8));
      int16_t v = (int16_t)raw;
      int32_t wide = (int32_t)v;
      uint64_t square;
      if (st->frames == UINT64_MAX || st->samples == UINT64_MAX || st->clip_count == UINT64_MAX ||
          st->nonuniform == UINT64_MAX)
        return "audio-stats.range";
      if (st->have_prev != 0 && wide != st->prev) st->nonuniform += 1u;
      st->prev = wide;
      st->have_prev = 1;
      if ((wide > 0 && st->sum > INT64_MAX - wide) || (wide < 0 && st->sum < INT64_MIN - wide))
        return "audio-stats.range";
      st->sum += wide;
      square = (uint64_t)((int32_t)v * (int32_t)v);
      if (st->sum_squares > UINT64_MAX - square) return "audio-stats.range";
      st->sum_squares += square;
      if (v == INT16_MIN || v == INT16_MAX) st->clip_count += 1u;
      if (wide > st->peak || -wide > st->peak) st->peak = wide > -wide ? wide : -wide;
      st->samples += 1u;
    }
    st->frames += 1u;
  }
  return NULL;
}

/* dc_offset_milli = q*1000 + round_half_away_from_zero(r*1000/n), q = sum/n, r = sum%n. */
static const char *audio_stats_dc(const audio_stats_accumulator *st, int64_t *out) {
  uint64_t n = st->samples;
  int neg;
  uint64_t mag, qmag, rmag, base, num, quotient, rem2, frac, dc_mag;
  if (n == 0u) {
    *out = 0;
    return NULL;
  }
  neg = st->sum < 0;
  mag = neg ? (uint64_t)(-(st->sum + 1)) + 1u : (uint64_t)st->sum; /* |sum|, safe for INT64_MIN */
  qmag = mag / n;
  rmag = mag % n;
  if (qmag > (uint64_t)INT64_MAX / 1000u) return "audio-stats.range";
  base = qmag * 1000u;
  if (rmag > UINT64_MAX / 1000u) return "audio-stats.range";
  num = rmag * 1000u;
  quotient = num / n;
  rem2 = num % n;
  frac = quotient + (rem2 >= n - rem2 ? 1u : 0u); /* round half away from zero (mag is non-negative) */
  if (base > UINT64_MAX - frac) return "audio-stats.range";
  dc_mag = base + frac;
  if (dc_mag > (uint64_t)INT64_MAX) return "audio-stats.range";
  *out = neg ? -(int64_t)dc_mag : (int64_t)dc_mag;
  return NULL;
}

/* rms = nearest-integer sqrt(S/n); S = sum_squares, n = samples. */
static const char *audio_stats_rms(const audio_stats_accumulator *st, uint64_t *out) {
  uint64_t n = st->samples;
  uint64_t s = st->sum_squares;
  uint64_t a, arem, r, m, lhs, extra;
  if (n == 0u) {
    *out = 0u;
    return NULL;
  }
  a = s / n;
  arem = s % n;
  r = integer_sqrt(a);
  m = 2u * r + 1u;
  if (arem > UINT64_MAX / 4u) return "audio-stats.range";
  extra = (4u * arem) / n;         /* floor(4*arem/n), 0..3 */
  lhs = 4u * a + extra;            /* floor(4*S/n) */
  if (lhs >= m * m) r += 1u;       /* 4*D >= (4*r+1)*n  <=>  floor(4*S/n) >= (2*r+1)^2 */
  *out = r;
  return NULL;
}

int audio_stats_format(const audio_stats_accumulator *st, char *buf, size_t cap) {
  int64_t dc;
  uint64_t rms, clip_ppm;
  if (audio_stats_dc(st, &dc) != NULL) return -1;
  if (audio_stats_rms(st, &rms) != NULL) return -1;
  if (st->samples == 0u) {
    clip_ppm = 0u;
  } else {
    uint64_t num, quotient, rem2;
    if (st->clip_count > UINT64_MAX / 1000000u) return -1;
    num = st->clip_count * 1000000u;
    quotient = num / st->samples;
    rem2 = num % st->samples;
    clip_ppm = quotient + (rem2 >= st->samples - rem2 ? 1u : 0u); /* round half up */
  }
  return snprintf(buf, cap,
                  "AUDIO-STATS frames=%" PRIu64 " dc_offset_milli=%" PRId64 " clip_fraction_ppm=%" PRIu64
                  " nonuniform=%" PRIu64 " rms=%" PRIu64 " peak=%" PRId64,
                  st->frames, dc, clip_ppm, st->nonuniform, rms, (int64_t)st->peak);
}

#ifdef AUDIO_STATS_SELFTEST
static int text_equal(const char *a, const char *b) {
  while (*a != '\0' && *a == *b) {
    a++;
    b++;
  }
  return *a == *b;
}

static int text_contains(const char *hay, const char *needle) {
  size_t i, j;
  for (i = 0u; hay[i] != '\0'; i++) {
    for (j = 0u; needle[j] != '\0' && hay[i + j] == needle[j]; j++) {
    }
    if (needle[j] == '\0') return 1;
  }
  return 0;
}

/* Feed the bytes as one chunk (chunk == 0) or as fixed-size declared chunks; format into out. */
static int run_case(const uint8_t *bytes, size_t len, size_t chunk, char *out, size_t cap) {
  audio_stats_accumulator acc;
  audio_stats_init(&acc);
  if (chunk == 0u) {
    if (audio_stats_update(&acc, bytes, len) != NULL) return 0;
  } else {
    size_t off = 0u;
    while (off < len) {
      size_t take = (len - off) < chunk ? (len - off) : chunk;
      if (audio_stats_update(&acc, bytes + off, take) != NULL) return 0;
      off += take;
    }
  }
  return audio_stats_format(&acc, out, cap) > 0;
}

typedef struct stats_case {
  const char *name;
  const uint8_t *bytes;
  size_t len;
  size_t chunk; /* declared chunk size; 0 means the concatenated single chunk */
  const char *expect;
} stats_case;

typedef struct stats_control {
  const char *name;
  const uint8_t *bytes;
  size_t len;
  const char *wrong; /* a "key=value" literal the true line must NOT contain */
} stats_control;

int audio_stats_selftest(void (*report)(const char *name, int pass)) {
  static const uint8_t changing[] = {
      0xe8, 0x03, 0x18, 0xfc, /* L=+1000, R=-1000 */
      0x30, 0xf8, 0xd0, 0x07, /* L=-2000, R=+2000 */
      0xb8, 0x0b, 0x48, 0xf4, /* L=+3000, R=-3000 */
      0x60, 0xf0, 0xa0, 0x0f  /* L=-4000, R=+4000 */
  };
  static const uint8_t constant[] = {
      0xe8, 0x03, 0x18, 0xfc, 0xe8, 0x03, 0x18, 0xfc,
      0xe8, 0x03, 0x18, 0xfc, 0xe8, 0x03, 0x18, 0xfc};
  static const uint8_t silent[16] = {0};
  static const uint8_t dc[] = {
      0xe8, 0x03, 0xe8, 0x03, 0xe8, 0x03, 0xe8, 0x03,
      0xe8, 0x03, 0xe8, 0x03, 0xe8, 0x03, 0xe8, 0x03};
  static const uint8_t clip_negative_rail[] = {0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80};
  static const uint8_t clip_positive_only[] = {0xff, 0x7f, 0x00, 0x00, 0x00, 0x00, 0xff, 0x7f};
  static const uint8_t right_only_change[] = {0x64, 0x00, 0x64, 0x00, 0x64, 0x00,
                                              0x9c, 0xff, 0x64, 0x00, 0x64, 0x00};
  static const uint8_t chunk_boundary[] = {0x00, 0x00, 0x00, 0x00, 0x64, 0x00, 0x64, 0x00};
  static const stats_case cases[] = {
      {"audio-stats.changing", changing, sizeof changing, 8u,
       "AUDIO-STATS frames=4 dc_offset_milli=0 clip_fraction_ppm=0 nonuniform=7 rms=2739 peak=4000"},
      {"audio-stats.constant", constant, sizeof constant, 8u,
       "AUDIO-STATS frames=4 dc_offset_milli=0 clip_fraction_ppm=0 nonuniform=7 rms=1000 peak=1000"},
      {"audio-stats.silent", silent, sizeof silent, 8u,
       "AUDIO-STATS frames=4 dc_offset_milli=0 clip_fraction_ppm=0 nonuniform=0 rms=0 peak=0"},
      {"audio-stats.dc", dc, sizeof dc, 8u,
       "AUDIO-STATS frames=4 dc_offset_milli=1000000 clip_fraction_ppm=0 nonuniform=0 rms=1000 peak=1000"},
      {"audio-stats.clip-negative-rail", clip_negative_rail, sizeof clip_negative_rail, 4u,
       "AUDIO-STATS frames=2 dc_offset_milli=-16384000 clip_fraction_ppm=500000 nonuniform=2 rms=23170 "
       "peak=32768"},
      {"audio-stats.clip-positive-only", clip_positive_only, sizeof clip_positive_only, 4u,
       "AUDIO-STATS frames=2 dc_offset_milli=16383500 clip_fraction_ppm=500000 nonuniform=2 rms=23170 "
       "peak=32767"},
      {"audio-stats.right-only-change", right_only_change, sizeof right_only_change, 4u,
       "AUDIO-STATS frames=3 dc_offset_milli=66667 clip_fraction_ppm=0 nonuniform=2 rms=100 peak=100"},
      {"audio-stats.chunk-boundary", chunk_boundary, sizeof chunk_boundary, 4u,
       "AUDIO-STATS frames=2 dc_offset_milli=50000 clip_fraction_ppm=0 nonuniform=1 rms=71 peak=100"}};
  static const stats_control controls[] = {
      {"audio-stats.wrong-dc-offset", dc, sizeof dc, "dc_offset_milli=999999"},
      {"audio-stats.wrong-clip-fraction", clip_positive_only, sizeof clip_positive_only,
       "clip_fraction_ppm=0"},
      {"audio-stats.wrong-nonuniform", changing, sizeof changing, "nonuniform=0"},
      {"audio-stats.wrong-rms", changing, sizeof changing, "rms=2738"},
      {"audio-stats.wrong-peak", changing, sizeof changing, "peak=3999"}};
  size_t i;
  int failed = 0;
  for (i = 0u; i < sizeof cases / sizeof cases[0]; i++) {
    char concat[192];
    char chunked[192];
    int pass = run_case(cases[i].bytes, cases[i].len, 0u, concat, sizeof concat) &&
               run_case(cases[i].bytes, cases[i].len, cases[i].chunk, chunked, sizeof chunked) &&
               text_equal(concat, cases[i].expect) && text_equal(concat, chunked);
    report(cases[i].name, pass);
    if (!pass) failed += 1;
  }
  for (i = 0u; i < sizeof controls / sizeof controls[0]; i++) {
    char line[192] = "";
    int pass = run_case(controls[i].bytes, controls[i].len, 0u, line, sizeof line) &&
               !text_contains(line, controls[i].wrong);
    printf("# %s true=%s\n", controls[i].name, line);
    report(controls[i].name, pass);
    if (!pass) failed += 1;
  }
  return failed == 0 ? 0 : 1;
}
#endif /* AUDIO_STATS_SELFTEST */
