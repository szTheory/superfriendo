/*
 * tools/gen-ppu.c - deterministic generator for the original PPU data fixtures (plan 58-02; MODE-12, MODE-13).
 *
 * Provenance: original to this repository, written for Phase 58 (v1.13) of the PPU evidence work. The input is a
 * text spec authored here (fixtures/ppu-<group>/assets.spec); no third-party art, tool output, palette or tile
 * data is read. Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: gen-ppu SPEC OUT
 * Input, one directive per line; blank lines and lines starting with '#' are ignored; numbers are decimal or
 * 0x-prefixed hex:
 *   cgram <index> <rgb>                        CGRAM entry index 0..255, 15-bit BGR value 0..0x7FFF
 *   vram <word> <value>                        one VRAM word 0..0x7FFF, 16-bit value
 *   solid <byte-base> <tile> <bpp> <pixel>     fill an 8x8 tile with one pixel value (bpp 2, 4 or 8)
 *   corner <byte-base> <tile> <bpp> <pixel>    only the top-left pixel is set
 *   grad <byte-base> <tile> <bpp> <first> <col-step> <row-step>
 *                                              pixel = (first + column * col-step + row * row-step) mod 2^bpp
 *   map <word-base> <entry> <count>            fill `count` consecutive map words with one entry
 *   mapword <word> <entry>                     one map word
 * A tile's bytes start at byte-base + tile * bpp * 8 and use the SNES planar layout: bitplanes 0/1 by row, then
 * 2/3, then 4/5, then 6/7.
 * Output: OUT, the PPU1 blob: the 4-byte magic "PPU1", u16le format version 1, u16le record count, then 6-byte
 * records { kind u8 (0 = VRAM word, 1 = CGRAM entry), reserved u8 0, address u16le, value u16le }. A VRAM record
 * writes one word (value low byte first); a CGRAM record writes one 15-bit colour.
 * The output is a pure function of the spec: no clock, locale, random input or host path enters it, and records
 * are emitted in spec order. Exit 0 ok, 1 spec error, 2 I/O.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_RECORDS 60000u
#define VRAM_BYTES 0x10000u
#define VRAM_WORDS 0x8000u

static uint8_t g_kind[MAX_RECORDS];
static uint16_t g_addr[MAX_RECORDS];
static uint16_t g_value[MAX_RECORDS];
static unsigned g_count;

static void die(unsigned line, const char *msg) {
  fprintf(stderr, "gen-ppu: spec line %u: %s\n", line, msg);
  exit(1);
}

static void add(unsigned line, unsigned kind, unsigned addr, unsigned value) {
  if (g_count >= MAX_RECORDS) die(line, "too many records");
  if (kind > 1u || addr > 0xFFFFu || value > 0xFFFFu) die(line, "record value out of range");
  g_kind[g_count] = (uint8_t)kind;
  g_addr[g_count] = (uint16_t)addr;
  g_value[g_count] = (uint16_t)value;
  g_count++;
}

static void add_vram_word(unsigned line, unsigned word, unsigned value) {
  if (word >= VRAM_WORDS) die(line, "VRAM word must be 0..0x7FFF");
  if (value > 0xFFFFu) die(line, "VRAM value must be 0..0xFFFF");
  add(line, 0u, word, value);
}

static void add_cgram(unsigned line, unsigned index, unsigned rgb) {
  if (index > 0xFFu) die(line, "CGRAM index must be 0..0xFF");
  if (rgb > 0x7FFFu) die(line, "CGRAM colour must be 0..0x7FFF");
  add(line, 1u, index, rgb);
}

static void check_bpp(unsigned line, int bpp) {
  if (bpp != 2 && bpp != 4 && bpp != 8) die(line, "bpp must be 2, 4 or 8");
}

static void check_tile_base(unsigned line, int byte_base, int tile, int bpp) {
  unsigned base;
  unsigned bytes = (unsigned)bpp * 8u;
  if (byte_base < 0 || (byte_base & 1) != 0) die(line, "byte base must be a non-negative even address");
  if (tile < 0 || tile > 0x3FF) die(line, "tile number must be 0..0x3FF");
  base = (unsigned)byte_base + (unsigned)tile * bytes;
  if (base + bytes > VRAM_BYTES) die(line, "tile bytes run past the end of VRAM");
}

static void emit_tile(unsigned line, int byte_base, int tile, int bpp, const uint8_t px[8][8]) {
  unsigned base;
  unsigned pair;
  unsigned row;
  unsigned col;
  check_tile_base(line, byte_base, tile, bpp);
  base = (unsigned)byte_base + (unsigned)tile * (unsigned)bpp * 8u;
  for (pair = 0u; pair < (unsigned)bpp / 2u; pair++) {
    for (row = 0u; row < 8u; row++) {
      unsigned lo = 0u;
      unsigned hi = 0u;
      for (col = 0u; col < 8u; col++) {
        unsigned v = px[row][col];
        lo |= ((v >> (pair * 2u)) & 1u) << (7u - col);
        hi |= ((v >> (pair * 2u + 1u)) & 1u) << (7u - col);
      }
      add_vram_word(line, (base + pair * 16u + row * 2u) / 2u, lo | (hi << 8));
    }
  }
}

static void solid_tile(unsigned line, int byte_base, int tile, int bpp, int pixel) {
  uint8_t px[8][8];
  unsigned i;
  check_bpp(line, bpp);
  if (pixel < 0 || pixel >= (1 << bpp)) die(line, "pixel value does not fit the bit depth");
  for (i = 0u; i < 64u; i++) px[i / 8u][i % 8u] = (uint8_t)pixel;
  emit_tile(line, byte_base, tile, bpp, (const uint8_t(*)[8])px);
}

static void corner_tile(unsigned line, int byte_base, int tile, int bpp, int pixel) {
  uint8_t px[8][8];
  unsigned i;
  check_bpp(line, bpp);
  if (pixel < 0 || pixel >= (1 << bpp)) die(line, "pixel value does not fit the bit depth");
  for (i = 0u; i < 64u; i++) px[i / 8u][i % 8u] = 0u;
  px[0][0] = (uint8_t)pixel;
  emit_tile(line, byte_base, tile, bpp, (const uint8_t(*)[8])px);
}

static void grad_tile(unsigned line, int byte_base, int tile, int bpp, int first, int col_step, int row_step) {
  uint8_t px[8][8];
  unsigned row;
  unsigned col;
  unsigned mod = 1u << bpp;
  check_bpp(line, bpp);
  if (first < 0 || first >= (int)mod || col_step < 0 || row_step < 0) die(line, "grad values must be non-negative and first must fit the bit depth");
  for (row = 0u; row < 8u; row++)
    for (col = 0u; col < 8u; col++)
      px[row][col] = (uint8_t)(((unsigned)first + col * (unsigned)col_step + row * (unsigned)row_step) % mod);
  emit_tile(line, byte_base, tile, bpp, (const uint8_t(*)[8])px);
}

static void map_fill(unsigned line, int word_base, int entry, int count) {
  int i;
  if (word_base < 0 || word_base >= (int)VRAM_WORDS) die(line, "map word base must be 0..0x7FFF");
  if (entry < 0 || entry > 0xFFFF) die(line, "map entry must be 0..0xFFFF");
  if (count < 1) die(line, "map count must be at least 1");
  if (word_base + count > (int)VRAM_WORDS) die(line, "map words run past the end of VRAM");
  for (i = 0; i < count; i++) add_vram_word(line, (unsigned)(word_base + i), (unsigned)entry);
}

static int write_blob(const char *path) {
  FILE *f = fopen(path, "wb");
  uint8_t hdr[8];
  unsigned i;
  if (f == NULL) return 0;
  hdr[0] = 'P';
  hdr[1] = 'P';
  hdr[2] = 'U';
  hdr[3] = '1';
  hdr[4] = 1u;
  hdr[5] = 0u;
  hdr[6] = (uint8_t)(g_count & 0xFFu);
  hdr[7] = (uint8_t)(g_count >> 8);
  if (fwrite(hdr, 1u, sizeof hdr, f) != sizeof hdr) {
    fclose(f);
    return 0;
  }
  for (i = 0u; i < g_count; i++) {
    uint8_t r[6];
    r[0] = g_kind[i];
    r[1] = 0u;
    r[2] = (uint8_t)(g_addr[i] & 0xFFu);
    r[3] = (uint8_t)(g_addr[i] >> 8);
    r[4] = (uint8_t)(g_value[i] & 0xFFu);
    r[5] = (uint8_t)(g_value[i] >> 8);
    if (fwrite(r, 1u, sizeof r, f) != sizeof r) {
      fclose(f);
      return 0;
    }
  }
  return fclose(f) == 0;
}

int main(int argc, char **argv) {
  FILE *in;
  char buf[256];
  unsigned line = 0u;
  if (argc != 3) {
    fprintf(stderr, "usage: gen-ppu SPEC OUT\n");
    return 2;
  }
  in = fopen(argv[1], "rb");
  if (in == NULL) {
    fprintf(stderr, "gen-ppu: cannot read %s: %s\n", argv[1], strerror(errno));
    return 2;
  }
  while (fgets(buf, (int)sizeof buf, in) != NULL) {
    size_t n = strlen(buf);
    int a;
    int b;
    int c;
    int d;
    int e;
    int f;
    line++;
    if (n == 0u || buf[n - 1u] != '\n') {
      fclose(in);
      die(line, "line too long or missing LF");
    }
    buf[--n] = '\0';
    if (n == 0u || buf[0] == '#') continue;
    if (sscanf(buf, "cgram %i %i", &a, &b) == 2) {
      add_cgram(line, (unsigned)a, (unsigned)b);
    } else if (sscanf(buf, "vram %i %i", &a, &b) == 2) {
      add_vram_word(line, (unsigned)a, (unsigned)b);
    } else if (sscanf(buf, "solid %i %i %i %i", &a, &b, &c, &d) == 4) {
      solid_tile(line, a, b, c, d);
    } else if (sscanf(buf, "corner %i %i %i %i", &a, &b, &c, &d) == 4) {
      corner_tile(line, a, b, c, d);
    } else if (sscanf(buf, "grad %i %i %i %i %i %i", &a, &b, &c, &d, &e, &f) == 6) {
      grad_tile(line, a, b, c, d, e, f);
    } else if (sscanf(buf, "mapword %i %i", &a, &b) == 2) {
      add_vram_word(line, (unsigned)a, (unsigned)b);
    } else if (sscanf(buf, "map %i %i %i", &a, &b, &c) == 3) {
      map_fill(line, a, b, c);
    } else {
      fclose(in);
      die(line, "unrecognised line");
    }
  }
  fclose(in);
  if (!write_blob(argv[2])) {
    fprintf(stderr, "gen-ppu: cannot write %s\n", argv[2]);
    return 2;
  }
  return 0;
}
