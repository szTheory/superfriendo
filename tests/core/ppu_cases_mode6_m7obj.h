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
