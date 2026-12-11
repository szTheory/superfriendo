/*
 * ppu_cases_vmain.h - VMAIN address-remap diagnostics (plan 41-01; PPU-01). Included by core_tests.c after
 * ppu_cases_obj.h. Same rules as the other case headers: original in-test register scripts, hand-derived
 * expected bytes (the arithmetic is in the comments), and a control that differs for its own reason.
 *
 * The VMAIN translation (bits 2-3) is the documented thrice-left-rotate of the low 8, 9 or 10 bits of the
 * 15-bit VRAM word address (fullsnes: "8bit rotate", "9bit rotate", "10bit rotate"). It applies to both CPU
 * and DMA $2118/$2119 writes; the $2139/$213A read path stays open-bus under a remap mode (a stated model
 * limit, unchanged here). Hand-derived mode checks: stream word 0x0040 maps to physical 0x0002 (RR=1),
 * 0x0001 (RR=2) and 0x0200 (RR=3); stream word 0x0001 maps to 0x0008 in all three.
 */

/* Write one word through a VMAIN-configured $2118/$2119 pair with M=0 (bit 7 clear), so the address
 * increments after the low byte. High byte first, then low byte, both at the same stream word address. */
static void vmain_write_word(superfriendo_core_sys *s, uint32_t vmain, uint32_t stream, uint32_t value) {
  pw(s, 0x15u, vmain);
  pw(s, 0x16u, stream & 0xFFu);
  pw(s, 0x17u, (stream >> 8) & 0x7Fu);
  pw(s, 0x19u, (value >> 8) & 0xFFu);
  pw(s, 0x18u, value & 0xFFu);
}

/* The write-path permutation for CPU and DMA writes, with the identity and bounds guards. */
static void case_ppu_vmain_remap(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;

  /* RR=0 regression guard: identity. Stream word 0x0040 -> physical 0x0040 -> bytes 0x0080/0x0081. */
  vmain_write_word(s, 0x00u, 0x0040u, 0xA55Au);
  CHECK(s->snes_vram[0x0080] == 0x5Au && s->snes_vram[0x0081] == 0xA5u);

  /* RR=1 (32-byte): (0x0040 & 0x1F) << 3 | (0x0040 >> 5 & 7) = 0x0002 -> bytes 0x0004/0x0005. */
  vmain_write_word(s, 0x04u, 0x0040u, 0xB66Bu);
  CHECK(s->snes_vram[0x0004] == 0x6Bu && s->snes_vram[0x0005] == 0xB6u);
  CHECK(!(s->snes_vram[0x0080] == 0x6Bu && s->snes_vram[0x0081] == 0xB6u)); /* not identity */

  /* RR=2 (64-byte): (0x0040 & 0x3F) << 3 | (0x0040 >> 6 & 7) = 0x0001 -> bytes 0x0002/0x0003. */
  vmain_write_word(s, 0x08u, 0x0040u, 0xC77Cu);
  CHECK(s->snes_vram[0x0002] == 0x7Cu && s->snes_vram[0x0003] == 0xC7u);
  CHECK(!(s->snes_vram[0x0080] == 0x7Cu && s->snes_vram[0x0081] == 0xC7u));

  /* RR=3 (128-byte): (0x0040 & 0x7F) << 3 | (0x0040 >> 7 & 7) = 0x0200 -> bytes 0x0400/0x0401. */
  vmain_write_word(s, 0x0Cu, 0x0040u, 0xD88Du);
  CHECK(s->snes_vram[0x0400] == 0x8Du && s->snes_vram[0x0401] == 0xD8u);
  CHECK(!(s->snes_vram[0x0080] == 0x8Du && s->snes_vram[0x0081] == 0xD8u));

  /* Stream word 0x0001 -> physical 0x0008 (byte 0x0010/0x0011) in all three rotations: the low three
   * bits always land at bits 3..5. */
  vmain_write_word(s, 0x04u, 0x0001u, 0x1122u);
  CHECK(s->snes_vram[0x0010] == 0x22u && s->snes_vram[0x0011] == 0x11u);
  vmain_write_word(s, 0x08u, 0x0001u, 0x3344u);
  CHECK(s->snes_vram[0x0010] == 0x44u && s->snes_vram[0x0011] == 0x33u);
  vmain_write_word(s, 0x0Cu, 0x0001u, 0x5566u);
  CHECK(s->snes_vram[0x0010] == 0x66u && s->snes_vram[0x0011] == 0x55u);

  /* Bounds: stream 0x7FFF maps to physical 0x7FFF in every rotation (all low bits set), so the write lands
   * at the top two bytes and the masked byte address stays inside snes_vram. */
  {
    uint32_t rr;
    for (rr = 1u; rr <= 3u; rr++) {
      uint32_t value = 0x9000u | rr;
      vmain_write_word(s, rr << 2, 0x7FFFu, value);
      CHECK(s->snes_vram[0xFFFE] == (uint8_t)value && s->snes_vram[0xFFFF] == (uint8_t)(value >> 8));
    }
  }
  free(snes);
  free(image);

  /* DMA: both CPU and DMA writes reach the single $2118/$2119 branch. Mode 1, BBAD=$18, VMAIN=$84 (RR=1,
   * increment after the high byte). Two words: stream 0 -> physical 0 (bytes 0x0000/0x0001), stream 1 ->
   * physical 8 (bytes 0x0010/0x0011); physical word 1 (bytes 0x0002/0x0003) is not written. */
  {
    uint8_t *dma_image;
    superfriendo_core_snes *dma_snes = ppu_boot_stopped(&dma_image);
    superfriendo_core_sys *d = &dma_snes->state;
    d->wram[0x0200u] = 0x11u;
    d->wram[0x0201u] = 0x22u;
    d->wram[0x0202u] = 0x33u;
    d->wram[0x0203u] = 0x44u;
    d->snes_ppu_vmain = 0x84u;
    s0_dma_write_channel(d, 0u, 0x01u, 0x18u, 0x0200u, 0x7Eu, 4u);
    superfriendo_core_bus_write(d, 0x00420Bu, 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
    CHECK(superfriendo_core_sys_run(d, d->clock + 100u) == SUPERFRIENDO_RUN_TARGET);
    CHECK(d->fault == SUPERFRIENDO_FAULT_NONE && d->snes_dma_active == 0u);
    CHECK(d->snes_vram[0x0000] == 0x11u && d->snes_vram[0x0001] == 0x22u);
    CHECK(d->snes_vram[0x0010] == 0x33u && d->snes_vram[0x0011] == 0x44u);
    CHECK(d->snes_vram[0x0002] == 0x00u && d->snes_vram[0x0003] == 0x00u);
    free(dma_snes);
    free(dma_image);
  }
}
