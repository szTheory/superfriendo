/*
 * gen-apumix.c - original, deliberately narrow C17 emitter for the apu-mix guest images
 * (Phase 74, plan 74-01; AUD-02). Usage: gen-apumix SPEC OUTPUT_DIR
 *
 * Writes three build-only 32 KiB LoROM images into OUTPUT_DIR:
 *   apumix-dense.sfc   eight keyed voices; the per-add 16-bit sum reaches 116,932 and saturates
 *   apumix-sparse.sfc  the same guest and program with KON restricted to voices 4 and 6 (sum 16,128)
 *   apumix-muted.sfc   KON $FF with MVOL L/R 0: every voice runs and the master stage mutes
 *
 * No assembler, no third-party byte, no commercial content. The spec reader is strict: an unknown,
 * duplicate, invalid or missing key is an error. The emitter is a pure function of the spec: it decodes
 * the authored guest and blob templates, patches the guest length operands, applies the declared
 * one/two-byte variants, lays out the header and checksum pair, and rejects a spec whose authored blob
 * disagrees with its declared dense values, whose BRR data nibbles are not a repeated value in 1..7, or
 * whose blocks or blob overlap the program or the header. This emitter is independent of the S0, size,
 * DMA and first-frame generators, which this plan does not edit (their ledger hashes must not move).
 *
 * Hand-derived outcomes (the spec preamble and checks/apumix-source.sh carry the full derivation):
 *   range-12 nibble n decodes to n*2048; GAIN $7F gives envelope 2032; the f=0 weights give
 *   out = 4064n and a contribution of floor(4064n*127/128). Dense 7,6,5,4,3,2,1,1 sums to 116,932
 *   and clamps at 32,767 (MVOL 127/128 -> 32,511); sparse 3,1 sums to 16,128 (-> 16,002); muted is 0.
 */
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VOICES 8u
#define PROGRAM_OFFSET 0x70u /* blob offset of the SPC700 program: after the directory, blocks and pad */
#define MAX_GUEST 4096u
#define MAX_BLOB 4096u
#define EXEC_OFFSET_COUNT 2u

struct spec {
  uint32_t image_bytes, header_offset, reset_address, map_mode, cartridge_type, rom_size, sram_size, region;
  uint8_t guest[MAX_GUEST];
  uint32_t guest_len;
  uint8_t blob[MAX_BLOB];
  uint32_t blob_len;
  uint32_t blob_bytes, blob_file_offset;
  uint32_t guest_cpx_immediate_offset;
  uint32_t guest_execute_immediate_offsets[EXEC_OFFSET_COUNT];
  uint32_t brr_block_offset, brr_data_offset, brr_block_bytes;
  uint32_t kon_offset, mvol_l_offset, mvol_r_offset;
  uint32_t dense_kon, sparse_kon, muted_kon, dense_mvol, muted_mvol;
};

enum spec_key {
  KEY_IMAGE_BYTES = 0,
  KEY_HEADER_OFFSET,
  KEY_RESET_ADDRESS,
  KEY_MAP_MODE,
  KEY_CARTRIDGE_TYPE,
  KEY_ROM_SIZE,
  KEY_SRAM_SIZE,
  KEY_REGION,
  KEY_GUEST_HEX,
  KEY_BLOB_HEX,
  KEY_BLOB_BYTES,
  KEY_BLOB_FILE_OFFSET,
  KEY_GUEST_CPX_OFFSET,
  KEY_GUEST_EXEC_OFFSETS,
  KEY_BRR_BLOCK_OFFSET,
  KEY_BRR_DATA_OFFSET,
  KEY_BRR_BLOCK_BYTES,
  KEY_KON_OFFSET,
  KEY_MVOL_L_OFFSET,
  KEY_MVOL_R_OFFSET,
  KEY_DENSE_KON,
  KEY_SPARSE_KON,
  KEY_MUTED_KON,
  KEY_DENSE_MVOL,
  KEY_MUTED_MVOL,
  KEY_COUNT
};

static const char *const k_key_names[KEY_COUNT] = {
  "image_bytes", "header_offset", "reset_address", "map_mode", "cartridge_type", "rom_size", "sram_size",
  "region", "apu_guest_hex", "apu_blob_hex", "blob_bytes", "blob_file_offset", "guest_cpx_immediate_offset",
  "guest_execute_immediate_offsets", "brr_block_offset", "brr_data_offset", "brr_block_bytes", "kon_offset",
  "mvol_l_offset", "mvol_r_offset", "dense_kon", "sparse_kon", "muted_kon", "dense_mvol", "muted_mvol"
};

static void fail(const char *message) { fprintf(stderr, "gen-apumix: %s\n", message); }

static char *trim(char *text) {
  char *end;
  while (isspace((unsigned char)*text)) text++;
  end = text + strlen(text);
  while (end > text && isspace((unsigned char)end[-1])) end--;
  *end = '\0';
  return text;
}

static int parse_number(const char *text, uint32_t *out) {
  char *end = NULL;
  unsigned long value;
  if (*text == '\0' || *text == '-') return 0;
  errno = 0;
  value = strtoul(text, &end, 0);
  if (errno != 0 || end == text || *trim(end) != '\0' || value > UINT32_MAX) return 0;
  *out = (uint32_t)value;
  return 1;
}

static int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

/* Parse an even-length hex string into dst (capacity bytes). Returns 1 and the decoded length. */
static int parse_hex(const char *text, uint8_t *dst, uint32_t capacity, uint32_t *len_out) {
  size_t n = strlen(text);
  size_t i;
  if (n == 0u || (n & 1u) != 0u || n / 2u > capacity) return 0;
  for (i = 0u; i < n; i += 2u) {
    int hi = hex_digit(text[i]);
    int lo = hex_digit(text[i + 1u]);
    if (hi < 0 || lo < 0) return 0;
    dst[i / 2u] = (uint8_t)((hi << 4) | lo);
  }
  *len_out = (uint32_t)(n / 2u);
  return 1;
}

static int parse_offset_pair(const char *text, uint32_t out[EXEC_OFFSET_COUNT]) {
  const char *cursor = text;
  uint32_t i;
  for (i = 0u; i < EXEC_OFFSET_COUNT; i++) {
    char *end = NULL;
    unsigned long value;
    errno = 0;
    value = strtoul(cursor, &end, 0);
    if (errno != 0 || end == cursor || value > UINT32_MAX) return 0;
    out[i] = (uint32_t)value;
    cursor = end;
    if (i + 1u < EXEC_OFFSET_COUNT) {
      if (*cursor != ',') return 0;
      cursor++;
    }
  }
  while (isspace((unsigned char)*cursor)) cursor++;
  return *cursor == '\0';
}

static int read_spec(const char *path, struct spec *spec) {
  FILE *file = fopen(path, "r");
  char line[4096];
  uint8_t seen[KEY_COUNT];
  size_t seen_count = 0u;
  size_t line_number = 0u;
  size_t i;
  if (file == NULL) {
    fail("cannot open apu-mix spec");
    return 0;
  }
  memset(spec, 0, sizeof *spec);
  memset(seen, 0, sizeof seen);
  while (fgets(line, sizeof line, file) != NULL) {
    char *text;
    char *equals;
    line_number++;
    text = trim(line);
    if (*text == '\0' || *text == '#' || *text == '[') continue;
    equals = strchr(text, '=');
    if (equals == NULL) {
      fprintf(stderr, "gen-apumix: malformed spec line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *equals = '\0';
    text = trim(text);
    equals = trim(equals + 1);
    for (i = 0u; i < KEY_COUNT; i++)
      if (strcmp(text, k_key_names[i]) == 0) break;
    if (i == KEY_COUNT) {
      fprintf(stderr, "gen-apumix: unknown spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (seen[i] != 0u) {
      fprintf(stderr, "gen-apumix: duplicate spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    switch ((enum spec_key)i) {
      case KEY_IMAGE_BYTES: if (!parse_number(equals, &spec->image_bytes)) goto invalid; break;
      case KEY_HEADER_OFFSET: if (!parse_number(equals, &spec->header_offset)) goto invalid; break;
      case KEY_RESET_ADDRESS: if (!parse_number(equals, &spec->reset_address)) goto invalid; break;
      case KEY_MAP_MODE: if (!parse_number(equals, &spec->map_mode)) goto invalid; break;
      case KEY_CARTRIDGE_TYPE: if (!parse_number(equals, &spec->cartridge_type)) goto invalid; break;
      case KEY_ROM_SIZE: if (!parse_number(equals, &spec->rom_size)) goto invalid; break;
      case KEY_SRAM_SIZE: if (!parse_number(equals, &spec->sram_size)) goto invalid; break;
      case KEY_REGION: if (!parse_number(equals, &spec->region)) goto invalid; break;
      case KEY_GUEST_HEX: if (!parse_hex(equals, spec->guest, MAX_GUEST, &spec->guest_len)) goto invalid; break;
      case KEY_BLOB_HEX: if (!parse_hex(equals, spec->blob, MAX_BLOB, &spec->blob_len)) goto invalid; break;
      case KEY_BLOB_BYTES: if (!parse_number(equals, &spec->blob_bytes)) goto invalid; break;
      case KEY_BLOB_FILE_OFFSET: if (!parse_number(equals, &spec->blob_file_offset)) goto invalid; break;
      case KEY_GUEST_CPX_OFFSET: if (!parse_number(equals, &spec->guest_cpx_immediate_offset)) goto invalid; break;
      case KEY_GUEST_EXEC_OFFSETS:
        if (!parse_offset_pair(equals, spec->guest_execute_immediate_offsets)) goto invalid;
        break;
      case KEY_BRR_BLOCK_OFFSET: if (!parse_number(equals, &spec->brr_block_offset)) goto invalid; break;
      case KEY_BRR_DATA_OFFSET: if (!parse_number(equals, &spec->brr_data_offset)) goto invalid; break;
      case KEY_BRR_BLOCK_BYTES: if (!parse_number(equals, &spec->brr_block_bytes)) goto invalid; break;
      case KEY_KON_OFFSET: if (!parse_number(equals, &spec->kon_offset)) goto invalid; break;
      case KEY_MVOL_L_OFFSET: if (!parse_number(equals, &spec->mvol_l_offset)) goto invalid; break;
      case KEY_MVOL_R_OFFSET: if (!parse_number(equals, &spec->mvol_r_offset)) goto invalid; break;
      case KEY_DENSE_KON: if (!parse_number(equals, &spec->dense_kon)) goto invalid; break;
      case KEY_SPARSE_KON: if (!parse_number(equals, &spec->sparse_kon)) goto invalid; break;
      case KEY_MUTED_KON: if (!parse_number(equals, &spec->muted_kon)) goto invalid; break;
      case KEY_DENSE_MVOL: if (!parse_number(equals, &spec->dense_mvol)) goto invalid; break;
      case KEY_MUTED_MVOL: if (!parse_number(equals, &spec->muted_mvol)) goto invalid; break;
      case KEY_COUNT: goto invalid;
    }
    seen[i] = 1u;
    seen_count++;
    continue;
  invalid:
    fprintf(stderr, "gen-apumix: invalid value for %s on line %lu\n", k_key_names[i], (unsigned long)line_number);
    fclose(file);
    return 0;
  }
  if (ferror(file) || fclose(file) != 0) {
    fail("error reading apu-mix spec");
    return 0;
  }
  if (seen_count != KEY_COUNT) {
    fail("apu-mix spec is missing a required key");
    return 0;
  }
  return 1;
}

#define REJECT(condition, message) \
  do {                             \
    if (condition) {               \
      fail(message);               \
      return 0;                    \
    }                              \
  } while (0)

static int spec_is_supported(const struct spec *s) {
  uint32_t v, j;
  REJECT(s->image_bytes != 32768u, "image size must be 32 KiB");
  REJECT(s->header_offset != 0x7FC0u, "header offset must be the LoROM header");
  REJECT(s->reset_address != 0x8000u, "reset address must target the guest entry at $00:8000");
  REJECT(s->map_mode != 0x20u || s->cartridge_type != 0u || s->rom_size != 5u || s->sram_size != 0u || s->region != 1u,
         "header fields must be the authored LoROM profile (mode 0x20, cart 0, size 5, sram 0, region 1)");
  REJECT(s->guest_len == 0u || s->blob_len == 0u, "guest and blob must both be nonempty");
  REJECT(s->blob_bytes != s->blob_len, "decoded blob length differs from blob_bytes");
  REJECT(s->blob_bytes >= 65536u, "blob length must fit the patched 16-bit index operand");
  REJECT(s->blob_file_offset < s->guest_len, "blob overlaps the guest");
  REJECT(s->blob_file_offset + s->blob_len > s->header_offset, "blob overlaps the cartridge header");
  REJECT(s->guest_cpx_immediate_offset + 1u >= s->guest_len, "CPX patch offset lies outside the guest");
  REJECT(s->guest_execute_immediate_offsets[0] >= s->guest_len ||
             s->guest_execute_immediate_offsets[1] >= s->guest_len,
         "execute patch offset lies outside the guest");
  REJECT(s->brr_block_bytes != 9u, "BRR block must be 9 bytes");
  REJECT(s->brr_data_offset != s->brr_block_offset + 1u, "BRR data must follow the block header");
  REJECT(s->brr_block_offset + VOICES * s->brr_block_bytes > PROGRAM_OFFSET, "BRR blocks overlap the program");
  REJECT(s->brr_block_offset + VOICES * s->brr_block_bytes > s->blob_len, "BRR blocks exceed the blob");
  REJECT(s->kon_offset >= s->blob_len || s->mvol_l_offset >= s->blob_len || s->mvol_r_offset >= s->blob_len,
         "declared variant offset lies outside the blob");
  REJECT(s->dense_kon > 0xFFu || s->sparse_kon > 0xFFu || s->muted_kon > 0xFFu || s->dense_mvol > 0xFFu ||
             s->muted_mvol > 0xFFu,
         "variant values must fit one byte");
  REJECT(s->blob[s->kon_offset] != (uint8_t)s->dense_kon, "authored blob KON differs from dense_kon");
  REJECT(s->blob[s->mvol_l_offset] != (uint8_t)s->dense_mvol ||
             s->blob[s->mvol_r_offset] != (uint8_t)s->dense_mvol,
         "authored blob MVOL differs from dense_mvol");
  /* Range 12 decodes 8 as negative and 0 as silence; every authored data byte must repeat a 1..7 nibble. */
  for (v = 0u; v < VOICES; v++) {
    for (j = 0u; j < s->brr_block_bytes - 1u; j++) {
      uint8_t byte = s->blob[s->brr_data_offset + v * s->brr_block_bytes + j];
      uint32_t hi = (uint32_t)(byte >> 4);
      uint32_t lo = (uint32_t)(byte & 0x0Fu);
      REJECT(hi != lo || hi < 1u || hi > 7u, "BRR data byte must repeat a nibble in 1..7");
    }
  }
  return 1;
}

static void write_u16le(uint8_t *image, uint32_t off, uint32_t v) {
  image[off] = (uint8_t)(v & 0xFFu);
  image[off + 1u] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put_checksum_pair(uint8_t *image, const struct spec *s) {
  uint32_t sum = 0u;
  uint32_t checksum;
  uint32_t i;
  write_u16le(image, s->header_offset + 0x1Cu, 0xFFFFu);
  write_u16le(image, s->header_offset + 0x1Eu, 0x0000u);
  for (i = 0u; i < s->image_bytes; i++) sum += image[i];
  checksum = sum & 0xFFFFu;
  write_u16le(image, s->header_offset + 0x1Cu, checksum ^ 0xFFFFu);
  write_u16le(image, s->header_offset + 0x1Eu, checksum);
}

/* which: 0 dense, 1 sparse, 2 muted. The authored guest and blob are the template; only the declared
 * length operands and the one/two-byte variants differ. */
static int make_image(uint8_t *image, const struct spec *s, uint32_t which) {
  static const char title[] = "SF APU MIX";
  uint8_t guest[MAX_GUEST];
  uint8_t blob[MAX_BLOB];
  uint32_t exec_echo = (s->blob_bytes + 1u) & 0xFFu;
  uint32_t i;
  memcpy(guest, s->guest, s->guest_len);
  memcpy(blob, s->blob, s->blob_len);
  guest[s->guest_cpx_immediate_offset] = (uint8_t)(s->blob_bytes & 0xFFu);
  guest[s->guest_cpx_immediate_offset + 1u] = (uint8_t)((s->blob_bytes >> 8) & 0xFFu);
  guest[s->guest_execute_immediate_offsets[0]] = (uint8_t)exec_echo;
  guest[s->guest_execute_immediate_offsets[1]] = (uint8_t)exec_echo;
  if (which == 1u) {
    blob[s->kon_offset] = (uint8_t)s->sparse_kon;
  } else if (which == 2u) {
    blob[s->kon_offset] = (uint8_t)s->muted_kon;
    blob[s->mvol_l_offset] = (uint8_t)s->muted_mvol;
    blob[s->mvol_r_offset] = (uint8_t)s->muted_mvol;
  }
  memset(image, 0, s->image_bytes);
  memcpy(image, guest, s->guest_len);
  memcpy(image + s->blob_file_offset, blob, s->blob_len);
  memset(image + s->header_offset, ' ', 21u);
  memcpy(image + s->header_offset, title, sizeof title - 1u);
  image[s->header_offset + 0x15u] = (uint8_t)s->map_mode;
  image[s->header_offset + 0x16u] = (uint8_t)s->cartridge_type;
  image[s->header_offset + 0x17u] = (uint8_t)s->rom_size;
  image[s->header_offset + 0x18u] = (uint8_t)s->sram_size;
  image[s->header_offset + 0x19u] = (uint8_t)s->region;
  image[s->header_offset + 0x1Au] = 0u;
  image[s->header_offset + 0x1Bu] = 0u;
  /* Every vector word targets the guest entry; interrupts stay disabled so only reset runs. */
  for (i = s->header_offset + 0x20u; i < s->header_offset + 0x40u; i += 2u) write_u16le(image, i, s->reset_address);
  write_u16le(image, s->header_offset + 0x3Cu, s->reset_address);
  put_checksum_pair(image, s);
  return 1;
}

static int write_named(const char *directory, const char *name, const uint8_t *data, size_t size) {
  char path[1024];
  FILE *f;
  int n = snprintf(path, sizeof path, "%s/%s", directory, name);
  if (n < 0 || (size_t)n >= sizeof path) return 0;
  f = fopen(path, "wb");
  if (f == NULL) return 0;
  if (fwrite(data, 1u, size, f) != size) {
    fclose(f);
    return 0;
  }
  return fclose(f) == 0;
}

static int generate(const char *spec_path, const char *directory) {
  struct spec s;
  uint8_t *dense = NULL;
  uint8_t *sparse = NULL;
  uint8_t *muted = NULL;
  int ok = 0;
  if (!read_spec(spec_path, &s) || !spec_is_supported(&s)) return 0;
  dense = (uint8_t *)malloc(s.image_bytes);
  sparse = (uint8_t *)malloc(s.image_bytes);
  muted = (uint8_t *)malloc(s.image_bytes);
  if (dense == NULL || sparse == NULL || muted == NULL) {
    fail("allocation failed");
    goto done;
  }
  if (!make_image(dense, &s, 0u) || !make_image(sparse, &s, 1u) || !make_image(muted, &s, 2u)) goto done;
  if (!write_named(directory, "apumix-dense.sfc", dense, s.image_bytes) ||
      !write_named(directory, "apumix-sparse.sfc", sparse, s.image_bytes) ||
      !write_named(directory, "apumix-muted.sfc", muted, s.image_bytes)) {
    fail("cannot write one or more generated images");
    goto done;
  }
  ok = 1;
done:
  free(dense);
  free(sparse);
  free(muted);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: gen-apumix SPEC OUTPUT_DIR\n");
    return 2;
  }
  return generate(argv[1], argv[2]) ? 0 : 1;
}
