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
