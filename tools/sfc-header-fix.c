/*
 * tools/sfc-header-fix.c - patch the checksum and complement of a power-of-two LoROM image in place (06-05c).
 *
 * Provenance: original to this repository, written from the documented header layout (complement at
 * $7FDC, checksum at $7FDE for a 32 KiB LoROM image, checksum = sum of all bytes modulo 65536 with the
 * complement field set to $FFFF and the checksum field to $0000, complement = checksum xor $FFFF).
 * Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage: sfc-header-fix FILE      (FILE is exactly 32768 bytes; anything else exits 1)
 * Prints `checksum=HHHH`. Deterministic; the same input gives the same output.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define SIZE 32768u
#define COMPLEMENT_AT 0x7FDCu

int main(int argc, char **argv) {
  static uint8_t rom[SIZE + 1u];
  FILE *f;
  size_t n, i;
  uint32_t sum = 0;
  uint16_t checksum;
  if (argc != 2) { fprintf(stderr, "usage: sfc-header-fix FILE\n"); return 2; }
  f = fopen(argv[1], "rb");
  if (f == NULL) { fprintf(stderr, "sfc-header-fix: cannot read %s\n", argv[1]); return 2; }
  n = fread(rom, 1, sizeof rom, f);
  fclose(f);
  if (n != SIZE) { fprintf(stderr, "sfc-header-fix: image is %zu bytes, need exactly %u\n", n, SIZE); return 1; }
  rom[COMPLEMENT_AT] = 0xFFu; rom[COMPLEMENT_AT + 1u] = 0xFFu;
  rom[COMPLEMENT_AT + 2u] = 0x00u; rom[COMPLEMENT_AT + 3u] = 0x00u;
  for (i = 0; i < SIZE; i++) sum += rom[i];
  checksum = (uint16_t)(sum & 0xFFFFu);
  rom[COMPLEMENT_AT] = (uint8_t)((checksum ^ 0xFFFFu) & 0xFFu);
  rom[COMPLEMENT_AT + 1u] = (uint8_t)((checksum ^ 0xFFFFu) >> 8);
  rom[COMPLEMENT_AT + 2u] = (uint8_t)(checksum & 0xFFu);
  rom[COMPLEMENT_AT + 3u] = (uint8_t)(checksum >> 8);
  f = fopen(argv[1], "wb");
  if (f == NULL) return 2;
  if (fwrite(rom, 1, SIZE, f) != SIZE) { fclose(f); return 2; }
  if (fclose(f) != 0) return 2;
  printf("checksum=%04x\n", checksum);
  return 0;
}
