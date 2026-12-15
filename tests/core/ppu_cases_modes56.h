/*
 * ppu_cases_modes56.h - Mode 5 BG1/BG2 and Mode 6 BG1 16x16 tile diagnostics (plan 50-01; MODE-07, MODE-09).
 * Included by core_tests.c after ppu_cases_mode6_m7obj.h. Same rules as the other PPU case headers: original
 * in-test register scripts and tiles, hand-derived expected pixels (the arithmetic is in the comments), and a
 * control in every case that changes the input and asserts the changed result for its own reason. Hardware is
 * not tested; the evidence is model-level.
 *
 * Mode 5 documented basis (snes.nesdev.org/wiki/PPU_registers; snes.nesdev.org/wiki/Tilemaps;
 * snes.nesdev.org/wiki/Backgrounds): modes 5 and 6 are forced hires, and the BGMODE character-size bits choose the
 * 16x8 versus 16x16 form (bit 4 for BG1, bit 5 for BG2). The two forms differ in width in source columns. The
 * size-bit-clear 16x8 form is 8 source columns = 16 hires columns: the map entry advances every 8 source units and
 * the column within it is col = source & 7 (a shift of 3, never 4). The size-bit-set 16x16 form is 16 source
 * columns = 32 hires columns. A 16x16 tilemap entry names the top-left 8x8 quadrant and automatically includes +1
 * (top-right), +16 (bottom-left) and +17 (bottom-right) in tile-index space; the entry carries the 10-bit tile
 * number, the 3-bit palette, the priority bit, H-flip (bit 14) and V-flip (bit 15). Whole-cell H/V flip swaps the
 * quadrant and then mirrors inside the 8x8, and the tile index wraps modulo 0x400; both are stated model rules,
 * not a hardware measurement (they mirror snes_m1_bg_pixel16). Mode 5 is BG1 4bpp (main) + BG2 2bpp (sub). The
 * fixed 256x224 model frame represents the left 256 of the 512 hires columns: model column x is hires column x,
 * the source column is x>>1, even = sub (BG2) and odd = main (BG1). A 16x16 cell covers 16 source columns = 32
 * hires columns; the quadrant advances every 8 source columns. The right 256 hires columns are not represented (a
 * stated model limit).
 *
 * Mode 6 documented basis (snes.nesdev.org/wiki/Backgrounds; snes.nesdev.org/wiki/Offset-per-tile): Mode 6 is
 * forced hires like Mode 5 but replaces BG2 with an invisible BG3 offset-per-tile table; BG1 is 4bpp and the
 * 16x16 size is selected by BGMODE bit 4 (BG3 stays 16x8 because bit 6 is clear). The OPT table is the BG3
 * tilemap: the row selected by BG3VOFS holds horizontal offsets and the next tile row holds vertical offsets;
 * each entry has bit 13 overriding BG1 and bits 9-0 as the value; horizontal uses bits 9-3 plus the layer's fine
 * HOFS low 3 bits, vertical uses bits 9-0 and replaces VOFS, and one entry applies to a whole tile column. A
 * 16x16 BG1 cell spans two 8-source-pixel OPT columns; the primary sources do not say which entry applies to
 * the second half, so the model samples the entry at the cell's left source column (cx = source & ~15) as a
 * stated cell-origin OPT sampling model rule. The per-8-pixel OPT-column alternative and the BG3-16x16 OPT row
 * variant are not tested. The 256x224 model frame represents the left 256 of the 512 hires columns (model column
 * x is hires x, source x>>1, even = sub, odd = main).
 */

/* ---- MODE-07: Mode 5 BG1/BG2 16x16 quadrants under the forced-hires de-interleave ----
 * Scene: BGMODE=$35 (mode 5, bit 4 BG1 16x16, bit 5 BG2 16x16), TM=$01 (BG1 main), TS=$02 (BG2 sub), BG1SC=$00,
 * BG2SC=$04, BG12NBA=$32 (BG1 chars $4000 4bpp, BG2 chars $6000 2bpp), all scroll zero, backdrop CGRAM 0 =
 * 0x4000. BG1 map word 0 = 0x0410 (tile 0x10 palette 1); BG2 map word 0 = 0x0810 (tile 0x10 palette 2); word 1
 * of each map is left zero. BG1 4bpp tiles: 0x10 solid 1 -> CGRAM 17 RED, 0x11 solid 2 -> 18 GREEN, 0x20 solid
 * 3 -> 19 BLUE, 0x21 solid 4 -> 20 YELLOW. BG2 2bpp tiles: 0x10 solid 1 -> CGRAM 9 MAGENTA, 0x11 solid 2 -> 10
 * CYAN, 0x20 solid 3 -> 11 WHITE, 0x21 solid 1 -> 9 MAGENTA.
 *
 * Hand derivation (model x is hires x, source = x>>1, even = sub BG2, odd = main BG1; the map entry is the
 * top-left quadrant, qx = (source>>3)&1 and qy = (y>>3)&1 select +1/+16/+17):
 *   (2,4) source 1 even -> TL 0x10 pixel 1 palette 2 -> CGRAM 9 MAGENTA.
 *   (3,4) source 1 odd -> TL 0x10 pixel 1 palette 1 -> CGRAM 17 RED.
 *   (15,4) source 7 odd -> TL 0x10 pixel 1 palette 1 -> CGRAM 17 RED.
 *   (16,4) source 8 even -> TR 0x11 pixel 2 palette 2 -> CGRAM 10 CYAN.
 *   (17,4) source 8 odd -> TR 0x11 pixel 2 palette 1 -> CGRAM 18 GREEN.
 *   (2,12) source 1 even -> BL 0x20 pixel 3 palette 2 -> CGRAM 11 WHITE.
 *   (3,12) source 1 odd -> BL 0x20 pixel 3 palette 1 -> CGRAM 19 BLUE.
 *   (16,12) source 8 even -> BR 0x21 pixel 1 palette 2 -> CGRAM 9 MAGENTA.
 *   (17,12) source 8 odd -> BR 0x21 pixel 4 palette 1 -> CGRAM 20 YELLOW.
 * Pre-fix (8x8 fetch): (17,4) reads map col 1 word 1 (zero) -> backdrop, and (3,12) reads map word 32 (zero) ->
 * backdrop, so both named pixels fail before the 16x16 branch exists.
 * Controls: clearing BGMODE bit 4 (0x25) makes BG1 8x8 so (17,4) reads the empty map word 1 (backdrop) while the
 * BG2 16x16 pixel (16,4) stays CYAN; clearing bit 5 (0x15) makes BG2 8x8 so (16,4) reads the empty BG2 word 1
 * (backdrop) while the BG1 16x16 pixel (17,4) stays GREEN. Each bit changes its own layer for its own reason.
 * The restored state re-reads (17,4) GREEN after one extra unchanged frame (the render path is a pure function
 * of machine state).
 */
static void case_ppu_mode5_bg16_quadrants(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x35u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x02u); /* TS: BG2 on the subscreen */
  cg_put(s, 17u, COL_RED);
  cg_put(s, 18u, COL_GREEN);
  cg_put(s, 19u, COL_BLUE);
  cg_put(s, 20u, COL_YELLOW);
  cg_put(s, 9u, COL_MAGENTA);
  cg_put(s, 10u, COL_CYAN);
  cg_put(s, 11u, COL_WHITE);
  tile_solid(s, 0x4000u, 0x10u, 4u, 1u); /* BG1 TL solid pixel 1 -> palette 1 -> CGRAM 17 */
  tile_solid(s, 0x4000u, 0x11u, 4u, 2u); /* BG1 TR solid pixel 2 -> CGRAM 18 */
  tile_solid(s, 0x4000u, 0x20u, 4u, 3u); /* BG1 BL solid pixel 3 -> CGRAM 19 */
  tile_solid(s, 0x4000u, 0x21u, 4u, 4u); /* BG1 BR solid pixel 4 -> CGRAM 20 */
  tile_solid(s, 0x6000u, 0x10u, 2u, 1u); /* BG2 TL solid pixel 1 -> palette 2 -> CGRAM 9 */
  tile_solid(s, 0x6000u, 0x11u, 2u, 2u); /* BG2 TR solid pixel 2 -> CGRAM 10 */
  tile_solid(s, 0x6000u, 0x20u, 2u, 3u); /* BG2 BL solid pixel 3 -> CGRAM 11 */
  tile_solid(s, 0x6000u, 0x21u, 2u, 1u); /* BG2 BR solid pixel 1 -> CGRAM 9 */
  vram_put(s, 0x0000u, 0x10u, 0x04u); /* BG1 map word 0: 0x0410 (tile 0x10 palette 1) */
  vram_put(s, 0x0400u, 0x10u, 0x08u); /* BG2 map word 0: 0x0810 (tile 0x10 palette 2) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_MAGENTA);  /* source 1 even -> BG2 TL */
  CHECK(ppu_pixel(s, 3u, 4u) == COL_RED);      /* source 1 odd -> BG1 TL */
  CHECK(ppu_pixel(s, 15u, 4u) == COL_RED);     /* source 7 odd -> BG1 TL */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_CYAN);    /* source 8 even -> BG2 TR */
  CHECK(ppu_pixel(s, 17u, 4u) == COL_GREEN);   /* source 8 odd -> BG1 TR */
  CHECK(ppu_pixel(s, 2u, 12u) == COL_WHITE);   /* source 1 even -> BG2 BL */
  CHECK(ppu_pixel(s, 3u, 12u) == COL_BLUE);    /* source 1 odd -> BG1 BL */
  CHECK(ppu_pixel(s, 16u, 12u) == COL_MAGENTA); /* source 8 even -> BG2 BR */
  CHECK(ppu_pixel(s, 17u, 12u) == COL_YELLOW); /* source 8 odd -> BG1 BR */
  /* Control: clear BGMODE bit 4 -> BG1 is 8x8, BG2 stays 16x16. (17,4) reads the empty map word 1. */
  pw(s, 0x05u, 0x25u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 17u, 4u) == 0x4000u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_CYAN);
  /* Control: clear bit 5 -> BG2 is 8x8, BG1 stays 16x16. (16,4) reads the empty BG2 word 1. */
  pw(s, 0x05u, 0x15u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == 0x4000u);
  CHECK(ppu_pixel(s, 17u, 4u) == COL_GREEN);
  /* Restore both bits and re-read the same pixel after one extra unchanged frame (idempotency). */
  pw(s, 0x05u, 0x35u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 17u, 4u) == COL_GREEN);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 17u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* ---- MODE-07: Mode 5 16x16 whole-cell flip and the 0x400 tile-base wrap ----
 * Same machine (BGMODE=$35, TM=$01, TS=$02). BG1 map word 0 = 0x03FF (tile 0x3FF palette 0), BG2 word 0 =
 * 0x0BFF (tile 0x3FF palette 2); BG1 map word 1 = 0x0010 (tile 0x010 palette 0) so the 8x8 control reads a
 * distinct map entry. Corner-only tiles make every local pixel except (0,0) transparent, so the probes see both
 * the quadrant swap and the in-8x8 mirror. BG1 4bpp at $4000: 0x3FF pixel 1 -> CGRAM 1 RED, 0x000 pixel 2 -> 2
 * GREEN, 0x00F pixel 3 -> 3 BLUE, 0x010 pixel 4 -> 4 YELLOW. BG2 2bpp at $6000: 0x3FF pixel 1 -> CGRAM 9 MAGENTA,
 * 0x000 pixel 2 -> 10 CYAN, 0x00F pixel 3 -> 11 WHITE, 0x010 pixel 1 -> 9 MAGENTA. Quadrants at base 0x3FF:
 * TL 0x3FF, TR (0x3FF+1)&0x3FF = 0x000, BL (0x3FF+16)&0x3FF = 0x00F, BR (0x3FF+17)&0x3FF = 0x010.
 *
 * Hand derivation (even = sub BG2, odd = main BG1):
 *   No flip: BG1 (1,0) TL RED, (17,0) TR GREEN, (1,8) BL BLUE, (17,8) BR YELLOW; BG2 (0,0) TL MAGENTA,
 *     (16,0) TR CYAN, (0,8) BL WHITE, (16,8) BR MAGENTA.
 *   H flip (BG1 0x43FF, BG2 0x4BFF): qx ^= 1 and col = 7-col. (15,0) source 7 -> TR 0x000 at local col 0 GREEN;
 *     (0,0) -> TR at local col 7 (empty) backdrop; BG2 (14,0) -> TR CYAN.
 *   V flip (0x83FF, 0x8BFF): qy ^= 1 and row = 7-row. (1,7) -> BL 0x00F at local row 0 BLUE; BG2 (0,7) WHITE.
 *   HV flip (0xC3FF, 0xCBFF): (15,7) -> BR 0x010 at local (0,0) YELLOW; BG2 (14,7) MAGENTA.
 * Pre-fix (8x8 fetch): (17,0) reads map word 1 = 0x0010 (tile 0x010 corner pixel 4 -> YELLOW, not the TR
 *   quadrant GREEN) and (1,8) reads map word 32 (zero) -> tile 0 pixel 2 GREEN (not the BL quadrant BLUE), so
 *   both named pixels fail before the 16x16 branch exists.
 * Changed-register control: restore the no-flip entries, then clear BGMODE bit 4 (0x25): BG1 8x8 makes (17,0)
 *   read map word 1 = 0x0010 (tile 0x010 pixel 4 -> CGRAM 4 YELLOW, not the 16x16 TR quadrant GREEN) while the
 *   BG2 16x16 pixel (16,0) stays CYAN.
 * Changed-base control: rewrite the tiles and entries for base 0x3FE (BG1 0xC3FE, BG2 0xCBFE) with HV flip. The
 *   quadrants become 0x3FE, 0x3FF, 0x00E, 0x00F; (15,7) -> BR 0x00F pixel 3 -> BLUE (not the base-0x3FF
 *   YELLOW) and BG2 (14,7) -> 0x00F pixel 2 palette 2 -> CYAN (not the base-0x3FF MAGENTA). The wrap at the
 *   10-bit boundary is a stated model rule. Re-read (15,7) BLUE after one extra unchanged frame.
 */
static void case_ppu_mode5_bg16_flip_wrap(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x35u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x02u); /* TS: BG2 on the subscreen */
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 3u, COL_BLUE);
  cg_put(s, 4u, COL_YELLOW);
  cg_put(s, 9u, COL_MAGENTA);
  cg_put(s, 10u, COL_CYAN);
  cg_put(s, 11u, COL_WHITE);
  tile_corner(s, 0x4000u, 0x3FFu, 4u, 1u);
  tile_corner(s, 0x4000u, 0x000u, 4u, 2u);
  tile_corner(s, 0x4000u, 0x00Fu, 4u, 3u);
  tile_corner(s, 0x4000u, 0x010u, 4u, 4u);
  tile_corner(s, 0x6000u, 0x3FFu, 2u, 1u);
  tile_corner(s, 0x6000u, 0x000u, 2u, 2u);
  tile_corner(s, 0x6000u, 0x00Fu, 2u, 3u);
  tile_corner(s, 0x6000u, 0x010u, 2u, 1u);
  vram_put(s, 0x0000u, 0xFFu, 0x03u); /* BG1 map word 0: 0x03FF, tile 0x3FF, palette 0, no flip */
  vram_put(s, 0x0400u, 0xFFu, 0x0Bu); /* BG2 map word 0: 0x0BFF, tile 0x3FF, palette 2, no flip */
  vram_put(s, 0x0001u, 0x10u, 0x00u); /* BG1 map word 1: 0x0010, tile 0x010 palette 0 (the 8x8 control entry) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);       /* BG1 TL local (0,0) */
  CHECK(ppu_pixel(s, 17u, 0u) == COL_GREEN);    /* BG1 TR */
  CHECK(ppu_pixel(s, 1u, 8u) == COL_BLUE);      /* BG1 BL */
  CHECK(ppu_pixel(s, 17u, 8u) == COL_YELLOW);   /* BG1 BR */
  CHECK(ppu_pixel(s, 0u, 0u) == COL_MAGENTA);   /* BG2 TL */
  CHECK(ppu_pixel(s, 16u, 0u) == COL_CYAN);     /* BG2 TR */
  CHECK(ppu_pixel(s, 0u, 8u) == COL_WHITE);     /* BG2 BL */
  CHECK(ppu_pixel(s, 16u, 8u) == COL_MAGENTA);  /* BG2 BR */
  /* H flip: qx ^= 1 and col = 7-col. */
  vram_put(s, 0x0000u, 0xFFu, 0x43u); /* BG1 0x43FF */
  vram_put(s, 0x0400u, 0xFFu, 0x4Bu); /* BG2 0x4BFF */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 15u, 0u) == COL_GREEN);    /* TR 0x000 at mirrored local col 0 */
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u);       /* TR mirrored local col 7 is empty */
  CHECK(ppu_pixel(s, 14u, 0u) == COL_CYAN);     /* BG2 TR */
  /* V flip: qy ^= 1 and row = 7-row. */
  vram_put(s, 0x0000u, 0xFFu, 0x83u); /* BG1 0x83FF */
  vram_put(s, 0x0400u, 0xFFu, 0x8Bu); /* BG2 0x8BFF */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 7u) == COL_BLUE);      /* BL 0x00F at mirrored local row 0 */
  CHECK(ppu_pixel(s, 0u, 7u) == COL_WHITE);     /* BG2 BL */
  /* HV flip: both quadrant swaps and both mirrors. */
  vram_put(s, 0x0000u, 0xFFu, 0xC3u); /* BG1 0xC3FF */
  vram_put(s, 0x0400u, 0xFFu, 0xCBu); /* BG2 0xCBFF */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 15u, 7u) == COL_YELLOW);   /* BR 0x010 at local (0,0) */
  CHECK(ppu_pixel(s, 14u, 7u) == COL_MAGENTA);  /* BG2 BR */
  /* Control: restore the no-flip entries, then clear BGMODE bit 4 -> BG1 8x8; (17,0) reads map word 1
   * (tile 0x010 pixel 4 -> YELLOW) while the BG2 16x16 pixel (16,0) stays CYAN. */
  vram_put(s, 0x0000u, 0xFFu, 0x03u);
  vram_put(s, 0x0400u, 0xFFu, 0x0Bu);
  pw(s, 0x05u, 0x25u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 17u, 0u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 16u, 0u) == COL_CYAN);
  /* Changed-base control: base 0x3FE with HV flip. Quadrants 0x3FE, 0x3FF, 0x00E, 0x00F. */
  pw(s, 0x05u, 0x35u);
  cg_put(s, 5u, COL_MAGENTA);
  cg_put(s, 6u, COL_CYAN);
  tile_corner(s, 0x4000u, 0x3FEu, 4u, 5u);
  tile_corner(s, 0x4000u, 0x3FFu, 4u, 1u);
  tile_corner(s, 0x4000u, 0x00Eu, 4u, 6u);
  tile_corner(s, 0x4000u, 0x00Fu, 4u, 3u);
  tile_corner(s, 0x6000u, 0x3FEu, 2u, 1u);
  tile_corner(s, 0x6000u, 0x3FFu, 2u, 2u);
  tile_corner(s, 0x6000u, 0x00Eu, 2u, 3u);
  tile_corner(s, 0x6000u, 0x00Fu, 2u, 2u);
  vram_put(s, 0x0000u, 0xFEu, 0xC3u); /* BG1 0xC3FE */
  vram_put(s, 0x0400u, 0xFEu, 0xCBu); /* BG2 0xCBFE */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 15u, 7u) == COL_BLUE);     /* BR 0x00F pixel 3, not the base-0x3FF YELLOW */
  CHECK(ppu_pixel(s, 14u, 7u) == COL_CYAN);     /* BG2 BR 0x00F pixel 2, not the base-0x3FF MAGENTA */
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 15u, 7u) == COL_BLUE);     /* unchanged frame, same pixel */
  free(snes);
  free(image);
}

/* ---- MODE-07: Mode 5 16x16 map extent - BG1HOFS/BG1VOFS select the full 512-source-pixel map ----
 * Same machine (BGMODE=$35, TM=$01, TS=0). BG1 16x16 map: word 0 = 0x0410 (tile 0x10 palette 1), word 16 =
 * 0x0411 (tile 0x11 palette 1), word 512 = 0x0420 (tile 0x20 palette 1). BG1 4bpp tiles at $4000: 0x10 solid 1 ->
 * CGRAM 17 RED, 0x11 solid 2 -> 18 GREEN, 0x20 solid 3 -> 19 BLUE. A 32x32-entry 16x16 map covers 512 source pixels
 * per axis, so the scroll wrap is 511 (not the 8x8 path's 255).
 *
 * Hand derivation (model x is hires x, source = x>>1, odd = main BG1; y is the source row):
 *   Zero scroll: (1,0) source 0 -> xx 0, yy 0 -> word 0 TL 0x10 pixel 1 -> RED.
 *   BG1HOFS=256: (1,0) -> xx = (0+256) & 511 = 256 -> map col 16 word 16 TL 0x11 pixel 2 -> GREEN.
 *   BG1VOFS=256: (1,0) -> yy = (0+256) & 511 = 256 -> map row 16 word 512 TL 0x20 pixel 3 -> BLUE.
 * Pre-fix (& 255): BG1HOFS=256 wraps xx to 0 (word 0 -> RED) and BG1VOFS=256 wraps yy to 0 (word 0 -> RED), so
 *   both named pixels fail before the wrap is sized to the map.
 * Controls: restoring HOFS=VOFS=0 returns (1,0) to word 0 RED; the second half of the map is reachable only
 *   through the wider wrap.
 */
static void case_ppu_mode5_bg16_scroll_mapsize(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x35u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 17u, COL_RED);
  cg_put(s, 18u, COL_GREEN);
  cg_put(s, 19u, COL_BLUE);
  tile_solid(s, 0x4000u, 0x10u, 4u, 1u); /* word 0 TL solid pixel 1 -> CGRAM 17 */
  tile_solid(s, 0x4000u, 0x11u, 4u, 2u); /* word 16 TL solid pixel 2 -> CGRAM 18 */
  tile_solid(s, 0x4000u, 0x20u, 4u, 3u); /* word 512 TL solid pixel 3 -> CGRAM 19 */
  vram_put(s, 0x0000u, 0x10u, 0x04u); /* BG1 word 0: 0x0410 (tile 0x10 palette 1) */
  vram_put(s, 0x0010u, 0x11u, 0x04u); /* BG1 word 16: 0x0411 (tile 0x11 palette 1) */
  vram_put(s, 0x0200u, 0x20u, 0x04u); /* BG1 word 512: 0x0420 (tile 0x20 palette 1) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED); /* zero scroll -> word 0 TL */
  /* BG1HOFS = 256: xx = 256 -> map col 16 (word 16), TL 0x11 pixel 2 -> GREEN. */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x01u);
  CHECK(s->snes_ppu_hofs[0] == 256u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  /* Reset H; BG1VOFS = 256: yy = 256 -> map row 16 (word 512), TL 0x20 pixel 3 -> BLUE. */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x00u);
  CHECK(s->snes_ppu_hofs[0] == 0u);
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x01u);
  CHECK(s->snes_ppu_vofs[0] == 256u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_BLUE);
  /* Control: zero both scrolls -> the ordinary map origin word 0 RED. */
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x00u);
  CHECK(s->snes_ppu_vofs[0] == 0u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);
  free(snes);
  free(image);
}

/* ---- MODE-09: Mode 6 BG1 16x16 quadrants with the two-row BG3 offset-per-tile ----
 * Scene: BGMODE=$16 (mode 6, bit 4 BG1 16x16; bits 5-6 clear), TM=$01, TS=$01 (BG1 on both hires parities),
 * BG1SC=$00, BG3SC=$08 (OPT table at word $0800), BG12NBA=$32 (BG1 chars $4000), BG34NBA=$04, all scroll zero,
 * backdrop CGRAM 0 = 0x4000. BG1 4bpp tiles at $4000: 0x10 pixel 1 -> CGRAM 17 RED, 0x11 pixel 2 -> 18 GREEN,
 * 0x20 pixel 3 -> 19 BLUE, 0x21 pixel 4 -> 20 YELLOW, 0x12 pixel 3 -> 19 BLUE, 0x13 pixel 4 -> 20 YELLOW, 0x14
 * pixel 4 -> 20 YELLOW. BG1 map: all 0x0410 (tile 0x10 palette 1), word 1 = 0x0412 (tile 0x12), word 32 =
 * 0x0414 (tile 0x14).
 *
 * Hand derivation (model x is hires x, source = x>>1; a 16x16 cell covers source 0..15, quadrant every 8):
 *   No OPT: (2,4) source 1 -> TL 0x10 pixel 1 -> RED; (16,4) source 8 -> TR 0x11 pixel 2 -> GREEN; (2,12) ->
 *     BL 0x20 pixel 3 -> BLUE; (16,12) -> BR 0x21 pixel 4 -> YELLOW.
 *   Pre-fix (8x8 fetch): (16,4) reads map word 1 = 0x0412 pixel 3 -> BLUE (not GREEN) and (2,12) reads map word
 *     32 = 0x0414 pixel 4 -> YELLOW (not BLUE), so both named pixels fail before the 16x16 branch exists.
 *   H alone (OPT row 0 words $0800/$0801 = 0x2010: bit 13 BG1, value 16; cell origin tcol 0): eff_h 16, so
 *     (2,4) xx 17 -> map word 1 TL 0x12 pixel 3 -> BLUE and (16,4) xx 24 -> word 1 TR 0x13 pixel 4 -> YELLOW.
 *   H bit-13 control (0x0010, bit 13 clear): eff_h 0 -> (2,4) RED.
 *   V alone (row 0 = 0x0010 with bit 13 clear, row 1 words $0820/$0821 = 0x2010): eff_v 16, so (2,4) yy 20 ->
 *     map word 32 TL 0x14 pixel 4 -> YELLOW.
 *   V bit-13 control (0x0010): eff_v 0 -> (2,4) RED.
 *   Two-row control (row 0 = 0x2010, row 1 = 0x0010 with bit 13 clear): (2,4) is the horizontal offset BLUE, not
 *     the vertical YELLOW a model reading row 0 as vertical would give.
 *   TS parity control (row 0 = 0x0000, row 1 = 0x2010, TS.0 clear): (2,4) even sub -> backdrop 0x4000 while
 *     (3,4) odd main -> yy 20 -> 0x0414 pixel 4 YELLOW. Restore TS and re-read (3,4) after one extra unchanged
 *     frame.
 */
static void case_ppu_mode6_bg16_opt(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x16u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x01u); /* TS: BG1 on the subscreen too */
  cg_put(s, 17u, COL_RED);
  cg_put(s, 18u, COL_GREEN);
  cg_put(s, 19u, COL_BLUE);
  cg_put(s, 20u, COL_YELLOW);
  tile_solid(s, 0x4000u, 0x10u, 4u, 1u); /* TL pixel 1 -> CGRAM 17 */
  tile_solid(s, 0x4000u, 0x11u, 4u, 2u); /* TR pixel 2 -> CGRAM 18 */
  tile_solid(s, 0x4000u, 0x20u, 4u, 3u); /* BL pixel 3 -> CGRAM 19 */
  tile_solid(s, 0x4000u, 0x21u, 4u, 4u); /* BR pixel 4 -> CGRAM 20 */
  tile_solid(s, 0x4000u, 0x12u, 4u, 3u); /* H-shifted TL pixel 3 -> CGRAM 19 */
  tile_solid(s, 0x4000u, 0x13u, 4u, 4u); /* H-shifted TR pixel 4 -> CGRAM 20 */
  tile_solid(s, 0x4000u, 0x14u, 4u, 4u); /* V-shifted TL pixel 4 -> CGRAM 20 */
  ppu_map_fill(s, 0x0000u, 0x0410u, 1024u); /* BG1: all tile 0x10 palette 1 */
  vram_put(s, 0x0001u, 0x12u, 0x04u); /* BG1 word 1: 0x0412 (tile 0x12 palette 1) */
  vram_put(s, 0x0020u, 0x14u, 0x04u); /* BG1 word 32: 0x0414 (tile 0x14 palette 1) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  /* No-OPT baseline. */
  CHECK(ppu_pixel(s, 2u, 4u) == COL_RED);     /* TL 0x10 pixel 1 */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_GREEN);  /* TR 0x11 pixel 2 */
  CHECK(ppu_pixel(s, 2u, 12u) == COL_BLUE);   /* BL 0x20 pixel 3 */
  CHECK(ppu_pixel(s, 16u, 12u) == COL_YELLOW); /* BR 0x21 pixel 4 */
  /* H alone: row 0 words $0800/$0801 = 0x2010. */
  vram_put(s, 0x0800u, 0x10u, 0x20u);
  vram_put(s, 0x0801u, 0x10u, 0x20u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_BLUE);    /* xx 17 -> map word 1 TL 0x12 pixel 3 */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_YELLOW); /* xx 24 -> map word 1 TR 0x13 pixel 4 */
  /* H bit-13 control: 0x0010 has bit 13 clear -> the ordinary scroll RED. */
  vram_put(s, 0x0800u, 0x10u, 0x00u);
  vram_put(s, 0x0801u, 0x10u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_RED);
  /* V alone: row 0 = 0x0010 (bit 13 clear), row 1 words $0820/$0821 = 0x2010. */
  vram_put(s, 0x0820u, 0x10u, 0x20u);
  vram_put(s, 0x0821u, 0x10u, 0x20u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_YELLOW);  /* yy 20 -> map word 32 TL 0x14 pixel 4 */
  /* V bit-13 control: 0x0010 has bit 13 clear -> RED. */
  vram_put(s, 0x0820u, 0x10u, 0x00u);
  vram_put(s, 0x0821u, 0x10u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_RED);
  /* Two-row control: the value in row 0 with row 1 = 0x0010 (bit 13 clear) is horizontal -> BLUE, not the
   * vertical YELLOW. */
  vram_put(s, 0x0800u, 0x10u, 0x20u);
  vram_put(s, 0x0801u, 0x10u, 0x20u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_BLUE);
  /* TS parity control: row 0 = 0x0000, row 1 = 0x2010, TS.0 clear. The even (sub) column falls back to the
   * backdrop; the odd (main) column keeps BG1 with the vertical offset. */
  vram_put(s, 0x0800u, 0x00u, 0x00u);
  vram_put(s, 0x0801u, 0x00u, 0x00u);
  vram_put(s, 0x0820u, 0x10u, 0x20u);
  vram_put(s, 0x0821u, 0x10u, 0x20u);
  pw(s, 0x2Du, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 2u, 4u) == 0x4000u);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_YELLOW);
  /* Restore TS.0 and re-read after one extra unchanged frame (idempotency). */
  pw(s, 0x2Du, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_YELLOW);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_YELLOW);
  free(snes);
  free(image);
}

/* ---- MODE-09: Mode 6 16x16 whole-cell flip and the 0x400 tile-base wrap ----
 * Same machine (BGMODE=$16, TM=$01, TS=$01), no OPT entries. BG1 map word 0 = 0x03FF (tile 0x3FF palette 0);
 * word 1 = 0x0010 (tile 0x010 palette 0) so the 8x8 control reads a distinct entry. Corner-only tiles at $4000:
 * 0x3FF pixel 1 -> CGRAM 1 RED, 0x000 pixel 2 -> 2 GREEN, 0x00F pixel 3 -> 3 BLUE, 0x010 pixel 4 -> 4 YELLOW.
 * Quadrants at base 0x3FF: TL 0x3FF, TR 0x000, BL 0x00F, BR 0x010.
 *
 * Hand derivation (even and odd model columns both prove source = x>>1):
 *   No flip: (0,0) and (1,0) -> TL RED; (16,0) and (17,0) -> TR GREEN; (0,8) -> BL BLUE; (16,8) -> BR YELLOW.
 *   Pre-fix (8x8 fetch): (16,0) reads map word 1 = 0x0010 (tile 0x010 pixel 4 -> YELLOW, not GREEN) and (0,8)
 *     reads map word 32 (zero) -> tile 0 pixel 2 GREEN (not BLUE), so both named pixels fail before the 16x16
 *     branch exists.
 *   H flip (0x43FF): (14,0) and (15,0) source 7 -> TR 0x000 at mirrored local col 0 GREEN; (0,0) -> TR at local
 *     col 7 (empty) backdrop.
 *   V flip (0x83FF): (0,7) and (1,7) -> BL 0x00F at mirrored local row 0 BLUE.
 *   HV flip (0xC3FF): (14,7) and (15,7) -> BR 0x010 at local (0,0) YELLOW.
 * Changed-register control: restore the no-flip entry, then clear BGMODE bit 4 (0x06): BG1 8x8 makes (16,0)
 *   read map word 1 = 0x0010 (YELLOW), not the 16x16 TR quadrant GREEN.
 * Changed-base control: base 0x3FE with HV flip (entry 0xC3FE) changes the asserted pixels for its own reason
 *   (tiles 0x3FE MAGENTA C5, 0x3FF RED C1, 0x00E CYAN C6, 0x00F BLUE C3; the quadrants become 0x3FE, 0x3FF,
 *   0x00E, 0x00F). HV at (14,7) and (15,7) -> BR 0x00F pixel 3 -> BLUE, not the base-0x3FF YELLOW. Re-read
 *   (15,7) after one extra unchanged frame.
 */
static void case_ppu_mode6_bg16_flip_wrap(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x16u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x01u); /* TS: BG1 on the subscreen too */
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 3u, COL_BLUE);
  cg_put(s, 4u, COL_YELLOW);
  tile_corner(s, 0x4000u, 0x3FFu, 4u, 1u);
  tile_corner(s, 0x4000u, 0x000u, 4u, 2u);
  tile_corner(s, 0x4000u, 0x00Fu, 4u, 3u);
  tile_corner(s, 0x4000u, 0x010u, 4u, 4u);
  vram_put(s, 0x0000u, 0xFFu, 0x03u); /* BG1 map word 0: 0x03FF, tile 0x3FF, palette 0, no flip */
  vram_put(s, 0x0001u, 0x10u, 0x00u); /* BG1 map word 1: 0x0010, tile 0x010 palette 0 (the 8x8 control entry) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);      /* even, source 0 -> TL */
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);      /* odd, source 0 -> TL */
  CHECK(ppu_pixel(s, 16u, 0u) == COL_GREEN);   /* even, source 8 -> TR */
  CHECK(ppu_pixel(s, 17u, 0u) == COL_GREEN);   /* odd, source 8 -> TR */
  CHECK(ppu_pixel(s, 0u, 8u) == COL_BLUE);     /* BL */
  CHECK(ppu_pixel(s, 16u, 8u) == COL_YELLOW);  /* BR */
  /* H flip: qx ^= 1 and col = 7-col. */
  vram_put(s, 0x0000u, 0xFFu, 0x43u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 14u, 0u) == COL_GREEN);   /* TR 0x000 at mirrored local col 0 */
  CHECK(ppu_pixel(s, 15u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u);      /* TR mirrored local col 7 is empty */
  /* V flip: qy ^= 1 and row = 7-row. */
  vram_put(s, 0x0000u, 0xFFu, 0x83u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 7u) == COL_BLUE);     /* BL 0x00F at mirrored local row 0 */
  CHECK(ppu_pixel(s, 1u, 7u) == COL_BLUE);
  /* HV flip: both quadrant swaps and both mirrors. */
  vram_put(s, 0x0000u, 0xFFu, 0xC3u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 14u, 7u) == COL_YELLOW);  /* BR 0x010 at local (0,0) */
  CHECK(ppu_pixel(s, 15u, 7u) == COL_YELLOW);
  /* Control: restore the no-flip entry, then clear BGMODE bit 4 -> BG1 8x8; (16,0) reads word 1 (YELLOW). */
  vram_put(s, 0x0000u, 0xFFu, 0x03u);
  pw(s, 0x05u, 0x06u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 0u) == COL_YELLOW);
  /* Changed-base control: base 0x3FE with HV flip. */
  pw(s, 0x05u, 0x16u);
  cg_put(s, 5u, COL_MAGENTA);
  cg_put(s, 6u, COL_CYAN);
  tile_corner(s, 0x4000u, 0x3FEu, 4u, 5u);
  tile_corner(s, 0x4000u, 0x3FFu, 4u, 1u);
  tile_corner(s, 0x4000u, 0x00Eu, 4u, 6u);
  tile_corner(s, 0x4000u, 0x00Fu, 4u, 3u);
  vram_put(s, 0x0000u, 0xFEu, 0xC3u); /* BG1 0xC3FE, HV flip */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 14u, 7u) == COL_BLUE);    /* BR 0x00F pixel 3, not the base-0x3FF YELLOW */
  CHECK(ppu_pixel(s, 15u, 7u) == COL_BLUE);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 15u, 7u) == COL_BLUE);    /* unchanged frame, same pixel */
  free(snes);
  free(image);
}

/* ---- MODE-09: Mode 6 16x16 map extent - BG1HOFS/BG1VOFS select the full 512-source-pixel map ----
 * Same machine (BGMODE=$16, TM=$01, TS=$01), no OPT entries (BG3 map words $0800/$0820 left zero, so
 * eff_h/eff_v are the ordinary BG1HOFS/BG1VOFS). BG1 16x16 map: word 0 = 0x0410 (tile 0x10 palette 1), word 16 =
 * 0x0411 (tile 0x11 palette 1), word 512 = 0x0420 (tile 0x20 palette 1). BG1 4bpp tiles at $4000: 0x10 solid 1 ->
 * CGRAM 17 RED, 0x11 solid 2 -> 18 GREEN, 0x20 solid 3 -> 19 BLUE. A 32x32-entry 16x16 map covers 512 source pixels
 * per axis, so the scroll wrap is 511 (not the 8x8 path's 255).
 *
 * Hand derivation (model x is hires x, source = x>>1; TS=$01 shows BG1 on both parities):
 *   Zero scroll: (1,0) source 0 -> xx 0, yy 0 -> word 0 TL 0x10 pixel 1 -> RED.
 *   BG1HOFS=256: (1,0) -> xx = (0+256) & 511 = 256 -> map col 16 word 16 TL 0x11 pixel 2 -> GREEN.
 *   BG1VOFS=256: (1,0) -> yy = (0+256) & 511 = 256 -> map row 16 word 512 TL 0x20 pixel 3 -> BLUE.
 * Pre-fix (& 255): BG1HOFS=256 wraps xx to 0 (word 0 -> RED) and BG1VOFS=256 wraps yy to 0 (word 0 -> RED), so
 *   both named pixels fail before the wrap is sized to the map.
 * Controls: restoring HOFS=VOFS=0 returns (1,0) to word 0 RED; the second half of the map is reachable only
 *   through the wider wrap.
 */
static void case_ppu_mode6_bg16_scroll_mapsize(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x16u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x01u); /* TS: BG1 on the subscreen too */
  cg_put(s, 17u, COL_RED);
  cg_put(s, 18u, COL_GREEN);
  cg_put(s, 19u, COL_BLUE);
  tile_solid(s, 0x4000u, 0x10u, 4u, 1u); /* word 0 TL solid pixel 1 -> CGRAM 17 */
  tile_solid(s, 0x4000u, 0x11u, 4u, 2u); /* word 16 TL solid pixel 2 -> CGRAM 18 */
  tile_solid(s, 0x4000u, 0x20u, 4u, 3u); /* word 512 TL solid pixel 3 -> CGRAM 19 */
  vram_put(s, 0x0000u, 0x10u, 0x04u); /* BG1 word 0: 0x0410 (tile 0x10 palette 1) */
  vram_put(s, 0x0010u, 0x11u, 0x04u); /* BG1 word 16: 0x0411 (tile 0x11 palette 1) */
  vram_put(s, 0x0200u, 0x20u, 0x04u); /* BG1 word 512: 0x0420 (tile 0x20 palette 1) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED); /* zero scroll -> word 0 TL */
  /* BG1HOFS = 256: xx = 256 -> map col 16 (word 16), TL 0x11 pixel 2 -> GREEN. */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x01u);
  CHECK(s->snes_ppu_hofs[0] == 256u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  /* Reset H; BG1VOFS = 256: yy = 256 -> map row 16 (word 512), TL 0x20 pixel 3 -> BLUE. */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x00u);
  CHECK(s->snes_ppu_hofs[0] == 0u);
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x01u);
  CHECK(s->snes_ppu_vofs[0] == 256u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_BLUE);
  /* Control: zero both scrolls -> the ordinary map origin word 0 RED. */
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x00u);
  CHECK(s->snes_ppu_vofs[0] == 0u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);
  free(snes);
  free(image);
}
