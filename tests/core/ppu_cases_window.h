/*
 * ppu_cases_window.h - mode-1 window diagnostics (plan 09-01; PPU-04), included by core_tests.c after
 * ppu_cases_hdma.h. Same rules as ppu_cases.h: direct register scripts, hand-derived expectations (the
 * arithmetic is in the comments, derived from the window rule table of the plan, never from a run), and a
 * control in every case that changes the input and asserts the changed pixel.
 *
 * Window rule table (model level):
 *   inside(k, x)  = left_k <= x <= right_k, edges inclusive; left > right is empty (never inside).
 *   nibble        = bit 0 W1 invert, bit 1 W1 enable, bit 2 W2 invert, bit 3 W2 enable.
 *   t_k           = inside_k XOR invert_k, for an enabled window.
 *   final area    = neither enabled: false; one enabled: its t_k (logic ignored);
 *                   both: logic 0 OR, 1 AND, 2 XOR, 3 XNOR.
 *   masked pixel  = layer bit set in TMW (main screen) and final area true.
 */

#define WIN_BD 0x4000u

typedef struct {
  uint32_t tm;
  uint32_t tmw;
  uint32_t tsw;
  uint32_t w12;
  uint32_t w34;
  uint32_t wobj;
  uint32_t wh[4];
  uint32_t wbglog;
  uint32_t wobjlog;
} win_cfg;

static win_cfg win_cfg_new(uint32_t tm, uint32_t tmw) {
  win_cfg c;
  uint32_t i;
  c.tm = tm;
  c.tmw = tmw;
  c.tsw = 0u;
  c.w12 = 0u;
  c.w34 = 0u;
  c.wobj = 0u;
  for (i = 0u; i < 4u; i++) c.wh[i] = 0u;
  c.wbglog = 0u;
  c.wobjlog = 0u;
  return c;
}

/* One machine with every layer present so each case only varies registers:
 * BG1: whole 32x32 map = tile 1, palette 0 (index 1 = COL_RED), characters at byte $4000.
 * BG2: whole map at word $0400 = tile 2 (index 2 = COL_YELLOW), characters at byte $6000.
 * BG3: whole map at word $0800 = tile 5 2bpp (index 3 = COL_WHITE), characters at byte $8000.
 * OBJ: characters at byte $4000 (tile 0, pixel 1 = CGRAM 129 = COL_RED); sprite 0 covers x 0..7 and sprite 1
 * covers x 12..19, both on lines 1..8. Backdrop CGRAM[0] = $4000. Forced blank is lifted at the end. */
static superfriendo_core_snes *window_machine(uint8_t **image) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t w;
  ppu_basic_regs(s, 0x01u, 0x00u);
  pw(s, 0x01u, 0x01u);
  pw(s, 0x07u, 0x00u);
  pw(s, 0x08u, 0x04u);
  pw(s, 0x09u, 0x08u);
  pw(s, 0x0Bu, 0x32u);
  pw(s, 0x0Cu, 0x04u);
  cg_put(s, 0u, WIN_BD);
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_YELLOW);
  cg_put(s, 3u, COL_WHITE);
  cg_put(s, 129u, COL_RED);
  tile_solid(s, 0x4000u, 0u, 4u, 1u);
  tile_solid(s, 0x4000u, 1u, 4u, 1u);
  tile_solid(s, 0x6000u, 2u, 4u, 2u);
  tile_solid(s, 0x8000u, 5u, 2u, 3u);
  for (w = 0u; w < 1024u; w++) {
    vram_put(s, w, 1u, 0u);
    vram_put(s, 0x0400u + w, 2u, 0u);
    vram_put(s, 0x0800u + w, 5u, 0u);
  }
  oam_init(oam);
  oam_sprite(oam, 0u, 0u, 0u, 0u, 0u, 0u);
  oam_sprite(oam, 1u, 12u, 0u, 0u, 0u, 0u);
  oam_load(s, oam);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

/* Program the screen and window registers from cfg and run two frame boundaries (a register write is
 * visible from the next line boundary, the existing model rule). */
static void window_apply(superfriendo_core_sys *s, const win_cfg *c) {
  pw(s, 0x2Cu, c->tm);
  pw(s, 0x2Eu, c->tmw);
  pw(s, 0x2Fu, c->tsw);
  pw(s, 0x23u, c->w12);
  pw(s, 0x24u, c->w34);
  pw(s, 0x25u, c->wobj);
  pw(s, 0x26u, c->wh[0]);
  pw(s, 0x27u, c->wh[1]);
  pw(s, 0x28u, c->wh[2]);
  pw(s, 0x29u, c->wh[3]);
  pw(s, 0x2Au, c->wbglog);
  pw(s, 0x2Bu, c->wobjlog);
  ppu_run_frames(s, 2u);
}

#define WIN_PIX(s, x) ppu_pixel((s), (x), 4u)

/* Single window, BG1: x = 10..20 are masked; TMW off and a one-column window are the controls. */
static void case_ppu_window_single(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  win_cfg c = win_cfg_new(0x01u, 0x01u);
  c.w12 = 0x02u; /* W1 enabled, not inverted */
  c.wh[0] = 10u;
  c.wh[1] = 20u;
  window_apply(s, &c);
  CHECK(s->snes_ppu_w12sel == 0x02u && s->snes_ppu_wh[0] == 10u && s->snes_ppu_wh[1] == 20u);
  /* inside = 10 <= x <= 20, so x = 10 and 20 are inside, 9 and 21 are outside. */
  CHECK(WIN_PIX(s, 9u) == COL_RED);
  CHECK(WIN_PIX(s, 10u) == WIN_BD);
  CHECK(WIN_PIX(s, 15u) == WIN_BD);
  CHECK(WIN_PIX(s, 20u) == WIN_BD);
  CHECK(WIN_PIX(s, 21u) == COL_RED);
  /* Control: the same window with TMW clear masks nothing. */
  c.tmw = 0x00u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 10u) == COL_RED && WIN_PIX(s, 15u) == COL_RED && WIN_PIX(s, 20u) == COL_RED);
  /* Control: a one-column window [15,15] masks only x = 15. */
  c.tmw = 0x01u;
  c.wh[0] = 15u;
  c.wh[1] = 15u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 14u) == COL_RED && WIN_PIX(s, 15u) == WIN_BD && WIN_PIX(s, 16u) == COL_RED);
  free(snes);
  free(image);
}

/* Invert: outside pixels are masked, inside pixels stay; clearing the invert bit flips every probe. */
static void case_ppu_window_invert(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  win_cfg c = win_cfg_new(0x01u, 0x01u);
  c.w12 = 0x03u; /* W1 enabled and inverted */
  c.wh[0] = 10u;
  c.wh[1] = 20u;
  window_apply(s, &c);
  /* t = inside XOR 1: x = 0, 9, 21, 255 are outside (t true, masked); x = 10 and 20 are inside (t false). */
  CHECK(WIN_PIX(s, 0u) == WIN_BD && WIN_PIX(s, 9u) == WIN_BD);
  CHECK(WIN_PIX(s, 10u) == COL_RED && WIN_PIX(s, 20u) == COL_RED);
  CHECK(WIN_PIX(s, 21u) == WIN_BD && WIN_PIX(s, 255u) == WIN_BD);
  /* Control: without the invert bit every one of those probes flips. */
  c.w12 = 0x02u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 0u) == COL_RED && WIN_PIX(s, 9u) == COL_RED);
  CHECK(WIN_PIX(s, 10u) == WIN_BD && WIN_PIX(s, 20u) == WIN_BD);
  CHECK(WIN_PIX(s, 21u) == COL_RED && WIN_PIX(s, 255u) == COL_RED);
  free(snes);
  free(image);
}

/* Empty window (left > right) masks nothing; inverted it masks everything; [0,255], [255,0] and [5,5]. */
static void case_ppu_window_empty(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  win_cfg c = win_cfg_new(0x01u, 0x01u);
  c.w12 = 0x02u;
  c.wh[0] = 20u;
  c.wh[1] = 10u; /* 20 > 10: empty */
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 0u) == COL_RED && WIN_PIX(s, 15u) == COL_RED);
  CHECK(WIN_PIX(s, 20u) == COL_RED && WIN_PIX(s, 255u) == COL_RED);
  /* Inverted empty window: inside is never true, so t is true everywhere. */
  c.w12 = 0x03u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 0u) == WIN_BD && WIN_PIX(s, 15u) == WIN_BD && WIN_PIX(s, 255u) == WIN_BD);
  /* [0,255] covers every column. */
  c.w12 = 0x02u;
  c.wh[0] = 0u;
  c.wh[1] = 255u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 0u) == WIN_BD && WIN_PIX(s, 255u) == WIN_BD);
  /* [255,0] is empty (255 > 0). */
  c.wh[0] = 255u;
  c.wh[1] = 0u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 0u) == COL_RED && WIN_PIX(s, 255u) == COL_RED);
  /* [5,5] is the single column 5. */
  c.wh[0] = 5u;
  c.wh[1] = 5u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 4u) == COL_RED && WIN_PIX(s, 5u) == WIN_BD && WIN_PIX(s, 6u) == COL_RED);
  free(snes);
  free(image);
}

/* Invert bits without an enable bit do nothing: the layer is unmasked. */
static void case_ppu_window_noenable(void) {
  static const uint32_t nibbles[3] = {0x01u, 0x04u, 0x05u};
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  win_cfg c = win_cfg_new(0x01u, 0x01u);
  uint32_t i;
  c.wh[0] = 10u; /* W1 [10,20] */
  c.wh[1] = 20u;
  c.wh[2] = 15u; /* W2 [15,30] */
  c.wh[3] = 30u;
  for (i = 0u; i < 3u; i++) {
    c.w12 = nibbles[i];
    window_apply(s, &c);
    /* x = 5 and 40 are outside both windows, x = 15 is inside both: all stay RED (no enable, final area false). */
    CHECK(WIN_PIX(s, 5u) == COL_RED);
    CHECK(WIN_PIX(s, 15u) == COL_RED);
    CHECK(WIN_PIX(s, 40u) == COL_RED);
  }
  /* Control: adding the W1 enable (invert + enable = 0x03) masks the outside of W1 and keeps x = 15. */
  c.w12 = 0x03u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 15u) == COL_RED && WIN_PIX(s, 9u) == WIN_BD);
  free(snes);
  free(image);
}

/* Two windows: W1 [10,20], W2 [15,30]; probes 12 (W1 only), 17 (both), 25 (W2 only), 40 (neither). */
static void case_ppu_window_logic(void) {
  /* Masked? per probe (12, 17, 25, 40) from a, b: OR 1,1,1,0; AND 0,1,0,0; XOR 1,0,1,0; XNOR 0,1,0,1. */
  static const uint32_t masked[4][4] = {{1u, 1u, 1u, 0u}, {0u, 1u, 0u, 0u}, {1u, 0u, 1u, 0u}, {0u, 1u, 0u, 1u}};
  static const uint32_t probe[4] = {12u, 17u, 25u, 40u};
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  win_cfg c = win_cfg_new(0x01u, 0x01u);
  uint32_t logic;
  uint32_t p;
  c.wh[0] = 10u;
  c.wh[1] = 20u;
  c.wh[2] = 15u;
  c.wh[3] = 30u;
  c.w12 = 0x0Au; /* both windows enabled, neither inverted */
  for (logic = 0u; logic < 4u; logic++) {
    c.wbglog = logic;
    window_apply(s, &c);
    CHECK(s->snes_ppu_wbglog == logic);
    for (p = 0u; p < 4u; p++) CHECK(WIN_PIX(s, probe[p]) == (masked[logic][p] != 0u ? WIN_BD : COL_RED));
  }
  /* W1 inverted with OR (0x0B): a' = not a. 12: a'=0,b=0 -> 0 RED. 17: a'=0,b=1 -> BD. 25: a'=1 -> BD. 40: a'=1 -> BD. */
  c.w12 = 0x0Bu;
  c.wbglog = 0u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 12u) == COL_RED && WIN_PIX(s, 17u) == WIN_BD && WIN_PIX(s, 25u) == WIN_BD && WIN_PIX(s, 40u) == WIN_BD);
  /* Only W2 enabled (0x08) with logic 1: the logic field is ignored, t = inside W2. */
  c.w12 = 0x08u;
  c.wbglog = 1u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 12u) == COL_RED && WIN_PIX(s, 17u) == WIN_BD && WIN_PIX(s, 25u) == WIN_BD && WIN_PIX(s, 40u) == COL_RED);
  /* Control: with both enabled, logic 0 (OR) and logic 1 (AND) differ at x = 12 and x = 25 (x = 17 agrees). */
  c.w12 = 0x0Au;
  c.wbglog = 0u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 12u) == WIN_BD && WIN_PIX(s, 25u) == WIN_BD);
  c.wbglog = 1u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 12u) == COL_RED && WIN_PIX(s, 25u) == COL_RED && WIN_PIX(s, 17u) == WIN_BD);
  free(snes);
  free(image);
}

/* Each layer reads only its own nibble: BG1, BG2 (W12SEL), BG3 (W34SEL) and OBJ (WOBJSEL). */
static void case_ppu_window_layers(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  win_cfg c;
  /* BG1: nibble 0x02 on the BG1 side masks inside [10,20]; x = 5 is outside. */
  c = win_cfg_new(0x01u, 0x01u);
  c.wh[0] = 10u;
  c.wh[1] = 20u;
  c.w12 = 0x02u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 5u) == COL_RED && WIN_PIX(s, 15u) == WIN_BD);
  c.w12 = 0x20u; /* control: the BG2 nibble does not mask BG1 */
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 15u) == COL_RED);
  /* BG2 (yellow): high nibble of W12SEL. */
  c = win_cfg_new(0x02u, 0x02u);
  c.wh[0] = 10u;
  c.wh[1] = 20u;
  c.w12 = 0x20u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 5u) == COL_YELLOW && WIN_PIX(s, 15u) == WIN_BD);
  c.w12 = 0x02u; /* control: the BG1 nibble does not mask BG2 */
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 15u) == COL_YELLOW);
  /* BG3 (white): low nibble of W34SEL. */
  c = win_cfg_new(0x04u, 0x04u);
  c.wh[0] = 10u;
  c.wh[1] = 20u;
  c.w34 = 0x02u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 5u) == COL_WHITE && WIN_PIX(s, 15u) == WIN_BD);
  c.w34 = 0x20u; /* control: the BG4 nibble does not mask BG3, and is stored only */
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 15u) == COL_WHITE && s->snes_ppu_w34sel == 0x20u);
  /* OBJ (red sprites at x 0..7 and 12..19): low nibble of WOBJSEL; x = 5 and 15 each sit on a sprite. */
  c = win_cfg_new(0x10u, 0x10u);
  c.wh[0] = 10u;
  c.wh[1] = 20u;
  c.wobj = 0x02u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 5u) == COL_RED && WIN_PIX(s, 15u) == WIN_BD);
  c.wobj = 0x20u; /* control: the colour-window nibble does not mask OBJ */
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 15u) == COL_RED);
  free(snes);
  free(image);
}

/* Edges of the visible range. */
static void case_ppu_window_edges(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  win_cfg c = win_cfg_new(0x01u, 0x01u);
  c.w12 = 0x02u;
  c.wh[0] = 0u;
  c.wh[1] = 5u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 0u) == WIN_BD && WIN_PIX(s, 5u) == WIN_BD && WIN_PIX(s, 6u) == COL_RED);
  c.w12 = 0x00u; /* control: not enabled */
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 0u) == COL_RED && WIN_PIX(s, 5u) == COL_RED);
  c.w12 = 0x02u;
  c.wh[0] = 250u;
  c.wh[1] = 255u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 249u) == COL_RED && WIN_PIX(s, 250u) == WIN_BD && WIN_PIX(s, 255u) == WIN_BD);
  c.w12 = 0x00u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 255u) == COL_RED);
  free(snes);
  free(image);
}

/* The main screen uses TMW only; the registers land in their fields; every 8-bit value is accepted. */
static void case_ppu_window_tm_tsw(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = window_machine(&image);
  superfriendo_core_sys *s = &snes->state;
  win_cfg c = win_cfg_new(0x01u, 0x00u);
  uint32_t v;
  c.tsw = 0x01u;
  c.w12 = 0x02u;
  c.wh[0] = 10u;
  c.wh[1] = 20u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 15u) == COL_RED); /* TSW alone does not mask the main screen */
  c.tmw = 0x01u;
  c.tsw = 0x00u;
  window_apply(s, &c);
  CHECK(WIN_PIX(s, 15u) == WIN_BD); /* TMW alone does */
  pw(s, 0x2Du, 0x15u);
  pw(s, 0x2Eu, 0x0Au);
  pw(s, 0x2Fu, 0x1Fu);
  CHECK(s->snes_ppu_ts == 0x15u && s->snes_ppu_tmw == 0x0Au && s->snes_ppu_tsw == 0x1Fu);
  /* Hostile writes: every 8-bit value through every window register, then a frame, without a fault. */
  for (v = 0u; v < 256u; v++) {
    uint32_t r;
    for (r = 0x23u; r <= 0x2Bu; r++) pw(s, r, v);
    pw(s, 0x2Du, v);
    pw(s, 0x2Eu, v);
    pw(s, 0x2Fu, v);
  }
  ppu_run_frames(s, 1u);
  CHECK(s->fault == SUPERFRIENDO_FAULT_NONE && s->snes_ppu_wh[3] == 0xFFu && s->snes_ppu_wobjlog == 0xFFu);
  free(snes);
  free(image);
}
