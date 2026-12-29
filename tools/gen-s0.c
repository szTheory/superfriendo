/* Original, deliberately narrow 65816 diagnostic image emitter. */
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IMAGE_LIMIT 0x7fc0u
#define REPORT_BANK 0x7eu
#define REPORT_FIELDS 16u
#define DMA_REPORT_OFFSET 16u
#define DMA_REPORT_BYTES 16u
#define MAX_FIXUPS 512u
#define NMI_HANDLER_OFFSET 0x7F00u
#define IRQ_HANDLER_OFFSET 0x7F20u
#define NMI_HANDLER_ADDRESS 0xFF00u
#define IRQ_HANDLER_ADDRESS 0xFF20u

enum label_id {
    LABEL_FAIL = 0,
    LABEL_WAIT_OUTER,
    LABEL_WAIT_INNER,
    LABEL_VBLANK,
    LABEL_WAIT_AUTO,
    LABEL_PASS_VIDEO,
    LABEL_FAIL_VIDEO,
    LABEL_VIDEO_HALT,
    LABEL_COUNT
};

struct spec {
    uint32_t image_bytes;
    uint32_t header_offset;
    uint32_t reset_address;
    uint32_t map_mode;
    uint32_t cartridge_type;
    uint32_t rom_size;
    uint32_t sram_size;
    uint32_t region;
    uint32_t copier_header_bytes;
    uint32_t nonpow2_extra_byte;
    uint32_t report_base;
    uint32_t report_bytes;
    uint32_t report_version;
    uint32_t report_pass_verdict;
    uint32_t report_fail_verdict;
    uint32_t report_version_offset;
    uint32_t report_verdict_offset;
    uint32_t report_failure_offset;
    uint32_t report_manual_input_offset;
    uint32_t report_auto_input_offset;
    uint32_t report_event_flags_offset;
    uint32_t report_nmi_count_offset;
    uint32_t report_irq_count_offset;
    uint32_t report_ppu_result_offset;
    uint32_t pad_manual_expected;
    uint32_t pad_auto_expected;
    uint32_t dma_event_bytes;
    uint32_t dma_expected_event_bytes;
    uint32_t dma_tile_source;
    uint32_t dma_tile_bytes;
    uint32_t dma_expected_tile_bytes;
    uint32_t arithmetic_lhs;
    uint32_t arithmetic_addend;
    uint32_t arithmetic_pass_expected;
    uint32_t arithmetic_fail_expected;
};

struct fixup {
    size_t operand;
    enum label_id label;
    uint8_t absolute;
};

struct emitter {
    uint8_t *image;
    size_t pc;
    size_t labels[LABEL_COUNT];
    uint8_t has_label[LABEL_COUNT];
    struct fixup fixups[MAX_FIXUPS];
    size_t fixup_count;
};

struct spec_field {
    const char *name;
    size_t offset;
};

#define SPEC_FIELD(member) { #member, offsetof(struct spec, member) }

static const struct spec_field spec_fields[] = {
    SPEC_FIELD(image_bytes), SPEC_FIELD(header_offset), SPEC_FIELD(reset_address),
    SPEC_FIELD(map_mode), SPEC_FIELD(cartridge_type), SPEC_FIELD(rom_size),
    SPEC_FIELD(sram_size), SPEC_FIELD(region), SPEC_FIELD(copier_header_bytes),
    SPEC_FIELD(nonpow2_extra_byte), SPEC_FIELD(report_base), SPEC_FIELD(report_bytes),
    SPEC_FIELD(report_version), SPEC_FIELD(report_pass_verdict),
    SPEC_FIELD(report_fail_verdict), SPEC_FIELD(report_version_offset),
    SPEC_FIELD(report_verdict_offset), SPEC_FIELD(report_failure_offset),
    SPEC_FIELD(report_manual_input_offset), SPEC_FIELD(report_auto_input_offset),
    SPEC_FIELD(report_event_flags_offset), SPEC_FIELD(report_nmi_count_offset),
    SPEC_FIELD(report_irq_count_offset), SPEC_FIELD(report_ppu_result_offset),
    SPEC_FIELD(pad_manual_expected), SPEC_FIELD(pad_auto_expected),
    SPEC_FIELD(dma_event_bytes), SPEC_FIELD(dma_expected_event_bytes), SPEC_FIELD(dma_tile_source), SPEC_FIELD(dma_tile_bytes),
    SPEC_FIELD(dma_expected_tile_bytes),
    SPEC_FIELD(arithmetic_lhs), SPEC_FIELD(arithmetic_addend),
    SPEC_FIELD(arithmetic_pass_expected), SPEC_FIELD(arithmetic_fail_expected)
};

static void fail(const char *message) {
    fprintf(stderr, "gen-s0: %s\n", message);
}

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
    errno = 0;
    value = strtoul(text, &end, 0);
    if (errno != 0 || end == text || *trim(end) != '\0' || value > UINT32_MAX) return 0;
    *out = (uint32_t)value;
    return 1;
}

static int read_spec(const char *path, struct spec *spec) {
    FILE *file = fopen(path, "r");
    char line[512];
    uint8_t seen[sizeof(spec_fields) / sizeof(spec_fields[0])] = { 0u };
    size_t seen_count = 0u;
    size_t line_number = 0u;
    if (file == NULL) {
        fail("cannot open diagnostic spec");
        return 0;
    }
    memset(spec, 0, sizeof(*spec));
    while (fgets(line, sizeof(line), file) != NULL) {
        char *text;
        char *equals;
        size_t i;
        uint32_t value;
        line_number++;
        text = trim(line);
        if (*text == '\0' || *text == '#' || *text == '[') continue;
        equals = strchr(text, '=');
        if (equals == NULL) {
            fprintf(stderr, "gen-s0: malformed spec line %lu\n", (unsigned long)line_number);
            fclose(file);
            return 0;
        }
        *equals = '\0';
        text = trim(text);
        equals = trim(equals + 1);
        for (i = 0u; i < sizeof(spec_fields) / sizeof(spec_fields[0]); i++) {
            if (strcmp(text, spec_fields[i].name) == 0) break;
        }
        if (i == sizeof(spec_fields) / sizeof(spec_fields[0]) || seen[i] != 0u ||
            !parse_number(equals, &value)) {
            fprintf(stderr, "gen-s0: unknown, duplicate, or invalid spec field on line %lu\n",
                    (unsigned long)line_number);
            fclose(file);
            return 0;
        }
        *(uint32_t *)((unsigned char *)spec + spec_fields[i].offset) = value;
        seen[i] = 1u;
        seen_count++;
    }
    if (ferror(file) || fclose(file) != 0) {
        fail("error reading diagnostic spec");
        return 0;
    }
    if (seen_count != sizeof(spec_fields) / sizeof(spec_fields[0])) {
        fail("diagnostic spec is missing a required field");
        return 0;
    }
    return 1;
}

static int spec_is_supported(const struct spec *s) {
#define REJECT(condition, message) do { if (condition) { fail(message); return 0; } } while (0)
    REJECT(s->image_bytes != 32768u, "image size must be 32 KiB");
    REJECT(s->header_offset != 0x7fc0u,
           "header offset must be the bounded LoROM header");
    REJECT(s->reset_address != 0x8000u, "reset address must target the LoROM entry");
    REJECT(s->map_mode > 0xffu || s->cartridge_type > 0xffu || s->rom_size > 0xffu ||
           s->sram_size > 0xffu || s->region > 0xffu,
           "header fields must fit one byte");
    REJECT(s->copier_header_bytes != 512u || s->nonpow2_extra_byte > 0xffu,
           "malformed-input transforms are outside their declared bounds");
    REJECT(s->report_base > 0x1fffu || s->report_bytes < REPORT_FIELDS || s->report_bytes > 64u ||
           s->report_base + s->report_bytes > 0x2000u,
           "WRAM report bounds exceed the bank-0 mirror");
    REJECT(s->report_bytes < REPORT_FIELDS + DMA_REPORT_BYTES || s->dma_event_bytes == 0u ||
           s->dma_event_bytes > 0x1fffu || s->dma_tile_source > 0xffffu ||
           s->dma_expected_event_bytes > 0x1fffu ||
           s->dma_tile_bytes != 64u ||
           s->dma_expected_tile_bytes > 0xffffu ||
           s->dma_tile_source + s->dma_tile_bytes + 2u > 0x10000u ||
           (s->dma_tile_source < s->report_base + s->report_bytes &&
            s->dma_tile_source + s->dma_tile_bytes + 2u > s->report_base),
           "DMA guest source or WRAM transcript exceeds its bounded range");
    REJECT(s->report_version > 0xffu || s->report_pass_verdict > 0xffffu ||
           s->report_fail_verdict > 0xffffu,
           "report values exceed their declared widths");
    REJECT(s->report_version_offset != 0u || s->report_verdict_offset != 1u ||
           s->report_failure_offset != 3u || s->report_manual_input_offset != 5u ||
           s->report_auto_input_offset != 7u || s->report_event_flags_offset != 9u ||
           s->report_nmi_count_offset != 11u || s->report_irq_count_offset != 13u ||
           s->report_ppu_result_offset != 15u,
           "report fields do not match the version-1 layout");
    REJECT(s->pad_manual_expected > 0x0FFFu || s->pad_auto_expected > 0x0FFFu,
           "standard-pad expectations must fit the twelve active-high button bits");
    REJECT(s->arithmetic_lhs > 0xffu || s->arithmetic_addend > 0xffu ||
           s->arithmetic_pass_expected > 0xffu || s->arithmetic_fail_expected > 0xffu,
           "guest arithmetic operands must fit the 8-bit test");
    REJECT(((s->arithmetic_lhs + s->arithmetic_addend) & 0xffu) != s->arithmetic_pass_expected,
           "PASS expected value does not match the guest arithmetic");
    REJECT(s->arithmetic_fail_expected == s->arithmetic_pass_expected,
           "FAIL expected value must take a distinct guest branch");
    REJECT(s->report_pass_verdict != 0x600du || s->report_fail_verdict != 0xdeadu,
           "guest report verdict constants differ from the authored contract");
#undef REJECT
    return 1;
}

static int emit8(struct emitter *e, uint8_t byte) {
    if (e->pc >= IMAGE_LIMIT) {
        fail("guest program overlaps the cartridge header");
        return 0;
    }
    e->image[e->pc++] = byte;
    return 1;
}

static int lda_imm8(struct emitter *e, uint8_t value) {
    return emit8(e, 0xa9u) && emit8(e, value);
}

static int sta_long(struct emitter *e, uint32_t address) {
    return emit8(e, 0x8fu) && emit8(e, (uint8_t)(address & 0xffu)) &&
           emit8(e, (uint8_t)((address >> 8) & 0xffu)) &&
           emit8(e, (uint8_t)((address >> 16) & 0xffu));
}

static int lda_abs(struct emitter *e, uint32_t address) {
    return emit8(e, 0xadu) && emit8(e, (uint8_t)(address & 0xffu)) &&
           emit8(e, (uint8_t)((address >> 8) & 0xffu));
}

static int sta_abs(struct emitter *e, uint32_t address) {
    return emit8(e, 0x8du) && emit8(e, (uint8_t)(address & 0xffu)) &&
           emit8(e, (uint8_t)((address >> 8) & 0xffu));
}

static int emit_ppu_write(struct emitter *e, uint16_t address, uint8_t value);
static int bind_label(struct emitter *e, enum label_id label);
static int emit_branch(struct emitter *e, uint8_t opcode, enum label_id label);
static int emit_fail_if_not_equal(struct emitter *e, enum label_id failure);

static int ror_abs(struct emitter *e, uint32_t address) {
    return emit8(e, 0x6eu) && emit8(e, (uint8_t)(address & 0xffu)) &&
           emit8(e, (uint8_t)((address >> 8) & 0xffu));
}

static int rol_abs(struct emitter *e, uint32_t address) {
    return emit8(e, 0x2eu) && emit8(e, (uint8_t)(address & 0xffu)) &&
           emit8(e, (uint8_t)((address >> 8) & 0xffu));
}

static int emit_serial_bit(struct emitter *e, uint32_t destination) {
    return lda_abs(e, 0x4016u) && emit8(e, 0x29u) && emit8(e, 1u) &&
           emit8(e, 0xc9u) && emit8(e, 1u) && ror_abs(e, destination);
}

static int emit_reverse_register_bits(struct emitter *e, uint32_t source, uint32_t source_shift,
                                      uint32_t scratch, uint32_t destination, uint32_t bits) {
    uint32_t i;
    if (!lda_abs(e, source)) return 0;
    for (i = 0u; i < source_shift; i++) {
        if (!emit8(e, 0x4au)) return 0;
    }
    if (!sta_abs(e, scratch) || !lda_imm8(e, 0u) || !sta_abs(e, destination)) return 0;
    for (i = 0u; i < bits; i++) {
        /* Register bits are presented in reverse host-button order. Feed them
           least-significant first through ROL to recover the canonical mask. */
        if (!lda_abs(e, scratch) || !emit8(e, 0x29u) || !emit8(e, 1u) ||
            !emit8(e, 0xc9u) || !emit8(e, 1u) || !rol_abs(e, destination) ||
            !lda_abs(e, scratch) || !emit8(e, 0x4au) || !sta_abs(e, scratch)) return 0;
    }
    return 1;
}

static int emit_manual_pad_capture(struct emitter *e, const struct spec *s) {
    uint32_t i;
    uint32_t manual_low = s->report_base + s->report_manual_input_offset;
    uint32_t manual_high = manual_low + 1u;
    if (!emit_ppu_write(e, 0x4016u, 1u) ||
        !emit_ppu_write(e, 0x4016u, 0u)) return 0;
    for (i = 0u; i < 8u; i++) {
        if (!emit_serial_bit(e, manual_low)) return 0;
    }
    for (i = 0u; i < 4u; i++) {
        if (!emit_serial_bit(e, manual_high)) return 0;
    }
    /* The four upper buttons were shifted into bits 7..4 by the serial
       accumulator. Store the canonical host high nibble in bits 3..0. */
    for (i = 0u; i < 4u; i++) {
        if (!lda_abs(e, manual_high) || !emit8(e, 0x4au) || !sta_abs(e, manual_high)) return 0;
    }
    for (i = 0u; i < 4u; i++) {
        if (!lda_abs(e, 0x4016u) || !emit8(e, 0x29u) || !emit8(e, 1u) ||
            !emit8(e, 0xc9u) || !emit8(e, 0u) ||
            !emit_fail_if_not_equal(e, LABEL_FAIL)) return 0;
    }
    return lda_abs(e, 0x4016u) && emit8(e, 0x29u) && emit8(e, 1u) &&
           emit8(e, 0xc9u) && emit8(e, 1u) &&
           emit_fail_if_not_equal(e, LABEL_FAIL);
}

static int emit_auto_pad_capture(struct emitter *e, const struct spec *s) {
    uint32_t scratch = s->report_base + s->report_bytes - 1u;
    uint32_t auto_low = s->report_base + s->report_auto_input_offset;
    uint32_t auto_high = auto_low + 1u;
    if (!bind_label(e, LABEL_WAIT_AUTO) || !lda_abs(e, 0x4212u) ||
        !emit8(e, 0x29u) || !emit8(e, 1u) ||
        !emit_branch(e, 0xd0u, LABEL_WAIT_AUTO)) return 0;
    /* The Nintendo register chart places B..Right in $4219 D7..D0 and
       A/X/L/R in $4218 D7..D4. Reverse each hardware field into the host API's
       canonical B-first bit mask; $4218 D3..D0 stays the separate signature. */
    if (!emit_reverse_register_bits(e, 0x4219u, 0u, scratch, auto_low, 8u) ||
        !emit_reverse_register_bits(e, 0x4218u, 4u, scratch, auto_high, 4u)) return 0;
    return emit_manual_pad_capture(e, s);
}

static int emit_ppu_write(struct emitter *e, uint16_t address, uint8_t value) {
    return lda_imm8(e, value) && sta_abs(e, address);
}

static int emit_vram_upload(struct emitter *e, uint16_t word_address, const uint8_t *bytes, size_t length) {
    size_t i;
    if ((length & 1u) != 0u || bytes == NULL) return 0;
    if (!emit_ppu_write(e, 0x2115u, 0x80u) ||
        !emit_ppu_write(e, 0x2116u, (uint8_t)(word_address & 0xffu)) ||
        !emit_ppu_write(e, 0x2117u, (uint8_t)(word_address >> 8))) return 0;
    for (i = 0u; i < length; i += 2u) {
        /* $2115 selector 0 steps one word; bit 7 increments after the high port. */
        if (!emit_ppu_write(e, 0x2118u, bytes[i]) || !emit_ppu_write(e, 0x2119u, bytes[i + 1u])) return 0;
    }
    return 1;
}

static int emit_branch(struct emitter *e, uint8_t opcode, enum label_id label);
static int emit_jump_abs(struct emitter *e, enum label_id label);

static int emit_fail_if_not_equal(struct emitter *e, enum label_id failure) {
    return emit8(e, 0xf0u) && emit8(e, 3u) && emit_jump_abs(e, failure);
}

static int emit_report_byte(struct emitter *e, uint32_t report_base, uint32_t offset, uint8_t value) {
    return lda_imm8(e, value) && sta_long(e, (REPORT_BANK << 16) | (report_base + offset));
}

static int emit_report_u16(struct emitter *e, uint32_t report_base, uint32_t offset, uint16_t value) {
    return emit_report_byte(e, report_base, offset, (uint8_t)(value & 0xffu)) &&
           emit_report_byte(e, report_base, offset + 1u, (uint8_t)(value >> 8));
}

static int emit_compare_byte(struct emitter *e, uint32_t address, uint8_t expected,
                             enum label_id failure) {
    return lda_abs(e, address) && emit8(e, 0xc9u) && emit8(e, expected) &&
           emit_fail_if_not_equal(e, failure);
}

static int emit_compare_u16(struct emitter *e, uint32_t address, uint16_t expected,
                            enum label_id failure) {
    return emit_compare_byte(e, address, (uint8_t)(expected & 0xffu), failure) &&
           emit_compare_byte(e, address + 1u, (uint8_t)(expected >> 8), failure);
}

static int emit_wram_byte(struct emitter *e, uint16_t address, uint8_t value) {
    return lda_imm8(e, value) && sta_long(e, (REPORT_BANK << 16) | address);
}

static int emit_dma_channel0(struct emitter *e, uint8_t mode, uint8_t bbus, uint16_t source,
                             uint8_t bank, uint16_t count) {
    return emit_ppu_write(e, 0x4300u, mode) &&
           emit_ppu_write(e, 0x4301u, bbus) &&
           emit_ppu_write(e, 0x4302u, (uint8_t)(source & 0xffu)) &&
           emit_ppu_write(e, 0x4303u, (uint8_t)(source >> 8)) &&
           emit_ppu_write(e, 0x4304u, bank) &&
           emit_ppu_write(e, 0x4305u, (uint8_t)(count & 0xffu)) &&
           emit_ppu_write(e, 0x4306u, (uint8_t)(count >> 8)) &&
           emit_ppu_write(e, 0x420Bu, 0x01u);
}

static int emit_dma_transcript(struct emitter *e, uint32_t report_base, uint32_t offset,
                               uint16_t source, uint16_t count, uint16_t checksum, uint8_t complete) {
    return emit_report_u16(e, report_base, offset, source) &&
           emit_report_u16(e, report_base, offset + 2u, count) &&
           emit_report_u16(e, report_base, offset + 4u, checksum) &&
           emit_report_byte(e, report_base, offset + 6u, complete);
}

static uint16_t checksum16(const uint8_t *bytes, size_t length) {
    uint32_t sum = 0u;
    size_t i;
    for (i = 0u; i < length; i++) sum = (sum + bytes[i]) & 0xffffu;
    return (uint16_t)sum;
}

/* Repository-original 5x7 uppercase glyph masks, expanded to 8x8 tiles by
   leaving one column/row blank. 1-bits use the first BG color plane. */
static const char S0_PASS_GLYPHS[4][8][9] = {
    {"11111000", "10001000", "10001000", "11111000", "10000000", "10000000", "10000000", "00000000"}, /* P */
    {"00110000", "01001000", "01001000", "01111000", "01001000", "01001000", "01001000", "00000000"}, /* A */
    {"00111000", "01000000", "01000000", "00110000", "00001000", "00001000", "01110000", "00000000"}, /* S */
    {"00111000", "01000000", "01000000", "00110000", "00001000", "00001000", "01110000", "00000000"}  /* S */
};

static const char S0_FAIL_GLYPHS[4][8][9] = {
    {"01111000", "01000000", "01000000", "01110000", "01000000", "01000000", "01000000", "00000000"}, /* F */
    {"00110000", "01001000", "01001000", "01111000", "01001000", "01001000", "01001000", "00000000"}, /* A */
    {"00111000", "00010000", "00010000", "00010000", "00010000", "00010000", "00111000", "00000000"}, /* I */
    {"01000000", "01000000", "01000000", "01000000", "01000000", "01000000", "01111000", "00000000"}  /* L */
};

static const char S0_CPU_ORACLE_GLYPH[8][9] = {
    "01111000", "01000000", "01000000", "01000000",
    "01000000", "01000000", "01111000", "00000000"
};

static int emit_vram_readback(struct emitter *e, uint16_t word_address, const uint8_t *bytes,
                              size_t length, enum label_id failure, uint32_t report_base,
                              int record_progress) {
    size_t i;
    if ((length & 1u) != 0u || bytes == NULL ||
        !emit_ppu_write(e, 0x2115u, 0x80u) ||
        !emit_ppu_write(e, 0x2116u, (uint8_t)(word_address & 0xffu)) ||
        !emit_ppu_write(e, 0x2117u, (uint8_t)(word_address >> 8))) return 0;
    /* The read buffer returns the first word twice after the address is set: discard one word. */
    if (!lda_abs(e, 0x2139u) || !lda_abs(e, 0x213au)) return 0;
    for (i = 0u; i < length; i += 2u) {
        if ((record_progress != 0 && !emit_report_byte(e, report_base, DMA_REPORT_OFFSET + 7u,
                                                        (uint8_t)(i + 1u))) ||
            !lda_abs(e, 0x2139u) || !emit8(e, 0xc9u) || !emit8(e, bytes[i]) ||
            !emit_fail_if_not_equal(e, failure) || !lda_abs(e, 0x213au) ||
            !emit8(e, 0xc9u) || !emit8(e, bytes[i + 1u]) || !emit_fail_if_not_equal(e, failure) ||
            (record_progress != 0 && !emit_report_byte(e, report_base, DMA_REPORT_OFFSET + 7u,
                                                        (uint8_t)(i + 2u)))) return 0;
    }
    return 1;
}

static int emit_s0_video(struct emitter *e, const struct spec *s, const char glyphs[4][8][9],
                         uint8_t palette_group, uint16_t color, int validate_count) {
    uint8_t tiles[64];
    uint8_t oracle[16];
    uint8_t map[10];
    uint16_t palette_source = (uint16_t)(s->dma_tile_source + sizeof tiles);
    uint16_t report_count;
    uint32_t report_base = s->report_base;
    size_t tile;
    size_t row;
    size_t column;
    for (tile = 0u; tile < 4u; tile++) {
        map[tile * 2u] = (uint8_t)(tile + 1u);
        map[tile * 2u + 1u] = (uint8_t)(palette_group << 2);
        for (row = 0u; row < 8u; row++) {
            uint8_t bits = 0u;
            for (column = 0u; column < 8u; column++) {
                if (glyphs[tile][row][column] == '1') bits |= (uint8_t)(0x80u >> column);
                else if (glyphs[tile][row][column] != '0') return 0;
            }
            tiles[tile * 16u + row * 2u] = bits;
            tiles[tile * 16u + row * 2u + 1u] = 0u;
        }
    }
    for (row = 0u; row < 8u; row++) {
        uint8_t bits = 0u;
        for (column = 0u; column < 8u; column++) {
            if (S0_CPU_ORACLE_GLYPH[row][column] == '1') bits |= (uint8_t)(0x80u >> column);
            else if (S0_CPU_ORACLE_GLYPH[row][column] != '0') return 0;
        }
        oracle[row * 2u] = bits;
        oracle[row * 2u + 1u] = 0u;
    }
    map[8] = 5u;
    map[9] = (uint8_t)(palette_group << 2);
    for (tile = 0u; tile < 4u; tile++) {
        map[tile * 2u] = (uint8_t)(tile + 1u);
        map[tile * 2u + 1u] = (uint8_t)(palette_group << 2);
    }
    report_count = (uint16_t)(validate_count != 0 ? s->dma_expected_tile_bytes : s->dma_tile_bytes);
    if (!emit_ppu_write(e, 0x2100u, 0x80u) || /* forced blank while guest uploads */
        !emit_ppu_write(e, 0x2105u, 0x00u) || /* mode 0 */
        !emit_ppu_write(e, 0x2107u, 0x04u) || /* BG1 map at VRAM word $0400 */
        !emit_ppu_write(e, 0x210Bu, 0x00u) || /* BG1 tiles at VRAM byte $0000 */
        !emit_wram_byte(e, palette_source, (uint8_t)(color & 0xffu)) ||
        !emit_wram_byte(e, (uint16_t)(palette_source + 1u), (uint8_t)(color >> 8)) ||
        !emit_ppu_write(e, 0x2121u, (uint8_t)(palette_group * 4u + 1u)) ||
        !emit_dma_channel0(e, 0x00u, 0x22u, palette_source, REPORT_BANK, 2u)) return 0;

    for (tile = 0u; tile < sizeof tiles; tile++) {
        if (!emit_wram_byte(e, (uint16_t)(s->dma_tile_source + tile), tiles[tile])) return 0;
    }
    if (!emit_dma_transcript(e, report_base, DMA_REPORT_OFFSET, (uint16_t)s->dma_tile_source,
                             (uint16_t)sizeof tiles, checksum16(tiles, sizeof tiles), 0u)) return 0;
    if (!emit_ppu_write(e, 0x2115u, 0x80u) ||
        !emit_ppu_write(e, 0x2116u, 8u) || !emit_ppu_write(e, 0x2117u, 0u) ||
        !emit_dma_channel0(e, 0x01u, 0x18u, (uint16_t)s->dma_tile_source, REPORT_BANK,
                           (uint16_t)s->dma_tile_bytes) ||
        !emit_vram_readback(e, 8u, tiles, sizeof tiles, LABEL_FAIL, report_base, validate_count) ||
        !emit_dma_transcript(e, report_base, DMA_REPORT_OFFSET, (uint16_t)s->dma_tile_source,
                             (uint16_t)sizeof tiles, checksum16(tiles, sizeof tiles), 1u)) return 0;
    if (validate_count != 0 && s->dma_tile_bytes != s->dma_expected_tile_bytes &&
        !emit_jump_abs(e, LABEL_FAIL)) return 0;
    if (!emit_compare_u16(e, report_base + DMA_REPORT_OFFSET, (uint16_t)s->dma_tile_source, LABEL_FAIL) ||
        !emit_compare_u16(e, report_base + DMA_REPORT_OFFSET + 2u, report_count, LABEL_FAIL) ||
        !emit_compare_u16(e, report_base + DMA_REPORT_OFFSET + 4u, checksum16(tiles, sizeof tiles), LABEL_FAIL) ||
        !emit_compare_byte(e, report_base + DMA_REPORT_OFFSET + 6u, 1u, LABEL_FAIL) ||
        !emit_report_byte(e, report_base, s->report_ppu_result_offset, 1u)) return 0;

    if (!emit_vram_upload(e, 40u, oracle, sizeof oracle) || /* CPU-written C glyph oracle */
        !emit_vram_upload(e, 0x0400u, map, sizeof map) ||
        !emit_ppu_write(e, 0x212Cu, 0x01u) || /* BG1 on main screen */
        !emit_ppu_write(e, 0x2100u, 0x0Fu)) return 0; /* brightness 15, display enabled */
    return 1;
}

static int inc_abs(struct emitter *e, uint32_t address) {
    return emit8(e, 0xeeu) && emit8(e, (uint8_t)(address & 0xffu)) &&
           emit8(e, (uint8_t)((address >> 8) & 0xffu));
}

static int emit_branch(struct emitter *e, uint8_t opcode, enum label_id label) {
    if (e->fixup_count >= MAX_FIXUPS || !emit8(e, opcode)) return 0;
    e->fixups[e->fixup_count].operand = e->pc;
    e->fixups[e->fixup_count].label = label;
    e->fixups[e->fixup_count].absolute = 0u;
    e->fixup_count++;
    return emit8(e, 0u);
}

static int emit_jump_abs(struct emitter *e, enum label_id label) {
    if (e->fixup_count >= MAX_FIXUPS || !emit8(e, 0x4Cu)) return 0;
    e->fixups[e->fixup_count].operand = e->pc;
    e->fixups[e->fixup_count].label = label;
    e->fixups[e->fixup_count].absolute = 1u;
    e->fixup_count++;
    return emit8(e, 0u) && emit8(e, 0u);
}

static int bind_label(struct emitter *e, enum label_id label) {
    if ((unsigned int)label >= LABEL_COUNT || e->has_label[label] != 0u) return 0;
    e->labels[label] = e->pc;
    e->has_label[label] = 1u;
    return 1;
}

static int resolve_branches(struct emitter *e) {
    size_t i;
    for (i = 0u; i < e->fixup_count; i++) {
        const struct fixup *f = &e->fixups[i];
        int32_t displacement;
        if (e->has_label[f->label] == 0u) {
            fail("guest branch references an unbound label");
            return 0;
        }
        if (f->absolute != 0u) {
            size_t address = 0x8000u + e->labels[f->label];
            if (address > 0xffffu) {
                fail("guest absolute jump is outside bank zero");
                return 0;
            }
            e->image[f->operand] = (uint8_t)(address & 0xffu);
            e->image[f->operand + 1u] = (uint8_t)(address >> 8);
            continue;
        }
        displacement = (int32_t)e->labels[f->label] - (int32_t)(f->operand + 1u);
        if (displacement < -128 || displacement > 127) {
            fail("guest branch is outside the signed 8-bit range");
            return 0;
        }
        e->image[f->operand] = (uint8_t)(int8_t)displacement;
    }
    return 1;
}

static int emit_interrupt_handlers(uint8_t *image, const struct spec *s) {
    struct emitter nmi;
    struct emitter irq;
    uint32_t nmi_count = s->report_base + s->report_nmi_count_offset;
    uint32_t irq_count = s->report_base + s->report_irq_count_offset;
    uint32_t event_flags = s->report_base + s->report_event_flags_offset;
    memset(&nmi, 0, sizeof(nmi));
    memset(&irq, 0, sizeof(irq));
    nmi.image = image;
    nmi.pc = NMI_HANDLER_OFFSET;
    irq.image = image;
    irq.pc = IRQ_HANDLER_OFFSET;

    /* Read-to-ack the mapped flags. NMI establishes sequence 1; IRQ increments
       it to 2 only when NMI ran first. */
    if (!emit8(&nmi, 0x48u) || !lda_abs(&nmi, 0x4210u) || !inc_abs(&nmi, nmi_count) ||
        !lda_imm8(&nmi, 1u) || !sta_abs(&nmi, event_flags) || !emit8(&nmi, 0x68u) ||
        !emit8(&nmi, 0x40u)) return 0;
    if (!emit8(&irq, 0x48u) || !lda_abs(&irq, 0x4211u) || !inc_abs(&irq, irq_count) ||
        !inc_abs(&irq, event_flags) || !emit8(&irq, 0x68u) || !emit8(&irq, 0x40u)) return 0;
    if (nmi.pc > IRQ_HANDLER_OFFSET) {
        fail("NMI handler overlaps the IRQ vector body");
        return 0;
    }
    if (irq.pc >= IMAGE_LIMIT) {
        fail("IRQ handler overlaps the cartridge header");
        return 0;
    }
    return 1;
}

static int emit_event_dma(struct emitter *e, const struct spec *s) {
    uint32_t report_base = s->report_base;
    uint32_t offset = DMA_REPORT_OFFSET + 8u;
    uint16_t model_clocks = (uint16_t)(s->dma_event_bytes * 8u);
    if (!emit_wram_byte(e, 0x02ffu, 1u) ||
        !emit_dma_transcript(e, report_base, offset, 0x02ffu,
                             (uint16_t)s->dma_event_bytes, model_clocks, 0u) ||
        !emit_ppu_write(e, 0x2121u, 1u) ||
        !emit_dma_channel0(e, 0x40u, 0x21u, 0x02ffu, REPORT_BANK,
                           (uint16_t)s->dma_event_bytes) ||
        !emit_report_byte(e, report_base, offset + 6u, 1u)) return 0;
    if (s->dma_event_bytes != s->dma_expected_event_bytes && !emit_jump_abs(e, LABEL_FAIL)) return 0;
    return emit_compare_u16(e, report_base + offset, 0x02ffu, LABEL_FAIL) &&
           emit_compare_u16(e, report_base + offset + 2u, (uint16_t)s->dma_expected_event_bytes, LABEL_FAIL) &&
           emit_compare_u16(e, report_base + offset + 4u,
                            (uint16_t)(s->dma_expected_event_bytes * 8u), LABEL_FAIL) &&
           emit_compare_byte(e, report_base + offset + 6u, 1u, LABEL_FAIL);
}

static int emit_guest(uint8_t *image, const struct spec *s, uint8_t expected) {
    struct emitter e;
    uint32_t base = (REPORT_BANK << 16) | s->report_base;
    uint32_t i;
    memset(&e, 0, sizeof(e));
    e.image = image;

    /* Reset enters emulation mode with 8-bit A/X. Establish a private stack and
       clear the versioned WRAM report; no SRAM or host-written verdict exists. */
    if (!emit8(&e, 0x78u) || !emit8(&e, 0xd8u) || !emit8(&e, 0xa2u) ||
        !emit8(&e, 0xffu) || !emit8(&e, 0x9au)) return 0;
    for (i = 0u; i < s->report_bytes; i++) {
        if (!lda_imm8(&e, 0u) || !sta_long(&e, base + i)) return 0;
    }
    if (!lda_imm8(&e, (uint8_t)s->report_version) || !sta_long(&e, base + s->report_version_offset)) return 0;

    /* Enable tied V-Blank NMI/IRQ and poll $4212 within a finite guest
       watchdog. The candidate beam reaches line 224 before this six-by-255
       loop expires; if it does not, the report checks below reach guest FAIL. */
    if (!lda_imm8(&e, 0u) || !sta_abs(&e, 0x4207u) || !sta_abs(&e, 0x4208u) ||
        !lda_imm8(&e, 224u) || !sta_abs(&e, 0x4209u) ||
        !lda_imm8(&e, 0u) || !sta_abs(&e, 0x420au) ||
        !lda_imm8(&e, 0xA1u) || !sta_abs(&e, 0x4200u) ||
        !emit8(&e, 0x58u)) return 0;
    if (!emit_event_dma(&e, s)) return 0;
    if (!emit8(&e, 0xa2u) || !emit8(&e, 6u) ||
        !bind_label(&e, LABEL_WAIT_OUTER) || !emit8(&e, 0xa0u) || !emit8(&e, 0xffu) ||
        !bind_label(&e, LABEL_WAIT_INNER) || !lda_abs(&e, 0x4212u) ||
        !emit_branch(&e, 0x30u, LABEL_VBLANK) || !emit8(&e, 0x88u) ||
        !emit_branch(&e, 0xd0u, LABEL_WAIT_INNER) || !emit8(&e, 0xcau) ||
        !emit_branch(&e, 0xd0u, LABEL_WAIT_OUTER) || !bind_label(&e, LABEL_VBLANK) ||
        !emit_auto_pad_capture(&e, s) ||
        !emit_compare_u16(&e, s->report_base + s->report_manual_input_offset,
                          (uint16_t)s->pad_manual_expected, LABEL_FAIL) ||
        !emit_compare_u16(&e, s->report_base + s->report_auto_input_offset,
                          (uint16_t)s->pad_auto_expected, LABEL_FAIL)) return 0;

    /* Public success requires both real entries and the NMI-before-IRQ sequence. */
    if (!lda_abs(&e, s->report_base + s->report_nmi_count_offset) ||
        !emit8(&e, 0xc9u) || !emit8(&e, 1u) || !emit_branch(&e, 0xd0u, LABEL_FAIL) ||
        !lda_abs(&e, s->report_base + s->report_irq_count_offset) ||
        !emit8(&e, 0xc9u) || !emit8(&e, 1u) || !emit_branch(&e, 0xd0u, LABEL_FAIL) ||
        !lda_abs(&e, s->report_base + s->report_event_flags_offset) ||
        !emit8(&e, 0xc9u) || !emit8(&e, 2u) || !emit_branch(&e, 0xd0u, LABEL_FAIL) ||
        !lda_imm8(&e, (uint8_t)s->arithmetic_lhs) || !emit8(&e, 0x18u) ||
        !emit8(&e, 0x69u) || !emit8(&e, (uint8_t)s->arithmetic_addend) ||
        !emit8(&e, 0xc9u) || !emit8(&e, expected) || !emit_branch(&e, 0xd0u, LABEL_FAIL)) return 0;

    /* The successful guest comparison writes its own PASS word into WRAM. */
    if (!lda_imm8(&e, 0u) || !sta_abs(&e, 0x4200u) ||
        !lda_imm8(&e, (uint8_t)(s->report_pass_verdict & 0xffu)) ||
        !sta_long(&e, base + s->report_verdict_offset) ||
        !lda_imm8(&e, (uint8_t)((s->report_pass_verdict >> 8) & 0xffu)) ||
        !sta_long(&e, base + s->report_verdict_offset + 1u) ||
        !emit_jump_abs(&e, LABEL_PASS_VIDEO) || !bind_label(&e, LABEL_FAIL)) return 0;

    /* The intentionally wrong expected operand reaches a separate guest FAIL path. */
    if (!lda_imm8(&e, 0u) || !sta_abs(&e, 0x4200u) ||
        !lda_imm8(&e, 1u) || !sta_long(&e, base + s->report_failure_offset) ||
        !lda_imm8(&e, (uint8_t)(s->report_fail_verdict & 0xffu)) ||
        !sta_long(&e, base + s->report_verdict_offset) ||
        !lda_imm8(&e, (uint8_t)((s->report_fail_verdict >> 8) & 0xffu)) ||
        !sta_long(&e, base + s->report_verdict_offset + 1u) ||
        !emit_jump_abs(&e, LABEL_FAIL_VIDEO) || !bind_label(&e, LABEL_PASS_VIDEO) ||
        !emit_s0_video(&e, s, S0_PASS_GLYPHS, 1u, 0x03e0u, 1) ||
        !emit_jump_abs(&e, LABEL_VIDEO_HALT) || !bind_label(&e, LABEL_FAIL_VIDEO) ||
        !emit_s0_video(&e, s, S0_FAIL_GLYPHS, 2u, 0x001fu, 0) ||
        !bind_label(&e, LABEL_VIDEO_HALT) || !emit_branch(&e, 0x80u, LABEL_VIDEO_HALT) ||
        !resolve_branches(&e)) return 0;
    if (e.pc >= NMI_HANDLER_OFFSET) {
        fail("guest main program overlaps the interrupt handlers");
        return 0;
    }
    return emit_interrupt_handlers(image, s);
}

static void write_u16le(uint8_t *bytes, size_t offset, uint16_t value) {
    bytes[offset] = (uint8_t)(value & 0xffu);
    bytes[offset + 1u] = (uint8_t)(value >> 8);
}

static int write_file(const char *path, const uint8_t *data, size_t size) {
    FILE *file = fopen(path, "wb");
    size_t written;
    int close_status;
    if (file == NULL) return 0;
    written = fwrite(data, 1u, size, file);
    close_status = fclose(file);
    if (written != size || close_status != 0) {
        remove(path);
        return 0;
    }
    return 1;
}

static int make_image(uint8_t *image, const struct spec *s, uint8_t expected) {
    static const char title[] = "XKQ S0 DIAGNOSTIC";
    uint32_t i;
    uint32_t sum = 0u;
    uint16_t checksum;
    memset(image, 0, s->image_bytes);
    if (!emit_guest(image, s, expected)) return 0;
    memset(image + s->header_offset, ' ', 21u);
    memcpy(image + s->header_offset, title, sizeof(title) - 1u);
    image[s->header_offset + 0x15u] = (uint8_t)s->map_mode;
    image[s->header_offset + 0x16u] = (uint8_t)s->cartridge_type;
    image[s->header_offset + 0x17u] = (uint8_t)s->rom_size;
    image[s->header_offset + 0x18u] = (uint8_t)s->sram_size;
    image[s->header_offset + 0x19u] = (uint8_t)s->region;
    for (i = 0x7fe0u; i < 0x8000u; i += 2u) write_u16le(image, i, (uint16_t)s->reset_address);
    write_u16le(image, 0x7ffau, (uint16_t)NMI_HANDLER_ADDRESS);
    write_u16le(image, 0x7ffeu, (uint16_t)IRQ_HANDLER_ADDRESS);
    /* Checksum rule (docs/cart-map-sources.md row 12, the same preset as tools/gen-cart.c and tools/gen-size.c):
     * sum the image with the complement field taken as 0xFFFF and the checksum field as 0x0000, then write the
     * pair as complement = checksum xor 0xFFFF. */
    write_u16le(image, s->header_offset + 0x1cu, 0xffffu);
    write_u16le(image, s->header_offset + 0x1eu, 0x0000u);
    for (i = 0u; i < s->image_bytes; i++) sum += image[i];
    checksum = (uint16_t)sum;
    write_u16le(image, s->header_offset + 0x1cu, (uint16_t)(checksum ^ 0xffffu));
    write_u16le(image, s->header_offset + 0x1eu, checksum);
    return 1;
}

static int write_named(const char *directory, const char *name, const uint8_t *data, size_t size) {
    char path[1024];
    int n = snprintf(path, sizeof(path), "%s/%s", directory, name);
    if (n < 0 || (size_t)n >= sizeof(path)) return 0;
    return write_file(path, data, size);
}

static int generate(const char *spec_path, const char *directory) {
    struct spec s;
    struct spec variant_0d;
    struct spec variant_ff;
    struct spec variant_ambiguous;
    uint8_t *pass_image;
    uint8_t *fail_image;
    uint8_t *copier_image;
    uint8_t *nonpow2_image;
    uint8_t *ambiguous_image;
    uint8_t *region_0d_image;
    uint8_t *region_ff_image;
    int ok = 0;
    if (!read_spec(spec_path, &s) || !spec_is_supported(&s)) return 0;
    pass_image = (uint8_t *)calloc(s.image_bytes + s.copier_header_bytes + 1u, 1u);
    fail_image = (uint8_t *)calloc(s.image_bytes, 1u);
    copier_image = (uint8_t *)calloc(s.image_bytes + s.copier_header_bytes, 1u);
    nonpow2_image = (uint8_t *)calloc(s.image_bytes + 1u, 1u);
    ambiguous_image = (uint8_t *)calloc(s.image_bytes, 1u);
    region_0d_image = (uint8_t *)calloc(s.image_bytes, 1u);
    region_ff_image = (uint8_t *)calloc(s.image_bytes, 1u);
    if (pass_image == NULL || fail_image == NULL || copier_image == NULL ||
        nonpow2_image == NULL || ambiguous_image == NULL || region_0d_image == NULL ||
        region_ff_image == NULL) {
        fail("allocation failed");
        goto done;
    }
    if (!make_image(pass_image, &s, (uint8_t)s.arithmetic_pass_expected) ||
        !make_image(fail_image, &s, (uint8_t)s.arithmetic_fail_expected)) goto done;

    /* Admitted region variants go through make_image so the checksum/complement pair is recomputed over the
     * finished image: a one-byte copy would carry a stale pair, and the pair is metadata (Phase 56, HEADER-01),
     * so the variant would record checksum=mismatch instead of verifying its own fold. */
    variant_0d = s;
    variant_0d.region = 0x0Du;
    if (!make_image(region_0d_image, &variant_0d, (uint8_t)s.arithmetic_pass_expected)) goto done;
    variant_ff = s;
    variant_ff.region = 0xFFu;
    if (!make_image(region_ff_image, &variant_ff, (uint8_t)s.arithmetic_pass_expected)) goto done;

    /* The ambiguous variant is regenerated through make_image with region 0x12: a one-byte copy would keep a
     * stale checksum pair, and the pair is metadata (Phase 56, HEADER-01), so an admitted code would record
     * checksum=mismatch instead of verifying its own fold. */
    variant_ambiguous = s;
    variant_ambiguous.region = 0x12u;
    if (!make_image(ambiguous_image, &variant_ambiguous, (uint8_t)s.arithmetic_pass_expected)) goto done;

    /* Named malformed-input transforms preserve the original authored image. */
    memset(copier_image, 0, s.copier_header_bytes);
    memcpy(copier_image + s.copier_header_bytes, pass_image, s.image_bytes);
    memcpy(nonpow2_image, pass_image, s.image_bytes);
    nonpow2_image[s.image_bytes] = (uint8_t)s.nonpow2_extra_byte;

    ok = write_named(directory, "diag-s0-pass.sfc", pass_image, s.image_bytes) &&
         write_named(directory, "diag-s0-fail.sfc", fail_image, s.image_bytes) &&
         write_named(directory, "diag-s0-copier.sfc", copier_image,
                     s.image_bytes + s.copier_header_bytes) &&
         write_named(directory, "diag-s0-nonpow2.sfc", nonpow2_image, s.image_bytes + 1u) &&
         write_named(directory, "diag-s0-region-ambiguous.sfc", ambiguous_image, s.image_bytes) &&
         write_named(directory, "diag-s0-region-0d.sfc", region_0d_image, s.image_bytes) &&
         write_named(directory, "diag-s0-region-ff.sfc", region_ff_image, s.image_bytes);
    if (!ok) fail("cannot write one or more generated images");
done:
    free(pass_image);
    free(fail_image);
    free(copier_image);
    free(nonpow2_image);
    free(ambiguous_image);
    free(region_0d_image);
    free(region_ff_image);
    return ok;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: gen-s0 SPEC OUTPUT_DIR\n");
        return 2;
    }
    return generate(argv[1], argv[2]) ? 0 : 1;
}
