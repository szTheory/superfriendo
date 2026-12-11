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

/* ---- plan 41-01 task 2: the original Class A Mode 1 diagnostic guest (PPU-01) ----
 * A Mode 1 scene with BG1 (4bpp, x 0..95), BG2 (4bpp, x 96..159), BG3 (2bpp, x 160..223), one 16x16 OBJ at
 * x 224..239 y 64..79 and a backdrop strip x 240..255. Machine A uploads the BG maps/tiles under VMAIN=$80
 * (identity) and is the reference image. Machine B uploads the same BG regions through the remap (BG1 RR=1,
 * BG2 RR=2, BG3 RR=3) and must render the same bars with VRAM equal to A in those regions. Machine C is the
 * OAM/OBJ control (sprite palette 1). Machine D is the wrong-mode control (BG3 bytes placed for RR=3 but the
 * write path told RR=1). Every expected pixel is hand-derived below; nothing is read from a core result.
 *
 * Colour: 15-bit BGR at full brightness. CGRAM index = palette*16 + pixel (BG1/BG2 4bpp), palette*4 + pixel
 * (BG3 2bpp) and 128 + palette*16 + pixel (OBJ). The OBJ screen y is the OAM y + 1. */

/* Inverse of the documented rotation (thrice right-rotate of the low 8/9/10 bits), used only to place a
 * reference word at a chosen physical word through the remapped write path. Forward: RR=1
 * (a & 0x7F00) | ((a & 0x1F) << 3) | ((a >> 5) & 7); RR=2 uses 0x7E00/0x3F/>>6; RR=3 uses 0x7C00/0x7F/>>7. */
static uint32_t vmain_unmap(uint32_t a, uint32_t rr) {
  a &= 0x7FFFu;
  if (rr == 0u) return a;
  if (rr == 1u) return (a & 0x7F00u) | ((a & 0x0007u) << 5) | ((a >> 3) & 0x001Fu);
  if (rr == 2u) return (a & 0x7E00u) | ((a & 0x0007u) << 6) | ((a >> 3) & 0x003Fu);
  return (a & 0x7C00u) | ((a & 0x0007u) << 7) | ((a >> 3) & 0x007Fu);
}

/* Write ref's physical words [start, start+count) into dst through a remapped $2118/$2119 path. core_rr is the
 * VMAIN mode the write path applies; place_rr is the mode the bytes are positioned for (equal except in the
 * wrong-mode control). M=0: the address increments after the low byte, so the high byte is written first. */
static void vmain_upload_region(superfriendo_core_sys *dst, uint32_t core_rr, uint32_t place_rr,
                                const superfriendo_core_sys *ref, uint32_t start_word, uint32_t count) {
  uint32_t i;
  pw(dst, 0x15u, core_rr << 2);
  for (i = 0u; i < count; i++) {
    uint32_t p = start_word + i;
    uint32_t a = vmain_unmap(p, place_rr);
    pw(dst, 0x16u, a & 0xFFu);
    pw(dst, 0x17u, (a >> 8) & 0x7Fu);
    pw(dst, 0x19u, ref->snes_vram[(p * 2u + 1u) & 0xFFFFu]);
    pw(dst, 0x18u, ref->snes_vram[(p * 2u) & 0xFFFFu]);
  }
}

/* Common Mode 1 registers: BG maps at words $0000/$0400/$0800, characters at bytes $4000/$6000/$8000, the
 * OBJ name base at byte $C000 (OBSEL=$03), BG1/BG2/BG3/OBJ on the main screen, no colour math. */
static void classa_regs(superfriendo_core_sys *s) {
  pw(s, 0x00u, 0x80u); /* forced blank while loading */
  pw(s, 0x05u, 0x01u); /* BGMODE: mode 1, all 8x8 */
  pw(s, 0x07u, 0x00u); /* BG1SC: map word $0000, 32x32 */
  pw(s, 0x08u, 0x04u); /* BG2SC: map word $0400, 32x32 */
  pw(s, 0x09u, 0x08u); /* BG3SC: map word $0800, 32x32 */
  pw(s, 0x0Bu, 0x32u); /* BG12NBA: BG1 byte $4000, BG2 byte $6000 */
  pw(s, 0x0Cu, 0x04u); /* BG34NBA: BG3 byte $8000 */
  pw(s, 0x01u, 0x03u); /* OBSEL: 8x8/16x16, OBJ name base byte $C000 */
  pw(s, 0x2Cu, 0x17u); /* TM: BG1|BG2|BG3|OBJ */
  pw(s, 0x2Du, 0x00u); /* TS: none */
  pw(s, 0x30u, 0x00u); /* CGWSEL */
  pw(s, 0x31u, 0x00u); /* CGADSUB */
  cg_put(s, 0u, 0x4000u);   /* backdrop */
  cg_put(s, 1u, COL_RED);   /* BG1 tile pixel 1, palette 0 -> CGRAM 1 */
  cg_put(s, 2u, COL_YELLOW);/* BG2 tile pixel 2, palette 0 -> CGRAM 2 */
  cg_put(s, 3u, COL_WHITE); /* BG3 2bpp pixel 3, palette 0 -> CGRAM 3 */
  cg_put(s, 129u, COL_MAGENTA); /* OBJ palette 0 pixel 1 -> CGRAM 129 */
  cg_put(s, 145u, 0x0010u);     /* OBJ palette 1 pixel 1 -> CGRAM 145 (the control) */
}

/* Solid BG/OBJ tiles: BG1 tile 1 pixel 1, BG2 tile 2 pixel 2, BG3 tile 3 pixel 3, the four OBJ quadrants
 * 0/1/16/17 pixel 1 at the $C000 name base. */
static void classa_tiles(superfriendo_core_sys *s) {
  tile_solid(s, 0x4000u, 1u, 4u, 1u);
  tile_solid(s, 0x6000u, 2u, 4u, 2u);
  tile_solid(s, 0x8000u, 3u, 2u, 3u);
  tile_solid(s, 0xC000u, 0u, 4u, 1u);
  tile_solid(s, 0xC000u, 1u, 4u, 1u);
  tile_solid(s, 0xC000u, 16u, 4u, 1u);
  tile_solid(s, 0xC000u, 17u, 4u, 1u);
}

/* Fill all 32 rows of a BG map: columns [lo, hi) hold `tile`, every other column holds tile 0 (transparent). */
static void classa_fill_map(superfriendo_core_sys *s, uint32_t base_word, uint32_t lo, uint32_t hi, uint32_t tile) {
  uint32_t row;
  uint32_t col;
  for (row = 0u; row < 32u; row++)
    for (col = 0u; col < 32u; col++)
      vram_put(s, base_word + row * 32u + col, (col >= lo && col < hi) ? tile : 0u, 0u);
}

/* One 16x16 sprite at x 224..239, y 64..79 (OAM y 63); every other sprite is parked. attr 0 = palette 0. */
static void classa_oam(uint8_t *oam, uint32_t attr) {
  oam_init(oam);
  oam_sprite(oam, 0u, 224u, 63u, 0u, attr, 1u);
}

/* Machine A: the reference scene, all uploads under VMAIN=$80 (identity). */
static superfriendo_core_snes *classa_base(uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  classa_regs(s);
  classa_tiles(s);
  classa_fill_map(s, 0x0000u, 0u, 12u, 1u);
  classa_fill_map(s, 0x0400u, 12u, 20u, 2u);
  classa_fill_map(s, 0x0800u, 20u, 28u, 3u);
  classa_oam(oam, 0u);
  oam_load(s, oam);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

/* Machine B/C/D: BG1 map+tile through RR=1, BG2 through RR=2, BG3 through bg3_core_rr but bytes placed for
 * bg3_place_rr; OBJ tiles and OAM under a normal VMAIN=$80. ref supplies the physical bytes to reproduce. */
static superfriendo_core_snes *classa_remap(const superfriendo_core_sys *ref, uint32_t obj_attr,
                                            uint32_t bg3_core_rr, uint32_t bg3_place_rr, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  classa_regs(s);
  vmain_upload_region(s, 1u, 1u, ref, 0x0000u, 0x0400u); /* BG1 map */
  vmain_upload_region(s, 1u, 1u, ref, 0x2010u, 16u);     /* BG1 tile 1 at byte $4020 */
  vmain_upload_region(s, 2u, 2u, ref, 0x0400u, 0x0400u); /* BG2 map */
  vmain_upload_region(s, 2u, 2u, ref, 0x3020u, 16u);     /* BG2 tile 2 at byte $6040 */
  vmain_upload_region(s, bg3_core_rr, bg3_place_rr, ref, 0x0800u, 0x0400u); /* BG3 map */
  vmain_upload_region(s, bg3_core_rr, bg3_place_rr, ref, 0x4018u, 8u);      /* BG3 tile 3 at byte $8030 */
  tile_solid(s, 0xC000u, 0u, 4u, 1u);
  tile_solid(s, 0xC000u, 1u, 4u, 1u);
  tile_solid(s, 0xC000u, 16u, 4u, 1u);
  tile_solid(s, 0xC000u, 17u, 4u, 1u);
  classa_oam(oam, obj_attr);
  oam_load(s, oam);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

/* The original Class A guest: base, remap-upload variant, OAM/OBJ control and wrong-mode control. */
static void case_ppu_class_a_remap(void) {
  uint8_t *ia;
  uint8_t *ib;
  uint8_t *ic;
  uint8_t *id;
  superfriendo_core_snes *a;
  superfriendo_core_snes *b;
  superfriendo_core_snes *c;
  superfriendo_core_snes *d;
  /* The inverse helper is the documented rotation's inverse: RR=1 0x0002, RR=2 0x0001, RR=3 0x0200 all
   * come back from stream word 0x0040. */
  CHECK(vmain_unmap(0x0002u, 1u) == 0x0040u);
  CHECK(vmain_unmap(0x0001u, 2u) == 0x0040u);
  CHECK(vmain_unmap(0x0200u, 3u) == 0x0040u);
  a = classa_base(&ia);
  b = classa_remap(&a->state, 0u, 3u, 3u, &ib);
  c = classa_remap(&a->state, 0x02u, 3u, 3u, &ic);
  d = classa_remap(&a->state, 0u, 1u, 3u, &id);
  {
    superfriendo_core_sys *sa = &a->state;
    superfriendo_core_sys *sb = &b->state;
    superfriendo_core_sys *sc = &c->state;
    superfriendo_core_sys *sd = &d->state;
    /* Base bars (machine A): BG1 x 0..95 tile 1 pixel 1 -> CGRAM 1 red; BG2 x 96..159 tile 2 pixel 2 ->
     * CGRAM 2 yellow; BG3 x 160..223 tile 3 pixel 3 (2bpp) -> CGRAM 3 white; OBJ x 224..239 y 64..79 pixel 1
     * palette 0 -> CGRAM 129 magenta; x 240..255 backdrop CGRAM 0. */
    CHECK(ppu_pixel(sa, 8u, 8u) == COL_RED);
    CHECK(ppu_pixel(sa, 112u, 8u) == COL_YELLOW);
    CHECK(ppu_pixel(sa, 176u, 8u) == COL_WHITE);
    CHECK(ppu_pixel(sa, 232u, 72u) == COL_MAGENTA);
    CHECK(ppu_pixel(sa, 248u, 8u) == 0x4000u);
    CHECK(ppu_pixel(sa, 248u, 72u) == 0x4000u);
    /* Remap-upload variant (machine B): VRAM equals the base in the three map regions (bytes $0000..$17FF),
     * the three tile regions and the same named pixels render. On the pre-fix tree every remapped write is
     * dropped, so the BG bars are backdrop and these assertions fail. */
    CHECK(memcmp(sb->snes_vram, sa->snes_vram, 0x1800u) == 0);
    CHECK(memcmp(sb->snes_vram + 0x4020u, sa->snes_vram + 0x4020u, 0x20u) == 0); /* BG1 tile 1 */
    CHECK(memcmp(sb->snes_vram + 0x6040u, sa->snes_vram + 0x6040u, 0x20u) == 0); /* BG2 tile 2 */
    CHECK(memcmp(sb->snes_vram + 0x8030u, sa->snes_vram + 0x8030u, 0x10u) == 0); /* BG3 tile 3 */
    CHECK(ppu_pixel(sb, 8u, 8u) == COL_RED);
    CHECK(ppu_pixel(sb, 112u, 8u) == COL_YELLOW);
    CHECK(ppu_pixel(sb, 176u, 8u) == COL_WHITE);
    CHECK(ppu_pixel(sb, 232u, 72u) == COL_MAGENTA);
    CHECK(ppu_pixel(sb, 248u, 8u) == 0x4000u);
    /* OAM/OBJ control (machine C): sprite palette 1 changes the OBJ pixel to CGRAM 145 (0x0010) while the BG
     * bars stay put; the OBJ assertion is therefore non-vacuous and independent of the BG remap. */
    CHECK(ppu_pixel(sc, 232u, 72u) == 0x0010u);
    CHECK(ppu_pixel(sc, 232u, 72u) != COL_MAGENTA);
    CHECK(ppu_pixel(sc, 8u, 8u) == COL_RED);
    CHECK(ppu_pixel(sc, 112u, 8u) == COL_YELLOW);
    CHECK(ppu_pixel(sc, 176u, 8u) == COL_WHITE);
    /* Wrong-mode control (machine D): the BG3 bytes are placed for RR=3 but the write path applies RR=1, so
     * the BG3 bar is not white; BG1/BG2 (uploaded with matching modes) are unchanged. */
    CHECK(ppu_pixel(sd, 176u, 8u) != COL_WHITE);
    CHECK(ppu_pixel(sd, 8u, 8u) == COL_RED);
    CHECK(ppu_pixel(sd, 112u, 8u) == COL_YELLOW);
  }
  free(a);
  free(b);
  free(c);
  free(d);
  free(ia);
  free(ib);
  free(ic);
  free(id);
}
