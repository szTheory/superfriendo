/*
 * wram_cases.h - the $2180-$2183 WRAM data port (plan 49-01). Included by core_tests.c after the ppu_cases*.h files.
 * Original register scripts; hand-derived expectations; a negative control in every case. Before plan 49-01 the writes
 * fell through to the PPU branch and were dropped, so both cases fail on the unfixed core.
 */

/* Set the 17-bit WRAM data-port address through $2181-$2183 (low, high, bank bit). */
static void wram_port_set_addr(superfriendo_core_sys *s, uint32_t addr) {
  iow(s, 0x2181u, addr & 0xFFu);
  iow(s, 0x2182u, (addr >> 8) & 0xFFu);
  iow(s, 0x2183u, (addr >> 16) & 1u);
}

/* Read the address back through $2181-$2183 (reads do not increment the port). */
static uint32_t wram_port_read_addr(superfriendo_core_sys *s) {
  uint32_t lo = SUPERFRIENDO_BUS_BYTE(rd(s, 0x002181u, SUPERFRIENDO_PIN_VDA));
  uint32_t hi = SUPERFRIENDO_BUS_BYTE(rd(s, 0x002182u, SUPERFRIENDO_PIN_VDA));
  uint32_t bank = SUPERFRIENDO_BUS_BYTE(rd(s, 0x002183u, SUPERFRIENDO_PIN_VDA));
  return lo | (hi << 8) | ((bank & 1u) << 16);
}

/* cpu.wram-port: the address register round-trips, a $2180 write transfers one byte and post-increments, a $2180
 * read returns the byte then increments, the address wraps at 0x1FFFF, and $2183 keeps only its low bit. */
static void case_cpu_wram_port(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  /* Address register: 17 bits, bank bit in bit 16. */
  wram_port_set_addr(s, 0x12345u);
  CHECK(wram_port_read_addr(s) == 0x12345u);
  /* Write side: four bytes land at 0x1000..0x1003 and the port address advances to 0x1004. */
  s->wram[0x1000u] = 0u;
  s->wram[0x1001u] = 0u;
  s->wram[0x1002u] = 0u;
  s->wram[0x1003u] = 0u;
  wram_port_set_addr(s, 0x1000u);
  iow(s, 0x2180u, 0xDEu);
  iow(s, 0x2180u, 0xADu);
  iow(s, 0x2180u, 0xBEu);
  iow(s, 0x2180u, 0xEFu);
  CHECK(s->wram[0x1000u] == 0xDEu && s->wram[0x1001u] == 0xADu && s->wram[0x1002u] == 0xBEu && s->wram[0x1003u] == 0xEFu);
  CHECK(s->snes_wram_port_addr == 0x1004u);
  /* Read side: the byte at the address is driven, then the address increments (0xDE, then 0xAD). */
  wram_port_set_addr(s, 0x1000u);
  CHECK(SUPERFRIENDO_BUS_BYTE(rd(s, 0x002180u, SUPERFRIENDO_PIN_VDA)) == 0xDEu);
  CHECK(SUPERFRIENDO_BUS_BYTE(rd(s, 0x002180u, SUPERFRIENDO_PIN_VDA)) == 0xADu);
  CHECK(s->snes_wram_port_addr == 0x1002u);
  /* Wrap: 0x1FFFF + 1 -> 0. */
  wram_port_set_addr(s, 0x1FFFFu);
  iow(s, 0x2180u, 0x5Au);
  CHECK(s->wram[0x1FFFFu] == 0x5Au && s->snes_wram_port_addr == 0u);
  iow(s, 0x2180u, 0x77u);
  CHECK(s->wram[0u] == 0x77u && s->snes_wram_port_addr == 1u);
  /* $2183 takes only bit 0 into bit 16. */
  iow(s, 0x2183u, 0xFFu);
  CHECK(s->snes_wram_port_addr == 0x10001u);
  /* Negative control: a different address returns the byte that is really there, not the last one written. */
  wram_port_set_addr(s, 0x1001u);
  CHECK(SUPERFRIENDO_BUS_BYTE(rd(s, 0x002180u, SUPERFRIENDO_PIN_VDA)) == 0xADu);
  CHECK(SUPERFRIENDO_BUS_BYTE(rd(s, 0x002180u, SUPERFRIENDO_PIN_VDA)) != 0xDEu);
  free(snes);
  free(image);
}

/* ppu.wram-port-dma: stage four BG1 map entries in WRAM through $2180, DMA them to the BG1 map base, and assert the
 * hand-derived pixels. This is the retail-ROM path (stage through the port, DMA to VRAM) at a size a test can derive. */
static void case_ppu_wram_port_dma(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t i;
  ppu_basic_regs(s, 0x01u, 0x01u); /* force blank, mode 1, BG1 enabled */
  pw(s, 0x07u, 0x00u);             /* BG1 map at word 0 */
  pw(s, 0x0Bu, 0x01u);             /* BG1 characters at byte 0x2000 */
  cg_put(s, 0u, 0x0000u);          /* backdrop black */
  cg_put(s, 1u, COL_RED);          /* palette 0 index 1 */
  tile_solid(s, 0x2000u, 1u, 4u, 1u);
  /* Stage four entries (tile 1, palette 0) in WRAM at 0x1000 through the data port. */
  wram_port_set_addr(s, 0x1000u);
  for (i = 0u; i < 4u; i++) {
    iow(s, 0x2180u, 0x01u);
    iow(s, 0x2180u, 0x00u);
  }
  CHECK(s->wram[0x1000u] == 0x01u && s->wram[0x1001u] == 0x00u && s->wram[0x1006u] == 0x01u && s->wram[0x1007u] == 0x00u);
  /* DMA channel 0, mode 1, BBAD $18 (VMDATAL), from $7E:1000, 8 bytes; VMAIN identity with the word increment after
   * the high byte, and the VRAM word address set back to 0 (the tile upload left it past the character block). */
  pw(s, 0x15u, 0x80u);
  pw(s, 0x16u, 0x00u);
  pw(s, 0x17u, 0x00u);
  s0_dma_write_channel(s, 0u, 0x01u, 0x18u, 0x1000u, 0x7Eu, 8u);
  iow(s, 0x420Bu, 1u);
  pw(s, 0x00u, 0x0Fu); /* display on, full brightness */
  ppu_run_frames(s, 3u);
  CHECK(s->snes_vram[0x0000u] == 0x01u && s->snes_vram[0x0001u] == 0x00u);
  for (i = 0u; i < 4u; i++) {
    if (ppu_pixel(s, i * 8u, 0u) != COL_RED) case_failf("BG1 tile column %u is not red", (unsigned)i);
  }
  /* Negative control: the fifth column was never staged, so it stays transparent (backdrop, not red). */
  CHECK(ppu_pixel(s, 32u, 0u) != COL_RED);
  free(snes);
  free(image);
}
