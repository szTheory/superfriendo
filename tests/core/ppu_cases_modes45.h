/*
 * ppu_cases_modes45.h - Mode 4 8bpp/direct-colour/offset-per-tile and Mode 5 hires diagnostics, plus the $2133
 * SETINI storage and pseudo-hires effect (plan 46-01; MODE-03, MODE-04). Included by core_tests.c after
 * ppu_cases_modes23.h. Same rules as the other PPU case headers: original in-test register scripts and tiles,
 * hand-derived expected pixels (the arithmetic is in the comments), and a control in every case that changes
 * the input and asserts the changed result for its own reason. Hardware is not tested; the evidence is
 * model-level.
 *
 * Mode 4 documented basis (snes.nesdev.org/wiki/Backgrounds; fullsnes mode table;
 * snes.nesdev.org/wiki/Offset-per-tile; snes9x gfx.cpp): BG1 is 256-colour 8bpp (64-byte tiles; planes 0/1 at
 * bytes 0-15, 2/3 at 16-31, 4/5 at 32-47, 6/7 at 48-63; the 8-bit pixel is the CGRAM index) and BG2 is 2bpp
 * (16-byte tiles, palette*4+pixel). BG3 supplies offset-per-tile: the row is selected by BG3VOFS, the entry
 * column by the model column plus BG3HOFS, bit 15 selects horizontal (0) or vertical (1), bit 14 overrides BG2,
 * bit 13 overrides BG1 and bits 9-0 are the value. Horizontal uses bits 9-3 plus the layer's fine HOFS, vertical
 * replaces VOFS, and one entry applies to a whole tile column. This is the documented single-row form; ares
 * fetchNameTable reads a second row for the vertical value, and that variant is not followed or tested.
 *
 * Mode 5 documented basis (snes.nesdev.org/wiki/Backgrounds; snes.nesdev.org/wiki/PPU_registers; ares dac.cpp):
 * forced hires, 512 pixels wide. BG1 is 4bpp and the main screen, BG2 is 2bpp and the auxiliary sub screen, and
 * the 8x8 BGMODE selection acts as 16x8 (a tile spans 16 hires columns). The main/sub screens are de-interleaved
 * into the output with the sub screen on even columns and the main screen on odd columns (ares writes the
 * below/sub colour first and the above/main colour second). The Backgrounds page states the opposite parity; it
 * is not followed. The fixed model frame is 256x224, so it represents the left 256 of the 512 hires columns:
 * model column x is hires column x, the source column is x>>1, even = sub and odd = main. The right 256 hires
 * columns (source 128..255) are not represented (a stated model limitation).
 */

/* ---- MODE-03: Mode 4 BG1 8bpp, BG2 2bpp and the single-row offset-per-tile model ----
 * BGMODE=$04 (8x8), BG1SC=$00, BG2SC=$04, BG3SC=$08, BG12NBA=$32 (BG1 chars $4000, BG2 chars $6000),
 * BG34NBA=$04, backdrop CGRAM 0 = 0x4000, all scroll zero. BG1 map all tile 1 palette 5 (0x1401); word $0002
 * (row 0 col 2) = tile 2, word $0022 (row 1 col 2) = tile 3, word $0046 (row 2 col 6) = tile 2. BG2 map all
 * tile 1 palette 1 (0x0401); word $0406 (row 0 col 6) = tile 2 palette 1.
 * BG1 8bpp tiles: 1 solid 0x12 -> CGRAM 18 WHITE, 2 solid 0x13 -> CGRAM 19 GREEN, 3 solid 0x14 -> CGRAM 20
 * MAGENTA. BG2 2bpp tiles: 1 solid 2 -> palette 1 -> CGRAM 6 BLUE, 2 solid 3 -> palette 1 -> CGRAM 7 YELLOW.
 * OPT table at BG3 map word $0800, one row selected by BG3VOFS = 0. The documented leftmost exception makes
 * visible column N read table entry N-1 (column 0 keeps the layer's normal scroll), so visible columns 2, 4 and 6
 * (x 16, 32, 48) read entries 1, 3 and 5:
 *   word $0801 (entry 1) = 0x2008 (bit 13 BG1, horizontal, value 8);
 *   word $0803 (entry 3) = 0x4010 (bit 14 BG2, horizontal, value 16);
 *   word $0805 (entry 5) = 0xA010 (bit 15 vertical, bit 13 BG1, value 16).
 *
 * Hand derivation:
 *   No OPT, TM=$01: x 16 -> xx 16 -> map col 2 -> tile 2 pixel 0x13 -> CGRAM 19 GREEN; x 48 -> xx 48 -> map
 *     col 6 -> tile 1 pixel 0x12 -> CGRAM 18 WHITE.
 *   No OPT, TM=$02: x 32 -> xx 32 -> map col 4 -> tile 1 pixel 2 palette 1 -> CGRAM 6 BLUE.
 *   BG1 H: x 16 -> visible column 2 -> OPT index 1 entry 0x2008, bit 13 set -> eff_h = (0x2008 & 0x3F8) | (HOFS1
 *     & 7) = 8; xx = 24 -> map col 3 -> tile 1 -> CGRAM 18 WHITE.
 *   BG2 H: x 32 -> visible column 4 -> OPT index 3 entry 0x4010, bit 14 set -> eff_h = 16; xx = 48 -> map col 6
 *     -> tile 2 pixel 3 palette 1 -> CGRAM 7 YELLOW.
 *   BG1 V: x 48 -> visible column 6 -> OPT index 5 entry 0xA010, bit 15 set -> eff_v = 16; yy = 20 -> map row 2
 *     col 6 -> tile 2 -> CGRAM 19 GREEN.
 *   Direction control: rewrite word $0801 = 0xA008 (bit 15 vertical, bit 13 BG1, value 8) -> x 16 -> yy 12 ->
 *     map row 1 col 2 -> tile 3 -> CGRAM 20 MAGENTA; 0x8008 (bit 15, bit 13 clear) -> no BG1 override -> GREEN.
 *   Layer-bit controls: 0x0008 (bit 13 clear) -> x 16 GREEN; 0x0010 (bit 14 clear) -> x 32 BLUE; 0x0010 (bit
 *     15, bit 13 clear) -> x 48 WHITE. The priority probe at (8,4) reads visible column 1 -> entry 0 ($0800),
 *     unwritten, so no override applies.
 *   Priority probe at (8,4), TM=$03: BG2 word $0401 = 0x2401 (priority 1, palette 1, tile 1) rank 3 beats BG1
 *     default 0x1401 rank 2 -> BLUE; BG1 word $0001 = 0x3401 (priority 1) rank 4 -> WHITE.
 */
static void case_ppu_mode4_bg(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x04u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 18u, COL_WHITE);
  cg_put(s, 19u, COL_GREEN);
  cg_put(s, 20u, COL_MAGENTA);
  cg_put(s, 6u, COL_BLUE);
  cg_put(s, 7u, COL_YELLOW);
  tile_solid(s, 0x4000u, 1u, 8u, 0x12u); /* BG1 tile 1 solid 8bpp 0x12 -> CGRAM 18 */
  tile_solid(s, 0x4000u, 2u, 8u, 0x13u); /* BG1 tile 2 solid 8bpp 0x13 -> CGRAM 19 */
  tile_solid(s, 0x4000u, 3u, 8u, 0x14u); /* BG1 tile 3 solid 8bpp 0x14 -> CGRAM 20 */
  tile_solid(s, 0x6000u, 1u, 2u, 2u);    /* BG2 tile 1 solid 2bpp 2 -> palette 1 -> CGRAM 6 */
  tile_solid(s, 0x6000u, 2u, 2u, 3u);    /* BG2 tile 2 solid 2bpp 3 -> palette 1 -> CGRAM 7 */
  ppu_map_fill(s, 0x0000u, 0x1401u, 1024u); /* BG1: all tile 1 palette 5 */
  ppu_map_fill(s, 0x0400u, 0x0401u, 1024u); /* BG2: all tile 1 palette 1 */
  vram_put(s, 0x0002u, 0x02u, 0x00u); /* BG1 row 0 col 2: tile 2 */
  vram_put(s, 0x0022u, 0x03u, 0x00u); /* BG1 row 1 col 2: tile 3 */
  vram_put(s, 0x0046u, 0x02u, 0x00u); /* BG1 row 2 col 6: tile 2 */
  vram_put(s, 0x0406u, 0x02u, 0x04u); /* BG2 row 0 col 6: tile 2 palette 1 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  /* No-OPT baseline: the layers' ordinary zero scroll. */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 48u, 4u) == COL_WHITE);
  pw(s, 0x2Cu, 0x02u); /* TM=BG2 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_BLUE);
  /* Write the three OPT entries: H entry 1 (BG1), H entry 3 (BG2) and V entry 5 (BG1). */
  vram_put(s, 0x0801u, 0x08u, 0x20u); /* 0x2008: bit 13, value 8 */
  vram_put(s, 0x0803u, 0x10u, 0x40u); /* 0x4010: bit 14, value 16 */
  vram_put(s, 0x0805u, 0x10u, 0xA0u); /* 0xA010: bit 15 + bit 13, value 16 */
  pw(s, 0x2Cu, 0x01u); /* TM=BG1 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_WHITE); /* BG1 H +8 */
  CHECK(ppu_pixel(s, 48u, 4u) == COL_GREEN); /* BG1 V +16 */
  pw(s, 0x2Cu, 0x02u); /* TM=BG2 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_YELLOW); /* BG2 H +16 */
  /* Direction control: 0xA008 is vertical 8 -> (16,4) reads row 1 col 2 tile 3 -> MAGENTA. */
  vram_put(s, 0x0801u, 0x08u, 0xA0u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_MAGENTA);
  /* Direction control: 0x8008 has bit 15 but bit 13 clear -> no BG1 override -> GREEN. */
  vram_put(s, 0x0801u, 0x08u, 0x80u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_GREEN);
  /* Layer-bit control: 0x0008 has bit 13 clear -> ordinary scroll -> GREEN. */
  vram_put(s, 0x0801u, 0x08u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_GREEN);
  /* Layer-bit control: 0x0010 has bit 14 clear -> (32,4) reverts to BLUE. */
  vram_put(s, 0x0803u, 0x10u, 0x00u);
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 32u, 4u) == COL_BLUE);
  /* Layer-bit control: 0x0010 has bit 15 but bit 13 clear -> (48,4) reverts to WHITE. */
  vram_put(s, 0x0805u, 0x10u, 0x00u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 48u, 4u) == COL_WHITE);
  /* Priority probe at (8,4): BG2 priority 1 (rank 3) beats BG1 priority 0 (rank 2) -> BLUE. */
  vram_put(s, 0x0401u, 0x01u, 0x24u); /* BG2 row 0 col 1: 0x2401 */
  pw(s, 0x2Cu, 0x03u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_BLUE);
  /* BG1 priority 1 (rank 4) beats BG2 priority 1 -> WHITE. */
  vram_put(s, 0x0001u, 0x01u, 0x34u); /* BG1 row 0 col 1: 0x3401 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_WHITE);
  free(snes);
  free(image);
}

/* ---- MODE-03: Mode 4 BG1 direct colour with the map palette group (CGWSEL bit 0) ----
 * Documented basis (fullsnes "Direct Color Mode"; snes_direct_color): 256-colour BG1 in modes 3, 4 and 7
 * interprets the 8-bit pixel as BBGGGRRR and the BG Map palette number as bgr LSBs, forming a 15-bit colour:
 *   Color Bit7-6 -> Blue Bit4-3 ; Palette Bit2 -> Blue Bit2 ; Blue Bit1-0 = 0
 *   Color Bit5-3 -> Green Bit4-2 ; Palette Bit1 -> Green Bit1 ; Green Bit0 = 0
 *   Color Bit2-0 -> Red Bit4-2 ; Palette Bit0 -> Red Bit1 ; Red Bit0 = 0.
 * Scene: BGMODE=$04, TM=$01, BG1 map all tile 1 palette 5 (group 5), BG1 tile 1 solid 0x12; BG2 map all tile 1
 * palette 1, BG2 tile 1 solid 2bpp 2 -> CGRAM 6. Probes at (8,4) read map word $0001.
 * Hand derivation for pixel 0x12 (BBGGGRRR 00 010 010): group 5 (101) -> Blue (00<<3)|(1<<2) = 4, Green
 * (010<<2)|(0<<1) = 8, Red (010<<2)|(1<<1) = 10 -> 0x110A; group 0 (000) -> Blue 0, Green 8, Red 8 -> 0x0108.
 */
static void case_ppu_mode4_direct_color(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x04u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  cg_put(s, 6u, COL_BLUE);
  cg_put(s, 18u, COL_WHITE);
  tile_solid(s, 0x4000u, 1u, 8u, 0x12u); /* BG1 tile 1 solid index 0x12 */
  tile_solid(s, 0x6000u, 1u, 2u, 2u);    /* BG2 tile 1 solid pixel 2 */
  ppu_map_fill(s, 0x0000u, 0x1401u, 1024u); /* BG1: tile 1 palette 5 (group 5) */
  ppu_map_fill(s, 0x0400u, 0x0401u, 1024u); /* BG2: tile 1 palette 1 */
  pw(s, 0x30u, 0x01u); /* CGWSEL bit 0: direct colour */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 8u, 4u) == 0x110Au); /* group 5 direct colour */
  /* Group 0: map palette 0 (entry 0x0001) -> 0x0108. */
  vram_put(s, 0x0001u, 0x01u, 0x00u); /* BG1 word $0001: 0x0001 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == 0x0108u);
  /* CGWSEL=$00 control: direct off -> CGRAM 18 = 0x7FFF. */
  pw(s, 0x30u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_WHITE);
  /* 2bpp BG2 is not direct: CGWSEL=$01 with TM=BG2 -> CGRAM 6 = 0x7C00. */
  pw(s, 0x30u, 0x01u);
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_BLUE);
  free(snes);
  free(image);
}

/* ---- MODE-04: Mode 5 forced hires BG1 4bpp (main) and BG2 2bpp (sub) at the left 256 hires columns ----
 * Scene: BGMODE=$05, TM=$01 (BG1 main), TS=$02 (BG2 sub), BG1SC=$00, BG2SC=$04, BG12NBA=$32 (BG1 chars
 * $4000, BG2 chars $6000), all scroll zero, backdrop CGRAM 0 = 0x4000. BG1 map all tile 1 palette 1
 * (0x0401); word $0001 (row 0 col 1) = tile 2 palette 1 (0x0402). BG2 map all tile 1 palette 2 (0x0801).
 * BG1 4bpp tiles: 1 solid 2 -> palette 1 -> CGRAM 18 WHITE, 2 solid 3 -> CGRAM 19 GREEN. BG2 2bpp tile 1
 * solid 1 -> palette 2 -> CGRAM 9 RED.
 *
 * Hand derivation (model column x is hires column x, source column x>>1, even = sub, odd = main; a Mode 5
 * tile spans 16 model columns, tile column = source>>3):
 *   (0,4) even -> sub BG2 source 0 -> map col 0 tile 1 pixel 1 palette 2 -> CGRAM 9 RED.
 *   (1,4) odd -> main BG1 source 0 -> map col 0 tile 1 pixel 2 palette 1 -> CGRAM 18 WHITE.
 *   (2,4) RED, (3,4) WHITE.
 *   (16,4) even -> sub BG2 source 8 -> map col 1 tile 1 -> RED.
 *   (17,4) odd -> main BG1 source 8 -> map col 1 word $0001 tile 2 pixel 3 palette 1 -> CGRAM 19 GREEN.
 * Controls: clearing TS.1 makes the even (sub) columns the backdrop while the odd (main) columns keep BG1;
 * clearing TM.0 makes the odd columns the backdrop while the even columns keep BG2. Each control changes a
 * different parity for its own reason. The 256x224 frame represents the left 256 of the 512 hires columns;
 * the right 256 hires columns (source 128..255) are not represented.
 */
static void case_ppu_mode5_hires(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x05u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x02u); /* TS: BG2 on the subscreen */
  cg_put(s, 9u, COL_RED);
  cg_put(s, 18u, COL_WHITE);
  cg_put(s, 19u, COL_GREEN);
  tile_solid(s, 0x4000u, 1u, 4u, 2u); /* BG1 main tile 1 solid pixel 2 -> palette 1 -> CGRAM 18 */
  tile_solid(s, 0x4000u, 2u, 4u, 3u); /* BG1 main tile 2 solid pixel 3 -> palette 1 -> CGRAM 19 */
  tile_solid(s, 0x6000u, 1u, 2u, 1u); /* BG2 sub tile 1 solid pixel 1 -> palette 2 -> CGRAM 9 */
  ppu_map_fill(s, 0x0000u, 0x0401u, 1024u); /* BG1: all tile 1 palette 1 */
  ppu_map_fill(s, 0x0400u, 0x0801u, 1024u); /* BG2: all tile 1 palette 2 */
  vram_put(s, 0x0001u, 0x02u, 0x04u); /* BG1 row 0 col 1: 0x0402 (tile 2 palette 1) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_RED);   /* even -> sub BG2 -> CGRAM 9 */
  CHECK(ppu_pixel(s, 1u, 4u) == COL_WHITE); /* odd -> main BG1 -> CGRAM 18 */
  CHECK(ppu_pixel(s, 2u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_WHITE);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_RED);   /* source 8 -> BG2 tile col 1 -> RED */
  CHECK(ppu_pixel(s, 17u, 4u) == COL_GREEN); /* source 8 -> BG1 tile col 1 tile 2 -> GREEN */
  /* Control: clear TS.1 -> the even (sub) columns fall back to the backdrop; the odd (main) columns keep BG1. */
  pw(s, 0x2Du, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == 0x4000u);
  CHECK(ppu_pixel(s, 1u, 4u) == COL_WHITE);
  /* Control: restore TS, clear TM.0 -> the odd (main) columns fall back to the backdrop; the even keep BG2. */
  pw(s, 0x2Du, 0x02u);
  pw(s, 0x2Cu, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 1u, 4u) == 0x4000u);
  /* Restore TM.0 -> both parities render again. */
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 1u, 4u) == COL_WHITE);
  free(snes);
  free(image);
}

/* ---- MODE-04: $2133 SETINI storage, the pseudo-hires effect and the interlace/overscan non-effect ----
 * Documented basis (snes.nesdev.org/wiki/PPU_registers; ares dac.cpp): SETINI bit 0 screen interlace, bit 1 OBJ
 * interlace, bit 2 overscan (239 lines), bit 3 pseudo-hires (512-pixel mode, forced in modes 5-6), bit 6 EXTBG
 * (Mode 7 only). The model frame is a single 224-line field, so the interlace and overscan bits are stored with
 * a line-based non-effect; EXTBG is acted on in Mode 7 only, so this Mode 1 case is unaffected. Pseudo-hires
 * interleaves the sub screen on even columns and the main screen on odd columns (ares writes the below/sub colour
 * first and the above/main colour second; the Backgrounds page's opposite parity is not followed).
 * Scene: BGMODE=$01, TM=$01 (BG1 main), TS=$02 (BG2 sub), BG1SC=$00, BG2SC=$04, BG12NBA=$32, both maps filled
 * with 0x0001, backdrop CGRAM 0 = 0x4000. BG1 4bpp tile 1 solid 1 -> palette 0 -> CGRAM 1 RED; BG2 4bpp tile 1
 * solid 2 -> palette 0 -> CGRAM 2 GREEN.
 * Hand derivation: with pseudo-hires on, even model columns read the sub screen (BG2) -> CGRAM 2 GREEN and odd
 * columns read the main screen (BG1) -> CGRAM 1 RED. With pseudo-hires off the frame is the ordinary main-screen
 * composite (BG1 only, TM.0) -> RED at both parities.
 */
static void case_ppu_setini(void) {
  uint8_t *image;
  superfriendo_core_snes *snes = ppu_modes23_machine(0x01u, 0x01u, &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x02u); /* TS: BG2 on the subscreen */
  cg_put(s, 1u, COL_RED);
  cg_put(s, 2u, COL_GREEN);
  tile_solid(s, 0x4000u, 1u, 4u, 1u); /* BG1 tile 1 solid pixel 1 -> palette 0 -> CGRAM 1 */
  tile_solid(s, 0x6000u, 1u, 4u, 2u); /* BG2 tile 1 solid pixel 2 -> palette 0 -> CGRAM 2 */
  ppu_map_fill(s, 0x0000u, 0x0001u, 1024u); /* BG1: all tile 1 palette 0 */
  ppu_map_fill(s, 0x0400u, 0x0001u, 1024u); /* BG2: all tile 1 palette 0 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  /* Control: pseudo-hires off -> the main screen (BG1) at both parities. */
  CHECK(ppu_pixel(s, 0u, 8u) == COL_RED);
  CHECK(ppu_pixel(s, 1u, 8u) == COL_RED);
  /* Bit 3 pseudo-hires: even = sub (BG2) GREEN, odd = main (BG1) RED. */
  pw(s, 0x33u, 0x08u);
  CHECK(s->snes_ppu_setini == 0x08u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 8u) == COL_GREEN);
  CHECK(ppu_pixel(s, 2u, 8u) == COL_GREEN);
  CHECK(ppu_pixel(s, 16u, 8u) == COL_GREEN);
  CHECK(ppu_pixel(s, 1u, 8u) == COL_RED);
  CHECK(ppu_pixel(s, 3u, 8u) == COL_RED);
  CHECK(ppu_pixel(s, 17u, 8u) == COL_RED);
  /* Bits 0 and 2 are stored with the documented line-based non-effect (the 256x224 field is unchanged). */
  pw(s, 0x33u, 0x0Du); /* interlace + overscan + pseudo-hires */
  CHECK(s->snes_ppu_setini == 0x0Du);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 8u) == COL_GREEN);
  CHECK(ppu_pixel(s, 1u, 8u) == COL_RED);
  pw(s, 0x33u, 0x09u); /* interlace + pseudo-hires */
  CHECK(s->snes_ppu_setini == 0x09u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 8u) == COL_GREEN);
  CHECK(ppu_pixel(s, 1u, 8u) == COL_RED);
  /* Bit 6 EXTBG is acted on in Mode 7 only; this Mode 1 case is unaffected: pseudo-hires off -> main at both parities. */
  pw(s, 0x33u, 0x40u);
  CHECK(s->snes_ppu_setini == 0x40u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 8u) == COL_RED);
  CHECK(ppu_pixel(s, 1u, 8u) == COL_RED);
  /* Control: SETINI=$00 -> the main screen only. */
  pw(s, 0x33u, 0x00u);
  CHECK(s->snes_ppu_setini == 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 8u) == COL_RED);
  CHECK(ppu_pixel(s, 1u, 8u) == COL_RED);
  free(snes);
  free(image);
}
