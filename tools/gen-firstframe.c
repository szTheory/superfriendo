/*
 * gen-firstframe.c - original, deliberately narrow 65816 byte emitter for the first-frame guest
 * images (Phase 70, plans 70-01 and 70-02; FIXT-01..03). Usage: gen-firstframe SPEC OUTPUT_DIR
 *
 * Writes the build-only 32 KiB LoROM images firstframe-nmi.sfc, firstframe-wai.sfc,
 * firstframe-nmi-bright0.sfc, firstframe-nmi-never.sfc, firstframe-nmi-stp.sfc and
 * firstframe-wai-control.sfc into OUTPUT_DIR. The six share one prologue and NMI handler and differ
 * only in three authored parameters: the `$4200` NMI-enable immediate at file 0x0076, the main-loop
 * opcode at file 0x007A (spin 0x80, WAI 0xCB, STP 0xDB) and the handler clear-value immediate at
 * file 0x010E. The header, title and vectors are identical across the family, so a guest-region
 * comparison sees only the authored deltas.
 *
 * No assembler, no third-party byte, no commercial content. The spec reader is strict: an unknown,
 * duplicate, invalid or missing key is an error. The build fails unless each image's emitted byte at
 * its declared witness offset equals the spec's declared value. This emitter is independent of
 * tools/gen-s0.c, tools/gen-size.c and tools/gen-dma.c, which this plan does not edit (their ledger
 * hashes must not move).
 *
 * The guest is a minimal emulation-mode program placed at file 0x0000 (the LoROM reset target:
 * $00:8000 maps to file 0x0000) with its NMI handler at file 0x0100 ($00:8100). The prologue sets
 * forced blank ($2100=0x8F), clears the sub screen ($212D=0), writes the black backdrop
 * (CGRAM[0]=0x0000) and the red CGRAM[1]=0x001F, fills BG1 tile 0 with colour 1, sets BG1's map entry
 * 0 to tile 0, selects Mode 1 / BG1SC map base 1 / BG12NBA char base 0, enables BG1 on the main screen
 * ($212C=1), enables NMI ($4200=0x80) and spins (BRA self). The handler reads $4210 to clear the edge,
 * increments $00:0300, and on count 2 writes $2100=0x0F and sets $00:0301.
 *
 * The visibility basis (Phase 70 CONTEXT, corrected 2026-12-20): with no layer enabled, a red
 * CGRAM[0] would make every pixel equal the frame-boundary backdrop and the locked v1.16 definition
 * would declare the frame not visible. The backdrop is black and the red sits in CGRAM[1] under an
 * enabled BG1, so the third completed frame is a solid non-backdrop red screen.
 *
 * Hand-derived outcomes (the case comments in tests/core/firstframe_cases.h carry the full derivation):
 *   phase0 = 258567; frame boundaries 98,801 / 456,169 / 813,537; NMI #1 46,969, NMI #2 404,337,
 *   NMI #3 761,705. Frames 1 and 2 are black; frame 3 is red 0x001F at (0,0); counts 1/2/3; flags
 *   0/1/1; INIDISP 0x8F/0x0F/0x0F. The first visible frame is the third completed frame (1-based).
 */
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_KEYS 32u
#define CODE_LIMIT 0x100u   /* the prologue is a handful of LDA/STA pairs and must stay below the header */
#define HANDLER_BASE 0x100u /* the NMI handler at file 0x0100 ($00:8100) */
#define HANDLER_LIMIT 0x200u

/* The named offsets pin the authored byte layout. All six witness pairs are spec-declared and
 * verified against the spec; the layout offsets are internal invariants the emitter checks too. */
#define WITNESS_NMI_ENABLE_IMM 0x0076u  /* immediate operand of `LDA #$80` / `STA $4200` */
#define WITNESS_MAIN_LOOP_OPCODE 0x007Au /* the BRA self opcode 0x80 that ends the prologue */
#define WITNESS_CLEAR_VALUE_IMM 0x010Eu  /* immediate operand of `LDA #$0F` in the handler */

struct spec {
  uint32_t image_bytes, header_offset, reset_address, map_mode, cartridge_type, rom_size, sram_size, region;
  uint32_t nmi_witness_offset, nmi_witness_value;
  uint32_t wai_witness_offset, wai_witness_value;
  uint32_t bright0_witness_offset, bright0_witness_value;
  uint32_t never_witness_offset, never_witness_value;
  uint32_t stp_witness_offset, stp_witness_value;
  uint32_t wai_control_witness_offset, wai_control_witness_value;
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

static void fail(const char *message) { fprintf(stderr, "gen-firstframe: %s\n", message); }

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
  add_key(keys, "nmi_witness_offset", &s->nmi_witness_offset);
  add_key(keys, "nmi_witness_value", &s->nmi_witness_value);
  add_key(keys, "wai_witness_offset", &s->wai_witness_offset);
  add_key(keys, "wai_witness_value", &s->wai_witness_value);
  add_key(keys, "bright0_witness_offset", &s->bright0_witness_offset);
  add_key(keys, "bright0_witness_value", &s->bright0_witness_value);
  add_key(keys, "never_witness_offset", &s->never_witness_offset);
  add_key(keys, "never_witness_value", &s->never_witness_value);
  add_key(keys, "stp_witness_offset", &s->stp_witness_offset);
  add_key(keys, "stp_witness_value", &s->stp_witness_value);
  add_key(keys, "wai_control_witness_offset", &s->wai_control_witness_offset);
  add_key(keys, "wai_control_witness_value", &s->wai_control_witness_value);
}

static int read_spec(const char *path, struct spec *spec) {
  FILE *file = fopen(path, "r");
  struct key keys[MAX_KEYS];
  char line[512];
  size_t line_number = 0u;
  size_t i;
  if (file == NULL) {
    fail("cannot open first-frame spec");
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
      fprintf(stderr, "gen-firstframe: malformed spec line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *equals = '\0';
    text = trim(text);
    equals = trim(equals + 1);
    for (i = 0u; i < g_key_count; i++)
      if (strcmp(text, keys[i].name) == 0) break;
    if (i == g_key_count) {
      fprintf(stderr, "gen-firstframe: unknown spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (keys[i].seen != 0u) {
      fprintf(stderr, "gen-firstframe: duplicate spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (!parse_number(equals, &value)) {
      fprintf(stderr, "gen-firstframe: invalid spec value on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *keys[i].value = value;
    keys[i].seen = 1u;
  }
  if (ferror(file) || fclose(file) != 0) {
    fail("error reading first-frame spec");
    return 0;
  }
  for (i = 0u; i < g_key_count; i++) {
    if (keys[i].seen == 0u) {
      fprintf(stderr, "gen-firstframe: missing spec key %s\n", keys[i].name);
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

/* One declared witness pair must sit inside the guest code region, fit a byte, and equal the authored
 * offset and value for its image. Prints a per-image message on any mismatch. */
static int witness_ok(uint32_t offset, uint32_t value, uint32_t want_offset, uint32_t want_value, const char *label) {
  if (offset < 1u || offset >= HANDLER_LIMIT) {
    fprintf(stderr, "gen-firstframe: %s witness offset 0x%04x is outside the guest code region\n", label,
            (unsigned)offset);
    return 0;
  }
  if (value > 0xFFu) {
    fprintf(stderr, "gen-firstframe: %s witness value 0x%x must fit one byte\n", label, (unsigned)value);
    return 0;
  }
  if (offset != want_offset || value != want_value) {
    fprintf(stderr, "gen-firstframe: %s witness must be 0x%04x=0x%02x\n", label, (unsigned)want_offset,
            (unsigned)want_value);
    return 0;
  }
  return 1;
}

static int spec_is_supported(const struct spec *s) {
  REJECT(s->image_bytes != 32768u, "image size must be 32 KiB");
  REJECT(s->header_offset != 0x7FC0u, "header offset must be the LoROM header");
  REJECT(s->reset_address != 0x8000u, "reset address must target the guest entry at $00:8000");
  REJECT(s->map_mode != 0x20u || s->cartridge_type != 0u || s->rom_size != 5u || s->sram_size != 0u || s->region != 1u,
         "header fields must be the authored LoROM profile (mode 0x20, cart 0, size 5, sram 0, region 1)");
  /* Each image declares the byte the emitter will verify. nmi/bright0 witness the handler clear-value
   * immediate, wai/stp the main-loop opcode, and never/wai-control the NMI-enable immediate. */
  if (!witness_ok(s->nmi_witness_offset, s->nmi_witness_value, WITNESS_CLEAR_VALUE_IMM, 0x0Fu, "nmi")) return 0;
  if (!witness_ok(s->wai_witness_offset, s->wai_witness_value, WITNESS_MAIN_LOOP_OPCODE, 0xCBu, "wai")) return 0;
  if (!witness_ok(s->bright0_witness_offset, s->bright0_witness_value, WITNESS_CLEAR_VALUE_IMM, 0x00u, "bright0"))
    return 0;
  if (!witness_ok(s->never_witness_offset, s->never_witness_value, WITNESS_NMI_ENABLE_IMM, 0x00u, "never")) return 0;
  if (!witness_ok(s->stp_witness_offset, s->stp_witness_value, WITNESS_MAIN_LOOP_OPCODE, 0xDBu, "stp")) return 0;
  if (!witness_ok(s->wai_control_witness_offset, s->wai_control_witness_value, WITNESS_NMI_ENABLE_IMM, 0x00u,
                  "wai-control"))
    return 0;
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

/* LDA #imm (8-bit, emulation mode). Two bytes. */
static void emit_lda_imm(struct emitter *e, uint32_t value) {
  emit8(e, 0xA9u);
  emit8(e, value & 0xFFu);
}

/* STA abs. Three bytes. */
static void emit_sta(struct emitter *e, uint32_t address) {
  emit8(e, 0x8Du);
  emit8(e, address & 0xFFu);
  emit8(e, (address >> 8) & 0xFFu);
}

/* LDA #imm; STA abs. Five bytes. */
static void emit_lda_sta(struct emitter *e, uint32_t address, uint32_t value) {
  emit_lda_imm(e, value);
  emit_sta(e, address);
}

/* BRA rel8. Two bytes. */
static void emit_bra(struct emitter *e, uint32_t offset) {
  emit8(e, 0x80u);
  emit8(e, offset & 0xFFu);
}

/* The reset prologue at file 0x0000, through the `$4200` NMI-enable write at 0x0075. The only
 * per-image byte is the `LDA #imm` immediate at file 0x0076 (nmi_enable). The main loop is emitted
 * separately by emit_main_loop so the variant can pick spin, WAI or STP. */
static void emit_prologue_variant(struct emitter *e, uint32_t nmi_enable) {
  e->pc = 0u;
  e->limit = CODE_LIMIT;
  emit8(e, 0x78u);                                /* 0x0000 SEI */
  emit8(e, 0xD8u);                                /* 0x0001 CLD */
  emit8(e, 0xA2u); emit8(e, 0xFFu);               /* 0x0002 LDX #$FF */
  emit8(e, 0x9Au);                                /* 0x0004 TXS */
  emit_lda_sta(e, 0x2100u, 0x8Fu);                /* 0x0005 LDA #$8F / STA $2100 forced blank, brightness 15 */
  emit_lda_imm(e, 0x00u);                         /* 0x000A LDA #$00 (reused by the STA run below) */
  emit_sta(e, 0x212Du);                           /* 0x000C STA $212D sub screen off */
  emit_sta(e, 0x2121u);                           /* 0x000F STA $2121 CGRAM address 0 */
  emit_sta(e, 0x2122u);                           /* 0x0012 STA $2122 CGRAM[0] low = 0x00 */
  emit_sta(e, 0x2122u);                           /* 0x0015 STA $2122 CGRAM[0] high = 0x00 (black backdrop) */
  emit_sta(e, 0x0300u);                           /* 0x0018 STA $0300 NMI count = 0 */
  emit_sta(e, 0x0301u);                           /* 0x001B STA $0301 cleared flag = 0 */
  emit_sta(e, 0x210Bu);                           /* 0x001E STA $210B BG12NBA char base 0 */
  emit_lda_sta(e, 0x2115u, 0x80u);                /* 0x0021 LDA #$80 / STA $2115 VMAIN increment after $2119 */
  emit_lda_imm(e, 0x00u);                         /* 0x0026 LDA #$00 */
  emit_sta(e, 0x2116u);                           /* 0x0028 STA $2116 VRAM address low */
  emit_sta(e, 0x2117u);                           /* 0x002B STA $2117 VRAM address high = word 0 */
  emit8(e, 0xA2u); emit8(e, 0x08u);               /* 0x002E LDX #$08 */
  /* 0x0030 loop 1: plane0 0xFF and plane1 0x00 for tile 0 rows 0-7 (eight words, bytes 0-15). */
  emit8(e, 0xA9u); emit8(e, 0xFFu);               /* LDA #$FF */
  emit8(e, 0x8Du); emit8(e, 0x18u); emit8(e, 0x21u); /* STA $2118 */
  emit8(e, 0xA9u); emit8(e, 0x00u);               /* LDA #$00 */
  emit8(e, 0x8Du); emit8(e, 0x19u); emit8(e, 0x21u); /* STA $2119 */
  emit8(e, 0xCAu);                                /* DEX */
  emit8(e, 0xD0u); emit8(e, 0xF3u);               /* 0x003B BNE loop1 */
  emit8(e, 0xA2u); emit8(e, 0x08u);               /* 0x003D LDX #$08 */
  /* 0x003F loop 2: planes 2/3 zero for tile 0 rows 0-7 (eight words, bytes 16-31). */
  emit8(e, 0xA9u); emit8(e, 0x00u);               /* LDA #$00 */
  emit8(e, 0x8Du); emit8(e, 0x18u); emit8(e, 0x21u); /* STA $2118 */
  emit8(e, 0x8Du); emit8(e, 0x19u); emit8(e, 0x21u); /* STA $2119 */
  emit8(e, 0xCAu);                                /* DEX */
  emit8(e, 0xD0u); emit8(e, 0xF5u);               /* 0x0048 BNE loop2 */
  emit_lda_sta(e, 0x2116u, 0x00u);                /* 0x004A VMADD low 0x00 */
  emit_lda_sta(e, 0x2117u, 0x04u);                /* 0x004F VMADD high 0x04 => word 0x0400 (byte 0x0800) */
  emit_lda_imm(e, 0x00u);                         /* 0x0054 LDA #$00 */
  emit_sta(e, 0x2118u);                           /* 0x0056 STA $2118 BG1 map entry 0 low */
  emit_sta(e, 0x2119u);                           /* 0x0059 STA $2119 BG1 map entry 0 high = 0x0000 (tile 0) */
  emit_lda_sta(e, 0x2122u, 0x1Fu);                /* 0x005C LDA #$1F / STA $2122 CGRAM[1] low */
  emit_lda_imm(e, 0x00u);                         /* 0x0061 LDA #$00 */
  emit_sta(e, 0x2122u);                           /* 0x0063 STA $2122 CGRAM[1] high = 0x00 (red 0x001F) */
  emit_lda_sta(e, 0x2105u, 0x01u);                /* 0x0066 BGMODE 1 */
  emit_lda_sta(e, 0x2107u, 0x04u);                /* 0x006B BG1SC map base 1 (word 0x0400) */
  emit_lda_sta(e, 0x212Cu, 0x01u);                /* 0x0070 TM BG1 on */
  emit_lda_sta(e, 0x4200u, nmi_enable);           /* 0x0075 LDA #nmi_enable / STA $4200; immediate at 0x0076 */
}

/* The main loop at file 0x007A. loop 0 spins (BRA self), loop 1 runs WAI then spins, loop 2 runs STP. */
static void emit_main_loop(struct emitter *e, uint32_t loop) {
  e->pc = 0x007Au;
  e->limit = CODE_LIMIT;
  if (loop == 1u) {
    emit8(e, 0xCBu);                              /* 0x007A WAI */
    emit_bra(e, 0xFEu);                           /* 0x007B BRA self */
  } else if (loop == 2u) {
    emit8(e, 0xDBu);                              /* 0x007A STP (0x007B stays zero) */
  } else {
    emit_bra(e, 0xFEu);                           /* 0x007A BRA self */
  }
}

/* The NMI handler at file 0x0100 ($00:8100). Reads $4210 to clear the edge, increments the count, and
 * on count 2 writes $2100=clear_value and sets the flag. The only per-image byte is the clear-value
 * immediate at file 0x010E. */
static void emit_handler(struct emitter *e, uint32_t clear_value) {
  e->pc = HANDLER_BASE;
  e->limit = HANDLER_LIMIT;
  emit8(e, 0xADu); emit8(e, 0x10u); emit8(e, 0x42u); /* 0x0100 LDA $4210 (acknowledge, clears the edge) */
  emit8(e, 0xEEu); emit8(e, 0x00u); emit8(e, 0x03u); /* 0x0103 INC $0300 */
  emit8(e, 0xADu); emit8(e, 0x00u); emit8(e, 0x03u); /* 0x0106 LDA $0300 */
  emit8(e, 0xC9u); emit8(e, 0x02u);               /* 0x0109 CMP #$02 */
  emit8(e, 0xD0u); emit8(e, 0x0Au);               /* 0x010B BNE $0117 */
  emit8(e, 0xA9u); emit8(e, clear_value & 0xFFu);  /* 0x010D LDA #clear_value (immediate at 0x010E) */
  emit8(e, 0x8Du); emit8(e, 0x00u); emit8(e, 0x21u); /* 0x010F STA $2100 write INIDISP */
  emit8(e, 0xA9u); emit8(e, 0x01u);               /* 0x0112 LDA #$01 */
  emit8(e, 0x8Du); emit8(e, 0x01u); emit8(e, 0x03u); /* 0x0114 STA $0301 set the cleared flag */
  emit8(e, 0x40u);                                /* 0x0117 RTI */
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

/* One authored image variant: the three per-image parameters plus the spec-declared witness pair the
 * emitter verifies at emit time. loop 0 spins, 1 runs WAI then spins, 2 runs STP. */
struct variant {
  const char *name;
  uint32_t nmi_enable;
  uint32_t loop;
  uint32_t clear_value;
  uint32_t witness_offset;
  uint32_t witness_value;
};

/* Emit the guest variant, verify the declared witness byte at the declared offset, then write the LoROM
 * header, the three authored vectors and the checksum pair. The title and header are identical across the
 * family, so a guest-region comparison sees only the authored deltas. */
static int make_image(uint8_t *image, const struct spec *s, const struct variant *v) {
  static const char title[] = "SF FIRSTFRAME";
  struct emitter e;
  uint32_t loop_opcode = v->loop == 2u ? 0xDBu : (v->loop == 1u ? 0xCBu : 0x80u);
  memset(image, 0, s->image_bytes);
  memset(&e, 0, sizeof e);
  e.image = image;
  emit_prologue_variant(&e, v->nmi_enable);
  if (e.overflow) {
    fail("guest prologue exceeds its region");
    return 0;
  }
  emit_main_loop(&e, v->loop);
  if (e.overflow) {
    fail("guest main loop exceeds its region");
    return 0;
  }
  emit_handler(&e, v->clear_value);
  if (e.overflow) {
    fail("guest handler exceeds its region");
    return 0;
  }
  if (image[v->witness_offset] != (uint8_t)v->witness_value) {
    fprintf(stderr, "gen-firstframe: %s declared witness offset 0x%04x does not hold its value 0x%02x\n", v->name,
            (unsigned)v->witness_offset, (unsigned)v->witness_value);
    return 0;
  }
  /* The two layout offsets are internal invariants: the NMI-enable immediate and the main-loop opcode. */
  if (image[WITNESS_NMI_ENABLE_IMM] != (uint8_t)v->nmi_enable || image[WITNESS_MAIN_LOOP_OPCODE] != (uint8_t)loop_opcode) {
    fail("authored byte layout does not match the pinned NMI-enable and main-loop offsets");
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
  /* Write exactly the three authored vectors. The DMA emitter's vector loop must NOT be copied: the
   * IRQ and BRK vector words stay zero here. */
  write_u16le(image, s->header_offset + 0x2Au, 0x8100u); /* native NMI, file 0x7FEA */
  write_u16le(image, s->header_offset + 0x3Au, 0x8100u); /* emulation NMI, file 0x7FFA */
  write_u16le(image, s->header_offset + 0x3Cu, s->reset_address); /* reset, file 0x7FFC */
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
  struct variant variants[6];
  uint8_t *image = NULL;
  int ok = 0;
  size_t i;
  if (!read_spec(spec_path, &s) || !spec_is_supported(&s)) return 0;
  /* name, nmi_enable, loop, clear_value, witness_offset, witness_value */
  variants[0] = (struct variant){"firstframe-nmi.sfc", 0x80u, 0u, 0x0Fu, s.nmi_witness_offset, s.nmi_witness_value};
  variants[1] = (struct variant){"firstframe-wai.sfc", 0x80u, 1u, 0x0Fu, s.wai_witness_offset, s.wai_witness_value};
  variants[2] = (struct variant){"firstframe-nmi-bright0.sfc", 0x80u, 0u, 0x00u, s.bright0_witness_offset,
                                s.bright0_witness_value};
  variants[3] = (struct variant){"firstframe-nmi-never.sfc", 0x00u, 0u, 0x0Fu, s.never_witness_offset,
                                s.never_witness_value};
  variants[4] = (struct variant){"firstframe-nmi-stp.sfc", 0x80u, 2u, 0x0Fu, s.stp_witness_offset, s.stp_witness_value};
  variants[5] = (struct variant){"firstframe-wai-control.sfc", 0x00u, 1u, 0x0Fu, s.wai_control_witness_offset,
                                s.wai_control_witness_value};
  image = (uint8_t *)malloc(s.image_bytes);
  if (image == NULL) {
    fail("allocation failed");
    return 0;
  }
  for (i = 0u; i < 6u; i++) {
    if (!make_image(image, &s, &variants[i])) goto done;
    if (!write_named(directory, variants[i].name, image, s.image_bytes)) {
      fprintf(stderr, "gen-firstframe: cannot write %s\n", variants[i].name);
      goto done;
    }
  }
  ok = 1;
done:
  free(image);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: gen-firstframe SPEC OUTPUT_DIR\n");
    return 2;
  }
  return generate(argv[1], argv[2]) ? 0 : 1;
}
