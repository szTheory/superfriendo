/* Original, deliberately narrow emitter for the non-silent S0 APU diagnostic image.
 * It is a pure function of fixtures/s0/diag-s0-tone.spec: the guest and SPC700 program are the
 * repository's own original bytes copied from tests/core/core_tests.c, and this tool only lays them
 * out in a 32 KiB LoROM image with the standard header and checksum. No third-party bytes. */
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IMAGE_BYTES 32768u
#define HEADER_OFFSET 0x7fc0u
#define RESET_ADDRESS 0x8000u
#define BLOB_OFFSET 0x1000u
#define GUEST_LIMIT 0x1000u
#define BLOB_LIMIT (HEADER_OFFSET - BLOB_OFFSET)
#define MAX_GUEST 4096u
#define MAX_BLOB 4096u
#define PATCH_COUNT 3u
#define NMI_VECTOR 0xFF00u
#define IRQ_VECTOR 0xFF20u

struct spec {
    uint32_t image_bytes;
    uint32_t header_offset;
    uint32_t reset_address;
    uint32_t map_mode;
    uint32_t cartridge_type;
    uint32_t rom_size;
    uint32_t sram_size;
    uint32_t region;
    uint32_t len_patch[PATCH_COUNT];
    uint8_t guest[MAX_GUEST];
    uint32_t guest_len;
    uint8_t blob[MAX_BLOB];
    uint32_t blob_len;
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
    KEY_LEN_PATCH_OFFSETS,
    KEY_COUNT
};

static const char *const k_key_names[KEY_COUNT] = {
    "image_bytes", "header_offset", "reset_address", "map_mode", "cartridge_type",
    "rom_size", "sram_size", "region", "apu_guest_hex", "apu_blob_hex", "apu_len_patch_offsets"
};

static void fail(const char *message) {
    fprintf(stderr, "gen-s0-tone: %s\n", message);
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

static int parse_patch_offsets(const char *text, uint32_t out[PATCH_COUNT]) {
    const char *cursor = text;
    uint32_t i;
    for (i = 0u; i < PATCH_COUNT; i++) {
        char *end = NULL;
        unsigned long value;
        errno = 0;
        value = strtoul(cursor, &end, 0);
        if (errno != 0 || end == cursor || value > UINT32_MAX) return 0;
        out[i] = (uint32_t)value;
        cursor = end;
        if (i + 1u < PATCH_COUNT) {
            if (*cursor != ',') return 0;
            cursor++;
        }
    }
    while (isspace((unsigned char)*cursor)) cursor++;
    return *cursor == '\0';
}

static int read_spec(const char *path, struct spec *spec) {
    FILE *file = fopen(path, "r");
    char line[2048];
    uint8_t seen[KEY_COUNT] = { 0u };
    size_t seen_count = 0u;
    size_t line_number = 0u;
    if (file == NULL) {
        fail("cannot open tone spec");
        return 0;
    }
    memset(spec, 0, sizeof(*spec));
    while (fgets(line, sizeof(line), file) != NULL) {
        char *text;
        char *equals;
        uint32_t i;
        line_number++;
        text = trim(line);
        if (*text == '\0' || *text == '#' || *text == '[') continue;
        equals = strchr(text, '=');
        if (equals == NULL) {
            fprintf(stderr, "gen-s0-tone: malformed spec line %lu\n", (unsigned long)line_number);
            fclose(file);
            return 0;
        }
        *equals = '\0';
        text = trim(text);
        equals = trim(equals + 1);
        for (i = 0u; i < KEY_COUNT; i++) {
            if (strcmp(text, k_key_names[i]) == 0) break;
        }
        if (i == KEY_COUNT || seen[i] != 0u) {
            fprintf(stderr, "gen-s0-tone: unknown or duplicate spec field on line %lu\n",
                    (unsigned long)line_number);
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
            case KEY_GUEST_HEX:
                if (!parse_hex(equals, spec->guest, MAX_GUEST, &spec->guest_len)) goto invalid;
                break;
            case KEY_BLOB_HEX:
                if (!parse_hex(equals, spec->blob, MAX_BLOB, &spec->blob_len)) goto invalid;
                break;
            case KEY_LEN_PATCH_OFFSETS:
                if (!parse_patch_offsets(equals, spec->len_patch)) goto invalid;
                break;
            case KEY_COUNT: goto invalid;
        }
        seen[i] = 1u;
        seen_count++;
        continue;
    invalid:
        fprintf(stderr, "gen-s0-tone: invalid value for %s on line %lu\n", k_key_names[i],
                (unsigned long)line_number);
        fclose(file);
        return 0;
    }
    if (ferror(file) || fclose(file) != 0) {
        fail("error reading tone spec");
        return 0;
    }
    if (seen_count != KEY_COUNT) {
        fail("tone spec is missing a required field");
        return 0;
    }
    return 1;
}

static int spec_is_supported(const struct spec *s) {
#define REJECT(condition, message) do { if (condition) { fail(message); return 0; } } while (0)
    REJECT(s->image_bytes != IMAGE_BYTES, "image size must be 32 KiB");
    REJECT(s->header_offset != HEADER_OFFSET, "header offset must be the bounded LoROM header");
    REJECT(s->reset_address != RESET_ADDRESS, "reset address must target the LoROM entry");
    REJECT(s->map_mode > 0xffu || s->cartridge_type > 0xffu || s->rom_size > 0xffu ||
           s->sram_size > 0xffu || s->region > 0xffu,
           "header fields must fit one byte");
    REJECT(s->guest_len == 0u || s->guest_len > GUEST_LIMIT,
           "guest must be nonempty and stay below the SPC700 program offset");
    REJECT(s->blob_len == 0u || s->blob_len > BLOB_LIMIT,
           "SPC700 program must be nonempty and stay below the cartridge header");
    REJECT(s->blob_len + 1u > 0xffu, "SPC700 program length must fit the patched 8-bit operands");
    REJECT(BLOB_OFFSET + s->blob_len > s->header_offset,
           "SPC700 program overlaps the cartridge header");
    REJECT(s->len_patch[0] >= s->guest_len || s->len_patch[1] >= s->guest_len ||
           s->len_patch[2] >= s->guest_len,
           "length patch offset lies outside the guest");
    REJECT(!(s->len_patch[0] < s->len_patch[1] && s->len_patch[1] < s->len_patch[2]),
           "length patch offsets must be strictly increasing");
#undef REJECT
    return 1;
}

static void put_u16le(uint8_t *bytes, size_t offset, uint16_t value) {
    bytes[offset] = (uint8_t)(value & 0xffu);
    bytes[offset + 1u] = (uint8_t)(value >> 8);
}

static int make_image(uint8_t *image, const struct spec *s) {
    static const char title[] = "XKQ S0 DIAGNOSTIC";
    uint32_t i;
    uint32_t sum = 0u;
    uint16_t checksum;
    memset(image, 0, IMAGE_BYTES);
    memcpy(image, s->guest, s->guest_len);
    memcpy(image + BLOB_OFFSET, s->blob, s->blob_len);
    image[s->len_patch[0]] = (uint8_t)s->blob_len;
    image[s->len_patch[1]] = (uint8_t)(s->blob_len + 1u);
    image[s->len_patch[2]] = (uint8_t)(s->blob_len + 1u);
    memset(image + s->header_offset, ' ', 21u);
    memcpy(image + s->header_offset, title, sizeof(title) - 1u);
    image[s->header_offset + 0x15u] = (uint8_t)s->map_mode;
    image[s->header_offset + 0x16u] = (uint8_t)s->cartridge_type;
    image[s->header_offset + 0x17u] = (uint8_t)s->rom_size;
    image[s->header_offset + 0x18u] = (uint8_t)s->sram_size;
    image[s->header_offset + 0x19u] = (uint8_t)s->region;
    for (i = 0x7fe0u; i < 0x8000u; i += 2u) put_u16le(image, i, (uint16_t)s->reset_address);
    put_u16le(image, 0x7ffau, (uint16_t)NMI_VECTOR);
    put_u16le(image, 0x7ffeu, (uint16_t)IRQ_VECTOR);
    /* Same checksum rule as tools/gen-s0.c: complement field 0xFFFF, checksum field 0, sum the whole
     * image, then write complement = checksum xor 0xFFFF and the checksum. */
    put_u16le(image, s->header_offset + 0x1cu, 0xffffu);
    put_u16le(image, s->header_offset + 0x1eu, 0x0000u);
    for (i = 0u; i < IMAGE_BYTES; i++) sum += image[i];
    checksum = (uint16_t)sum;
    put_u16le(image, s->header_offset + 0x1cu, (uint16_t)(checksum ^ 0xffffu));
    put_u16le(image, s->header_offset + 0x1eu, checksum);
    return 1;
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

static int generate(const char *spec_path, const char *directory) {
    struct spec spec;
    uint8_t image[IMAGE_BYTES];
    char path[1024];
    int n;
    if (!read_spec(spec_path, &spec) || !spec_is_supported(&spec)) return 0;
    if (!make_image(image, &spec)) return 0;
    n = snprintf(path, sizeof(path), "%s/diag-s0-tone.sfc", directory);
    if (n < 0 || (size_t)n >= sizeof(path)) {
        fail("output path is too long");
        return 0;
    }
    if (!write_file(path, image, sizeof(image))) {
        fail("cannot write the generated image");
        return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: gen-s0-tone SPEC OUTPUT_DIR\n");
        return 2;
    }
    return generate(argv[1], argv[2]) ? 0 : 1;
}
