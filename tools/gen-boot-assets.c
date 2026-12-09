/*
 * tools/gen-boot-assets.c - deterministic generator for the original boot-envelope backdrop palette (23-01).
 *
 * Provenance: original to this repository. Input is fixtures/boot/assets.spec (authored here); no
 * third-party art, tool output, font or palette is read. Licence: Apache-2.0 (see LICENSE; G10,
 * provisional until checked before any public step).
 *
 * Usage: gen-boot-assets SPEC OUTDIR
 * Writes, in OUTDIR: bg_pal.bin (32 B, 16 CGRAM entries; entry 0 is the backdrop).
 * Format: 15-bit BGR little-endian colours, word = R | (G << 5) | (B << 10) (R/G/B 0..31).
 * Output is a pure function of the spec: no clock, locale or random input. Exit 0 ok, 1 spec error, 2 I/O.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAL_ENTRIES 16u

static uint8_t bg_pal[PAL_ENTRIES * 2u];
static int pal_seen[PAL_ENTRIES];

static void die(unsigned line, const char *msg) {
  fprintf(stderr, "gen-boot-assets: spec line %u: %s\n", line, msg);
  exit(1);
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
  if (argc != 3) {
    fprintf(stderr, "usage: gen-boot-assets SPEC OUTDIR\n");
    return 2;
  }
  in = fopen(argv[1], "rb");
  if (in == NULL) {
    fprintf(stderr, "gen-boot-assets: cannot read %s\n", argv[1]);
    return 2;
  }
  memset(bg_pal, 0, sizeof bg_pal);
  while (fgets(buf, sizeof buf, in) != NULL) {
    char which[16];
    unsigned a, b, cc, d;
    size_t n = strlen(buf);
    line++;
    if (n == 0 || buf[n - 1] != '\n') die(line, "line too long or missing LF");
    buf[--n] = '\0';
    if (n == 0 || buf[0] == '#') continue;
    if (sscanf(buf, "pal %15s %u %u %u %u", which, &a, &b, &cc, &d) == 5 && strncmp(buf, "pal", 3) == 0) {
      uint16_t w;
      if (strcmp(which, "bg") != 0 || a >= PAL_ENTRIES || b > 31u || cc > 31u || d > 31u)
        die(line, "bad pal line");
      w = (uint16_t)(b | (cc << 5) | (d << 10));
      bg_pal[a * 2u] = (uint8_t)(w & 0xFFu);
      bg_pal[a * 2u + 1u] = (uint8_t)(w >> 8);
      pal_seen[a] = 1;
    } else {
      die(line, "unrecognised line");
    }
  }
  fclose(in);
  if (!pal_seen[0]) {
    fprintf(stderr, "gen-boot-assets: backdrop palette entry 0 is missing\n");
    return 1;
  }
  if (!write_file(argv[2], "bg_pal.bin", bg_pal, sizeof bg_pal)) return 2;
  return 0;
}
