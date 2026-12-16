/*
 * size_cases.h - size and mapping cases (Phase 55; prefix cart.size-). Included once by core_tests.c after
 * region_cases.h, so cart_build, cart_build_copier and cart_peek_byte from cart_cases.h are already visible.
 * Every expected value is a literal derived by hand from the two-part rule (the larger power-of-two block at low
 * mapped addresses, the smaller block repeated to the next power of two) and the LoROM index formula
 * ((bank & 0x7F) << 15) | (off & 0x7FFF); the core's own output is never the oracle.
 *
 * The discriminating tag addresses: file 0x108000 is read at $21:8000 (index 0x108000), which a naive
 * index & (byte_count - 1) mask would resolve to file 0x008000; file 0x208000 is read at $61:8000 (index 0x308000).
 */

/* cart.size-map (SIZE-01/02/03): a 3 MiB LoROM image (0x200000 + 0x100000, two distinct powers) admits, is described
 * as 0x300000/0x400000, and is read through the two-part map: $21:8000 returns the tag at file 0x108000, $61:8000 the
 * tag at file 0x208000, and the byte a naive mask would return (file 0x008000, read at $01:8000) stays the fill. */
static void case_cart_size_map(void) {
  const uint32_t count = 0x300000u;
  uint8_t *img = (uint8_t *)malloc(count);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_admission desc;
  CHECK(img != NULL && snes != NULL);
  cart_build(img, count, 0x7FC0u, 0x20u, 12u); /* declared 4 MiB = next_pow2(0x300000) */
  img[0x108000u] = 0xA7u; /* $21:8000 -> index 0x108000 -> file 0x108000 */
  img[0x208000u] = 0xB3u; /* $61:8000 -> index 0x308000 -> file 0x208000 */
  CHECK(superfriendo_core_snes_validate(img, count) == (const char *)0);
  memset(&desc, 0xA5, sizeof(desc));
  CHECK(superfriendo_core_snes_admit(img, count, 0u, 0u, &desc) == (const char *)0);
  CHECK(desc.source_bytes == 0x300000u && desc.mapped_bytes == 0x400000u && desc.mapping == 0u);
  CHECK(superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, img, count) == (const char *)0);
  CHECK(snes->rom.bytes == img && snes->rom.byte_count == count);
  CHECK(cart_peek_byte(snes, 0x218000u) == 0xA7u);       /* the larger block at low addresses */
  CHECK(cart_peek_byte(snes, 0x618000u) == 0xB3u);       /* the smaller block's second copy */
  CHECK(cart_peek_byte(snes, 0x018000u) == CART_FILL);   /* file 0x008000: what index & (size-1) would return for $21:8000 */
  CHECK(snes->cart.admit.source_bytes == 0x300000u && snes->cart.admit.mapped_bytes == 0x400000u);
  free(snes);
  free(img);
}

/* cart.size-shape (SIZE-01, SIZE-05): the shape boundary over eight sizes plus the unchanged cap constants. Each row
 * carries the size code its expected verdict assumes, so no row's header contradicts its assertion; for a refused shape
 * the code is inert because the shape gate precedes every header read. */
static void case_cart_size_shape(void) {
  static const struct {
    uint32_t bytes;
    uint32_t size_code;
    const char *expected;
  } rows[] = {
      {0x8000u, 5u, (const char *)0},                   /* power of two */
      {0x8001u, 5u, "snes.declared-size-mismatch"},     /* 32768 + 1: two-power sum; declared 32768 vs next_pow2 65536 */
      {0xE000u, 6u, "snes.size-unsupported-shape"},     /* 0x8000 + 0x4000 + 0x2000: three powers */
      {0x300000u, 12u, (const char *)0},                /* 0x200000 + 0x100000: two powers */
      {0x380000u, 12u, "snes.size-unsupported-shape"},  /* 0x200000 + 0x100000 + 0x80000: three powers */
      {0x400000u, 12u, (const char *)0},                /* power of two */
      {40000u, 5u, "snes.size-unsupported-shape"},      /* four powers */
      {0x500000u, 12u, "snes.size-over-cap"},           /* 5 MiB: the cap precedes the shape test */
  };
  uint32_t r;
  CHECK(SUPERFRIENDO_SNES_ROM_MIN_BYTES == 32768u);
  CHECK(SUPERFRIENDO_SNES_ROM_MAX_BYTES == 4194304u);
  for (r = 0u; r < (uint32_t)(sizeof(rows) / sizeof(rows[0])); r++) {
    uint8_t *img = (uint8_t *)malloc(rows[r].bytes);
    const char *actual;
    CHECK(img != NULL);
    cart_build(img, rows[r].bytes, 0x7FC0u, 0x20u, rows[r].size_code);
    actual = superfriendo_core_snes_validate(img, rows[r].bytes);
    if ((actual == (const char *)0) != (rows[r].expected == (const char *)0) ||
        (actual != (const char *)0 && strcmp(actual, rows[r].expected) != 0))
      case_failf("shape row %u (%u bytes) expected %s, got %s", (unsigned)r, (unsigned)rows[r].bytes,
                 rows[r].expected == (const char *)0 ? "accepted" : rows[r].expected,
                 actual == (const char *)0 ? "accepted" : actual);
    free(img);
  }
}

/* cart.size-mirror (SIZE-01/02/03, plan 55-02): the generated 3 MiB LoROM guest reads its tag at file 0x108000 through
 * $21:8000 and its top-mirror tag at file 0x208000 through $61:8000, writes version 1 / verdict 0x600D / failure bits 0,
 * and the descriptor records source 0x300000 / mapped 0x400000. The byte a naive mask would read for $21:8000 is file
 * 0x008000 (read at $01:8000, whose LoROM index is 0x008000) and stays the fill byte, not the tag. */
static void case_cart_size_mirror(void) {
  superfriendo_core_snes *snes = (superfriendo_core_snes *)0;
  uint8_t *image = (uint8_t *)0;
  size_expect_guest("diag-size-3m.sfc", 0x600Du, 0u, 0xA7u, 0xB3u, &snes, &image);
  CHECK(snes->rom.bytes == image);
  CHECK(snes->rom.byte_count == 0x300000u);
  CHECK(snes->cart.admit.source_bytes == 0x300000u);
  CHECK(snes->cart.admit.mapped_bytes == 0x400000u);
  CHECK(cart_peek_byte(snes, 0x018000u) == 0x5Au); /* file 0x008000: the naive-mask alternative, the fill byte */
  CHECK(cart_peek_byte(snes, 0x018000u) != 0xA7u);
  free(snes);
  free(image);
}

/* cart.size-copier (SIZE-04, plan 55-02): the 3 MiB + 512 copier image is stripped before any size or header gate, so
 * the same guest returns 0x600D through the stripped view, rom.bytes sits 512 bytes into the file, and the descriptor
 * still records source 0x300000 / mapped 0x400000. */
static void case_cart_size_copier(void) {
  superfriendo_core_snes *snes = (superfriendo_core_snes *)0;
  uint8_t *image = (uint8_t *)0;
  size_expect_guest("diag-size-3m-copier.sfc", 0x600Du, 0u, 0xA7u, 0xB3u, &snes, &image);
  CHECK(snes->rom.bytes == image + 512u);
  CHECK(snes->rom.byte_count == 0x300000u);
  CHECK(snes->cart.admit.source_bytes == 0x300000u);
  CHECK(snes->cart.admit.mapped_bytes == 0x400000u);
  free(snes);
  free(image);
}

/* cart.size-shape-fixture (SIZE-01, plan 55-02): the 3.5 MiB three-power image refuses snes.size-unsupported-shape through
 * both entry points, and the refused envelope stays byte-identical (poisoned with 0xA5 before each call). */
static void case_cart_size_shape_fixture(void) {
  uint32_t bytes = 0u;
  uint8_t *image = load_size_image("diag-size-shape.sfc", &bytes);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  const char *actual;
  uint32_t i;
  CHECK(snes != NULL);
  CHECK(bytes == 0x380000u);
  memset(snes, 0xA5, sizeof(*snes));
  actual = superfriendo_core_snes_validate(image, bytes);
  if (actual == (const char *)0 || strcmp(actual, "snes.size-unsupported-shape") != 0)
    case_failf("shape fixture validate expected snes.size-unsupported-shape, got %s",
               actual == (const char *)0 ? "accepted" : actual);
  actual = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, bytes);
  if (actual == (const char *)0 || strcmp(actual, "snes.size-unsupported-shape") != 0)
    case_failf("shape fixture power_on expected snes.size-unsupported-shape, got %s",
               actual == (const char *)0 ? "accepted" : actual);
  for (i = 0u; i < sizeof(*snes); i++)
    if (((const uint8_t *)snes)[i] != 0xA5u) case_failf("shape refusal changed the envelope at byte %u", (unsigned)i);
  free(snes);
  free(image);
}

/* cart.size-snapshot (SIZE-05, plan 55-03): the 3 MiB + 512 copier image (stripped content 0x300000) round-trips through a
 * snapshot. The refusal is NULL, the writer returns the pinned 528476 bytes, a second machine loaded with the same image
 * accepts the restore, and the restore zeroes the admission descriptor field by field (source_bytes == 0) while the
 * stripped rom view and the three size pins stay unchanged. */
static void case_cart_size_snapshot(void) {
  uint32_t bytes = 0u;
  uint8_t *image = load_size_image("diag-size-3m-copier.sfc", &bytes);
  superfriendo_core_snes *a = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  superfriendo_core_snes *b = (superfriendo_core_snes *)malloc(sizeof(superfriendo_core_snes));
  uint8_t *snap = (uint8_t *)malloc(SUPERFRIENDO_SNAPSHOT_BYTES);
  const char *why = (const char *)0;
  uint32_t advanced = 7u;
  uint32_t audio = 7u;
  uint64_t delta = 7u;
  CHECK(a != NULL && b != NULL && snap != NULL);
  CHECK(bytes == 0x300200u);
  CHECK(SUPERFRIENDO_SNAPSHOT_BYTES == 528476u);
  CHECK(superfriendo_core_snes_power_on(a, 0x0123456789ABCDEFULL, image, bytes) == (const char *)0);
  CHECK(superfriendo_core_snes_power_on(b, 0x0123456789ABCDEFULL, image, bytes) == (const char *)0);
  /* the three size pins before the snapshot: stripped content length, source and mapped span */
  CHECK(a->rom.bytes == image + 512u && a->rom.byte_count == 0x300000u);
  CHECK(a->cart.admit.source_bytes == 0x300000u && a->cart.admit.mapped_bytes == 0x400000u);
  CHECK(superfriendo_core_snes_snapshot_refusal(a) == (const char *)0);
  CHECK(superfriendo_core_snes_snapshot_write(a, 0u, 0u, 0u, snap, SUPERFRIENDO_SNAPSHOT_BYTES, &why) ==
        SUPERFRIENDO_SNAPSHOT_BYTES);
  CHECK(superfriendo_core_snes_snapshot_restore(b, snap, SUPERFRIENDO_SNAPSHOT_BYTES, &advanced, &audio, &delta) ==
        (const char *)0);
  CHECK(advanced == 0u && audio == 0u && delta == 0u);
  /* the restored view still binds the stripped content, and the descriptor is zeroed field by field */
  CHECK(b->rom.bytes == image + 512u && b->rom.byte_count == 0x300000u);
  CHECK(b->cart.admit.source_bytes == 0u && b->cart.admit.mapped_bytes == 0u && b->cart.admit.mapping == 0u);
  free(snap);
  free(b);
  free(a);
  free(image);
}
