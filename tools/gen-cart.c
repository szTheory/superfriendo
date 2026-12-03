/*
 * gen-cart.c - original, deliberately narrow 65816 byte emitter for cartridge guest images (Phase 12, plan 12-03).
 *
 * Usage: gen-cart SPEC OUTPUT_DIR
 * Writes diag-hirom-pass.sfc and diag-hirom-fail.sfc (128 KiB each) into OUTPUT_DIR. No assembler, no third-party byte.
 * The spec reader is strict: an unknown, duplicate, invalid or missing key is an error. Every build runs the alias audit
 * (tags must be distinguishable from every wrong address formula); a failing audit exits non-zero with "cart.alias".
 * The emitter is independent of tools/gen-s0.c, which is not edited by this plan (12-ADVERSARIAL B2).
 */
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NREADS 12u
#define NMARKERS 4u
#define CODE_START 0x8000u
#define CODE_LIMIT 0xF00u /* the guest must be shorter than this so the marker at 0x8F00 is never clobbered */
#define MAX_KEYS 128u

struct spec {
  uint32_t image_bytes, header_offset, map_mode, cartridge_type, rom_size, sram_size, region, reset_address, fill_byte;
  uint32_t marker_offset[NMARKERS];
  uint32_t marker_tag[NMARKERS];
  uint32_t read_addr[NREADS];
  uint32_t read_marker[NREADS];
  uint32_t fail_override_read, fail_override_marker;
  uint32_t report_base, report_version, report_pass_verdict, report_fail_verdict, report_version_offset,
      report_verdict_offset, report_failure_offset, report_scratch_offset;
};

struct key {
  char name[24];
  uint32_t *value;
  uint8_t seen;
};

static void fail(const char *message) { fprintf(stderr, "gen-cart: %s\n", message); }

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
  char name[24];
  uint32_t i;
  g_key_count = 0u;
  add_key(keys, "image_bytes", &s->image_bytes);
  add_key(keys, "header_offset", &s->header_offset);
  add_key(keys, "map_mode", &s->map_mode);
  add_key(keys, "cartridge_type", &s->cartridge_type);
  add_key(keys, "rom_size", &s->rom_size);
  add_key(keys, "sram_size", &s->sram_size);
  add_key(keys, "region", &s->region);
  add_key(keys, "reset_address", &s->reset_address);
  add_key(keys, "fill_byte", &s->fill_byte);
  for (i = 0u; i < NMARKERS; i++) {
    snprintf(name, sizeof name, "marker_%u_offset", (unsigned)(i + 1u));
    add_key(keys, name, &s->marker_offset[i]);
    snprintf(name, sizeof name, "marker_%u_tag", (unsigned)(i + 1u));
    add_key(keys, name, &s->marker_tag[i]);
  }
  for (i = 0u; i < NREADS; i++) {
    snprintf(name, sizeof name, "read_%02u_addr", (unsigned)i);
    add_key(keys, name, &s->read_addr[i]);
    snprintf(name, sizeof name, "read_%02u_marker", (unsigned)i);
    add_key(keys, name, &s->read_marker[i]);
  }
  add_key(keys, "fail_override_read", &s->fail_override_read);
  add_key(keys, "fail_override_marker", &s->fail_override_marker);
  add_key(keys, "report_base", &s->report_base);
  add_key(keys, "report_version", &s->report_version);
  add_key(keys, "report_pass_verdict", &s->report_pass_verdict);
  add_key(keys, "report_fail_verdict", &s->report_fail_verdict);
  add_key(keys, "report_version_offset", &s->report_version_offset);
  add_key(keys, "report_verdict_offset", &s->report_verdict_offset);
  add_key(keys, "report_failure_offset", &s->report_failure_offset);
  add_key(keys, "report_scratch_offset", &s->report_scratch_offset);
}

static int read_spec(const char *path, struct spec *spec) {
  FILE *file = fopen(path, "r");
  struct key keys[MAX_KEYS];
  char line[512];
  size_t line_number = 0u;
  size_t i;
  if (file == NULL) {
    fail("cannot open cartridge spec");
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
      fprintf(stderr, "gen-cart: malformed spec line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *equals = '\0';
    text = trim(text);
    equals = trim(equals + 1);
    for (i = 0u; i < g_key_count; i++)
      if (strcmp(text, keys[i].name) == 0) break;
    if (i == g_key_count) {
      fprintf(stderr, "gen-cart: unknown spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (keys[i].seen != 0u) {
      fprintf(stderr, "gen-cart: duplicate spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (!parse_number(equals, &value)) {
      fprintf(stderr, "gen-cart: invalid spec value on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *keys[i].value = value;
    keys[i].seen = 1u;
  }
  if (ferror(file) || fclose(file) != 0) {
    fail("error reading cartridge spec");
    return 0;
  }
  for (i = 0u; i < g_key_count; i++) {
    if (keys[i].seen == 0u) {
      fprintf(stderr, "gen-cart: missing spec key %s\n", keys[i].name);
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
  uint32_t i;
  REJECT(s->image_bytes != 0x20000u, "image size must be 128 KiB");
  REJECT(s->header_offset != 0xFFC0u, "header offset must be the HiROM header");
  REJECT(s->map_mode != 0x21u && s->map_mode != 0x31u, "map mode must be a HiROM byte");
  REJECT(s->reset_address != CODE_START, "reset address must target the guest entry");
  REJECT(s->cartridge_type > 0xFFu || s->rom_size > 0xFFu || s->sram_size > 0xFFu || s->region > 0xFFu || s->fill_byte > 0xFFu,
         "header fields must fit one byte");
  REJECT(s->rom_size != 7u, "ROM size code must be 7 (128 KiB)");
  for (i = 0u; i < NMARKERS; i++) {
    REJECT(s->marker_tag[i] > 0xFFu, "marker tags must fit one byte");
    REJECT(s->marker_offset[i] >= s->image_bytes, "marker offset outside the image");
    REJECT(s->marker_offset[i] + 1u > s->header_offset && s->marker_offset[i] < s->header_offset + 0x40u, "marker offset inside the header");
    REJECT(s->marker_offset[i] >= CODE_START && s->marker_offset[i] < CODE_START + CODE_LIMIT, "marker offset inside the code region");
  }
  for (i = 0u; i < NREADS; i++) {
    REJECT(s->read_addr[i] > 0xFFFFFFu, "read address exceeds 24 bits");
    REJECT(s->read_marker[i] < 1u || s->read_marker[i] > NMARKERS, "read marker must be 1 to 4");
  }
  REJECT(s->fail_override_read >= NREADS, "fail override read out of range");
  REJECT(s->fail_override_marker < 1u || s->fail_override_marker > NMARKERS, "fail override marker must be 1 to 4");
  REJECT(s->fail_override_marker == s->read_marker[s->fail_override_read], "fail twin expectation must differ from the pass expectation");
  REJECT(s->report_base > 0x1FFFu || s->report_base + s->report_scratch_offset + 2u > 0x2000u || s->report_scratch_offset < 0x10u,
         "WRAM report bounds exceed the bank-0 mirror");
  REJECT(s->report_version > 0xFFu || s->report_pass_verdict > 0xFFFFu || s->report_fail_verdict > 0xFFFFu,
         "report values exceed their declared widths");
  REJECT(s->report_version_offset != 0u || s->report_verdict_offset != 1u || s->report_failure_offset != 3u,
         "report layout must be the versioned report layout");
  return 1;
}

/* ---- byte emitter ---- */

struct emitter {
  uint8_t *image;
  uint32_t pc; /* file offset of the next byte */
  int overflow;
  uint32_t cmp_operand[NREADS]; /* file offset of each CMP immediate (kept for the fail twin) */
};

static void emit8(struct emitter *e, uint32_t b) {
  if (e->pc >= CODE_START + CODE_LIMIT) {
    e->overflow = 1;
    return;
  }
  e->image[e->pc++] = (uint8_t)b;
}

static void emit16(struct emitter *e, uint32_t v) {
  emit8(e, v & 0xFFu);
  emit8(e, (v >> 8) & 0xFFu);
}

static void emit_long(struct emitter *e, uint32_t opcode, uint32_t addr24) {
  emit8(e, opcode);
  emit8(e, addr24 & 0xFFu);
  emit8(e, (addr24 >> 8) & 0xFFu);
  emit8(e, (addr24 >> 16) & 0xFFu);
}

#define OP_LDA_LONG 0xAFu
#define OP_STA_LONG 0x8Fu

/* The program. Stays in 65816 native mode, 16-bit accumulator unless noted. No PPU, NMI, IRQ, DMA or APU access. */
static int emit_guest(struct emitter *e, const struct spec *s, int twin, uint32_t *idle_address) {
  uint32_t i, k;
  uint32_t scratch = 0x7E0000u | (s->report_base + s->report_scratch_offset);
  uint32_t report = 0x7E0000u | s->report_base;
  e->pc = CODE_START;
  emit8(e, 0x78u); /* SEI */
  emit8(e, 0x18u); /* CLC */
  emit8(e, 0xFBu); /* XCE: native mode */
  emit8(e, 0xC2u);
  emit8(e, 0x30u); /* REP #$30 */
  emit8(e, 0xA9u);
  emit16(e, 0u); /* LDA #$0000 */
  for (k = 0u; k < 8u; k++) emit_long(e, OP_STA_LONG, report + 2u * k); /* clear the 16-byte report */
  emit_long(e, OP_STA_LONG, scratch);                                   /* failure accumulator = 0 */
  for (i = 0u; i < NREADS; i++) {
    uint32_t marker = s->read_marker[i];
    if (twin && i == s->fail_override_read) marker = s->fail_override_marker;
    emit8(e, 0xE2u);
    emit8(e, 0x20u); /* SEP #$20 */
    emit_long(e, OP_LDA_LONG, s->read_addr[i]);
    emit8(e, 0xC9u); /* CMP #tag */
    e->cmp_operand[i] = e->pc;
    emit8(e, s->marker_tag[marker - 1u]);
    emit8(e, 0xF0u);
    emit8(e, 0x0Fu); /* BEQ over the 15-byte mismatch block */
    emit8(e, 0xC2u);
    emit8(e, 0x20u); /* REP #$20 */
    emit_long(e, OP_LDA_LONG, scratch);
    emit8(e, 0x09u);
    emit16(e, 1u << i); /* ORA #bit i */
    emit_long(e, OP_STA_LONG, scratch);
    emit8(e, 0xE2u);
    emit8(e, 0x20u); /* SEP #$20 */
  }
  emit8(e, 0xA9u);
  emit8(e, s->report_version); /* LDA #version (8-bit) */
  emit_long(e, OP_STA_LONG, report + s->report_version_offset);
  emit8(e, 0xC2u);
  emit8(e, 0x20u); /* REP #$20 */
  emit_long(e, OP_LDA_LONG, scratch);
  emit_long(e, OP_STA_LONG, report + s->report_failure_offset); /* STA keeps the zero flag of the LDA */
  emit8(e, 0xD0u);
  emit8(e, 0x05u); /* BNE fail */
  emit8(e, 0xA9u);
  emit16(e, s->report_pass_verdict);
  emit8(e, 0x80u);
  emit8(e, 0x03u); /* BRA store */
  emit8(e, 0xA9u);
  emit16(e, s->report_fail_verdict); /* fail: */
  emit_long(e, OP_STA_LONG, report + s->report_verdict_offset); /* store: the verdict is the last report byte written */
  *idle_address = e->pc;
  emit8(e, 0x80u);
  emit8(e, 0xFEu); /* idle: BRA idle */
  return e->overflow ? 0 : 1;
}

/* file offset a HiROM read reaches: bank bits 6 and 7 do not reach the ROM, the index repeats by size minus one */
static int hirom_offset(const struct spec *s, uint32_t addr, uint32_t *file_offset) {
  uint32_t bank = addr >> 16;
  uint32_t off = addr & 0xFFFFu;
  if (bank < 0x40u || (bank >= 0x80u && bank < 0xC0u)) {
    if (off < 0x8000u) return 0; /* not ROM */
  } else if (bank >= 0x7Eu && bank <= 0x7Fu) {
    return 0;
  }
  *file_offset = (((bank & 0x3Fu) << 16) | off) & (s->image_bytes - 1u);
  return 1;
}

/*
 * Alias audit (12-ADVERSARIAL R2, T-12-09): for every read the expected tag must differ from the byte that each wrong
 * address formula would read, unless that formula lands on the same file offset (it then cannot be told apart and is
 * skipped). Alternatives: a 15-bit bank shift, a 0x1F bank mask, the LoROM formula applied to the same address, and a
 * fallback that ignores the bank. The tag must also differ from the fill byte and from every other marker's tag.
 */
static int alias_audit(const struct spec *s, const uint8_t *img) {
  uint32_t i, j;
  uint32_t told_apart[4] = {0u, 0u, 0u, 0u};
  for (i = 0u; i < NMARKERS; i++) {
    if (s->marker_tag[i] == s->fill_byte) {
      fprintf(stderr, "gen-cart: cart.alias marker %u tag equals the fill byte\n", (unsigned)(i + 1u));
      return 0;
    }
    for (j = i + 1u; j < NMARKERS; j++)
      if (s->marker_tag[i] == s->marker_tag[j]) {
        fprintf(stderr, "gen-cart: cart.alias markers %u and %u share a tag\n", (unsigned)(i + 1u), (unsigned)(j + 1u));
        return 0;
      }
  }
  for (i = 0u; i < NREADS; i++) {
    uint32_t addr = s->read_addr[i];
    uint32_t bank = addr >> 16;
    uint32_t off = addr & 0xFFFFu;
    uint32_t mask = s->image_bytes - 1u;
    uint32_t truth;
    uint32_t alt[4];
    uint32_t want = s->marker_tag[s->read_marker[i] - 1u];
    if (!hirom_offset(s, addr, &truth)) {
      fprintf(stderr, "gen-cart: cart.alias read %02u address is not HiROM ROM\n", (unsigned)i);
      return 0;
    }
    if (img[truth] != want) {
      fprintf(stderr, "gen-cart: cart.expect read %02u expected tag differs from the image byte at its HiROM offset\n", (unsigned)i);
      return 0;
    }
    alt[0] = (((bank & 0x3Fu) << 15) | off) & mask;
    alt[1] = (((bank & 0x1Fu) << 16) | off) & mask;
    alt[2] = (((bank & 0x7Fu) << 15) | (off & 0x7FFFu)) & mask;
    alt[3] = off & mask;
    for (j = 0u; j < 4u; j++) {
      if (alt[j] == truth) continue;
      told_apart[j] = 1u;
      if (img[alt[j]] == want) {
        fprintf(stderr, "gen-cart: cart.alias read %02u alternative %u reads the expected tag\n", (unsigned)i, (unsigned)j);
        return 0;
      }
    }
  }
  /* The read set must be able to tell the 15-bit shift, the LoROM formula and the bank-ignoring fallback from the truth
   * (alternative 1, the 0x1F bank mask, cannot differ on an image of 128 KiB or less: its bank bit 5 lies above the size mask). */
  for (j = 0u; j < 4u; j++) {
    if (j == 1u) continue;
    if (told_apart[j] == 0u) {
      fprintf(stderr, "gen-cart: cart.alias alternative %u is never told apart from the HiROM offset by any read\n", (unsigned)j);
      return 0;
    }
  }
  return 1;
}

static void write_u16le(uint8_t *image, uint32_t off, uint32_t v) {
  image[off] = (uint8_t)(v & 0xFFu);
  image[off + 1u] = (uint8_t)((v >> 8) & 0xFFu);
}

/* Checksum rule (docs/cart-map-sources.md row 12): byte sum of the whole image with the complement field taken as 0xFFFF
 * and the checksum field as 0x0000; the pair is then written as complement = checksum xor 0xFFFF. */
static void put_checksum_pair(uint8_t *image, const struct spec *s) {
  uint32_t i;
  uint32_t sum = 0u;
  uint32_t checksum;
  write_u16le(image, s->header_offset + 0x1Cu, 0xFFFFu);
  write_u16le(image, s->header_offset + 0x1Eu, 0x0000u);
  for (i = 0u; i < s->image_bytes; i++) sum += image[i];
  checksum = sum & 0xFFFFu;
  write_u16le(image, s->header_offset + 0x1Cu, checksum ^ 0xFFFFu);
  write_u16le(image, s->header_offset + 0x1Eu, checksum);
}

static int make_image(uint8_t *image, const struct spec *s, int twin) {
  static const char title[] = "XKQ CART HIROM DIAG";
  struct emitter e;
  uint32_t idle = 0u;
  uint32_t i;
  memset(image, (int)s->fill_byte, s->image_bytes);
  memset(&e, 0, sizeof e);
  e.image = image;
  if (!emit_guest(&e, s, twin, &idle)) {
    fail("guest code exceeds its region");
    return 0;
  }
  for (i = 0u; i < NMARKERS; i++) {
    if (s->marker_offset[i] >= CODE_START && s->marker_offset[i] < e.pc) {
      fail("marker overlaps guest code");
      return 0;
    }
    image[s->marker_offset[i]] = (uint8_t)s->marker_tag[i];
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
  /* every vector word points at the guest's own idle loop (file offset 0x8xxx is CPU $00:8xxx); reset is the entry */
  for (i = s->header_offset + 0x20u; i < s->header_offset + 0x40u; i += 2u) write_u16le(image, i, idle);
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
  uint8_t *pass;
  uint8_t *failimg;
  int ok = 0;
  if (!read_spec(spec_path, &s) || !spec_is_supported(&s)) return 0;
  pass = (uint8_t *)malloc(s.image_bytes);
  failimg = (uint8_t *)malloc(s.image_bytes);
  if (pass == NULL || failimg == NULL) {
    fail("allocation failed");
    goto done;
  }
  if (!make_image(pass, &s, 0) || !make_image(failimg, &s, 1)) goto done;
  if (!alias_audit(&s, pass)) goto done;
  {
    /* twin check: the wrong expectation must differ from the byte the image holds, so the twin can only fail by design */
    uint32_t truth = 0u;
    if (!hirom_offset(&s, s.read_addr[s.fail_override_read], &truth) ||
        failimg[truth] != pass[truth] ||
        s.marker_tag[s.fail_override_marker - 1u] == pass[truth]) {
      fail("cart.twin the fail twin expectation equals the image byte");
      goto done;
    }
  }
  if (!write_named(directory, "diag-hirom-pass.sfc", pass, s.image_bytes) ||
      !write_named(directory, "diag-hirom-fail.sfc", failimg, s.image_bytes)) {
    fail("cannot write images");
    goto done;
  }
  ok = 1;
done:
  free(pass);
  free(failimg);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: gen-cart SPEC OUTPUT_DIR\n");
    return 2;
  }
  return generate(argv[1], argv[2]) ? 0 : 1;
}
