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
#define MAX_FIXUPS 16u
#define NMI_HANDLER_OFFSET 0x100u
#define IRQ_HANDLER_OFFSET 0x120u
#define NMI_HANDLER_ADDRESS 0x8100u
#define IRQ_HANDLER_ADDRESS 0x8120u

enum label_id {
    LABEL_FAIL = 0,
    LABEL_DONE,
    LABEL_WAIT_OUTER,
    LABEL_WAIT_INNER,
    LABEL_VBLANK,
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
    uint32_t arithmetic_lhs;
    uint32_t arithmetic_addend;
    uint32_t arithmetic_pass_expected;
    uint32_t arithmetic_fail_expected;
};

struct fixup {
    size_t operand;
    enum label_id label;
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
    REJECT(s->report_version > 0xffu || s->report_pass_verdict > 0xffffu ||
           s->report_fail_verdict > 0xffffu,
           "report values exceed their declared widths");
    REJECT(s->report_version_offset != 0u || s->report_verdict_offset != 1u ||
           s->report_failure_offset != 3u || s->report_manual_input_offset != 5u ||
           s->report_auto_input_offset != 7u || s->report_event_flags_offset != 9u ||
           s->report_nmi_count_offset != 11u || s->report_irq_count_offset != 13u ||
           s->report_ppu_result_offset != 15u,
           "report fields do not match the version-1 layout");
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

static int inc_abs(struct emitter *e, uint32_t address) {
    return emit8(e, 0xeeu) && emit8(e, (uint8_t)(address & 0xffu)) &&
           emit8(e, (uint8_t)((address >> 8) & 0xffu));
}

static int emit_branch(struct emitter *e, uint8_t opcode, enum label_id label) {
    if (e->fixup_count >= MAX_FIXUPS || !emit8(e, opcode)) return 0;
    e->fixups[e->fixup_count].operand = e->pc;
    e->fixups[e->fixup_count].label = label;
    e->fixup_count++;
    return emit8(e, 0u);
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
    if (!lda_abs(&nmi, 0x4210u) || !inc_abs(&nmi, nmi_count) ||
        !lda_imm8(&nmi, 1u) || !sta_abs(&nmi, event_flags) || !emit8(&nmi, 0x40u)) return 0;
    if (!lda_abs(&irq, 0x4211u) || !inc_abs(&irq, irq_count) ||
        !inc_abs(&irq, event_flags) || !emit8(&irq, 0x40u)) return 0;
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
        !lda_imm8(&e, 0x90u) || !sta_abs(&e, 0x4200u) ||
        !emit8(&e, 0x58u) || !emit8(&e, 0xa2u) || !emit8(&e, 6u) ||
        !bind_label(&e, LABEL_WAIT_OUTER) || !emit8(&e, 0xa0u) || !emit8(&e, 0xffu) ||
        !bind_label(&e, LABEL_WAIT_INNER) || !lda_abs(&e, 0x4212u) ||
        !emit_branch(&e, 0x30u, LABEL_VBLANK) || !emit8(&e, 0x88u) ||
        !emit_branch(&e, 0xd0u, LABEL_WAIT_INNER) || !emit8(&e, 0xcau) ||
        !emit_branch(&e, 0xd0u, LABEL_WAIT_OUTER) || !bind_label(&e, LABEL_VBLANK)) return 0;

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
        !emit_branch(&e, 0x80u, LABEL_DONE) || !bind_label(&e, LABEL_FAIL)) return 0;

    /* The intentionally wrong expected operand reaches a separate guest FAIL path. */
    if (!lda_imm8(&e, 0u) || !sta_abs(&e, 0x4200u) ||
        !lda_imm8(&e, 1u) || !sta_long(&e, base + s->report_failure_offset) ||
        !lda_imm8(&e, (uint8_t)(s->report_fail_verdict & 0xffu)) ||
        !sta_long(&e, base + s->report_verdict_offset) ||
        !lda_imm8(&e, (uint8_t)((s->report_fail_verdict >> 8) & 0xffu)) ||
        !sta_long(&e, base + s->report_verdict_offset + 1u) || !bind_label(&e, LABEL_DONE) ||
        !emit_branch(&e, 0x80u, LABEL_DONE) || !resolve_branches(&e)) return 0;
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
    image[s->header_offset + 0x1cu] = 0u;
    image[s->header_offset + 0x1du] = 0u;
    image[s->header_offset + 0x1eu] = 0u;
    image[s->header_offset + 0x1fu] = 0u;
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
    uint8_t *pass_image;
    uint8_t *fail_image;
    uint8_t *copier_image;
    uint8_t *nonpow2_image;
    uint8_t *ambiguous_image;
    int ok = 0;
    if (!read_spec(spec_path, &s) || !spec_is_supported(&s)) return 0;
    pass_image = (uint8_t *)calloc(s.image_bytes + s.copier_header_bytes + 1u, 1u);
    fail_image = (uint8_t *)calloc(s.image_bytes, 1u);
    copier_image = (uint8_t *)calloc(s.image_bytes + s.copier_header_bytes, 1u);
    nonpow2_image = (uint8_t *)calloc(s.image_bytes + 1u, 1u);
    ambiguous_image = (uint8_t *)calloc(s.image_bytes, 1u);
    if (pass_image == NULL || fail_image == NULL || copier_image == NULL ||
        nonpow2_image == NULL || ambiguous_image == NULL) {
        fail("allocation failed");
        goto done;
    }
    if (!make_image(pass_image, &s, (uint8_t)s.arithmetic_pass_expected) ||
        !make_image(fail_image, &s, (uint8_t)s.arithmetic_fail_expected)) goto done;

    /* Named malformed-input transforms preserve the original authored image. */
    memset(copier_image, 0, s.copier_header_bytes);
    memcpy(copier_image + s.copier_header_bytes, pass_image, s.image_bytes);
    memcpy(nonpow2_image, pass_image, s.image_bytes);
    nonpow2_image[s.image_bytes] = (uint8_t)s.nonpow2_extra_byte;
    memcpy(ambiguous_image, pass_image, s.image_bytes);
    ambiguous_image[s.header_offset + 0x19u] = 0xffu;

    ok = write_named(directory, "diag-s0-pass.sfc", pass_image, s.image_bytes) &&
         write_named(directory, "diag-s0-fail.sfc", fail_image, s.image_bytes) &&
         write_named(directory, "diag-s0-copier.sfc", copier_image,
                     s.image_bytes + s.copier_header_bytes) &&
         write_named(directory, "diag-s0-nonpow2.sfc", nonpow2_image, s.image_bytes + 1u) &&
         write_named(directory, "diag-s0-region-ambiguous.sfc", ambiguous_image, s.image_bytes);
    if (!ok) fail("cannot write one or more generated images");
done:
    free(pass_image);
    free(fail_image);
    free(copier_image);
    free(nonpow2_image);
    free(ambiguous_image);
    return ok;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: gen-s0 SPEC OUTPUT_DIR\n");
        return 2;
    }
    return generate(argv[1], argv[2]) ? 0 : 1;
}
