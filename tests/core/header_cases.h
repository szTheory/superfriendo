/*
 * header_cases.h - header marker cases (Phase 56; prefix cart.). Included once by core_tests.c after size_cases.h, so
 * cart_build, cart_put_pair and the CHECK/case_failf helpers are visible. Images are built in memory (no file, no ledger
 * row).
 *
 * Every expected value is a literal derived by hand from the validate order and the documented checksum rule; the core's
 * own output is never the oracle. The fold helper below is an independent test-side implementation of the documented rule
 * (sum the normalized next_pow2 view with the four pair bytes preset to 0xFFFF/0x0000); it never calls the core.
 */

/* The marker vocabulary the descriptor records (Phase 56). */
#define HDR_CHECKSUM_ABSENT 0u
#define HDR_CHECKSUM_VERIFIED 1u
#define HDR_CHECKSUM_MISMATCH 2u
#define HDR_HEADER_PRESENT 0u
#define HDR_HEADER_ABSENT 1u

/* Test-side fold: the normalized next_pow2 view of `content` with the pair bytes at header_offset+0x1C..+0x1F replaced by
 * 0xFF, 0xFF, 0x00, 0x00 (docs/cart-map-sources.md row 12). The two-part map is the documented Phase 55 rule: the larger
 * block occupies the low mapped addresses and the smaller block repeats to the next power of two. */
static uint32_t hdr_fold(const uint8_t *content, uint32_t content_bytes, uint32_t header_offset) {
  uint32_t mapped = 1u;
  uint32_t low = 1u;
  uint32_t high = 0u;
  uint32_t sum = 0u;
  uint32_t i;
  uint32_t off;
  while (mapped < content_bytes) mapped <<= 1u;
  if ((content_bytes & (content_bytes - 1u)) != 0u) {
    while ((low << 1u) <= content_bytes) low <<= 1u;
    high = content_bytes - low;
  }
  for (i = 0u; i < mapped; i++) {
    uint32_t j = i & (mapped - 1u);
    off = (high == 0u) ? j : ((j < low) ? j : low + ((j - low) & (high - 1u)));
    if (off >= header_offset + 0x1Cu && off < header_offset + 0x20u)
      sum += (off == header_offset + 0x1Cu || off == header_offset + 0x1Du) ? 0xFFu : 0u;
    else
      sum += content[off];
  }
  return sum & 0xFFFFu;
}

/* cart.checksum-metadata (HEADER-01): the complement/checksum pair is metadata. A consistent pair records verified when
 * the fold matches and mismatch when it does not; an inconsistent or 0/0xFFFF pair records absent. Every row admits and
 * the header marker stays present (0). Hand-derived literals: the CART_FILL 32 KiB fold is 0x7EFD, so cart_build's pair
 * 0x1234 is a mismatch; the 4 MiB fold below is 0xFF59 with the one 0xAA byte at file 0x300000.
 *
 * The truncation falsifier is last: a 3 MiB prefix of a 4 MiB image passes every size and shape gate (next_pow2(3 MiB) =
 * 4 MiB) and records mismatch. The 3 MiB fold counts the middle 1 MiB block twice (0xFF04); the 4 MiB fold counts the
 * last block once, so the difference is exactly 0xAA - 0x55 = 0x55. */
static void case_cart_checksum_metadata(void) {
  uint8_t *img = (uint8_t *)malloc(0x400000u);
  superfriendo_core_admission desc;
  uint32_t fold;
  CHECK(img != NULL);

  /* 1. consistent pair with a matching fold -> verified (1) */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  fold = hdr_fold(img, 0x8000u, 0x7FC0u);
  cart_put_pair(img, 0x7FC0u, fold);
  memset(&desc, 0xA5, sizeof desc);
  CHECK(superfriendo_core_snes_admit(img, 0x8000u, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.reserved[0] == HDR_CHECKSUM_VERIFIED && desc.reserved[1] == HDR_HEADER_PRESENT);

  /* 2. consistent pair with a wrong fold -> mismatch (2) */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  memset(&desc, 0xA5, sizeof desc);
  CHECK(superfriendo_core_snes_admit(img, 0x8000u, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.reserved[0] == HDR_CHECKSUM_MISMATCH && desc.reserved[1] == HDR_HEADER_PRESENT);

  /* 3. inconsistent pair -> absent (0): complement 0xEDCC against the declared checksum 0x1234 */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FDCu] = 0xCCu;
  memset(&desc, 0xA5, sizeof desc);
  CHECK(superfriendo_core_snes_admit(img, 0x8000u, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.reserved[0] == HDR_CHECKSUM_ABSENT && desc.reserved[1] == HDR_HEADER_PRESENT);

  /* 4. checksum 0x0000 / complement 0xFFFF -> absent (0), never re-run through inference */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  cart_put_pair(img, 0x7FC0u, 0x0000u);
  memset(&desc, 0xA5, sizeof desc);
  CHECK(superfriendo_core_snes_admit(img, 0x8000u, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.reserved[0] == HDR_CHECKSUM_ABSENT && desc.reserved[1] == HDR_HEADER_PRESENT);

  /* 5. truncation falsifier: the 4 MiB image verifies, its 3 MiB prefix records mismatch */
  cart_build(img, 0x400000u, 0x7FC0u, 0x20u, 12u);
  img[0x300000u] = 0xAAu; /* one byte outside the 3 MiB prefix; the fill is 0x55 */
  fold = hdr_fold(img, 0x400000u, 0x7FC0u);
  cart_put_pair(img, 0x7FC0u, fold);
  memset(&desc, 0xA5, sizeof desc);
  CHECK(superfriendo_core_snes_admit(img, 0x400000u, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.reserved[0] == HDR_CHECKSUM_VERIFIED);
  memset(&desc, 0xA5, sizeof desc);
  CHECK(superfriendo_core_snes_admit(img, 0x300000u, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.reserved[0] == HDR_CHECKSUM_MISMATCH && desc.reserved[1] == HDR_HEADER_PRESENT);
  CHECK(desc.source_bytes == 0x300000u && desc.mapped_bytes == 0x400000u);

  free(img);
}

/* cart.structural-predicate (HEADER-02): the new checksum- and region-independent predicate sits beside the frozen
 * snes_header_looks_* ones. A declared LoROM header with a degenerate 0/0xFFFF pair is header=present with checksum
 * absent and admits; a 64 KiB image whose LoROM header carries the same degenerate pair is refused as a profile mismatch
 * under the HiROM profile, because the frozen predicate rejects the pair and the structural one accepts the fields. */
static void case_cart_structural_predicate(void) {
  uint8_t *img = (uint8_t *)malloc(0x10000u);
  superfriendo_core_admission desc;
  CHECK(img != NULL);

  /* declared LoROM header with an inconsistent (degenerate) pair: header present (0), checksum absent (0), admits */
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  cart_put_pair(img, 0x7FC0u, 0x0000u);
  memset(&desc, 0xA5, sizeof desc);
  CHECK(superfriendo_core_snes_admit(img, 0x8000u, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.reserved[0] == HDR_CHECKSUM_ABSENT && desc.reserved[1] == HDR_HEADER_PRESENT);
  CHECK(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 0u) == (const char *)0);

  /* 64 KiB image, stale-checksum LoROM header at 0x7FC0: the frozen looks_lorom predicate rejects the degenerate pair,
   * the structural LoROM predicate accepts the fields, so the HiROM profile answers a profile mismatch */
  cart_build(img, 0x10000u, 0x7FC0u, 0x20u, 6u);
  cart_put_pair(img, 0x7FC0u, 0x0000u);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x10000u, 1u, 0u), "snes.mapping-profile-mismatch") == 0);
  /* the same image is accepted under the LoROM profile: the pair is metadata, never a header-presence test */
  CHECK(superfriendo_core_snes_validate_cart(img, 0x10000u, 0u, 0u) == (const char *)0);

  free(img);
}

/* cart.header-inference (HEADER-03): a headerless image admits only when exactly one mapping candidate qualifies.
 * The mode-zeroed pass image scores LoROM 2 (reset 0x8000 maps to file 0x0000, the SEI tools/gen-s0.c emits) and
 * HiROM 0 (0xFFFC is past the 32 KiB image), so it admits as inferred LoROM with all three sources INFERRED. The
 * guest still runs through the same LoROM bus mapping and reports pass. Both candidates at 2 refuses ambiguous, a
 * zero-filled image refuses missing, and HiROM content under the LoROM profile refuses a profile mismatch. */
static void case_cart_header_inference(void) {
  uint32_t pass_bytes = 0u;
  uint8_t *pass = load_s0_image("diag-s0-pass.sfc", &pass_bytes);
  uint8_t *img = (uint8_t *)malloc(0x10000u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_admission desc;
  superfriendo_core_sys *s;
  const char *refusal;
  const uint64_t line_clocks = 1364u;
  uint32_t start_line;
  uint32_t lines_to_vblank;
  uint64_t vblank_clock;
  uint32_t version;
  uint32_t verdict;
  uint32_t failure_bits;
  uint32_t i;
  CHECK(pass != NULL && pass_bytes == 0x8000u && img != NULL && snes != NULL);

  /* 1. exactly one candidate (LoROM) admits: header absent, all three sources inferred, both scores recorded */
  pass[0x7FD5u] = 0x00u;
  memset(&desc, 0xA5, sizeof desc);
  CHECK(superfriendo_core_snes_admit(pass, pass_bytes, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.mapping == 0u && desc.mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED &&
        desc.region_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED &&
        desc.size_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED);
  CHECK(desc.reserved[0] == HDR_CHECKSUM_ABSENT && desc.reserved[1] == HDR_HEADER_ABSENT && desc.reserved[2] == 2u &&
        desc.reserved[3] == 0u);
  /* 2. the guest report through the same bus mapping and the tag read at $00:8000 (file 0x0000, the SEI entry) */
  refusal = superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, pass, pass_bytes, 0u, 0u);
  if (refusal != (const char *)0) case_failf("inferred image refused: %s", refusal);
  CHECK(snes->cart.admit.mapping_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED &&
        snes->cart.admit.region_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED &&
        snes->cart.admit.size_source == SUPERFRIENDO_ADMISSION_SOURCE_INFERRED);
  CHECK(snes->cart.admit.reserved[1] == HDR_HEADER_ABSENT && snes->cart.admit.reserved[2] == 2u &&
        snes->cart.admit.reserved[3] == 0u);
  s = &snes->state;
  /* The S0 guest captures the auto pad and compares it with the input the seed derives; the same 0x0A52 transition
   * s0_expect_guest queues makes the report a pass. */
  CHECK(superfriendo_core_snes_queue_input(s, 0u, 0x0A52u, 0u) == SUPERFRIENDO_SNES_INPUT_OK);
  start_line = (uint32_t)(s->phase0 / line_clocks);
  lines_to_vblank = (224u + 262u - start_line) % 262u;
  if (lines_to_vblank == 0u) lines_to_vblank = 262u;
  vblank_clock = line_clocks - (s->phase0 % line_clocks) + (uint64_t)(lines_to_vblank - 1u) * line_clocks;
  CHECK(superfriendo_core_sys_run(s, vblank_clock) == SUPERFRIENDO_RUN_TARGET && s->fault == SUPERFRIENDO_FAULT_NONE);
  CHECK(superfriendo_core_sys_run(s, 90000u) == SUPERFRIENDO_RUN_TARGET && s->fault == SUPERFRIENDO_FAULT_NONE);
  version = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F00u));
  verdict = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F01u)) |
            (SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F02u)) << 8);
  failure_bits = SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F03u)) |
                 (SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x7E1F04u)) << 8);
  if (version != 1u || verdict != 0x600Du || failure_bits != 0u)
    case_failf("inferred guest version=%u verdict=%04x failure_bits=%04x", (unsigned)version, (unsigned)verdict,
               (unsigned)failure_bits);
  CHECK(cart_peek_byte(snes, 0x008000u) == 0x78u);

  /* 3. both candidates at 2 -> snes.header-ambiguous. A 64 KiB image with mode 0x00 at both header offsets (so no
   * structural HiROM header exists), both reset vectors 0x8000 and both target bytes 0x78: LoROM reads file 0x0000,
   * HiROM reads file 0x8000. */
  for (i = 0u; i < 0x10000u; i++) img[i] = (uint8_t)CART_FILL;
  img[0x7FD5u] = 0x00u;
  img[0xFFD5u] = 0x00u;
  img[0x7FFCu] = 0x00u;
  img[0x7FFDu] = 0x80u;
  img[0xFFFCu] = 0x00u;
  img[0xFFFDu] = 0x80u;
  img[0x0000u] = 0x78u;
  img[0x8000u] = 0x78u;
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x10000u, 0u, 0u), "snes.header-ambiguous") == 0);
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x10000u, 1u, 0u), "snes.header-ambiguous") == 0);

  /* 4. neither candidate at 2 -> snes.header-missing (zero fill: both reset vectors are 0x0000) */
  for (i = 0u; i < 0x8000u; i++) img[i] = 0u;
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 0u), "snes.header-missing") == 0);

  /* 5. HiROM content under the LoROM profile -> snes.mapping-profile-mismatch: a plausible HiROM vector at 0xFFFC
   * (target file 0x8000) and no plausible LoROM candidate (reset 0x0000) */
  for (i = 0u; i < 0x10000u; i++) img[i] = (uint8_t)CART_FILL;
  img[0x7FD5u] = 0x00u;
  img[0xFFD5u] = 0x00u;
  img[0x7FFCu] = 0x00u;
  img[0x7FFDu] = 0x00u;
  img[0xFFFCu] = 0x00u;
  img[0xFFFDu] = 0x80u;
  img[0x8000u] = 0x78u;
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x10000u, 0u, 0u), "snes.mapping-profile-mismatch") == 0);

  free(snes);
  free(img);
  free(pass);
}

/* cart.battery-no-infer (HEADER-04): the battery profile never infers a missing header. SRAM sizing reads 0x7FD8, which
 * an absent header does not declare, so the mode-zeroed pass image under allow_sram 1 refuses snes.header-missing; the
 * descriptor and the whole envelope stay byte-identical (poisoned with 0xA5 first). */
static void case_cart_battery_no_infer(void) {
  uint32_t pass_bytes = 0u;
  uint8_t *pass = load_s0_image("diag-s0-pass.sfc", &pass_bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_admission desc;
  uint32_t i;
  CHECK(pass != NULL && pass_bytes == 0x8000u && snes != NULL);
  pass[0x7FD5u] = 0x00u;
  CHECK(strcmp(superfriendo_core_snes_validate_cart(pass, pass_bytes, 0u, 1u), "snes.header-missing") == 0);
  memset(&desc, 0xA5, sizeof desc);
  CHECK(strcmp(superfriendo_core_snes_admit(pass, pass_bytes, 0u, 1u, &desc), "snes.header-missing") == 0);
  for (i = 0u; i < (uint32_t)sizeof(desc); i++) CHECK(((const uint8_t *)&desc)[i] == 0xA5u);
  memset(snes, 0xA5, sizeof(*snes));
  CHECK(strcmp(superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, pass, pass_bytes, 0u, 1u),
               "snes.header-missing") == 0);
  for (i = 0u; i < (uint32_t)sizeof(*snes); i++) CHECK(((const uint8_t *)snes)[i] == 0xA5u);
  free(snes);
  free(pass);
}

/* cart.unmodelled-mapping (HEADER-04): S-DD1 (0x22/0x32), SA-1 (0x23/0x33) and SPC7110 (0x2A/0x3A) with sane fields
 * refuse snes.mapping-unsupported on both profiles. The negative control is an incidental 0x22 on an insane header
 * (type 1 at 0x7FD6 makes fields-sane false): it is not refused for that reason, falls through to inference and
 * refuses snes.header-missing because the fill 0x55 is not a plausible entry opcode. */
static void case_cart_unmodelled_mapping(void) {
  static const uint32_t modes[6] = {0x22u, 0x23u, 0x2Au, 0x32u, 0x33u, 0x3Au};
  uint8_t *img = (uint8_t *)malloc(0x10000u);
  uint32_t i;
  CHECK(img != NULL);
  for (i = 0u; i < 6u; i++) {
    cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
    img[0x7FD5u] = (uint8_t)modes[i];
    if (strcmp(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 0u), "snes.mapping-unsupported") != 0)
      case_failf("LoROM mode %02x expected snes.mapping-unsupported", (unsigned)modes[i]);
    cart_build(img, 0x10000u, 0xFFC0u, 0x21u, 6u);
    img[0xFFD5u] = (uint8_t)modes[i];
    if (strcmp(superfriendo_core_snes_validate_cart(img, 0x10000u, 1u, 0u), "snes.mapping-unsupported") != 0)
      case_failf("HiROM mode %02x expected snes.mapping-unsupported", (unsigned)modes[i]);
  }
  cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
  img[0x7FD5u] = 0x22u;
  img[0x7FD6u] = 0x01u; /* type 1: fields-sane false, so the unmodelled gate must not fire */
  CHECK(strcmp(superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 0u), "snes.header-missing") == 0);
  free(img);
}

/* One image of cart.chip-header: cart_build's header at `hdr` (consistent pair 0x1234, size code 5 or 6), then the map,
 * chipset and SRAM size bytes replaced, and SEI at the reset target so that headerless inference would admit it. */
static void chip_build(uint8_t *img, uint32_t count, uint32_t hdr, uint32_t mode, uint32_t type, uint32_t sram) {
  cart_build(img, count, hdr, hdr == 0x7FC0u ? 0x20u : 0x21u, count == 0x8000u ? 5u : 6u);
  img[hdr + 0x15u] = (uint8_t)mode;
  img[hdr + 0x16u] = (uint8_t)type;
  img[hdr + 0x18u] = (uint8_t)sram;
  img[hdr == 0x7FC0u ? 0x0000u : 0x8000u] = 0x78u;
}

static const char *chip_word(const char *answer) { return answer == (const char *)0 ? "accepted" : answer; }

static int chip_same(const char *answer, const char *expected) {
  if (answer == (const char *)0 || expected == (const char *)0) return answer == expected;
  return strcmp(answer, expected) == 0;
}

static int chip_untouched(const void *object, size_t bytes) {
  size_t i;
  for (i = 0u; i < bytes; i++)
    if (((const uint8_t *)object)[i] != 0xA5u) return 0;
  return 1;
}

/* cart.chip-header (D-81-01): a cartridge header that names a chip (an S-DD1, SA-1 or SPC7110 map mode with a chipset byte
 * of the same family), with a sane size code and reset vector and a consistent non-degenerate complement/checksum pair,
 * refuses snes.mapping-unsupported under the LoROM, LoROM battery and HiROM profiles, whatever its SRAM size byte. The
 * controls run first and keep the headerless answers: admitted by inference on the plain LoROM profile, refused
 * snes.header-missing by the battery profile. The two pair controls match every other field the rule reads. An image that
 * matches every field the rule reads, the pair included, cannot be told from a chip header and is refused by design.
 * Mismatches are collected so that one run shows every row that answers differently. */
static void case_cart_chip_header(void) {
  static const struct {
    uint32_t mode;
    uint32_t type;
    uint32_t size_code;
    uint32_t complement;
    uint32_t checksum;
  } plain[6] = {
      {0x23u, 0x45u, 0x05u, 0xEDCBu, 0x1234u}, /* chipset of another family */
      {0x23u, 0x32u, 0x05u, 0xEDCBu, 0x1234u}, /* chipset low nibble below 3 */
      {0x23u, 0x35u, 0x0Du, 0xEDCBu, 0x1234u}, /* ROM size code above 12 */
      {0x55u, 0x35u, 0x05u, 0xEDCBu, 0x1234u}, /* not a chip map mode */
      {0x23u, 0x35u, 0x05u, 0xEDCCu, 0x1234u}, /* inconsistent pair */
      {0x23u, 0x35u, 0x05u, 0xFFFFu, 0x0000u}, /* degenerate pair */
  };
  static const struct {
    uint32_t count;
    uint32_t hdr;
    uint32_t mode;
    uint32_t type;
    uint32_t sram;
  } chip[7] = {
      {0x10000u, 0x7FC0u, 0x23u, 0x35u, 0x03u}, {0x10000u, 0x7FC0u, 0x33u, 0x34u, 0x03u},
      {0x10000u, 0x7FC0u, 0x32u, 0x45u, 0x03u}, {0x10000u, 0x7FC0u, 0x22u, 0x43u, 0x00u},
      {0x10000u, 0xFFC0u, 0x3Au, 0xF5u, 0x03u}, {0x10000u, 0xFFC0u, 0x2Au, 0xF9u, 0x03u},
      {0x8000u, 0x7FC0u, 0x23u, 0x35u, 0x03u}, /* no 0xFFC0 window and too small for the HiROM profile */
  };
  static const uint32_t profile[3][2] = {{0u, 0u}, {0u, 1u}, {1u, 0u}}; /* (mapping, sram_allowed) */
  uint8_t *img = (uint8_t *)malloc(0x10000u);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_admission desc;
  char report[8192];
  size_t used = 0u;
  uint32_t bad = 0u;
  uint32_t i;
  uint32_t j;
  CHECK(img != NULL && snes != NULL);
  report[0] = '\0';

  for (i = 0u; i < 6u; i++) {
    const char *open;
    const char *battery;
    uint32_t inferred;
    chip_build(img, 0x8000u, 0x7FC0u, plain[i].mode, plain[i].type, 0x03u);
    img[0x7FD7u] = (uint8_t)plain[i].size_code;
    img[0x7FDCu] = (uint8_t)(plain[i].complement & 0xFFu);
    img[0x7FDDu] = (uint8_t)(plain[i].complement >> 8);
    img[0x7FDEu] = (uint8_t)(plain[i].checksum & 0xFFu);
    img[0x7FDFu] = (uint8_t)(plain[i].checksum >> 8);
    memset(&desc, 0xA5, sizeof desc);
    open = superfriendo_core_snes_admit(img, 0x8000u, 0u, 0u, &desc);
    inferred = (open == (const char *)0 && desc.reserved[1] == HDR_HEADER_ABSENT) ? 1u : 0u;
    battery = superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 1u);
    if (inferred == 0u || !chip_same(battery, "snes.header-missing")) {
      bad++;
      if (used < sizeof report)
        used += (size_t)snprintf(report + used, sizeof report - used,
                                 "# control %u mode %02x type %02x: (0,0) %s inferred=%u, (0,1) %s\n", (unsigned)i,
                                 (unsigned)plain[i].mode, (unsigned)plain[i].type, chip_word(open), (unsigned)inferred,
                                 chip_word(battery));
    }
  }
  {
    const char *declared;
    chip_build(img, 0x8000u, 0x7FC0u, 0x20u, 0x35u, 0x00u);
    declared = superfriendo_core_snes_validate_cart(img, 0x8000u, 0u, 0u);
    if (!chip_same(declared, "snes.cartridge-unsupported")) {
      bad++;
      if (used < sizeof report)
        used += (size_t)snprintf(report + used, sizeof report - used, "# control mode 20 type 35: (0,0) %s\n",
                                 chip_word(declared));
    }
  }

  for (i = 0u; i < 7u; i++) {
    uint32_t profiles = chip[i].count == 0x8000u ? 2u : 3u;
    chip_build(img, chip[i].count, chip[i].hdr, chip[i].mode, chip[i].type, chip[i].sram);
    for (j = 0u; j < profiles; j++) {
      const char *expected = "snes.mapping-unsupported";
      const char *validated = superfriendo_core_snes_validate_cart(img, chip[i].count, profile[j][0], profile[j][1]);
      const char *admitted;
      const char *powered;
      int desc_clean;
      int snes_clean;
      memset(&desc, 0xA5, sizeof desc);
      admitted = superfriendo_core_snes_admit(img, chip[i].count, profile[j][0], profile[j][1], &desc);
      desc_clean = chip_untouched(&desc, sizeof desc);
      memset(snes, 0xA5, sizeof(*snes));
      powered = superfriendo_core_snes_power_on_cart(snes, 0x0123456789ABCDEFULL, img, chip[i].count, profile[j][0],
                                                     profile[j][1]);
      snes_clean = chip_untouched(snes, sizeof(*snes));
      if (!chip_same(validated, expected) || !chip_same(admitted, expected) || !chip_same(powered, expected) ||
          !desc_clean || !snes_clean) {
        bad++;
        if (used < sizeof report)
          used += (size_t)snprintf(
              report + used, sizeof report - used,
              "# header %04x bytes %u mode %02x type %02x mapping %u sram_allowed %u: validate %s, admit %s%s, "
              "power_on %s%s\n",
              (unsigned)chip[i].hdr, (unsigned)chip[i].count, (unsigned)chip[i].mode, (unsigned)chip[i].type,
              (unsigned)profile[j][0], (unsigned)profile[j][1], chip_word(validated), chip_word(admitted),
              desc_clean ? "" : " (descriptor written)", chip_word(powered), snes_clean ? "" : " (envelope written)");
      }
    }
  }

  free(snes);
  free(img);
  if (bad != 0u) case_failf("%u mismatching rows\n%s", (unsigned)bad, report);
}
