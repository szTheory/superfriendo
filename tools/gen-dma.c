/*
 * gen-dma.c - original, deliberately narrow 65816 byte emitter for the DMA address-adjust guest
 * images (Phase 63, plan 63-01; DMAD-01..04, EVID-01..03). Usage: gen-dma SPEC OUTPUT_DIR
 *
 * Writes three build-only 32 KiB LoROM images into OUTPUT_DIR:
 *   diag-dma-fixed-vram.sfc  control 0x09 (mode 1, adjust 01 fixed): a fixed-source VRAM fill.
 *   diag-dma-fixed-oam.sfc   control 0x08 (mode 0, adjust 01 fixed): a fixed-source OAM fill.
 *   diag-dma-decrement.sfc   control 0x11 (mode 1, adjust 10 decrement): a descending-source fill.
 *
 * No assembler, no third-party byte, no commercial content. The spec reader is strict: an unknown,
 * duplicate, invalid or missing key is an error. Each image's $4300 control byte is emitted as the
 * first instruction's immediate operand, and the build fails unless the emitted byte equals the spec's
 * declared value at the spec's declared offset. This emitter is independent of tools/gen-s0.c and
 * tools/gen-size.c, which this plan does not edit (their ledger hashes must not move).
 *
 * The guest is a minimal emulation-mode program placed at file 0x0000 (the LoROM reset target: $00:8000
 * maps to file 0x0000). It programs channel 0's registers ($4300..$4306), the PPU address/data registers
 * the transfer writes, and $420B, then halts with STP. It never writes $7E:0200..$020F: the white-box
 * case owns that source block and writes it after power-on (power-on fills WRAM from the seed).
 *
 * Hand-derived outcomes (the case comments in tests/core/dma_cases.h carry the full derivation):
 *   fixed-vram: eight fixed reads of $7E0200 = 0x11 -> VRAM words $0000..$0003 = 0x1111; A1T stays $0200.
 *   fixed-oam:  eight fixed reads of $7E0200 = 0x11 -> OAM[0..7] = 0x11; A1T stays $0200.
 *   decrement:  A reads descend $0207..$0200 = 88 77 66 55 44 33 22 11 -> VRAM words
 *               $0100..$0103 = 0x7788,0x5566,0x3344,0x1122; A1T ends $01FF. The $FFFF-wrap decrement is
 *               not exercised (recorded not_tested).
 */
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_KEYS 32u
#define CODE_LIMIT 0x100u /* the guest is a handful of LDA/STA pairs and must stay well below the header */

/* The authored channel operands (CONTEXT "Fixture family and evidence"). The $4300 control byte is the
 * only per-image variable that the spec declares; every other operand is fixed and shared. */
#define BBAD_VRAM 0x18u
#define BBAD_OAM 0x04u
#define A1T_FIXED 0x0200u
#define A1T_DECREMENT 0x0207u
#define A_BANK 0x7Eu
#define COUNT 0x0008u
#define VMAIN_INCREMENT 0x80u
#define VRAM_ADDR_FIXED 0x0000u
#define VRAM_ADDR_DECREMENT 0x0100u

struct spec {
  uint32_t image_bytes, header_offset, reset_address, map_mode, cartridge_type, rom_size, sram_size, region;
  uint32_t fixed_vram_control_offset, fixed_vram_control_value;
  uint32_t fixed_oam_control_offset, fixed_oam_control_value;
  uint32_t decrement_control_offset, decrement_control_value;
};

struct key {
  char name[48];
  uint32_t *value;
  uint8_t seen;
};

struct emitter {
  uint8_t *image;
  uint32_t pc;
  uint32_t limit;
  int overflow;
};

static void fail(const char *message) { fprintf(stderr, "gen-dma: %s\n", message); }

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

static size_t g_key_count;

static void add_key(struct key *keys, const char *name, uint32_t *value) {
  snprintf(keys[g_key_count].name, sizeof keys[g_key_count].name, "%s", name);
  keys[g_key_count].value = value;
  keys[g_key_count].seen = 0u;
  g_key_count++;
}

static void register_keys(struct key *keys, struct spec *s) {
  g_key_count = 0u;
  add_key(keys, "image_bytes", &s->image_bytes);
  add_key(keys, "header_offset", &s->header_offset);
  add_key(keys, "reset_address", &s->reset_address);
  add_key(keys, "map_mode", &s->map_mode);
  add_key(keys, "cartridge_type", &s->cartridge_type);
  add_key(keys, "rom_size", &s->rom_size);
  add_key(keys, "sram_size", &s->sram_size);
  add_key(keys, "region", &s->region);
  add_key(keys, "fixed_vram_control_offset", &s->fixed_vram_control_offset);
  add_key(keys, "fixed_vram_control_value", &s->fixed_vram_control_value);
  add_key(keys, "fixed_oam_control_offset", &s->fixed_oam_control_offset);
  add_key(keys, "fixed_oam_control_value", &s->fixed_oam_control_value);
  add_key(keys, "decrement_control_offset", &s->decrement_control_offset);
  add_key(keys, "decrement_control_value", &s->decrement_control_value);
}

static int read_spec(const char *path, struct spec *spec) {
  FILE *file = fopen(path, "r");
  struct key keys[MAX_KEYS];
  char line[512];
  size_t line_number = 0u;
  size_t i;
  if (file == NULL) {
    fail("cannot open DMA spec");
    return 0;
  }
  memset(spec, 0, sizeof *spec);
  register_keys(keys, spec);
  while (fgets(line, sizeof line, file) != NULL) {
    char *text;
    char *equals;
    uint32_t value;
    line_number++;
    text = trim(line);
    if (*text == '\0' || *text == '#' || *text == '[') continue;
    equals = strchr(text, '=');
    if (equals == NULL) {
      fprintf(stderr, "gen-dma: malformed spec line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *equals = '\0';
    text = trim(text);
    equals = trim(equals + 1);
    for (i = 0u; i < g_key_count; i++)
      if (strcmp(text, keys[i].name) == 0) break;
    if (i == g_key_count) {
      fprintf(stderr, "gen-dma: unknown spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (keys[i].seen != 0u) {
      fprintf(stderr, "gen-dma: duplicate spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (!parse_number(equals, &value)) {
      fprintf(stderr, "gen-dma: invalid spec value on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *keys[i].value = value;
    keys[i].seen = 1u;
  }
  if (ferror(file) || fclose(file) != 0) {
    fail("error reading DMA spec");
    return 0;
  }
  for (i = 0u; i < g_key_count; i++) {
    if (keys[i].seen == 0u) {
      fprintf(stderr, "gen-dma: missing spec key %s\n", keys[i].name);
      return 0;
    }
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
  REJECT(s->image_bytes != 32768u, "image size must be 32 KiB");
  REJECT(s->header_offset != 0x7FC0u, "header offset must be the LoROM header");
  REJECT(s->reset_address != 0x8000u, "reset address must target the guest entry at $00:8000");
  REJECT(s->map_mode != 0x20u || s->cartridge_type != 0u || s->rom_size != 5u || s->sram_size != 0u || s->region != 1u,
         "header fields must be the authored LoROM profile (mode 0x20, cart 0, size 5, sram 0, region 1)");
  REJECT(s->fixed_vram_control_offset >= CODE_LIMIT || s->fixed_oam_control_offset >= CODE_LIMIT ||
             s->decrement_control_offset >= CODE_LIMIT,
         "declared control offset is outside the guest code region");
  REJECT(s->fixed_vram_control_offset == 0u || s->fixed_oam_control_offset == 0u || s->decrement_control_offset == 0u,
         "declared control offset must point at the immediate operand, not the opcode");
  REJECT(s->fixed_vram_control_value > 0xFFu || s->fixed_oam_control_value > 0xFFu || s->decrement_control_value > 0xFFu,
         "control values must fit one byte");
  /* The authored controls: mode 1 / adjust 01 (fixed), mode 0 / adjust 01 (fixed OAM), mode 1 / adjust 10 (decrement). */
  REJECT((s->fixed_vram_control_value & 0x0Fu) != 0x09u, "fixed-vram control must be 0x09 (mode 1, adjust 01)");
  REJECT((s->fixed_oam_control_value & 0x0Fu) != 0x08u, "fixed-oam control must be 0x08 (mode 0, adjust 01)");
  REJECT((s->decrement_control_value & 0x1Fu) != 0x11u, "decrement control must be 0x11 (mode 1, adjust 10)");
  return 1;
}

/* ---- byte emitter ---- */

static void emit8(struct emitter *e, uint32_t b) {
  if (e->pc >= e->limit) {
    e->overflow = 1;
    return;
  }
  e->image[e->pc++] = (uint8_t)b;
}

/* LDA #imm (8-bit, emulation mode); STA abs. Five bytes. */
static void emit_lda_sta(struct emitter *e, uint32_t address, uint32_t value) {
  emit8(e, 0xA9u);
  emit8(e, value & 0xFFu);
  emit8(e, 0x8Du);
  emit8(e, address & 0xFFu);
  emit8(e, (address >> 8) & 0xFFu);
}

static int emit_channel(struct emitter *e, uint32_t control, uint32_t bbad, uint32_t a1t) {
  /* $4300 control is written first so its immediate operand is the declared control offset (file 0x0001). */
  emit_lda_sta(e, 0x4300u, control);
  emit_lda_sta(e, 0x4301u, bbad);
  emit_lda_sta(e, 0x4302u, a1t & 0xFFu);
  emit_lda_sta(e, 0x4303u, (a1t >> 8) & 0xFFu);
  emit_lda_sta(e, 0x4304u, A_BANK);
  emit_lda_sta(e, 0x4305u, COUNT & 0xFFu);
  emit_lda_sta(e, 0x4306u, (COUNT >> 8) & 0xFFu);
  return e->overflow ? 0 : 1;
}

/* diag-dma-fixed-vram: control 0x09, mode 1 to $2118/$2119, fixed source $7E:0200, VRAM word $0000. */
static int emit_fixed_vram_guest(struct emitter *e, const struct spec *s) {
  e->pc = 0u;
  e->limit = CODE_LIMIT;
  if (!emit_channel(e, s->fixed_vram_control_value, BBAD_VRAM, A1T_FIXED)) return 0;
  emit_lda_sta(e, 0x2115u, VMAIN_INCREMENT);
  emit_lda_sta(e, 0x2116u, VRAM_ADDR_FIXED & 0xFFu);
  emit_lda_sta(e, 0x2117u, (VRAM_ADDR_FIXED >> 8) & 0xFFu);
  emit_lda_sta(e, 0x420Bu, 0x01u);
  emit8(e, 0xDBu); /* STP */
  return e->overflow ? 0 : 1;
}

/* diag-dma-fixed-oam: control 0x08, mode 0 to $2104, fixed source $7E:0200, OAM address $0000. */
static int emit_fixed_oam_guest(struct emitter *e, const struct spec *s) {
  e->pc = 0u;
  e->limit = CODE_LIMIT;
  if (!emit_channel(e, s->fixed_oam_control_value, BBAD_OAM, A1T_FIXED)) return 0;
  emit_lda_sta(e, 0x2100u, 0x80u); /* forced blank while the guest uploads */
  emit_lda_sta(e, 0x2102u, 0x00u); /* OAM address low */
  emit_lda_sta(e, 0x2103u, 0x00u); /* OAM address high */
  emit_lda_sta(e, 0x420Bu, 0x01u);
  emit8(e, 0xDBu); /* STP */
  return e->overflow ? 0 : 1;
}

/* diag-dma-decrement: control 0x11, mode 1 to $2118/$2119, source $7E:0207 descending, VRAM word $0100. */
static int emit_decrement_guest(struct emitter *e, const struct spec *s) {
  e->pc = 0u;
  e->limit = CODE_LIMIT;
  if (!emit_channel(e, s->decrement_control_value, BBAD_VRAM, A1T_DECREMENT)) return 0;
  emit_lda_sta(e, 0x2115u, VMAIN_INCREMENT);
  emit_lda_sta(e, 0x2116u, VRAM_ADDR_DECREMENT & 0xFFu);
  emit_lda_sta(e, 0x2117u, (VRAM_ADDR_DECREMENT >> 8) & 0xFFu);
  emit_lda_sta(e, 0x420Bu, 0x01u);
  emit8(e, 0xDBu); /* STP */
  return e->overflow ? 0 : 1;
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

/* which: 0 fixed-vram, 1 fixed-oam, 2 decrement. Verifies the declared control byte lands where the
 * spec says. */
static int make_image(uint8_t *image, const struct spec *s, uint32_t which) {
  static const char title[] = "SF DMA DIAG";
  struct emitter e;
  uint32_t control_offset;
  uint32_t control_value;
  uint32_t i;
  int emitted;
  memset(image, 0, s->image_bytes);
  memset(&e, 0, sizeof e);
  e.image = image;
  if (which == 0u) {
    emitted = emit_fixed_vram_guest(&e, s);
    control_offset = s->fixed_vram_control_offset;
    control_value = s->fixed_vram_control_value;
  } else if (which == 1u) {
    emitted = emit_fixed_oam_guest(&e, s);
    control_offset = s->fixed_oam_control_offset;
    control_value = s->fixed_oam_control_value;
  } else {
    emitted = emit_decrement_guest(&e, s);
    control_offset = s->decrement_control_offset;
    control_value = s->decrement_control_value;
  }
  if (!emitted) {
    fail("guest code exceeds its region");
    return 0;
  }
  if (image[control_offset] != (uint8_t)control_value) {
    fprintf(stderr, "gen-dma: declared control offset 0x%04x does not hold its value 0x%02x\n",
            (unsigned)control_offset, (unsigned)control_value);
    return 0;
  }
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
  uint8_t *fixed_vram = NULL;
  uint8_t *fixed_oam = NULL;
  uint8_t *decrement = NULL;
  int ok = 0;
  if (!read_spec(spec_path, &s) || !spec_is_supported(&s)) return 0;
  fixed_vram = (uint8_t *)malloc(s.image_bytes);
  fixed_oam = (uint8_t *)malloc(s.image_bytes);
  decrement = (uint8_t *)malloc(s.image_bytes);
  if (fixed_vram == NULL || fixed_oam == NULL || decrement == NULL) {
    fail("allocation failed");
    goto done;
  }
  if (!make_image(fixed_vram, &s, 0u) || !make_image(fixed_oam, &s, 1u) || !make_image(decrement, &s, 2u)) goto done;
  if (!write_named(directory, "diag-dma-fixed-vram.sfc", fixed_vram, s.image_bytes) ||
      !write_named(directory, "diag-dma-fixed-oam.sfc", fixed_oam, s.image_bytes) ||
      !write_named(directory, "diag-dma-decrement.sfc", decrement, s.image_bytes)) {
    fail("cannot write one or more generated images");
    goto done;
  }
  ok = 1;
done:
  free(fixed_vram);
  free(fixed_oam);
  free(decrement);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: gen-dma SPEC OUTPUT_DIR\n");
    return 2;
  }
  return generate(argv[1], argv[2]) ? 0 : 1;
}
