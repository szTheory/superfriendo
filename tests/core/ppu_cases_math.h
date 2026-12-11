/*
 * ppu_cases_math.h - mode-1 colour-math diagnostics (plan 09-02; PPU-04), included by core_tests.c after
 * ppu_cases_window.h. Same rules as the other PPU case files: direct register scripts, hand-derived expectations
 * (the arithmetic is in the comments, derived from the rule table of the plan, never from a run) and a control in
 * every case that changes the input and asserts the changed pixel.
 *
 * Rule table (model level; colours are 15-bit BGR = R + 32*G + 1024*B):
 *   fixed colour   $2132: bit 7 blue, 6 green, 5 red enable, bits 4-0 the value; power-on (0,0,0) is a model default.
 *   main pixel     highest layer of TM (windows by TMW) else backdrop CGRAM[0]. CGWSEL bits 7-6 clip it to black.
 *   enabled        CGADSUB bit of the source layer: BG1-3 bits 0-2, OBJ bit 4 for every OBJ pixel (there
 *                  is no colour-index threshold; the pre-fix `idx >= 192` gate was a model bug), backdrop
 *                  bit 5. Math needs enabled and not prevented (CGWSEL bits 5-4).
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
static superfriendo_core_snes *math_machine(uint8_t **image, uint32_t layers) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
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
    uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
    oam_init(oam);
    oam_load(s, oam);
  }
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

/* Program the screen and colour-math registers from cfg and run two frame boundaries (a register write is visible
 * from the next line boundary). COLDATA is written once per channel so a repeat call replaces the fixed colour. */
static void math_apply(superfriendo_core_sys *s, const math_cfg *c) {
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
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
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
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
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
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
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
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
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

/* Load up to two 8x8 sprites on lines 1..8 (OAM y = 0): (x0, tile0, attr0) and, when x1 is non-zero, (x1, tile1, attr1). */
static void math_sprites(superfriendo_core_sys *s, uint32_t x0, uint32_t tile0, uint32_t attr0, uint32_t x1, uint32_t tile1, uint32_t attr1) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  oam_init(oam);
  oam_sprite(oam, 0u, x0, 0u, tile0, attr0, 0u);
  if (x1 != 0u) oam_sprite(oam, 1u, x1, 0u, tile1, attr1, 0u);
  oam_load(s, oam);
}

/* MR-C1 and the two other half branches. All three use CGADSUB 0x41 (add + half). */
static void case_ppu_math_half_fixed(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x41u);
  /* (a) fixed operand, CGWSEL 0: half applies by MR-C1 (model choice, Fullsnes reading, not hardware-verified):
   * (15>>1, 23>>1, 7>>1) = (7,11,3) = 7 + 352 + 3072 = 0x0D67. */
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x0D67u);
  /* (b) CGWSEL 0x02 with no subscreen layer: the operand is the fixed colour and transparent, half is ignored:
   * M + f = 0x1EEF. */
  c.cgwsel = 0x02u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x1EEFu);
  /* (c) subscreen BG2 solid S = (4,6,8): ((10+4)>>1, (20+6)>>1, (5+8)>>1) = (7,13,6) = 7 + 416 + 6144 = 0x19A7. */
  c.ts = 0x02u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x19A7u);
  free(snes);
  free(image);
}

/* Brightness is applied after the math: INIDISP 7 scales the SUM. */
static void case_ppu_math_brightness(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x01u);
  c.inidisp = 0x07u;
  math_apply(s, &c);
  /* (15,23,7) scaled by floor(c*7/15): (105/15, 161/15, 49/15) = (7,10,3) = 7 + 320 + 3072 = 0x0D47. */
  CHECK(MATH_PIX(s, 40u) == 0x0D47u);
  /* Control: brightness first would give (4+5, 9+3, 2+2) = (9,12,4) = 9 + 384 + 4096 = 0x1189; the pixel is not that. */
  CHECK(MATH_PIX(s, 40u) != 0x1189u);
  /* Control: full brightness gives the unscaled sum. */
  c.inidisp = 0x0Fu;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x1EEFu);
  free(snes);
  free(image);
}

/* Layer enables: BG1 at x 4, BG2 at x 12, backdrop at x 20. */
static void case_ppu_math_layers(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 1u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x03u, 0x00u, 0x00u, 0x01u);
  math_apply(s, &c);
  /* BG1 only: M + f = 0x1EEF; BG2 stays N = 0x0954; backdrop stays BD = 0x1883. */
  CHECK(MATH_PIX(s, 4u) == 0x1EEFu && MATH_PIX(s, 12u) == MATH_N && MATH_PIX(s, 20u) == MATH_BD);
  /* BG2 only: N + f = (25,13,4) = 25 + 416 + 4096 = 0x11B9. */
  c.cgadsub = 0x02u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 4u) == MATH_M && MATH_PIX(s, 12u) == 0x11B9u && MATH_PIX(s, 20u) == MATH_BD);
  /* Backdrop only: BD + f = (8,7,8) = 8 + 224 + 8192 = 0x20E8. */
  c.cgadsub = 0x20u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 4u) == MATH_M && MATH_PIX(s, 12u) == MATH_N && MATH_PIX(s, 20u) == 0x20E8u);
  /* Control: no enable bit changes nothing. */
  c.cgadsub = 0x00u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 4u) == MATH_M && MATH_PIX(s, 12u) == MATH_N && MATH_PIX(s, 20u) == MATH_BD);
  free(snes);
  free(image);
}

/* BG3 uses CGADSUB bit 2; the window fixture supplies a solid BG3 pixel at x=18, y=4. */
static void case_ppu_math_bg3_enable(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x04u, 0x00u, 0x00u, 0x04u);
  cg_put(s, 3u, MATH_M);
  math_apply(s, &c);
  /* BG3 index 3 is MATH_M=(10,20,5); fixed (5,3,2) gives (15,23,7)=0x1EEF. */
  CHECK(MATH_PIX(s, 18u) == 0x1EEFu);
  c.cgadsub = 0x00u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 18u) == MATH_M); /* Control: clear only BG3's color-math enable. */
  free(snes);
  free(image);
}

/* OBJ colour math applies to every sprite palette 0-7: CGADSUB bit 4 is the OBJ enable with no
 * colour-index threshold (fullsnes gives the OBJ colour-math enable as the OBJ bit of CGADSUB).
 * The pre-fix `idx >= 192` gate disabled palettes 0-3; hardware behaviour is not tested. */
static void case_ppu_math_obj_palette(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x10u, 0x00u, 0x00u, 0x10u);
  cg_put(s, 143u, MATH_M);
  cg_put(s, 159u, MATH_S);
  cg_put(s, 175u, MATH_N);
  cg_put(s, 191u, MATH_O);
  cg_put(s, 207u, MATH_M);
  oam_init(oam);
  oam_sprite(oam, 0u, 8u, 0u, 3u, 0x00u, 0u);   /* palette 0, index 128 + 0*16 + 15 = 143 */
  oam_sprite(oam, 1u, 40u, 0u, 3u, 0x02u, 0u);  /* palette 1, index 159 */
  oam_sprite(oam, 2u, 72u, 0u, 3u, 0x04u, 0u);  /* palette 2, index 175 */
  oam_sprite(oam, 3u, 104u, 0u, 3u, 0x06u, 0u); /* palette 3, index 191 */
  oam_sprite(oam, 4u, 136u, 0u, 3u, 0x08u, 0u); /* palette 4, index 207 */
  oam_load(s, oam);
  math_apply(s, &c);
  /* Add the fixed colour f = (5,3,2). M=(10,20,5)+f=(15,23,7)=0x1EEF; S=(4,6,8)+f=(9,9,10)=0x2929;
   * N=(20,10,2)+f=(25,13,4)=0x11B9; O=(6,9,12)+f=(11,12,14)=0x398B; palette 4 M+f=0x1EEF. */
  CHECK(MATH_PIX(s, 10u) == 0x1EEFu);
  CHECK(MATH_PIX(s, 42u) == 0x2929u);
  CHECK(MATH_PIX(s, 74u) == 0x11B9u);
  CHECK(MATH_PIX(s, 106u) == 0x398Bu);
  CHECK(MATH_PIX(s, 138u) == 0x1EEFu); /* palette 4 already got math on the pre-fix tree */
  /* Control: CGADSUB 0 restores each CGRAM entry. */
  c.cgadsub = 0x00u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 10u) == MATH_M);
  CHECK(MATH_PIX(s, 42u) == MATH_S);
  CHECK(MATH_PIX(s, 74u) == MATH_N);
  CHECK(MATH_PIX(s, 106u) == MATH_O);
  CHECK(MATH_PIX(s, 138u) == MATH_M);
  free(snes);
  free(image);
}

/* Subscreen operand: BG1 main, BG2 sub. */
static void case_ppu_math_subscreen(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x02u, 0x02u, 0x01u);
  math_apply(s, &c);
  /* M + S = (14,26,13) = 14 + 832 + 13312 = 0x374E. */
  CHECK(MATH_PIX(s, 40u) == 0x374Eu);
  /* Control: the fixed-colour operand gives M + f = 0x1EEF. */
  c.cgwsel = 0x00u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x1EEFu);
  free(snes);
  free(image);
}

/* The subscreen backdrop is never the operand: with no TS layer the fixed colour is used, not CGRAM[0]. */
static void case_ppu_math_subscreen_backdrop(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x02u, 0x01u);
  math_apply(s, &c);
  /* The operand is f, not BD = (3,4,6): M + f = 0x1EEF (M + BD would be (13,24,11) = 0x2F0D). */
  CHECK(MATH_PIX(s, 40u) == 0x1EEFu);
  /* Control: with BG2 on the subscreen the operand changes to S: 0x374E. */
  c.ts = 0x02u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x374Eu);
  free(snes);
  free(image);
}

/* Colour window: W1 = [96,159]; x = 50 is outside, x = 100 inside. */
static void case_ppu_math_color_window(void) {
  static const uint32_t prevent_field[4] = {0x00u, 0x10u, 0x20u, 0x30u};
  static const uint32_t prevent_out50[4] = {0x1EEFu, MATH_M, 0x1EEFu, MATH_M};
  static const uint32_t prevent_in100[4] = {0x1EEFu, 0x1EEFu, MATH_M, MATH_M};
  static const uint32_t clip_field[4] = {0x00u, 0x40u, 0x80u, 0xC0u};
  /* clip: black + f = (5,3,2) = 5 + 96 + 2048 = 0x0865. */
  static const uint32_t clip_out50[4] = {0x1EEFu, 0x0865u, 0x1EEFu, 0x0865u};
  static const uint32_t clip_in100[4] = {0x1EEFu, 0x1EEFu, 0x0865u, 0x0865u};
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x01u);
  uint32_t k;
  c.w1l = 96u;
  c.w1r = 159u;
  c.wobjsel = 0x20u; /* colour window nibble 2: W1 enabled, not inverted */
  for (k = 0u; k < 4u; k++) {
    c.cgwsel = prevent_field[k];
    math_apply(s, &c);
    if (MATH_PIX(s, 50u) != prevent_out50[k] || MATH_PIX(s, 100u) != prevent_in100[k])
      case_failf("prevent field %u: x50 %04x (want %04x), x100 %04x (want %04x)", (unsigned)k, (unsigned)MATH_PIX(s, 50u),
                 (unsigned)prevent_out50[k], (unsigned)MATH_PIX(s, 100u), (unsigned)prevent_in100[k]);
  }
  for (k = 0u; k < 4u; k++) {
    c.cgwsel = clip_field[k];
    math_apply(s, &c);
    if (MATH_PIX(s, 50u) != clip_out50[k] || MATH_PIX(s, 100u) != clip_in100[k])
      case_failf("clip field %u: x50 %04x (want %04x), x100 %04x (want %04x)", (unsigned)k, (unsigned)MATH_PIX(s, 50u),
                 (unsigned)clip_out50[k], (unsigned)MATH_PIX(s, 100u), (unsigned)clip_in100[k]);
  }
  /* No colour window enabled: the area is empty, every pixel is outside. Prevent 01 (outside) -> plain everywhere. */
  c.wobjsel = 0x00u;
  c.cgwsel = 0x10u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 50u) == MATH_M && MATH_PIX(s, 100u) == MATH_M);
  /* Prevent 10 (inside) -> math everywhere (nothing is inside). */
  c.cgwsel = 0x20u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 50u) == 0x1EEFu && MATH_PIX(s, 100u) == 0x1EEFu);
  free(snes);
  free(image);
}

/* Clip to black ignores half (MR-C1 pins the other direction). */
static void case_ppu_math_clip_black(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0xC0u, 0x41u);
  math_apply(s, &c);
  /* Clip always: main is black, half ignored, add f: (5,3,2) = 0x0865 (a half would give (2,1,1) = 0x0422). */
  CHECK(MATH_PIX(s, 40u) == 0x0865u);
  /* Clip always and prevent always: black, no math = 0x0000. */
  c.cgwsel = 0xF0u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x0000u);
  /* Control: CGWSEL 0 with the same CGADSUB halves the fixed-operand sum: 0x0D67 (MR-C1, model choice). */
  c.cgwsel = 0x00u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 40u) == 0x0D67u);
  free(snes);
  free(image);
}

/* COLDATA channel selects. */
static void case_ppu_math_coldata(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x01u);
  pw(s, 0x32u, 0x27u); /* red enable, value 7 */
  pw(s, 0x32u, 0x49u); /* green enable, value 9 */
  pw(s, 0x32u, 0x8Bu); /* blue enable, value 11 */
  CHECK(s->snes_ppu_fixed[0] == 7u && s->snes_ppu_fixed[1] == 9u && s->snes_ppu_fixed[2] == 11u);
  /* Run the picture without math_apply's COLDATA writes: only the already-written fixed colour (7,9,11). */
  pw(s, 0x2Cu, c.tm);
  pw(s, 0x31u, c.cgadsub);
  ppu_run_frames(s, 2u);
  /* (10+7, 20+9, 5+11) = (17,29,16) = 17 + 928 + 16384 = 0x43B1. */
  CHECK(MATH_PIX(s, 40u) == 0x43B1u);
  pw(s, 0x32u, 0xE5u); /* all three enables, value 5 */
  CHECK(s->snes_ppu_fixed[0] == 5u && s->snes_ppu_fixed[1] == 5u && s->snes_ppu_fixed[2] == 5u);
  pw(s, 0x32u, 0x05u); /* no enable bit: nothing changes */
  CHECK(s->snes_ppu_fixed[0] == 5u && s->snes_ppu_fixed[1] == 5u && s->snes_ppu_fixed[2] == 5u);
  pw(s, 0x32u, 0x64u); /* green and red enable, value 4, blue keeps 5 */
  CHECK(s->snes_ppu_fixed[0] == 4u && s->snes_ppu_fixed[1] == 4u && s->snes_ppu_fixed[2] == 5u);
  pw(s, 0x32u, 0x83u); /* blue enable only, value 3 */
  CHECK(s->snes_ppu_fixed[0] == 4u && s->snes_ppu_fixed[1] == 4u && s->snes_ppu_fixed[2] == 3u);
  free(snes);
  free(image);
}

/* The subscreen honours TSW windows: a masked BG2 pixel makes the operand transparent, so half is ignored. */
static void case_ppu_math_window_subscreen(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x02u, 0x02u, 0x41u);
  c.w1l = 10u;
  c.w1r = 20u;
  c.w12 = 0x20u; /* BG2 nibble: W1 enabled */
  c.tsw = 0x02u;
  math_apply(s, &c);
  /* x = 5 is outside W1: operand S, half applies: ((10+4)>>1, (20+6)>>1, (5+8)>>1) = (7,13,6) = 0x19A7. */
  CHECK(MATH_PIX(s, 5u) == 0x19A7u);
  /* x = 15 is inside W1: BG2 masked, the operand is the transparent fixed colour, half ignored: M + f = 0x1EEF. */
  CHECK(MATH_PIX(s, 15u) == 0x1EEFu);
  /* Control: TSW clear leaves BG2 visible at x = 15, so the half applies: 0x19A7. */
  c.tsw = 0x00u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 15u) == 0x19A7u);
  free(snes);
  free(image);
}

/* OBJ on the subscreen (MR-C2): the OBJ line gate is TM or TS. */
static void case_ppu_math_obj_subscreen(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x10u, 0x02u, 0x01u);
  cg_put(s, 129u, MATH_O);
  math_sprites(s, 8u, 0u, 0x00u, 0u, 0u, 0u); /* palette 0 tile 0 pixel 1 = index 129, x 8..15 */
  math_apply(s, &c);
  /* x = 12: operand O = (6,9,12): M + O = (16,29,17) = 16 + 928 + 17408 = 0x47B0. */
  CHECK(MATH_PIX(s, 12u) == 0x47B0u);
  /* x = 40: no subscreen pixel, the operand is the transparent fixed colour: M + f = 0x1EEF. */
  CHECK(MATH_PIX(s, 40u) == 0x1EEFu);
  /* Control: TS 0 makes x = 12 use f as well. */
  c.ts = 0x00u;
  math_apply(s, &c);
  CHECK(MATH_PIX(s, 12u) == 0x1EEFu);
  free(snes);
  free(image);
}

/* HDMA to COLDATA: three bands of three lines raise the blue fixed colour from 0 to 2. */
static void math_hdma_bands_run(uint32_t enable, uint32_t *y_out) {
  static const uint32_t want[10] = {MATH_M, MATH_M, MATH_M, 0x1A8Au, 0x1A8Au, 0x1A8Au, 0x1E8Au, 0x1E8Au, 0x1E8Au, 0x1E8Au};
  uint8_t *image;
  superfriendo_core_snes *snes = math_machine(&image, 0u);
  superfriendo_core_sys *s = &snes->state;
  math_cfg c = math_cfg_new(0x01u, 0x00u, 0x00u, 0x01u);
  uint32_t y;
  uint32_t at = 0x1000u;
  c.fixed[0] = 0u; c.fixed[1] = 0u; c.fixed[2] = 0u;
  math_apply(s, &c);
  s->wram[at++] = 0x03u; s->wram[at++] = 0x80u; /* three lines, blue 0 */
  s->wram[at++] = 0x03u; s->wram[at++] = 0x81u; /* three lines, blue 1 */
  s->wram[at++] = 0x03u; s->wram[at++] = 0x82u; /* three lines, blue 2 */
  s->wram[at++] = 0x00u;
  hdma_regs(s, 0u, 0x00u, 0x32u, 0x1000u, 0x7Eu, 0x7Eu);
  if (enable != 0u) iow(s, 0x420Cu, 0x01u);
  ppu_run_frames(s, 3u);
  /* Enabled: y 0..2 blue 0: M = 0x168A; y 3..5 blue 1: (10,20,6) = 10 + 640 + 6144 = 0x1A8A; y 6..8 blue 2:
   * (10,20,7) = 10 + 640 + 7168 = 0x1E8A; y 9 after the table end the last value persists: 0x1E8A. */
  for (y = 0u; y < 10u; y++) {
    uint32_t w = enable != 0u ? want[y] : MATH_M;
    if (ppu_pixel(s, 40u, y) != w) case_failf("hdma band enable %u line %u expected %04x got %04x", (unsigned)enable, (unsigned)y, (unsigned)w, (unsigned)ppu_pixel(s, 40u, y));
  }
  *y_out = ppu_pixel(s, 40u, 6u);
  free(snes);
  free(image);
}

static void case_ppu_math_hdma_bands(void) {
  uint32_t on;
  uint32_t off;
  math_hdma_bands_run(1u, &on);
  /* Control: HDMA not enabled leaves every line at M (the fixed colour stays 0), so the bands differ from it. */
  math_hdma_bands_run(0u, &off);
  CHECK(on == 0x1E8Au && off == MATH_M);
}
