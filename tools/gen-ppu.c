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
#include <limits.h>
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
  unsigned mod;
  check_bpp(line, bpp);
  mod = 1u << (unsigned)bpp;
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
  /* Unsigned comparison: word_base is already in 0..VRAM_WORDS-1, so the
   * subtraction cannot underflow, and count is a positive int, so the cast is
   * safe. An int sum here would overflow (UB) for a huge count before the
   * range check could reject it. */
  if ((unsigned)count > VRAM_WORDS - (unsigned)word_base) die(line, "map words run past the end of VRAM");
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

/* Parse one directive line: the keyword `kw` followed by `n` integers.
 * Returns n when the keyword matches and all n numbers parse as int, else 0.
 * strtol (base 0) is used so an out-of-range value is a clean rejection; the
 * previous sscanf("%i") form had undefined behaviour on overflow. Leading
 * whitespace before a number is skipped and text after the last number is
 * ignored, matching the old matching rules. */
static int parse_directive(const char *buf, const char *kw, int *vals, int n) {
  const char *p = buf;
  size_t klen = strlen(kw);
  int i;
  if (strncmp(p, kw, klen) != 0) return 0;
  p += klen;
  for (i = 0; i < n; i++) {
    char *end;
    long v;
    while (*p == ' ' || *p == '\t') p++;
    errno = 0;
    v = strtol(p, &end, 0);
    if (end == p || errno == ERANGE || v < (long)INT_MIN || v > (long)INT_MAX) return 0;
    vals[i] = (int)v;
    p = end;
  }
  return n;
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
    int v[6];
    line++;
    if (n == 0u || buf[n - 1u] != '\n') {
      fclose(in);
      die(line, "line too long or missing LF");
    }
    buf[--n] = '\0';
    if (n == 0u || buf[0] == '#') continue;
    if (parse_directive(buf, "cgram", v, 2) == 2) {
      add_cgram(line, (unsigned)v[0], (unsigned)v[1]);
    } else if (parse_directive(buf, "vram", v, 2) == 2) {
      add_vram_word(line, (unsigned)v[0], (unsigned)v[1]);
    } else if (parse_directive(buf, "solid", v, 4) == 4) {
      solid_tile(line, v[0], v[1], v[2], v[3]);
    } else if (parse_directive(buf, "corner", v, 4) == 4) {
      corner_tile(line, v[0], v[1], v[2], v[3]);
    } else if (parse_directive(buf, "grad", v, 6) == 6) {
      grad_tile(line, v[0], v[1], v[2], v[3], v[4], v[5]);
    } else if (parse_directive(buf, "mapword", v, 2) == 2) {
      add_vram_word(line, (unsigned)v[0], (unsigned)v[1]);
    } else if (parse_directive(buf, "map", v, 3) == 3) {
      map_fill(line, v[0], v[1], v[2]);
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
