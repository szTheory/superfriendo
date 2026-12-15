/*
 * ppu_cases_mode6_m7obj.h - Mode 6 forced hires offset-per-tile BG1 and Mode 7 OBJ diagnostics (plan 47-01;
 * MODE-05, MODE-06). Included by core_tests.c after ppu_cases_modes45.h. Same rules as the other PPU case
 * headers: original in-test register scripts and tiles, hand-derived expected pixels (the arithmetic is in the
 * comments), and a control in every case that changes the input and asserts the changed result for its own
 * reason. Hardware is not tested; the evidence is model-level.
 *
 * Mode 6 documented basis (snes.nesdev.org/wiki/Backgrounds; snes.nesdev.org/wiki/Offset-per-tile; SNES
 * Development Manual A-13 <MODE 2,6>): Mode 6 is forced hires like Mode 5 but replaces BG2 with an invisible
 * BG3 offset-per-tile layer. BG1 is 16-colour 4bpp (32-byte tiles; planes 0/1 at bytes 0-15, 2/3 at 16-31;
 * index = palette*16 + pixel). The mode 6 8x8 setting is treated as 16x8 for both BG1 and BG3, so a BG1 tile
 * spans 16 hires columns and the OPT entry advances every 16 hires columns. The OPT table is the BG3 tilemap
 * selected by BG3SC ($2109): the row selected by BG3VOFS holds horizontal offsets and the next tile row holds
 * vertical offsets (the documented "+8 to VOFS" read). Each entry has bit 13 overriding BG1 and bits 9-0 as the
 * value (bit 15 is the Mode-4-only axis select and is not used here). Horizontal uses bits 9-3 plus the layer's
 * fine HOFS low 3 bits; vertical uses bits 9-0 and replaces VOFS; one entry applies to a whole tile column. The
 * documented leftmost-column exception is not modelled (following the Phase 45/46 OPT model); the guest places
 * entries at columns 1 and 2. The fixed 256x224 model frame represents the left 256 of the 512 hires columns:
 * model column x is hires column x, the source column is x>>1, even = sub and odd = main. The right 256 hires
 * columns (source 128..255) are not represented (a stated model limitation).
 */

/* ---- MODE-05: Mode 6 forced hires BG1 4bpp with the two-row BG3 offset-per-tile ----
 * Machine ppu_modes23_machine(0x06, 0x01): BGMODE=$06, TM=$01, BG1SC=$00, BG2SC=$04, BG3SC=$08,
 * BG12NBA=$32 (BG1 chars $4000, BG2 chars $6000), BG34NBA=$04, backdrop CGRAM 0 = 0x4000. TS=$01 puts BG1 on
 * the subscreen too (both hires parities show BG1). BG1 tiles at byte base 0x4000: 1 solid pixel 1 -> palette 1
 * -> CGRAM 17 RED, 2 solid pixel 2 -> CGRAM 18 GREEN, 3 solid pixel 3 -> CGRAM 19 BLUE. BG1 map all tile 1
 * palette 1 (0x0401); word $0001 (row 0 col 1) = 0x0402 (tile 2), word $0042 (row 2 col 2) = 0x0403 (tile 3).
 * OPT table at BG3 map word $0800, hrow = BG3VOFS>>3 = 0, vrow = 1, tcol = source>>3 + (BG3HOFS>>3) = source>>3:
 *   word $0801 (row 0 col 1) = 0x2008 (bit 13 BG1, horizontal value 8);
 *   word $0822 (row 1 col 2) = 0x2010 (bit 13 BG1, vertical value 16).
 *
 * Hand derivation (a Mode 6 tile spans 16 hires columns = 8 source columns):
 *   (8,4) source 4 -> tcol 0, no entry -> eff_h 0, xx 4 -> map col 0 tile 1 -> RED. (A tile 8 hires wide would
 *     read map col 1 = tile 2 GREEN at x 8.)
 *   (16,4) source 8 -> tcol 1, H entry 0x2008 bit 13 -> eff_h = (0x2008 & 0x3F8) | (HOFS1 & 7) = 8; xx 16 ->
 *     map col 2 tile 1 -> RED (no OPT: xx 8 -> map col 1 tile 2 GREEN).
 *   (32,4) source 16 -> tcol 2, V entry 0x2010 bit 13 -> eff_v 16; yy 20 -> map row 2 col 2 tile 3 -> BLUE
 *     (no OPT: yy 4 -> row 0 col 2 tile 1 RED).
 * Controls: H bit-13 clear (0x0008) reverts (16,4) to GREEN; V bit-13 clear (0x0010) reverts (32,4) to RED;
 * moving the V value into the horizontal row at col 2 ($0802 = 0x2010, $0822 = 0) makes (32,4) the horizontal
 * offset RED, not the vertical BLUE; clearing TS.0 makes the even (sub) column (32,4) the backdrop while the odd
 * (main) column (33,4) keeps BG1 BLUE.
 */
static void case_ppu_mode6_hires_opt(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x06u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x01u); /* TS: BG1 on the subscreen too */
  cg_put(s, 17u, COL_RED);
  cg_put(s, 18u, COL_GREEN);
  cg_put(s, 19u, COL_BLUE);
  tile_solid(s, 0x4000u, 1u, 4u, 1u); /* BG1 tile 1 solid pixel 1 -> palette 1 -> CGRAM 17 */
  tile_solid(s, 0x4000u, 2u, 4u, 2u); /* BG1 tile 2 solid pixel 2 -> CGRAM 18 */
  tile_solid(s, 0x4000u, 3u, 4u, 3u); /* BG1 tile 3 solid pixel 3 -> CGRAM 19 */
  ppu_map_fill(s, 0x0000u, 0x0401u, 1024u); /* BG1: all tile 1 palette 1 */
  vram_put(s, 0x0001u, 0x02u, 0x04u); /* BG1 row 0 col 1: 0x0402 (tile 2 palette 1) */
  vram_put(s, 0x0042u, 0x03u, 0x04u); /* BG1 row 2 col 2: 0x0403 (tile 3 palette 1) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  /* No-OPT baseline: source-column map addressing and the ordinary zero scroll. */
  CHECK(ppu_pixel(s, 8u, 4u) == COL_RED);   /* source 4 -> map col 0 -> tile 1 */
  CHECK(ppu_pixel(s, 9u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_GREEN); /* source 8 -> map col 1 -> tile 2 */
  CHECK(ppu_pixel(s, 17u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_RED);   /* source 16 -> row 0 col 2 -> tile 1 */
  CHECK(ppu_pixel(s, 33u, 4u) == COL_RED);
  /* Write the two OPT entries: H row 0 col 1 and V row 1 col 2. */
  vram_put(s, 0x0801u, 0x08u, 0x20u); /* 0x2008: bit 13 BG1, horizontal 8 */
  vram_put(s, 0x0822u, 0x10u, 0x20u); /* 0x2010: bit 13 BG1, vertical 16 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_RED);  /* H +8 -> xx 16 -> map col 2 tile 1 */
  CHECK(ppu_pixel(s, 17u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_BLUE); /* V +16 -> yy 20 -> row 2 col 2 tile 3 */
  CHECK(ppu_pixel(s, 33u, 4u) == COL_BLUE);
  /* H bit-13 control: 0x0008 has bit 13 clear -> (16,4) reverts to the ordinary scroll GREEN. */
  vram_put(s, 0x0801u, 0x08u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_BLUE); /* the V entry is untouched */
  /* V bit-13 control: 0x0010 has bit 13 clear -> (32,4) reverts to the ordinary scroll RED. */
  vram_put(s, 0x0822u, 0x10u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_RED);
  /* Two-row control: the same value in the horizontal row at col 2 with the vertical row cleared is a
   * horizontal offset -> (32,4) xx 32 -> map col 4 tile 1 RED; a model reading the horizontal row as vertical
   * would give yy 20 -> tile 3 BLUE. */
  vram_put(s, 0x0822u, 0x00u, 0x00u);
  vram_put(s, 0x0802u, 0x10u, 0x20u); /* 0x2010 in row 0 col 2 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_RED);
  /* TS parity control: restore the vertical entry and clear the horizontal row, then clear TS.0. The even
   * (sub) column (32,4) falls back to the backdrop; the odd (main) column (33,4) keeps BG1 BLUE. */
  vram_put(s, 0x0802u, 0x00u, 0x00u);
  vram_put(s, 0x0822u, 0x10u, 0x20u); /* 0x2010 back in row 1 col 2 */
  pw(s, 0x2Du, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == 0x4000u);
  CHECK(ppu_pixel(s, 33u, 4u) == COL_BLUE);
  /* Restore TS.0 -> both parities render again. */
  pw(s, 0x2Du, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 33u, 4u) == COL_BLUE);
  free(snes);
  free(image);
}

/* ---- MODE-06: Mode 7 OBJ sprites over the affine BG1 ----
 * Step 0 verification (D-02), before encoding any expected pixel: snes.nesdev.org/wiki/Sprites states "All
 * sprites use 4bpp 16-color tiles" with the OBJSEL register selecting the VRAM base and each sprite taking one
 * of 8 palettes from the last half of CGRAM (128+pal*16+pixel); fullsnes states "OBJs are always 16 color" and
 * the SNES Development Manual's Mode 7 colour-table note says "OBJ is held in common with BG-1". The 8bpp tile
 * data and the 128x128 tilemap are Mode 7 BG1, and no Mode 7-specific OBJ tilemap or 8bpp sprite tile format is
 * documented. The Mode 7-specific OBJ rules are the shared CGRAM palette range, the EXTBG-off priority order
 * OBJ.3 > OBJ.2 > OBJ.1 > BG1 > OBJ.0 > backdrop (fullsnes Background Priority Chart, Mode 7 column; the
 * manual's "In case of Mode 7, the priority is 0 at BG1") and BG1-only direct colour (OBJ stays on CGRAM).
 *
 * Scene: m7_machine's seeded identity plane (BGMODE=$07, CGRAM 0 backdrop and 1-14 colours). CGRAM 147 YELLOW
 * and 163 GREEN. OBJ tile 0x40 solid 4bpp pixel 3 at byte base 0 (bytes 0x800-0x81F: Mode 7 map row 8 and
 * character tile 16, away from the asserted BG1 pixel). OAM sprite 0: X 16, Y stored as top-1 15 (so dy 4),
 * tile 0x40, attr 0x12 (palette 1, priority 1); OBSEL 0 (8x8). TM=$11 enables BG1 and OBJ.
 * Hand derivation at (20,20):
 *   BG1: map word (20>>3)*128 + (20>>3) = 258 -> low byte 3 -> tile 3; character pixel (cx 4, cy 4) is the
 *     diagonal -> 8+3 = 11 -> CGRAM 11 MAGENTA.
 *   OBJ: dy = 20-16 = 4, column 4, tile 0x40 solid pixel 3 -> CGRAM 128+1*16+3 = 147 YELLOW; priority 1 rank 4
 *     beats BG1 rank 3 -> YELLOW.
 * Controls: priority 0 (attr 0x02) rank 2 sits below BG1 rank 3 -> MAGENTA; palette 2 (attr 0x14) -> CGRAM
 * 128+2*16+3 = 163 GREEN; clearing TM.4 (OBJ off) -> BG1 MAGENTA; with CGWSEL bit 0 the sprite stays CGRAM 147
 * YELLOW (OBJ is not direct) while BG1 pixel 11 group 0 is direct 0x008C (red 12, green 4), and CGWSEL off
 * makes BG1 CGRAM 11 MAGENTA.
 */
static void case_ppu_mode7_obj(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = m7_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  m7_cfg c = m7_cfg_new();
  cg_put(s, 147u, COL_YELLOW);
  cg_put(s, 163u, COL_GREEN);
  tile_solid(s, 0x0000u, 0x40u, 4u, 3u); /* OBJ tile 0x40 solid pixel 3 at bytes 0x800-0x81F */
  /* OAM sprite 0: X 16, Y stored as top-1 15, tile 0x40, attr 0x12 (palette 1, priority 1). */
  pw(s, 0x02u, 0x00u);
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 16u);
  pw(s, 0x04u, 15u);
  pw(s, 0x04u, 0x40u);
  pw(s, 0x04u, 0x12u);
  c.tm = 0x11u; /* BG1 + OBJ on the main screen */
  m7_apply(s, &c);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_YELLOW); /* OBJ.1 rank 4 beats BG1 rank 3 */
  /* Priority control: attr 0x02 is palette 1 priority 0 -> OBJ.0 rank 2 sits below BG1 rank 3 -> MAGENTA. */
  pw(s, 0x02u, 0x01u); /* OAM byte address 2 (register value << 1) */
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 0x40u); /* tile */
  pw(s, 0x04u, 0x02u); /* attr: palette 1, priority 0 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_MAGENTA);
  /* Restore attr 0x12 -> YELLOW. */
  pw(s, 0x02u, 0x01u);
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 0x40u);
  pw(s, 0x04u, 0x12u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_YELLOW);
  /* Palette control: attr 0x14 is palette 2 priority 1 -> CGRAM 128+2*16+3 = 163 GREEN. */
  pw(s, 0x02u, 0x01u);
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 0x40u);
  pw(s, 0x04u, 0x14u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_GREEN);
  /* Restore attr 0x12 -> YELLOW. */
  pw(s, 0x02u, 0x01u);
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 0x40u);
  pw(s, 0x04u, 0x12u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_YELLOW);
  /* OBJ-enable control: clear TM.4 -> BG1 only -> MAGENTA; restore TM=$11 -> YELLOW. */
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_MAGENTA);
  pw(s, 0x2Cu, 0x11u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_YELLOW);
  /* Direct-colour control: CGWSEL bit 0 with OBJ on -> the sprite stays CGRAM 147 YELLOW (OBJ not direct). */
  pw(s, 0x30u, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_YELLOW);
  /* Clear TM.4: BG1 pixel 11 group 0 is direct 0x008C (red 12, green 4). */
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == 0x008Cu);
  /* CGWSEL off -> BG1 CGRAM 11 MAGENTA; restore TM=$11 -> YELLOW. */
  pw(s, 0x30u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_MAGENTA);
  pw(s, 0x2Cu, 0x11u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_YELLOW);
  free(snes);
  free(image);
}
