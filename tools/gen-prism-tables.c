/*
 * tools/gen-prism-tables.c - deterministic HDMA table generator for the "Prism Pad" scenario (09-04).
 *
 * Provenance: original to this repository, duplicated with a suffix from tools/gen-scenario-tables.c and not
 * generalised; input is only the `hdma` line of fixtures/prism-pad/assets.spec (authored here). No third-party
 * data. Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: gen-prism-tables SPEC OUTFILE
 * `hdma LINES BANDS BASE` -> OUTFILE: for k = 0..BANDS-1 the bytes LINES and BASE + k, then 0x00
 * (2 * BANDS + 1 bytes). LINES 1..127 (a count byte without the repeat flag), BANDS 1..100, BASE + BANDS - 1 <= 255.
 * Exactly one hdma line is required. Ignores every other spec line (gen-prism-art owns them).
 * Exit 0 ok, 1 spec error (names the line), 2 I/O.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
  FILE *in;
  char buf[256];
  uint8_t table[256];
  unsigned lines_per, bands, base, k, len = 0, line = 0;
  int have = 0;
  if (argc != 3) { fprintf(stderr, "usage: gen-prism-tables SPEC OUTFILE\n"); return 2; }
  in = fopen(argv[1], "rb");
  if (in == NULL) { fprintf(stderr, "gen-prism-tables: cannot read %s\n", argv[1]); return 2; }
  while (fgets(buf, sizeof buf, in) != NULL) {
    int used = 0;
    line++;
    if (strncmp(buf, "hdma ", 5) != 0) continue;
    if (have || sscanf(buf, "hdma %u %u %u%n", &lines_per, &bands, &base, &used) != 3 || buf[used] != '\n' ||
        lines_per < 1u || lines_per > 127u || bands < 1u || bands > 100u || base + bands - 1u > 255u) {
      fprintf(stderr, "gen-prism-tables: spec line %u: bad or repeated hdma line\n", line);
      fclose(in);
      return 1;
    }
    have = 1;
    for (k = 0; k < bands; k++) {
      table[len++] = (uint8_t)lines_per;
      table[len++] = (uint8_t)(base + k);
    }
    table[len++] = 0u;
  }
  fclose(in);
  if (!have) { fprintf(stderr, "gen-prism-tables: the spec has no hdma line\n"); return 1; }
  in = fopen(argv[2], "wb");
  if (in == NULL) return 2;
  if (fwrite(table, 1, len, in) != len) { fclose(in); return 2; }
  return fclose(in) == 0 ? 0 : 2;
}
