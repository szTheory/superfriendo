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
static xkq_core_snes *window_machine(uint8_t **image) {
  uint8_t oam[XKQ_SNES_OAM_BYTES];
  xkq_core_snes *snes = ppu_boot_stopped(image);
  xkq_core_sys *s = &snes->state;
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
static void window_apply(xkq_core_sys *s, const win_cfg *c) {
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
  xkq_core_snes *snes = window_machine(&image);
  xkq_core_sys *s = &snes->state;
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
