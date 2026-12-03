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

/* Scratch for one pin row: the envelope is filled with 0xA5 before the row and must stay that way on a refusal. */
static void cart_expect_both(xkq_core_snes *snes, const uint8_t *rom, uint32_t count, const char *expected, uint32_t row) {
  const char *actual = xkq_core_snes_validate(rom, count);
  uint32_t i;
  if ((actual == (const char *)0) != (expected == (const char *)0) ||
      (actual != (const char *)0 && strcmp(actual, expected) != 0))
    case_failf("row %u validate expected %s, got %s", (unsigned)row, expected == (const char *)0 ? "accepted" : expected,
               actual == (const char *)0 ? "accepted" : actual);
  memset(snes, 0xA5, sizeof(*snes));
  actual = xkq_core_snes_power_on(snes, 0x0123456789ABCDEFULL, rom, count);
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
 * Order of validate (read from the core validator at the commit before the refactor): null, too-small, over-cap, copier prefix,
 * not power of two, header truncated, ambiguity (>= 64 KiB), mode, type, sram, region (0xFF ambiguous, > 1 not-ntsc),
 * reset, checksum pair, declared size (> 12 invalid, else mismatch). */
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
      {0x7FD5u, 0x22u, "snes.header-missing"},
      {0x7FD5u, 0x23u, "snes.header-missing"},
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
      /* region: 0 and 1 accepted; 2 and 0x10 are not NTSC input; 0xFF is ambiguous */
      {0x7FD9u, 0x00u, (const char *)0},
      {0x7FD9u, 0x01u, (const char *)0},
      {0x7FD9u, 0x02u, "snes.region-not-ntsc"},
      {0x7FD9u, 0x10u, "snes.region-not-ntsc"},
      {0x7FD9u, 0xFFu, "snes.region-ambiguous"},
      /* declared size: code 13 invalid (> 12); codes 4 (16 KiB) and 6 (64 KiB) mismatch the 32 KiB image */
      {0x7FD7u, 0x0Du, "snes.declared-size-invalid"},
      {0x7FD7u, 0x04u, "snes.declared-size-mismatch"},
      {0x7FD7u, 0x06u, "snes.declared-size-mismatch"},
  };
  uint32_t i;
  uint32_t row = 0u;
  uint8_t *img = (uint8_t *)malloc(XKQ_SNES_ROM_MAX_BYTES * 2u);
  xkq_core_snes *snes = (xkq_core_snes *)malloc(sizeof(xkq_core_snes));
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
  cart_expect_both(snes, img, 33280u, "snes.copier-prefix", row++);   /* 32768 + 512 */
  cart_expect_both(snes, img, 66048u, "snes.copier-prefix", row++);   /* 65536 + 512 */
  cart_expect_both(snes, img, 2097664u, "snes.copier-prefix", row++); /* 2097152 + 512 */
  cart_expect_both(snes, img, 40000u, "snes.size-not-power-of-two", row++);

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

  /* checksum pair: complement off by one; checksum 0 with complement FFFF; checksum FFFF with complement 0 */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FDCu] = 0xCCu; /* complement 0xEDCC, checksum 0x1234: xor = 0xFFF8 */
  cart_expect_both(snes, img, 0x8000u, "snes.checksum-invalid", row++);
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  cart_put_pair(img, 0x7FC0u, 0x0000u);
  cart_expect_both(snes, img, 0x8000u, "snes.checksum-invalid", row++);
  cart_put_pair(img, 0x7FC0u, 0xFFFFu);
  cart_expect_both(snes, img, 0x8000u, "snes.checksum-invalid", row++);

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

  /* 64 KiB with a valid HiROM-shaped header at 0xFFC0 (map 0x21) and zero at 0x7FD5: the LoROM path never probes 0xFFC0 */
  cart_build(img, 0x10000u, 0xFFC0u, 0x21u, 6u);
  img[0x7FD5u] = 0x00u;
  cart_expect_both(snes, img, 0x10000u, "snes.header-missing", row++);

  /* at least 40 images were exercised (the count is hand-derived: 1 + 1 + 8 + 27 + 2 + 3 + 4 + 2 + 1 = 49 rows) */
  CHECK(row == 49u);
  free(snes);
  free(img);
}

/* ---- Task 1 tracer: one HiROM row end to end (cart block, tag, bus translation, peek) ---- */

static uint32_t cart_peek_byte(xkq_core_snes *snes, uint32_t addr24) {
  return XKQ_BUS_BYTE(xkq_core_bus_peek(&snes->state, addr24));
}

/* Hand-derived: HiROM $C1:0100 is bank 0xC1 & 0x3F = 1, offset 0x0100, file index (1 << 16) | 0x0100 = 0x010100. The tag
 * sits at that literal file offset; the alias alternatives (bank << 15, mask 0x1F, the LoROM formula) read other bytes. */
static void case_cart_hirom_tracer(void) {
  const uint32_t count = 4194304u;
  uint8_t *img = (uint8_t *)malloc(count);
  xkq_core_snes *snes = (xkq_core_snes *)malloc(sizeof(xkq_core_snes));
  uint32_t i;
  CHECK(img != NULL && snes != NULL);
  cart_build(img, count, 0xFFC0u, 0x21u, 12u);
  img[0x010100u] = 0xA1u;
  img[0x010101u] = 0xB2u;
  img[0x010102u] = 0xC3u;
  img[0x010103u] = 0xD4u;
  CHECK(xkq_core_snes_validate_cart(img, count, 1u, 0u) == (const char *)0);
  CHECK(xkq_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, count, 1u, 0u) == (const char *)0);
  CHECK(cart_peek_byte(snes, 0xC10100u) == 0xA1u);
  CHECK(cart_peek_byte(snes, 0xC10101u) == 0xB2u);
  CHECK(cart_peek_byte(snes, 0xC10102u) == 0xC3u);
  CHECK(cart_peek_byte(snes, 0xC10103u) == 0xD4u);
  CHECK(cart_peek_byte(snes, 0xC10104u) == CART_FILL);
  /* twin: the same image has no LoROM header at 0x7FC0, so the LoROM validator refuses it */
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(strcmp(xkq_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, count, 0u, 0u), "snes.header-missing") == 0);
  for (i = 0u; i < (uint32_t)sizeof(*snes); i++) CHECK(((const uint8_t *)snes)[i] == 0xA5u);
  free(snes);
  free(img);
}
