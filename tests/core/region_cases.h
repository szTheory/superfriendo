/*
 * region_cases.h - exhaustive region classifier cases (plan 54-03; prefix cart.). Included once by core_tests.c
 * immediately after cart_cases.h, whose cart_build and cart_put_pair helpers it reuses. Images are built in memory
 * (no file, no ledger row).
 *
 * Every expected value is derived by hand from the core's region table (snes_region_class) and from the
 * refusal order documented beside the rows; the core's own output is never the oracle. The table is total: every
 * one of the 256 byte values is classified, on both validators, through one admission call each.
 *
 * Classes (derived by hand, REGION-01/02):
 *   0x00, 0x01, 0x0D, 0x0F  declared NTSC          -> admit, region_source DECLARED
 *   0x02-0x0C, 0x11         PAL                    -> refuse snes.region-not-ntsc
 *   0x0E, 0x10, 0xFF        assumed NTSC           -> admit, region_source INFERRED
 *   every other byte        video system unknown   -> refuse snes.region-ambiguous
 * The boundary pairs 0x01/0x02, 0x0C/0x0D, 0x0D/0x0E, 0x0F/0x10, 0x11/0x12 and 0xFE/0xFF each change class; because
 * the classifier's arms are disjoint, no boundary byte's class depends on arm evaluation order.
 *
 * cart.region-class runs the same 256-value loop through both validators: the LoROM arm on a 32 KiB image with its
 * header at 0x7FC0 (region byte at 0x7FD9) and the HiROM arm on a 64 KiB image with its header at 0xFFC0 (region byte
 * at 0xFFD9, mapping 1). cart_build writes the pair 0x1234/0xEDCB, which is pair-consistent, so every accepted code
 * reaches the region gate rather than failing the checksum marker. The 64 KiB image is required because the HiROM
 * validator's truncated-header gate refuses anything smaller.
 *
 * The checksum marker (Phase 56, HEADER-01) is mismatch (2) on every accepted code: the declared pair 0x1234 never equals
 * the fold over the CART_FILL image for any region byte. Hand-derived: the LoROM fold is 0x7EFC + code (0x7EFC..0x7FFB for
 * code 0x00..0xFF) and the HiROM fold is 0xFEFE + code (0xFEFE..0xFFFD), so neither ever equals 0x1234. The header marker is
 * present (0) and the inference scores stay 0.
 */

static void case_cart_region_class(void) {
  uint8_t *img = (uint8_t *)malloc(0x8000u);
  uint8_t *img64 = (uint8_t *)malloc(0x10000u);
  superfriendo_core_admission desc;
  uint32_t code;
  uint32_t i;

  CHECK(img != NULL && img64 != NULL);

  for (code = 0u; code < 256u; code++) {
    const char *want;
    const char *actual;
    uint32_t declared;

    /* Hand-derived class of this byte: the same answer must come back from both validators. */
    if (code <= 0x01u || code == 0x0Du || code == 0x0Fu) want = (const char *)0;
    else if ((code >= 0x02u && code <= 0x0Cu) || code == 0x11u) want = "snes.region-not-ntsc";
    else if (code == 0x0Eu || code == 0x10u || code == 0xFFu) want = (const char *)0;
    else want = "snes.region-ambiguous";
    declared = (code <= 0x01u || code == 0x0Du || code == 0x0Fu);

    /* LoROM arm: 32 KiB image, header at 0x7FC0, region byte at 0x7FD9. */
    cart_build(img, 0x8000u, 0x7FC0u, 0x20u, 5u);
    img[0x7FD9u] = (uint8_t)code;
    memset(&desc, 0xA5, sizeof desc);
    actual = superfriendo_core_snes_admit(img, 0x8000u, 0u, 0u, &desc);
    if ((actual == (const char *)0) != (want == (const char *)0) ||
        (actual != (const char *)0 && strcmp(actual, want) != 0))
      case_failf("lorom region 0x%02X expected %s, got %s", (unsigned)code, want == (const char *)0 ? "accepted" : want,
                 actual == (const char *)0 ? "accepted" : actual);
    if (want == (const char *)0) {
      if (desc.region_source !=
          (declared ? SUPERFRIENDO_ADMISSION_SOURCE_DECLARED : SUPERFRIENDO_ADMISSION_SOURCE_INFERRED))
        case_failf("lorom region 0x%02X source expected %s, got %u", (unsigned)code, declared ? "declared" : "inferred",
                   (unsigned)desc.region_source);
      if (desc.reserved[0] != 2u || desc.reserved[1] != 0u || desc.reserved[2] != 0u || desc.reserved[3] != 0u)
        case_failf("lorom region 0x%02X markers expected checksum=mismatch header=present scores=0, got %u/%u/%u/%u",
                   (unsigned)code, (unsigned)desc.reserved[0], (unsigned)desc.reserved[1], (unsigned)desc.reserved[2],
                   (unsigned)desc.reserved[3]);
    } else {
      for (i = 0u; i < (uint32_t)sizeof desc; i++)
        if (((const uint8_t *)&desc)[i] != 0xA5u)
          case_failf("lorom region 0x%02X refusal changed the descriptor at byte %u", (unsigned)code, (unsigned)i);
    }

    /* HiROM arm: 64 KiB image, header at 0xFFC0, region byte at 0xFFD9, mapping 1. */
    cart_build(img64, 0x10000u, 0xFFC0u, 0x21u, 6u);
    img64[0xFFD9u] = (uint8_t)code;
    memset(&desc, 0xA5, sizeof desc);
    actual = superfriendo_core_snes_admit(img64, 0x10000u, 1u, 0u, &desc);
    if ((actual == (const char *)0) != (want == (const char *)0) ||
        (actual != (const char *)0 && strcmp(actual, want) != 0))
      case_failf("hirom region 0x%02X expected %s, got %s", (unsigned)code, want == (const char *)0 ? "accepted" : want,
                 actual == (const char *)0 ? "accepted" : actual);
    if (want == (const char *)0) {
      if (desc.region_source !=
          (declared ? SUPERFRIENDO_ADMISSION_SOURCE_DECLARED : SUPERFRIENDO_ADMISSION_SOURCE_INFERRED))
        case_failf("hirom region 0x%02X source expected %s, got %u", (unsigned)code, declared ? "declared" : "inferred",
                   (unsigned)desc.region_source);
      if (desc.reserved[0] != 2u || desc.reserved[1] != 0u || desc.reserved[2] != 0u || desc.reserved[3] != 0u)
        case_failf("hirom region 0x%02X markers expected checksum=mismatch header=present scores=0, got %u/%u/%u/%u",
                   (unsigned)code, (unsigned)desc.reserved[0], (unsigned)desc.reserved[1], (unsigned)desc.reserved[2],
                   (unsigned)desc.reserved[3]);
    } else {
      for (i = 0u; i < (uint32_t)sizeof desc; i++)
        if (((const uint8_t *)&desc)[i] != 0xA5u)
          case_failf("hirom region 0x%02X refusal changed the descriptor at byte %u", (unsigned)code, (unsigned)i);
    }
  }

  free(img64);
  free(img);
}
