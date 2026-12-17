/*
 * ppu_cases_modes57.h - Mode 7 EXTBG diagnostics (plan 51-01; MODE-08), included by core_tests.c after
 * ppu_cases_modes56.h. Same rules as the other PPU case headers: original in-test register scripts and tiles,
 * hand-derived expected pixels (the arithmetic is in the comments), and a control in every case that changes the
 * input and asserts the changed result for its own reason. Hardware is not tested; the evidence is model-level.
 *
 * EXTBG documented basis (snes.nesdev.org/wiki/Mode_7; snes.nesdev.org/wiki/Backgrounds;
 * sneslab.net/wiki/PPU_Registers; wiki.superfamicom.org/backgrounds; problemkaputt.de/fullsnes.htm): SETINI bit 6
 * ($2133) makes Mode 7 BG2 a second layer built from the SAME 8-bit character pixel as BG1, using the same 128x128
 * tilemap, character data and M7HOFS/M7VOFS affine registers. Bit 7 of that pixel is the BG2 per-pixel priority:
 * set is BG2.1p (above OBJ.1 and BG1) and clear is BG2.0p (below OBJ.0). The lower 7 bits are the BG2 CGRAM index
 * (128 colours), so pixel 0x00 and 0x80 are both transparent (index 0). BG2 is always indexed (direct colour is
 * BG1-only) and takes colour math through CGADSUB bit 1 because it is layer 1. Documented order: OBJ.3 > OBJ.2 >
 * BG2.1p > OBJ.1 > BG1 > OBJ.0 > BG2.0p > backdrop. The ROADMAP phrase "its own 128x128 tilemap" is read as the
 * Mode 7 128x128 tilemap, not an independent BG2 map/transform; the separate-map reading is a stated not_tested
 * interpretation. The fixed 256x224 model frame is used (no hires), and BG2 is present only where the shared BG1
 * pixel is non-zero.
 *
 * Scene: m7_machine's seeded identity plane (BGMODE=$07, identity A/D, zero centre and scroll, M7SEL 0) so the
 * affine fetch is the identity and the map tile position is x>>3 for y 0..7. Map words 0..3 are rewritten (low
 * byte only, $2118 stream) to tiles 5, 6, 7 and 8; their Mode 7 character data is written by m7_char_solid one
 * pixel per word high byte at tile*64 + row*8 + col (the word snes_m7_char reads), NOT by the planar tile_put
 * helper: tile 5 solid 0x83, tile 6 solid 0x02, tile 7 solid 0x80, tile 8 solid 0x00. CGRAM 131 MAGENTA, 128 RED
 * and 147 YELLOW are added; CGRAM 2 GREEN and 3 BLUE are already seeded by m7_machine. OBJ tile 0x40 is solid 4bpp
 * pixel 3 at byte base 0 (the ordinary OBJ path, words 1024-1039) and two sprites sit on line 4: sprite 0 X 0,
 * sprite 1 X 8, both Y stored 0xFF (top 0), tile 0x40, palette 1; sprite 0 priority 1, sprite 1 priority 0.
 *
 * Hand derivation at y = 4 (row 0; map tile index = x>>3):
 *   x 0..7   tile 5 pixel 0x83: BG1 CGRAM 131 MAGENTA; BG2 index 3 bit 7 set -> BG2.1p rank 5, CGRAM 3 BLUE.
 *   x 8..15  tile 6 pixel 0x02: BG1 CGRAM 2 GREEN; BG2 index 2 bit 7 clear -> BG2.0p rank 1, CGRAM 2 GREEN.
 *   x 16..23 tile 7 pixel 0x80: BG1 CGRAM 128 RED; BG2 index 0 -> transparent.
 *   x 24..31 tile 8 pixel 0x00: both layers transparent -> backdrop 0x4000.
 * Base scene TM = 0x03 (BG1 + BG2, OBJ off), $2133 = 0x40, so OBJ ranks are not part of the derivation:
 *   (0,4) BLUE (BG2.1p 5 > BG1 3); (8,4) GREEN (BG1 3 > BG2.0p 1); (16,4) RED; (24,4) 0x4000.
 * Pre-fix (no BG2 branch, BG1 rank 2): (0,4) is CGRAM 131 MAGENTA, and the TM = 0x02 control is backdrop 0x4000.
 * Controls: $2133 = 0 clears EXTBG so (0,4) becomes BG1 MAGENTA while (8,4) stays GREEN; TM = 0x02 (BG2 only)
 * shows BG2.1p BLUE at (0,4) and BG2.0p GREEN at (8,4) with 0x80/0x00 transparent at (16,4)/(24,4); sprite 0
 * priority 2 with TM = 0x13 makes (0,4) OBJ.2 YELLOW (CGRAM 147, rank 6 > BG2.1p 5); sprite 1 priority 0 with
 * TM = 0x12 makes (8,4) OBJ.0 YELLOW (rank 2 > BG2.0p 1); M7HOFS = 8 shifts the shared fetch so (0,4) reads tile 6
 * pixel 0x02 -> BG2.0p GREEN, and BG2HOFS/BG2VOFS = 8 leave it BLUE because BG2 uses M7HOFS; CGWSEL bit 0 leaves
 * the BG2 pixel BLUE (layer 1 is not direct-coloured) while BG2 off makes BG1 pixel 0x83 direct 0x400C. The
 * restored state re-reads (0,4) BLUE after one extra unchanged frame (the render path is a pure function of
 * machine state in the single-threaded core).
 *
 * EXTBG colour math: BG2 returns layer 1, so CGADSUB bit 1 enables its math and CGWSEL bit 1 chooses the sub-screen
 * operand (or the fixed colour when clear), exactly as the other indexed layers; snes_m1_color's per-channel
 * add/subtract, half, clip/prevent and clamp rules apply unchanged. The BG1 pixel at the same coordinate is layer 0
 * and is enabled by CGADSUB bit 0, not bit 1.
 *
 * Mode 6 colour-math documented basis (snes.nesdev.org/wiki/Backgrounds; the Phase 46/47 forced-hires model): Mode 6
 * is forced hires, so model column x is hires column x, the source column is x>>1, even = sub and odd = main. The
 * documented colour-math target is the main screen, so the odd pixel is mathed through snes_m1_color at the source
 * column while the even pixel stays the raw sub composite. CGWSEL bit 1 selects the sub-screen composite as the
 * operand and a clear bit selects the fixed colour; the sub-screen composite is the TS layer at the source column
 * (BG1 when TS bit 0 is set, otherwise the backdrop). The ares both-parity blend with its one-pixel lag and the wiki
 * "not practical" note are stated not_tested alternatives; hardware is not tested.
 *
 * Mode 7 mosaic documented basis (snes.nesdev.org/wiki/PPU_registers $2106; snes.nesdev.org/wiki/Mode_7): the block
 * grid is screen-anchored at (0,0) and every pixel in a block samples the affine fetch at the block's top-left
 * origin, after scroll. BG1 uses $2106 bit 0 for both axes; BG2 uses bit 0 for vertical and bit 1 for horizontal;
 * OBJ is not mosaicked. The size nibble (bits 7-4 plus one) reuses the existing snes_mosaic_origin rule. Mode 7 OBJ
 * colour math is CGADSUB bit 4 for every sprite palette (the wiki palettes-4-7 restriction is not tested);
 * ppu.mode7-obj-math pins the already-correct corner rather than a new code path.
 *
 * Comment accuracy: the rank/EXTBG comments in ppu_cases_m7.h, ppu_cases_mode6_m7obj.h and the ppu.setini cases
 * were updated in this phase's review-fix pass to the current rank numbers (OBJ.0..3 = 2/4/6/8, BG1 = 3,
 * BG2.1p = 5, BG2.0p = 1) and to "EXTBG is acted on in Mode 7 only"; their assertions are unchanged.
 */

/* ---- MODE-10: Mode 6 main-pixel hires colour math ----
 * Scene: ppu_modes23_machine(0x06, 0x01) (BGMODE=$06, TM=$01 BG1 main, BG1SC=$00, BG3SC=$08, BG12NBA=$32 so BG1
 * characters are at byte $4000, backdrop CGRAM 0 = 0x4000). The BG1 map is all tile 1 palette 1 (0x0401), tile 1 is
 * solid 4bpp pixel 1 and CGRAM 17 = RED, so the BG1 pixel at every source column is CGRAM 17 = RED (31,0,0). Mode 6
 * is forced hires: model column x is hires x, the source column is x>>1, even = sub and odd = main. Forced blank is
 * cleared with $2100 = 0x0F before the first render.
 *
 * Sub-operand path: TS = 0x01 (BG1 on the sub screen too), CGWSEL = 0x02 (sub-screen operand), CGADSUB = 0x81 (BG1
 * enable bit 0, subtract bit 7, no half).
 *   (3,4) odd source 1 main RED, operand = the sub BG1 at source 1 = RED -> (31-31, 0-0, 0-0) = 0x0000.
 *   (2,4) even source 1 is the raw sub composite = CGRAM 17 RED (the sub pixel takes no math).
 *   Control CGADSUB = 0x00 -> (3,4) = COL_RED, (2,4) = COL_RED.
 * Fixed-colour path: TS = 0x00 (sub = backdrop), CGWSEL = 0x00 (fixed operand), CGADSUB = 0x01 (BG1 enable, add),
 * fixed colour (5,3,2) written as $2132 = 0x25, 0x43, 0x82.
 *   (3,4) odd RED (31,0,0) + (5,3,2) = (36,3,2) clamped to (31,3,2) = 31 + 3*32 + 2*1024 = 0x087F.
 *   (2,4) even: no sub layer, so the raw sub composite is the backdrop 0x4000.
 *   Control CGADSUB = 0x00 -> (3,4) = COL_RED, (2,4) = 0x4000.
 * Pre-fix (no Mode 6 colour math): the odd pixel is the un-mathed main composite COL_RED in both paths, so the 0x0000
 * and 0x087F assertions fail. The restored fixed-colour state re-reads (3,4) 0x087F after one extra unchanged frame.
 *
 * Priority-1 path (the packed-layer rule): BG1 word 0 becomes 0x2401 (tile 1 palette 1 priority 1). Mode 6 has no BG2,
 * so a priority-1 BG1 tile must still take CGADSUB bit 0; reading the map priority as the layer would take bit 1
 * instead. With the fixed-colour operand still set and CGADSUB = 0x01 (BG1 enable), the odd pixel at (3,4) is
 * RED (31,0,0) + (5,3,2) = (31,3,2) = 0x087F. Control CGADSUB = 0x02 (BG2 bit) leaves (3,4) the un-mathed COL_RED.
 * The pre-fix encoding fails both assertions in opposite directions (0x01 gives COL_RED, 0x02 gives 0x087F).
 */
static void case_ppu_mode6_color_math(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x06u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  ppu_map_fill(s, 0x0000u, 0x0401u, 1024u); /* BG1: every map word tile 1 palette 1 */
  tile_solid(s, 0x4000u, 1u, 4u, 1u);       /* BG1 tile 1 solid 4bpp pixel 1 -> palette 1 -> CGRAM 17 */
  cg_put(s, 17u, COL_RED);
  pw(s, 0x00u, 0x0Fu); /* leave forced blank so the first frame renders */
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_RED);  /* odd (main) source 1 BG1 RED */
  CHECK(ppu_pixel(s, 2u, 4u) == 0x4000u);  /* even (sub) source 1: TS bit 0 clear -> backdrop */
  /* Sub-operand path: the odd pixel is main RED minus the sub BG1 RED. */
  pw(s, 0x2Du, 0x01u); /* TS: BG1 on the sub screen too */
  pw(s, 0x30u, 0x02u); /* CGWSEL: sub-screen operand */
  pw(s, 0x31u, 0x81u); /* CGADSUB: BG1 enable, subtract, no half */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == 0x0000u);  /* RED - RED = black */
  CHECK(ppu_pixel(s, 2u, 4u) == COL_RED);  /* the even (sub) pixel stays the raw sub composite */
  pw(s, 0x31u, 0x00u); /* control: no layer enabled -> the odd pixel is the un-mathed main composite */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_RED);
  /* Fixed-colour path: the odd pixel is main RED plus (5,3,2); the even pixel is the backdrop. */
  pw(s, 0x2Du, 0x00u); /* TS: no sub layer */
  pw(s, 0x30u, 0x00u); /* CGWSEL: fixed-colour operand */
  pw(s, 0x32u, 0x25u); /* fixed colour red 5 */
  pw(s, 0x32u, 0x43u); /* fixed colour green 3 */
  pw(s, 0x32u, 0x82u); /* fixed colour blue 2 */
  pw(s, 0x31u, 0x01u); /* CGADSUB: BG1 enable, add, no half */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == 0x087Fu); /* (31,0,0) + (5,3,2) = (31,3,2) */
  CHECK(ppu_pixel(s, 2u, 4u) == 0x4000u); /* even (sub): no sub layer -> backdrop */
  pw(s, 0x31u, 0x00u); /* control: colour math off -> the un-mathed main composite */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 2u, 4u) == 0x4000u);
  pw(s, 0x31u, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == 0x087Fu);
  ppu_run_frames(s, 1u); /* same-pixel re-read after one extra unchanged frame */
  CHECK(ppu_pixel(s, 3u, 4u) == 0x087Fu);
  /* Priority-1 path: the map priority bit must not select the colour-math layer (Mode 6 has no BG2). */
  vram_put(s, 0x0000u, 0x01u, 0x24u); /* BG1 word 0: 0x2401 tile 1 palette 1 priority 1 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == 0x087Fu); /* still CGADSUB bit 0: RED + fixed (5,3,2) */
  pw(s, 0x31u, 0x02u); /* control: CGADSUB bit 1 (BG2) must not enable a priority-1 BG1 tile */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_RED);
  free(snes);
  free(image);
}

/* Write one Mode 7 character tile: 64 pixels, one per VRAM word's HIGH byte at word tile*64 + row*8 + col,
 * matching snes_m7_char. Do NOT use tile_put/tile_solid for Mode 7 character data: they write planar 8bpp bytes
 * at half the word addresses and leave every Mode 7 pixel 0. */
static void m7_char_put(superfriendo_core_sys *s, uint32_t tile, const uint8_t *px) {
  uint32_t row;
  uint32_t col;
  for (row = 0u; row < 8u; row++)
    for (col = 0u; col < 8u; col++)
      vram_put(s, tile * 64u + row * 8u + col, 0u, px[row * 8u + col]);
}

static void m7_char_solid(superfriendo_core_sys *s, uint32_t tile, uint32_t pix) {
  uint8_t px[64];
  uint32_t i;
  for (i = 0u; i < 64u; i++) px[i] = (uint8_t)pix;
  m7_char_put(s, tile, px);
}

/* The EXTBG scene shared by the source/priority case and the colour-math pin: map words 0..3 -> tiles 5..8, the
 * four Mode 7 character pixels, the CGRAM additions, the OBJ tile and the two line-4 sprites. */
static void m7_extbg_scene(superfriendo_core_sys *s) {
  pw(s, 0x15u, 0x00u); /* map: low byte, increment after $2118 */
  pw(s, 0x16u, 0x00u);
  pw(s, 0x17u, 0x00u);
  pw(s, 0x18u, 5u); /* word 0 -> tile 5 */
  pw(s, 0x18u, 6u); /* word 1 -> tile 6 */
  pw(s, 0x18u, 7u); /* word 2 -> tile 7 */
  pw(s, 0x18u, 8u); /* word 3 -> tile 8 */
  m7_char_solid(s, 5u, 0x83u); /* BG1 CGRAM 131; BG2.1p CGRAM 3 */
  m7_char_solid(s, 6u, 0x02u); /* BG1 and BG2.0p CGRAM 2 */
  m7_char_solid(s, 7u, 0x80u); /* BG1 CGRAM 128; BG2 transparent */
  m7_char_solid(s, 8u, 0x00u); /* both transparent */
  cg_put(s, 131u, COL_MAGENTA);
  cg_put(s, 128u, COL_RED);
  cg_put(s, 147u, COL_YELLOW);
  tile_solid(s, 0x0000u, 0x40u, 4u, 3u); /* OBJ tile 0x40 solid 4bpp pixel 3 at bytes 0x800-0x81F */
  /* OAM bytes 0..7: sprite 0 (X 0, Y 0xFF top 0, tile 0x40, attr 0x12 palette 1 priority 1) and
   * sprite 1 (X 8, Y 0xFF, tile 0x40, attr 0x02 palette 1 priority 0). */
  pw(s, 0x02u, 0x00u);
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 0x00u);
  pw(s, 0x04u, 0xFFu);
  pw(s, 0x04u, 0x40u);
  pw(s, 0x04u, 0x12u);
  pw(s, 0x04u, 0x08u);
  pw(s, 0x04u, 0xFFu);
  pw(s, 0x04u, 0x40u);
  pw(s, 0x04u, 0x02u);
}

static void case_ppu_mode7_extbg(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = m7_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  m7_cfg c = m7_cfg_new();
  m7_extbg_scene(s);
  c.tm = 0x03u; /* BG1 + BG2, OBJ off */
  m7_apply(s, &c);
  pw(s, 0x33u, 0x40u); /* EXTBG on (Mode 7 only) */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);   /* BG2.1p rank 5 beats BG1 rank 3 */
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN);  /* BG1 3 vs BG2.0p 1: both render CGRAM GREEN; ppu.mode7-extbg-math discriminates */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_RED);   /* 0x80: BG2 index 0 transparent, BG1 CGRAM 128 */
  CHECK(ppu_pixel(s, 24u, 4u) == 0x4000u);   /* 0x00: both layers transparent */
  /* $2133-clear control: EXTBG off, so (0,4) is BG1 CGRAM 131 MAGENTA while (8,4) stays GREEN. */
  pw(s, 0x33u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_MAGENTA);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN);
  pw(s, 0x33u, 0x40u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  ppu_run_frames(s, 1u); /* same-pixel re-read after one extra unchanged frame */
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  /* BG2-only priority control: TM = 0x02. BG2.1p BLUE at (0,4), BG2.0p GREEN at (8,4), transparency elsewhere. */
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 16u, 4u) == 0x4000u);
  CHECK(ppu_pixel(s, 24u, 4u) == 0x4000u);
  /* OBJ.2 > BG2.1p control: sprite 0 attr 0x22 (palette 1, priority 2) and TM = 0x13 (BG1 + BG2 + OBJ). */
  pw(s, 0x02u, 0x01u); /* OAM byte address 2 */
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 0x40u); /* tile */
  pw(s, 0x04u, 0x22u); /* attr: palette 1, priority 2 */
  pw(s, 0x2Cu, 0x13u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_YELLOW); /* OBJ.2 rank 6 > BG2.1p rank 5 > BG1 rank 3 */
  /* Restore sprite 0 attr 0x12 and TM = 0x03 -> BG2.1p BLUE again. */
  pw(s, 0x02u, 0x01u);
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 0x40u);
  pw(s, 0x04u, 0x12u);
  pw(s, 0x2Cu, 0x03u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  /* OBJ.0 > BG2.0p control: TM = 0x12 (BG2 + OBJ), sprite 1 priority 0 -> OBJ.0 rank 2 beats BG2.0p rank 1. */
  pw(s, 0x2Cu, 0x12u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_YELLOW);
  pw(s, 0x2Cu, 0x02u); /* control: OBJ off -> BG2.0p GREEN */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN);
  /* Scroll control: TM = 0x02, M7HOFS = 8 moves the shared fetch to tile 6 pixel 0x02 -> BG2.0p GREEN. */
  c.tm = 0x02u;
  c.hofs = 8u;
  m7_apply(s, &c);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_GREEN);
  c.hofs = 0u;
  m7_apply(s, &c);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  /* BG2HOFS/BG2VOFS ($210F/$2110) = 8 must not move the Mode 7 layer: it uses M7HOFS, so (0,4) stays BLUE. */
  pw(s, 0x0Fu, 0x08u);
  pw(s, 0x10u, 0x08u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  /* Direct-colour scope: CGWSEL bit 0 leaves BG2 (layer 1) indexed BLUE; with BG2 off, BG1 pixel 0x83 is direct. */
  c.tm = 0x03u;
  c.hofs = 0u;
  m7_apply(s, &c);
  pw(s, 0x30u, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  pw(s, 0x2Cu, 0x01u); /* BG2 off: BG1 layer 0 direct colour of 0x83 = 0x400C */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == 0x400Cu);
  pw(s, 0x30u, 0x00u); /* CGWSEL off: BG1 CGRAM 131 MAGENTA */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_MAGENTA);
  free(snes);
  free(image);
}

/* EXTBG BG2 colour-math pin (a pin, not a new code path: it passes as soon as the Task 1 BG2 layer exists). Scene:
 * the Task 1 EXTBG scene (map word 0 -> tile 5 pixel 0x83, CGRAM 3 BLUE), TM = 0x03, $2133 = 0x40, CGWSEL = 0x00
 * (fixed colour) and CGADSUB = 0x02 (BG2 bit 1, add, no half).
 *   (0,4): BG2.1p wins with layer 1 index 3 = BLUE (0,0,31). CGADSUB bit 1 enables layer 1 and CGWSEL bit 1 is
 *     clear, so the operand is the fixed colour (5,3,2): R 0+5 = 5, G 0+3 = 3, B 31+2 = 33 -> 31; the result is
 *     5 + 3*32 + 31*1024 = 5 + 96 + 31744 = 0x7C65.
 *   (8,4): BG1 wins with layer 0 index 2 = GREEN. CGADSUB bit 1 does not enable layer 0 (that is bit 0), so the
 *     pixel is un-mathed.
 * Controls: CGADSUB = 0x01 (bit 0 only) leaves (0,4) BLUE because the winning layer is 1, not 0; CGADSUB = 0x00
 * also leaves BLUE. The restored CGADSUB = 0x02 re-reads (0,4) 0x7C65 after one extra unchanged frame. */
static void case_ppu_mode7_extbg_math(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = m7_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  m7_cfg c = m7_cfg_new();
  m7_extbg_scene(s);
  c.tm = 0x03u; /* BG1 + BG2 */
  m7_apply(s, &c);
  pw(s, 0x33u, 0x40u); /* EXTBG on */
  pw(s, 0x32u, 0x25u); /* fixed colour red 5 */
  pw(s, 0x32u, 0x43u); /* fixed colour green 3 */
  pw(s, 0x32u, 0x82u); /* fixed colour blue 2 */
  pw(s, 0x31u, 0x02u); /* CGADSUB: BG2 (bit 1) add, no half */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == 0x7C65u);  /* BLUE (0,0,31) + (5,3,2) = (5,3,31) */
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN); /* BG1 layer 0 is not enabled by CGADSUB bit 1 */
  pw(s, 0x31u, 0x01u); /* control: bit 0 enables BG1 only, so the winning BG2 layer is un-mathed */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  pw(s, 0x31u, 0x00u); /* control: no layer enabled */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_BLUE);
  pw(s, 0x31u, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == 0x7C65u);
  ppu_run_frames(s, 1u); /* same-pixel re-read after one extra unchanged frame */
  CHECK(ppu_pixel(s, 0u, 4u) == 0x7C65u);
  free(snes);
  free(image);
}

/* ---- MODE-11: Mode 7 BG mosaic and the OBJ non-effect ----
 * Scene: m7_machine's identity plane (BGMODE=$07, identity A/D, zero centre and scroll, M7SEL 0) with CGRAM 1 RED,
 * 2 GREEN, 3 BLUE and 4 YELLOW already seeded. Map words 0..1023 are rewritten to tile 5 (ppu_map_fill) and tile 5
 * is written as a Mode 7 character pattern with pixel(col,row) = 1 + (col&1) + 2*(row&1) through m7_char_put: (0,0)
 * RED, (1,0) GREEN, (0,1) BLUE, (1,1) YELLOW. The identity matrix and zero scroll make plane = screen, so the
 * un-mosaicked pixel at (x,y) is pattern(y&7, x&7).
 *
 * BG1 both axes: TM = 0x01, $2106 = 0x11 (size nibble 1 -> block 2, bit 0 -> BG1 both axes).
 *   (1,1) origin (0,0) -> pixel 1 RED; (1,0) origin (0,0) -> RED.
 *   Control $2106 = 0x00 -> (1,1) = YELLOW (pixel 4), (1,0) = GREEN (pixel 2).
 * EXTBG is enabled ($2133 = 0x40) before the BG2 probes; the BG2 branch is gated on that bit, so without it the
 * asserted BLUE/GREEN pixels would be the backdrop.
 * BG2 horizontal only: TM = 0x02, $2106 = 0x12 (bit 1 horizontal, bit 0 clear) -> (1,1) plane (0,1) pixel 3 BLUE,
 *   (1,0) plane (0,0) pixel 1 RED.
 * BG2 vertical only: $2106 = 0x11 (bit 0 vertical, bit 1 clear) -> (1,1) plane (1,0) pixel 2 GREEN, (1,0) GREEN.
 * BG2 no mosaic: $2106 = 0x00 -> (1,1) YELLOW, (1,0) GREEN.
 * OBJ non-effect: TM = 0x10, sprite 0 X 0, Y stored 0xFF (top 0), tile 0x40 with pixel(col,row) = 1 + (col&1),
 *   attr 0x32 (palette 1, priority 3); CGRAM 145 RED and 146 GREEN. At (1,1) sprite column 1 -> pixel 2 -> CGRAM
 *   146 GREEN with $2106 = 0x00 and still GREEN with $2106 = 0x11 (a mosaicked OBJ would sample column 0 -> pixel 1
 *   -> CGRAM 145 RED).
 * Pre-fix (no mosaic origins): the fetch is at (x,y) and ignores $2106, so (1,1) is YELLOW where RED is expected and
 * the BG2 horizontal control is YELLOW where BLUE is expected.
 */
static void case_ppu_mode7_mosaic(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = m7_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  m7_cfg c = m7_cfg_new();
  uint8_t pattern[64];
  uint8_t obj[64];
  uint32_t i;
  for (i = 0u; i < 64u; i++)
    pattern[i] = (uint8_t)(1u + ((i & 7u) & 1u) + 2u * (((i >> 3) & 7u) & 1u));
  for (i = 0u; i < 64u; i++) obj[i] = (uint8_t)(1u + (i & 1u));
  ppu_map_fill(s, 0x0000u, 0x0005u, 1024u); /* map rows 0..7 -> tile 5 */
  m7_char_put(s, 5u, pattern);              /* Mode 7 character pixels at the word snes_m7_char reads */
  c.tm = 0x01u;
  m7_apply(s, &c);
  pw(s, 0x06u, 0x11u); /* $2106: block 2, BG1 both axes */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 1u) == COL_RED);  /* origin (0,0) -> pixel 1 */
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);  /* origin (0,0) -> pixel 1 */
  pw(s, 0x06u, 0x00u); /* control: no block -> the actual pixels */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 1u) == COL_YELLOW); /* pixel (1,1) = 4 */
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);  /* pixel (1,0) = 2 */
  pw(s, 0x33u, 0x40u); /* EXTBG: the BG2 branch is gated on $2133 bit 6 */
  pw(s, 0x2Cu, 0x02u); /* TM: BG2 only */
  ppu_run_frames(s, 2u);
  pw(s, 0x06u, 0x12u); /* BG2 horizontal only */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 1u) == COL_BLUE); /* plane (0,1) pixel 3 */
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);  /* plane (0,0) pixel 1 */
  pw(s, 0x06u, 0x11u); /* BG2 vertical only (TM = 0x02 leaves BG1 off) */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 1u) == COL_GREEN); /* plane (1,0) pixel 2 */
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN); /* plane (1,0) pixel 2 */
  pw(s, 0x06u, 0x00u); /* control: no block -> the actual pixels */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 1u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  /* OBJ is not mosaicked: TM = 0x10, sprite column 1 -> CGRAM 146 GREEN under either $2106 value. */
  tile_put(s, 0x0000u, 0x40u, 4u, obj); /* OBJ tile 0x40 at byte 0: pixel(col,row) = 1 + (col&1) */
  cg_put(s, 145u, COL_RED);
  cg_put(s, 146u, COL_GREEN);
  pw(s, 0x02u, 0x00u); /* OAM byte address 0 */
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 0x00u); /* X 0 */
  pw(s, 0x04u, 0xFFu); /* Y stored 0xFF: top 0 */
  pw(s, 0x04u, 0x40u); /* tile */
  pw(s, 0x04u, 0x32u); /* attr: palette 1, priority 3 */
  pw(s, 0x2Cu, 0x10u); /* TM: OBJ only */
  pw(s, 0x06u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 1u) == COL_GREEN); /* sprite column 1 -> pixel 2 -> CGRAM 146 */
  pw(s, 0x06u, 0x11u); /* a mosaicked OBJ would sample column 0 -> CGRAM 145 RED */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 1u) == COL_GREEN);
  pw(s, 0x06u, 0x00u);
  ppu_run_frames(s, 1u); /* same-pixel re-read after one extra unchanged frame */
  CHECK(ppu_pixel(s, 1u, 1u) == COL_GREEN);
  free(snes);
  free(image);
}

/* ---- MODE-11: Mode 7 OBJ colour math via CGADSUB bit 4 (a pin, not a new code path) ----
 * Scene: m7_machine's identity plane, TM = 0x11 (BG1 + OBJ), OBJ tile 0x40 solid 4bpp pixel 3 at byte 0, sprite 0
 * X 16, Y stored 15 (top 16, covering y 16..23), tile 0x40, attr 0x12 (palette 1, priority 1), CGRAM 147 YELLOW.
 * Hand derivation at (20,20):
 *   BG1: map word (20>>3)*128 + (20>>3) = 258 -> low byte 3 -> tile 3; character pixel (cx 4, cy 4) is the
 *     diagonal -> 8+3 = 11 -> CGRAM 11 MAGENTA (rank 3).
 *   OBJ: dy = 20-16 = 4, column 4, tile 0x40 solid pixel 3 -> CGRAM 128+1*16+3 = 147 YELLOW; priority 1 rank 4
 *     beats BG1 rank 3 -> YELLOW.
 * CGADSUB = 0x10 (bit 4 OBJ), CGWSEL = 0x00 (fixed operand), fixed (5,3,2):
 *   (20,20) = YELLOW (31,31,0) + (5,3,2) = (36,34,2) clamped to (31,31,2) = 31 + 31*32 + 2*1024 = 0x0BFF.
 * Control CGADSUB = 0x00 -> COL_YELLOW (0x03FF). The restored state re-reads 0x0BFF after one extra unchanged
 * frame. This case passes before and after the phase: it pins the existing layer-4 colour-math path.
 */
static void case_ppu_mode7_obj_math(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = m7_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  m7_cfg c = m7_cfg_new();
  cg_put(s, 147u, COL_YELLOW);
  tile_solid(s, 0x0000u, 0x40u, 4u, 3u); /* OBJ tile 0x40 solid pixel 3 at bytes 0x800-0x81F */
  pw(s, 0x02u, 0x00u);
  pw(s, 0x03u, 0x00u);
  pw(s, 0x04u, 16u);   /* X 16 */
  pw(s, 0x04u, 15u);   /* Y stored 15: top 16 */
  pw(s, 0x04u, 0x40u); /* tile */
  pw(s, 0x04u, 0x12u); /* attr: palette 1, priority 1 */
  c.tm = 0x11u;        /* BG1 + OBJ on the main screen */
  m7_apply(s, &c);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_YELLOW); /* OBJ.1 rank 4 beats BG1 rank 3 */
  pw(s, 0x32u, 0x25u); /* fixed colour red 5 */
  pw(s, 0x32u, 0x43u); /* fixed colour green 3 */
  pw(s, 0x32u, 0x82u); /* fixed colour blue 2 */
  pw(s, 0x31u, 0x10u); /* CGADSUB: OBJ bit 4, add, no half */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == 0x0BFFu); /* (31,31,0) + (5,3,2) = (31,31,2) */
  pw(s, 0x31u, 0x00u); /* control: no layer enabled -> the un-mathed sprite colour */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == COL_YELLOW);
  pw(s, 0x31u, 0x10u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 20u, 20u) == 0x0BFFu);
  ppu_run_frames(s, 1u); /* same-pixel re-read after one extra unchanged frame */
  CHECK(ppu_pixel(s, 20u, 20u) == 0x0BFFu);
  free(snes);
  free(image);
}
