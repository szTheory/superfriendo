/*
 * tools/gen-scenario-tables.c - deterministic lookup-table generator for the "Frog Hop" scenario (06-05b).
 *
 * Provenance: original to this repository; input is only the `coin` lines of fixtures/scenario/assets.spec
 * (authored here). No third-party data. Replaces the level-table half of the python tmx module in the
 * G8 audit. Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: gen-scenario-tables SPEC OUTFILE
 * Writes OUTFILE: 64 bytes, byte COL = coin value (0 none, 1 silver, 2 gold) for tilemap column COL.
 * Ignores every other spec line (gen-scenario-art owns them). Exit 0 ok, 1 spec error, 2 I/O.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
  FILE *in;
  char buf[256];
  uint8_t table[64];
  unsigned a, b, line = 0;
  if (argc != 3) { fprintf(stderr, "usage: gen-scenario-tables SPEC OUTFILE\n"); return 2; }
  in = fopen(argv[1], "rb");
  if (in == NULL) { fprintf(stderr, "gen-scenario-tables: cannot read %s\n", argv[1]); return 2; }
  memset(table, 0, sizeof table);
  while (fgets(buf, sizeof buf, in) != NULL) {
    line++;
    if (strncmp(buf, "coin ", 5) != 0) continue;
    if (sscanf(buf, "coin %u %u", &a, &b) != 2 || a >= 64u || (b != 1u && b != 2u) || table[a] != 0u) {
      fprintf(stderr, "gen-scenario-tables: spec line %u: bad or repeated coin line\n", line);
      fclose(in);
      return 1;
    }
    table[a] = (uint8_t)b;
  }
  fclose(in);
  in = fopen(argv[2], "wb");
  if (in == NULL) return 2;
  if (fwrite(table, 1, sizeof table, in) != sizeof table) { fclose(in); return 2; }
  return fclose(in) == 0 ? 0 : 2;
}
