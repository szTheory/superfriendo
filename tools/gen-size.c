/*
 * gen-size.c - original, deliberately narrow 65816 byte emitter for the size-and-mapping guest images (Phase 55,
 * plan 55-02; SIZE-01, SIZE-02, SIZE-04). Usage: gen-size SPEC OUTPUT_DIR
 *
 * Writes three build-only images into OUTPUT_DIR:
 *   diag-size-3m.sfc         0x300000 bytes: a 3 MiB LoROM image (0x200000 + 0x100000, two distinct powers).
 *   diag-size-3m-copier.sfc  0x300200 bytes: a 512-byte fill prefix followed by the exact base image.
 *   diag-size-shape.sfc      0x380000 bytes: the base image zero-padded to three powers (the shape gate refuses
 *                            before any header read).
 *
 * No assembler, no third-party byte, no commercial content. The spec reader is strict: an unknown, duplicate,
 * invalid or missing key is an error. Every build runs the alias audit: for each tag read the truth offset must hold
 * the tag and every wrong address formula must read a different byte (or land outside the source), else the build
 * exits non-zero with "cart.alias". This emitter is independent of tools/gen-s0.c and tools/gen-cart.c, which this
 * plan does not edit (their ledger hashes must not move).
 *
 * The guest is a minimal native-mode program placed at file 0x0000, the LoROM reset target ($00:8000 maps to file
 * 0x0000). It clears a 16-byte WRAM report at $7E:1F00, reads file 0x108000 through $21:8000 and file 0x208000
 * through $61:8000, compares each against its tag, accumulates failure bits, then writes version 1, the failure
 * bits and 0x600D (pass) or 0xDEAD (any mismatch), and idles. It does not reproduce the S0 PPU/DMA/NMI/IRQ/input
 * report, so it must never be pointed at `s0-guest --expect pass`; the core case is the semantic proof.
 */
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_KEYS 64u
#define CODE_LIMIT 0x1000u /* the guest must stay below the first tag / header so nothing is clobbered */

struct spec {
  uint32_t image_bytes, header_offset, reset_address, map_mode, cartridge_type, rom_size, sram_size, region, fill_byte;
  uint32_t tag_108000, tag_208000, tag_108000_offset, tag_208000_offset, read_108000_addr, read_208000_addr;
  uint32_t copier_prefix_bytes, shape_image_bytes;
  uint32_t report_base, report_version, report_pass_verdict, report_fail_verdict, report_version_offset,
      report_verdict_offset, report_failure_offset, report_scratch_offset;
};

struct key {
  char name[32];
  uint32_t *value;
  uint8_t seen;
};

static void fail(const char *message) { fprintf(stderr, "gen-size: %s\n", message); }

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
  add_key(keys, "fill_byte", &s->fill_byte);
  add_key(keys, "tag_108000", &s->tag_108000);
  add_key(keys, "tag_208000", &s->tag_208000);
  add_key(keys, "tag_108000_offset", &s->tag_108000_offset);
  add_key(keys, "tag_208000_offset", &s->tag_208000_offset);
  add_key(keys, "read_108000_addr", &s->read_108000_addr);
  add_key(keys, "read_208000_addr", &s->read_208000_addr);
  add_key(keys, "copier_prefix_bytes", &s->copier_prefix_bytes);
  add_key(keys, "shape_image_bytes", &s->shape_image_bytes);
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
    fail("cannot open size spec");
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
      fprintf(stderr, "gen-size: malformed spec line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *equals = '\0';
    text = trim(text);
    equals = trim(equals + 1);
    for (i = 0u; i < g_key_count; i++)
      if (strcmp(text, keys[i].name) == 0) break;
    if (i == g_key_count) {
      fprintf(stderr, "gen-size: unknown spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (keys[i].seen != 0u) {
      fprintf(stderr, "gen-size: duplicate spec key on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    if (!parse_number(equals, &value)) {
      fprintf(stderr, "gen-size: invalid spec value on line %lu\n", (unsigned long)line_number);
      fclose(file);
      return 0;
    }
    *keys[i].value = value;
    keys[i].seen = 1u;
  }
  if (ferror(file) || fclose(file) != 0) {
    fail("error reading size spec");
    return 0;
  }
  for (i = 0u; i < g_key_count; i++) {
    if (keys[i].seen == 0u) {
      fprintf(stderr, "gen-size: missing spec key %s\n", keys[i].name);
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
  REJECT(s->image_bytes != 0x300000u, "image size must be the 3 MiB two-power sum (0x300000)");
  REJECT(s->header_offset != 0x7FC0u, "header offset must be the LoROM header");
  REJECT(s->map_mode != 0x20u, "map mode must be the LoROM byte 0x20");
  REJECT(s->reset_address != 0x8000u, "reset address must target the guest entry at $00:8000");
  REJECT(s->cartridge_type != 0u || s->sram_size != 0u, "the size guest carries no coprocessor or SRAM");
  REJECT(s->rom_size != 12u, "ROM size code must be 12 (declared 4 MiB = next power of two of 0x300000)");
  REJECT(s->region > 0xFFu || s->fill_byte > 0xFFu || s->tag_108000 > 0xFFu || s->tag_208000 > 0xFFu,
         "header and tag fields must fit one byte");
  REJECT(s->tag_108000 == s->fill_byte || s->tag_208000 == s->fill_byte || s->tag_108000 == s->tag_208000,
         "tags must be distinct from the fill byte and from each other");
  REJECT(s->read_108000_addr > 0xFFFFFFu || s->read_208000_addr > 0xFFFFFFu, "read address exceeds 24 bits");
  REJECT(s->copier_prefix_bytes != 512u, "copier prefix must be 512 bytes");
  REJECT(s->shape_image_bytes != 0x380000u, "shape image must be the 3.5 MiB three-power size (0x380000)");
  REJECT(s->tag_108000_offset >= s->image_bytes || s->tag_208000_offset >= s->image_bytes, "tag offset outside the image");
  REJECT(s->tag_108000_offset < CODE_LIMIT || s->tag_208000_offset < CODE_LIMIT, "tag offset inside the guest code region");
  REJECT((s->tag_108000_offset >= s->header_offset && s->tag_108000_offset < s->header_offset + 0x40u) ||
             (s->tag_208000_offset >= s->header_offset && s->tag_208000_offset < s->header_offset + 0x40u),
         "tag offset inside the header");
  REJECT(s->report_base > 0x1FFFu || s->report_base + s->report_scratch_offset + 2u > 0x2000u || s->report_scratch_offset < 0x10u,
         "WRAM report bounds exceed the bank-0 mirror");
  REJECT(s->report_version > 0xFFu || s->report_pass_verdict > 0xFFFFu || s->report_fail_verdict > 0xFFFFu,
         "report values exceed their declared widths");
  REJECT(s->report_version_offset != 0u || s->report_verdict_offset != 1u || s->report_failure_offset != 3u,
         "report layout must be the versioned report layout");
  return 1;
}

/* ---- the two-part map, mirrored from c/core/sys.c's snes_map_offset (the generator cannot include the unity TU).
 * For a power of two it is the existing mask; for a two-power sum the larger block sits low and the smaller block
 * repeats to the next power of two. This is the same arithmetic the core's bus applies on every read. ---- */
static uint32_t next_pow2(uint32_t n) {
  uint32_t p = 1u;
  while (p < n) p <<= 1u;
  return p;
}

static uint32_t map_offset(uint32_t index, uint32_t byte_count) {
  uint32_t mapped, low = 1u, high, i;
  if ((byte_count & (byte_count - 1u)) == 0u) return index & (byte_count - 1u);
  mapped = next_pow2(byte_count);
  while ((low << 1u) <= byte_count) low <<= 1u;
  high = byte_count - low;
  i = index & (mapped - 1u);
  if (i < low) return i;
  return low + ((i - low) & (high - 1u));
}

/* The LoROM index formula, verbatim from c/core/bus.inc. */
static uint32_t lorom_index(uint32_t addr24) {
  return (((addr24 >> 16) & 0x7Fu) << 15) | (addr24 & 0x7FFFu);
}

/* ---- byte emitter ---- */

struct emitter {
  uint8_t *image;
  uint32_t pc;
  uint32_t limit;
  int overflow;
};

static void emit8(struct emitter *e, uint32_t b) {
  if (e->pc >= e->limit) {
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

/* The program: native mode, 16-bit accumulator unless noted. No PPU, DMA, NMI, IRQ or APU access. */
static int emit_guest(struct emitter *e, const struct spec *s, uint32_t *idle_address) {
  uint32_t k;
  uint32_t report = 0x7E0000u | s->report_base;
  uint32_t scratch = 0x7E0000u | (s->report_base + s->report_scratch_offset);
  e->pc = 0u;
  e->limit = CODE_LIMIT;
  emit8(e, 0x78u); /* SEI */
  emit8(e, 0x18u); /* CLC */
  emit8(e, 0xFBu); /* XCE: native mode */
  emit8(e, 0xC2u);
  emit8(e, 0x30u); /* REP #$30 */
  emit8(e, 0xA9u);
  emit16(e, 0u); /* LDA #$0000 */
  for (k = 0u; k < 8u; k++) emit_long(e, OP_STA_LONG, report + 2u * k); /* clear the 16-byte report */
  emit_long(e, OP_STA_LONG, scratch);                                   /* failure accumulator = 0 */
  emit8(e, 0xE2u);
  emit8(e, 0x20u); /* SEP #$20: 8-bit accumulator */
  emit_long(e, OP_LDA_LONG, s->read_108000_addr); /* $21:8000 -> index 0x108000 -> file 0x108000 */
  emit8(e, 0xC9u);
  emit8(e, s->tag_108000); /* CMP #tag */
  emit8(e, 0xF0u);
  emit8(e, 0x0Fu); /* BEQ over the 15-byte mismatch block */
  emit8(e, 0xC2u);
  emit8(e, 0x20u); /* REP #$20 */
  emit_long(e, OP_LDA_LONG, scratch);
  emit8(e, 0x09u);
  emit16(e, 1u); /* ORA #bit 0 */
  emit_long(e, OP_STA_LONG, scratch);
  emit8(e, 0xE2u);
  emit8(e, 0x20u); /* SEP #$20 */
  emit_long(e, OP_LDA_LONG, s->read_208000_addr); /* $61:8000 -> index 0x308000 -> file 0x208000 */
  emit8(e, 0xC9u);
  emit8(e, s->tag_208000);
  emit8(e, 0xF0u);
  emit8(e, 0x0Fu);
  emit8(e, 0xC2u);
  emit8(e, 0x20u);
  emit_long(e, OP_LDA_LONG, scratch);
  emit8(e, 0x09u);
  emit16(e, 2u); /* ORA #bit 1 */
  emit_long(e, OP_STA_LONG, scratch);
  emit8(e, 0xE2u);
  emit8(e, 0x20u);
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

static void write_u16le(uint8_t *image, uint32_t off, uint32_t v) {
  image[off] = (uint8_t)(v & 0xFFu);
  image[off + 1u] = (uint8_t)((v >> 8) & 0xFFu);
}

/*
 * Checksum pair over the normalized next_pow2 view (SIZE-01/SIZE-02). The SNES checksum is defined as if the ROM
 * were a power of two, so a two-power-sum source sums its mapped view: complement = checksum xor 0xFFFF. The pair
 * fields are preset to 0xFFFF/0x0000 before the sum, exactly as tools/gen-cart.c does for a power-of-two image.
 */
static void put_checksum_pair(uint8_t *image, const struct spec *s) {
  uint32_t mapped = next_pow2(s->image_bytes);
  uint32_t sum = 0u;
  uint32_t checksum;
  uint32_t i;
  write_u16le(image, s->header_offset + 0x1Cu, 0xFFFFu);
  write_u16le(image, s->header_offset + 0x1Eu, 0x0000u);
  for (i = 0u; i < mapped; i++) sum += image[map_offset(i, s->image_bytes)];
  checksum = sum & 0xFFFFu;
  write_u16le(image, s->header_offset + 0x1Cu, checksum ^ 0xFFFFu);
  write_u16le(image, s->header_offset + 0x1Eu, checksum);
}

/*
 * Alias audit (SIZE-02, T-55-06): for each tag read, compute the truth offset with this generator's two-part map,
 * assert the spec's tag sits there, and assert every wrong formula reads a different byte (or lands outside the
 * source, where it reads no source byte) unless it lands on the same offset. The wrong formulas: the naive
 * index & (byte_count - 1), the HiROM formula, the unmasked 15-bit shift, and the bank-ignoring fallback. The
 * discriminator read must not be aliased by the naive mask; the top-mirror read is where the naive mask does land on
 * the same byte, and its tag proves the second half of the mapped view returns a real source byte.
 */
static int alias_audit(const struct spec *s, const uint8_t *img) {
  uint32_t addr[2];
  uint32_t tag[2];
  uint32_t want_offset[2];
  uint32_t truth[2];
  uint32_t i, j;
  addr[0] = s->read_108000_addr;
  tag[0] = s->tag_108000;
  want_offset[0] = s->tag_108000_offset;
  addr[1] = s->read_208000_addr;
  tag[1] = s->tag_208000;
  want_offset[1] = s->tag_208000_offset;
  for (i = 0u; i < 2u; i++) {
    uint32_t bank = addr[i] >> 16;
    uint32_t off = addr[i] & 0xFFFFu;
    uint32_t index = lorom_index(addr[i]);
    uint32_t mask = s->image_bytes - 1u;
    uint32_t alt[4];
    truth[i] = map_offset(index, s->image_bytes);
    if (truth[i] != want_offset[i]) {
      fprintf(stderr, "gen-size: cart.alias read %u maps to file 0x%06x, spec says 0x%06x\n", (unsigned)i, (unsigned)truth[i],
              (unsigned)want_offset[i]);
      return 0;
    }
    if (img[truth[i]] != tag[i]) {
      fprintf(stderr, "gen-size: cart.alias read %u truth offset does not hold its tag\n", (unsigned)i);
      return 0;
    }
    alt[0] = index & mask;                                  /* the naive mask */
    alt[1] = ((bank & 0x3Fu) << 16) | off;                  /* the HiROM formula */
    alt[2] = ((bank & 0x7Fu) << 15) | off;                  /* the unmasked 15-bit shift */
    alt[3] = off & mask;                                    /* the bank-ignoring fallback */
    for (j = 0u; j < 4u; j++) {
      if (alt[j] == truth[i]) continue;
      if (alt[j] < s->image_bytes && img[alt[j]] == tag[i]) {
        fprintf(stderr, "gen-size: cart.alias read %u alternative %u reads the expected tag\n", (unsigned)i, (unsigned)j);
        return 0;
      }
    }
  }
  /* The discriminator read (0x108000) must be distinguishable from the naive mask, which lands on file 0x008000. */
  if (truth[0] == (lorom_index(addr[0]) & (s->image_bytes - 1u))) {
    fail("cart.alias the naive mask lands on the discriminator offset");
    return 0;
  }
  if (img[lorom_index(addr[0]) & (s->image_bytes - 1u)] == tag[0]) {
    fail("cart.alias the naive mask reads the discriminator tag");
    return 0;
  }
  /* The top-mirror read is where the naive mask lands on the same byte: it cannot discriminate that formula, and its
   * tag must instead prove the second half of the mapped view returns a real byte (not fill, not open bus). */
  if (truth[1] != (lorom_index(addr[1]) & (s->image_bytes - 1u))) {
    fail("cart.alias the top-mirror read unexpectedly discriminates the naive mask");
    return 0;
  }
  if (img[truth[1]] == s->fill_byte) {
    fail("cart.alias the top-mirror tag equals the fill byte");
    return 0;
  }
  return 1;
}

static int make_image(uint8_t *image, const struct spec *s, uint32_t *idle_address) {
  static const char title[] = "XKQ SIZE DIAG";
  struct emitter e;
  uint32_t idle = 0u;
  uint32_t i;
  memset(image, (int)s->fill_byte, s->image_bytes);
  memset(&e, 0, sizeof e);
  e.image = image;
  if (!emit_guest(&e, s, &idle)) {
    fail("guest code exceeds its region");
    return 0;
  }
  image[s->tag_108000_offset] = (uint8_t)s->tag_108000;
  image[s->tag_208000_offset] = (uint8_t)s->tag_208000;
  memset(image + s->header_offset, ' ', 21u);
  memcpy(image + s->header_offset, title, sizeof title - 1u);
  image[s->header_offset + 0x15u] = (uint8_t)s->map_mode;
  image[s->header_offset + 0x16u] = (uint8_t)s->cartridge_type;
  image[s->header_offset + 0x17u] = (uint8_t)s->rom_size;
  image[s->header_offset + 0x18u] = (uint8_t)s->sram_size;
  image[s->header_offset + 0x19u] = (uint8_t)s->region;
  image[s->header_offset + 0x1Au] = 0u;
  image[s->header_offset + 0x1Bu] = 0u;
  /* Every vector word points at the guest's idle loop (file idle is CPU $00:(0x8000 + idle)); reset is the entry. */
  for (i = s->header_offset + 0x20u; i < s->header_offset + 0x40u; i += 2u) write_u16le(image, i, 0x8000u + idle);
  write_u16le(image, s->header_offset + 0x3Cu, s->reset_address);
  put_checksum_pair(image, s);
  *idle_address = idle;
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
  uint8_t *base = NULL;
  uint8_t *copier = NULL;
  uint8_t *shape = NULL;
  uint32_t idle = 0u;
  int ok = 0;
  if (!read_spec(spec_path, &s) || !spec_is_supported(&s)) return 0;
  base = (uint8_t *)malloc(s.image_bytes);
  copier = (uint8_t *)malloc((size_t)s.image_bytes + s.copier_prefix_bytes);
  shape = (uint8_t *)malloc(s.shape_image_bytes);
  if (base == NULL || copier == NULL || shape == NULL) {
    fail("allocation failed");
    goto done;
  }
  if (!make_image(base, &s, &idle)) goto done;
  if (!alias_audit(&s, base)) goto done;
  /* The copier image: a fill prefix followed by the exact base image. */
  memset(copier, (int)s.fill_byte, s.copier_prefix_bytes);
  memcpy(copier + s.copier_prefix_bytes, base, s.image_bytes);
  /* The shape image: the base image zero-padded to the three-power size. */
  memcpy(shape, base, s.image_bytes);
  memset(shape + s.image_bytes, 0, s.shape_image_bytes - s.image_bytes);
  if (!write_named(directory, "diag-size-3m.sfc", base, s.image_bytes) ||
      !write_named(directory, "diag-size-3m-copier.sfc", copier, (size_t)s.image_bytes + s.copier_prefix_bytes) ||
      !write_named(directory, "diag-size-shape.sfc", shape, s.shape_image_bytes)) {
    fail("cannot write images");
    goto done;
  }
  (void)idle;
  ok = 1;
done:
  free(base);
  free(copier);
  free(shape);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: gen-size SPEC OUTPUT_DIR\n");
    return 2;
  }
  return generate(argv[1], argv[2]) ? 0 : 1;
}
