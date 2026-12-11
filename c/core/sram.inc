/* Battery SRAM file of the profile s0-ntsc-lorom-sram (plan 12-04; format id superfriendo-sram-v1). Included by sys.c after snap.inc, so
 * superfriendo_core_crc32c and the snap_get32 reader are visible. Loops only: no libc, no local arrays, no hosted state. Experimental,
 * no cross-version promise. CRC-32C detects accidental damage only: it is forgeable and is not identity, and the content CRC
 * is not a binding to a cartridge.
 *
 * Layout (all little endian), total 48 + N + 4 bytes with N the cartridge RAM size (2100 for 2 KiB, 32820 for 32 KiB):
 *   0  magic 58 4B 51 42        4  version 01            5  three zero bytes     8  u32 header_len = 48
 *   12 profile id, 24 bytes NUL padded ("s0-ntsc-lorom-sram", 18 bytes)           36 u32 sram_size
 *   40 u32 content CRC-32C of the loaded cartridge bytes                           44 u32 reserved zero
 *   48 N payload bytes                                                             48+N u32 CRC-32C of all earlier bytes
 * Import gate order: machine state, length, trailer CRC, magic, version, header, profile, size, content, reserved; every
 * field is validated against the buffer without assigning, then the payload is copied by loop (a refusal changes nothing). */

#define SRAM_HEADER_BYTES 48u
#define SRAM_TRAILER_BYTES 4u
#define SRAM_PROFILE_BYTES 24u

static const uint8_t k_sram_magic[4] = {0x58u, 0x4Bu, 0x51u, 0x42u};
static const uint8_t k_sram_profile[SRAM_PROFILE_BYTES] = {'s', '0', '-', 'n', 't', 's', 'c', '-', 'l', 'o', 'r', 'o',
                                                           'm', '-', 's', 'r', 'a', 'm', 0u, 0u, 0u, 0u, 0u, 0u};

/* 0 ready, 1 unsupported (disabled, not the battery profile, or no cartridge RAM), 2 not at power-on (time has been consumed).
 * Import is allowed only at state 0; superfriendo_advance always moves the clock by at least one unit, so clock 0 is "no advance". */
uint32_t superfriendo_core_snes_sram_gate(const superfriendo_core_snes *snes) {
  if (snes == (const superfriendo_core_snes *)0) return 1u;
  if (snes->state.snes_enabled == 0u) return 1u;
  if (snes->cart.sram_allowed == 0u) return 1u;
  if (snes->cart.sram_size == 0u) return 1u;
  if (snes->state.clock != 0u) return 2u;
  return 0u;
}

/* Total file size, or 0 when the machine has no battery RAM (state 1 of the gate). */
uint32_t superfriendo_core_snes_sram_export_size(const superfriendo_core_snes *snes) {
  if (snes == (const superfriendo_core_snes *)0) return 0u;
  if (snes->state.snes_enabled == 0u || snes->cart.sram_allowed == 0u || snes->cart.sram_size == 0u) return 0u;
  return SRAM_HEADER_BYTES + snes->cart.sram_size + SRAM_TRAILER_BYTES;
}

static uint32_t sram_put32(uint8_t *dst, uint32_t at, uint32_t value) {
  dst[at] = (uint8_t)(value & 0xFFu);
  dst[at + 1u] = (uint8_t)((value >> 8) & 0xFFu);
  dst[at + 2u] = (uint8_t)((value >> 16) & 0xFFu);
  dst[at + 3u] = (uint8_t)((value >> 24) & 0xFFu);
  return at + 4u;
}

/* Writes the file at any boundary and returns the bytes written, or 0 (no battery RAM, dst NULL, capacity too small). */
uint32_t superfriendo_core_snes_sram_export(const superfriendo_core_snes *snes, uint8_t *dst, uint32_t capacity) {
  uint32_t total = superfriendo_core_snes_sram_export_size(snes);
  uint32_t n;
  uint32_t i;
  uint32_t at;
  if (total == 0u || dst == (uint8_t *)0 || capacity < total) return 0u;
  n = snes->cart.sram_size;
  for (i = 0u; i < 4u; i++) dst[i] = k_sram_magic[i];
  dst[4] = 1u;
  dst[5] = 0u;
  dst[6] = 0u;
  dst[7] = 0u;
  at = sram_put32(dst, 8u, SRAM_HEADER_BYTES);
  for (i = 0u; i < SRAM_PROFILE_BYTES; i++) dst[at + i] = k_sram_profile[i];
  at = sram_put32(dst, 12u + SRAM_PROFILE_BYTES, n);
  at = sram_put32(dst, at, superfriendo_core_crc32c(snes->rom.bytes, snes->rom.byte_count));
  at = sram_put32(dst, at, 0u);
  for (i = 0u; i < n; i++) dst[SRAM_HEADER_BYTES + i] = snes->cart.sram[i];
  at = SRAM_HEADER_BYTES + n;
  (void)sram_put32(dst, at, superfriendo_core_crc32c(dst, at));
  return total;
}

/* NULL on success (and only then writes the cartridge RAM) or a static refusal id. The facade maps gate state 2 to BAD_STATE
 * before calling; here both unusable gate states answer sram.unsupported. */
const char *superfriendo_core_snes_sram_import(superfriendo_core_snes *snes, const uint8_t *bytes, uint32_t size) {
  uint32_t n;
  uint32_t i;
  if (superfriendo_core_snes_sram_gate(snes) != 0u) return "sram.unsupported";
  n = snes->cart.sram_size;
  if (bytes == (const uint8_t *)0) return "sram.length";
  if (size < 52u) return "sram.length";
  if (size != SRAM_HEADER_BYTES + n + SRAM_TRAILER_BYTES) return "sram.length";
  if (snap_get32(bytes, size - SRAM_TRAILER_BYTES) != superfriendo_core_crc32c(bytes, size - SRAM_TRAILER_BYTES)) return "sram.crc";
  for (i = 0u; i < 4u; i++) {
    if (bytes[i] != k_sram_magic[i]) return "sram.magic";
  }
  if (bytes[4] != 1u) return "sram.version";
  if (snap_get32(bytes, 8u) != SRAM_HEADER_BYTES) return "sram.header";
  for (i = 0u; i < SRAM_PROFILE_BYTES; i++) {
    if (bytes[12u + i] != k_sram_profile[i]) return "sram.profile";
  }
  if (snap_get32(bytes, 36u) != n) return "sram.size";
  if (snap_get32(bytes, 40u) != superfriendo_core_crc32c(snes->rom.bytes, snes->rom.byte_count)) return "sram.content";
  if (bytes[5] != 0u || bytes[6] != 0u || bytes[7] != 0u) return "sram.reserved";
  if (snap_get32(bytes, 44u) != 0u) return "sram.reserved";
  for (i = 0u; i < n; i++) snes->cart.sram[i] = bytes[SRAM_HEADER_BYTES + i]; /* cart-sram-commit */
  return (const char *)0;
}
