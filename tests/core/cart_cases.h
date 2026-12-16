/*
 * cart_cases.h - cartridge cases (plan 12-02; prefix cart.). Included once by core_tests.c after snap_cases.h and its
 * helpers (CHECK, case_failf). Images are built in memory by loops (constant non-zero fill, no file, no ledger row).
 * Every expected value is a literal derived by hand from the validate order and the address rows written beside it; the
 * core's own output is never the oracle. The byte-pair helper below is an independent test-side writer of the header
 * complement/checksum words.
 *
 * cart.lorom-validate-pin freezes the acceptance set of the confirmed s0-ntsc-lorom profile (D-02, B1, B5). It was
 * committed and passing on the unmodified validate function BEFORE any line of the core validator changed in Phase 12.
 */

#define CART_FILL 0x55u

/* Independent header writer: complement at +0x1C, checksum at +0x1E, both little endian, xor 0xFFFF. */
static void cart_put_pair(uint8_t *img, uint32_t hdr, uint32_t checksum) {
  uint32_t complement = (checksum ^ 0xFFFFu) & 0xFFFFu;
  img[hdr + 0x1Cu] = (uint8_t)(complement & 0xFFu);
  img[hdr + 0x1Du] = (uint8_t)(complement >> 8);
  img[hdr + 0x1Eu] = (uint8_t)(checksum & 0xFFu);
  img[hdr + 0x1Fu] = (uint8_t)(checksum >> 8);
}

/* A valid header at `hdr` (0x7FC0 LoROM, 0xFFC0 HiROM) inside an image of `count` bytes filled with CART_FILL. */
static void cart_build(uint8_t *img, uint32_t count, uint32_t hdr, uint32_t mode, uint32_t size_code) {
  uint32_t i;
  for (i = 0u; i < count; i++) img[i] = (uint8_t)CART_FILL;
  img[hdr + 0x15u] = (uint8_t)mode;
  img[hdr + 0x16u] = 0u;
  img[hdr + 0x17u] = (uint8_t)size_code;
  img[hdr + 0x18u] = 0u;
  img[hdr + 0x19u] = 1u;
  cart_put_pair(img, hdr, 0x1234u);
  img[hdr + 0x3Cu] = 0x00u; /* reset vector 0x8000 at +0x3C (file 0x7FFC or 0xFFFC) */
  img[hdr + 0x3Du] = 0x80u;
}

/* A copier-prefixed image (SIZE-04): `prefix` fill bytes, then a correctly built image of `count` bytes whose header sits
 * at prefix + hdr. The strip `(size & 0x7FFF) == 0x200` must recover exactly the inner image. */
static void cart_build_copier(uint8_t *img, uint32_t prefix, uint32_t count, uint32_t hdr, uint32_t mode, uint32_t size_code) {
  uint32_t i;
  for (i = 0u; i < prefix; i++) img[i] = (uint8_t)CART_FILL;
  cart_build(img + prefix, count, hdr, mode, size_code);
}

/* Scratch for one pin row: the envelope is filled with 0xA5 before the row and must stay that way on a refusal. */
static void cart_expect_both(superfriendo_core_snes *snes, const uint8_t *rom, uint32_t count, const char *expected, uint32_t row) {
  const char *actual = superfriendo_core_snes_validate(rom, count);
  uint32_t i;
  if ((actual == (const char *)0) != (expected == (const char *)0) ||
      (actual != (const char *)0 && strcmp(actual, expected) != 0))
    case_failf("row %u validate expected %s, got %s", (unsigned)row, expected == (const char *)0 ? "accepted" : expected,
               actual == (const char *)0 ? "accepted" : actual);
  memset(snes, 0xA5, sizeof(*snes));
  actual = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, rom, count);
  if ((actual == (const char *)0) != (expected == (const char *)0) ||
      (actual != (const char *)0 && strcmp(actual, expected) != 0))
    case_failf("row %u power_on expected %s, got %s", (unsigned)row, expected == (const char *)0 ? "accepted" : expected,
               actual == (const char *)0 ? "accepted" : actual);
  if (expected != (const char *)0) {
    for (i = 0u; i < (uint32_t)sizeof(*snes); i++)
      if (((const uint8_t *)snes)[i] != 0xA5u) case_failf("row %u refusal changed the envelope at byte %u", (unsigned)row, (unsigned)i);
  }
}

/* Rows below patch the base header; offsets are file offsets of the base header at 0x7FC0: mode 0x7FD5, type 0x7FD6, size code 0x7FD7, sram 0x7FD8,
 * region 0x7FD9, complement 0x7FDC/0x7FDD, checksum 0x7FDE/0x7FDF, reset 0x7FFC/0x7FFD. Base: mode 0x20, type 0,
 * code 5 (32768), sram 0, region 1, checksum 0x1234 (complement 0xEDCB), reset 0x8000.
 * Order of validate (Phase 55/56): null, too-small (file size), over-cap (file size), copier strip, shape test on the
 * stripped size, header truncated, ambiguity (>= 64 KiB), mode, type, sram, region (class-based: PAL not-ntsc, UNKNOWN
 * ambiguous), reset, checksum marker (metadata: absent / verified / mismatch, never a refusal), declared size (> 12
 * invalid, else mismatch against next_pow2(stripped size)). */
static void case_cart_lorom_validate_pin(void) {
  static const struct {
    uint32_t off;
    uint32_t val;
    const char *expected;
  } one[] = {
      /* map byte: 0x20 and 0x30 accepted; 0x21 0x25 0x31 0x35 refused as mapping-unsupported; others header-missing */
      {0x7FD5u, 0x20u, (const char *)0},
      {0x7FD5u, 0x30u, (const char *)0},
      {0x7FD5u, 0x21u, "snes.mapping-unsupported"},
      {0x7FD5u, 0x25u, "snes.mapping-unsupported"},
      {0x7FD5u, 0x31u, "snes.mapping-unsupported"},
      {0x7FD5u, 0x35u, "snes.mapping-unsupported"},
      {0x7FD5u, 0x00u, "snes.header-missing"},
      {0x7FD5u, 0x22u, "snes.mapping-unsupported"},
      {0x7FD5u, 0x23u, "snes.mapping-unsupported"},
      {0x7FD5u, 0xFFu, "snes.header-missing"},
      /* cartridge type: anything non-zero */
      {0x7FD6u, 0x01u, "snes.cartridge-unsupported"},
      {0x7FD6u, 0x02u, "snes.cartridge-unsupported"},
      {0x7FD6u, 0x03u, "snes.cartridge-unsupported"},
      {0x7FD6u, 0x13u, "snes.cartridge-unsupported"},
      {0x7FD6u, 0xF3u, "snes.cartridge-unsupported"},
      /* SRAM size byte: anything non-zero */
      {0x7FD8u, 0x01u, "snes.sram-unsupported"},
      {0x7FD8u, 0x05u, "snes.sram-unsupported"},
      {0x7FD8u, 0x06u, "snes.sram-unsupported"},
      {0x7FD8u, 0xFFu, "snes.sram-unsupported"},
      /* region: 0x00/0x01/0x0D/0x0F are declared NTSC and accepted; 0x02-0x0C and 0x11 are PAL and refused;
       * 0x0E, 0x10 and 0xFF admit with an inferred NTSC assumption */
      {0x7FD9u, 0x00u, (const char *)0},
      {0x7FD9u, 0x01u, (const char *)0},
      {0x7FD9u, 0x02u, "snes.region-not-ntsc"},
      {0x7FD9u, 0x10u, (const char *)0},
      {0x7FD9u, 0xFFu, (const char *)0},
      /* declared size: code 13 invalid (> 12); codes 4 (16 KiB) and 6 (64 KiB) mismatch the 32 KiB image */
      {0x7FD7u, 0x0Du, "snes.declared-size-invalid"},
      {0x7FD7u, 0x04u, "snes.declared-size-mismatch"},
      {0x7FD7u, 0x06u, "snes.declared-size-mismatch"},
  };
  uint32_t i;
  uint32_t row = 0u;
  uint8_t *img = (uint8_t *)malloc(SUPERFRIENDO_SNES_ROM_MAX_BYTES * 2u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  CHECK(img != NULL && snes != NULL);

  /* base accepted */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  cart_expect_both(snes, img, 0x8000u, (const char *)0, row++);

  /* null buffer */
  cart_expect_both(snes, (const uint8_t *)0, 0x8000u, "snes.null-content", row++);

  /* count-only rows: the refusal precedes every read of the buffer */
  cart_expect_both(snes, img, 0u, "snes.size-too-small", row++);
  cart_expect_both(snes, img, 1u, "snes.size-too-small", row++);
  cart_expect_both(snes, img, 32767u, "snes.size-too-small", row++);
  cart_expect_both(snes, img, 8388608u, "snes.size-over-cap", row++); /* 2 x 4 MiB, buffer is 8 MiB */
  /* SIZE-04: the 512-byte copier prefix is stripped before every size and header gate, so these admit. */
  cart_build_copier(img, 512u, 0x8000u, 0x7FC0u, 0x20u, 5u);
  cart_expect_both(snes, img, 33280u, (const char *)0, row++); /* 32768 + 512 */
  cart_build_copier(img, 512u, 0x10000u, 0x7FC0u, 0x20u, 6u);
  cart_expect_both(snes, img, 66048u, (const char *)0, row++); /* 65536 + 512 */
  cart_build_copier(img, 512u, 0x200000u, 0x7FC0u, 0x20u, 11u);
  cart_expect_both(snes, img, 2097664u, (const char *)0, row++); /* 2097152 + 512 */
  cart_expect_both(snes, img, 40000u, "snes.size-unsupported-shape", row++); /* four powers of two */

  /* one-field patches of the 32 KiB base */
  for (i = 0u; i < (uint32_t)(sizeof(one) / sizeof(one[0])); i++) {
    cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
    img[one[i].off] = (uint8_t)one[i].val;
    cart_expect_both(snes, img, 0x8000u, one[i].expected, row++);
  }

  /* reset vector: 0x7FFF and 0x0000 are below 0x8000, 0x8000 (the base) is accepted */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FFCu] = 0xFFu;
  img[0x7FFDu] = 0x7Fu;
  cart_expect_both(snes, img, 0x8000u, "snes.reset-vector-invalid", row++);
  img[0x7FFCu] = 0x00u;
  img[0x7FFDu] = 0x00u;
  cart_expect_both(snes, img, 0x8000u, "snes.reset-vector-invalid", row++);

  /* checksum pair is metadata (HEADER-01): complement off by one, checksum 0 with complement FFFF, and checksum FFFF with
   * complement 0 all admit; the pair records checksum absent because it is inconsistent or degenerate */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FDCu] = 0xCCu; /* complement 0xEDCC, checksum 0x1234: xor = 0xFFF8 */
  cart_expect_both(snes, img, 0x8000u, (const char *)0, row++);
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  cart_put_pair(img, 0x7FC0u, 0x0000u);
  cart_expect_both(snes, img, 0x8000u, (const char *)0, row++);
  cart_put_pair(img, 0x7FC0u, 0xFFFFu);
  cart_expect_both(snes, img, 0x8000u, (const char *)0, row++);

  /* precedence pairs */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FD6u] = 0x01u;
  img[0x7FD8u] = 0x01u;
  cart_expect_both(snes, img, 0x8000u, "snes.cartridge-unsupported", row++); /* type before sram */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FD5u] = 0x21u;
  img[0x7FD6u] = 0x01u;
  cart_expect_both(snes, img, 0x8000u, "snes.mapping-unsupported", row++); /* mode before type */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FFCu] = 0xFFu;
  img[0x7FFDu] = 0x7Fu;
  img[0x7FDCu] = 0xCCu;
  cart_expect_both(snes, img, 0x8000u, "snes.reset-vector-invalid", row++); /* reset before checksum */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FD9u] = 0x02u;
  img[0x7FFCu] = 0xFFu;
  img[0x7FFDu] = 0x7Fu;
  cart_expect_both(snes, img, 0x8000u, "snes.region-not-ntsc", row++); /* region before reset */

  /* 64 KiB: two valid LoROM-looking headers are ambiguous; the twin with only the first header is accepted */
  cart_build(img, 0x10000u, 0x7FC0u, 0x20u, 6u);
  cart_expect_both(snes, img, 0x10000u, (const char *)0, row++);
  for (i = 0u; i < 0x40u; i++) img[0xFFC0u + i] = img[0x7FC0u + i];
  cart_expect_both(snes, img, 0x10000u, "snes.header-ambiguous", row++);

  /* 64 KiB with a valid HiROM-shaped header at 0xFFC0 (map 0x21) and zero at 0x7FD5: the structural HiROM probe sees the
   * sane 0xFFC0 header (mode, type, sram, size code and reset), so the LoROM profile refuses the mismatch, not a missing
   * header */
  cart_build(img, 0x10000u, 0xFFC0u, 0x21u, 6u);
  img[0x7FD5u] = 0x00u;
  cart_expect_both(snes, img, 0x10000u, "snes.mapping-profile-mismatch", row++);

  /* at least 40 images were exercised (the count is hand-derived: 1 + 1 + 8 + 27 + 2 + 3 + 4 + 2 + 1 = 49 rows) */
  CHECK(row == 49u);
  free(snes);
  free(img);
}

/* ---- Task 1 tracer: one HiROM row end to end (cart block, tag, bus translation, peek) ---- */

static uint32_t cart_peek_byte(superfriendo_core_snes *snes, uint32_t addr24) {
  return SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(&snes->state, addr24));
}

/* Hand-derived: HiROM $C1:0100 is bank 0xC1 & 0x3F = 1, offset 0x0100, file index (1 << 16) | 0x0100 = 0x010100. The tag
 * sits at that literal file offset; the alias alternatives (bank << 15, mask 0x1F, the LoROM formula) read other bytes. */
static void case_cart_hirom_tracer(void) {
  const uint32_t count = 4194304u;
  uint8_t *img = (uint8_t *)malloc(count);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  uint32_t i;
  CHECK(img != NULL && snes != NULL);
  cart_build(img, count, 0xFFC0u, 0x21u, 12u);
  img[0x010100u] = 0xA1u;
  img[0x010101u] = 0xB2u;
  img[0x010102u] = 0xC3u;
  img[0x010103u] = 0xD4u;
  CHECK(superfriendo_core_snes_validate_cart(img, count, 1u, 0u) == (const char *)0);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, count, 1u, 0u) == (const char *)0);
  CHECK(cart_peek_byte(snes, 0xC10100u) == 0xA1u);
  CHECK(cart_peek_byte(snes, 0xC10101u) == 0xB2u);
  CHECK(cart_peek_byte(snes, 0xC10102u) == 0xC3u);
  CHECK(cart_peek_byte(snes, 0xC10103u) == 0xD4u);
  CHECK(cart_peek_byte(snes, 0xC10104u) == CART_FILL);
  /* twin: the same image has no LoROM header at 0x7FC0; the structural HiROM probe at 0xFFC0 sees the sane header and the
   * LoROM profile refuses it as a mapping profile mismatch */
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(strcmp(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, count, 0u, 0u), "snes.mapping-profile-mismatch") == 0);
  for (i = 0u; i < (uint32_t)sizeof(*snes); i++) CHECK(((const uint8_t *)snes)[i] == 0xA5u);
  free(snes);
  free(img);
}

/* ---- Task 2: peek tables, map twins, validate twins, power-on fields, snapshot gate ---- */

static void cart_stamp(uint8_t *img, uint32_t file_off, const uint8_t *tag, uint32_t n) {
  uint32_t i;
  for (i = 0u; i < n; i++) img[file_off + i] = tag[i];
}

/* Reads n bytes at bank:off through the checked peek and compares them with the literal tag. */
static void cart_expect_peek(superfriendo_core_snes *snes, uint32_t bank, uint32_t off, const uint8_t *tag, uint32_t n, uint32_t row) {
  uint32_t i;
  for (i = 0u; i < n; i++) {
    uint32_t got = cart_peek_byte(snes, (bank << 16) | (off + i));
    if (got != tag[i])
      case_failf("row %u $%02X:%04X+%u expected %02X got %02X", (unsigned)row, (unsigned)bank, (unsigned)off, (unsigned)i,
                 (unsigned)tag[i], (unsigned)got);
  }
}

/* Alias audit (R2): the expected byte differs from the byte that a << 15 bank shift, a 0x1F bank mask or the LoROM formula
 * would read at the same address, unless that alternative lands on the true file offset (then it cannot tell). */
static void cart_alias_audit(const uint8_t *img, uint32_t count, uint32_t bank, uint32_t off, uint32_t file_off,
                             const uint8_t *tag, uint32_t n, uint32_t row) {
  uint32_t i;
  for (i = 0u; i < n; i++) {
    uint32_t o = off + i;
    uint32_t alt[3];
    uint32_t k;
    alt[0] = (((bank & 0x3Fu) << 15) | o) & (count - 1u);
    alt[1] = (((bank & 0x1Fu) << 16) | o) & (count - 1u);
    alt[2] = (((bank & 0x7Fu) << 15) | (o & 0x7FFFu)) & (count - 1u);
    for (k = 0u; k < 3u; k++) {
      if (alt[k] == file_off + i) continue;
      if (img[alt[k]] == tag[i]) case_failf("row %u alias alternative %u reads the expected byte at +%u", (unsigned)row, (unsigned)k, (unsigned)i);
    }
  }
}

static void case_cart_hirom_peek_table(void) {
  static const uint8_t t_c0[4] = {0x11u, 0x12u, 0x13u, 0x14u};
  static const uint8_t t_c1[4] = {0x21u, 0x22u, 0x23u, 0x24u};
  static const uint8_t t_ff[1] = {0x31u};
  static const uint8_t t_40[4] = {0x41u, 0x42u, 0x43u, 0x44u};
  static const uint8_t t_7d[1] = {0x51u};
  static const uint8_t t_bf[4] = {0x61u, 0x62u, 0x63u, 0x64u};
  static const uint8_t t_vec[2] = {0x00u, 0x80u}; /* the reset vector bytes the header writer put at file 0xFFFC */
  static const uint8_t t_7dl[1] = {0xD1u}; /* $7D:0100, file 0x3D0100 (low half of the last ROM bank before WRAM, F-A2) */
  static const uint8_t t_fel[1] = {0xE2u}; /* $FE:0100, file 0x3E0100 (F-A2) */
  static const struct {
    uint32_t bank, off, n, file;
    const uint8_t *tag;
  } rows[] = {
      {0xC0u, 0x8100u, 4u, 0x008100u, t_c0}, {0xC1u, 0x0100u, 4u, 0x010100u, t_c1}, {0xFFu, 0xFFFFu, 1u, 0x3FFFFFu, t_ff},
      {0x40u, 0x0100u, 4u, 0x000100u, t_40}, {0x7Du, 0xFFFFu, 1u, 0x3DFFFFu, t_7d}, {0x00u, 0x8100u, 4u, 0x008100u, t_c0},
      {0x3Fu, 0xFFFFu, 1u, 0x3FFFFFu, t_ff}, {0x80u, 0x8100u, 4u, 0x008100u, t_c0}, {0xBFu, 0x8000u, 4u, 0x3F8000u, t_bf},
      {0x00u, 0xFFFCu, 2u, 0x00FFFCu, t_vec}, {0x7Du, 0x0100u, 1u, 0x3D0100u, t_7dl}, {0xFEu, 0x0100u, 1u, 0x3E0100u, t_fel},
  };
  const uint32_t count = 4194304u;
  uint8_t *img = (uint8_t *)malloc(count);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  uint32_t r;
  CHECK(img != NULL && snes != NULL);
  cart_build(img, count, 0xFFC0u, 0x21u, 12u);
  for (r = 0u; r < 12u; r++)
    if (rows[r].tag != t_vec) cart_stamp(img, rows[r].file, rows[r].tag, rows[r].n);
  for (r = 0u; r < 12u; r++) cart_alias_audit(img, count, rows[r].bank, rows[r].off, rows[r].file, rows[r].tag, rows[r].n, r);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, count, 1u, 0u) == (const char *)0);
  for (r = 0u; r < 12u; r++) cart_expect_peek(snes, rows[r].bank, rows[r].off, rows[r].tag, rows[r].n, r);
  /* $01:0100 is the WRAM mirror of $00:0100 (the ROM tag at file 0x010100 is not visible there); $7E:8100 is WRAM 0x8100 */
  snes->state.wram[0x0100] = 0x9Cu;
  snes->state.wram[0x8100] = 0x9Du;
  CHECK(cart_peek_byte(snes, 0x010100u) == 0x9Cu);
  CHECK(cart_peek_byte(snes, 0x7E8100u) == 0x9Du);
  CHECK(cart_peek_byte(snes, 0x000100u) == 0x9Cu);
  /* F-A1: the whole of $7E and $7F is work RAM, never ROM. The ROM index of $7E:8000 is 0x3E8000 (fill), of $7F:8000 0x3F8000
   * (tag 61 from row 8) and of $7F:FFFF 0x3FFFFF (tag 31 from row 2); the WRAM bytes below differ from each of them.
   * $7E:xxxx is wram[xxxx], $7F:xxxx is wram[0x10000 + xxxx]. */
  snes->state.wram[0x8000] = 0xE1u;
  snes->state.wram[0x18000] = 0xF1u;
  snes->state.wram[0x1FFFF] = 0xF2u;
  CHECK(cart_peek_byte(snes, 0x7E8000u) == 0xE1u);
  CHECK(cart_peek_byte(snes, 0x7F8000u) == 0xF1u);
  CHECK(cart_peek_byte(snes, 0x7FFFFFu) == 0xF2u);
  free(snes);
  free(img);
}

static void case_cart_hirom_peek_128k(void) {
  static const uint8_t t_a[4] = {0x71u, 0x72u, 0x73u, 0x74u}; /* file 0x000100 */
  static const uint8_t t_b[4] = {0x81u, 0x82u, 0x83u, 0x84u}; /* file 0x018100 */
  static const uint8_t t_c[4] = {0x91u, 0x92u, 0x93u, 0x94u}; /* file 0x008100 */
  const uint32_t count = 131072u;
  uint8_t *img = (uint8_t *)malloc(count);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  CHECK(img != NULL && snes != NULL);
  cart_build(img, count, 0xFFC0u, 0x21u, 7u);
  cart_stamp(img, 0x000100u, t_a, 4u);
  cart_stamp(img, 0x018100u, t_b, 4u);
  cart_stamp(img, 0x008100u, t_c, 4u);
  /* mask 0x1FFFF: $C2:0100 = (2<<16)|0x0100 = 0x20100 -> 0x00100; $C3:8100 = 0x38100 -> 0x18100; $42:8100 = 0x28100 -> 0x08100 */
  cart_alias_audit(img, count, 0xC2u, 0x0100u, 0x000100u, t_a, 4u, 0u);
  cart_alias_audit(img, count, 0xC3u, 0x8100u, 0x018100u, t_b, 4u, 1u);
  cart_alias_audit(img, count, 0x42u, 0x8100u, 0x008100u, t_c, 4u, 2u);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, count, 1u, 0u) == (const char *)0);
  cart_expect_peek(snes, 0xC2u, 0x0100u, t_a, 4u, 0u);
  cart_expect_peek(snes, 0xC3u, 0x8100u, t_b, 4u, 1u);
  cart_expect_peek(snes, 0x42u, 0x8100u, t_c, 4u, 2u);
  free(snes);
  free(img);
}

/* A 64 KiB image with a valid LoROM header at 0x7FC0 (size code 6). Tag L at file 0x8100, tag H at file 0x0100. */
static void cart_build_lorom64(uint8_t *img, const uint8_t *l, const uint8_t *h) {
  cart_build(img, 0x10000u, 0x7FC0u, 0x20u, 6u);
  cart_stamp(img, 0x8100u, l, 4u);
  cart_stamp(img, 0x0100u, h, 4u);
}

static void case_cart_lorom_map_unchanged(void) {
  static const uint8_t t_a[4] = {0xA1u, 0xA2u, 0xA3u, 0xA4u};
  static const uint8_t t_b[4] = {0xB1u, 0xB2u, 0xB3u, 0xB4u};
  static const uint8_t t_l[4] = {0xC1u, 0xC2u, 0xC3u, 0xC4u};
  static const uint8_t t_h[4] = {0xD1u, 0xD2u, 0xD3u, 0xD4u};
  uint8_t *img = (uint8_t *)malloc(0x10000u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  CHECK(img != NULL && snes != NULL);
  /* 32 KiB LoROM: $C0:8000 -> ((0xC0 & 0x7F) << 15 | 0) & 0x7FFF = file 0x0000; $C0:FFC0 and $00:FFC0 -> file 0x7FC0 */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  cart_stamp(img, 0x0000u, t_a, 4u);
  cart_stamp(img, 0x7FC0u, t_b, 4u);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, 0x8000u, 0u, 0u) == (const char *)0);
  cart_expect_peek(snes, 0xC0u, 0x8000u, t_a, 4u, 0u);
  cart_expect_peek(snes, 0xC0u, 0xFFC0u, t_b, 4u, 1u);
  cart_expect_peek(snes, 0x00u, 0xFFC0u, t_b, 4u, 2u);
  CHECK(cart_peek_byte(snes, 0xC0FFD5u) == 0x20u); /* the map byte at file 0x7FD5 */
  /* the wrapper path (LoROM, no battery) lands in the same place */
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, img, 0x8000u) == (const char *)0);
  cart_expect_peek(snes, 0xC0u, 0x8000u, t_a, 4u, 3u);
  CHECK(snes->cart.mapping == 0u && snes->cart.sram_allowed == 0u && snes->cart.sram_size == 0u);
  /* 64 KiB LoROM-valid image: $C1:0100 is ((0x41 << 15) | 0x100) & 0xFFFF = file 0x8100 (tag L) under the LoROM formula;
   * the HiROM formula would read file 0x0100 (tag H). Same bytes, only the mapping tag changes. */
  cart_build_lorom64(img, t_l, t_h);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, 0x10000u, 0u, 0u) == (const char *)0);
  cart_expect_peek(snes, 0xC1u, 0x0100u, t_l, 4u, 4u);
  snes->cart.mapping = 1u; /* test-side poke: the tag selects the formula, the bytes stay the same */
  cart_expect_peek(snes, 0xC1u, 0x0100u, t_h, 4u, 5u);
  snes->cart.mapping = 0u;
  cart_expect_peek(snes, 0xC1u, 0x0100u, t_l, 4u, 6u);
  free(snes);
  free(img);
}

static void case_cart_hirom_validate_accept(void) {
  static const struct {
    uint32_t off;
    uint32_t val;
    const char *expected;
  } one[] = {
      /* each row is the accepted 64 KiB HiROM base (map 0x21, size code 6, header at 0xFFC0) with exactly one byte changed */
      {0xFFD5u, 0x31u, (const char *)0},
      {0xFFD5u, 0x25u, "snes.mapping-unsupported"},
      {0xFFD5u, 0x35u, "snes.mapping-unsupported"},
      {0xFFD5u, 0x22u, "snes.mapping-unsupported"}, /* S-DD1 (HEADER-04) */
      {0xFFD5u, 0x23u, "snes.mapping-unsupported"}, /* SA-1 */
      {0xFFD5u, 0x2Au, "snes.mapping-unsupported"}, /* SPC7110 */
      {0xFFD5u, 0x20u, "snes.mapping-profile-mismatch"},
      {0xFFD5u, 0x30u, "snes.mapping-profile-mismatch"},
      {0xFFD5u, 0x00u, "snes.header-missing"},
      {0xFFD6u, 0x01u, "snes.cartridge-unsupported"},
      {0xFFD8u, 0x01u, "snes.sram-unsupported"},
      {0xFFD7u, 0x05u, "snes.declared-size-mismatch"},
      {0xFFD7u, 0x0Du, "snes.declared-size-invalid"},
      {0xFFDCu, 0xCCu, (const char *)0}, /* complement 0xEDCC against checksum 0x1234: xor 0xFFF8, metadata -> checksum absent */
      {0xFFFDu, 0x7Fu, "snes.reset-vector-invalid"}, /* reset 0x7F00 */
      {0xFFD9u, 0x02u, "snes.region-not-ntsc"},
      {0xFFD9u, 0x0Du, (const char *)0}, /* declared NTSC above 0x01: the HiROM twin of the LoROM declared arm */
      {0xFFD9u, 0xFFu, (const char *)0}, /* assumed NTSC: admits with an inferred region source */
  };
  static const uint32_t sizes[3] = {0x10000u, 0x20000u, 0x400000u};
  static const uint32_t codes[3] = {6u, 7u, 12u};
  static const uint32_t modes[2] = {0x21u, 0x31u};
  uint8_t *img = (uint8_t *)malloc(SUPERFRIENDO_SNES_ROM_MAX_BYTES);
  uint32_t i;
  uint32_t m;
  uint32_t z;
  uint32_t n = 0u;
  CHECK(img != NULL);
  /* accepted: both modes at every size; the (1, 1) combination is refused on the otherwise accepted image (D-05) */
  for (z = 0u; z < 3u; z++) {
    for (m = 0u; m < 2u; m++) {
      cart_build(img, sizes[z], 0xFFC0u, modes[m], codes[z]);
      CHECK(superfriendo_core_snes_validate_cart(img, sizes[z], 1u, 0u) == (const char *)0);
      CHECK(strcmp(superfriendo_core_snes_validate_cart(img, sizes[z], 1u, 1u), "snes.sram-unsupported") == 0);
      n++;
    }
  }
  CHECK(n == 6u);
  /* one-field twins of the 64 KiB base */
  for (i = 0u; i < (uint32_t)(sizeof(one) / sizeof(one[0])); i++) {
    const char *got;
    cart_build(img, 0x10000u, 0xFFC0u, 0x21u, 6u);
    img[one[i].off] = (uint8_t)one[i].val;
    got = superfriendo_core_snes_validate_cart(img, 0x10000u, 1u, 0u);
    if ((got == (const char *)0) != (one[i].expected == (const char *)0) ||
        (got != (const char *)0 && strcmp(got, one[i].expected) != 0))
      case_failf("twin %u expected %s got %s", (unsigned)i, one[i].expected == (const char *)0 ? "accepted" : one[i].expected,
                 got == (const char *)0 ? "accepted" : got);
  }
  /* decoy: a valid LoROM-looking header at 0x7FC0 next to the valid HiROM header; the twin without it is accepted */
  cart_build(img, 0x10000u, 0xFFC0u, 0x21u, 6u);
  CHECK(superfriendo_core_snes_validate_cart(img, 0x10000u, 1u, 0u) == (const char *)0);
  for (i = 0u; i < 0x40u; i++) img[0x7FC0u + i] = img[0xFFC0u + i];
  img[0x7FD5u] = 0x20u;
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x10000u, 1u, 0u), "snes.header-ambiguous") == 0);
  /* a LoROM image (64 KiB, valid header at 0x7FC0) under the HiROM profile is a profile mismatch; the same image is accepted
   * under the LoROM profile (the id exists only in this direction) */
  cart_build(img, 0x10000u, 0x7FC0u, 0x20u, 6u);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x10000u, 1u, 0u), "snes.mapping-profile-mismatch") == 0);
  CHECK(superfriendo_core_snes_validate_cart(img, 0x10000u, 0u, 0u) == (const char *)0);
  /* 32 KiB: no room for a header at 0xFFC0 */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x8000u, 1u, 0u), "snes.header-truncated") == 0);
  /* the existing generated 32 KiB diagnostic image is pinned too */
  {
    uint32_t diag_bytes = 0u;
    uint8_t *diag = load_s0_image("diag-s0-pass.sfc", &diag_bytes);
    CHECK(diag != NULL && diag_bytes == 0x8000u);
    CHECK(strcmp(superfriendo_core_snes_validate_cart(diag, diag_bytes, 1u, 0u), "snes.header-truncated") == 0);
    CHECK(superfriendo_core_snes_validate_cart(diag, diag_bytes, 0u, 0u) == (const char *)0);
    free(diag);
  }
  /* size rules and the null buffer come first under the HiROM profile too */
  CHECK(strcmp(superfriendo_core_snes_validate_cart((const uint8_t *)0, 0x10000u, 1u, 0u), "snes.null-content") == 0);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 40000u, 1u, 0u), "snes.size-unsupported-shape") == 0);
  cart_build_copier(img, 512u, 0x10000u, 0xFFC0u, 0x21u, 6u); /* SIZE-04: 64 KiB HiROM content behind a copier prefix */
  CHECK(superfriendo_core_snes_validate_cart(img, 0x10200u, 1u, 0u) == (const char *)0);
  /* the unreachable-by-facade combinations */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  /* plan 12-04 supersedes the 12-02 interim answer for (0, 1): the battery profile accepts a no-SRAM image (the (1, 1) rows above are unchanged) */
  CHECK(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 1u) == (const char *)0);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x8000u, 2u, 0u), "snes.mapping-unsupported") == 0);
  free(img);
}

static void case_cart_power_on_cart_fields(void) {
  static const uint8_t t_l[4] = {0xC1u, 0xC2u, 0xC3u, 0xC4u};
  static const uint8_t t_h[4] = {0xD1u, 0xD2u, 0xD3u, 0xD4u};
  uint8_t *himg = (uint8_t *)malloc(0x10000u);
  uint8_t *limg = (uint8_t *)malloc(0x10000u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  uint32_t i;
  CHECK(himg != NULL && limg != NULL && snes != NULL);
  cart_build(himg, 0x10000u, 0xFFC0u, 0x21u, 6u);
  cart_stamp(himg, 0x0100u, t_h, 4u);
  cart_build_lorom64(limg, t_l, t_h);
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, himg, 0x10000u, 1u, 0u) == (const char *)0);
  CHECK(snes->cart.mapping == 1u && snes->cart.sram_allowed == 0u && snes->cart.sram_size == 0u && snes->cart.reserved == 0u);
  for (i = 0u; i < SUPERFRIENDO_SNES_SRAM_MAX_BYTES; i++) CHECK(snes->cart.sram[i] == 0u); /* the whole array, from 0xA5 garbage */
  cart_expect_peek(snes, 0xC1u, 0x0100u, t_h, 4u, 0u);
  /* dirty every byte, then reload with the LoROM profile: all zero again, mapping back to LoROM, LoROM formula in effect */
  for (i = 0u; i < SUPERFRIENDO_SNES_SRAM_MAX_BYTES; i++) snes->cart.sram[i] = 0xFFu;
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, limg, 0x10000u, 0u, 0u) == (const char *)0);
  CHECK(snes->cart.mapping == 0u && snes->cart.sram_allowed == 0u && snes->cart.sram_size == 0u);
  for (i = 0u; i < SUPERFRIENDO_SNES_SRAM_MAX_BYTES; i++) CHECK(snes->cart.sram[i] == 0u);
  cart_expect_peek(snes, 0xC1u, 0x0100u, t_l, 4u, 1u);
  /* a refusal under the other profile leaves the whole envelope unchanged, cart block included */
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(strcmp(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, limg, 0x10000u, 1u, 0u), "snes.mapping-profile-mismatch") == 0);
  for (i = 0u; i < (uint32_t)sizeof(*snes); i++) CHECK(((const uint8_t *)snes)[i] == 0xA5u);
  CHECK(strcmp(superfriendo_core_snes_power_on_cart((superfriendo_core_snes *)0, 1u, himg, 0x10000u, 1u, 0u), "snes.null-envelope") == 0);
  free(snes);
  free(limg);
  free(himg);
}

/* Case cart.admit-descriptor (Phase 53, ADMIT-01): the one admission decision writes the descriptor field by field on
 * acceptance, leaves it byte-identical on a refusal, and is the path power_on_cart stores into the envelope. The
 * (mapping == 0, sram_allowed == 2) dispatch is the branch no earlier case exercised: the single
 * (mapping != 1u || sram_allowed > 1u) gate must still refuse it through both entry points. */
static void case_cart_admit_descriptor(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(*snes));
  superfriendo_core_admission desc;
  uint32_t i;
  CHECK(img != NULL && snes != NULL);
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  /* accepted: every field written, sources declared, and the markers from the validator. cart_build writes the pair
   * 0x1234/0xEDCB, which does not match the folded sum over this CART_FILL image (hand-derived fold 0x7EFD), so the
   * checksum state is mismatch (2); the declared path records header present (0) and leaves the scores at 0. */
  memset(&desc, 0xA5, sizeof(desc));
  CHECK(superfriendo_core_snes_admit(img, 0x8000u, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.source_bytes == 0x8000u && desc.mapped_bytes == 0x8000u && desc.mapping == 0u);
  CHECK(desc.mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED &&
        desc.region_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED &&
        desc.size_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED);
  CHECK(desc.reserved[0] == 2u && desc.reserved[1] == 0u && desc.reserved[2] == 0u && desc.reserved[3] == 0u);
  /* refused: the descriptor is byte-identical (a refusal changes nothing) */
  memset(&desc, 0xA5, sizeof(desc));
  CHECK(strcmp(superfriendo_core_snes_admit(img, 40000u, 0u, 0u, &desc), "snes.size-unsupported-shape") == 0);
  for (i = 0u; i < (uint32_t)sizeof(desc); i++) CHECK(((const uint8_t *)&desc)[i] == 0xA5u);
  /* power_on_cart stores the same descriptor in the envelope */
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, 0x8000u, 0u, 0u) == (const char *)0);
  CHECK(snes->cart.admit.source_bytes == 0x8000u && snes->cart.admit.mapped_bytes == 0x8000u &&
        snes->cart.admit.mapping == 0u && snes->cart.admit.mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED &&
        snes->cart.admit.region_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED &&
        snes->cart.admit.size_source == SUPERFRIENDO_ADMISSION_SOURCE_DECLARED);
  CHECK(snes->cart.admit.reserved[0] == 2u && snes->cart.admit.reserved[1] == 0u && snes->cart.admit.reserved[2] == 0u &&
        snes->cart.admit.reserved[3] == 0u);
  /* a refused power-on leaves the whole envelope byte-identical, descriptor included */
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(strcmp(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, 40000u, 0u, 0u),
               "snes.size-unsupported-shape") == 0);
  for (i = 0u; i < (uint32_t)sizeof(*snes); i++) CHECK(((const uint8_t *)snes)[i] == 0xA5u);
  /* (mapping == 0, sram_allowed == 2): refused by the single dispatch gate through both entry points, descriptor untouched */
  memset(&desc, 0xA5, sizeof(desc));
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 2u), "snes.mapping-unsupported") == 0);
  CHECK(strcmp(superfriendo_core_snes_admit(img, 0x8000u, 0u, 2u, &desc), "snes.mapping-unsupported") == 0);
  for (i = 0u; i < (uint32_t)sizeof(desc); i++) CHECK(((const uint8_t *)&desc)[i] == 0xA5u);
  free(snes);
  free(img);
}

static void case_cart_snapshot_gate(void) {
  uint8_t *limg = (uint8_t *)malloc(0x8000u);
  uint8_t *himg = (uint8_t *)malloc(0x10000u);
  uint8_t *dst = (uint8_t *)malloc(SUPERFRIENDO_SNAPSHOT_BYTES);
  superfriendo_core_snes *ls = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_snes *hs = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  const char *why = (const char *)0;
  uint32_t advanced = 7u;
  uint32_t audio = 7u;
  uint64_t delta = 7u;
  uint32_t i;
  CHECK(limg != NULL && himg != NULL && dst != NULL && ls != NULL && hs != NULL);
  cart_build(limg, 0x8000u, 0x7FC0u, 0x20u, 5u);
  cart_build(himg, 0x10000u, 0xFFC0u, 0x21u, 6u);
  CHECK(superfriendo_core_snes_power_on(ls, 0x0123456789ABCDEFULL, limg, 0x8000u) == (const char *)0);
  CHECK(superfriendo_core_snes_power_on_cart(hs, 0x0123456789ABCDEFULL, himg, 0x10000u, 1u, 0u) == (const char *)0);
  CHECK(superfriendo_core_snes_snapshot_refusal(ls) == (const char *)0);
  CHECK(strcmp(superfriendo_core_snes_snapshot_refusal(hs), "snapshot.profile") == 0);
  CHECK(strcmp(superfriendo_core_snes_snapshot_refusal((const superfriendo_core_snes *)0), "snapshot.profile") == 0);
  CHECK(superfriendo_core_snes_snapshot_write(ls, 0u, 0u, 0u, dst, SUPERFRIENDO_SNAPSHOT_BYTES, &why) == SUPERFRIENDO_SNAPSHOT_BYTES);
  why = (const char *)0;
  CHECK(superfriendo_core_snes_snapshot_write(hs, 0u, 0u, 0u, dst, SUPERFRIENDO_SNAPSHOT_BYTES, &why) == 0u);
  CHECK(why != (const char *)0 && strcmp(why, "snapshot.profile") == 0);
  /* a LoROM snapshot (dst still holds it) restores into the LoROM machine but is refused by the HiROM machine, untouched */
  CHECK(superfriendo_core_snes_snapshot_restore(ls, dst, SUPERFRIENDO_SNAPSHOT_BYTES, &advanced, &audio, &delta) == (const char *)0);
  memset(hs, 0xA5, sizeof(*hs));
  advanced = 7u;
  why = superfriendo_core_snes_snapshot_restore(hs, dst, SUPERFRIENDO_SNAPSHOT_BYTES, &advanced, &audio, &delta);
  CHECK(why != (const char *)0 && strcmp(why, "snapshot.profile") == 0);
  CHECK(advanced == 7u);
  CHECK(hs->cart.mapping == 0xA5A5A5A5u);
  for (i = 0u; i < (uint32_t)sizeof(*hs); i++) CHECK(((const uint8_t *)hs)[i] == 0xA5u);
  free(hs);
  free(ls);
  free(dst);
  free(himg);
  free(limg);
}

/* ---- plan 12-03: the generated HiROM guest through the core (images from CHECK_OUT/fixtures/cart-source/run-a) ---- */

static uint8_t *load_cart_image(const char *name, uint32_t *image_bytes) {
  const char *check_out = getenv("CHECK_OUT");
  char path[1024];
  FILE *fp;
  long end;
  uint8_t *image;
  size_t got;
  if (check_out == NULL || check_out[0] == '\0') check_out = "build/check/work";
  if (check_out[0] == '/') snprintf(path, sizeof path, "%s/fixtures/cart-source/run-a/%s", check_out, name);
  else snprintf(path, sizeof path, "%s/%s/fixtures/cart-source/run-a/%s", g_root, check_out, name);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open generated cart image %s", path);
  if (fseek(fp, 0L, SEEK_END) != 0 || (end = ftell(fp)) <= 0L || fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    case_failf("cannot size generated cart image %s", path);
  }
  image = (uint8_t *)malloc((size_t)end);
  if (image == NULL) {
    fclose(fp);
    case_failf("allocation failed loading generated cart image");
  }
  got = fread(image, 1u, (size_t)end, fp);
  if (fclose(fp) != 0 || got != (size_t)end) {
    free(image);
    case_failf("short read of generated cart image %s", path);
  }
  *image_bytes = (uint32_t)end;
  return image;
}

/* Independent header check, written from docs/cart-map-sources.md rows 8, 9, 12, 13 (never from the generator): map byte at
 * 0xFFD5, type, size code 7 (128 KiB), no RAM, region, complement xor checksum = 0xFFFF where the checksum is the byte sum of
 * the image with the complement field taken as 0xFFFF and the checksum field as 0, reset vector word 0x8000 at 0xFFFC. */
static void cart_check_guest_header(const uint8_t *img, uint32_t count) {
  uint32_t i;
  uint32_t sum = 0u;
  uint32_t complement;
  uint32_t checksum;
  CHECK(count == 131072u);
  CHECK(img[0xFFD5u] == 0x21u && img[0xFFD6u] == 0u && img[0xFFD7u] == 7u && img[0xFFD8u] == 0u && img[0xFFD9u] == 1u);
  CHECK(img[0xFFFCu] == 0x00u && img[0xFFFDu] == 0x80u);
  complement = (uint32_t)img[0xFFDCu] | ((uint32_t)img[0xFFDDu] << 8);
  checksum = (uint32_t)img[0xFFDEu] | ((uint32_t)img[0xFFDFu] << 8);
  for (i = 0u; i < count; i++) {
    if (i == 0xFFDCu || i == 0xFFDDu) sum += 0xFFu;
    else if (i == 0xFFDEu || i == 0xFFDFu) sum += 0u;
    else sum += img[i];
  }
  CHECK((complement ^ checksum) == 0xFFFFu);
  CHECK(checksum == (sum & 0xFFFFu));
  /* the marker cells hold the four unique tags, and the fill is none of them (hand-written literals) */
  CHECK(img[0x000100u] == 0xA1u && img[0x008F00u] == 0xA2u && img[0x010100u] == 0xA3u && img[0x018100u] == 0xA4u);
  CHECK(img[0x000101u] == 0x55u && img[0x008F01u] == 0x55u && img[0x010101u] == 0x55u && img[0x018101u] == 0x55u);
}

/* Runs the guest from its reset vector under the HiROM profile in 8192-clock chunks. Watchdog: 3 frames of master clock
 * (3 * 1364 * 262); the guest is a few hundred instructions, so a run past the watchdog is a defect, never a pass. The report
 * is read with the checked peek: version at $7E:1F00, failure word at $7E:1F03, verdict word at $7E:1F01. */
static void cart_expect_hirom_guest(const char *name, uint32_t expected_verdict, uint32_t expected_failure_bits) {
  uint32_t count = 0u;
  uint8_t *img = load_cart_image(name, &count);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  superfriendo_core_sys *s;
  const char *refusal;
  uint32_t verdict = 0u;
  uint32_t version;
  uint32_t failure_bits;
  uint64_t watchdog = 3u * 1364u * 262u;
  uint64_t start;
  CHECK(snes != NULL);
  cart_check_guest_header(img, count);
  CHECK(superfriendo_core_snes_validate_cart(img, count, 1u, 0u) == (const char *)0);
  refusal = superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, count, 1u, 0u);
  if (refusal != (const char *)0) case_failf("HiROM guest image refused: %s", refusal);
  s = &snes->state;
  start = s->clock;
  while (s->clock - start < watchdog) {
    uint32_t status = superfriendo_core_sys_run(s, s->clock + 8192u);
    if (status != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
      case_failf("guest run status=%u fault=%u pc=%04x pbr=%02x", (unsigned)status, (unsigned)s->fault, (unsigned)s->pc, (unsigned)s->pbr);
    verdict = cart_peek_byte(snes, 0x7E1F01u) | (cart_peek_byte(snes, 0x7E1F02u) << 8);
    if (verdict == 0x600Du || verdict == 0xDEADu) break;
  }
  if (verdict != 0x600Du && verdict != 0xDEADu) case_failf("guest.timeout no verdict within 3 frames (clock %llu)", (unsigned long long)(s->clock - start));
  version = cart_peek_byte(snes, 0x7E1F00u);
  failure_bits = cart_peek_byte(snes, 0x7E1F03u) | (cart_peek_byte(snes, 0x7E1F04u) << 8);
  if (version != 1u || verdict != expected_verdict || failure_bits != expected_failure_bits)
    case_failf("%s report version=%u verdict=%04x failure_bits=%04x, expected version 1 verdict %04x bits %04x", name, (unsigned)version,
               (unsigned)verdict, (unsigned)failure_bits, (unsigned)expected_verdict, (unsigned)expected_failure_bits);
  printf("CART-GUEST image=%s mapping=hirom clock=%llu verdict=%04x failure_bits=%04x\n", name, (unsigned long long)(s->clock - start),
         (unsigned)verdict, (unsigned)failure_bits);
  /* twin: the same image under the LoROM mapping has no LoROM header at 0x7FC0; the structural HiROM probe at 0xFFC0 sees
   * the sane header and the LoROM profile refuses it as a mapping profile mismatch */
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(strcmp(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, count, 0u, 0u), "snes.mapping-profile-mismatch") == 0);
  free(snes);
  free(img);
}

static void case_cart_hirom_guest_pass(void) { cart_expect_hirom_guest("diag-hirom-pass.sfc", 0x600Du, 0u); }

static void case_cart_hirom_guest_fail(void) { cart_expect_hirom_guest("diag-hirom-fail.sfc", 0xDEADu, 0x0008u); }

/* The two images differ at exactly three file offsets, listed as literals: the expected tag of read 3 (CMP operand at
 * 0x807E, 0xA2 in the pass image and 0xA3 in the twin) and the low bytes of the complement (0xFFDC) and checksum (0xFFDE),
 * which move by one because the byte sum moves by one (0xA3 - 0xA2). Every other byte is compared by a loop. */
static void case_cart_hirom_twin_diff(void) {
  uint32_t pass_n = 0u;
  uint32_t fail_n = 0u;
  uint8_t *pass = load_cart_image("diag-hirom-pass.sfc", &pass_n);
  uint8_t *twin = load_cart_image("diag-hirom-fail.sfc", &fail_n);
  uint32_t i;
  CHECK(pass_n == 131072u && fail_n == 131072u);
  for (i = 0u; i < pass_n; i++) {
    if (i == 0x807Eu || i == 0xFFDCu || i == 0xFFDEu) continue;
    if (pass[i] != twin[i]) case_failf("images differ at unexpected offset 0x%X", (unsigned)i);
  }
  CHECK(pass[0x807Eu] == 0xA2u && twin[0x807Eu] == 0xA3u);
  CHECK(pass[0xFFDCu] == 0xE5u && twin[0xFFDCu] == 0xE4u);
  CHECK(pass[0xFFDEu] == 0x1Au && twin[0xFFDEu] == 0x1Bu);
  /* the complement/checksum pair of each image is still a valid pair (the validator accepts both under HiROM) */
  CHECK(superfriendo_core_snes_validate_cart(pass, pass_n, 1u, 0u) == (const char *)0);
  CHECK(superfriendo_core_snes_validate_cart(twin, fail_n, 1u, 0u) == (const char *)0);
  free(twin);
  free(pass);
}

/* ---- plan 12-04: battery SRAM under the profile s0-ntsc-lorom-sram (prefix sram.) ----
 * Every expected number below is typed from the plan (window ranges, sizes 1024 << byte, file totals) and never computed from
 * production macros. Window convention (docs/cart-map-sources.md rows 14, 15, 17) is weakly sourced: the cases pin the model
 * convention, not hardware. */

/* A 32 KiB LoROM image (header at 0x7FC0): `type` at $7FD6, RAM size byte at $7FD8, ROM bytes below the header set to `fill`. */
static void build_sram_image(uint8_t *img, uint32_t type, uint32_t sram_byte, uint32_t fill) {
  uint32_t i;
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  for (i = 0u; i < 0x7FC0u; i++) img[i] = (uint8_t)fill;
  img[0x7FD6u] = (uint8_t)type;
  img[0x7FD8u] = (uint8_t)sram_byte;
}

static void sram_bus_write(superfriendo_core_snes *snes, uint32_t addr24, uint32_t value) {
  superfriendo_core_bus_write(&snes->state, addr24, value, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
}

static uint32_t sram_bus_read(superfriendo_core_snes *snes, uint32_t addr24) {
  return SUPERFRIENDO_BUS_BYTE(rd(&snes->state, addr24, SUPERFRIENDO_PIN_VDA));
}

/* Tracer. LoROM $70:0000 under the plain wrapper reads file 0 (the low-half mirror: (0x70 & 0x7F) << 15 | 0, masked by 0x7FFF
 * for a 32 KiB image gives 0); file 0 holds the tag 0xC7. Under the battery profile with RAM size byte 1 (2048 bytes,
 * mask 0x7FF) a write of 0x5A at $70:0000 is read back at $70:0000, $F0:0000 and $70:0800 (offset 2048 & 0x7FF = 0);
 * $70:8000 still reads the ROM byte at file 0 (0xC7). */
static void case_sram_window_tracer(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  CHECK(img != NULL && snes != NULL);
  build_sram_image(img, 2u, 1u, 0x33u);
  img[0] = 0xC7u;
  CHECK(strcmp(superfriendo_core_snes_validate(img, 0x8000u), "snes.cartridge-unsupported") == 0);
  CHECK(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 1u) == (const char *)0);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, 0x8000u, 0u, 1u) == (const char *)0);
  CHECK(snes->cart.sram_size == 2048u && snes->cart.sram_allowed == 1u && snes->cart.mapping == 0u);
  sram_bus_write(snes, 0x700000u, 0x5Au);
  CHECK(sram_bus_read(snes, 0x700000u) == 0x5Au);
  CHECK(sram_bus_read(snes, 0xF00000u) == 0x5Au);
  CHECK(sram_bus_read(snes, 0x700800u) == 0x5Au);
  CHECK(sram_bus_read(snes, 0x708000u) == 0xC7u);
  CHECK(snes->cart.sram[0] == 0x5Au);
  /* twin: the plain wrapper (no SRAM) ignores the same write and reads the ROM mirror */
  img[0x7FD6u] = 0u;
  img[0x7FD8u] = 0u;
  CHECK(superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, img, 0x8000u) == (const char *)0);
  sram_bus_write(snes, 0x700000u, 0x5Au);
  CHECK(sram_bus_read(snes, 0x700000u) == 0xC7u);
  CHECK(snes->cart.sram[0] == 0u);
  free(snes);
  free(img);
}

/* Independent CRC-32C of the test file: bitwise, reflected, polynomial 0x82F63B78 (the Castagnoli polynomial reversed), written
 * without calling or copying superfriendo_core_crc32c. Vectors in sram.crc-vector. */
static uint32_t sram_test_crc(const uint8_t *p, uint32_t n) {
  uint32_t crc = 0xFFFFFFFFu;
  uint32_t i;
  uint32_t k;
  for (i = 0u; i < n; i++) {
    crc ^= (uint32_t)p[i];
    for (k = 0u; k < 8u; k++) {
      if ((crc & 1u) != 0u) crc = (crc >> 1) ^ 0x82F63B78u;
      else crc = crc >> 1;
    }
  }
  return crc ^ 0xFFFFFFFFu;
}

/* The literal payload pattern of the identity case (a function of the index only). */
static uint32_t sram_pat(uint32_t i) { return (i & 0xFFu) ^ 0xA5u; }

static void sram_test_put32(uint8_t *p, uint32_t at, uint32_t v) {
  p[at] = (uint8_t)(v & 0xFFu);
  p[at + 1u] = (uint8_t)((v >> 8) & 0xFFu);
  p[at + 2u] = (uint8_t)((v >> 16) & 0xFFu);
  p[at + 3u] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t sram_test_get32(const uint8_t *p, uint32_t at) {
  return (uint32_t)p[at] | ((uint32_t)p[at + 1u] << 8) | ((uint32_t)p[at + 2u] << 16) | ((uint32_t)p[at + 3u] << 24);
}

/* A battery machine over the 32 KiB image (type 2, RAM size byte `sram_byte`, ROM fill 0x33, tag 0xC7 at file 0). */
static superfriendo_core_snes *sram_machine(uint8_t *img, uint32_t sram_byte) {
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  CHECK(snes != NULL);
  build_sram_image(img, 2u, sram_byte, 0x33u);
  img[0] = 0xC7u;
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, 0x8000u, 0u, 1u) == (const char *)0);
  return snes;
}

static void case_sram_crc_vector(void) {
  static const uint8_t digits[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  uint8_t z[32];
  uint8_t f[32];
  uint8_t pat[1000];
  uint32_t i;
  for (i = 0u; i < 32u; i++) {
    z[i] = 0x00u;
    f[i] = 0xFFu;
  }
  for (i = 0u; i < 1000u; i++) pat[i] = (uint8_t)((i * 31u + 7u) & 0xFFu);
  CHECK(sram_test_crc(digits, 9u) == 0xE3069283u);
  CHECK(sram_test_crc(z, 32u) == 0x8A9136AAu);
  CHECK(sram_test_crc(f, 32u) == 0x62A8AB43u);
  CHECK(sram_test_crc(pat, 1000u) == superfriendo_core_crc32c(pat, 1000u));
}

static void sram_expect_validate(uint8_t *img, uint32_t type, uint32_t sbyte, const char *expected, uint32_t row) {
  const char *actual;
  build_sram_image(img, type, sbyte, 0x33u);
  actual = superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 1u);
  if ((actual == (const char *)0) != (expected == (const char *)0) ||
      (actual != (const char *)0 && strcmp(actual, expected) != 0))
    case_failf("battery row %u (type %02x, size byte %u) expected %s, got %s", (unsigned)row, (unsigned)type, (unsigned)sbyte,
               expected == (const char *)0 ? "accepted" : expected, actual == (const char *)0 ? "accepted" : actual);
}

static void case_sram_validate_pairs(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  uint8_t *base = (uint8_t *)malloc(0x8000u);
  uint8_t *himg = (uint8_t *)malloc(0x10000u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  static const uint32_t sizes[5] = {2048u, 4096u, 8192u, 16384u, 32768u};
  /* one-field twins on the acceptance base: file offset, new value, literal id (same under both profiles). Row 5 zeroes
   * the checksum field: the pair becomes inconsistent, which is metadata (HEADER-01), so both profiles accept it. */
  static const uint32_t twin_off[9] = {0x7FD5u, 0x7FD5u, 0x7FD9u, 0x7FD9u, 0x7FFDu, 0x7FDEu, 0x7FD7u, 0x7FD7u, 0x7FD5u};
  static const uint32_t twin_val[9] = {0x10u, 0x21u, 0x12u, 0x02u, 0x00u, 0x00u, 13u, 4u, 0x30u};
  static const char *const twin_id[9] = {"snes.header-missing", "snes.mapping-unsupported", "snes.region-ambiguous",
                                         "snes.region-not-ntsc", "snes.reset-vector-invalid", "",
                                         "snes.declared-size-invalid", "snes.declared-size-mismatch", ""};
  uint32_t i;
  CHECK(img != NULL && base != NULL && himg != NULL && snes != NULL);
  sram_expect_validate(img, 0u, 0u, (const char *)0, 0u);
  build_sram_image(img, 0u, 0u, 0x33u);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 1u, img, 0x8000u, 0u, 1u) == (const char *)0 && snes->cart.sram_size == 0u);
  for (i = 0u; i < 5u; i++) {
    sram_expect_validate(img, 2u, i + 1u, (const char *)0, 1u + i);
    build_sram_image(img, 2u, i + 1u, 0x33u);
    CHECK(superfriendo_core_snes_power_on_cart(snes, 1u, img, 0x8000u, 0u, 1u) == (const char *)0 && snes->cart.sram_size == sizes[i]);
  }
  sram_expect_validate(img, 2u, 0u, "snes.sram-type-mismatch", 10u);
  sram_expect_validate(img, 0u, 1u, "snes.sram-type-mismatch", 11u);
  sram_expect_validate(img, 2u, 6u, "snes.sram-unsupported", 12u);
  sram_expect_validate(img, 0u, 6u, "snes.sram-unsupported", 13u); /* size range before mismatch */
  sram_expect_validate(img, 1u, 0u, "snes.cartridge-unsupported", 14u);
  sram_expect_validate(img, 1u, 1u, "snes.cartridge-unsupported", 15u);
  sram_expect_validate(img, 3u, 0u, "snes.cartridge-unsupported", 16u);
  sram_expect_validate(img, 0x13u, 1u, "snes.cartridge-unsupported", 17u);
  sram_expect_validate(img, 0xF3u, 0u, "snes.cartridge-unsupported", 18u);
  sram_expect_validate(img, 1u, 6u, "snes.cartridge-unsupported", 19u); /* type before size range */
  /* the confirmed profile keeps its pin values for the same two images */
  build_sram_image(img, 2u, 1u, 0x33u);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 0u), "snes.cartridge-unsupported") == 0);
  build_sram_image(img, 0u, 1u, 0x33u);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 0u), "snes.sram-unsupported") == 0);
  /* every non-type/size field answers the same literal id under both profiles (acceptance base: type 2, byte 1 vs 0, 0) */
  for (i = 0u; i < 9u; i++) {
    const char *under_battery;
    const char *under_confirmed;
    build_sram_image(img, 2u, 1u, 0x33u);
    build_sram_image(base, 0u, 0u, 0x33u);
    img[twin_off[i]] = (uint8_t)twin_val[i];
    base[twin_off[i]] = (uint8_t)twin_val[i];
    under_battery = superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 1u);
    under_confirmed = superfriendo_core_snes_validate_cart(base, 0x8000u, 0u, 0u);
    if (twin_id[i][0] == '\0') {
      CHECK(under_battery == (const char *)0 && under_confirmed == (const char *)0); /* mode 0x30 and checksum-0 rows stay accepted */
    } else {
      CHECK(under_battery != (const char *)0 && strcmp(under_battery, twin_id[i]) == 0);
      CHECK(under_confirmed != (const char *)0 && strcmp(under_confirmed, twin_id[i]) == 0);
    }
  }
  /* D-05: HiROM with sram_allowed 1 is never routed into the battery rules, even with the battery type and size bytes */
  cart_build(himg, 0x10000u, 0xFFC0u, 0x21u, 6u);
  CHECK(superfriendo_core_snes_validate_cart(himg, 0x10000u, 1u, 0u) == (const char *)0);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(himg, 0x10000u, 1u, 1u), "snes.sram-unsupported") == 0);
  himg[0xFFD8u] = 1u;
  CHECK(strcmp(superfriendo_core_snes_validate_cart(himg, 0x10000u, 1u, 1u), "snes.sram-unsupported") == 0);
  himg[0xFFD6u] = 2u; /* the battery rules would accept type 2 with byte 1; HiROM answers by its own header rule */
  CHECK(strcmp(superfriendo_core_snes_validate_cart(himg, 0x10000u, 1u, 1u), "snes.cartridge-unsupported") == 0);
  free(snes);
  free(himg);
  free(base);
  free(img);
}

static void case_sram_window_map(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  uint8_t *copy = (uint8_t *)malloc(0x8000u);
  superfriendo_core_snes *snes;
  static const uint32_t banks[6] = {0x70u, 0x75u, 0x7Du, 0xF0u, 0xF8u, 0xFFu};
  uint32_t i;
  uint32_t b;
  uint32_t j;
  CHECK(img != NULL && copy != NULL);
  snes = sram_machine(img, 1u);
  img[1] = 0xC8u;
  img[2] = 0xC9u;
  for (i = 0u; i < 0x8000u; i++) copy[i] = img[i];
  /* fixed rows: index 0x7FF is reached at offsets $07FF, $0FFF and $7FFF; one write is visible in every bank of the window */
  sram_bus_write(snes, 0x707FFFu, 0x22u);
  CHECK(sram_bus_read(snes, 0x7007FFu) == 0x22u && sram_bus_read(snes, 0x700FFFu) == 0x22u);
  CHECK(sram_bus_read(snes, 0x7D07FFu) == 0x22u && sram_bus_read(snes, 0xF007FFu) == 0x22u && sram_bus_read(snes, 0xFF7FFFu) == 0x22u);
  CHECK(snes->cart.sram[0x7FFu] == 0x22u);
  sram_bus_write(snes, 0x7D0000u, 0x33u);
  CHECK(sram_bus_read(snes, 0x700000u) == 0x33u && sram_bus_read(snes, 0xF00000u) == 0x33u);
  CHECK(sram_bus_read(snes, 0x700800u) == 0x33u && sram_bus_read(snes, 0x701000u) == 0x33u);
  sram_bus_write(snes, 0xFF7FFFu, 0x44u);
  CHECK(sram_bus_read(snes, 0x7007FFu) == 0x44u && snes->cart.sram[0x7FFu] == 0x44u);
  /* 2048 distinct indexes through $70, read back through six banks and eight mirrors */
  for (i = 0u; i < 2048u; i++) sram_bus_write(snes, 0x700000u + i, (i * 7u + 3u) & 0xFFu);
  for (b = 0u; b < 6u; b++) {
    for (j = 0u; j < 16u; j++) {
      for (i = 0u; i < 2048u; i += 61u) CHECK(sram_bus_read(snes, (banks[b] << 16) + j * 0x800u + i) == ((i * 7u + 3u) & 0xFFu));
    }
  }
  /* WRAM banks keep their own bytes at the same offsets */
  sram_bus_write(snes, 0x700000u, 0x5Cu);
  sram_bus_write(snes, 0x7E0000u, 0xABu);
  sram_bus_write(snes, 0x7F0000u, 0xCDu);
  CHECK(sram_bus_read(snes, 0x7E0000u) == 0xABu && sram_bus_read(snes, 0x7F0000u) == 0xCDu && sram_bus_read(snes, 0x700000u) == 0x5Cu);
  CHECK(snes->cart.sram[0] == 0x5Cu && snes->state.wram[0] == 0xABu && snes->state.wram[0x10000u] == 0xCDu);
  /* the upper half of the window banks is ROM, not RAM, and ROM bytes never change */
  CHECK(sram_bus_read(snes, 0x708000u) == 0xC7u && sram_bus_read(snes, 0x708001u) == 0xC8u && sram_bus_read(snes, 0x708002u) == 0xC9u);
  sram_bus_write(snes, 0x708000u, 0x99u);
  CHECK(sram_bus_read(snes, 0x708000u) == 0xC7u);
  for (i = 0u; i < 0x8000u; i++) CHECK(img[i] == copy[i]);
  for (i = 0u; i < 256u; i++) CHECK(sram_bus_read(snes, 0x808000u + i) == (uint32_t)copy[i]);
  free(snes);
  /* a 32 KiB cart uses all 32768 indexes, and offset $7FFF lands at array index 0x7FFF */
  snes = sram_machine(img, 5u);
  CHECK(snes->cart.sram_size == 32768u);
  for (i = 0u; i < 0x8000u; i++) sram_bus_write(snes, 0x700000u + i, sram_pat(i));
  for (i = 0u; i < 0x8000u; i++) CHECK(snes->cart.sram[i] == (uint8_t)sram_pat(i));
  for (i = 0u; i < 0x8000u; i += 17u) CHECK(sram_bus_read(snes, 0xF00000u + i) == sram_pat(i));
  CHECK(snes->cart.sram[0x7FFFu] == (uint8_t)sram_pat(0x7FFFu));
  free(snes);
  free(copy);
  free(img);
}

static void case_sram_no_sram_regression(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  superfriendo_core_snes *plain = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_snes *batt = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  uint8_t *wa = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint8_t *wb = (uint8_t *)malloc(SUPERFRIENDO_SNES_STATE_BYTES);
  uint32_t i;
  CHECK(img != NULL && plain != NULL && batt != NULL && wa != NULL && wb != NULL);
  build_sram_image(img, 0u, 0u, 0x33u);
  img[0] = 0xC7u;
  CHECK(superfriendo_core_snes_power_on(plain, 0x0123456789ABCDEFULL, img, 0x8000u) == (const char *)0);
  CHECK(superfriendo_core_snes_power_on_cart(batt, 0x0123456789ABCDEFULL, img, 0x8000u, 0u, 1u) == (const char *)0);
  CHECK(batt->cart.sram_size == 0u && batt->cart.sram_allowed == 1u);
  sram_bus_write(plain, 0x700000u, 0x5Au);
  sram_bus_write(batt, 0x700000u, 0x5Au);
  sram_bus_write(plain, 0xF00123u, 0x5Bu);
  sram_bus_write(batt, 0xF00123u, 0x5Bu);
  CHECK(sram_bus_read(plain, 0x700000u) == 0xC7u && sram_bus_read(batt, 0x700000u) == 0xC7u);
  CHECK(sram_bus_read(plain, 0xF00123u) == sram_bus_read(batt, 0xF00123u));
  CHECK(superfriendo_core_sys_write_state(&plain->state, wa, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  CHECK(superfriendo_core_sys_write_state(&batt->state, wb, SUPERFRIENDO_SNES_STATE_BYTES) == SUPERFRIENDO_SNES_STATE_BYTES);
  for (i = 0u; i < SUPERFRIENDO_SNES_STATE_BYTES; i++) CHECK(wa[i] == wb[i]);
  for (i = 0u; i < SUPERFRIENDO_SNES_SRAM_MAX_BYTES; i++) CHECK(plain->cart.sram[i] == 0u && batt->cart.sram[i] == 0u);
  free(wb);
  free(wa);
  free(batt);
  free(plain);
  free(img);
}

static void case_sram_zero_fill_reload(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  superfriendo_core_snes *snes;
  uint32_t i;
  CHECK(img != NULL);
  snes = sram_machine(img, 5u);
  sram_bus_write(snes, 0x707FFFu, 0xE1u);
  sram_bus_write(snes, 0x700000u, 0xE2u);
  CHECK(snes->cart.sram[0x7FFFu] == 0xE1u && snes->cart.sram[0] == 0xE2u);
  /* a no-SRAM load clears the flags and the whole array */
  build_sram_image(img, 0u, 0u, 0x33u);
  CHECK(superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, img, 0x8000u) == (const char *)0);
  CHECK(snes->cart.sram_size == 0u && snes->cart.sram_allowed == 0u);
  for (i = 0u; i < 32768u; i++) CHECK(snes->cart.sram[i] == 0u);
  /* a reload with another size clears the old bytes (struct poke covers every index) */
  build_sram_image(img, 2u, 5u, 0x33u);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, 0x8000u, 0u, 1u) == (const char *)0);
  for (i = 0u; i < 32768u; i++) snes->cart.sram[i] = 0xFFu;
  build_sram_image(img, 2u, 2u, 0x33u);
  CHECK(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, 0x8000u, 0u, 1u) == (const char *)0);
  CHECK(snes->cart.sram_size == 4096u && snes->cart.sram_allowed == 1u);
  for (i = 0u; i < 32768u; i++) CHECK(snes->cart.sram[i] == 0u);
  free(snes);
  free(img);
}

static void case_sram_export_import_identity(void) {
  static const uint8_t prof[18] = {'s', '0', '-', 'n', 't', 's', 'c', '-', 'l', 'o', 'r', 'o', 'm', '-', 's', 'r', 'a', 'm'};
  static const uint32_t bytes_code[2] = {1u, 5u};
  static const uint32_t n_lit[2] = {2048u, 32768u};
  static const uint32_t total_lit[2] = {2100u, 32820u};
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  uint8_t *e1 = (uint8_t *)malloc(32820u);
  uint8_t *e2 = (uint8_t *)malloc(32820u);
  uint8_t *e3 = (uint8_t *)malloc(32820u);
  uint32_t r;
  uint32_t i;
  CHECK(img != NULL && e1 != NULL && e2 != NULL && e3 != NULL);
  for (r = 0u; r < 2u; r++) {
    superfriendo_core_snes *a = sram_machine(img, bytes_code[r]);
    superfriendo_core_snes *b;
    uint32_t n = n_lit[r];
    uint32_t total = total_lit[r];
    for (i = 0u; i < n; i++) a->cart.sram[i] = (uint8_t)sram_pat(i);
    CHECK(superfriendo_core_snes_sram_export_size(a) == total);
    CHECK(superfriendo_core_snes_sram_export(a, e1, total) == total);
    CHECK(e1[0] == 0x58u && e1[1] == 0x4Bu && e1[2] == 0x51u && e1[3] == 0x42u && e1[4] == 1u);
    CHECK(e1[5] == 0u && e1[6] == 0u && e1[7] == 0u);
    CHECK(e1[8] == 48u && e1[9] == 0u && e1[10] == 0u && e1[11] == 0u);
    for (i = 0u; i < 18u; i++) CHECK(e1[12u + i] == prof[i]);
    for (i = 30u; i < 36u; i++) CHECK(e1[i] == 0u);
    CHECK(sram_test_get32(e1, 36u) == n);
    CHECK(sram_test_get32(e1, 40u) == sram_test_crc(img, 0x8000u));
    CHECK(e1[44] == 0u && e1[45] == 0u && e1[46] == 0u && e1[47] == 0u);
    for (i = 0u; i < n; i++) CHECK(e1[48u + i] == (uint8_t)sram_pat(i));
    CHECK(sram_test_get32(e1, 48u + n) == sram_test_crc(e1, 48u + n));
    CHECK(superfriendo_core_snes_sram_export(a, e2, total) == total);
    for (i = 0u; i < total; i++) CHECK(e1[i] == e2[i]);
    /* too small a capacity writes nothing and answers 0 */
    for (i = 0u; i < total; i++) e3[i] = 0x77u;
    CHECK(superfriendo_core_snes_sram_export(a, e3, total - 1u) == 0u);
    for (i = 0u; i < total; i++) CHECK(e3[i] == 0x77u);
    /* import into a fresh machine of the same cartridge, then export: byte identical */
    b = sram_machine(img, bytes_code[r]);
    CHECK(superfriendo_core_snes_sram_gate(b) == 0u);
    CHECK(superfriendo_core_snes_sram_import(b, e1, total) == (const char *)0);
    for (i = 0u; i < n; i++) CHECK(b->cart.sram[i] == (uint8_t)sram_pat(i));
    CHECK(superfriendo_core_snes_sram_export(b, e3, total) == total);
    for (i = 0u; i < total; i++) CHECK(e1[i] == e3[i]);
    free(b);
    free(a);
  }
  free(e3);
  free(e2);
  free(e1);
  free(img);
}

/* Applies one edit to a copy of the valid file `good`, optionally recomputes the trailer with the independent helper, imports
 * into the machine and expects the refusal id; the whole envelope must equal the twin copy afterwards. */
static void sram_expect_refusal(superfriendo_core_snes *snes, superfriendo_core_snes *twin, const uint8_t *good, uint32_t good_n, uint8_t *work,
                                uint32_t work_n, uint32_t row, const char *expected) {
  const char *actual = superfriendo_core_snes_sram_import(snes, work, work_n);
  uint32_t i;
  (void)good;
  (void)good_n;
  if (actual == (const char *)0 || strcmp(actual, expected) != 0)
    case_failf("refusal row %u expected %s, got %s", (unsigned)row, expected, actual == (const char *)0 ? "accepted" : actual);
  for (i = 0u; i < (uint32_t)sizeof(*snes); i++)
    if (((const uint8_t *)snes)[i] != ((const uint8_t *)twin)[i]) case_failf("refusal row %u changed envelope byte %u", (unsigned)row, (unsigned)i);
}

static void sram_reseal(uint8_t *work, uint32_t n) { sram_test_put32(work, n - 4u, sram_test_crc(work, n - 4u)); }

static void sram_reload_good(uint8_t *work, const uint8_t *good, uint32_t n) {
  uint32_t i;
  for (i = 0u; i < n; i++) work[i] = good[i];
}

static void case_sram_import_refusals(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  uint8_t *good = (uint8_t *)malloc(2200u);
  uint8_t *work = (uint8_t *)malloc(2200u);
  superfriendo_core_snes *src = (superfriendo_core_snes *)0;
  superfriendo_core_snes *snes;
  superfriendo_core_snes *twin = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  uint32_t i;
  uint32_t row = 0u;
  CHECK(img != NULL && good != NULL && work != NULL && twin != NULL);
  src = sram_machine(img, 1u);
  for (i = 0u; i < 2048u; i++) src->cart.sram[i] = (uint8_t)sram_pat(i);
  CHECK(superfriendo_core_snes_sram_export(src, good, 2200u) == 2100u);
  good[2100] = 0u;
  free(src);
  snes = sram_machine(img, 1u); /* receiving machine: same cartridge, blank RAM, clock 0 */
#define SRAM_REFUSE(EDIT, RESEAL, N, ID)                                                         \
  do {                                                                                           \
    sram_reload_good(work, good, 2200u);                                                         \
    EDIT;                                                                                        \
    if ((RESEAL) != 0u) sram_reseal(work, (N));                                                  \
    memcpy(twin, snes, sizeof(*snes));                                                           \
    sram_expect_refusal(snes, twin, good, 2100u, work, (N), row++, (ID));                        \
  } while (0)
  SRAM_REFUSE(work[0] ^= 1u, 1u, 2100u, "sram.magic");
  SRAM_REFUSE(work[4] = 2u, 1u, 2100u, "sram.version");
  SRAM_REFUSE(work[4] = 0u, 1u, 2100u, "sram.version"); /* below the only defined version (verifier F-A4) */
  SRAM_REFUSE(work[8] = 49u, 1u, 2100u, "sram.header");
  SRAM_REFUSE(work[12] = 'x', 1u, 2100u, "sram.profile");
  SRAM_REFUSE(work[12u + 20u] = 1u, 1u, 2100u, "sram.profile"); /* a non-zero byte after the first NUL */
  SRAM_REFUSE(sram_test_put32(work, 36u, 4096u), 1u, 2100u, "sram.size");
  SRAM_REFUSE(sram_test_put32(work, 36u, 3000u), 1u, 2100u, "sram.size");
  SRAM_REFUSE(work[40] ^= 1u, 1u, 2100u, "sram.content");
  SRAM_REFUSE(work[5] = 1u, 1u, 2100u, "sram.reserved");
  SRAM_REFUSE(work[6] = 1u, 1u, 2100u, "sram.reserved");
  SRAM_REFUSE(work[7] = 1u, 1u, 2100u, "sram.reserved");
  SRAM_REFUSE(work[44] = 1u, 1u, 2100u, "sram.reserved");
  SRAM_REFUSE(work[47] = 1u, 1u, 2100u, "sram.reserved");
  /* order: magic before version before header, when two fields are bad at once */
  SRAM_REFUSE(work[0] ^= 1u; work[4] = 2u, 1u, 2100u, "sram.magic");
  SRAM_REFUSE(work[4] = 2u; work[8] = 49u, 1u, 2100u, "sram.version");
  SRAM_REFUSE(work[8] = 49u; work[12] = 'x', 1u, 2100u, "sram.header");
  /* a one-byte flip without recompute: header, payload, trailer; and a bad field without recompute is a crc refusal first */
  SRAM_REFUSE(work[9] ^= 0x10u, 0u, 2100u, "sram.crc");
  SRAM_REFUSE(work[48u + 10u] ^= 0x01u, 0u, 2100u, "sram.crc");
  SRAM_REFUSE(work[2099] ^= 0x80u, 0u, 2100u, "sram.crc");
  SRAM_REFUSE(work[0] ^= 1u, 0u, 2100u, "sram.crc");
  /* lengths: 0, 51, 52, 2099, 2101 (the buffer has a spare byte) and a header claiming 4096 over a 4148 byte body */
  SRAM_REFUSE((void)0, 0u, 0u, "sram.length");
  SRAM_REFUSE((void)0, 0u, 51u, "sram.length");
  SRAM_REFUSE((void)0, 0u, 52u, "sram.length");
  SRAM_REFUSE((void)0, 0u, 2099u, "sram.length");
  SRAM_REFUSE((void)0, 0u, 2101u, "sram.length");
  /* header claiming 4096 over the 2100 byte body: the length matches the cartridge, so the size field is the refusal */
  SRAM_REFUSE(sram_test_put32(work, 36u, 4096u), 1u, 2100u, "sram.size");
  /* null bytes with the right length */
  memcpy(twin, snes, sizeof(*snes));
  CHECK(strcmp(superfriendo_core_snes_sram_import(snes, (const uint8_t *)0, 2100u), "sram.length") == 0);
  for (i = 0u; i < (uint32_t)sizeof(*snes); i++) CHECK(((const uint8_t *)snes)[i] == ((const uint8_t *)twin)[i]);
  /* the unmodified file is accepted afterwards (the refusals left the machine usable) */
  CHECK(superfriendo_core_snes_sram_import(snes, good, 2100u) == (const char *)0);
  for (i = 0u; i < 2048u; i++) CHECK(snes->cart.sram[i] == (uint8_t)sram_pat(i));
#undef SRAM_REFUSE
  free(twin);
  free(snes);
  free(work);
  free(good);
  free(img);
}

static void case_sram_import_gate(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  uint8_t *himg = (uint8_t *)malloc(0x10000u);
  uint8_t *file = (uint8_t *)malloc(2100u);
  superfriendo_core_snes *snes;
  superfriendo_core_snes *other = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  CHECK(img != NULL && himg != NULL && file != NULL && other != NULL);
  snes = sram_machine(img, 1u);
  CHECK(superfriendo_core_snes_sram_gate(snes) == 0u);
  CHECK(superfriendo_core_snes_sram_export(snes, file, 2100u) == 2100u);
  CHECK(snes->state.clock == 0u);
  sram_bus_write(snes, 0x700000u, 0x01u); /* one access moves the clock */
  CHECK(snes->state.clock != 0u);
  CHECK(superfriendo_core_snes_sram_gate(snes) == 2u);
  CHECK(strcmp(superfriendo_core_snes_sram_import(snes, file, 2100u), "sram.unsupported") == 0);
  CHECK(snes->cart.sram[0] == 0x01u); /* the refusal wrote nothing */
  /* export stays available after time has passed */
  CHECK(superfriendo_core_snes_sram_export(snes, file, 2100u) == 2100u && file[48] == 0x01u);
  /* a cartridge without RAM under the battery profile */
  build_sram_image(img, 0u, 0u, 0x33u);
  CHECK(superfriendo_core_snes_power_on_cart(other, 1u, img, 0x8000u, 0u, 1u) == (const char *)0);
  CHECK(superfriendo_core_snes_sram_gate(other) == 1u && superfriendo_core_snes_sram_export_size(other) == 0u);
  CHECK(superfriendo_core_snes_sram_export(other, file, 2100u) == 0u);
  CHECK(strcmp(superfriendo_core_snes_sram_import(other, file, 2100u), "sram.unsupported") == 0);
  /* the confirmed profile and a HiROM machine */
  CHECK(superfriendo_core_snes_power_on(other, 1u, img, 0x8000u) == (const char *)0);
  CHECK(superfriendo_core_snes_sram_gate(other) == 1u);
  CHECK(strcmp(superfriendo_core_snes_sram_import(other, file, 2100u), "sram.unsupported") == 0);
  cart_build(himg, 0x10000u, 0xFFC0u, 0x21u, 6u);
  CHECK(superfriendo_core_snes_power_on_cart(other, 1u, himg, 0x10000u, 1u, 0u) == (const char *)0);
  CHECK(superfriendo_core_snes_sram_gate(other) == 1u);
  CHECK(strcmp(superfriendo_core_snes_sram_import(other, file, 2100u), "sram.unsupported") == 0);
  CHECK(superfriendo_core_snes_sram_gate((const superfriendo_core_snes *)0) == 1u);
  free(other);
  free(snes);
  free(file);
  free(himg);
  free(img);
}

static void case_sram_snapshot_predicate(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  uint8_t *plain = (uint8_t *)malloc(0x8000u);
  uint8_t *himg = (uint8_t *)malloc(0x10000u);
  uint8_t *dst = (uint8_t *)malloc(SUPERFRIENDO_SNAPSHOT_BYTES);
  superfriendo_core_snes *ls = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_snes *hs = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_snes *bs;
  superfriendo_core_snes *twin = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  const char *why = (const char *)0;
  uint32_t advanced = 7u;
  uint32_t audio = 7u;
  uint64_t delta = 7u;
  uint32_t i;
  CHECK(img != NULL && plain != NULL && himg != NULL && dst != NULL && ls != NULL && hs != NULL && twin != NULL);
  build_sram_image(plain, 0u, 0u, 0x33u);
  CHECK(superfriendo_core_snes_power_on(ls, 1u, plain, 0x8000u) == (const char *)0);
  cart_build(himg, 0x10000u, 0xFFC0u, 0x21u, 6u);
  CHECK(superfriendo_core_snes_power_on_cart(hs, 1u, himg, 0x10000u, 1u, 0u) == (const char *)0);
  bs = sram_machine(img, 1u);
  CHECK(superfriendo_core_snes_snapshot_refusal(ls) == (const char *)0);
  CHECK(strcmp(superfriendo_core_snes_snapshot_refusal(hs), "snapshot.profile") == 0);
  CHECK(strcmp(superfriendo_core_snes_snapshot_refusal(bs), "snapshot.sram-unsupported") == 0);
  /* also for a battery-profile machine whose image has no RAM */
  CHECK(superfriendo_core_snes_power_on_cart(twin, 1u, plain, 0x8000u, 0u, 1u) == (const char *)0);
  CHECK(strcmp(superfriendo_core_snes_snapshot_refusal(twin), "snapshot.sram-unsupported") == 0);
  /* the core writer returns 0 with the id, and restore refuses a good LoROM snapshot without changing the machine */
  CHECK(superfriendo_core_snes_snapshot_write(ls, 0u, 0u, 0u, dst, SUPERFRIENDO_SNAPSHOT_BYTES, &why) == SUPERFRIENDO_SNAPSHOT_BYTES);
  why = (const char *)0;
  CHECK(superfriendo_core_snes_snapshot_write(bs, 0u, 0u, 0u, dst, SUPERFRIENDO_SNAPSHOT_BYTES, &why) == 0u);
  CHECK(why != (const char *)0 && strcmp(why, "snapshot.sram-unsupported") == 0);
  memcpy(twin, bs, sizeof(*bs));
  why = superfriendo_core_snes_snapshot_restore(bs, dst, SUPERFRIENDO_SNAPSHOT_BYTES, &advanced, &audio, &delta);
  CHECK(why != (const char *)0 && strcmp(why, "snapshot.sram-unsupported") == 0 && advanced == 7u);
  for (i = 0u; i < (uint32_t)sizeof(*bs); i++) CHECK(((const uint8_t *)bs)[i] == ((const uint8_t *)twin)[i]);
  free(twin);
  free(bs);
  free(hs);
  free(ls);
  free(dst);
  free(himg);
  free(plain);
  free(img);
}

/* ---- plan 12-05: the generated SRAM guest, power cycle through an exported and re-imported file (prefix sram.guest-) ----
 * Every expected number is a literal typed from the plan: boot kind 1 (blank) or 2 (written), 16-bit sum 0xFC00 (eight 256-byte
 * blocks of a permutation of 0..255: 8 * 32640 = 261120 = 0x3FC00), verdict 0x600d or 0xdead, failure bits 0x0001 blank, 0x0002
 * sum, 0x0004 pattern, 0x0008 mirror, 0x0010 discriminator, file total 2100 (48 + 2048 + 4). The report words (kind at report
 * offset 5, sum at offset 7) are read through the checked peek at $7E:1F05 and $7E:1F07. */

struct sg_report {
  uint32_t version, verdict, bits, kind, sum;
  uint64_t clocks;
};

/* Advances the machine in 8192-clock chunks until the verdict word is a final value, with a watchdog of `max_frames` frames of
 * master clock (one frame is 357368). A run past the watchdog is a named defect, never a pass. */
static void run_cart_guest(superfriendo_core_snes *snes, uint32_t max_frames, struct sg_report *r) {
  superfriendo_core_sys *s = &snes->state;
  uint64_t start = s->clock;
  uint64_t watchdog = (uint64_t)max_frames * 357368u;
  uint32_t verdict = 0u;
  while (s->clock - start < watchdog) {
    uint32_t status = superfriendo_core_sys_run(s, s->clock + 8192u);
    if (status != SUPERFRIENDO_RUN_TARGET || s->fault != SUPERFRIENDO_FAULT_NONE)
      case_failf("guest run status=%u fault=%u pc=%04x pbr=%02x", (unsigned)status, (unsigned)s->fault, (unsigned)s->pc, (unsigned)s->pbr);
    verdict = cart_peek_byte(snes, 0x7E1F01u) | (cart_peek_byte(snes, 0x7E1F02u) << 8);
    if ((verdict == 0x600Du || verdict == 0xDEADu) && cart_peek_byte(snes, 0x7E1F00u) == 1u) break;
    verdict = 0u;
  }
  if (verdict == 0u) case_failf("guest.timeout no verdict within %u frames (clock %llu)", (unsigned)max_frames, (unsigned long long)(s->clock - start));
  r->clocks = s->clock - start;
  r->version = cart_peek_byte(snes, 0x7E1F00u);
  r->verdict = verdict;
  r->bits = cart_peek_byte(snes, 0x7E1F03u) | (cart_peek_byte(snes, 0x7E1F04u) << 8);
  r->kind = cart_peek_byte(snes, 0x7E1F05u) | (cart_peek_byte(snes, 0x7E1F06u) << 8);
  r->sum = cart_peek_byte(snes, 0x7E1F07u) | (cart_peek_byte(snes, 0x7E1F08u) << 8);
}

static int sg_matches(const struct sg_report *r, uint32_t verdict, uint32_t bits, uint32_t kind, uint32_t sum) {
  return r->version == 1u && r->verdict == verdict && r->bits == bits && r->kind == kind && r->sum == sum;
}

static void sg_expect(const struct sg_report *r, const char *what, uint32_t verdict, uint32_t bits, uint32_t kind, uint32_t sum) {
  if (!sg_matches(r, verdict, bits, kind, sum))
    case_failf("%s report version=%u verdict=%04x bits=%04x kind=%u sum=%04x, expected verdict %04x bits %04x kind %u sum %04x", what,
               (unsigned)r->version, (unsigned)r->verdict, (unsigned)r->bits, (unsigned)r->kind, (unsigned)r->sum, (unsigned)verdict,
               (unsigned)bits, (unsigned)kind, (unsigned)sum);
}

/* A new battery machine over `img` (32768 bytes) with a given seed. */
static superfriendo_core_snes *sg_boot_machine(const uint8_t *img, uint32_t count, uint64_t seed) {
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  CHECK(snes != NULL);
  refusal = superfriendo_core_snes_power_on_cart(snes, seed, img, count, 0u, 1u);
  if (refusal != (const char *)0) case_failf("SRAM guest image refused: %s", refusal);
  return snes;
}

/* Independent header facts of the SRAM guest image (docs/cart-map-sources.md rows 8, 9, 12, 13, 17): LoROM map byte, type 2,
 * size code 5, RAM size byte 1, region 1, reset word 0x8000 at 0x7FFC, complement xor checksum = 0xFFFF. */
static void sg_check_header(const uint8_t *img, uint32_t count) {
  uint32_t complement;
  uint32_t checksum;
  CHECK(count == 32768u);
  CHECK(img[0x7FD5u] == 0x20u && img[0x7FD6u] == 0x02u && img[0x7FD7u] == 5u && img[0x7FD8u] == 1u && img[0x7FD9u] == 1u);
  CHECK(img[0x7FFCu] == 0x00u && img[0x7FFDu] == 0x80u);
  complement = (uint32_t)img[0x7FDCu] | ((uint32_t)img[0x7FDDu] << 8);
  checksum = (uint32_t)img[0x7FDEu] | ((uint32_t)img[0x7FDFu] << 8);
  CHECK((complement ^ checksum) == 0xFFFFu);
}

/* Exports the machine's file into `out` (2100 bytes) and checks payload against the literal pattern and trailer against the
 * independent CRC-32C. */
static void sg_export_checked(const superfriendo_core_snes *snes, uint8_t *out) {
  uint32_t i;
  CHECK(superfriendo_core_snes_sram_export_size(snes) == 2100u);
  CHECK(superfriendo_core_snes_sram_export(snes, out, 2100u) == 2100u);
  for (i = 0u; i < 2048u; i++)
    if (out[48u + i] != (uint8_t)sram_pat(i)) case_failf("exported payload byte %u is %02x, expected %02x", (unsigned)i, (unsigned)out[48u + i], (unsigned)sram_pat(i));
  CHECK(sram_test_get32(out, 2096u) == sram_test_crc(out, 2096u));
}

static void case_sram_guest_power_cycle(void) {
  uint32_t count = 0u;
  uint8_t *img = load_cart_image("diag-sram-pass.sfc", &count);
  uint8_t file[2100];
  struct sg_report r1;
  struct sg_report r2;
  superfriendo_core_snes *a;
  superfriendo_core_snes *b;
  sg_check_header(img, count);
  CHECK(superfriendo_core_snes_validate_cart(img, count, 0u, 1u) == (const char *)0);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, count, 0u, 0u), "snes.cartridge-unsupported") == 0);
  /* boot 1: blank cartridge RAM, the guest writes p(i) and passes */
  a = sg_boot_machine(img, count, 0x0123456789ABCDEFULL);
  run_cart_guest(a, 8u, &r1);
  sg_expect(&r1, "boot 1", 0x600Du, 0u, 1u, 0xFC00u);
  sg_export_checked(a, file);
  /* boot 2: a NEW machine of the same image, the file imported before the first advance */
  b = sg_boot_machine(img, count, 0x0FEDCBA987654321ULL);
  CHECK(superfriendo_core_snes_sram_import(b, file, 2100u) == (const char *)0);
  run_cart_guest(b, 8u, &r2);
  sg_expect(&r2, "boot 2", 0x600Du, 0u, 2u, 0xFC00u);
  printf("SRAM-GUEST boot1_clock=%llu boot2_clock=%llu\n", (unsigned long long)r1.clocks, (unsigned long long)r2.clocks);
  free(b);
  free(a);
  free(img);
}

/* The twin differs from the pass image at exactly three file offsets, listed as literals: the low byte of the 16-bit expected-sum
 * immediate (0x025F, 0x00 in the pass image, 0xFC00 little endian, and 0x01 in the twin, 0xFC01), and the low bytes of the header
 * complement (0x7FDC, 0xF7 to 0xF6) and checksum (0x7FDE, 0x08 to 0x09), which move by one because the byte sum moves by one.
 * Every other byte is compared by a loop. The twin reports 0xdead with bit 0x0002 only (sum word still 0xFC00, kind 1). */
static void case_sram_guest_fail(void) {
  uint32_t pass_n = 0u;
  uint32_t fail_n = 0u;
  uint8_t *pass = load_cart_image("diag-sram-pass.sfc", &pass_n);
  uint8_t *twin = load_cart_image("diag-sram-fail.sfc", &fail_n);
  struct sg_report r;
  superfriendo_core_snes *a;
  uint32_t i;
  CHECK(pass_n == 32768u && fail_n == 32768u);
  for (i = 0u; i < pass_n; i++) {
    if (i == 0x025Fu || i == 0x7FDCu || i == 0x7FDEu) continue;
    if (pass[i] != twin[i]) case_failf("SRAM images differ at unexpected offset 0x%X", (unsigned)i);
  }
  CHECK(pass[0x025Eu] == 0xC9u && pass[0x025Fu] == 0x00u && pass[0x0260u] == 0xFCu);
  CHECK(twin[0x025Fu] == 0x01u && twin[0x0260u] == 0xFCu);
  CHECK(pass[0x7FDCu] == 0xF7u && twin[0x7FDCu] == 0xF6u);
  CHECK(pass[0x7FDEu] == 0x08u && twin[0x7FDEu] == 0x09u);
  sg_check_header(twin, fail_n);
  CHECK(superfriendo_core_snes_validate_cart(twin, fail_n, 0u, 1u) == (const char *)0);
  a = sg_boot_machine(twin, fail_n, 0x0123456789ABCDEFULL);
  run_cart_guest(a, 8u, &r);
  sg_expect(&r, "fail twin", 0xDEADu, 0x0002u, 1u, 0xFC00u);
  free(a);
  free(twin);
  free(pass);
}

/* Controls, each of which must end as declared:
 * (a) boot 2 on a new machine without the file reads blank (kind 1): a power cycle without a file loses the data;
 * (b) a valid-CRC file whose payload byte 100 (p(100) = 100 xor 0xA5 = 0xC1) is changed to 0xC0 is accepted by the import and the
 *     guest, not the importer, judges it: 0xdead with bits 0x0002 (sum 0xFC00 - 1 = 0xFBFF) and 0x0004 (pattern), kind 2;
 * (c) a reload of the SAME machine after boot 1 with a new seed and no import has an all-zero array and reads blank (kind 1);
 * (d) the oracle itself rejects an impossible expectation (sum literal 0xFC01 against the pass image). */
static void case_sram_guest_controls(void) {
  uint32_t count = 0u;
  uint8_t *img = load_cart_image("diag-sram-pass.sfc", &count);
  uint8_t file[2100];
  struct sg_report r;
  superfriendo_core_snes *a;
  superfriendo_core_snes *b;
  uint32_t i;
  sg_check_header(img, count);
  a = sg_boot_machine(img, count, 0x0123456789ABCDEFULL);
  run_cart_guest(a, 8u, &r);
  sg_expect(&r, "boot 1", 0x600Du, 0u, 1u, 0xFC00u);
  sg_export_checked(a, file);
  /* (d) the impossible expectation is detected by the comparison (and the right one is accepted) */
  CHECK(sg_matches(&r, 0x600Du, 0u, 1u, 0xFC00u) == 1);
  CHECK(sg_matches(&r, 0x600Du, 0u, 1u, 0xFC01u) == 0);
  /* (a) new machine, no import */
  b = sg_boot_machine(img, count, 0x0FEDCBA987654321ULL);
  for (i = 0u; i < 32768u; i++) CHECK(b->cart.sram[i] == 0u);
  run_cart_guest(b, 8u, &r);
  sg_expect(&r, "boot 2 without import", 0x600Du, 0u, 1u, 0xFC00u);
  free(b);
  /* (b) valid-CRC file, one payload byte changed */
  CHECK(file[48u + 100u] == 0xC1u);
  file[48u + 100u] = 0xC0u;
  sram_test_put32(file, 2096u, sram_test_crc(file, 2096u));
  b = sg_boot_machine(img, count, 0x0FEDCBA987654321ULL);
  CHECK(superfriendo_core_snes_sram_import(b, file, 2100u) == (const char *)0);
  run_cart_guest(b, 8u, &r);
  sg_expect(&r, "boot 2 with a flipped byte", 0xDEADu, 0x0006u, 2u, 0xFBFFu);
  free(b);
  /* (c) same machine, second power-on of the same image with a new seed, no import */
  CHECK(a->cart.sram[0] == 0xA5u && a->cart.sram[100] == 0xC1u && a->cart.sram[2047] == 0x5Au);
  CHECK(superfriendo_core_snes_power_on_cart(a, 0x1111222233334444ULL, img, count, 0u, 1u) == (const char *)0);
  for (i = 0u; i < 32768u; i++)
    if (a->cart.sram[i] != 0u) case_failf("reload left cartridge RAM byte %u non-zero (%02x)", (unsigned)i, (unsigned)a->cart.sram[i]);
  run_cart_guest(a, 8u, &r);
  sg_expect(&r, "same-machine reload", 0x600Du, 0u, 1u, 0xFC00u);
  free(a);
  free(img);
}
