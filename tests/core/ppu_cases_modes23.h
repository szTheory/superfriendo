/*
 * ppu_cases_modes23.h - Mode 2 offset-per-tile and Mode 3 8bpp/direct-colour diagnostics (plan 45-01; MODE-01,
 * MODE-02). Included by core_tests.c after ppu_cases_classb.h. Same rules as the other PPU case headers:
 * original in-test register scripts and tiles, hand-derived expected pixels (the arithmetic is in the
 * comments), and a control in every case that changes the input and asserts the changed result for its own
 * reason. Hardware is not tested; the evidence is model-level.
 *
 * Mode 2 documented basis: BG1/BG2 are 4bpp 8x8 layers. Offset-per-tile repurposes BG3's tilemap as an
 * offset table (snes.nesdev.org/wiki/Offset-per-tile; fullsnes BG3 entry fields; ares/bsnes
 * Background::fetchOffset arithmetic): the row selected by BG3VOFS holds horizontal offsets, the next tile
 * row (the documented "+8 to VOFS" read) holds vertical offsets, bit 15 is the Mode 4-only axis select
 * (unused here), bit 14 overrides BG2, bit 13 overrides BG1 and bits 9-0 are the new scroll value. Horizontal
 * uses bits 9-3 plus the layer's fine HOFS low 3 bits; vertical uses bits 9-0 and replaces VOFS. One entry
 * applies to a whole tile column. The four scroll registers $210F-$2112 are ordinary scroll (fullsnes I/O map;
 * the OPT data lives in the BG3 tilemap selected by BG3SC $2109 and the BG3 scroll $2111/$2112).
 */

/* Mode 2/3 machine: BGMODE and TM, BG1 map at word 0, BG2 map at $0400, BG3 map at $0800 (the Mode 2 OPT
 * table), BG1 characters at byte $4000, BG2 at $6000, BG3 at $8000, backdrop CGRAM 0 = 0x4000. */
static superfriendo_core_snes *ppu_modes23_machine(uint32_t bgmode, uint32_t tm, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x07u, 0x00u); /* BG1 map at word 0 */
  pw(s, 0x08u, 0x04u); /* BG2 map at word $0400 */
  pw(s, 0x09u, 0x08u); /* BG3 map at word $0800 (Mode 2 offset table) */
  pw(s, 0x0Bu, 0x32u); /* BG1 characters at byte $4000, BG2 at $6000 */
  pw(s, 0x0Cu, 0x04u); /* BG3 characters at byte $8000 */
  cg_put(s, 0u, 0x4000u); /* backdrop */
  return snes;
}

/* Fill `words` consecutive map words with one entry, streaming through the $2118/$2119 auto-increment port. */
static void ppu_map_fill(superfriendo_core_sys *s, uint32_t word_base, uint32_t entry, uint32_t words) {
  uint32_t i;
  pw(s, 0x15u, 0x80u); /* VMAIN: increment by 1 word after the high-byte write */
  pw(s, 0x16u, word_base & 0xFFu);
  pw(s, 0x17u, (word_base >> 8) & 0x7Fu);
  for (i = 0u; i < words; i++) {
    pw(s, 0x18u, entry & 0xFFu);
    pw(s, 0x19u, (entry >> 8) & 0xFFu);
  }
}

/* ---- MODE-01: Mode 2 offset-per-tile ----
 * BGMODE=$02 (8x8), TM switched between BG1 ($01) and BG2 ($02); BG1SC=$00, BG2SC=$04, BG3SC=$08,
 * BG12NBA=$32 (BG1 chars $4000, BG2 chars $6000), BG34NBA=$04. All scroll zero.
 * BG1 map: every entry tile 1 palette 0 (0x0001); word $0003 (row 0 col 3) = 0x0002 (tile 2) and word
 * $0046 (row 2 col 6) = 0x0002. BG1 tile 1 = solid 4bpp pixel 1 -> CGRAM 1 RED; tile 2 = solid pixel 2 ->
 * CGRAM 2 GREEN.
 * BG2 map: every entry tile 1 palette 1 (0x0401); map word $0406 (row 0 col 6) = 0x0402 (tile 2). BG2
 * tile 1 = solid pixel 1 -> palette 1 -> CGRAM 17 MAGENTA; tile 2 = solid pixel 2 -> CGRAM 18 CYAN.
 * OPT table (BG3 map word $0800): H row 0, V row 1 (word $0820). H col 2 = 0x2008 (bit 13 + 8) -> BG1 H +8;
 * H col 4 = 0x4010 (bit 14 + 16) -> BG2 H +16; V col 6 (word $0826) = 0x2010 (bit 13 + 16) -> BG1 V +16.
 *
 * Hand derivation (tc = x>>3, tcol = tc + (BG3HOFS>>3) = tc, hrow = BG3VOFS>>3 = 0, vrow = 1):
 *  BG1 H: x 16 -> tcol 2 entry 0x2008, bit 13 set -> eff_h = (0x2008 & 0x3F8) | (HOFS1 & 7) = 8;
 *    xx = 24 -> map col 3 -> tile 2 -> GREEN (no OPT: xx 16 -> map col 2 -> tile 1 -> RED).
 *  BG2 H: x 32 -> tcol 4 entry 0x4010, bit 14 set -> eff_h = 16; xx = 48 -> BG2 map col 6 -> tile 2
 *    palette 1 -> CGRAM 18 CYAN (no OPT: map col 4 -> tile 1 -> CGRAM 17 MAGENTA).
 *  BG1 V: x 48 -> tcol 6 entry 0x2010, bit 13 set -> eff_v = 0x10 = 16; yy = 20 -> map row 2 col 6 ->
 *    word $0046 tile 2 -> GREEN (no OPT: row 0 col 6 -> tile 1 -> RED).
 * Controls: clearing bit 13/14 in each entry reverts its own pixel to the layer's ordinary scroll.
 */
static void case_ppu_mode2_opt(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x02u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 17u, COL_MAGENTA);
  cg_put(s, 18u, COL_CYAN);
  tile_solid(s, 0x4000u, 1u, 4u, 1u); /* BG1 tile 1, solid pixel 1 */
  tile_solid(s, 0x4000u, 2u, 4u, 2u); /* BG1 tile 2, solid pixel 2 */
  tile_solid(s, 0x6000u, 1u, 4u, 1u); /* BG2 tile 1, solid pixel 1 */
  tile_solid(s, 0x6000u, 2u, 4u, 2u); /* BG2 tile 2, solid pixel 2 */
  ppu_map_fill(s, 0x0000u, 0x0001u, 1024u); /* BG1: all tile 1 palette 0 */
  ppu_map_fill(s, 0x0400u, 0x0401u, 1024u); /* BG2: all tile 1 palette 1 */
  vram_put(s, 0x0003u, 0x02u, 0x00u); /* BG1 row 0 col 3: tile 2 */
  vram_put(s, 0x0046u, 0x02u, 0x00u); /* BG1 row 2 col 6: tile 2 */
  vram_put(s, 0x0406u, 0x02u, 0x04u); /* BG2 row 0 col 6: tile 2 palette 1 */
  pw(s, 0x00u, 0x0Fu); /* forced blank off, brightness 15 */
  ppu_run_frames(s, 3u);
  /* No-OPT baseline: the layers' ordinary zero scroll. */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 48u, 4u) == COL_RED);
  pw(s, 0x2Cu, 0x02u); /* TM=BG2 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_MAGENTA);
  /* Write the three OPT entries: H col 2 (BG1), H col 4 (BG2) and V col 6 (BG1). */
  vram_put(s, 0x0802u, 0x08u, 0x20u); /* 0x2008: bit 13, value 8 */
  vram_put(s, 0x0804u, 0x10u, 0x40u); /* 0x4010: bit 14, value 16 */
  vram_put(s, 0x0826u, 0x10u, 0x20u); /* 0x2010: bit 13, value 16 */
  pw(s, 0x2Cu, 0x01u); /* TM=BG1 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_GREEN); /* BG1 H +8 */
  CHECK(ppu_pixel(s, 48u, 4u) == COL_GREEN); /* BG1 V +16 */
  pw(s, 0x2Cu, 0x02u); /* TM=BG2 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_CYAN); /* BG2 H +16 */
  /* Control 1: BG1 H entry with bit 13 clear (0x0008) -> (16,4) reverts to RED; (48,4) stays GREEN. */
  vram_put(s, 0x0802u, 0x08u, 0x00u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 48u, 4u) == COL_GREEN);
  /* Control 2: BG2 H entry with bit 14 clear (0x0010) -> (32,4) reverts to MAGENTA. */
  vram_put(s, 0x0804u, 0x10u, 0x00u);
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_MAGENTA);
  /* Control 3: BG1 V entry with bit 13 clear (0x0010) -> (48,4) reverts to RED. */
  vram_put(s, 0x0826u, 0x10u, 0x00u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 48u, 4u) == COL_RED);
  free(snes);
  free(image);
}
