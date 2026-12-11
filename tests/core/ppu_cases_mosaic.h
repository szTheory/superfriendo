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
  uint32_t tsw;    /* $212F window mask for the sub screen */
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
  c.tsw = 0u;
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
static superfriendo_core_snes *mosaic_machine(uint32_t bgmode, uint32_t tm, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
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
static void mosaic_apply(superfriendo_core_sys *s, const mosaic_cfg *c) {
  pw(s, 0x2Cu, c->tm);
  pw(s, 0x2Eu, c->tmw);
  pw(s, 0x2Fu, c->tsw);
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
static void mosaic_map_cell(superfriendo_core_sys *s, uint32_t base, uint32_t col, uint32_t row, uint32_t entry) {
  vram_put(s, base + row * 32u + col, entry & 0xFFu, (entry >> 8) & 0xFFu);
}

/* Every entry of a 32x32 map screen set to one entry. */
static void mosaic_fill_map(superfriendo_core_sys *s, uint32_t base, uint32_t entry) {
  uint32_t col;
  uint32_t row;
  for (row = 0u; row < 32u; row++)
    for (col = 0u; col < 32u; col++) mosaic_map_cell(s, base, col, row, entry);
}

/* One map column set to one entry, every row. */
static void mosaic_map_column(superfriendo_core_sys *s, uint32_t base, uint32_t col, uint32_t entry) {
  uint32_t row;
  for (row = 0u; row < 32u; row++) mosaic_map_cell(s, base, col, row, entry);
}

/* ppu.mosaic-origin: the grid is anchored at screen (0,0), so a nonzero scroll moves the sampled pixel, not the
 * block boundary. BG1 map: column 0 and columns 2..31 tile 0 (CGRAM 1 = COL_RED), column 1 tile 1 (CGRAM 2 =
 * COL_YELLOW). HOFS = VOFS = 7, $2106 = 0x51 (nibble 5 -> size 6, bit 0 -> BG1).
 *   (5,5): origin = (5 - 5 % 6, 5 - 5 % 6) = (0,0); the fetch at (0,0) adds the scroll -> map (0,0) -> tile 0 -> COL_RED.
 *   (0,5): origin = (0,0); the fetch adds the scroll -> map (7,7) -> column 0 -> tile 0 -> COL_RED. A
 *          scroll-anchored origin (origin(x + hofs) = 6) fetches (6,0), whose scroll -> (13,7) is column 1 ->
 *          tile 1 -> COL_YELLOW, so this probe is the discriminator for the sys-mosaic-origin substitution.
 *   control $2106 = 0x00: the fetch at (5,5) adds the scroll -> (12,12) -> map column 1 -> tile 1 -> COL_YELLOW. */
static void case_ppu_mosaic_origin(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = mosaic_machine(0x01u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  mosaic_cfg c = mosaic_cfg_new(0x01u, 0x51u);
  tile_solid(s, 0x4000u, 0u, 4u, 1u);
  tile_solid(s, 0x4000u, 1u, 4u, 2u);
  mosaic_fill_map(s, 0u, 0x0000u);
  mosaic_map_column(s, 0u, 1u, 0x0001u);
  c.hofs = 7u;
  c.vofs = 7u;
  mosaic_apply(s, &c);
  CHECK(s->snes_ppu_mosaic == 0x51u);
  CHECK(MOSAIC_PIX(s, 0u, 5u) == COL_RED);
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
  superfriendo_core_snes *snes = mosaic_machine(0x01u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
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
  superfriendo_core_snes *snes = mosaic_machine(0x01u, 0x03u, &image);
  superfriendo_core_sys *s = &snes->state;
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

/* ppu.mosaic-priority: the priority comparison runs at the actual pixel using the tile-priority bit sampled at
 * the origin. BG1: column 0 entry tile 0 priority 0 (CGRAM 1), columns 1.. entry tile 1 priority 1 (CGRAM 4).
 * BG2: every entry tile 0 priority 1 (CGRAM 2).
 * $2106 = 0x41 -> size 5, BG1 only.
 *   (9,0): BG1 origin = 5 -> column 0 -> priority 0 -> rank 6; BG2 at the actual pixel has priority 1 -> rank 8 ->
 *   COL_YELLOW.
 * Control $2106 = 0x00: BG1 fetches (9,0) -> column 1 -> priority 1 -> rank 9 -> COL_GREEN. */
static void case_ppu_mosaic_priority(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = mosaic_machine(0x01u, 0x03u, &image);
  superfriendo_core_sys *s = &snes->state;
  mosaic_cfg c = mosaic_cfg_new(0x03u, 0x41u);
  tile_solid(s, 0x4000u, 0u, 4u, 1u);
  tile_solid(s, 0x4000u, 1u, 4u, 4u);
  mosaic_fill_map(s, 0u, 0x0000u);
  mosaic_map_column(s, 0u, 1u, 0x2001u);
  tile_solid(s, 0x6000u, 0u, 4u, 2u);
  mosaic_fill_map(s, 0x0400u, 0x2000u);
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 9u, 0u) == COL_YELLOW);
  c.mosaic = 0x00u;
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 9u, 0u) == COL_GREEN);
  free(snes);
  free(image);
}

/* ppu.mosaic-window: the window is evaluated at the actual pixel while the fetch is at the origin. BG1 is a full
 * map of tile 0 (CGRAM 1). W1 is enabled (w12 = 0x02) over [8,10], TMW = TSW = 0x01, $2106 = 0x51 (size 6, BG1).
 *   (9,0): inside W1 at the actual x -> backdrop; (5,0): outside -> BG1 COL_RED.
 * Control: W1 over [4,6] -> (9,0) COL_RED and (5,0) backdrop. A window evaluated at the origin would test x = 6
 * for (9,0) and x = 0 for (5,0), both outside their window, and fail both probes. The probes sit strictly inside
 * the window (no edge probe) and TSW mirrors TMW, so this case does not add kills to the window edge or
 * TMW/TSW mutant rows. */
static void case_ppu_mosaic_window(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = mosaic_machine(0x01u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  mosaic_cfg c = mosaic_cfg_new(0x01u, 0x51u);
  tile_solid(s, 0x4000u, 0u, 4u, 1u);
  mosaic_fill_map(s, 0u, 0x0000u);
  c.tmw = 0x01u;
  c.tsw = 0x01u;
  c.w12 = 0x02u;
  c.wh0 = 8u;
  c.wh1 = 10u;
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 9u, 0u) == MOSAIC_BD);
  CHECK(MOSAIC_PIX(s, 5u, 0u) == COL_RED);
  c.wh0 = 4u;
  c.wh1 = 6u;
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 9u, 0u) == COL_RED);
  CHECK(MOSAIC_PIX(s, 5u, 0u) == MOSAIC_BD);
  free(snes);
  free(image);
}

/* ppu.mosaic-obj: OBJ is never mosaicked. BG1 is a full map of tile 0 (CGRAM 1). One 8x8 sprite (OBSEL 0x03 so
 * the OBJ character base is byte $C000; OAM y = 0xFF so it covers screen line 0) sits at x 9..16 with OBJ priority
 * 3 and OBJ pixel 1 = CGRAM 129 (COL_YELLOW). TM = 0x11 (BG1 and OBJ), $2106 = 0x51 (size 6, BG1 only).
 *   (9,0): OBJ rank 10 beats BG1 rank 6 -> COL_YELLOW.
 * Control: the same sprite moved to x 5..12 -> (5,0) becomes COL_YELLOW while (9,0) stays COL_YELLOW. */
static void case_ppu_mosaic_obj(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes = mosaic_machine(0x01u, 0x11u, &image);
  superfriendo_core_sys *s = &snes->state;
  mosaic_cfg c = mosaic_cfg_new(0x11u, 0x51u);
  tile_solid(s, 0x4000u, 0u, 4u, 1u);
  mosaic_fill_map(s, 0u, 0x0000u);
  pw(s, 0x01u, 0x03u); /* OBSEL: OBJ characters at byte $C000, 8x8/16x16 */
  cg_put(s, 129u, COL_YELLOW);
  tile_solid(s, 0xC000u, 0u, 4u, 1u);
  oam_init(oam);
  oam_sprite(oam, 0u, 9u, 0xFFu, 0u, 0x30u, 0u); /* x 9..16, line 0, priority 3 */
  oam_load(s, oam);
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 9u, 0u) == COL_YELLOW);
  CHECK(MOSAIC_PIX(s, 5u, 0u) == COL_RED);
  oam_init(oam);
  oam_sprite(oam, 0u, 5u, 0xFFu, 0u, 0x30u, 0u); /* x 5..12 */
  oam_load(s, oam);
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 5u, 0u) == COL_YELLOW);
  CHECK(MOSAIC_PIX(s, 9u, 0u) == COL_YELLOW);
  free(snes);
  free(image);
}

/* ppu.mosaic-flip: a flipped 16x16 entry is sampled at the block origin. BGMODE 0x11 (BG1 16x16), BG1SC 0x00,
 * BG12NBA 0x02 (BG1 characters at byte $4000), HOFS = VOFS = 0, $2106 = 0x51 (size 6, BG1 only).
 * Map entry (0,0) = 0x4010: tile 0x10 with the whole-cell H flip. Tile 0x10 is solid CGRAM 3; tile 0x11 has
 * CGRAM 1 in column 7, CGRAM 2 in column 1 and CGRAM 4 elsewhere.
 *   (3,3): origin (0,0); xx = 0 -> qx = 0, cell_col = 0; H flip -> qx = 1, cell_col = 7; tile 0x10 + 1 = 0x11,
 *          row 0, column 7 -> COL_RED.
 *   (6,0): origin (6,0); cell_col = 6; H flip -> cell_col = 1, qx = 1; tile 0x11, column 1 -> COL_YELLOW.
 * Control: entry 0x0010 (no flip) -> (3,3) samples tile 0x10 column 0 -> COL_WHITE. Zero scroll keeps the origin
 * mutant unchanged; nibble 5 and BG1-only keep the size and enable mutants unchanged. */
static void case_ppu_mosaic_flip(void) {
  uint8_t px[64];
  uint8_t *image;
  uint32_t i;
  uint32_t row;
  superfriendo_core_snes *snes = mosaic_machine(0x11u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  mosaic_cfg c = mosaic_cfg_new(0x01u, 0x51u);
  pw(s, 0x0Bu, 0x02u); /* BG1 characters at byte $4000, BG2 at byte 0 */
  tile_solid(s, 0x4000u, 0x10u, 4u, 3u);
  for (i = 0u; i < 64u; i++) px[i] = 4u;
  for (row = 0u; row < 8u; row++) {
    px[row * 8u + 7u] = 1u;
    px[row * 8u + 1u] = 2u;
  }
  tile_put(s, 0x4000u, 0x11u, 4u, px);
  mosaic_fill_map(s, 0u, 0x0000u);
  mosaic_map_cell(s, 0u, 0u, 0u, 0x4010u);
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 3u, 3u) == COL_RED);
  CHECK(MOSAIC_PIX(s, 6u, 0u) == COL_YELLOW);
  mosaic_map_cell(s, 0u, 0u, 0u, 0x0010u);
  mosaic_apply(s, &c);
  CHECK(MOSAIC_PIX(s, 3u, 3u) == COL_WHITE);
  free(snes);
  free(image);
}

/* The full Mode 1 BG1-BG3 scene of ppu.mosaic-disabled-identity: BG1 alternates a row-gradient tile 0 (CGRAM
 * 1..8 across the row) with solid tile 1 (CGRAM 2); BG2 alternates solid tiles 0/1 (CGRAM 3/4); BG3 alternates
 * 2bpp solid tiles 5/6 (CGRAM 1/2). The variation inside an 8-pixel cell is what makes a size-6 block visible. */
static void mosaic_scene(superfriendo_core_sys *s) {
  uint8_t px[64];
  uint32_t i;
  uint32_t col;
  uint32_t row;
  for (i = 0u; i < 64u; i++) px[i] = (uint8_t)((i & 7u) + 1u);
  tile_put(s, 0x4000u, 0u, 4u, px);
  tile_solid(s, 0x4000u, 1u, 4u, 2u);
  tile_solid(s, 0x6000u, 0u, 4u, 3u);
  tile_solid(s, 0x6000u, 1u, 4u, 4u);
  tile_solid(s, 0x8000u, 5u, 2u, 1u);
  tile_solid(s, 0x8000u, 6u, 2u, 2u);
  for (row = 0u; row < 32u; row++) {
    for (col = 0u; col < 32u; col++) {
      mosaic_map_cell(s, 0u, col, row, ((col + row) & 1u) != 0u ? 0x0001u : 0x0000u);
      mosaic_map_cell(s, 0x0400u, col, row, (((col >> 1u) + row) & 1u) != 0u ? 0x0001u : 0x0000u);
      mosaic_map_cell(s, 0x0800u, col, row, ((col + (row >> 1u)) & 1u) != 0u ? 0x0006u : 0x0005u);
    }
  }
}

/* ppu.mosaic-disabled-identity: a disabled mosaic is byte-identical to a machine that never writes $2106. Both
 * machines get the same full Mode 1 BG1-BG3 scene and TM = 0x07. Machine A never writes $2106; machine B writes
 * 0x00, 0x0F, 0x70 and 0xF0 and must render the same full frame each time (nibble 0 is a 1x1 block; 0x70 and
 * 0xF0 enable no layer). Control 0x51 (size 6, BG1) changes the frame, so the comparison can fail. The
 * comparison is over the framebuffer, never the serialized state: the $2106 write log differs. */
static void case_ppu_mosaic_disabled_identity(void) {
  static const uint32_t identity_values[4] = {0x00u, 0x0Fu, 0x70u, 0xF0u};
  uint8_t *image_a;
  uint8_t *image_b;
  superfriendo_core_snes *a = mosaic_machine(0x01u, 0x07u, &image_a);
  superfriendo_core_snes *b = mosaic_machine(0x01u, 0x07u, &image_b);
  mosaic_cfg c = mosaic_cfg_new(0x07u, 0x00u);
  uint32_t i;
  mosaic_scene(&a->state);
  mosaic_scene(&b->state);
  pw(&a->state, 0x00u, 0x0Fu); /* A lifts forced blank itself; A never writes $2106 */
  ppu_run_frames(&a->state, 2u);
  for (i = 0u; i < 4u; i++) {
    c.mosaic = identity_values[i];
    mosaic_apply(&b->state, &c);
    ppu_run_frames(&a->state, 2u);
    CHECK(memcmp(a->state.snes_framebuffer, b->state.snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES) == 0);
  }
  c.mosaic = 0x51u;
  mosaic_apply(&b->state, &c);
  ppu_run_frames(&a->state, 2u);
  CHECK(memcmp(a->state.snes_framebuffer, b->state.snes_framebuffer, SUPERFRIENDO_SNES_FRAME_BYTES) != 0);
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}
