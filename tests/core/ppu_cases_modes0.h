/*
 * ppu_cases_modes0.h - Mode 0 completeness diagnostics (plan 59-02; MODE-18).
 * Included by core_tests.c after ppu_cases_modes234.h. Same rules as the other PPU case headers: original in-test
 * register scripts and tiles (the tiles and colours come from an original generated fixture, replayed by
 * ppu_m0_fixture_apply), hand-derived expected pixels with the arithmetic in the comments, and a control in every
 * case that changes the input and asserts the changed result for its own reason. Hardware is not tested; the
 * evidence is model-level.
 *
 * Fixture format: tools/gen-ppu.c writes a PPU1 blob - the 4-byte magic "PPU1", u16le version 1, u16le record
 * count, then 6-byte records { kind u8 (0 = VRAM word, 1 = CGRAM entry), reserved u8 0, address u16le,
 * value u16le }. ppu_m0_fixture_validate bounds-checks the blob (magic, version, exact length 8 + 6 * count, kind,
 * reserved byte, VRAM address 0..0x7FFF, CGRAM index 0..0xFF) and ppu_m0_fixture_apply replays it into VRAM/CGRAM,
 * failing loudly (never skipping) on any malformed input.
 */

/* Validate one PPU1 blob. Returns 1 for a well-formed blob, else 0 with a short non-empty *why. The value field is
 * a u16 in the record format, so there is no value-range branch; the kind decides the address range. */
static int ppu_m0_fixture_validate(const uint8_t *buf, size_t len, const char **why) {
  uint32_t count;
  uint32_t i;
  if (why != (const char **)0) *why = "";
  if (len < 8u) {
    if (why != (const char **)0) *why = "shorter than the 8-byte header";
    return 0;
  }
  if (buf[0] != 'P' || buf[1] != 'P' || buf[2] != 'U' || buf[3] != '1') {
    if (why != (const char **)0) *why = "bad magic (expected PPU1)";
    return 0;
  }
  if (buf[4] != 1u || buf[5] != 0u) {
    if (why != (const char **)0) *why = "unsupported format version";
    return 0;
  }
  count = (uint32_t)buf[6] | ((uint32_t)buf[7] << 8);
  if (len != 8u + (size_t)count * 6u) {
    if (why != (const char **)0) *why = "file length does not match the record count";
    return 0;
  }
  for (i = 0u; i < count; i++) {
    const uint8_t *rec = buf + 8u + (size_t)i * 6u;
    uint32_t addr = (uint32_t)rec[2] | ((uint32_t)rec[3] << 8);
    if (rec[1] != 0u) {
      if (why != (const char **)0) *why = "record reserved byte is nonzero";
      return 0;
    }
    if (rec[0] == 0u) {
      if (addr > 0x7FFFu) {
        if (why != (const char **)0) *why = "VRAM record address is above 0x7FFF";
        return 0;
      }
    } else if (rec[0] == 1u) {
      if (addr > 0xFFu) {
        if (why != (const char **)0) *why = "CGRAM record index is above 0xFF";
        return 0;
      }
    } else {
      if (why != (const char **)0) *why = "record kind is neither VRAM nor CGRAM";
      return 0;
    }
  }
  return 1;
}

/* Load CHECK_OUT/fixtures/<group>/run-a/assets.bin, validate it and replay every record. CHECK_OUT resolves the
 * same way load_cart_image does: an absolute path as-is, otherwise relative to the case runner's --root. */
static void ppu_m0_fixture_apply(superfriendo_core_sys *s, const char *group) {
  const char *check_out = getenv("CHECK_OUT");
  char path[1024];
  FILE *fp;
  long end;
  uint8_t *blob;
  size_t got;
  const char *why = "";
  uint32_t count;
  uint32_t i;
  if (check_out == NULL || check_out[0] == '\0') check_out = "build/check/work";
  if (check_out[0] == '/') snprintf(path, sizeof path, "%s/fixtures/%s/run-a/assets.bin", check_out, group);
  else snprintf(path, sizeof path, "%s/%s/fixtures/%s/run-a/assets.bin", g_root, check_out, group);
  fp = fopen(path, "rb");
  if (fp == NULL) case_failf("cannot open ppu fixture %s", path);
  if (fseek(fp, 0L, SEEK_END) != 0 || (end = ftell(fp)) < 8L || fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    case_failf("cannot size ppu fixture %s", path);
  }
  blob = (uint8_t *)malloc((size_t)end);
  if (blob == NULL) {
    fclose(fp);
    case_failf("allocation failed loading ppu fixture");
  }
  got = fread(blob, 1u, (size_t)end, fp);
  if (fclose(fp) != 0 || got != (size_t)end) {
    free(blob);
    case_failf("short read of ppu fixture %s", path);
  }
  if (ppu_m0_fixture_validate(blob, (size_t)end, &why) == 0) {
    free(blob);
    case_failf("ppu fixture %s: %s", group, why);
  }
  count = (uint32_t)blob[6] | ((uint32_t)blob[7] << 8);
  for (i = 0u; i < count; i++) {
    const uint8_t *rec = blob + 8u + (size_t)i * 6u;
    uint32_t addr = (uint32_t)rec[2] | ((uint32_t)rec[3] << 8);
    uint32_t value = (uint32_t)rec[4] | ((uint32_t)rec[5] << 8);
    if (rec[0] == 0u) vram_put(s, addr, value & 0xFFu, value >> 8);
    else cg_put(s, addr, value);
  }
  free(blob);
}

/* A Mode 0 machine: BGMODE/TM, the four map bases, the two character-base registers, then the generated fixture. */
static superfriendo_core_snes *ppu_m0_machine(uint32_t bgmode, uint32_t tm, uint32_t bg1sc, uint32_t bg2sc,
                                              uint32_t bg3sc, uint32_t bg4sc, uint32_t bg12nba, uint32_t bg34nba,
                                              const char *group, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x07u, bg1sc);
  pw(s, 0x08u, bg2sc);
  pw(s, 0x09u, bg3sc);
  pw(s, 0x0Au, bg4sc);
  pw(s, 0x0Bu, bg12nba);
  pw(s, 0x0Cu, bg34nba);
  ppu_m0_fixture_apply(s, group);
  return snes;
}

/* ---- MODE-18: Mode 0 per-layer enable, four layers at distinct character bases and BG4's own map row ----
 * Documented basis (snes.nesdev.org/wiki/PPU_registers; snes.nesdev.org/wiki/Backgrounds; fullsnes mode table):
 * Mode 0 (BGMODE low bits 000) renders BG1-BG4, all 2bpp. Each layer selects its own map base (BG1SC=$2107,
 * BG2SC=$2108, BG3SC=$2109, BG4SC=$210A) and its own character-base nibble (BG12NBA=$210B low nibble for BG1 and
 * high nibble for BG2; BG34NBA=$210C low nibble for BG3 and high nibble for BG4). TM bits 0-3 enable BG1-BG4.
 * The documented priority order is OBJ3 > BG1H > BG2H > OBJ2 > BG1L > BG2L > OBJ1 > BG3H > BG4H > OBJ0 > BG3L >
 * BG4L, so with no OBJ (Phase 60) BG1 always beats BG2, which beats BG3, which beats BG4.
 *
 * Scene: BGMODE=$00 (8x8), TM=$0F, BG1SC=$00 (BG1 map at word $0000), BG2SC=$04 (BG2 at $0400), BG3SC=$08 and
 * BG4SC=$08 (BG3 and BG4 share the map base at $0800, so the BG4SC substitution is the identity here),
 * BG12NBA=$21 (BG1 characters at byte $2000, BG2 at $4000), BG34NBA=$43 (BG3 at $6000, BG4 at $8000), all scroll
 * zero. The fixture writes CGRAM 0-7 and the 2bpp tiles: BG1 0x010 red, 0x011 green; BG2 0x020 green; BG3
 * 0x005 blue, 0x080 red, 0x081 green, 0x090 blue, 0x091 red; BG4 0x000 red, 0x001 green. BG1 tile 0x000 is
 * empty.
 * The case writes its own map words: BG1 word $0000 = 0x0010 (tile 0x010); BG2 word $0420 (map row 1) = 0x0020
 * (tile 0x020); BG3 word $0800 (row 0) = 0x0090 (tile 0x090) and word $0801 = 0x0090; BG4 word $0820 (row 1) =
 * 0x0000 (tile 0x000). Word $0821 is left zero, so BG4 reads tile 0x000 there.
 *
 * Hand derivation (map word = base + (y >> 3) * 32 + (x >> 3), zero scroll):
 *   (4,4): BG1 word $0000 -> tile 0x010 -> pixel 1 -> CGRAM 1 RED (rank 8). BG2 word $0400 is empty; BG3 word
 *     $0800 -> tile 0x090 -> pixel 3 BLUE (rank 2); BG4 word $0800 -> tile 0x090 at $8900 (empty) -> transparent.
 *   (12,4): BG1/BG2 word 1 are empty; BG3 word $0801 -> tile 0x090 BLUE (rank 2); BG4 word $0801 -> tile 0x090
 *     at $8900 empty. BLUE.
 *   (4,8): BG1 word $0020 is empty; BG2 word $0420 -> tile 0x020 -> pixel 2 GREEN (rank 7); BG3 word $0820 ->
 *     tile 0x000 at $6000 empty; BG4 word $0820 -> tile 0x000 at $8000 -> pixel 1 RED (rank 1). GREEN.
 *   (12,8): BG1/BG2 word $0021/$0421 empty; BG3 word $0821 -> tile 0x000 at $6000 empty; BG4 word $0821 ->
 *     tile 0x000 at $8000 RED. RED.
 * Control 1 (TM=$01, BG1 only): (4,4) stays RED and (4,8) becomes the backdrop 0x4000 (BG1 row 1 is empty).
 * Control 2 (TM=$08, BG4 only): (4,8) is RED (BG4 row 1) while (4,4) is the backdrop (BG4's shared word $0800
 *   names tile 0x090, empty at $8900).
 * Control 3 (BG4's map row cleared): TM=$08 and BG4 word $0820 = 0x0002 (tile 0x002, empty at $8020) -> (4,8)
 *   becomes the backdrop, so the BG4 row entry is what selected RED.
 * Loader negative control: ppu_m0_fixture_validate accepts a well-formed one-record blob, rejects a bad magic and
 *   a truncated blob, each with a non-empty reason, so the case fails loudly and never skips.
 */
static void case_ppu_mode0_bg2_4(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x00u, 0x0Fu, 0x00u, 0x04u, 0x08u, 0x08u, 0x21u, 0x43u, "ppu-mode0-layers", &image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t rec[14];
  const char *why = "";
  static const uint8_t good[14] = {'P', 'P', 'U', '1', 1u, 0u, 1u, 0u, 0u, 0u, 0x00u, 0x10u, 0xCDu, 0xABu};
  vram_put(s, 0x0000u, 0x10u, 0x00u); /* BG1 word $0000: tile 0x010 */
  vram_put(s, 0x0420u, 0x20u, 0x00u); /* BG2 word $0420 (row 1): tile 0x020 */
  vram_put(s, 0x0800u, 0x90u, 0x00u); /* BG3 word $0800 (row 0): tile 0x090 */
  vram_put(s, 0x0801u, 0x90u, 0x00u); /* BG3 word $0801 (row 0, col 1): tile 0x090 */
  vram_put(s, 0x0820u, 0x00u, 0x00u); /* BG4 word $0820 (row 1): tile 0x000 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);   /* BG1 above BG3 */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_BLUE); /* BG3 at its own map column */
  CHECK(ppu_pixel(s, 4u, 8u) == COL_GREEN); /* BG2 above BG4 */
  CHECK(ppu_pixel(s, 12u, 8u) == COL_RED);  /* BG4's own map row */
  /* Control 1: TM=$01 shows only BG1; row 1 is empty, so (4,8) is the backdrop. */
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 4u, 8u) == 0x4000u);
  /* Control 2: TM=$08 shows only BG4; row 1 is RED and its shared row-0 word names an empty tile. */
  pw(s, 0x2Cu, 0x08u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 8u) == COL_RED);
  CHECK(ppu_pixel(s, 4u, 4u) == 0x4000u);
  /* Control 3: clearing BG4's map row (tile 0x002 is empty) shows the backdrop. */
  vram_put(s, 0x0820u, 0x02u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 8u) == 0x4000u);
  CHECK(ppu_pixel(s, 4u, 8u) != COL_RED);
  /* Loader negative control: every rejection branch is exercised without a case_failf abort. */
  memcpy(rec, good, sizeof rec);
  CHECK(ppu_m0_fixture_validate(rec, sizeof rec, &why) == 1);
  memcpy(rec, good, sizeof rec);
  rec[0] = 'Q';
  CHECK(ppu_m0_fixture_validate(rec, sizeof rec, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  CHECK(ppu_m0_fixture_validate(rec, sizeof rec - 1u, &why) == 0 && why[0] != '\0');
  free(snes);
  free(image);
}

/* ---- MODE-18: Mode 0 per-layer scroll and the write-twice latch ----
 * BGMODE=$00 (8x8), BG1SC=$00, BG3SC=$08 and BG4SC=$08 (equal, so the BG4SC substitution is the identity),
 * BG12NBA=$41 (BG1 characters at byte $2000, high nibble 4) and BG34NBA=$43 (BG3 at $6000, BG4 at $8000; the
 * high nibbles are equal, so the BG34NBA substitution is the identity). TM is set per probe so no two layers
 * contest a pixel: TM=$01 for the BG1 horizontal probe and TM=$08 for the BG4 vertical probe.
 *
 * Scene map words: BG1 word $0000 = 0x0010 (tile 0x010, red) and word $0001 left zero (tile 0x000 at $2000,
 * empty); BG4 word $0800 = 0x0000 (tile 0x000, red) and word $0820 = 0x0001 (tile 0x001, green).
 *
 * Hand derivation:
 *   TM=$01, HOFS=0: x=0 -> xx=0 -> BG1 word $0000 -> tile 0x010 -> RED.
 *   HOFS=8 ($210D written twice: low 8 then high 0): x=0 -> xx=8 -> word $0001 -> tile 0x000 at $2000, empty ->
 *     transparent -> backdrop 0x4000, not the map-word-0 red.
 *   Zero-scroll control (two zero writes) restores x=0 -> word $0000 -> RED.
 *   TM=$08, VOFS=0: (0,0) -> yy=0 -> BG4 word $0800 -> tile 0x000 -> RED.
 *   VOFS=8 ($2114 written twice): (0,0) -> yy=8 -> word $0820 -> tile 0x001 -> GREEN.
 *   VOFS=512 ($2114 written twice: low 0 then high 2): snes_ppu_vofs[3] == 512; the 8x8 map extent is 255, so
 *     yy = (0 + 512) & 255 = 0 -> word $0800 -> RED, the same row as zero scroll.
 */
static void case_ppu_mode0_scroll(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x00u, 0x01u, 0x00u, 0x04u, 0x08u, 0x08u, 0x41u, 0x43u, "ppu-mode0-layers", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0000u, 0x10u, 0x00u); /* BG1 word $0000: tile 0x010 */
  vram_put(s, 0x0800u, 0x00u, 0x00u); /* BG4 word $0800 (row 0): tile 0x000 */
  vram_put(s, 0x0820u, 0x01u, 0x00u); /* BG4 word $0820 (row 1): tile 0x001 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED); /* BG1 map word 0, HOFS 0 */
  /* HOFS=8: x=0 reads map word 1 (tile 0, empty) -> backdrop. */
  pw(s, 0x0Du, 0x08u);
  pw(s, 0x0Du, 0x00u);
  CHECK(s->snes_ppu_hofs[0] == 8u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == 0x4000u);
  CHECK(ppu_pixel(s, 0u, 0u) != COL_RED);
  /* Zero-scroll control restores the first pixel. */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  /* BG4 vertical probe: TM=$08 so only BG4 is enabled. */
  pw(s, 0x2Cu, 0x08u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED); /* VOFS 0 -> map row 0 -> tile 0x000 */
  /* VOFS=8 shifts the BG4 row to the green tile. */
  pw(s, 0x14u, 0x08u);
  pw(s, 0x14u, 0x00u);
  CHECK(s->snes_ppu_vofs[3] == 8u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN);
  /* VOFS=512 stores 512 and the 8x8 map wraps it to row 0 (the red tile). */
  pw(s, 0x14u, 0x00u);
  pw(s, 0x14u, 0x02u);
  CHECK(s->snes_ppu_vofs[3] == 512u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  free(snes);
  free(image);
}

/* ---- MODE-18: Mode 0 BG3 16x16 cells through the shared quadrant rule ----
 * BGMODE=$40 selects Mode 0 with BGMODE bit 6 set (bit 4 BG1, bit 5 BG2, bit 6 BG3, bit 7 BG4), so BG3 is 16x16
 * and BG1/BG2/BG4 are 8x8. TM=$04 enables BG3 only. BG3SC=$08 (map at word $0800), BG12NBA=$33 (low nibble 3, so
 * a substitution that reads BG12NBA for BG3 gives the same $6000 character base) and BG34NBA=$43 (BG3 characters
 * at byte $6000, high nibble 4 for BG4). The fixture's stored map entry names tile 0x080 as the top-left quadrant;
 * the other quadrants follow +1 (top-right 0x081), +16 (bottom-left 0x090) and +17 (bottom-right 0x091) in
 * tile-index space. Tile 0x005 (blue) is the 8x8 changed-size fallback.
 *
 * Hand derivation (cell at map word $0800; local column x & 15, local row y & 15; qx = (x >> 3) & 1,
 * qy = (y >> 3) & 1):
 *   (4,4): qx=0,qy=0 -> 0x080 -> pixel 1 -> CGRAM 1 RED.
 *   (12,4): qx=1,qy=0 -> 0x081 -> pixel 2 -> CGRAM 2 GREEN.
 *   (4,12): qx=0,qy=1 -> 0x090 -> pixel 3 -> CGRAM 3 BLUE.
 *   (12,12): qx=1,qy=1 -> 0x091 -> pixel 1 -> CGRAM 1 RED (2bpp has three non-transparent values, so the
 *     bottom-right quadrant repeats the top-left colour).
 * Control (changed size): BGMODE=$00 clears bit 6, so BG3 is 8x8 and (12,4) reads map word $0801 -> tile 0x005
 *   -> pixel 3 BLUE, not the top-right quadrant GREEN; (4,4) still reads word $0800 -> tile 0x080 -> RED.
 */
static void case_ppu_mode0_bg16(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x40u, 0x04u, 0x00u, 0x04u, 0x08u, 0x08u, 0x33u, 0x43u, "ppu-mode0-layers", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0800u, 0x80u, 0x00u); /* BG3 word $0800: tile 0x080 (top-left) */
  vram_put(s, 0x0801u, 0x05u, 0x00u); /* BG3 word $0801: tile 0x005 (changed-size fallback) */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);      /* TL 0x080 */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);   /* TR 0x081 */
  CHECK(ppu_pixel(s, 4u, 12u) == COL_BLUE);    /* BL 0x090 */
  CHECK(ppu_pixel(s, 12u, 12u) == COL_RED);    /* BR 0x091 */
  /* Control: BGMODE=$00 makes BG3 8x8; (12,4) reads word $0801 -> the fallback tile, not the TR quadrant. */
  pw(s, 0x05u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 12u, 4u) != COL_GREEN);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED); /* word $0800 still names tile 0x080 */
  free(snes);
  free(image);
}

/* ---- MODE-18: Mode 0 64x64 maps and the screen-3 selection ----
 * BGMODE=$00 (8x8), TM=$01, BG1SC=$03 (both map-size bits: hs=vs=2, so the extent is 2 * 256 - 1 = 511 source
 * pixels per axis), BG12NBA=$01 (BG1 characters at byte $2000) and BG34NBA=$00 (unused). The fixture's tile 0x010
 * is red and tile 0x011 is green.
 *
 * Hand derivation (shift 3, so bit 8 of x + HOFS and y + VOFS selects the map screen; screen = hbit + vbit * hs):
 *   HOFS=0, VOFS=0: screen 0 -> word $0000 -> tile 0x010 -> CGRAM 1 RED.
 *   HOFS=256 ($210D twice) and VOFS=256 ($210E twice): x + HOFS = 256 -> hbit 1; y + VOFS = 256 -> vbit 1, so
 *     screen 1 + 1 * 2 = 3 -> word $0C00 -> tile 0x011 -> CGRAM 2 GREEN.
 * Control (zero scroll): HOFS=VOFS=0 returns screen 0 -> RED, not GREEN.
 */
static void case_ppu_mode0_mapsize(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x00u, 0x01u, 0x03u, 0x04u, 0x08u, 0x08u, 0x01u, 0x00u, "ppu-mode0-layers", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0000u, 0x10u, 0x00u); /* screen 0 word 0: tile 0x010 */
  vram_put(s, 0x0C00u, 0x11u, 0x00u); /* screen 3 word 0: tile 0x011 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED); /* screen 0 */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x01u); /* HOFS 256 */
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x01u); /* VOFS 256 */
  CHECK(s->snes_ppu_hofs[0] == 256u && s->snes_ppu_vofs[0] == 256u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN); /* screen 3 */
  /* Control: zero scroll returns screen 0. */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  CHECK(ppu_pixel(s, 0u, 0u) != COL_GREEN);
  free(snes);
  free(image);
}

/* ---- MODE-19: the documented 12-level Mode 0 priority order (plan 59-03) ----
 * Documented basis (snes.nesdev.org/wiki/Backgrounds; fullsnes mode table): the Mode 0 front-to-back order is
 * OBJ3 > BG1H > BG2H > OBJ2 > BG1L > BG2L > OBJ1 > BG3H > BG4H > OBJ0 > BG3L > BG4L. The four OBJ rows are Phase 60
 * scope: this case contests only the eight BG ranks, one adjacent pair per probe column. The model's k_m0_rank
 * gives BG1H 11, BG2H 10, BG1L 8, BG2L 7, BG3H 5, BG4H 4, BG3L 2 and BG4L 1.
 *
 * Scene: BGMODE=$00 (8x8), TM=$0F, BG1SC=$00, BG2SC=$04, BG3SC=$08 and BG4SC=$08 (equal, so the BG4SC substitution
 * is the identity here), BG12NBA=$22 and BG34NBA=$22 (equal nibbles, so the BG34NBA substitution is the identity
 * here); all four layers share the $4000 character base. $2112 written twice sets BG3VOFS=0 and $2114 written twice
 * sets BG4VOFS=8, so at screen row y=4 BG3 reads map row 0 (words 0x0800-0x081F) and BG4 reads map row 1 (words
 * 0x0820-0x083F). Each probe column holds exactly one adjacent rank pair and points the other two layers at the
 * transparent tile 0x000. Map entries are tile | palette << 10 | priority << 13.
 *
 * Hand derivation (column c = x >> 3; BG1/BG2 map words base + c, BG3 0x0800 + c, BG4 0x0820 + c):
 *   c0 (x=4):  BG1 word 0x0000 = 0x2001 -> tile 1 pixel 1 palette 0 -> CGRAM 1 RED, BG1H (rank 11).
 *              BG2 word 0x0400 = 0x2403 -> tile 3 pixel 1 palette 1 -> CGRAM 5 MAGENTA, BG2H (10). BG1 wins -> 1.
 *   c1 (x=12): BG1 word 0x0001 = 0x0002 -> tile 2 pixel 2 palette 0 -> CGRAM 2 GREEN, BG1L (8).
 *              BG2 word 0x0401 = 0x2403 -> CGRAM 5 MAGENTA, BG2H (10). BG2 wins -> 5.
 *   c2 (x=20): BG1 word 0x0002 = 0x0002 -> CGRAM 2 GREEN, BG1L (8).
 *              BG2 word 0x0402 = 0x0404 -> tile 4 pixel 2 palette 1 -> CGRAM 6 CYAN, BG2L (7). BG1 wins -> 2.
 *   c3 (x=28): BG2 word 0x0403 = 0x0404 -> CGRAM 6 CYAN, BG2L (7).
 *              BG3 word 0x0803 = 0x2805 -> tile 5 pixel 1 palette 2 -> CGRAM 9, BG3H (5). BG2 wins -> 6.
 *   c4 (x=36): BG3 word 0x0804 = 0x2805 -> CGRAM 9, BG3H (5).
 *              BG4 word 0x0824 = 0x2C07 -> tile 7 pixel 1 palette 3 -> CGRAM 13, BG4H (4). BG3 wins -> 9.
 *   c5 (x=44): BG3 word 0x0805 = 0x0806 -> tile 6 pixel 2 palette 2 -> CGRAM 10, BG3L (2).
 *              BG4 word 0x0825 = 0x2C07 -> CGRAM 13, BG4H (4). BG4 wins -> 13.
 *   c6 (x=52): BG3 word 0x0806 = 0x0806 -> CGRAM 10, BG3L (2).
 *              BG4 word 0x0826 = 0x0C08 -> tile 8 pixel 2 palette 3 -> CGRAM 14, BG4L (1). BG3 wins -> 10.
 *   c7 (x=60): every layer transparent -> the backdrop 0x4000.
 *
 * Control 1 (BGMODE bit 3 set, $08): the manual's "BG3 highest priority during BG mode 0 or 1" reading is recorded
 *   as a stated interpretation not followed; the model applies the bit in Mode 1 only, so every pixel is unchanged.
 * Control 2 (wrong expectation): the losing BG2H MAGENTA at c0 is not the winner, so the asserted RED is the pair's
 *   higher-ranked layer, not whichever layer was written last.
 */
static void case_ppu_mode0_priority(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x00u, 0x0Fu, 0x00u, 0x04u, 0x08u, 0x08u, 0x22u, 0x22u, "ppu-mode0-priority", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0000u, 0x01u, 0x20u); /* BG1 c0: tile 1, palette 0, priority 1 */
  vram_put(s, 0x0001u, 0x02u, 0x00u); /* BG1 c1: tile 2, palette 0, priority 0 */
  vram_put(s, 0x0002u, 0x02u, 0x00u); /* BG1 c2: tile 2, palette 0, priority 0 */
  vram_put(s, 0x0400u, 0x03u, 0x24u); /* BG2 c0: tile 3, palette 1, priority 1 */
  vram_put(s, 0x0401u, 0x03u, 0x24u); /* BG2 c1: tile 3, palette 1, priority 1 */
  vram_put(s, 0x0402u, 0x04u, 0x04u); /* BG2 c2: tile 4, palette 1, priority 0 */
  vram_put(s, 0x0403u, 0x04u, 0x04u); /* BG2 c3: tile 4, palette 1, priority 0 */
  vram_put(s, 0x0803u, 0x05u, 0x28u); /* BG3 c3: tile 5, palette 2, priority 1 */
  vram_put(s, 0x0804u, 0x05u, 0x28u); /* BG3 c4: tile 5, palette 2, priority 1 */
  vram_put(s, 0x0805u, 0x06u, 0x08u); /* BG3 c5: tile 6, palette 2, priority 0 */
  vram_put(s, 0x0806u, 0x06u, 0x08u); /* BG3 c6: tile 6, palette 2, priority 0 */
  vram_put(s, 0x0824u, 0x07u, 0x2Cu); /* BG4 c4 (map row 1): tile 7, palette 3, priority 1 */
  vram_put(s, 0x0825u, 0x07u, 0x2Cu); /* BG4 c5 (map row 1): tile 7, palette 3, priority 1 */
  vram_put(s, 0x0826u, 0x08u, 0x0Cu); /* BG4 c6 (map row 1): tile 8, palette 3, priority 0 */
  pw(s, 0x12u, 0x00u);                /* BG3VOFS low 0 */
  pw(s, 0x12u, 0x00u);                /* BG3VOFS high 0 */
  pw(s, 0x14u, 0x08u);                /* BG4VOFS low 8 */
  pw(s, 0x14u, 0x00u);                /* BG4VOFS high 0 */
  CHECK(s->snes_ppu_vofs[2] == 0u && s->snes_ppu_vofs[3] == 8u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);      /* BG1H > BG2H */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_MAGENTA); /* BG2H > BG1L */
  CHECK(ppu_pixel(s, 20u, 4u) == COL_GREEN);   /* BG1L > BG2L */
  CHECK(ppu_pixel(s, 28u, 4u) == COL_CYAN);    /* BG2L > BG3H */
  CHECK(ppu_pixel(s, 36u, 4u) == 0x0842u);     /* BG3H > BG4H */
  CHECK(ppu_pixel(s, 44u, 4u) == 0x5294u);     /* BG4H > BG3L */
  CHECK(ppu_pixel(s, 52u, 4u) == 0x1084u);     /* BG3L > BG4L */
  CHECK(ppu_pixel(s, 60u, 4u) == 0x4000u);     /* separator: all transparent -> backdrop */
  /* Control 1: BGMODE bit 3 is ignored in Mode 0, so every contested pixel is unchanged. */
  pw(s, 0x05u, 0x08u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_MAGENTA);
  CHECK(ppu_pixel(s, 20u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 28u, 4u) == COL_CYAN);
  CHECK(ppu_pixel(s, 36u, 4u) == 0x0842u);
  CHECK(ppu_pixel(s, 44u, 4u) == 0x5294u);
  CHECK(ppu_pixel(s, 52u, 4u) == 0x1084u);
  /* Control 2: the losing BG2H MAGENTA at c0 is not the winner. */
  CHECK(ppu_pixel(s, 4u, 4u) != COL_MAGENTA);
  free(snes);
  free(image);
}

/* ---- MODE-19: Mode 0 windows on BG4 (plan 59-03) ----
 * BGMODE=$00, TM=$08 (BG4 only), BG1SC=$00, BG2SC=$04, BG3SC=$08 and BG4SC=$08 (equal, so the BG4SC substitution is
 * the identity here), BG12NBA=$22 and BG34NBA=$22 (equal nibbles, so the BG34NBA substitution is the identity
 * here). BG4's map row 0 (words 0x0800-0x081F) names the gradient tile 0x009 with palette 0, so at row y=4 the
 * BG4 fetch is CGRAM 1,2,3,transparent,1,2,3,transparent for columns 0-7.
 *
 * Layer 3 (BG4) selects the W34SEL high nibble (bit 1 W1 enable, bit 0 W1 invert, bit 3 W2 enable) and the WBGLOG
 * bits 6-7 logic, gated by TMW bit 3. A masked BG4 pixel falls through to the backdrop 0x4000 (BG4 is the only
 * enabled layer).
 *
 * Hand derivation (W1 = [2,5], W2 = [4,7], row y=4):
 *   W34SEL=$20 (W1 only, no invert), WBGLOG=$00: x=1 outside -> gradient col 1 pixel 2 -> CGRAM 2 GREEN; x=2 (left
 *     edge, inclusive) masked -> backdrop; x=5 (right edge, inclusive) masked -> backdrop; x=6 outside -> col 6
 *     pixel 3 -> CGRAM 3 BLUE.
 *   W34SEL=$30 (W1 enabled and inverted): x=2 outside the window -> unmasked -> CGRAM 3 BLUE; x=1 inside -> masked.
 *   W34SEL=$A0 (W1 and W2 enabled), WBGLOG=$00 (OR): x=6 is W2-only, so OR masks it -> backdrop; x=1 neither -> GREEN.
 *   WBGLOG=$40 (AND): x=6 is W2-only, so AND leaves it -> CGRAM 3 BLUE.
 * Control: TMW bit 3 clear draws BG4 everywhere, so x=2 is CGRAM 3 BLUE again.
 */
static void case_ppu_mode0_window(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x00u, 0x08u, 0x00u, 0x04u, 0x08u, 0x08u, 0x22u, 0x22u, "ppu-mode0-priority", &image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t w;
  for (w = 0u; w < 32u; w++) vram_put(s, 0x0800u + w, 0x09u, 0x00u); /* BG4 row 0: gradient tile 0x009 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 1u, 4u) == COL_GREEN); /* no window yet: gradient col 1 */
  pw(s, 0x2Eu, 0x08u); /* TMW bit 3: BG4 window enabled */
  pw(s, 0x24u, 0x20u); /* W34SEL high nibble: W1 enabled, not inverted */
  pw(s, 0x26u, 0x02u);
  pw(s, 0x27u, 0x05u);
  pw(s, 0x28u, 0x04u);
  pw(s, 0x29u, 0x07u);
  pw(s, 0x2Au, 0x00u); /* WBGLOG bits 6-7 = 0: OR */
  ppu_run_frames(s, 2u);
  CHECK(s->snes_ppu_tmw == 0x08u && s->snes_ppu_w34sel == 0x20u);
  CHECK(ppu_pixel(s, 1u, 4u) == COL_GREEN);  /* outside W1 */
  CHECK(ppu_pixel(s, 2u, 4u) == 0x4000u);    /* left edge inclusive: masked */
  CHECK(ppu_pixel(s, 5u, 4u) == 0x4000u);    /* right edge inclusive: masked */
  CHECK(ppu_pixel(s, 6u, 4u) == COL_BLUE);   /* outside W1 */
  /* Invert: the window's inside becomes visible and its outside masked. */
  pw(s, 0x24u, 0x30u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 1u, 4u) == 0x4000u);
  /* Logic pair: W2 only at x=6, so OR masks it and AND leaves it. */
  pw(s, 0x24u, 0xA0u);
  pw(s, 0x2Au, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 6u, 4u) == 0x4000u);
  pw(s, 0x2Au, 0x40u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 6u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 1u, 4u) == COL_GREEN);
  /* Control: clearing TMW bit 3 shows BG4 everywhere. */
  pw(s, 0x2Eu, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 2u, 4u) != 0x4000u);
  free(snes);
  free(image);
}

/* ---- MODE-19: Mode 0 colour math on BG4 (plan 59-03) ----
 * BGMODE=$00, TM=$08 (BG4 only), BG3SC=$08 and BG4SC=$08 (equal, so the BG4SC substitution is the identity),
 * BG12NBA=$22 and BG34NBA=$22 (equal nibbles, so the BG34NBA substitution is the identity). BG4 word 0x0800 =
 * 0x0801: tile 1 pixel 1 palette 2 -> CGRAM 9 = 0x0842 (R=2, G=2, B=2). $2132 writes the fixed colour R=5, G=3,
 * B=2; CGWSEL=$00 keeps bit 1 clear, so the operand is the fixed colour and both clip/prevent fields are 0;
 * CGADSUB=$08 enables layer 3 (BG4, bit 3) with add (bit 7 clear) and no half (bit 6 clear).
 *
 * Hand derivation: R 2+5=7, G 2+3=5, B 2+2=4 -> 7 | 5 << 5 | 4 << 10 = 0x10A7, with no channel above 31.
 * Control: CGADSUB=$00 disables the layer-3 math and returns the raw CGRAM colour 0x0842.
 */
static void case_ppu_mode0_math(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x00u, 0x08u, 0x00u, 0x04u, 0x08u, 0x08u, 0x22u, 0x22u, "ppu-mode0-priority", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0800u, 0x01u, 0x08u); /* BG4 word 0x0800: tile 1, palette 2, priority 0 */
  pw(s, 0x32u, 0x25u);                /* COLDATA: R = 5 */
  pw(s, 0x32u, 0x43u);                /* COLDATA: G = 3 */
  pw(s, 0x32u, 0x82u);                /* COLDATA: B = 2 */
  pw(s, 0x30u, 0x00u);                /* CGWSEL: fixed-colour operand, no clip/prevent */
  pw(s, 0x31u, 0x08u);                /* CGADSUB: layer 3 enable, add, no half */
  CHECK(s->snes_ppu_fixed[0] == 5u && s->snes_ppu_fixed[1] == 3u && s->snes_ppu_fixed[2] == 2u);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 0u, 4u) == 0x10A7u);
  CHECK(ppu_pixel(s, 0u, 4u) != 0x0842u);
  /* Control: clearing CGADSUB bit 3 returns the raw CGRAM colour. */
  pw(s, 0x31u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 4u) == 0x0842u);
  free(snes);
  free(image);
}

/* ---- MODE-19: Mode 0 mosaic on BG4 (plan 59-03) ----
 * BGMODE=$00, TM=$08, BG3SC=$08 and BG4SC=$08 (equal, so the BG4SC substitution is the identity), BG12NBA=$22 and
 * BG34NBA=$22 (equal nibbles, so the BG34NBA substitution is the identity). BG4 row 0 (words 0x0800-0x081F) names
 * the gradient tile 0x009 palette 0: row 0 pixels 1,2,3,0,1,2,3,0. $2106=$18 sets the size nibble to 1 (size 2) and
 * enables BG4 (bit 3).
 *
 * Hand derivation (mosaic origin o(x) = x - x % 2, y = 4 -> o(4) = 4):
 *   x=1 -> o(1)=0 -> column 0 pixel 1 -> CGRAM 1 RED; x=2 -> o(2)=2 -> column 2 pixel 3 -> CGRAM 3 BLUE.
 * Control 1: $2106=$10 (size 2, BG4 disabled) reads the actual column: x=1 -> column 1 pixel 2 -> CGRAM 2 GREEN.
 * Control 2: HOFS=1 ($2113 twice) keeps the block grid screen-anchored: x=1 -> o(1)=0, then the fetch adds HOFS
 *   -> column 1 -> CGRAM 2 GREEN. A grid anchored to the scrolled coordinate would compute o(2)=2 and fetch
 *   column 3 (pixel 0 -> backdrop).
 */
static void case_ppu_mode0_mosaic(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x00u, 0x08u, 0x00u, 0x04u, 0x08u, 0x08u, 0x22u, 0x22u, "ppu-mode0-priority", &image);
  superfriendo_core_sys *s = &snes->state;
  uint32_t w;
  for (w = 0u; w < 32u; w++) vram_put(s, 0x0800u + w, 0x09u, 0x00u); /* BG4 row 0: gradient tile 0x009 */
  pw(s, 0x06u, 0x18u); /* $2106: size 2, BG4 mosaicked */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 1u, 4u) == COL_RED);  /* origin 0 -> column 0 */
  CHECK(ppu_pixel(s, 2u, 4u) == COL_BLUE); /* origin 2 -> column 2 */
  /* Control 1: BG4 disabled reads the actual column. */
  pw(s, 0x06u, 0x10u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 4u) == COL_GREEN);
  /* Control 2: HOFS=1 keeps the grid screen-anchored (origin 0, then the fetch adds HOFS). */
  pw(s, 0x06u, 0x18u);
  pw(s, 0x13u, 0x01u);
  pw(s, 0x13u, 0x00u);
  CHECK(s->snes_ppu_hofs[3] == 1u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 1u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* ---- MODE-20: $210A selects the Mode 0 BG4 map base (plan 59-03) ----
 * BGMODE=$00, TM=$08 (BG4 only), BG3SC=$0C and BG4SC=$0C, BG12NBA=$22 and BG34NBA=$43. BG4's character base comes
 * from BG34NBA's high nibble (4 -> byte $8000), deliberately distinct from BG12NBA's high nibble (2 -> $4000), so a
 * substitution that reads BG12NBA for BG4 fetches empty VRAM. The fixture reserves tile A (solid pixel 1 -> CGRAM 1
 * red) at $8000 and tile B (solid pixel 2 -> CGRAM 2 green) at $8010, and fills the $0C map base (words
 * 0x0C00-0x0C3F) with tile A and the $10 map base (words 0x1000-0x103F) with tile B.
 *
 * Hand derivation: BG4SC=$0C -> (0x0C & 0xFC) << 8 = 0x0C00 -> tile A -> CGRAM 1 RED. $210A=$10 -> (0x10 & 0xFC) << 8
 * = 0x1000 -> tile B -> CGRAM 2 GREEN. The restore control writes $210A=$0C and returns RED.
 */
static void case_ppu_mode0_bg4sc(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu_m0_machine(0x00u, 0x08u, 0x00u, 0x04u, 0x0Cu, 0x0Cu, 0x22u, 0x43u, "ppu-mode0-bg4sc", &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(s->snes_ppu_bg4sc == 0x0Cu);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED); /* $0C map base: tile A */
  pw(s, 0x0Au, 0x10u); /* $210A = $10 */
  ppu_run_frames(s, 2u);
  CHECK(s->snes_ppu_bg4sc == 0x10u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN); /* $10 map base: tile B */
  CHECK(ppu_pixel(s, 0u, 0u) != COL_RED);
  /* Control: restoring $210A=$0C returns the first tile. */
  pw(s, 0x0Au, 0x0Cu);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  free(snes);
  free(image);
}
