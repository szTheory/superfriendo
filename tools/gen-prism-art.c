/*
 * tools/gen-prism-art.c - deterministic generator for the original "Prism Pad" scenario art (09-04).
 *
 * Provenance: original to this repository, duplicated with a suffix from the Frog Hop generator pattern
 * (tools/gen-scenario-art.c) and deliberately not generalised. Input is fixtures/prism-pad/assets.spec
 * (authored here); no third-party art, tool output, font or palette is read. Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: gen-prism-art SPEC OUTDIR
 * Writes, in OUTDIR: pal.bin (32 B) bg_tiles.bin (5 tiles, 160 B) bg1_map.bin (2048 B) bg2_map.bin (2048 B)
 *                    m7_pix.bin (5 characters, 320 B) m7_map.bin (34 rows x 128, 4352 B)
 * Formats: 15-bit BGR little-endian colours, 4bpp SNES tiles (bitplanes 0/1 interleaved by row, then 2/3),
 * 32x32 tilemap words = tile number (palette 0, priority 0, no flip), mode 7 characters and map as row-major
 * bytes. Output is a pure function of the spec. Exit 0 ok, 1 spec error (names the line), 2 I/O.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NTILE 5u
#define M7_ROWS_MAX 34u
#define M7_COLS 128u

static uint8_t pal[32];
static int pal_seen[16];
static uint8_t bg_pix[NTILE][8][8], m7_pix[NTILE][8][8];
static int bg_seen[NTILE], m7_seen[NTILE];
static uint16_t bg1_map[32][32], bg2_map[32][32];
static uint8_t m7_map[M7_ROWS_MAX][M7_COLS];
static int have_bg1, have_bg2, have_m7map;
static unsigned m7_rows;

static void die(unsigned line, const char *msg) {
  fprintf(stderr, "gen-prism-art: spec line %u: %s\n", line, msg);
  exit(1);
}

static int hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c == '.') return 0;
  return -1;
}

static void row_chars(const char *s, uint8_t *dst, unsigned line) {
  unsigned i;
  if (strlen(s) != 8u) die(line, "pixel row has the wrong length");
  for (i = 0; i < 8u; i++) {
    int v = hexval((unsigned char)s[i]);
    if (v < 0) die(line, "pixel row has a character outside [0-9a-f.]");
    dst[i] = (uint8_t)v;
  }
}

static void encode_tile(const uint8_t px[8][8], uint8_t out[32]) {
  unsigned y, x, p;
  memset(out, 0, 32);
  for (y = 0; y < 8; y++)
    for (p = 0; p < 4; p++) {
      uint8_t b = 0;
      for (x = 0; x < 8; x++) b = (uint8_t)(b | (((px[y][x] >> p) & 1u) << (7u - x)));
      out[(p >> 1) * 16u + y * 2u + (p & 1u)] = b;
    }
}

static int write_file(const char *dir, const char *name, const uint8_t *buf, size_t n) {
  char path[512];
  FILE *f;
  if (snprintf(path, sizeof path, "%s/%s", dir, name) >= (int)sizeof path) return 0;
  f = fopen(path, "wb");
  if (f == NULL) return 0;
  if (fwrite(buf, 1, n, f) != n) { fclose(f); return 0; }
  return fclose(f) == 0;
}

/* read and validate the next row of a tile body */
static void next_row(FILE *in, char *buf, size_t cap, unsigned *line, uint8_t *dst) {
  size_t n;
  (*line)++;
  if (fgets(buf, (int)cap, in) == NULL) die(*line, "tile ends early");
  n = strlen(buf);
  if (n == 0 || buf[n - 1] != '\n') die(*line, "line too long or missing LF");
  buf[n - 1] = '\0';
  row_chars(buf, dst, *line);
}

int main(int argc, char **argv) {
  FILE *in;
  char buf[256];
  unsigned line = 0;
  static uint8_t out[M7_ROWS_MAX * M7_COLS];
  unsigned r, c, t;
  if (argc != 3) { fprintf(stderr, "usage: gen-prism-art SPEC OUTDIR\n"); return 2; }
  in = fopen(argv[1], "rb");
  if (in == NULL) { fprintf(stderr, "gen-prism-art: cannot read %s\n", argv[1]); return 2; }
  while (fgets(buf, sizeof buf, in) != NULL) {
    unsigned a, b, cc, d;
    int used = 0;
    size_t n = strlen(buf);
    line++;
    if (n == 0 || buf[n - 1] != '\n') die(line, "line too long or missing LF");
    buf[--n] = '\0';
    if (n == 0 || buf[0] == '#') continue;
    if (strncmp(buf, "pal ", 4) == 0) {
      uint16_t w;
      if (sscanf(buf, "pal %u %u %u %u%n", &a, &b, &cc, &d, &used) != 4 || buf[used] != '\0' ||
          a > 15u || b > 31u || cc > 31u || d > 31u)
        die(line, "bad pal line");
      if (pal_seen[a]) die(line, "repeated pal index");
      pal_seen[a] = 1;
      w = (uint16_t)(b | (cc << 5) | (d << 10));
      pal[a * 2u] = (uint8_t)(w & 0xFFu);
      pal[a * 2u + 1u] = (uint8_t)(w >> 8);
    } else if (strncmp(buf, "tile bg ", 8) == 0) {
      if (sscanf(buf, "tile bg %u%n", &a, &used) != 1 || buf[used] != '\0' || a >= NTILE || bg_seen[a])
        die(line, "bad or repeated bg tile number");
      bg_seen[a] = 1;
      for (r = 0; r < 8; r++) next_row(in, buf, sizeof buf, &line, bg_pix[a][r]);
    } else if (strncmp(buf, "m7tile ", 7) == 0) {
      if (sscanf(buf, "m7tile %u%n", &a, &used) != 1 || buf[used] != '\0' || a >= NTILE || m7_seen[a])
        die(line, "bad or repeated m7 tile number");
      m7_seen[a] = 1;
      for (r = 0; r < 8; r++) next_row(in, buf, sizeof buf, &line, m7_pix[a][r]);
    } else if (strncmp(buf, "bg1stripe ", 10) == 0) {
      if (sscanf(buf, "bg1stripe %u %u%n", &a, &b, &used) != 2 || buf[used] != '\0' || a > 1023u || b == 0u ||
          b > 32u || have_bg1 || a + b - 1u > 1023u)
        die(line, "bad or repeated bg1stripe line");
      have_bg1 = 1;
      for (r = 0; r < 32; r++)
        for (c = 0; c < 32; c++) bg1_map[r][c] = (uint16_t)(a + (c % b));
    } else if (strncmp(buf, "bg2fill ", 8) == 0) {
      if (sscanf(buf, "bg2fill %u%n", &a, &used) != 1 || buf[used] != '\0' || a > 1023u || have_bg2)
        die(line, "bad or repeated bg2fill line");
      have_bg2 = 1;
      for (r = 0; r < 32; r++)
        for (c = 0; c < 32; c++) bg2_map[r][c] = (uint16_t)a;
    } else if (strncmp(buf, "m7map ", 6) == 0) {
      if (sscanf(buf, "m7map %u %u %u %u%n", &a, &b, &cc, &d, &used) != 4 || buf[used] != '\0' || have_m7map ||
          a > 255u || b > 255u || cc > 255u || d == 0u || d > M7_ROWS_MAX || a + cc > 255u)
        die(line, "bad or repeated m7map line");
      have_m7map = 1;
      m7_rows = d;
      for (r = 0; r < d; r++)
        for (c = 0; c < M7_COLS; c++) m7_map[r][c] = (uint8_t)(a + ((c + b * r) & cc));
    } else if (strncmp(buf, "hdma ", 5) == 0) {
      continue; /* owned by gen-prism-tables */
    } else {
      die(line, "unrecognised line");
    }
  }
  fclose(in);
  for (t = 0; t < 16; t++) if (!pal_seen[t]) { fprintf(stderr, "gen-prism-art: pal %u is missing\n", t); return 1; }
  for (t = 0; t < NTILE; t++) {
    if (!bg_seen[t]) { fprintf(stderr, "gen-prism-art: bg tile %u is missing\n", t); return 1; }
    if (!m7_seen[t]) { fprintf(stderr, "gen-prism-art: m7 tile %u is missing\n", t); return 1; }
  }
  if (!have_bg1 || !have_bg2 || !have_m7map) { fprintf(stderr, "gen-prism-art: a map rule is missing\n"); return 1; }
  if (m7_rows != M7_ROWS_MAX) { fprintf(stderr, "gen-prism-art: m7map must have %u rows\n", M7_ROWS_MAX); return 1; }
  if (!write_file(argv[2], "pal.bin", pal, sizeof pal)) return 2;
  for (t = 0; t < NTILE; t++) encode_tile(bg_pix[t], out + t * 32u);
  if (!write_file(argv[2], "bg_tiles.bin", out, NTILE * 32u)) return 2;
  for (r = 0; r < 32; r++)
    for (c = 0; c < 32; c++) {
      out[(r * 32u + c) * 2u] = (uint8_t)(bg1_map[r][c] & 0xFFu);
      out[(r * 32u + c) * 2u + 1u] = (uint8_t)(bg1_map[r][c] >> 8);
    }
  if (!write_file(argv[2], "bg1_map.bin", out, 2048u)) return 2;
  for (r = 0; r < 32; r++)
    for (c = 0; c < 32; c++) {
      out[(r * 32u + c) * 2u] = (uint8_t)(bg2_map[r][c] & 0xFFu);
      out[(r * 32u + c) * 2u + 1u] = (uint8_t)(bg2_map[r][c] >> 8);
    }
  if (!write_file(argv[2], "bg2_map.bin", out, 2048u)) return 2;
  for (t = 0; t < NTILE; t++)
    for (r = 0; r < 8; r++)
      for (c = 0; c < 8; c++) out[t * 64u + r * 8u + c] = m7_pix[t][r][c];
  if (!write_file(argv[2], "m7_pix.bin", out, NTILE * 64u)) return 2;
  for (r = 0; r < M7_ROWS_MAX; r++) memcpy(out + r * M7_COLS, m7_map[r], M7_COLS);
  if (!write_file(argv[2], "m7_map.bin", out, M7_ROWS_MAX * M7_COLS)) return 2;
  return 0;
}
