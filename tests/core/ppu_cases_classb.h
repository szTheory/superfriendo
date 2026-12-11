/*
 * ppu_cases_classb.h - Class B diagnostic guests (plan 42-01; PPU-02, PPU-03). Included by core_tests.c
 * after ppu_cases_m7.h. Same rules as the other PPU case headers: original in-test register scripts and
 * tiles, hand-derived expected pixels (the arithmetic is in the comments), and a control in every case
 * that changes the input and asserts the changed result for its own reason.
 *
 * 16x16 documented basis (verified against fullsnes before encoding any expected pixel): the BG Map entry
 * carries the 10-bit Character Number in bits 0-9, X-Flip in bit 14 and Y-Flip in bit 15; "BG tiles are
 * processing carry-outs", so a 16x16 cell at base N is N (upper-left), N+1 (upper-right), N+10h
 * (lower-left) and N+11h (lower-right), wrapping modulo 400h. The whole-cell flip (swap the quadrant, then
 * mirror inside the 8x8) and the 0x3FF wrap are stated model rules pinned by this case; hardware behavior
 * is not tested.
 */

/* ---- PPU-02: 16x16 whole-cell H/V/HV flip with the 0x3FF tile-base wrap ----
 * Machine A: Mode 1, BG1 16x16 (BGMODE 0x11), TM=BG1, backdrop CGRAM 0 = 0x4000, BG1 map at word 0,
 * characters at byte 0x4000. Four corner-only tiles make the mirrored/unvisited columns transparent, so
 * the probes observe both the quadrant swap and the in-8x8 mirror. CGRAM 1..5 are RED, GREEN, BLUE,
 * YELLOW, MAGENTA.
 *
 * Quadrant selection (snes_m1_bg_pixel16): for the visible pixel (x,y) the map cell is
 * ((x>>4)&31,(y>>4)&31) = (0,0); qx = (x>>3)&1, qy = (y>>3)&1; cell_col = x&7, cell_row = y&7.
 * No flip: tile = (base + qx + qy*16) & 0x3FF. H flip: qx ^= 1 and cell_col = 7 - cell_col.
 * V flip: qy ^= 1 and cell_row = 7 - cell_row.
 */
static void case_ppu_mode1_bg16_flip_wrap(void) {
  uint8_t *image;
  uint8_t *image2;
  superfriendo_core_snes *snes = ppu_mode1_bg16_machine(0x11u, 0x01u, &image);
  superfriendo_core_snes *control = ppu_mode1_bg16_machine(0x11u, 0x01u, &image2);
  superfriendo_core_sys *s = &snes->state;
  superfriendo_core_sys *c = &control->state;
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 3u, COL_BLUE);
  cg_put(s, 4u, COL_YELLOW);
  cg_put(s, 5u, COL_MAGENTA);
  /* Base 0x3FF corner-only tiles: TL 0x3FF (C1), TR (0x3FF+1)&0x3FF = 0x000 (C2),
   * BL (0x3FF+16)&0x3FF = 0x00F (C3), BR (0x3FF+17)&0x3FF = 0x010 (C4). */
  tile_corner(s, 0x4000u, 0x3FFu, 4u, 1u);
  tile_corner(s, 0x4000u, 0x000u, 4u, 2u);
  tile_corner(s, 0x4000u, 0x00Fu, 4u, 3u);
  tile_corner(s, 0x4000u, 0x010u, 4u, 4u);
  vram_put(s, 0x0000u, 0xFFu, 0x03u); /* map word 0: entry 0x03FF, tile 0x3FF, palette 0, no flip */
  ppu_mode1_bg16_finish(snes);
  /* No flip: TL=0x3FF RED, TR=0x000 GREEN, BL=0x00F BLUE, BR=0x010 YELLOW. Each corner-only tile is
   * empty away from its local (0,0), so (7,0), (0,7) and (7,7) are the backdrop. */
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);      /* qx=0,qy=0 -> 0x3FF, local (0,0) */
  CHECK(ppu_pixel(s, 8u, 0u) == COL_GREEN);    /* qx=1,qy=0 -> 0x000, local (0,0) */
  CHECK(ppu_pixel(s, 0u, 8u) == COL_BLUE);     /* qx=0,qy=1 -> 0x00F, local (0,0) */
  CHECK(ppu_pixel(s, 8u, 8u) == COL_YELLOW);   /* qx=1,qy=1 -> 0x010, local (0,0) */
  CHECK(ppu_pixel(s, 7u, 0u) == 0x4000u);      /* TL cell col 7 is empty */
  CHECK(ppu_pixel(s, 0u, 7u) == 0x4000u);      /* TL cell row 7 is empty */
  CHECK(ppu_pixel(s, 7u, 7u) == 0x4000u);
  /* H flip (entry 0x43FF): qx ^= 1 and cell_col = 7 - cell_col. (7,0) maps to TR at local col 0;
   * (15,0) maps to TL at local col 0; (0,0) and (8,0) map to local col 7, which is empty. */
  vram_put(s, 0x0000u, 0xFFu, 0x43u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 7u, 0u) == COL_GREEN);    /* TR 0x000 sampled at mirrored local col 0 */
  CHECK(ppu_pixel(s, 15u, 0u) == COL_RED);     /* TL 0x3FF sampled at mirrored local col 0 */
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u);      /* mirrored local col 7 is empty */
  CHECK(ppu_pixel(s, 8u, 0u) == 0x4000u);
  /* V flip (entry 0x83FF): qy ^= 1 and cell_row = 7 - cell_row. (0,7) maps to BL at local row 0;
   * (0,15) maps to TL at local row 0; (0,0) and (0,8) map to local row 7, which is empty. */
  vram_put(s, 0x0000u, 0xFFu, 0x83u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 7u) == COL_BLUE);     /* BL 0x00F sampled at mirrored local row 0 */
  CHECK(ppu_pixel(s, 0u, 15u) == COL_RED);     /* TL 0x3FF sampled at mirrored local row 0 */
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u);      /* mirrored local row 7 is empty */
  CHECK(ppu_pixel(s, 0u, 8u) == 0x4000u);
  /* HV flip (entry 0xC3FF): both quadrant swaps and both mirrors. (7,7) maps to BR at local (0,0);
   * (15,15) maps to TL at local (0,0); (0,0) and (8,8) map to local (7,7), which is empty. */
  vram_put(s, 0x0000u, 0xFFu, 0xC3u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 7u, 7u) == COL_YELLOW);   /* BR 0x010 at local (0,0) */
  CHECK(ppu_pixel(s, 15u, 15u) == COL_RED);    /* TL 0x3FF at local (0,0) */
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u);
  CHECK(ppu_pixel(s, 8u, 8u) == 0x4000u);
  /* Changed-input control (machine B): base 0x3FE with HV flip (entry 0xC3FE) changes the asserted pixels
   * for its own reason (the base moved). Tiles: 0x3FE MAGENTA (C5), 0x3FF RED (C1), 0x00E CYAN (C6),
   * 0x00F BLUE (C3). HV at (7,7): qx=1,cell_col=0 and qy=1,cell_row=0, so tile = (0x3FE+17)&0x3FF = 0x00F
   * (BLUE, not the base-0x3FF YELLOW). HV at (15,15): qx=0,cell_col=0 and qy=0,cell_row=0, so tile = 0x3FE
   * (MAGENTA). The base-0x3FE control covers the 0x3FF wrap and the V mirror under the Phase 22
   * control-covered ruling; the H mirror and the +16 quadrant are mutant-covered. */
  cg_put(c, 1u, COL_RED);
  cg_put(c, 2u, COL_GREEN);
  cg_put(c, 3u, COL_BLUE);
  cg_put(c, 4u, COL_YELLOW);
  cg_put(c, 5u, COL_MAGENTA);
  cg_put(c, 6u, COL_CYAN);
  tile_corner(c, 0x4000u, 0x3FEu, 4u, 5u);
  tile_corner(c, 0x4000u, 0x3FFu, 4u, 1u);
  tile_corner(c, 0x4000u, 0x00Eu, 4u, 6u);
  tile_corner(c, 0x4000u, 0x00Fu, 4u, 3u);
  vram_put(c, 0x0000u, 0xFEu, 0xC3u); /* map word 0: entry 0xC3FE, HV flip */
  ppu_mode1_bg16_finish(control);
  CHECK(ppu_pixel(c, 7u, 7u) == COL_BLUE);     /* tile 0x00F, not the base-0x3FF YELLOW */
  CHECK(ppu_pixel(c, 15u, 15u) == COL_MAGENTA); /* tile 0x3FE at local (0,0) */
  CHECK(ppu_pixel(c, 7u, 7u) != COL_YELLOW);
  free(snes);
  free(control);
  free(image);
  free(image2);
}

/* ---- PPU-03: Mode 7 BG1 direct colour (CGWSEL bit 0) ----
 * Documented encoding (fullsnes "Direct Color Mode"; implemented by snes_direct_color): 256-colour BGs
 * (BG1 in Modes 3,4,7) with CGWSEL bit 0 set interpret the 8-bit pixel as BBGGGRRR and the BG Map palette
 * number as bgr LSBs, forming a 15-bit color whose explicit bit table is:
 *   Color Bit7-6 -> Blue Bit4-3 ; Palette Bit2 -> Blue Bit2 ; Blue Bit1-0 = 0
 *   Color Bit5-3 -> Green Bit4-2 ; Palette Bit1 -> Green Bit1 ; Green Bit0 = 0
 *   Color Bit2-0 -> Red Bit4-2 ; Palette Bit0 -> Red Bit1 ; Red Bit0 = 0
 * i.e. word = (pixel<<7 & 0x6000) | (group<<10 & 0x1000) | (pixel<<4 & 0x0380)
 *           | (group<<5 & 0x0040) | (pixel<<2 & 0x001C) | (group<<1 & 0x0002).
 * Mode 7 has no palette attributes in the BG Map, so the group is 0; Modes 3-4 are not rendered by this
 * model. Hand-derived: index 9 = BBGGGRRR 00 001 001 with bgr 000 -> Blue 0, Green 4, Red 4 = 0x0084.
 *
 * m7_machine leaves the matrix registers zero, so every screen pixel reads plane tile 1 at (0,0), which it
 * authors as index 9 (the diagonal pixel, CGRAM 9 = COL_WHITE 0x7FFF).
 */
static void case_ppu_m7_direct_color(void) {
  uint8_t *image;
  /* A: CGWSEL=$01 -> direct colour. (0,0) is index 9 -> 0x0084, not the CGRAM entry. */
  superfriendo_core_snes *snes = m7_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x30u, 0x01u); /* CGWSEL bit 0: direct colour */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == 0x0084u);
  free(snes);
  free(image);
  /* B: CGWSEL=$00 control -> the same pixel is CGRAM 9 = COL_WHITE 0x7FFF. This is also the pre-fix RED. */
  snes = m7_machine(&image);
  s = &snes->state;
  pw(s, 0x30u, 0x00u); /* CGWSEL bit 0 clear: palette */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_WHITE);
  CHECK(ppu_pixel(s, 0u, 0u) != 0x0084u);
  free(snes);
  free(image);
  /* C: CGWSEL=$01 with CGRAM 9 changed to COL_GREEN. Direct colour bypasses CGRAM, so (0,0) stays 0x0084. */
  snes = m7_machine(&image);
  s = &snes->state;
  cg_put(s, 9u, COL_GREEN);
  pw(s, 0x30u, 0x01u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == 0x0084u);
  CHECK(ppu_pixel(s, 0u, 0u) != COL_GREEN);
  free(snes);
  free(image);
  /* D: CGWSEL=$03 (direct + sub-screen enable), TS=$01 (BG1 on sub), CGADSUB=$01 (add BG1). The sub operand
   * is the same direct pixel 0x0084, so main+sub = Red 4+4=8, Green 4+4=8, Blue 0 = 0x0108. A CGRAM-based
   * sub operand would add 0x7FFF (31,31,31) and clamp to white, so 0x0108 proves the sub path is direct. */
  snes = m7_machine(&image);
  s = &snes->state;
  pw(s, 0x2Du, 0x01u); /* TS: BG1 on the subscreen */
  pw(s, 0x30u, 0x03u); /* CGWSEL: direct colour + sub-screen operand */
  pw(s, 0x31u, 0x01u); /* CGADSUB: add, BG1, no half */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == 0x0108u);
  free(snes);
  free(image);
}

/* ---- PPU-03: documented direct-colour scope (Mode 1 16-colour BG1 is unaffected) ----
 * fullsnes scopes direct colour to 256-colour BGs (BG1 in Modes 3,4,7); snes9x sets DirectColourMode only
 * for depth 8. Mode 1's BG1 is 4bpp (16 colours), so CGWSEL bit 0 does not change the pixel. ppu_mode1_bg_machine
 * (BGMODE 0x01, TM=BG1|BG2|BG3) places BG1 tile 1 (solid pixel 1) at map word 0 and CGRAM 1 = COL_RED.
 * Hand-derived index: palette 0 * 16 + pixel 1 = 1 -> CGRAM 1. The CGRAM-change control proves the pixel is
 * palette-resolved, so the non-application assertion is not vacuous.
 */
static void case_ppu_mode1_direct_color_scope(void) {
  uint8_t *image;
  uint8_t *image2;
  superfriendo_core_snes *snes = ppu_mode1_bg_machine(0x01u, &image);
  superfriendo_core_snes *control = ppu_mode1_bg_machine(0x01u, &image2);
  superfriendo_core_sys *s = &snes->state;
  superfriendo_core_sys *c = &control->state;
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED); /* baseline: CGRAM 1 */
  /* CGWSEL=$01 (bit 0 set): Mode 1 BG1 is 16-colour, so the documented behaviour is no change. */
  pw(s, 0x30u, 0x01u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  /* CGRAM-change control: the same pixel follows CGRAM 1 to GREEN, so the assertion is palette-resolved. */
  cg_put(s, 1u, COL_GREEN);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 0u, 0u) != COL_RED);
  /* CGWSEL=$00 control: both CGWSEL values agree for the documented reason (16-colour BG1 is not direct). */
  pw(c, 0x30u, 0x00u);
  pw(c, 0x00u, 0x0Fu);
  ppu_run_frames(c, 2u);
  CHECK(ppu_pixel(c, 0u, 0u) == COL_RED);
  free(snes);
  free(control);
  free(image);
  free(image2);
}
