/*
 * tools/gen-boot-assets.c - deterministic generator for the original boot-envelope scene (23-02).
 *
 * Provenance: original to this repository. Input is fixtures/boot/assets.spec (authored here); no
 * third-party art, tool output, font or palette is read. Licence: Apache-2.0 (see LICENSE; G10,
 * provisional until checked before any public step).
 *
 * Usage: gen-boot-assets SPEC OUTDIR
 * Writes, in OUTDIR, in the fixed order declared by fixtures/boot/consts.inc:
 *   bg_pal.bin (32 B) obj_pal.bin (32 B) bg_tiles.bin (8 x 32 B = 256 B, 4bpp)
 *   bg3_tiles.bin (4 x 16 B = 64 B, 2bpp) obj_row0.bin (4 x 32 B = 128 B) obj_row1.bin (128 B)
 *   map1.bin map2.bin map3.bin (each 32x32 words = 2048 B) oam.bin (544 B) hdma.bin (2*BANDS+1 B)
 *   brr.bin (one 9-byte looped BRR block, plan 32-04)
 * Formats: 4bpp SNES tiles (bitplanes 0/1 interleaved by row, then 2/3), 2bpp tiles (planes 0/1),
 * 15-bit BGR little-endian colours, map words = tile | palette<<10, OAM 128 sprites x 4 bytes plus the
 * 32-byte high table. Output is a pure function of the spec: no clock, locale or random input.
 * Exit 0 ok, 1 spec error, 2 I/O.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BG_TILES 8u
#define BG3_TILES 4u
#define MAP_COLS 32u
#define MAP_ROWS 32u
#define OAM_BYTES 544u
#define OAM_HIGH 512u
#define HDMA_MAX_BANDS 112u
#define HDMA_BYTES_MAX (HDMA_MAX_BANDS * 2u + 1u)

static uint8_t bg_pal[32], obj_pal[32];
static uint8_t bg_pix[BG_TILES][8][8];
static uint8_t bg3_pix[BG3_TILES][8][8];
static uint8_t spr_pix[2][16][16]; /* slot 0 and 2 -> index 0 and 1 */
static uint16_t map[3][MAP_ROWS][MAP_COLS];
static uint8_t oam[OAM_BYTES];
static uint8_t hdma[HDMA_BYTES_MAX];
static unsigned hdma_bytes;
static uint8_t brr_block[9];
static int bg_seen[BG_TILES], bg3_seen[BG3_TILES], spr_seen[2];
static int hdma_seen, oam_seen, brr_seen;

static void die(unsigned line, const char *msg) {
  fprintf(stderr, "gen-boot-assets: spec line %u: %s\n", line, msg);
  exit(1);
}

static int hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c == '.') return 0;
  return -1;
}

static void row_chars(const char *s, unsigned n, uint8_t *dst, unsigned line, unsigned bpp) {
  unsigned i;
  unsigned max = 1u << bpp;
  if (strlen(s) != n) die(line, "pixel row has the wrong length");
  for (i = 0; i < n; i++) {
    int v = hexval((unsigned char)s[i]);
    if (v < 0) die(line, "pixel row has a character outside [0-9a-f.]");
    if ((unsigned)v >= max) die(line, "pixel value exceeds the tile bit depth");
    dst[i] = (uint8_t)v;
  }
}

/* Encode one 8x8 tile at bpp 2 or 4 (planes 0/1 then, for 4bpp, planes 2/3). */
static void encode_tile(const uint8_t px[8][8], uint8_t *out, unsigned bpp) {
  unsigned y, p;
  memset(out, 0, bpp == 4u ? 32u : 16u);
  for (y = 0; y < 8; y++) {
    for (p = 0; p < bpp; p++) {
      uint8_t b = 0;
      unsigned x;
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
  if (fwrite(buf, 1, n, f) != n) {
    fclose(f);
    return 0;
  }
  return fclose(f) == 0;
}

int main(int argc, char **argv) {
  FILE *in;
  char buf[256];
  unsigned line = 0;
  uint8_t out[4096];
  unsigned r, c, i, t;
  uint8_t tile[8][8];
  if (argc != 3) {
    fprintf(stderr, "usage: gen-boot-assets SPEC OUTDIR\n");
    return 2;
  }
  in = fopen(argv[1], "rb");
  if (in == NULL) {
    fprintf(stderr, "gen-boot-assets: cannot read %s\n", argv[1]);
    return 2;
  }
  memset(map, 0, sizeof map);
  memset(oam, 0, sizeof oam);
  for (i = 0u; i < 128u; i++) oam[i * 4u + 1u] = 0xF0u; /* park every sprite below the picture */
  while (fgets(buf, sizeof buf, in) != NULL) {
    char kind[16], which[16];
    unsigned a, b, cc, d;
    unsigned bv[9];
    int used = 0;
    size_t n = strlen(buf);
    line++;
    if (n == 0 || buf[n - 1] != '\n') die(line, "line too long or missing LF");
    buf[--n] = '\0';
    if (n == 0 || buf[0] == '#') continue;
    if (strncmp(buf, "brr", 3) == 0 && (buf[3] == ' ' || buf[3] == '\0')) {
      int got;
      if (brr_seen) die(line, "repeated brr line");
      got = sscanf(buf, "brr %x %x %x %x %x %x %x %x %x %n", &bv[0], &bv[1], &bv[2], &bv[3], &bv[4], &bv[5],
                   &bv[6], &bv[7], &bv[8], &used);
      if (got != 9) die(line, "brr line needs exactly nine hex bytes");
      while (buf[used] == ' ') used++;
      if (buf[used] != '\0') die(line, "brr line has extra tokens");
      for (i = 0u; i < 9u; i++)
        if (bv[i] > 0xFFu) die(line, "brr byte is out of range (0..255)");
      if ((bv[0] >> 4) > 12u) die(line, "brr header range exceeds 12");
      for (i = 0u; i < 9u; i++) brr_block[i] = (uint8_t)bv[i];
      brr_seen = 1;
    } else if (sscanf(buf, "pal %15s %u %u %u %u", which, &a, &b, &cc, &d) == 5) {
      uint8_t *pal = strcmp(which, "bg") == 0 ? bg_pal : strcmp(which, "obj") == 0 ? obj_pal : NULL;
      uint16_t w;
      if (pal == NULL || a > 15u || b > 31u || cc > 31u || d > 31u) die(line, "bad pal line");
      w = (uint16_t)(b | (cc << 5) | (d << 10));
      pal[a * 2u] = (uint8_t)(w & 0xFFu);
      pal[a * 2u + 1u] = (uint8_t)(w >> 8);
    } else if (sscanf(buf, "tile bg3 %u", &a) == 1 && strncmp(buf, "tile bg3", 8) == 0) {
      if (a >= BG3_TILES || bg3_seen[a]) die(line, "bad or repeated bg3 tile number");
      for (r = 0; r < 8; r++) {
        line++;
        if (fgets(buf, sizeof buf, in) == NULL) die(line, "tile ends early");
        n = strlen(buf);
        if (n == 0 || buf[n - 1] != '\n') die(line, "line too long or missing LF");
        buf[n - 1] = '\0';
        row_chars(buf, 8, bg3_pix[a][r], line, 2);
      }
      bg3_seen[a] = 1;
    } else if (sscanf(buf, "tile bg %u", &a) == 1 && strncmp(buf, "tile bg", 7) == 0) {
      if (a >= BG_TILES || bg_seen[a]) die(line, "bad or repeated bg tile number");
      for (r = 0; r < 8; r++) {
        line++;
        if (fgets(buf, sizeof buf, in) == NULL) die(line, "tile ends early");
        n = strlen(buf);
        if (n == 0 || buf[n - 1] != '\n') die(line, "line too long or missing LF");
        buf[n - 1] = '\0';
        row_chars(buf, 8, bg_pix[a][r], line, 4);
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
        row_chars(buf, 8, half, line, 4);
        for (c = 0; c < 8; c++) {
          spr_pix[idx][r][c] = half[c];
          spr_pix[idx][r][15u - c] = half[c];
        }
      }
      spr_seen[idx] = 1;
    } else if (sscanf(buf, "mapcol %u %u %u %u", &a, &b, &cc, &d) == 4 && strncmp(buf, "mapcol", 6) == 0) {
      if (a < 1u || a > 3u || b >= MAP_COLS || cc >= (a == 3u ? BG3_TILES : BG_TILES) || d > 7u)
        die(line, "bad mapcol line");
      for (r = 0; r < MAP_ROWS; r++) map[a - 1u][r][b] = (uint16_t)(cc | (d << 10));
    } else if (sscanf(buf, "maprow %u %u %u %u", &a, &b, &cc, &d) == 4 && strncmp(buf, "maprow", 6) == 0) {
      if (a < 1u || a > 3u || b >= MAP_ROWS || cc >= (a == 3u ? BG3_TILES : BG_TILES) || d > 7u)
        die(line, "bad maprow line");
      for (c = 0; c < MAP_COLS; c++) map[a - 1u][b][c] = (uint16_t)(cc | (d << 10));
    } else if (sscanf(buf, "mapat %u %u %u %u %u", &a, &b, &cc, &d, &i) == 5 && strncmp(buf, "mapat", 5) == 0) {
      if (a < 1u || a > 3u || b >= MAP_ROWS || cc >= MAP_COLS || d >= (a == 3u ? BG3_TILES : BG_TILES) || i > 7u)
        die(line, "bad mapat line");
      map[a - 1u][b][cc] = (uint16_t)(d | (i << 10));
    } else if (sscanf(buf, "oam %u %u %u %u %u %u", &a, &b, &cc, &d, &i, &t) == 6 && strncmp(buf, "oam", 3) == 0) {
      unsigned shift = (a & 3u) * 2u;
      if (a >= 128u || b > 0x1FFu || cc > 0xFFu || d > 0xFFu || i > 0xFFu || t > 1u) die(line, "bad oam line");
      oam[a * 4u] = (uint8_t)(b & 0xFFu);
      oam[a * 4u + 1u] = (uint8_t)cc;
      oam[a * 4u + 2u] = (uint8_t)d;
      oam[a * 4u + 3u] = (uint8_t)i;
      oam[OAM_HIGH + (a >> 2)] =
          (uint8_t)((oam[OAM_HIGH + (a >> 2)] & ~(3u << shift)) | ((((b >> 8) & 1u) | (t << 1)) << shift));
      oam_seen = 1;
    } else if (sscanf(buf, "hdma %u %u %u", &a, &b, &cc) == 3 && strncmp(buf, "hdma", 4) == 0) {
      unsigned k;
      /* the last table byte written is cc + (b - 1); reject a base whose final increment would wrap a byte */
      if (hdma_seen || a < 1u || a > 127u || b < 1u || b > HDMA_MAX_BANDS || a * b > 224u || cc > 0xFFu ||
          cc + b > 0x100u)
        die(line, "bad hdma line");
      for (k = 0; k < b; k++) {
        hdma[k * 2u] = (uint8_t)a;
        hdma[k * 2u + 1u] = (uint8_t)(cc + k);
      }
      hdma[b * 2u] = 0x00u;
      hdma_bytes = b * 2u + 1u;
      hdma_seen = 1;
    } else {
      die(line, "unrecognised line");
    }
  }
  fclose(in);
  for (t = 0; t < BG_TILES; t++)
    if (!bg_seen[t]) {
      fprintf(stderr, "gen-boot-assets: bg tile %u is missing\n", t);
      return 1;
    }
  for (t = 0; t < BG3_TILES; t++)
    if (!bg3_seen[t]) {
      fprintf(stderr, "gen-boot-assets: bg3 tile %u is missing\n", t);
      return 1;
    }
  if (!spr_seen[0]) {
    fprintf(stderr, "gen-boot-assets: sprite slot 0 is missing\n");
    return 1;
  }
  if (!hdma_seen) {
    fprintf(stderr, "gen-boot-assets: hdma line is missing\n");
    return 1;
  }
  if (!oam_seen) {
    fprintf(stderr, "gen-boot-assets: oam line is missing\n");
    return 1;
  }
  if (!brr_seen) {
    fprintf(stderr, "gen-boot-assets: brr line is missing\n");
    return 1;
  }
  if (!write_file(argv[2], "brr.bin", brr_block, sizeof brr_block)) return 2;
  if (!write_file(argv[2], "bg_pal.bin", bg_pal, sizeof bg_pal) ||
      !write_file(argv[2], "obj_pal.bin", obj_pal, sizeof obj_pal))
    return 2;
  for (t = 0; t < BG_TILES; t++) encode_tile(bg_pix[t], out + t * 32u, 4u);
  if (!write_file(argv[2], "bg_tiles.bin", out, BG_TILES * 32u)) return 2;
  for (t = 0; t < BG3_TILES; t++) encode_tile(bg3_pix[t], out + t * 16u, 2u);
  if (!write_file(argv[2], "bg3_tiles.bin", out, BG3_TILES * 16u)) return 2;
  /* Object row 0: tiles 0,1 are the TL/TR quadrants; tiles 2,3 are zero. */
  memset(out, 0, 128u);
  sub_tile(spr_pix[0], 0u, 0u, tile);
  encode_tile(tile, out + 0u * 32u, 4u);
  sub_tile(spr_pix[0], 0u, 1u, tile);
  encode_tile(tile, out + 1u * 32u, 4u);
  if (!write_file(argv[2], "obj_row0.bin", out, 128u)) return 2;
  /* Object row 1: uploaded 16 tiles later, so its tile 0 is object tile 16 (BL) and tile 1 is 17 (BR). */
  memset(out, 0, 128u);
  sub_tile(spr_pix[0], 1u, 0u, tile);
  encode_tile(tile, out + 0u * 32u, 4u);
  sub_tile(spr_pix[0], 1u, 1u, tile);
  encode_tile(tile, out + 1u * 32u, 4u);
  if (!write_file(argv[2], "obj_row1.bin", out, 128u)) return 2;
  for (i = 0; i < 3u; i++) {
    for (r = 0; r < MAP_ROWS; r++)
      for (c = 0; c < MAP_COLS; c++) {
        uint16_t w = map[i][r][c];
        out[(r * MAP_COLS + c) * 2u] = (uint8_t)(w & 0xFFu);
        out[(r * MAP_COLS + c) * 2u + 1u] = (uint8_t)(w >> 8);
      }
    if (!write_file(argv[2], i == 0u ? "map1.bin" : i == 1u ? "map2.bin" : "map3.bin", out, 2048u)) return 2;
  }
  if (!write_file(argv[2], "oam.bin", oam, sizeof oam)) return 2;
  if (!write_file(argv[2], "hdma.bin", hdma, hdma_bytes)) return 2;
  return 0;
}
