/*
 * tools/gen-scenario-art.c - deterministic generator for the original "Frog Hop" scenario art (06-05b).
 *
 * Provenance: original to this repository, written for the scenario decision of docs/decisions/G-cc65-toolchain.md
 * (owner batch 2, 2026-12-02). Input is fixtures/scenario/assets.spec (authored here); no third-party art, tool
 * output, font or palette is read. It replaces pcx2snes and the python tmx module named in
 * docs/decisions/G8-castle-platformer-audit.md. Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: gen-scenario-art SPEC OUTDIR
 * Writes, in OUTDIR: bg_pal.bin (32 B) obj_pal.bin (32 B) bg_tiles.bin (6 tiles, 192 B)
 *                    obj_row0.bin (4 tiles, 128 B) obj_row1.bin (4 tiles, 128 B) map.bin (64x32 words, 4096 B)
 * Formats: 4bpp SNES tiles (bitplanes 0/1 interleaved by row, then 2/3), 15-bit BGR little-endian colours,
 * tilemap words = tile number (palette 0, priority 0, no flip) in two 32x32 screens, left then right.
 * Output is a pure function of the spec: no clock, locale or random input. Exit 0 ok, 1 spec error, 2 I/O.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BG_TILES 6u
#define MAP_COLS 64u
#define MAP_ROWS 32u
#define COIN_ROW 22u

static uint8_t bg_pal[32], obj_pal[32];
static uint8_t bg_pix[BG_TILES][8][8];
static uint8_t spr_pix[2][16][16]; /* slot 0 and 2 -> index 0 and 1 */
static int bg_seen[BG_TILES], spr_seen[2];
static uint16_t map[MAP_ROWS][MAP_COLS];

static void die(unsigned line, const char *msg) {
  fprintf(stderr, "gen-scenario-art: spec line %u: %s\n", line, msg);
  exit(1);
}

static int hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c == '.') return 0;
  return -1;
}

static void row_chars(const char *s, unsigned n, uint8_t *dst, unsigned line) {
  unsigned i;
  if (strlen(s) != n) die(line, "pixel row has the wrong length");
  for (i = 0; i < n; i++) {
    int v = hexval((unsigned char)s[i]);
    if (v < 0) die(line, "pixel row has a character outside [0-9a-f.]");
    dst[i] = (uint8_t)v;
  }
}

static void encode_tile(const uint8_t px[8][8], uint8_t out[32]) {
  unsigned y, x, p;
  memset(out, 0, 32);
  for (y = 0; y < 8; y++) {
    for (p = 0; p < 4; p++) {
      uint8_t b = 0;
      for (x = 0; x < 8; x++) b = (uint8_t)(b | (((px[y][x] >> p) & 1u) << (7u - x)));
      out[(p >> 1) * 16u + y * 2u + (p & 1u)] = b;
    }
  }
}

static void sub_tile(uint8_t spr[16][16], unsigned ty, unsigned tx, uint8_t t[8][8]) {
  unsigned y, x;
  for (y = 0; y < 8; y++)
    for (x = 0; x < 8; x++) t[y][x] = spr[ty * 8u + y][tx * 8u + x];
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

int main(int argc, char **argv) {
  FILE *in;
  char buf[256];
  unsigned line = 0;
  uint8_t out[4096];
  unsigned r, c, i, t;
  uint8_t tile[8][8];
  if (argc != 3) { fprintf(stderr, "usage: gen-scenario-art SPEC OUTDIR\n"); return 2; }
  in = fopen(argv[1], "rb");
  if (in == NULL) { fprintf(stderr, "gen-scenario-art: cannot read %s\n", argv[1]); return 2; }
  memset(map, 0, sizeof map);
  while (fgets(buf, sizeof buf, in) != NULL) {
    char kind[16], which[16];
    unsigned a, b, cc, d;
    size_t n = strlen(buf);
    line++;
    if (n == 0 || buf[n - 1] != '\n') die(line, "line too long or missing LF");
    buf[--n] = '\0';
    if (n == 0 || buf[0] == '#') continue;
    if (sscanf(buf, "pal %15s %u %u %u %u", which, &a, &b, &cc, &d) == 5) {
      uint8_t *pal = strcmp(which, "bg") == 0 ? bg_pal : strcmp(which, "obj") == 0 ? obj_pal : NULL;
      uint16_t w;
      if (pal == NULL || a > 15u || b > 31u || cc > 31u || d > 31u) die(line, "bad pal line");
      w = (uint16_t)(b | (cc << 5) | (d << 10));
      pal[a * 2u] = (uint8_t)(w & 0xFFu);
      pal[a * 2u + 1u] = (uint8_t)(w >> 8);
    } else if (sscanf(buf, "tile bg %u", &a) == 1 && strncmp(buf, "tile bg", 7) == 0) {
      if (a >= BG_TILES || bg_seen[a]) die(line, "bad or repeated bg tile number");
      for (r = 0; r < 8; r++) {
        line++;
        if (fgets(buf, sizeof buf, in) == NULL) die(line, "tile ends early");
        n = strlen(buf);
        if (n == 0 || buf[n - 1] != '\n') die(line, "line too long or missing LF");
        buf[n - 1] = '\0';
        row_chars(buf, 8, bg_pix[a][r], line);
      }
      bg_seen[a] = 1;
    } else if (sscanf(buf, "sprite16 %u %15s", &a, kind) == 2 && strncmp(buf, "sprite16", 8) == 0) {
      unsigned idx = a / 2u;
      if ((a != 0u && a != 2u) || strcmp(kind, "mirror") != 0 || spr_seen[idx]) die(line, "bad sprite16 line");
      for (r = 0; r < 16; r++) {
        uint8_t half[8];
        line++;
        if (fgets(buf, sizeof buf, in) == NULL) die(line, "sprite ends early");
        n = strlen(buf);
        if (n == 0 || buf[n - 1] != '\n') die(line, "line too long or missing LF");
        buf[n - 1] = '\0';
        row_chars(buf, 8, half, line);
        for (c = 0; c < 8; c++) {
          spr_pix[idx][r][c] = half[c];
          spr_pix[idx][r][15u - c] = half[c];
        }
      }
      spr_seen[idx] = 1;
    } else if (sscanf(buf, "maprow %u %u", &a, &b) == 2 && strncmp(buf, "maprow", 6) == 0) {
      if (a >= MAP_ROWS || b >= BG_TILES) die(line, "bad maprow line");
      for (c = 0; c < MAP_COLS; c++) map[a][c] = (uint16_t)b;
    } else if (sscanf(buf, "mapat %u %u %u", &a, &b, &cc) == 3 && strncmp(buf, "mapat", 5) == 0) {
      if (a >= MAP_ROWS || b >= MAP_COLS || cc >= BG_TILES) die(line, "bad mapat line");
      map[a][b] = (uint16_t)cc;
    } else if (sscanf(buf, "coin %u %u", &a, &b) == 2 && strncmp(buf, "coin", 4) == 0) {
      if (a >= MAP_COLS || (b != 1u && b != 2u)) die(line, "bad coin line");
      map[COIN_ROW][a] = (uint16_t)(b == 1u ? 3u : 4u);
    } else {
      die(line, "unrecognised line");
    }
  }
  fclose(in);
  for (t = 0; t < BG_TILES; t++) if (!bg_seen[t]) { fprintf(stderr, "gen-scenario-art: bg tile %u is missing\n", t); return 1; }
  if (!spr_seen[0] || !spr_seen[1]) { fprintf(stderr, "gen-scenario-art: both frog frames are required\n"); return 1; }
  if (!write_file(argv[2], "bg_pal.bin", bg_pal, sizeof bg_pal) || !write_file(argv[2], "obj_pal.bin", obj_pal, sizeof obj_pal)) return 2;
  for (t = 0; t < BG_TILES; t++) encode_tile(bg_pix[t], out + t * 32u);
  if (!write_file(argv[2], "bg_tiles.bin", out, BG_TILES * 32u)) return 2;
  for (r = 0; r < 2; r++) { /* object row r holds tiles r*16 + 0..3: TL/TR of frame A then frame B (bottom half on row 1) */
    for (i = 0; i < 2; i++) {
      sub_tile(spr_pix[i], r, 0, tile); encode_tile(tile, out + (i * 2u) * 32u);
      sub_tile(spr_pix[i], r, 1, tile); encode_tile(tile, out + (i * 2u + 1u) * 32u);
    }
    if (!write_file(argv[2], r == 0 ? "obj_row0.bin" : "obj_row1.bin", out, 128u)) return 2;
  }
  for (i = 0; i < 2; i++)
    for (r = 0; r < MAP_ROWS; r++)
      for (c = 0; c < 32; c++) {
        uint16_t w = map[r][i * 32u + c];
        out[(i * 1024u + r * 32u + c) * 2u] = (uint8_t)(w & 0xFFu);
        out[(i * 1024u + r * 32u + c) * 2u + 1u] = (uint8_t)(w >> 8);
      }

  if (!write_file(argv[2], "map.bin", out, 4096u)) return 2;
  return 0;
}
