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
 * 0x1234 is a mismatch; the 4 MiB fold below is 0xFF53 with the one 0xAA byte at file 0x300000.
 *
 * The truncation falsifier is last: a 3 MiB prefix of a 4 MiB image passes every size and shape gate (next_pow2(3 MiB) =
 * 4 MiB) and records mismatch. The 3 MiB fold counts the middle 1 MiB block twice (0xFEFE); the 4 MiB fold counts the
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
