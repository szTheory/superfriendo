/*
 * ppu_cases_obj.h - OBJ/OAM, write-log and IRQ-raster diagnostics (plan 06-03; D6-01, D6-03), included by
 * core_tests.c after ppu_cases.h. Same rules: original in-test guests and register scripts, hand-derived
 * expectations, and a negative control in every case.
 */

static void oam_init(uint8_t *oam) {
  uint32_t i;
  for (i = 0u; i < SUPERFRIENDO_SNES_OAM_BYTES; i++) oam[i] = 0u;
  for (i = 0u; i < 128u; i++) oam[i * 4u + 1u] = 0xF0u; /* parked below the picture */
}

static void oam_sprite(uint8_t *oam, uint32_t i, uint32_t x9, uint32_t y, uint32_t tile, uint32_t attr, uint32_t large) {
  uint32_t shift = (i & 3u) * 2u;
  oam[i * 4u] = (uint8_t)x9;
  oam[i * 4u + 1u] = (uint8_t)y;
  oam[i * 4u + 2u] = (uint8_t)tile;
  oam[i * 4u + 3u] = (uint8_t)attr;
  oam[512u + (i >> 2)] = (uint8_t)((oam[512u + (i >> 2)] & ~(3u << shift)) | ((((x9 >> 8) & 1u) | (large << 1)) << shift));
}

static void oam_load(superfriendo_core_sys *s, const uint8_t *oam) {
  uint32_t i;
  pw(s, 0x02u, 0u);
  pw(s, 0x03u, 0u);
  for (i = 0u; i < SUPERFRIENDO_SNES_OAM_BYTES; i++) pw(s, 0x04u, oam[i]);
}

/* OBJ palette 0 colours for pixel values 1..6 and palette 1 pixel 1. */
static void obj_palette(superfriendo_core_sys *s) {
  cg_put(s, 0u, 0x4000u);
  cg_put(s, 129u, COL_RED);
  cg_put(s, 130u, COL_GREEN);
  cg_put(s, 131u, COL_BLUE);
  cg_put(s, 132u, COL_YELLOW);
  cg_put(s, 133u, COL_MAGENTA);
  cg_put(s, 134u, COL_CYAN);
  cg_put(s, 145u, 0x0010u);
}

static void obj_tiles(superfriendo_core_sys *s, uint32_t base) {
  tile_solid(s, base, 0u, 4u, 1u);
  tile_solid(s, base, 1u, 4u, 2u);
  tile_corner(s, base, 2u, 4u, 5u);
  tile_solid(s, base, 3u, 4u, 6u);
  tile_solid(s, base, 16u, 4u, 3u);
  tile_solid(s, base, 17u, 4u, 4u);
}

static superfriendo_core_snes *ppu_obj_machine(const uint8_t *oam, uint32_t obsel, uint32_t tm, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, 0x01u, tm);
  pw(s, 0x01u, obsel);
  obj_palette(s);
  obj_tiles(s, 0u);
  oam_load(s, oam);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

/* The ppu_obj_machine scene with the CGRAM entries and OBJ tiles replayed from a generated fixture group instead of
 * the in-test obj_palette/obj_tiles writes, so a wrong fixture byte changes a rendered probe rather than being
 * masked. Mode 1, OBSEL and TM as given. */
static superfriendo_core_snes *ppu_obj_fixture_machine(const uint8_t *oam, uint32_t obsel, uint32_t tm,
                                                       const char *group, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, 0x01u, tm);
  pw(s, 0x01u, obsel);
  ppu_fixture_apply(s, group);
  oam_load(s, oam);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  return snes;
}

/* The ppu-obj-priority scene (Phase 60): the generated CGRAM and tile bytes replayed, BGMODE/TM/BG1SC/BG12NBA as
 * given, OBSEL=$00 (8x8 small size, 16x16 large) and OAM loaded, left in forced blank so the case can write its own
 * map words before the first rendered field. */
static superfriendo_core_snes *ppu_obj_ranked_machine(const uint8_t *oam, uint32_t bgmode, uint32_t tm,
                                                      uint32_t bg1sc, uint32_t bg12nba, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x01u, 0x00u); /* OBSEL: size pair 0, name base 0 */
  pw(s, 0x07u, bg1sc);
  pw(s, 0x0Bu, bg12nba);
  ppu_fixture_apply(s, "ppu-obj-priority");
  oam_load(s, oam);
  return snes;
}

/* The ppu-obj-hires scene (Phase 60): the generated CGRAM and tile bytes replayed, BGMODE/TM/TS/BG1SC/BG2SC/
 * BG12NBA as given, OBSEL=$00 (8x8 small size, 16x16 large) and OAM loaded, left in forced blank so the case can
 * write its own map words before the first rendered field. */
static superfriendo_core_snes *ppu_obj_hires_machine(const uint8_t *oam, uint32_t bgmode, uint32_t tm, uint32_t ts,
                                                     uint32_t bg1sc, uint32_t bg2sc, uint32_t bg12nba,
                                                     uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x2Du, ts);
  pw(s, 0x01u, 0x00u); /* OBSEL: size pair 0, name base 0 */
  pw(s, 0x07u, bg1sc);
  pw(s, 0x08u, bg2sc);
  pw(s, 0x0Bu, bg12nba);
  ppu_fixture_apply(s, "ppu-obj-hires");
  oam_load(s, oam);
  return snes;
}

/* The ppu-obj-direct scene (Phase 60, plan 60-05): the generated CGRAM and tile bytes replayed, BGMODE/TM/BG1SC/
 * BG12NBA as given, OBSEL=$00 (8x8 small size, 16x16 large) and OAM loaded, left in forced blank so the case can
 * write its own map words and CGWSEL before the first rendered field. */
static superfriendo_core_snes *ppu_obj_direct_machine(const uint8_t *oam, uint32_t bgmode, uint32_t tm,
                                                      uint32_t bg1sc, uint32_t bg12nba, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x01u, 0x00u); /* OBSEL: size pair 0, name base 0 */
  pw(s, 0x07u, bg1sc);
  pw(s, 0x0Bu, bg12nba);
  ppu_fixture_apply(s, "ppu-obj-direct");
  oam_load(s, oam);
  return snes;
}

/* The first start of `line` after the current clock on the s0 beam grid (the grid repeats every field). */
static uint64_t obj_line_clock_after(const superfriendo_core_sys *s, uint32_t line) {
  uint64_t at = s0_line_event_clock(s, line);
  while (at <= s->clock) at += (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD;
  return at;
}

/* Run two full fields and then to the start of `line`: the first field boundary passes the line-0 flag clear, the
 * second publishes a whole field of the current scene, and the STAT flags then come from that field's previous
 * line, before the next line-0 clear. */
static void obj_run_past_clear(superfriendo_core_sys *s, uint32_t line) {
  ppu_run_frames(s, 2u);
  CHECK(superfriendo_core_sys_run(s, obj_line_clock_after(s, line)) == SUPERFRIENDO_RUN_TARGET);
}

/* OBJ/OAM: placement, y+1 offset, flips, large size tile layout, signed X, lower index wins. */
static void case_ppu_obj(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  oam_init(oam);
  oam_sprite(oam, 0u, 16u, 9u, 0u, 0u, 0u);      /* 8x8 red at x 16..23, lines 10..17 */
  oam_sprite(oam, 1u, 100u, 49u, 0u, 0u, 1u);    /* 16x16: tiles 0, 1, 16, 17 */
  oam_sprite(oam, 2u, 200u, 9u, 2u, 0u, 0u);     /* corner pixel */
  oam_sprite(oam, 3u, 216u, 9u, 2u, 0x40u, 0u);  /* h-flip */
  oam_sprite(oam, 4u, 232u, 9u, 2u, 0x80u, 0u);  /* v-flip */
  oam_sprite(oam, 5u, 0x1F8u, 129u, 0u, 0u, 1u); /* x = -8: right half visible */
  oam_sprite(oam, 6u, 40u, 89u, 3u, 0u, 0u);     /* cyan, index 6 */
  oam_sprite(oam, 7u, 44u, 89u, 0u, 0x02u, 0u);  /* palette 1 pixel 1, index 7 overlaps */
  snes = ppu_obj_machine(oam, 0x00u, 0x10u, &image);
  s = &snes->state;
  CHECK(ppu_pixel(s, 16u, 10u) == COL_RED && ppu_pixel(s, 23u, 17u) == COL_RED);
  CHECK(ppu_pixel(s, 15u, 10u) == 0x4000u && ppu_pixel(s, 24u, 10u) == 0x4000u);
  CHECK(ppu_pixel(s, 16u, 9u) == 0x4000u && ppu_pixel(s, 16u, 18u) == 0x4000u); /* y + 1 */
  CHECK(ppu_pixel(s, 100u, 50u) == COL_RED && ppu_pixel(s, 108u, 50u) == COL_GREEN);
  CHECK(ppu_pixel(s, 100u, 58u) == COL_BLUE && ppu_pixel(s, 115u, 65u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 116u, 65u) == 0x4000u && ppu_pixel(s, 115u, 66u) == 0x4000u);
  CHECK(ppu_pixel(s, 200u, 10u) == COL_MAGENTA && ppu_pixel(s, 207u, 10u) == 0x4000u);
  CHECK(ppu_pixel(s, 223u, 10u) == COL_MAGENTA && ppu_pixel(s, 216u, 10u) == 0x4000u);
  CHECK(ppu_pixel(s, 232u, 17u) == COL_MAGENTA && ppu_pixel(s, 232u, 10u) == 0x4000u);
  CHECK(ppu_pixel(s, 0u, 130u) == COL_GREEN && ppu_pixel(s, 7u, 130u) == COL_GREEN); /* tile 1 */
  CHECK(ppu_pixel(s, 0u, 138u) == COL_YELLOW && ppu_pixel(s, 8u, 130u) == 0x4000u);  /* tile 17 */
  CHECK(ppu_pixel(s, 44u, 90u) == COL_CYAN);   /* lower OAM index wins the overlap */
  CHECK(ppu_pixel(s, 48u, 90u) == 0x0010u);    /* only sprite 7 covers x 48 */
  CHECK(ppu_pixel(s, 40u, 90u) == COL_CYAN);
  free(snes);
  free(image);
  /* Negative control: the same OAM with OBJ disabled in TM draws none of it. */
  snes = ppu_obj_machine(oam, 0x00u, 0x00u, &image);
  CHECK(ppu_pixel(&snes->state, 16u, 10u) == 0x4000u && ppu_pixel(&snes->state, 100u, 50u) == 0x4000u);
  free(snes);
  free(image);
}

/* OAM priority rotation (OBJ-03): with $2103 bit 7 written 1 the evaluation start is (oam_prio_base + y) & 127,
 * where oam_prio_base = (oam_addr >> 2) & 0x7F is captured from the stored reload value at the $2103 write, and
 * the first evaluated sprite wins an overlap. The base is never re-read from the live address.
 *
 * Scene: Mode 1, OBSEL=$00 (8x8), TM=$10 (OBJ only), CGRAM[0] = 0x4000, and the palette and tile bytes replayed
 * from the ppu-obj-rotation fixture. Six 8x8 sprites at OAM Y=9 cover lines 10..17 (the y+1 offset): sprite 5
 * tile 1 GREEN at x 16, sprite 12 tile 0 RED at x 20, sprite 70 tile 16 BLUE at x 56, sprite 80 tile 17 YELLOW at
 * x 60, sprite 75 tile 3 CYAN at x 120 and sprite 76 tile 1 GREEN at x 124. Every other slot is parked (oam_init).
 * $2102 = 0x80 stores address 0x100; $2103 = 0x80 sets the enable bit and captures base = 0x100 >> 2 = 64, so line
 * 12 starts at (64 + 12) & 127 = 76 and each sprite's evaluation position is (index - 76) & 127:
 *   (5, 12) overlap at x 20..23: sprite 5 is at 57 and 12 at 64, so sprite 5 GREEN at (21,12).
 *   (70, 80) overlap at x 60..63: sprite 80 is at 4 and 70 at 122, so sprite 80 YELLOW at (61,12).
 *   (75, 76) overlap at x 124..127: sprite 76 is the wrap start (0) and 75 at 127, so sprite 76 GREEN at (125,12).
 * A real $420B OAM DMA then writes four bytes at address 0x100..0x103 (sprite 64, parked) and advances the live
 * address to 0x104, whose sprite index is 65: a live read would start line 12 at 77 and put sprite 75 (126) before
 * 76 (127), so (125,12) would be CYAN. The captured STAT base stays 64 and (125,12) stays sprite 76 GREEN.
 * Control: $2103 = 0x00 disables rotation, start = 0, so (61,12) becomes sprite 70 BLUE and (125,12) becomes
 * sprite 75 CYAN (75 before 76), while (21,12) stays sprite 5 GREEN.
 */
static void case_ppu_obj_rotation(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  oam_init(oam);
  oam_sprite(oam, 5u, 16u, 9u, 1u, 0u, 0u);   /* GREEN at x 16..23 */
  oam_sprite(oam, 12u, 20u, 9u, 0u, 0u, 0u);  /* RED at x 20..27 */
  oam_sprite(oam, 70u, 56u, 9u, 16u, 0u, 0u); /* BLUE at x 56..63 */
  oam_sprite(oam, 80u, 60u, 9u, 17u, 0u, 0u); /* YELLOW at x 60..67 */
  oam_sprite(oam, 75u, 120u, 9u, 3u, 0u, 0u); /* CYAN at x 120..127 */
  oam_sprite(oam, 76u, 124u, 9u, 1u, 0u, 0u); /* GREEN at x 124..131, clipped at 127 */
  snes = ppu_obj_fixture_machine(oam, 0x00u, 0x10u, "ppu-obj-rotation", &image);
  s = &snes->state;
  pw(s, 0x02u, 0x80u);
  pw(s, 0x03u, 0x80u);
  CHECK(((s->snes_ppu_stat >> 3) & 0x7Fu) == 64u && (s->snes_ppu_stat & 0x4u) != 0u); /* base 64, enable */
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 21u, 12u) == COL_GREEN);
  CHECK(ppu_pixel(s, 61u, 12u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 125u, 12u) == COL_GREEN);
  /* A real OAM DMA advances the live address to 0x104 without touching the six sprites or the captured base. */
  s->wram[0x0200u] = 0x00u;
  s->wram[0x0201u] = 0xF0u; /* sprite 64: X 0, Y 0xF0 parked below the picture */
  s->wram[0x0202u] = 0x00u;
  s->wram[0x0203u] = 0x00u;
  s0_dma_write_channel(s, 0u, 0x00u, 0x04u, 0x0200u, 0x7Eu, 4u);
  iow(s, 0x420Bu, 0x01u);
  ppu_run_frames(s, 1u);
  CHECK(s->snes_ppu_oam_addr == 0x104u);
  CHECK(((s->snes_ppu_stat >> 3) & 0x7Fu) == 64u);
  CHECK(ppu_pixel(s, 125u, 12u) == COL_GREEN); /* a live read (base 65) would give sprite 75 CYAN */
  /* Control: rotation off starts at sprite 0. */
  pw(s, 0x03u, 0x00u);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 21u, 12u) == COL_GREEN);
  CHECK(ppu_pixel(s, 61u, 12u) == COL_BLUE);
  CHECK(ppu_pixel(s, 125u, 12u) == COL_CYAN);
  free(snes);
  free(image);
}

/* OBSEL: the second name table (with its gap) and the 16/32 size pair with its tile numbering. */
static void case_ppu_obj_select(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  oam_init(oam);
  oam_sprite(oam, 0u, 16u, 9u, 0u, 0x00u, 0u); /* first name table: tile 0 pixel 1 */
  oam_sprite(oam, 1u, 48u, 9u, 0u, 0x01u, 0u); /* name bit set: second table */
  /* OBSEL $68: size pair 3 (16x16 / 32x32), gap 1, base 0: the second table starts at byte (1 + 1) << 13. */
  oam_sprite(oam, 2u, 64u, 149u, 0u, 0u, 1u);  /* 32x32, tiles n = ty * 16 + tx */
  oam_sprite(oam, 3u, 120u, 149u, 0u, 0u, 0u); /* 16x16 */
  ppu_basic_regs(s, 0x01u, 0x10u);
  pw(s, 0x01u, 0x68u);
  obj_palette(s);
  obj_tiles(s, 0u);
  tile_solid(s, 0u, 51u, 4u, 6u);              /* tx 3, ty 3 of the 32x32 sprite */
  tile_solid(s, 0x4000u, 0u, 4u, 2u);          /* the second name table, tile 0: pixel 2 */
  oam_load(s, oam);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 16u, 10u) == COL_RED);
  CHECK(ppu_pixel(s, 48u, 10u) == COL_GREEN);  /* second table */
  CHECK(ppu_pixel(s, 64u + 24u + 1u, 150u + 24u + 1u) == COL_CYAN); /* tile 51 */
  CHECK(ppu_pixel(s, 64u + 16u, 150u) == COL_MAGENTA);              /* tile 2: corner pixel */
  CHECK(ppu_pixel(s, 120u + 15u, 150u + 15u) == COL_YELLOW);        /* 16x16: tile 17 */
  CHECK(ppu_pixel(s, 120u + 16u, 150u) == 0x4000u);
  /* Negative control: the sprite without the name bit shows pixel 1, the one with it pixel 2. */
  CHECK(ppu_pixel(s, 16u, 10u) != ppu_pixel(s, 48u, 10u));
  free(snes);
  free(image);
}

/* OBJ multi-tile tile-name column carry (PPU-04, Phase 43): the name of a 16x16/32x32 sprite is
 * base + qx + qy*16 with an 8-bit tile byte that wraps modulo 0x100 inside the selected name table
 * (fullsnes: OBJ tiles are numbered per 16x16 cell, the tile-number increment carries through the
 * processing; a 16x16 cell uses N, N+1, N+0x10, N+0x11, a 32x32 cell uses N + row*16 + col).
 * The pre-fix `snes_obj_line` masked the column carry into the low nibble, so a base tile whose low
 * nibble is 0xF read the wrong quadrant. This case pins the documented model rule, not hardware.
 *
 * OBSEL 0x60: size pair 3 (16x16 at large=0, 32x32 at large=1), name base 0; TM=OBJ; CGRAM[0]=0x4000.
 * obj_palette gives palette 0 pixel 1..6 = RED, GREEN, BLUE, YELLOW, MAGENTA, CYAN.
 * Tiles at byte base 0 (tile n at n*32): 0x0F pixel 1, 0x10 pixel 2, 0x1F pixel 3, 0x20 pixel 4,
 * 0x12 pixel 5, 0x3F pixel 6, 0x42 pixel 1, 0x0E pixel 5, 0x1E pixel 6. No obj_tiles: its tile 0x00
 * and tile 0x02 would make the pre-fix wrong reads look written. */
static void case_ppu_obj_name_carry(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  oam_init(oam);
  oam_sprite(oam, 0u, 16u, 9u, 0x0Fu, 0x00u, 0u);  /* 16x16, lines 10..25, base 0x0F, no flip */
  oam_sprite(oam, 1u, 100u, 49u, 0x0Fu, 0x00u, 1u); /* 32x32, lines 50..81, base 0x0F, no flip */
  oam_sprite(oam, 2u, 160u, 9u, 0x0Eu, 0x00u, 0u);  /* 16x16 control, base 0x0E */
  ppu_basic_regs(s, 0x01u, 0x10u);                   /* mode 1, TM = OBJ */
  pw(s, 0x01u, 0x60u);                               /* OBSEL: size pair 3, name base 0 */
  obj_palette(s);
  tile_solid(s, 0u, 0x0Fu, 4u, 1u); /* RED */
  tile_solid(s, 0u, 0x10u, 4u, 2u); /* GREEN */
  tile_solid(s, 0u, 0x1Fu, 4u, 3u); /* BLUE */
  tile_solid(s, 0u, 0x20u, 4u, 4u); /* YELLOW */
  tile_solid(s, 0u, 0x12u, 4u, 5u); /* MAGENTA */
  tile_solid(s, 0u, 0x3Fu, 4u, 6u); /* CYAN */
  tile_solid(s, 0u, 0x42u, 4u, 1u); /* RED */
  tile_solid(s, 0u, 0x0Eu, 4u, 5u); /* MAGENTA */
  tile_solid(s, 0u, 0x1Eu, 4u, 6u); /* CYAN */
  oam_load(s, oam);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  /* 16x16 quadrants are base + qx + qy*16 = 0x0F, 0x10, 0x1F, 0x20. */
  CHECK(ppu_pixel(s, 16u, 10u) == COL_RED);     /* tile 0x0F pixel 1 */
  CHECK(ppu_pixel(s, 24u, 10u) == COL_GREEN);   /* tile 0x10 pixel 2: the column carry */
  CHECK(ppu_pixel(s, 16u, 18u) == COL_BLUE);    /* tile 0x1F pixel 3 */
  CHECK(ppu_pixel(s, 24u, 18u) == COL_YELLOW);  /* tile 0x20 pixel 4: carry reaches the high nibble */
  /* 32x32 quadrant is base + (row_in>>3)*16 + (cx>>3): 0x0F, 0x12, 0x3F, 0x42. */
  CHECK(ppu_pixel(s, 100u, 50u) == COL_RED);    /* tile 0x0F pixel 1 */
  CHECK(ppu_pixel(s, 124u, 50u) == COL_MAGENTA);/* tile 0x12 pixel 5: cx>>3 = 3 */
  CHECK(ppu_pixel(s, 100u, 74u) == COL_CYAN);   /* tile 0x3F pixel 6: row_in>>3 = 3 */
  CHECK(ppu_pixel(s, 124u, 74u) == COL_RED);    /* tile 0x42 pixel 1: carry past 0x3F */
  /* Base-0x0E control: its own quadrants 0x0E, 0x0F, 0x1E, 0x1F; it passes on the pre-fix tree too. */
  CHECK(ppu_pixel(s, 160u, 10u) == COL_MAGENTA);/* tile 0x0E pixel 5 */
  CHECK(ppu_pixel(s, 168u, 10u) == COL_RED);    /* tile 0x0F pixel 1 */
  CHECK(ppu_pixel(s, 160u, 18u) == COL_CYAN);   /* tile 0x1E pixel 6 */
  CHECK(ppu_pixel(s, 168u, 18u) == COL_BLUE);   /* tile 0x1F pixel 3 */
  /* Backdrop outside every sprite: the carry never bleeds outside the cell. */
  CHECK(ppu_pixel(s, 32u, 10u) == 0x4000u);
  /* Negative control: the base-0x0F and base-0x0E quadrants differ where the carry is exercised. */
  CHECK(ppu_pixel(s, 24u, 10u) != ppu_pixel(s, 168u, 10u));
  free(snes);
  free(image);
}

/* OBJ against BG1 in mode 1: OBJ priority 0 and 2 lose to BG1 (low and high), priority 3 wins. */
static void case_ppu_obj_priority(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t c;
  uint32_t r;
  oam_init(oam);
  oam_sprite(oam, 0u, 8u, 9u, 0u, 0x00u, 0u);   /* priority 0 over BG1 low: BG wins */
  oam_sprite(oam, 1u, 24u, 9u, 0u, 0x30u, 0u);  /* priority 3 over BG1 low: sprite wins */
  oam_sprite(oam, 2u, 72u, 9u, 0u, 0x20u, 0u);  /* priority 2 over BG1 high (rank 7 < 9): BG wins */
  oam_sprite(oam, 3u, 88u, 9u, 0u, 0x30u, 0u);  /* priority 3 over BG1 high (10 > 9): sprite wins */
  ppu_basic_regs(s, 0x01u, 0x11u);
  pw(s, 0x07u, 0x10u); /* BG1 map at word $1000, clear of the OBJ tiles at the start of VRAM */
  pw(s, 0x0Bu, 0x02u);
  obj_palette(s);
  cg_put(s, 1u, COL_GREEN);
  obj_tiles(s, 0u);
  tile_solid(s, 0x4000u, 1u, 4u, 1u);
  for (r = 0u; r < 4u; r++)
    for (c = 0u; c < 32u; c++) vram_put(s, 0x1000u + r * 32u + c, 1u, (c >= 8u && c < 16u) ? 0x20u : 0u);
  oam_load(s, oam);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 10u, 10u) == COL_GREEN);
  CHECK(ppu_pixel(s, 26u, 10u) == COL_RED);
  CHECK(ppu_pixel(s, 74u, 10u) == COL_GREEN);
  CHECK(ppu_pixel(s, 90u, 10u) == COL_RED);
  CHECK(ppu_pixel(s, 10u, 10u) != ppu_pixel(s, 26u, 10u)); /* the two priorities really differ */
  free(snes);
  free(image);
}

/* OBJ composition in Mode 2 (OBJ-01): the shared ranked loop ranks a sprite pixel by k_mode2345_rank, and the
 * documented order BG1.1 > OBJ.2 > BG2.1 > OBJ.1 > BG1.0 > OBJ.0 > BG2.0 decides each contested pixel.
 *
 * Scene: BGMODE=$02, TM=$11 (BG1 + OBJ), BG1SC=$04 (BG1 map at word $0400), BG12NBA=$02 (BG1 characters at byte
 * $4000), OBSEL=$00, CGWSEL bit 0 clear. CGRAM and tiles are replayed from the ppu-obj-priority fixture; the case
 * writes the BG1 map words. BG1 word $0400 = 0x0410 (tile 0x10, palette 1, priority 0 -> CGRAM 17 GREEN, rank 6),
 * $0401 = 0x2410 and $0402 = 0x2410 (priority 1 -> rank 10). Three 8x8 sprites at OAM Y=3 cover lines 4..11:
 * x 0 priority 1 (rank 7) tile 0 -> CGRAM 129 RED, x 8 priority 2 (rank 9) tile 3 -> CGRAM 134 CYAN, x 16
 * priority 3 (rank 12) tile 16 -> CGRAM 131 BLUE.
 *
 * Hand derivation (k_mode2345_rank OBJ 5/7/9/12, BG1 low 6, BG1 high 10):
 *   (4,4): OBJ.1 rank 7 > BG1 low 6 -> RED. This is the one contested priority where k_mode2345_rank and k_m0_rank
 *     differ (k_m0_rank[1] is 6, a tie that loses because the loop needs rank > best_rank), so it is the pixel that
 *     sys-obj-mode2345-rank changes to GREEN.
 *   (12,4): OBJ.2 rank 9 < BG1 high 10 -> BG1 CGRAM 17 GREEN.
 *   (20,4): OBJ.3 rank 12 > BG1 high 10 -> BLUE.
 *   (28,4): no sprite covers column 28 -> backdrop 0x4000.
 * Controls: the first sprite's priority becomes 0 (rank 5 < 6) -> (4,4) GREEN; the second sprite's priority
 * becomes 3 (rank 12 > 10) -> (12,4) CYAN. Both edit the machine's OAM directly (a local array edit after oam_load
 * would not reach the scan).
 */
static void case_ppu_obj_mode2(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  oam_init(oam);
  oam_sprite(oam, 0u, 0u, 3u, 0u, 0x10u, 0u);   /* priority 1: rank 7, RED */
  oam_sprite(oam, 1u, 8u, 3u, 3u, 0x20u, 0u);   /* priority 2: rank 9, CYAN */
  oam_sprite(oam, 2u, 16u, 3u, 16u, 0x30u, 0u); /* priority 3: rank 12, BLUE */
  snes = ppu_obj_ranked_machine(oam, 0x02u, 0x11u, 0x04u, 0x02u, &image);
  s = &snes->state;
  vram_put(s, 0x0400u, 0x10u, 0x04u); /* tile 0x10, palette 1, priority 0 */
  vram_put(s, 0x0401u, 0x10u, 0x24u); /* tile 0x10, palette 1, priority 1 */
  vram_put(s, 0x0402u, 0x10u, 0x24u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 28u, 4u) == 0x4000u);
  /* Control 1: the first sprite drops to priority 0 (rank 5 < BG1 low 6), so BG1 wins its column. */
  s->snes_oam[0u * 4u + 3u] = 0x00u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_BLUE);
  /* Control 2: the second sprite rises to priority 3 (rank 12 > BG1 high 10), so its CYAN wins. */
  s->snes_oam[1u * 4u + 3u] = 0x30u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_CYAN);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* OBJ composition in Mode 0 (OBJ-01): the shared ranked loop ranks a sprite pixel by k_m0_rank, whose twelve rows
 * give the documented OBJ3 > BG1H > BG2H > OBJ2 > BG1L > BG2L > OBJ1 > BG3H > BG4H > OBJ0 > BG3L > BG4L order.
 *
 * Scene: BGMODE=$00, TM=$11 (BG1 + OBJ), BG1SC=$04 (BG1 map at word $0400), BG12NBA=$02 (BG1 2bpp characters at
 * byte $4000), OBSEL=$00. CGRAM and tiles are replayed from the ppu-obj-priority fixture. Mode 0 BG1 is 2bpp, so
 * tile 0x10 reads the fixture's 2bpp tile at byte $4100 (not the 4bpp tile at $4200) and the CGRAM index is
 * palette * 4 + pixel. BG1 word $0400 = 0x1010 (tile 0x10, palette 4, priority 0 -> rank 8, pixel 1 -> CGRAM 17
 * GREEN), $0401 = 0x3010 and $0402 = 0x3010 (priority 1 -> rank 11). Three 8x8 sprites at OAM Y=3 cover lines
 * 4..11: x 0 priority 2 (rank 9) tile 0 -> CGRAM 129 RED, x 8 priority 2 (rank 9) tile 0 -> CGRAM 129 RED,
 * x 16 priority 3 (rank 12) tile 16 -> CGRAM 131 BLUE.
 *
 * Hand derivation (k_m0_rank OBJ 3/6/9/12, BG1 low 8, BG1 high 11):
 *   (4,4): OBJ.2 rank 9 > BG1 low 8 -> RED.
 *   (12,4): OBJ.2 rank 9 < BG1 high 11 -> BG1 CGRAM 17 GREEN.
 *   (20,4): OBJ.3 rank 12 > BG1 high 11 -> BLUE.
 *   (28,4): no sprite covers column 28 -> backdrop 0x4000.
 * Controls: the first sprite's priority becomes 0 (rank 3 < 8) -> (4,4) GREEN; the second sprite's priority
 * becomes 3 (rank 12 > 11) -> (12,4) its own RED (tile 0). Both edit the machine's OAM directly.
 */
static void case_ppu_obj_mode0(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  oam_init(oam);
  oam_sprite(oam, 0u, 0u, 3u, 0u, 0x20u, 0u);   /* priority 2: rank 9, RED */
  oam_sprite(oam, 1u, 8u, 3u, 0u, 0x20u, 0u);   /* priority 2: rank 9, RED */
  oam_sprite(oam, 2u, 16u, 3u, 16u, 0x30u, 0u); /* priority 3: rank 12, BLUE */
  snes = ppu_obj_ranked_machine(oam, 0x00u, 0x11u, 0x04u, 0x02u, &image);
  s = &snes->state;
  vram_put(s, 0x0400u, 0x10u, 0x10u); /* tile 0x10, palette 4, priority 0 */
  vram_put(s, 0x0401u, 0x10u, 0x30u); /* tile 0x10, palette 4, priority 1 */
  vram_put(s, 0x0402u, 0x10u, 0x30u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 28u, 4u) == 0x4000u);
  /* Control 1: the first sprite drops to priority 0 (rank 3 < BG1 low 8), so BG1 wins its column. */
  s->snes_oam[0u * 4u + 3u] = 0x00u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_BLUE);
  /* Control 2: the second sprite rises to priority 3 (rank 12 > BG1 high 11), so its RED wins. */
  s->snes_oam[1u * 4u + 3u] = 0x30u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* OBJ composition in Mode 3 (OBJ-01): BG1 is 8bpp (the pixel is the CGRAM index) and the shared ranked loop ranks
 * a sprite pixel by k_mode2345_rank on the documented order BG1.1 > OBJ.2 > BG2.1 > OBJ.1 > BG1.0 > OBJ.0 > BG2.0.
 *
 * Scene: BGMODE=$03, TM=$11 (BG1 + OBJ), BG1SC=$04 (BG1 map at word $0400), BG12NBA=$03 (BG1 8bpp characters at
 * byte $6000), OBSEL=$00, CGWSEL bit 0 clear (no direct colour). The fixture's 8bpp tile 0x10 is a solid index 0x11
 * (CGRAM 17 GREEN) fetched at byte $6400. BG1 word $0400 = 0x0010 (tile 0x10, priority 0 -> rank 6), $0401 = 0x2010
 * and $0402 = 0x2010 (priority 1 -> rank 10). Three 8x8 sprites at OAM Y=3 cover lines 4..11: x 0 priority 2
 * (rank 9) tile 0 -> CGRAM 129 RED, x 8 priority 2 (rank 9) tile 3 -> CGRAM 134 CYAN, x 16 priority 3 (rank 12)
 * tile 16 -> CGRAM 131 BLUE.
 *
 * Hand derivation (k_mode2345_rank OBJ 5/7/9/12, BG1 low 6, BG1 high 10):
 *   (4,4): OBJ.2 rank 9 > BG1 low 6 -> RED.
 *   (12,4): OBJ.2 rank 9 < BG1 high 10 -> BG1 CGRAM 17 GREEN.
 *   (20,4): OBJ.3 rank 12 > BG1 high 10 -> BLUE.
 *   (28,4): no sprite covers column 28 -> backdrop 0x4000.
 * CGWSEL bit 0 clear means the OBJ win stays the sprite's CGRAM colour rather than a direct-colour conversion; the
 * direct-colour gate itself (Mode 3/4 BG1 with bit 0 set) is plan 60-05's ppu.obj-direct.
 * Controls: the first sprite's priority becomes 0 (rank 5 < 6) -> (4,4) GREEN; the second sprite's priority
 * becomes 3 (rank 12 > 10) -> (12,4) CYAN. Both edit the machine's OAM directly.
 */
static void case_ppu_obj_mode3(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  oam_init(oam);
  oam_sprite(oam, 0u, 0u, 3u, 0u, 0x20u, 0u);   /* priority 2: rank 9, RED */
  oam_sprite(oam, 1u, 8u, 3u, 3u, 0x20u, 0u);   /* priority 2: rank 9, CYAN */
  oam_sprite(oam, 2u, 16u, 3u, 16u, 0x30u, 0u); /* priority 3: rank 12, BLUE */
  snes = ppu_obj_ranked_machine(oam, 0x03u, 0x11u, 0x04u, 0x03u, &image);
  s = &snes->state;
  pw(s, 0x30u, 0x00u); /* CGWSEL bit 0 clear: no direct colour */
  vram_put(s, 0x0400u, 0x10u, 0x00u); /* tile 0x10, priority 0 */
  vram_put(s, 0x0401u, 0x10u, 0x20u); /* tile 0x10, priority 1 */
  vram_put(s, 0x0402u, 0x10u, 0x20u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 28u, 4u) == 0x4000u);
  /* Control 1: the first sprite drops to priority 0 (rank 5 < BG1 low 6), so BG1 wins its column. */
  s->snes_oam[0u * 4u + 3u] = 0x00u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_BLUE);
  /* Control 2: the second sprite rises to priority 3 (rank 12 > BG1 high 10), so its CYAN wins. */
  s->snes_oam[1u * 4u + 3u] = 0x30u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_CYAN);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* OBJ composition in Mode 4 (OBJ-01): the same documented order over BG1 8bpp as Mode 3. BGMODE=$04 keeps BG2 as
 * the 2bpp layer but TM=$11 leaves its enable bit clear, so only BG1 and OBJ compete. BG1SC=$04, BG12NBA=$03 (BG1
 * 8bpp at byte $6000), the same map words (0x0010 / 0x2010 / 0x2010), sprites and derivations as the Mode 3 case;
 * the same two changed-priority controls flip their own pixel.
 */
static void case_ppu_obj_mode4(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  oam_init(oam);
  oam_sprite(oam, 0u, 0u, 3u, 0u, 0x20u, 0u);   /* priority 2: rank 9, RED */
  oam_sprite(oam, 1u, 8u, 3u, 3u, 0x20u, 0u);   /* priority 2: rank 9, CYAN */
  oam_sprite(oam, 2u, 16u, 3u, 16u, 0x30u, 0u); /* priority 3: rank 12, BLUE */
  snes = ppu_obj_ranked_machine(oam, 0x04u, 0x11u, 0x04u, 0x03u, &image);
  s = &snes->state;
  vram_put(s, 0x0400u, 0x10u, 0x00u); /* tile 0x10, priority 0 */
  vram_put(s, 0x0401u, 0x10u, 0x20u); /* tile 0x10, priority 1 */
  vram_put(s, 0x0402u, 0x10u, 0x20u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 28u, 4u) == 0x4000u);
  /* Control 1: the first sprite drops to priority 0 (rank 5 < BG1 low 6), so BG1 wins its column. */
  s->snes_oam[0u * 4u + 3u] = 0x00u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_BLUE);
  /* Control 2: the second sprite rises to priority 3 (rank 12 > BG1 high 10), so its CYAN wins. */
  s->snes_oam[1u * 4u + 3u] = 0x30u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_CYAN);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* OBJ composition in Mode 5 at the hires column (OBJ-01, OBJ-02): Modes 5/6 are forced hires, so one sprite pixel
 * covers two hires dots and the scratch is a hires-column map. snes_obj_line writes model columns 2*px and 2*px+1
 * for each source column px, and snes_hires_color ranks the sprite at the hires column x against the BG composite
 * from snes_m5_compose, whose tile priority now travels in packed bit 11.
 *
 * Scene: BGMODE=$05 (16x8 form), TM=$11 (BG1 main + OBJ), TS=$12 (BG2 sub + OBJ), BG1SC=$04 (map at word $0400),
 * BG2SC=$08 (map at word $0800), BG12NBA=$32 (BG1 4bpp at $4000, BG2 2bpp at $6000), OBSEL=$00. CGRAM and tiles are
 * replayed from the ppu-obj-hires fixture. BG1 word $0400 = 0x0410 and $0401 = 0x0410 (tile 0x10 palette 1 priority
 * 0 -> CGRAM 17 GREEN, rank 6) and $0402 = 0x2410 (priority 1 -> rank 10); BG2 word $0800 = 0x0810 and $0801 =
 * 0x0810 (tile 0x10 palette 2 -> CGRAM 9 MAGENTA, rank 4). One 8x8 sprite at source x=10 (X byte 10), Y=3, tile 0
 * (CGRAM 129 RED), priority 2 (rank 9), covering source columns 10..17 = model columns 20..35.
 *
 * Hand derivation (model x is hires x, source x>>1, even = sub BG2, odd = main BG1):
 *   (20,4) even sub: OBJ2 rank 9 > BG2 low 4 -> RED.
 *   (21,4) odd main: OBJ2 rank 9 > BG1 low 6 -> RED.
 *   (19,4) odd, source 9, outside the sprite: BG1 word 1 -> GREEN.
 *   (18,4) even, source 9, outside the sprite: BG2 word 1 -> MAGENTA.
 *   (33,4) odd, source 16, inside the sprite: BG1 word 2 rank 10 > OBJ2 9 -> GREEN. This pixel fails if the packed
 *     bit-11 carry is missing, because the priority would read as 0 -> rank 6 and the sprite would win.
 *   (36,4) even, source 18, outside the sprite: BG2 word 2 is unset -> backdrop 0x4000.
 *   (37,4) odd, source 18, outside the sprite: BG1 word 2 rank 10 -> GREEN (the sprite ends at model column 35).
 * Controls: (a) sprite priority 3 (rank 12 > 10) -> (33,4) becomes the sprite's tile-0 RED; (b) restore priority 2
 * and clear TS bit 4 (OBJ off the sub screen) -> (20,4) becomes MAGENTA while (21,4) stays RED; (c) restore TS and
 * clear TM bit 4 (OBJ off the main screen) -> (21,4) becomes BG1 GREEN. Both controls edit the machine's OAM
 * directly (a local array edit after oam_load would not reach the scan).
 */
static void case_ppu_obj_mode5_hires(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  oam_init(oam);
  oam_sprite(oam, 0u, 10u, 3u, 0u, 0x20u, 0u); /* priority 2, tile 0 RED, source 10..17 */
  snes = ppu_obj_hires_machine(oam, 0x05u, 0x11u, 0x12u, 0x04u, 0x08u, 0x32u, &image);
  s = &snes->state;
  vram_put(s, 0x0400u, 0x10u, 0x04u); /* BG1 word 0: 0x0410 tile 0x10 palette 1 priority 0 */
  vram_put(s, 0x0401u, 0x10u, 0x04u); /* BG1 word 1: 0x0410 */
  vram_put(s, 0x0402u, 0x10u, 0x24u); /* BG1 word 2: 0x2410 priority 1 */
  vram_put(s, 0x0800u, 0x10u, 0x08u); /* BG2 word 0: 0x0810 tile 0x10 palette 2 */
  vram_put(s, 0x0801u, 0x10u, 0x08u); /* BG2 word 1: 0x0810 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_RED);     /* even sub: OBJ2 9 > BG2 low 4 */
  CHECK(ppu_pixel(s, 21u, 4u) == COL_RED);     /* odd main: OBJ2 9 > BG1 low 6 */
  CHECK(ppu_pixel(s, 19u, 4u) == COL_GREEN);   /* odd, outside the sprite: BG1 low */
  CHECK(ppu_pixel(s, 18u, 4u) == COL_MAGENTA); /* even, outside the sprite: BG2 low */
  CHECK(ppu_pixel(s, 33u, 4u) == COL_GREEN);   /* odd, source 16: BG1 high 10 > OBJ2 9 (needs bit 11) */
  CHECK(ppu_pixel(s, 36u, 4u) == 0x4000u);     /* even, source 18: BG2 word 2 unset -> backdrop */
  CHECK(ppu_pixel(s, 37u, 4u) == COL_GREEN);   /* odd, source 18: BG1 high, outside the sprite */
  /* Control (a): sprite priority 3 (rank 12 > 10) -> (33,4) becomes the sprite's tile-0 RED. */
  s->snes_oam[0u * 4u + 3u] = 0x30u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 33u, 4u) == COL_RED);
  /* Control (b): restore priority 2 and clear TS bit 4 (OBJ off the sub screen) -> (20,4) MAGENTA, (21,4) RED. */
  s->snes_oam[0u * 4u + 3u] = 0x20u;
  pw(s, 0x2Du, 0x02u);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_MAGENTA);
  CHECK(ppu_pixel(s, 21u, 4u) == COL_RED);
  /* Control (c): restore TS and clear TM bit 4 (OBJ off the main screen) -> (21,4) BG1 GREEN. */
  pw(s, 0x2Du, 0x12u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 21u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* OBJ composition in Mode 6 at the hires column (OBJ-01, OBJ-02): the documented Mode 6 order
 * S3 1H S2 S1 1L S0 (OBJ3 > BG1H > OBJ2 > OBJ1 > BG1L > OBJ0) decides a contested pixel, with the backdrop ranked 0
 * so a priority-0 sprite still wins a backdrop-only column. k_m6_rank's six entries are exactly the first six of
 * k_mode2345_rank, so a table-swap substitution would be the identity and no such mutant is declared.
 *
 * Scene: BGMODE=$06 (16x8 form), TM=$11 and TS=$11 (BG1 + OBJ on both parities), BG1SC=$04 (map at word $0400),
 * BG12NBA=$02 (BG1 4bpp at $4000), OBSEL=$00, BG3SC=$08 (the OPT table, cleared). CGRAM and tiles are replayed from
 * the ppu-obj-hires fixture. BG1 word $0400 = 0x0410 and $0401 = 0x0410 (tile 0x10 palette 1 priority 0 -> CGRAM 17
 * GREEN, rank 6) and $0402 = 0x2410 (priority 1 -> rank 10). One 8x8 sprite at source x=10, Y=3, tile 0 (CGRAM 129
 * RED), priority 2 (rank 9), covering source 10..17 = model 20..35.
 *
 * Hand derivation (k_m6_rank OBJ0..3 5/7/9/12, BG1 low 6, BG1 high 10; even = sub, odd = main, both BG1):
 *   (20,4) and (21,4) source 10 -> BG1 word 1 rank 6 -> OBJ2 9 > 6 -> RED.
 *   (33,4) odd source 16 -> BG1 word 2 rank 10 -> BG1 high 10 > OBJ2 9 -> GREEN.
 *   (19,4) odd source 9, outside the sprite -> BG1 word 1 rank 6 -> GREEN.
 * Controls: (a) sprite priority 3 (rank 12 > 10) -> (33,4) becomes the sprite's tile-0 RED; (b) restore priority 2
 * and clear TS bit 4 (OBJ off the sub screen) -> (20,4) becomes GREEN while (21,4) stays RED; (c) restore TS and
 * place a priority-0 second sprite (tile 3 CYAN) over the cleared BG1 word $0408 -> (128,4) is CYAN (5 > backdrop
 * rank 0), the backdrop-rank assertion that sys-obj-m6-backdrop changes to the backdrop.
 */
static void case_ppu_obj_mode6_hires(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  uint32_t i;
  oam_init(oam);
  oam_sprite(oam, 0u, 10u, 3u, 0u, 0x20u, 0u);    /* priority 2, tile 0 RED, source 10..17 */
  oam_sprite(oam, 1u, 64u, 0xF0u, 3u, 0x00u, 0u); /* priority 0, tile 3 CYAN, parked; unparked in control (c) */
  snes = ppu_obj_hires_machine(oam, 0x06u, 0x11u, 0x11u, 0x04u, 0x00u, 0x02u, &image);
  s = &snes->state;
  pw(s, 0x09u, 0x08u); /* BG3SC: the OPT table at word $0800 */
  for (i = 0u; i < 64u; i++) vram_put(s, 0x0800u + i, 0x00u, 0x00u); /* OPT rows 0/1 clear -> normal BG1 scroll */
  vram_put(s, 0x0400u, 0x10u, 0x04u); /* BG1 word 0: 0x0410 tile 0x10 palette 1 priority 0 */
  vram_put(s, 0x0401u, 0x10u, 0x04u); /* BG1 word 1: 0x0410 */
  vram_put(s, 0x0402u, 0x10u, 0x24u); /* BG1 word 2: 0x2410 priority 1 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_RED);   /* even sub: OBJ2 9 > BG1 low 6 */
  CHECK(ppu_pixel(s, 21u, 4u) == COL_RED);   /* odd main: OBJ2 9 > BG1 low 6 */
  CHECK(ppu_pixel(s, 33u, 4u) == COL_GREEN); /* odd source 16: BG1 high 10 > OBJ2 9 */
  CHECK(ppu_pixel(s, 19u, 4u) == COL_GREEN); /* odd source 9, outside the sprite: BG1 low */
  /* Control (a): sprite priority 3 (rank 12 > 10) -> (33,4) becomes the sprite's tile-0 RED. */
  s->snes_oam[0u * 4u + 3u] = 0x30u;
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 33u, 4u) == COL_RED);
  /* Control (b): restore priority 2 and clear TS bit 4 (OBJ off the sub screen) -> (20,4) GREEN, (21,4) RED. */
  s->snes_oam[0u * 4u + 3u] = 0x20u;
  pw(s, 0x2Du, 0x01u);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 21u, 4u) == COL_RED);
  /* Control (c): restore TS, clear BG1 word $0408 (source 64..71) and unpark the priority-0 second sprite ->
   * (128,4) is its CYAN (rank 5 > backdrop rank 0). */
  pw(s, 0x2Du, 0x11u);
  vram_put(s, 0x0408u, 0x00u, 0x00u);
  s->snes_oam[1u * 4u + 1u] = 3u; /* unpark sprite 1 at Y=3 */
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 128u, 4u) == COL_CYAN);
  CHECK(ppu_pixel(s, 33u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* OBJ-05 direct-colour gate: an OBJ win in Modes 3 and 4 is the CGRAM sprite colour, never the direct-colour
 * conversion. snes_apply_color's direct gate is `direct != 0u && layer == 0u`, so a layer-4 (OBJ) win is never
 * direct-coloured even with CGWSEL bit 0 set.
 *
 * Scene: BGMODE=$03 (then $04), TM=$11 (BG1 + OBJ), BG1SC=$04 (BG1 map at word $0400), BG12NBA=$02 (BG1 8bpp
 * characters at byte $4000), OBSEL=$00, CGWSEL=$01 (direct colour). CGRAM and tiles are replayed from the
 * ppu-obj-direct fixture; the case writes the BG1 map words. BG1 word $0400 = 0x1410 (tile 0x10, map palette
 * group 5, priority 0 -> rank 6); the 8bpp BG1 tile 0x10 is a solid index 0x12 (fetched at byte $4400). One 8x8
 * sprite at x 0, OAM Y=3 (lines 4..11), tile 0 (CGRAM 129 RED), priority 3 (rank 12).
 *
 * Hand derivation (k_mode2345_rank OBJ3 12, BG1 low 6):
 *   BG1 pixel 0x12 with group 5 is direct 0x110A (BBGGGRRR 00 010 010: Blue (00<<3)|(1<<2)=4,
 *     Green (010<<2)|(0<<1)=8, Red (010<<2)|(1<<1)=10), the documented conversion form.
 *   (4,4): the sprite wins (12 > 6) and yields CGRAM 129 RED, never 0x110A.
 *   (8,4): outside the sprite, BG1 shows the direct 0x110A.
 * Controls: CGWSEL=$00 -> (8,4) becomes CGRAM 18 WHITE while (4,4) stays RED (an OBJ win is never direct); TM=$01
 * (OBJ off) -> (4,4) becomes the BG1 direct 0x110A. The Mode 4 run repeats the scene over the same 8bpp BG1 and
 * asserts (4,4) RED; its BG3 offset-per-tile entry (BG3SC=$00, table column 0 = VRAM word 0 = the OBJ tile-0 first
 * word 0x0080) has bits 13-14 clear, so it does not override BG1. RED (0x001F) differs from both 0x110A and the
 * group-0 conversion 0x0108, so the case cannot pass under a gate that direct-colours the sprite index (the widened
 * layer-0-or-4 gate gives snes_direct_color(129, 0) = 0x4004).
 */
static void case_ppu_obj_direct(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  oam_init(oam);
  oam_sprite(oam, 0u, 0u, 3u, 0u, 0x30u, 0u); /* priority 3: rank 12, tile 0 RED */
  snes = ppu_obj_direct_machine(oam, 0x03u, 0x11u, 0x04u, 0x02u, &image);
  s = &snes->state;
  pw(s, 0x30u, 0x01u); /* CGWSEL bit 0: direct colour */
  vram_put(s, 0x0400u, 0x10u, 0x14u); /* BG1 word 0: 0x1410 tile 0x10 group 5 priority 0 */
  vram_put(s, 0x0401u, 0x10u, 0x14u); /* BG1 word 1: 0x1410 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);  /* OBJ win: CGRAM 129, never 0x110A */
  CHECK(ppu_pixel(s, 8u, 4u) == 0x110Au);  /* BG1 group-5 direct colour */
  CHECK(COL_RED != 0x110Au && COL_RED != 0x0108u); /* the sprite colour differs from either conversion */
  /* Control: CGWSEL=$00 -> the BG1 pixel is CGRAM 18 WHITE while the OBJ win stays RED. */
  pw(s, 0x30u, 0x00u);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_WHITE);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  /* Control: restore CGWSEL and clear TM bit 4 (OBJ off) -> (4,4) is the BG1 direct colour 0x110A. */
  pw(s, 0x30u, 0x01u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 4u, 4u) == 0x110Au);
  free(snes);
  free(image);
  /* Mode 4: the same 8bpp BG1 direct path behind the same gate; the OBJ win is still CGRAM 129 RED. */
  snes = ppu_obj_direct_machine(oam, 0x04u, 0x11u, 0x04u, 0x02u, &image);
  s = &snes->state;
  pw(s, 0x30u, 0x01u);
  vram_put(s, 0x0400u, 0x10u, 0x14u);
  vram_put(s, 0x0401u, 0x10u, 0x14u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 8u, 4u) == 0x110Au);
  free(snes);
  free(image);
}

/* The 32-sprites-per-line model rule and its control: parking one earlier sprite lets the 33rd appear. */
static uint32_t obj_limit_run(uint32_t park_sprite5) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  uint32_t i;
  uint32_t pixel;
  oam_init(oam);
  for (i = 0u; i < 33u; i++) oam_sprite(oam, i, i * 7u, 99u, 0u, 0u, 0u);
  if (park_sprite5 != 0u) oam[5u * 4u + 1u] = 0xF0u;
  snes = ppu_obj_machine(oam, 0x00u, 0x10u, &image);
  pixel = ppu_pixel(&snes->state, 228u, 100u); /* covered only by the 33rd sprite (x 224..231) */
  free(snes);
  free(image);
  return pixel;
}

static void case_ppu_obj_limit(void) {
  CHECK(obj_limit_run(0u) == 0x4000u);
  CHECK(obj_limit_run(1u) == COL_RED);
}

/* The 34-tile time-over budget (OBJ-04): allocated in reverse evaluation order, the sprite that would exceed it
 * and every earlier-evaluated sprite are dropped whole, time_over (STAT bit 0) is set, and the scan runs even when
 * OBJ is not enabled (TM = 0) so the flag is produced without pixels.
 *
 * Scene (Mode 1, BGMODE=$01, OBSEL=$00, TM=$10, palette and tiles replayed from the ppu-obj-limits fixture): OAM
 * Y=9 (lines 10..25 for a 16x16 sprite), sixteen 16x16 sprites (large=1) at x = i*16 for i 0..15, plus three 8x8
 * sprites at x9=496 (X = -16, so they draw nothing but count one tile each under the ND-SPR reading). Sprite 0
 * names tile 1 (GREEN) and every other 16x16 sprite names tile 0 (RED). The tiles total 16*2 + 3 = 35 and 19
 * sprites cover the line, so range_over stays 0. Reverse allocation takes the three 8x8 sprites (3) plus fifteen
 * 16x16 sprites (30) = 33 before position 0, and 33 + 2 = 35 > 34 drops sprite 0: (4,12) is the backdrop (no other
 * sprite covers column 4) and (20,12) is sprite 1 RED. Control (a): parking the third 8x8 sprite leaves 34 tiles,
 * so nothing is dropped, time_over clears and (4,12) is sprite 0's GREEN. Control (b): the same crowded OAM with
 * TM=$00 sets the same flags and draws nothing. Control (c): every sprite parked and TM=$10, run past line 0, and
 * both flags are clear (a missing clear leaves the previous field's bit set).
 */
static void case_ppu_obj_timeover(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  uint32_t i;
  oam_init(oam);
  for (i = 0u; i < 16u; i++) oam_sprite(oam, i, i * 16u, 9u, i == 0u ? 1u : 0u, 0u, 1u);
  oam_sprite(oam, 16u, 496u, 9u, 0u, 0u, 0u);
  oam_sprite(oam, 17u, 496u, 9u, 0u, 0u, 0u);
  oam_sprite(oam, 18u, 496u, 9u, 0u, 0u, 0u);
  snes = ppu_obj_fixture_machine(oam, 0x00u, 0x10u, "ppu-obj-limits", &image);
  s = &snes->state;
  obj_run_past_clear(s, 13u);
  CHECK((s->snes_ppu_stat & 0x1u) != 0u && (s->snes_ppu_stat & 0x2u) == 0u);
  CHECK(ppu_pixel(s, 4u, 12u) == 0x4000u);
  CHECK(ppu_pixel(s, 20u, 12u) == COL_RED);
  /* Control (a): 34 tiles exactly, so sprite 0 survives and the flag clears. */
  s->snes_oam[18u * 4u + 1u] = 0xF0u;
  obj_run_past_clear(s, 13u);
  CHECK((s->snes_ppu_stat & 0x1u) == 0u && (s->snes_ppu_stat & 0x2u) == 0u);
  CHECK(ppu_pixel(s, 4u, 12u) == COL_GREEN);
  free(snes);
  free(image);
  /* Control (b): the crowded scene with TM=$00 produces the flags and no pixels. */
  oam_init(oam);
  for (i = 0u; i < 16u; i++) oam_sprite(oam, i, i * 16u, 9u, i == 0u ? 1u : 0u, 0u, 1u);
  oam_sprite(oam, 16u, 496u, 9u, 0u, 0u, 0u);
  oam_sprite(oam, 17u, 496u, 9u, 0u, 0u, 0u);
  oam_sprite(oam, 18u, 496u, 9u, 0u, 0u, 0u);
  snes = ppu_obj_fixture_machine(oam, 0x00u, 0x00u, "ppu-obj-limits", &image);
  s = &snes->state;
  obj_run_past_clear(s, 13u);
  CHECK((s->snes_ppu_stat & 0x1u) != 0u && (s->snes_ppu_stat & 0x2u) == 0u);
  CHECK(ppu_pixel(s, 4u, 12u) == 0x4000u && ppu_pixel(s, 20u, 12u) == 0x4000u);
  /* Control (c): every sprite parked, TM=$10, past line 0: both flags clear. */
  oam_init(oam);
  oam_load(s, oam);
  pw(s, 0x2Cu, 0x10u);
  ppu_run_frames(s, 2u);
  CHECK((s->snes_ppu_stat & 0x3u) == 0u);
  free(snes);
  free(image);
}

/* The 32-sprite range limit (OBJ-05 flag half): 33 sprites cover line 100, the 33rd is dropped, range_over (STAT
 * bit 1) is set and time_over stays clear (32 selected tiles are under 34). The scene is the ppu.obj-limit layout
 * (33 8x8 sprites at x = i*7, OAM Y=99, lines 100..107) with the palette and tiles replayed from the ppu-obj-limits
 * fixture. (228,100) is covered only by the 33rd sprite (x 224..231), so it is the backdrop. Control: parking
 * sprite 5 selects the remaining 32, the 33rd draws RED and range_over clears on the next field.
 */
static void case_ppu_obj_rangeover(void) {
  uint8_t oam[SUPERFRIENDO_SNES_OAM_BYTES];
  uint8_t *image;
  superfriendo_core_snes *snes;
  superfriendo_core_sys *s;
  uint32_t i;
  oam_init(oam);
  for (i = 0u; i < 33u; i++) oam_sprite(oam, i, i * 7u, 99u, 0u, 0u, 0u);
  snes = ppu_obj_fixture_machine(oam, 0x00u, 0x10u, "ppu-obj-limits", &image);
  s = &snes->state;
  obj_run_past_clear(s, 101u);
  CHECK((s->snes_ppu_stat & 0x2u) != 0u && (s->snes_ppu_stat & 0x1u) == 0u);
  CHECK(ppu_pixel(s, 228u, 100u) == 0x4000u);
  s->snes_oam[5u * 4u + 1u] = 0xF0u;
  obj_run_past_clear(s, 101u);
  CHECK((s->snes_ppu_stat & 0x2u) == 0u);
  CHECK(ppu_pixel(s, 228u, 100u) == COL_RED);
  free(snes);
  free(image);
}

/* OAM data port: pair writes, high-table byte writes, address increments and $2138 read-back. */
static void case_ppu_oam_port(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_boot_stopped(&image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t r;
  pw(s, 0x02u, 0u);
  pw(s, 0x03u, 0u);
  pw(s, 0x04u, 0x11u); /* even byte: latched only */
  CHECK(s->snes_oam[0] == 0u && s->snes_ppu_oam_addr == 1u);
  pw(s, 0x04u, 0x22u); /* odd byte: the pair is stored */
  CHECK(s->snes_oam[0] == 0x11u && s->snes_oam[1] == 0x22u && s->snes_ppu_oam_addr == 2u);
  pw(s, 0x04u, 0x33u);
  pw(s, 0x04u, 0x44u);
  pw(s, 0x02u, 0u);
  pw(s, 0x03u, 0u);
  r = rd(s, 0x002138u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x11u && SUPERFRIENDO_BUS_DRIVEN(r) == 0xFFu);
  CHECK(SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(s, 0x002138u)) == 0x22u); /* the read advanced; a peek does not */
  r = rd(s, 0x002138u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x22u);
  r = rd(s, 0x002138u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x33u);
  /* High table: byte address $200 (word $100): single bytes, no latch. */
  pw(s, 0x02u, 0u);
  pw(s, 0x03u, 1u);
  pw(s, 0x04u, 0xA5u);
  pw(s, 0x04u, 0x5Au);
  CHECK(s->snes_oam[0x200u] == 0xA5u && s->snes_oam[0x201u] == 0x5Au);
  /* Byte address $220 mirrors the 32-byte high table: it reads byte $200. */
  pw(s, 0x02u, 0x10u);
  pw(s, 0x03u, 1u);
  r = rd(s, 0x002138u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0xA5u);
  /* Negative control: after the read the address moved on, so the next byte is not the same one. */
  r = rd(s, 0x002138u, SUPERFRIENDO_PIN_VDA);
  CHECK(SUPERFRIENDO_BUS_BYTE(r) == 0x5Au && SUPERFRIENDO_BUS_BYTE(r) != 0xA5u);
  free(snes);
  free(image);
}

/* D6-01: the write log carries (line, horizontal) timestamps; a write takes effect from the next line boundary
 * and moving it one line later moves the colour change by one line. */
static superfriendo_core_snes *write_log_machine(uint32_t line, uint8_t **image, uint64_t *base_out) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  uint64_t base;
  ppu_basic_regs(s, 0x01u, 0x00u); /* backdrop only */
  cg_put(s, 0u, COL_RED);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
  /* The first start of `line` after now; the three writes sit 400, 420, 440 clocks into it. */
  base = s0_line_event_clock(s, line);
  while (base <= s->clock + 1000u) base += (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD;
  s0_ppu_write_at_effect(s, base + 400u, 0x002121u, 0u);
  s0_ppu_write_at_effect(s, base + 420u, 0x002122u, COL_GREEN & 0xFFu);
  s0_ppu_write_at_effect(s, base + 440u, 0x002122u, COL_GREEN >> 8);
  *base_out = base;
  return snes;
}

static void case_ppu_write_log(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  uint64_t base_a;
  uint64_t base_b;
  superfriendo_core_snes *a = write_log_machine(100u, &image_a, &base_a);
  superfriendo_core_snes *b = write_log_machine(101u, &image_b, &base_b);
  superfriendo_core_sys *s = &a->state;
  superfriendo_core_sys *t = &b->state;
  uint32_t n = s->snes_ppu_log_count;
  uint32_t y;
  uint32_t e;
  static const uint32_t reg[3] = {0x21u, 0x22u, 0x22u};
  static const uint32_t val[3] = {0x00u, 0xE0u, 0x03u};
  /* The last three log entries are the three register writes with their beam position at effect time. */
  for (e = 0u; e < 3u; e++) {
    uint32_t slot = (n - 3u + e) & (SUPERFRIENDO_SNES_PPU_LOG_ENTRIES - 1u);
    CHECK((s->snes_ppu_log[slot][0] & 0xFFFFu) == 100u);
    CHECK((s->snes_ppu_log[slot][0] >> 16) == 400u + 20u * e);
    CHECK((s->snes_ppu_log[slot][1] & 0xFFu) == reg[e] && ((s->snes_ppu_log[slot][1] >> 8) & 0xFFu) == val[e]);
  }
  CHECK((t->snes_ppu_log[(t->snes_ppu_log_count - 3u) & (SUPERFRIENDO_SNES_PPU_LOG_ENTRIES - 1u)][0] & 0xFFFFu) == 101u);
  /* Finish the frame the writes were made in, then the next one, so the published frame holds the effect. */
  CHECK(superfriendo_core_sys_run(s, base_a + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD) == SUPERFRIENDO_RUN_TARGET);
  CHECK(superfriendo_core_sys_run(t, base_b + (uint64_t)SUPERFRIENDO_SNES_LINE_CLOCKS * SUPERFRIENDO_SNES_LINES_PER_FIELD) == SUPERFRIENDO_RUN_TARGET);
  CHECK(s->snes_frame_id == t->snes_frame_id);
  /* A write inside line 100 changes line 101 onwards; lines 0..100 keep the old colour. */
  for (y = 0u; y < 224u; y++) {
    if (ppu_pixel(s, 5u, y) != (y <= 100u ? COL_RED : COL_GREEN))
      case_failf("write in line 100: line %u expected %s got %04x", (unsigned)y, y <= 100u ? "red" : "green", (unsigned)ppu_pixel(s, 5u, y));
    if (ppu_pixel(t, 5u, y) != (y <= 101u ? COL_RED : COL_GREEN))
      case_failf("write in line 101: line %u expected %s got %04x", (unsigned)y, y <= 101u ? "red" : "green", (unsigned)ppu_pixel(t, 5u, y));
  }
  /* Negative control: line 101 differs between the two machines, so the write position matters. */
  CHECK(ppu_pixel(s, 5u, 101u) != ppu_pixel(t, 5u, 101u));
  /* The ring is bounded: after 70 more writes the count has advanced and the newest slot holds the newest write. */
  for (y = 0u; y < 70u; y++) pw(s, 0x2Cu, y);
  CHECK(s->snes_ppu_log_count == n + 70u);
  CHECK(((s->snes_ppu_log[(s->snes_ppu_log_count - 1u) & (SUPERFRIENDO_SNES_PPU_LOG_ENTRIES - 1u)][1] >> 8) & 0xFFu) == 69u);
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}

/* IRQ diagnostic: a guest V-IRQ handler recolours the backdrop at line `vline`; its writes land in that line,
 * so the picture changes from the next line. */
static uint32_t irq_raster_program(uint8_t *p, uint32_t vline) {
  uint32_t at = 0u;
  uint32_t top;
  uint32_t i;
  p[at++] = 0x78u; /* SEI */
  p[at++] = 0xD8u; /* CLD */
  p[at++] = 0xA2u; p[at++] = 0xFFu; p[at++] = 0x9Au; /* LDX #$FF; TXS */
  at = gp_write(p, at, 0x4209u, vline & 0xFFu);
  at = gp_write(p, at, 0x420Au, vline >> 8);
  at = gp_write(p, at, 0x2100u, 0x0Fu);
  at = gp_write(p, at, 0x4200u, 0x10u); /* V-timer IRQ, H compare 0 */
  p[at++] = 0x58u; /* CLI */
  top = at;
  p[at++] = 0xADu; p[at++] = 0x12u; p[at++] = 0x42u; /* wait for V-Blank */
  p[at++] = 0x10u; p[at++] = 0xFBu;
  at = gp_write(p, at, 0x2121u, 0u); /* backdrop red during V-Blank */
  at = gp_write(p, at, 0x2122u, 0x1Fu);
  at = gp_write(p, at, 0x2122u, 0x00u);
  p[at++] = 0xADu; p[at++] = 0x12u; p[at++] = 0x42u; /* wait for the end of V-Blank */
  p[at++] = 0x30u; p[at++] = 0xFBu;
  p[at++] = 0x80u; /* BRA top */
  p[at] = (uint8_t)(top - (at + 1u));
  at++;
  for (i = at; i < 0x100u; i++) p[i] = 0xEAu;
  at = 0x100u; /* IRQ handler at $8100 */
  p[at++] = 0xADu; p[at++] = 0x11u; p[at++] = 0x42u; /* LDA $4211 acknowledges */
  at = gp_write(p, at, 0x2121u, 0u);
  at = gp_write(p, at, 0x2122u, 0xE0u);
  at = gp_write(p, at, 0x2122u, 0x03u);
  p[at++] = 0xEEu; p[at++] = 0x00u; p[at++] = 0x1Fu; /* INC $1F00 */
  p[at++] = 0x40u; /* RTI */
  return at;
}

static superfriendo_core_snes *irq_raster_run(uint32_t vline, uint8_t **image_out) {
  uint8_t program[0x180];
  uint32_t n = irq_raster_program(program, vline);
  uint8_t *image = ppu_image_new(program, n);
  superfriendo_core_snes *snes;
  image[0x7FFEu] = 0x00u; /* emulation IRQ vector $8100 */
  image[0x7FFFu] = 0x81u;
  snes = ppu_boot(image);
  ppu_run_frames(&snes->state, 5u);
  *image_out = image;
  return snes;
}

static void case_ppu_irq_raster(void) {
  uint8_t *image_a;
  uint8_t *image_b;
  superfriendo_core_snes *a = irq_raster_run(100u, &image_a);
  superfriendo_core_snes *b = irq_raster_run(101u, &image_b);
  superfriendo_core_sys *s = &a->state;
  superfriendo_core_sys *t = &b->state;
  uint32_t y;
  uint32_t i;
  uint32_t found = 0u;
  CHECK(s->wram[0x1F00u] >= 3u && t->wram[0x1F00u] >= 3u); /* the handler ran once per frame */
  for (y = 0u; y < 224u; y++) {
    if (ppu_pixel(s, 5u, y) != (y <= 100u ? COL_RED : COL_GREEN))
      case_failf("V=100 line %u expected %s got %04x", (unsigned)y, y <= 100u ? "red" : "green", (unsigned)ppu_pixel(s, 5u, y));
    if (ppu_pixel(t, 5u, y) != (y <= 101u ? COL_RED : COL_GREEN))
      case_failf("V=101 line %u expected %s got %04x", (unsigned)y, y <= 101u ? "red" : "green", (unsigned)ppu_pixel(t, 5u, y));
  }
  CHECK(ppu_pixel(s, 5u, 101u) != ppu_pixel(t, 5u, 101u)); /* negative control: moving the compare moves the line */
  for (i = 0u; i < SUPERFRIENDO_SNES_PPU_LOG_ENTRIES; i++) {
    if (((s->snes_ppu_log[i][1] >> 8) & 0xFFu) == 0x03u && (s->snes_ppu_log[i][1] & 0xFFu) == 0x22u &&
        (s->snes_ppu_log[i][0] & 0xFFFFu) == 100u && (s->snes_ppu_log[i][0] >> 16) < SUPERFRIENDO_SNES_LINE_CLOCKS)
      found = 1u;
  }
  CHECK(found == 1u); /* the handler's last CGRAM write is logged inside line 100 */
  free(a);
  free(b);
  free(image_a);
  free(image_b);
}
