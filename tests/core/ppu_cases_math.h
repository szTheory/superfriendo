/*
 * ppu_cases_math.h - mode-1 colour-math diagnostics (plan 09-02; PPU-04), included by core_tests.c after
 * ppu_cases_window.h. Same rules as the other PPU case files: direct register scripts, hand-derived expectations
 * (the arithmetic is in the comments, derived from the rule table of the plan, never from a run) and a control in
 * every case that changes the input and asserts the changed pixel.
 *
 * Rule table (model level; colours are 15-bit BGR = R + 32*G + 1024*B):
 *   fixed colour   $2132: bit 7 blue, 6 green, 5 red enable, bits 4-0 the value; power-on (0,0,0) is a model default.
 *   main pixel     highest layer of TM (windows by TMW) else backdrop CGRAM[0]. CGWSEL bits 7-6 clip it to black.
 *   enabled        CGADSUB bit of the source layer: BG1-3 bits 0-2, OBJ bit 4 only for colour index >= 192,
 *                  backdrop bit 5. Math needs enabled and not prevented (CGWSEL bits 5-4).
 *   operand        CGWSEL bit 1 clear: fixed colour. Set: the subscreen pixel (TS, TSW); no pixel -> the fixed
 *                  colour and the operand counts as transparent.
 *   per channel    main -/+ operand, then half (arithmetic >> 1) only when CGADSUB bit 6 AND not clipped AND the
 *                  operand is not transparent, then clamp to 0..31. Brightness is applied last.
 *   MR-C1          half with a FIXED-colour operand applies. This is a MODEL CHOICE following the Fullsnes text; the
 *                  09-CONTEXT bullet says the opposite. It is not verified against hardware.
 */

#define MATH_M 0x168Au  /* (10,20,5) = 10 + 640 + 5120 */
#define MATH_S 0x20C4u  /* (4,6,8)   = 4 + 192 + 8192 */
#define MATH_N 0x0954u  /* (20,10,2) = 20 + 320 + 2048 */
#define MATH_BD 0x1883u /* (3,4,6)   = 3 + 128 + 6144 */
#define MATH_O 0x3126u  /* (6,9,12)  = 6 + 288 + 12288 */

typedef struct {
  uint32_t tm;
  uint32_t ts;
  uint32_t tsw;
  uint32_t cgwsel;
  uint32_t cgadsub;
  uint32_t inidisp;
  uint32_t w12;
  uint32_t wobjsel;
  uint32_t w1l;
  uint32_t w1r;
  uint32_t fixed[3]; /* red, green, blue written through COLDATA */
} math_cfg;

static math_cfg math_cfg_new(uint32_t tm, uint32_t ts, uint32_t cgwsel, uint32_t cgadsub) {
  math_cfg c;
  c.tm = tm;
  c.ts = ts;
  c.tsw = 0u;
  c.cgwsel = cgwsel;
  c.cgadsub = cgadsub;
  c.inidisp = 0x0Fu;
  c.w12 = 0u;
  c.wobjsel = 0u;
  c.w1l = 0u;
  c.w1r = 0u;
  c.fixed[0] = 5u;
  c.fixed[1] = 3u;
  c.fixed[2] = 2u;
  return c;
}

/* One mode-1 machine; layers = 0: BG1 and BG2 maps are solid everywhere, layers = 1: BG1 only in map column 0
 * (x 0..7) and BG2 only in map column 1 (x 8..15), the rest transparent.
 * BG1: tile 1 (index 1 = M), characters at byte $4000. BG2: tile 2 (index 2 = S, or N in the layers machine), at
 * $6000. OBJ characters at byte $8000: tile 0 pixel 1, tile 1 pixel 1, tile 3 pixel 15 (all 4bpp, solid).
 * CGRAM[0] = BD. The OAM is left parked; cases that need sprites load their own. */
static xkq_core_snes *math_machine(uint8_t **image, uint32_t layers) {
  xkq_core_snes *snes = ppu_boot_stopped(image);
  xkq_core_sys *s = &snes->state;
  uint32_t w;
  ppu_basic_regs(s, 0x01u, 0x00u);
  pw(s, 0x01u, 0x02u); /* OBSEL: 8x8/16x16 sizes, name base byte $8000 */
  pw(s, 0x07u, 0x00u);
  pw(s, 0x08u, 0x04u);
  pw(s, 0x0Bu, 0x32u);
  cg_put(s, 0u, MATH_BD);
  cg_put(s, 1u, MATH_M);
  cg_put(s, 2u, layers != 0u ? MATH_N : MATH_S);
  tile_solid(s, 0x4000u, 1u, 4u, 1u);
  tile_solid(s, 0x6000u, 2u, 4u, 2u);
  tile_solid(s, 0x8000u, 0u, 4u, 1u);
  tile_solid(s, 0x8000u, 1u, 4u, 1u);
  tile_solid(s, 0x8000u, 3u, 4u, 15u);
  for (w = 0u; w < 1024u; w++) {
    if (layers == 0u || w == 0u) vram_put(s, w, 1u, 0u);
    if (layers == 0u || w == 1u) vram_put(s, 0x0400u + w, 2u, 0u);
  }
  {
    uint8_t oam[XKQ_SNES_OAM_BYTES];
    oam_init(oam);
    oam_load(s, oam);
  }
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

/* Program the screen and colour-math registers from cfg and run two frame boundaries (a register write is visible
 * from the next line boundary). COLDATA is written once per channel so a repeat call replaces the fixed colour. */
static void math_apply(xkq_core_sys *s, const math_cfg *c) {
  pw(s, 0x2Cu, c->tm);
  pw(s, 0x2Du, c->ts);
  pw(s, 0x2Fu, c->tsw);
  pw(s, 0x23u, c->w12);
  pw(s, 0x25u, c->wobjsel);
  pw(s, 0x26u, c->w1l);
  pw(s, 0x27u, c->w1r);
  pw(s, 0x30u, c->cgwsel);
  pw(s, 0x31u, c->cgadsub);
  pw(s, 0x32u, 0x20u | c->fixed[0]);
  pw(s, 0x32u, 0x40u | c->fixed[1]);
  pw(s, 0x32u, 0x80u | c->fixed[2]);
  pw(s, 0x00u, c->inidisp);
  ppu_run_frames(s, 2u);
}

#define MATH_PIX(s, x) ppu_pixel((s), (x), 4u)

/* Add: M + f with f = (5,3,2) written as 0x25, 0x43, 0x82. */
static void case_ppu_math_add(void) {
  uint8_t *image;
  xkq_core_snes *snes = math_machine(&image, 0u);
  xkq_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x01u);
  math_apply(s, &c);
  CHECK(s->snes_ppu_fixed[0] == 5u && s->snes_ppu_fixed[1] == 3u && s->snes_ppu_fixed[2] == 2u);
  /* (10+5, 20+3, 5+2) = (15,23,7) = 15 + 736 + 7168 = 0x1EEF. */
  CHECK(MATH_PIX(s, 40u) == 0x1EEFu);
  /* Control: CGADSUB 0 leaves the plain BG1 colour. */
  c.cgadsub = 0x00u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == MATH_M);
  free(snes);
  free(image);
}

/* Subtract: M - f. */
static void case_ppu_math_sub(void) {
  uint8_t *image;
  xkq_core_snes *snes = math_machine(&image, 0u);
  xkq_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x81u);
  math_apply(s, &c);
  /* (10-5, 20-3, 5-2) = (5,17,3) = 5 + 544 + 3072 = 0x0E25. */
  CHECK(MATH_PIX(s, 40u) == 0x0E25u);
  /* Control: the add bit instead gives 0x1EEF. */
  c.cgadsub = 0x01u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x1EEFu);
  free(snes);
  free(image);
}

/* Half with a fixed-colour operand. MR-C1: this is the model choice following the Fullsnes text, NOT a hardware
 * measurement and not the 09-CONTEXT reading; a change of that rule must fail here. */
static void case_ppu_math_half(void) {
  uint8_t *image;
  xkq_core_snes *snes = math_machine(&image, 0u);
  xkq_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x41u);
  math_apply(s, &c);
  /* add + half (MR-C1, model choice): (15>>1, 23>>1, 7>>1) = (7,11,3) = 7 + 352 + 3072 = 0x0D67. */
  CHECK(MATH_PIX(s, 40u) == 0x0D67u);
  /* subtract + half (MR-C1, model choice): (5>>1, 17>>1, 3>>1) = (2,8,1) = 2 + 256 + 1024 = 0x0502. */
  c.cgadsub = 0xC1u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x0502u);
  /* Control: no half bit gives the unhalved 0x1EEF, so half changes the pixel. */
  c.cgadsub = 0x01u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x1EEFu);
  free(snes);
  free(image);
}

/* Per-channel clamp to 0..31 and half before clamp. */
static void case_ppu_math_clamp(void) {
  uint8_t *image;
  xkq_core_snes *snes = math_machine(&image, 0u);
  xkq_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x01u);
  c.fixed[0] = 31u; c.fixed[1] = 31u; c.fixed[2] = 31u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x7FFFu); /* every sum is above 31 */
  /* (10+22, 20+0, 5+30) = (32 clamps to 31, 20, 35 clamps to 31) = 31 + 640 + 31744 = 0x7E9F; red is exactly 32. */
  c.fixed[0] = 22u; c.fixed[1] = 0u; c.fixed[2] = 30u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x7E9Fu);
  /* subtract (10-11, 20-21, 5-6) = all negative, clamp to 0 = 0x0000. */
  c.cgadsub = 0x81u;
  c.fixed[0] = 11u; c.fixed[1] = 21u; c.fixed[2] = 6u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x0000u);
  /* subtract (10-9, 20-19, 5-4) = (1,1,1) = 1 + 32 + 1024 = 0x0421. */
  c.fixed[0] = 9u; c.fixed[1] = 19u; c.fixed[2] = 4u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x0421u);
  /* Half before clamp: BG1 white (31,31,31) + fixed (31,31,31), half: (62>>1) = 31 each = 0x7FFF; clamp first would
   * give 31 >> 1 = 15 each (0x3DEF). */
  cg_put(s, 1u, COL_WHITE);
  c.cgadsub = 0x41u;
  c.fixed[0] = 31u; c.fixed[1] = 31u; c.fixed[2] = 31u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x7FFFu);
  cg_put(s, 1u, MATH_M);
  /* Control: add with red 21 gives red 10+21 = 31 exactly, and red 22 gives 32 clamped to 31: the same pixel, so
   * the clamp is what makes them equal. Green and blue stay 20 and 5. (31,20,5) = 31 + 640 + 5120 = 0x169F. */
  c.cgadsub = 0x01u;
  c.fixed[0] = 21u; c.fixed[1] = 0u; c.fixed[2] = 0u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x169Fu);
  c.fixed[0] = 22u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x169Fu);
  free(snes);
  free(image);
}
