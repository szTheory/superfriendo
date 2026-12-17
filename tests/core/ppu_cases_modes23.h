/*
 * ppu_cases_modes23.h - Mode 2 offset-per-tile and Mode 3 8bpp/direct-colour diagnostics (plan 45-01; MODE-01,
 * MODE-02). Included by core_tests.c after ppu_cases_classb.h. Same rules as the other PPU case headers:
 * original in-test register scripts and tiles, hand-derived expected pixels (the arithmetic is in the
 * comments), and a control in every case that changes the input and asserts the changed result for its own
 * reason. Hardware is not tested; the evidence is model-level.
 *
 * Mode 2 documented basis: BG1/BG2 are 4bpp 8x8 layers. Offset-per-tile repurposes BG3's tilemap as an
 * offset table (snes.nesdev.org/wiki/Offset-per-tile; fullsnes BG3 entry fields; ares/bsnes
 * Background::fetchOffset arithmetic): the row selected by BG3VOFS holds horizontal offsets, the next tile
 * row (the documented "+8 to VOFS" read) holds vertical offsets, bit 15 is the Mode 4-only axis select
 * (unused here), bit 14 overrides BG2, bit 13 overrides BG1 and bits 9-0 are the new scroll value. Horizontal
 * uses bits 9-3 plus the layer's fine HOFS low 3 bits; vertical uses bits 9-0 and replaces VOFS. One entry
 * applies to a whole tile column. The four scroll registers $210F-$2112 are ordinary scroll (fullsnes I/O map;
 * the OPT data lives in the BG3 tilemap selected by BG3SC $2109 and the BG3 scroll $2111/$2112).
 */

/* Mode 2/3 machine: BGMODE and TM, BG1 map at word 0, BG2 map at $0400, BG3 map at $0800 (the Mode 2 OPT
 * table), BG1 characters at byte $4000, BG2 at $6000, BG3 at $8000, backdrop CGRAM 0 = 0x4000. */
static superfriendo_core_snes *ppu_modes23_machine(uint32_t bgmode, uint32_t tm, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x07u, 0x00u); /* BG1 map at word 0 */
  pw(s, 0x08u, 0x04u); /* BG2 map at word $0400 */
  pw(s, 0x09u, 0x08u); /* BG3 map at word $0800 (Mode 2 offset table) */
  pw(s, 0x0Bu, 0x32u); /* BG1 characters at byte $4000, BG2 at $6000 */
  pw(s, 0x0Cu, 0x04u); /* BG3 characters at byte $8000 */
  cg_put(s, 0u, 0x4000u); /* backdrop */
  return snes;
}

/* Fill `words` consecutive map words with one entry, streaming through the $2118/$2119 auto-increment port. */
static void ppu_map_fill(superfriendo_core_sys *s, uint32_t word_base, uint32_t entry, uint32_t words) {
  uint32_t i;
  pw(s, 0x15u, 0x80u); /* VMAIN: increment by 1 word after the high-byte write */
  pw(s, 0x16u, word_base & 0xFFu);
  pw(s, 0x17u, (word_base >> 8) & 0x7Fu);
  for (i = 0u; i < words; i++) {
    pw(s, 0x18u, entry & 0xFFu);
    pw(s, 0x19u, (entry >> 8) & 0xFFu);
  }
}

/* ---- MODE-01: Mode 2 offset-per-tile ----
 * BGMODE=$02 (8x8), TM switched between BG1 ($01) and BG2 ($02); BG1SC=$00, BG2SC=$04, BG3SC=$08,
 * BG12NBA=$32 (BG1 chars $4000, BG2 chars $6000), BG34NBA=$04. All scroll zero.
 * BG1 map: every entry tile 1 palette 0 (0x0001); word $0003 (row 0 col 3) = 0x0002 (tile 2) and word
 * $0046 (row 2 col 6) = 0x0002. BG1 tile 1 = solid 4bpp pixel 1 -> CGRAM 1 RED; tile 2 = solid pixel 2 ->
 * CGRAM 2 GREEN.
 * BG2 map: every entry tile 1 palette 1 (0x0401); map word $0406 (row 0 col 6) = 0x0402 (tile 2). BG2
 * tile 1 = solid pixel 1 -> palette 1 -> CGRAM 17 MAGENTA; tile 2 = solid pixel 2 -> CGRAM 18 CYAN.
 * OPT table (BG3 map word $0800): H row 0, V row 1 (word $0820). The documented leftmost exception makes visible
 * column N read table entry N-1 (column 0 keeps the layer's normal scroll): visible column 2 (x 16) reads entry 1,
 * column 4 (x 32) entry 3 and column 6 (x 48) entry 5. H entry 1 = 0x2008 (bit 13 + 8) -> BG1 H +8; H entry 3 =
 * 0x4010 (bit 14 + 16) -> BG2 H +16; V entry 5 (word $0825) = 0x2010 (bit 13 + 16) -> BG1 V +16.
 *
 * Hand derivation (visible column = x>>3, OPT index = column - 1 + (BG3HOFS>>3) = column - 1, hrow = BG3VOFS>>3 = 0,
 * vrow = 1):
 *  BG1 H: x 16 -> visible column 2 -> OPT index 1 entry 0x2008, bit 13 set ->
 *    eff_h = (0x2008 & 0x3F8) | (HOFS1 & 7) = 8; xx = 24 -> map col 3 -> tile 2 -> GREEN
 *    (no OPT: xx 16 -> map col 2 -> tile 1 -> RED).
 *  BG2 H: x 32 -> visible column 4 -> OPT index 3 entry 0x4010, bit 14 set -> eff_h = 16; xx = 48 -> BG2 map col 6
 *    -> tile 2 palette 1 -> CGRAM 18 CYAN (no OPT: map col 4 -> tile 1 -> CGRAM 17 MAGENTA).
 *  BG1 V: x 48 -> visible column 6 -> OPT index 5 entry 0x2010, bit 13 set -> eff_v = 0x10 = 16; yy = 20 -> map
 *    row 2 col 6 -> word $0046 tile 2 -> GREEN (no OPT: row 0 col 6 -> tile 1 -> RED).
 * Controls: clearing bit 13/14 in each entry reverts its own pixel to the layer's ordinary scroll. Visible columns
 * 0 and 1 stay on the ordinary scroll: column 0 returns no override and column 1 reads entry 0, unwritten here.
 */
static void case_ppu_mode2_opt(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x02u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 17u, COL_MAGENTA);
  cg_put(s, 18u, COL_CYAN);
  tile_solid(s, 0x4000u, 1u, 4u, 1u); /* BG1 tile 1, solid pixel 1 */
  tile_solid(s, 0x4000u, 2u, 4u, 2u); /* BG1 tile 2, solid pixel 2 */
  tile_solid(s, 0x6000u, 1u, 4u, 1u); /* BG2 tile 1, solid pixel 1 */
  tile_solid(s, 0x6000u, 2u, 4u, 2u); /* BG2 tile 2, solid pixel 2 */
  ppu_map_fill(s, 0x0000u, 0x0001u, 1024u); /* BG1: all tile 1 palette 0 */
  ppu_map_fill(s, 0x0400u, 0x0401u, 1024u); /* BG2: all tile 1 palette 1 */
  vram_put(s, 0x0003u, 0x02u, 0x00u); /* BG1 row 0 col 3: tile 2 */
  vram_put(s, 0x0046u, 0x02u, 0x00u); /* BG1 row 2 col 6: tile 2 */
  vram_put(s, 0x0406u, 0x02u, 0x04u); /* BG2 row 0 col 6: tile 2 palette 1 */
  pw(s, 0x00u, 0x0Fu); /* forced blank off, brightness 15 */
  ppu_run_frames(s, 3u);
  /* No-OPT baseline: the layers' ordinary zero scroll. */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 48u, 4u) == COL_RED);
  pw(s, 0x2Cu, 0x02u); /* TM=BG2 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_MAGENTA);
  /* Write the three OPT entries: H entry 1 (BG1), H entry 3 (BG2) and V entry 5 (BG1). */
  vram_put(s, 0x0801u, 0x08u, 0x20u); /* 0x2008: bit 13, value 8 */
  vram_put(s, 0x0803u, 0x10u, 0x40u); /* 0x4010: bit 14, value 16 */
  vram_put(s, 0x0825u, 0x10u, 0x20u); /* 0x2010: bit 13, value 16 */
  pw(s, 0x2Cu, 0x01u); /* TM=BG1 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_GREEN); /* BG1 H +8 */
  CHECK(ppu_pixel(s, 48u, 4u) == COL_GREEN); /* BG1 V +16 */
  pw(s, 0x2Cu, 0x02u); /* TM=BG2 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_CYAN); /* BG2 H +16 */
  /* Control 1: BG1 H entry with bit 13 clear (0x0008) -> (16,4) reverts to RED; (48,4) stays GREEN. */
  vram_put(s, 0x0801u, 0x08u, 0x00u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 48u, 4u) == COL_GREEN);
  /* Control 2: BG2 H entry with bit 14 clear (0x0010) -> (32,4) reverts to MAGENTA. */
  vram_put(s, 0x0803u, 0x10u, 0x00u);
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_MAGENTA);
  /* Control 3: BG1 V entry with bit 13 clear (0x0010) -> (48,4) reverts to RED. */
  vram_put(s, 0x0825u, 0x10u, 0x00u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 48u, 4u) == COL_RED);
  free(snes);
  free(image);
}

/* ---- MODE-02: Mode 3 BG1 8bpp and BG2 4bpp with the documented priority order ----
 * Documented basis (fullsnes): Mode 3 BG1 is 256-colour (8bpp): 64-byte tiles, planes 0/1 at bytes 0-15, 2/3
 * at 16-31, 4/5 at 32-47 and 6/7 at 48-63; the 8-bit pixel is the CGRAM index. BG2 is 16-colour (4bpp):
 * 32-byte tiles, palette*16+pixel. Mode 2/3 priority order is OBJ.3, BG1.1, OBJ.2, BG2.1, OBJ.1, BG1.0,
 * OBJ.0, BG2.0, backdrop; this phase renders no OBJ, so BG1.1 > BG2.1 > BG1.0 > BG2.0.
 *
 * Scene: BGMODE=$03, BG1SC=$00, BG2SC=$04, BG12NBA=$32 (BG1 chars $4000, BG2 chars $6000), all scroll zero,
 * backdrop CGRAM 0 = 0x4000. BG1 map all tile 1 palette 5 (0x1401); BG1 tile 1 solid 8bpp pixel 0x12 ->
 * CGRAM index 0x12 = 18 (COL_WHITE). BG2 map all tile 1 palette 0 priority 1 (0x2001); BG2 tile 1 solid 4bpp
 * pixel 2 -> palette 0 * 16 + 2 = CGRAM 2 (COL_GREEN). Probes at (8,8) read map word $0021.
 */
static void case_ppu_mode3_bg(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x03u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 18u, COL_WHITE);
  tile_solid(s, 0x4000u, 1u, 8u, 0x12u); /* BG1 8bpp tile 1, solid index 0x12 */
  tile_solid(s, 0x6000u, 1u, 4u, 2u);    /* BG2 4bpp tile 1, solid pixel 2 */
  ppu_map_fill(s, 0x0000u, 0x1401u, 1024u); /* BG1: all tile 1 palette 5, priority 0 */
  ppu_map_fill(s, 0x0400u, 0x2001u, 1024u); /* BG2: all tile 1 palette 0 priority 1 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  /* 8bpp BG1: the 8-bit pixel is the CGRAM index -> CGRAM 18 = 0x7FFF. */
  CHECK(ppu_pixel(s, 8u, 8u) == COL_WHITE);
  /* 4bpp BG2: palette 0 * 16 + pixel 2 = CGRAM 2 = 0x03E0. */
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 8u) == COL_GREEN);
  /* Priority probe: BG1 entry 0x1401 is priority 0 (rank 2) under BG2 priority 1 (rank 3) -> BG2. */
  pw(s, 0x2Cu, 0x03u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 8u) == COL_GREEN);
  /* BG1 entry 0x3401 sets the priority bit (rank 4) above BG2.1 (rank 3) -> BG1. */
  vram_put(s, 0x0021u, 0x01u, 0x34u); /* map word $0021: 0x3401 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 8u) == COL_WHITE);
  free(snes);
  free(image);
}

/* ---- MODE-02: Mode 3 BG1 direct colour with the map palette group (CGWSEL bit 0) ----
 * Documented basis (fullsnes "Direct Color Mode"; snes_direct_color): 256-colour BGs (BG1 in Modes 3,4,7)
 * interpret the 8-bit pixel as BBGGGRRR and the BG Map palette number as bgr LSBs, forming a 15-bit colour:
 *   Color Bit7-6 -> Blue Bit4-3 ; Palette Bit2 -> Blue Bit2 ; Blue Bit1-0 = 0
 *   Color Bit5-3 -> Green Bit4-2 ; Palette Bit1 -> Green Bit1 ; Green Bit0 = 0
 *   Color Bit2-0 -> Red Bit4-2 ; Palette Bit0 -> Red Bit1 ; Red Bit0 = 0
 * i.e. word = (pixel<<7 & 0x6000) | (group<<10 & 0x1000) | (pixel<<4 & 0x0380)
 *           | (group<<5 & 0x0040) | (pixel<<2 & 0x001C) | (group<<1 & 0x0002).
 * Mode 3 BG2 is 4bpp and is not direct. Hand derivation for pixel 0x12 (BBGGGRRR 00 010 010):
 *   group 5 (101): Blue (00<<3)|(1<<2)=4, Green (010<<2)|(0<<1)=8, Red (010<<2)|(1<<1)=10 -> 0x110A.
 *   group 0 (000): Blue 0, Green 8, Red 8 -> 0x0108.
 *   main+sub add (0x110A + 0x110A): Red 20, Green 16, Blue 8 -> 0x2214.
 */
static void case_ppu_mode3_direct_color(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x03u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 2u, COL_GREEN);
  cg_put(s, 18u, COL_WHITE);
  tile_solid(s, 0x4000u, 1u, 8u, 0x12u); /* BG1 8bpp tile 1, solid index 0x12 */
  tile_solid(s, 0x6000u, 1u, 4u, 2u);    /* BG2 4bpp tile 1, solid pixel 2 */
  ppu_map_fill(s, 0x0000u, 0x1401u, 1024u); /* BG1: tile 1 palette 5 (group 5) */
  ppu_map_fill(s, 0x0400u, 0x2001u, 1024u); /* BG2: tile 1 palette 0 priority 1 */
  pw(s, 0x30u, 0x01u); /* CGWSEL bit 0: direct colour */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 8u, 8u) == 0x110Au); /* group 5 direct colour */
  /* Group 0: map palette 0 (entry 0x0001) -> 0x0108. */
  vram_put(s, 0x0021u, 0x01u, 0x00u); /* map word $0021: 0x0001 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 8u) == 0x0108u);
  /* CGWSEL=$00 control: direct off -> CGRAM 18 = 0x7FFF. */
  pw(s, 0x30u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 8u) == COL_WHITE);
  /* 4bpp BG2 is not direct: CGWSEL=$01 with TM=BG2 -> CGRAM 2 = 0x03E0. */
  pw(s, 0x30u, 0x01u);
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 8u) == COL_GREEN);
  /* Sub operand: CGWSEL=$03 (direct + sub enable), TS=BG1, CGADSUB=$01 (add BG1), BG1 entry back to
   * 0x1401 (group 5). Main and sub are both direct 0x110A -> 0x2214 (a CGRAM sub operand would add
   * 0x7FFF and clamp to white). */
  vram_put(s, 0x0021u, 0x01u, 0x14u); /* 0x1401 */
  pw(s, 0x2Du, 0x01u); /* TS: BG1 on the subscreen */
  pw(s, 0x30u, 0x03u); /* CGWSEL: direct colour + sub-screen enable */
  pw(s, 0x31u, 0x01u); /* CGADSUB: add BG1 */
  pw(s, 0x2Cu, 0x01u); /* TM=BG1 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 8u) == 0x2214u);
  free(snes);
  free(image);
}
