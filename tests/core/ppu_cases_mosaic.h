/*
 * ppu_cases_mosaic.h - mode-1 $2106 mosaic diagnostics (plan 22-02; BOOT-02), included by core_tests.c after
 * ppu_cases_m7.h and before snap_cases.h. Same rules as the other PPU case files: direct register scripts,
 * hand-derived expectations (the arithmetic is in the comments, derived from the model rules, never from a run)
 * and a changed-input control in every case.
 *
 * Model rules (D-03; a stated model rule where the sources do not pin it):
 *   $2106    bits 7-4 block size minus one (0 = 1x1 ... 15 = 16x16); bits 3-0 BG1-BG4 enable. Mode 1 uses
 *            bits 0-2 and bit 3 has no Mode 1 effect. The raw masked byte is stored.
 *   anchor   the block grid is screen-anchored at (0,0): origin = (x - x % size, y - y % size), after scroll.
 *   sampling the BG fetch (scroll, map wrap, tile, flip, palette and the tile-priority bit) is evaluated at the
 *            block origin; windows and the priority comparison are evaluated at the actual pixel using the
 *            sampled colour, palette and tile-priority bit. OBJ is never mosaicked.
 *   identity nibble 0 is a 1x1 block (not a disabled register) and a cleared enable bit leaves that layer
 *            unmosaicked; both are byte-identical to a machine that never writes $2106.
 *   fixed    mid-frame size changes, the hardware starting-scanline reset, finish-current-block and blanking-only
 *            writability are not modelled (not_tested).
 */

#define MOSAIC_BD 0x4000u

typedef struct {
  uint32_t tm;     /* $212C main-screen enable */
  uint32_t tmw;    /* $212E window mask for the main screen */
  uint32_t w12;    /* $2123 W1/W2 nibbles for BG1/BG2 */
  uint32_t wh0;    /* $2126 W1 left */
  uint32_t wh1;    /* $2127 W1 right */
  uint32_t hofs;   /* BG1 horizontal scroll, 10 bits */
  uint32_t vofs;   /* BG1 vertical scroll, 10 bits */
  uint32_t mosaic; /* $2106 raw byte */
} mosaic_cfg;

static mosaic_cfg mosaic_cfg_new(uint32_t tm, uint32_t mosaic) {
  mosaic_cfg c;
  c.tm = tm;
  c.tmw = 0u;
  c.w12 = 0u;
  c.wh0 = 0u;
  c.wh1 = 0u;
  c.hofs = 0u;
  c.vofs = 0u;
  c.mosaic = mosaic;
  return c;
}

/* One stopped machine with the mode-1 layer bases every mosaic case shares: BG1 map at word 0, BG2 at $0400,
 * BG3 at $0800; BG1 characters at byte $4000, BG2 at $6000, BG3 at $8000; CGRAM 0 backdrop and 1..8 distinct
 * colours. Forced blank stays on until mosaic_apply lifts it. */
static xkq_core_snes *mosaic_machine(uint32_t bgmode, uint32_t tm, uint8_t **image) {
  xkq_core_snes *snes = ppu_boot_stopped(image);
  xkq_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x07u, 0x00u); /* BG1 map at word 0 */
  pw(s, 0x08u, 0x04u); /* BG2 map at word $0400 */
  pw(s, 0x09u, 0x08u); /* BG3 map at word $0800 */
  pw(s, 0x0Bu, 0x32u); /* BG1 characters at byte $4000, BG2 at $6000 */
  pw(s, 0x0Cu, 0x04u); /* BG3 characters at byte $8000 */
  cg_put(s, 0u, MOSAIC_BD);
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_YELLOW);
  cg_put(s, 3u, COL_WHITE);
  cg_put(s, 4u, COL_GREEN);
  cg_put(s, 5u, COL_BLUE);
  cg_put(s, 6u, COL_MAGENTA);
  cg_put(s, 7u, COL_CYAN);
  cg_put(s, 8u, 0x0421u);
  return snes;
}

/* Program the main-screen enable, the W1 window, the BG1 scroll (write-twice latch: low byte then high byte),
 * the mosaic register, then lift forced blank and run two frame boundaries (a register write is visible from the
 * next line boundary, the existing model rule). */
static void mosaic_apply(xkq_core_sys *s, const mosaic_cfg *c) {
  pw(s, 0x2Cu, c->tm);
  pw(s, 0x2Eu, c->tmw);
  pw(s, 0x23u, c->w12);
  pw(s, 0x26u, c->wh0);
  pw(s, 0x27u, c->wh1);
  pw(s, 0x0Du, c->hofs & 0xFFu);
  pw(s, 0x0Du, (c->hofs >> 8) & 0xFFu);
  pw(s, 0x0Eu, c->vofs & 0xFFu);
  pw(s, 0x0Eu, (c->vofs >> 8) & 0xFFu);
  pw(s, 0x06u, c->mosaic);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
}

#define MOSAIC_PIX(s, x, y) ppu_pixel((s), (x), (y))

/* One 32x32 map entry: low byte tile, high byte palette/priority/flip. */
static void mosaic_map_cell(xkq_core_sys *s, uint32_t base, uint32_t col, uint32_t row, uint32_t entry) {
  vram_put(s, base + row * 32u + col, entry & 0xFFu, (entry >> 8) & 0xFFu);
}

/* Every entry of a 32x32 map screen set to one entry. */
static void mosaic_fill_map(xkq_core_sys *s, uint32_t base, uint32_t entry) {
  uint32_t col;
  uint32_t row;
  for (row = 0u; row < 32u; row++)
    for (col = 0u; col < 32u; col++) mosaic_map_cell(s, base, col, row, entry);
}

/* One map column set to one entry, every row. */
static void mosaic_map_column(xkq_core_sys *s, uint32_t base, uint32_t col, uint32_t entry) {
  uint32_t row;
  for (row = 0u; row < 32u; row++) mosaic_map_cell(s, base, col, row, entry);
}

/* ppu.mosaic-origin: the grid is anchored at screen (0,0), so a nonzero scroll moves the sampled pixel, not the
 * block boundary. BG1 map: column 0 tile 0 (CGRAM 1 = COL_RED), columns 1..31 tile 1 (CGRAM 2 = COL_YELLOW).
 * HOFS = VOFS = 7, $2106 = 0x51 (nibble 5 -> size 6, bit 0 -> BG1).
 *   (5,5): origin = (5 - 5 % 6, 5 - 5 % 6) = (0,0); the fetch at (0,0) adds the scroll -> map (0,0) -> tile 0 -> COL_RED.
 *   control $2106 = 0x00: the fetch at (5,5) adds the scroll -> (12,12) -> map column 1 -> tile 1 -> COL_YELLOW.
 * A scroll-anchored (wrong) origin would sample (7,7) -> column 0 -> COL_RED, so the control is the discriminator. */
static void case_ppu_mosaic_origin(void) {
  uint8_t *image;
  xkq_core_snes *snes = mosaic_machine(0x01u, 0x01u, &image);
  xkq_core_sys *s = &snes->state;
  mosaic_cfg c = mosaic_cfg_new(0x01u, 0x51u);
  tile_solid(s, 0x4000u, 0u, 4u, 1u);
  tile_solid(s, 0x4000u, 1u, 4u, 2u);
  mosaic_fill_map(s, 0u, 0x0000u);
  mosaic_map_column(s, 0u, 1u, 0x0001u);
  c.hofs = 7u;
  c.vofs = 7u;
  mosaic_apply(s, &c);
  CHECK(s->snes_ppu_mosaic == 0x51u);
  CHECK(MOSAIC_PIX(s, 5u, 5u) == COL_RED);
  c.mosaic = 0x00u;
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 5u, 5u) == COL_YELLOW);
  free(snes);
  free(image);
}

/* ppu.mosaic-size: a non-power-of-two block. BG1 map column 0 tile 0 (CGRAM 1), columns 1.. tile 1 (CGRAM 2).
 * $2106 = 0x91 -> nibble 9 -> size 10, bit 0 -> BG1.
 *   (8,0): origin = 8 - 8 % 10 = 0 -> tile 0 -> COL_RED.
 *   (10,0): origin = 10 - 10 % 10 = 10 -> map column 1 -> tile 1 -> COL_YELLOW.
 * Control $2106 = 0x11 -> size 2: (8,0) origin = 8 -> tile 1 -> COL_YELLOW. The size mutant (& 0x7) turns
 * nibble 9 into size 2 and fails the first assertion. */
static void case_ppu_mosaic_size(void) {
  uint8_t *image;
  xkq_core_snes *snes = mosaic_machine(0x01u, 0x01u, &image);
  xkq_core_sys *s = &snes->state;
  mosaic_cfg c = mosaic_cfg_new(0x01u, 0x91u);
  tile_solid(s, 0x4000u, 0u, 4u, 1u);
  tile_solid(s, 0x4000u, 1u, 4u, 2u);
  mosaic_fill_map(s, 0u, 0x0000u);
  mosaic_map_column(s, 0u, 1u, 0x0001u);
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 8u, 0u) == COL_RED);
  CHECK(MOSAIC_PIX(s, 10u, 0u) == COL_YELLOW);
  c.mosaic = 0x11u;
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 8u, 0u) == COL_YELLOW);
  free(snes);
  free(image);
}

/* ppu.mosaic-enable: asymmetric enable bits. BG1 is a full map of tile 0 (CGRAM 1, priority 0). BG2 map: column 0
 * tile 0 (CGRAM 2), columns 1.. tile 1 (CGRAM 3), every entry with the tile-priority bit (0x2000) so BG2 outranks
 * BG1 at equal priority (rank 8 against 6 in k_m1_rank[0]).
 * $2106 = 0x42 -> nibble 4 -> size 5; bit 1 -> BG2 only.
 *   (8,0): BG2 origin = 8 - 8 % 5 = 5 -> column 0 -> tile 0 -> COL_YELLOW (priority 1) beats BG1 COL_RED.
 * Control $2106 = 0x41 (BG1 only): BG2 fetches (8,0) -> column 1 -> tile 1 -> COL_WHITE. The enable mutant
 * (bit 0 for every layer) leaves BG2 unmosaicked and fails the first assertion. */
static void case_ppu_mosaic_enable(void) {
  uint8_t *image;
  xkq_core_snes *snes = mosaic_machine(0x01u, 0x03u, &image);
  xkq_core_sys *s = &snes->state;
  mosaic_cfg c = mosaic_cfg_new(0x03u, 0x42u);
  tile_solid(s, 0x4000u, 0u, 4u, 1u);
  mosaic_fill_map(s, 0u, 0x0000u);
  tile_solid(s, 0x6000u, 0u, 4u, 2u);
  tile_solid(s, 0x6000u, 1u, 4u, 3u);
  mosaic_fill_map(s, 0x0400u, 0x2000u);
  mosaic_map_column(s, 0x0400u, 1u, 0x2001u);
  mosaic_apply(s, &c);
  CHECK(s->snes_ppu_mosaic == 0x42u);
  CHECK(MOSAIC_PIX(s, 8u, 0u) == COL_YELLOW);
  c.mosaic = 0x41u;
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 8u, 0u) == COL_WHITE);
  free(snes);
  free(image);
}
