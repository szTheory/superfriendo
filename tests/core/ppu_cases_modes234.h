/*
 * ppu_cases_modes234.h - Modes 2-4 completeness diagnostics (plans 58-02/58-03/58-04; MODE-12, MODE-13, MODE-14, MODE-15, MODE-16, MODE-17).
 * Included by core_tests.c after ppu_cases_mosaic.h. Same rules as the other PPU case headers: original in-test
 * register scripts and tiles
 * (the tiles and colours come from an original generated fixture, replayed by ppu_fixture_apply), hand-derived
 * expected pixels with the arithmetic in the comments, and a control in every case that changes the input and
 * asserts the changed result for its own reason. Hardware is not tested; the evidence is model-level.
 *
 * Fixture format: tools/gen-ppu.c writes a PPU1 blob - the 4-byte magic "PPU1", u16le version 1, u16le record
 * count, then 6-byte records { kind u8 (0 = VRAM word, 1 = CGRAM entry), reserved u8 0, address u16le,
 * value u16le }. ppu_fixture_validate bounds-checks the blob (magic, version, exact length 8 + 6 * count, kind,
 * reserved byte, VRAM address 0..0x7FFF, CGRAM index 0..0xFF) and ppu_fixture_apply replays it into VRAM/CGRAM,
 * failing loudly (never skipping) on any malformed input.
 */

/* Validate one PPU1 blob. Returns 1 for a well-formed blob, else 0 with a short non-empty *why. The value field is
 * a u16 in the record format, so there is no value-range branch; the kind decides the address range. */
static int ppu_fixture_validate(const uint8_t *buf, size_t len, const char **why) {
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
static void ppu_fixture_apply(superfriendo_core_sys *s, const char *group) {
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
  if (ppu_fixture_validate(blob, (size_t)end, &why) == 0) {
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

/* A Modes 2-4 machine: BGMODE/TM, the two map bases and the character bases, then the generated fixture. */
static superfriendo_core_snes *ppu234_machine(uint32_t bgmode, uint32_t tm, uint32_t bg1sc, uint32_t bg2sc,
                                              uint32_t bg12nba, const char *group, uint8_t **image) {
  superfriendo_core_snes *snes = ppu_boot_stopped(image);
  superfriendo_core_sys *s = &snes->state;
  ppu_basic_regs(s, bgmode, tm);
  pw(s, 0x07u, bg1sc);
  pw(s, 0x08u, bg2sc);
  pw(s, 0x0Bu, bg12nba);
  ppu_fixture_apply(s, group);
  return snes;
}

/* ---- MODE-12: Mode 2 BG1 16x16 quadrants, changed size, H/V flip and the 0x400 wrap ----
 * Documented basis (snes.nesdev.org/wiki/PPU_registers; snes.nesdev.org/wiki/Backgrounds): $2105 bit 4 selects
 * 16x16 for BG1 and bit 5 for BG2 in modes 2-4 (low bits 010 = mode 2). A 16x16 map entry names the top-left 8x8
 * quadrant and includes +1 (top-right), +16 (bottom-left) and +17 (bottom-right) in tile-index space; whole-cell
 * H/V flip (bits 14/15) swaps the quadrant and then mirrors inside the 8x8; the tile index wraps modulo 0x400.
 * These are stated model rules, not hardware measurements (they mirror snes_m1_bg_pixel16).
 *
 * Scene: BGMODE=$12 (mode 2, BG1 16x16, BG2 8x8), TM=$01, BG1SC=$00 (BG1 map at word 0), BG2SC=$04, BG12NBA=$31
 * (BG1 characters at byte $2000, BG2 at $6000), all scroll zero. The fixture writes CGRAM 0-7 and the Mode 2 BG1
 * 4bpp tiles: 0x080/0x081/0x090/0x091 solid pixels 1/2/3/4 -> CGRAM 1/2/3/4 (red/green/blue/yellow), tile 0x000
 * solid pixel 5 -> CGRAM 5 (magenta), 0x00F pixel 6 -> 6 (cyan), 0x010 pixel 7 -> 7 (white), 0x3FF pixel 1 -> red.
 * BG1 map word 0 = 0x0080 (tile 0x080, palette 0), word 1 = 0x0000 (tile 0x000).
 *
 * Hand derivation (cell at map word 0; shift 4, so the local column is x & 15 and the local row y & 15; quadrant
 * qx = (x >> 3) & 1, qy = (y >> 3) & 1):
 *   (4,4): qx=0,qy=0 -> 0x080 -> pixel 1 -> CGRAM 1 RED.
 *   (12,4): qx=1,qy=0 -> 0x081 -> pixel 2 -> CGRAM 2 GREEN.
 *   (4,12): qx=0,qy=1 -> 0x090 -> pixel 3 -> CGRAM 3 BLUE.
 *   (12,12): qx=1,qy=1 -> 0x091 -> pixel 4 -> CGRAM 4 YELLOW.
 *   (7,7)=RED, (8,7)=GREEN, (7,8)=BLUE, (8,8)=YELLOW: the quadrant changes exactly between local 7 and 8.
 * Pre-fix (8x8 fetch): (12,4) reads map word 1 = tile 0 -> MAGENTA (not GREEN) and (4,12) reads map word 32
 *   (empty) -> tile 0 -> MAGENTA (not BLUE), so both named pixels fail before the 16x16 branch exists.
 * Control 1 (changed size): BGMODE=$02 clears bit 4, so BG1 is 8x8; (12,4) reads word 1 = tile 0 -> MAGENTA
 *   while (4,4) stays RED.
 * Control 2 (H flip): map word 0 = 0x4080. qx ^= 1 and col = 7 - col, so (4,4) samples the TR quadrant 0x081
 *   -> GREEN and is no longer RED.
 * Control 3 (V flip): map word 0 = 0x8080. qy ^= 1 and row = 7 - row, so (4,4) samples the BL quadrant 0x090
 *   -> BLUE.
 * Control 4 (0x400 wrap): map word 0 = 0x03FF. The quadrants are 0x3FF (RED), (0x3FF+1)&0x3FF = 0x000 (MAGENTA),
 *   (0x3FF+16)&0x3FF = 0x00F (CYAN) and (0x3FF+17)&0x3FF = 0x010 (WHITE) at the four probe points.
 * Control 5 (BG2 4bpp 16x16): BGMODE=$32 sets bit 5 for BG2 and TM=$02 selects only BG2. BG2 map words $0400 and
 *   $0401 both = 0x0200 (tile 0x200, palette 0), so the cell's quadrants 0x200/0x201/0x210/0x211 are solid pixels
 *   1/2/3/4 -> CGRAM 1/2/3/4 at the four probe points.
 * Control 6 (BG2 changed size): clear BGMODE bit 5 ($12) -> BG2 is 8x8; (12,4) reads word $0401 = tile 0x200's
 *   top-left 8x8 -> RED, not the TR quadrant GREEN.
 * Loader negative control: ppu_fixture_validate accepts a well-formed one-record blob and rejects a bad magic,
 *   version, record count, length, kind, reserved byte, VRAM address above 0x7FFF and CGRAM index above 0xFF,
 *   each with a non-empty reason, so no rejection branch is unreachable.
 */
static void case_ppu_mode2_bg16(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x12u, 0x01u, 0x00u, 0x04u, 0x31u, "ppu-modes234-bg16", &image);
  superfriendo_core_sys *s = &snes->state;
  uint8_t rec[14];
  const char *why = "";
  static const uint8_t good[14] = {'P', 'P', 'U', '1', 1u, 0u, 1u, 0u, 0u, 0u, 0x00u, 0x10u, 0xCDu, 0xABu};
  vram_put(s, 0x0000u, 0x80u, 0x00u); /* BG1 map word 0: tile 0x080 */
  vram_put(s, 0x0001u, 0x00u, 0x00u); /* BG1 map word 1: tile 0x000 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);       /* TL 0x080 */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);    /* TR 0x081 */
  CHECK(ppu_pixel(s, 4u, 12u) == COL_BLUE);     /* BL 0x090 */
  CHECK(ppu_pixel(s, 12u, 12u) == COL_YELLOW);  /* BR 0x091 */
  CHECK(ppu_pixel(s, 7u, 7u) == COL_RED && ppu_pixel(s, 8u, 7u) == COL_GREEN);
  CHECK(ppu_pixel(s, 7u, 8u) == COL_BLUE && ppu_pixel(s, 8u, 8u) == COL_YELLOW);
  /* Control 1: clear BGMODE bit 4 -> BG1 is 8x8; (12,4) reads map word 1 = tile 0 -> MAGENTA. */
  pw(s, 0x05u, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_MAGENTA);
  CHECK(ppu_pixel(s, 12u, 4u) != COL_GREEN);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  /* Control 2: restore 16x16 and set the H-flip bit -> (4,4) samples the TR quadrant 0x081 -> GREEN. */
  pw(s, 0x05u, 0x12u);
  vram_put(s, 0x0000u, 0x80u, 0x40u); /* 0x4080 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 4u, 4u) != COL_RED);
  /* Control 3: V-flip bit -> (4,4) samples the BL quadrant 0x090 -> BLUE. */
  vram_put(s, 0x0000u, 0x80u, 0x80u); /* 0x8080 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_BLUE);
  /* Control 4: base tile 0x3FF -> the quadrants wrap to 0x3FF/0x000/0x00F/0x010. */
  vram_put(s, 0x0000u, 0xFFu, 0x03u); /* 0x03FF */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);     /* 0x3FF */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_MAGENTA);/* 0x000 */
  CHECK(ppu_pixel(s, 4u, 12u) == COL_CYAN);   /* 0x00F */
  CHECK(ppu_pixel(s, 12u, 12u) == COL_WHITE); /* 0x010 */
  /* Control 5: the Mode 2/3 BG2 4bpp 16x16 path (BGMODE bit 5). */
  pw(s, 0x05u, 0x32u);
  vram_put(s, 0x0400u, 0x00u, 0x02u); /* BG2 word $0400: tile 0x200 */
  vram_put(s, 0x0401u, 0x00u, 0x02u); /* BG2 word $0401: tile 0x200 */
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);      /* TL 0x200 */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);   /* TR 0x201 */
  CHECK(ppu_pixel(s, 4u, 12u) == COL_BLUE);    /* BL 0x210 */
  CHECK(ppu_pixel(s, 12u, 12u) == COL_YELLOW); /* BR 0x211 */
  /* Control 6: clear BGMODE bit 5 -> BG2 is 8x8; (12,4) reads word $0401 = tile 0x200's top-left 8x8 -> RED. */
  pw(s, 0x05u, 0x12u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 12u, 4u) != COL_GREEN);
  /* Loader negative control: every rejection branch is exercised without a case_failf abort. */
  memcpy(rec, good, sizeof rec);
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 1);
  memcpy(rec, good, sizeof rec);
  rec[0] = 'Q';
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  rec[4] = 2u;
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  rec[6] = 2u;
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  CHECK(ppu_fixture_validate(rec, sizeof rec - 1u, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  rec[8] = 2u;
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  rec[9] = 1u;
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  rec[11] = 0x80u; /* VRAM address 0x8000 */
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  rec[8] = 1u; /* CGRAM record, index 0x0100 */
  rec[11] = 0x01u;
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 0 && why[0] != '\0');
  memcpy(rec, good, sizeof rec);
  rec[8] = 1u; /* CGRAM record, index 0xFF: the boundary is accepted */
  rec[10] = 0xFFu;
  rec[11] = 0x00u;
  CHECK(ppu_fixture_validate(rec, sizeof rec, &why) == 1);
  free(snes);
  free(image);
}

/* ---- MODE-12: Mode 3 BG1 8bpp 16x16 quadrants with the BG2 8x8 control ----
 * BGMODE=$13 (mode 3, bit 4 BG1 16x16 8bpp, bit 5 clear BG2 8x8 4bpp), TM=$01, BG1SC=$00, BG2SC=$04, BG12NBA=$30
 * (BG1 8bpp characters at byte $0000, BG2 4bpp at $6000), all scroll zero. The fixture writes the 8bpp tiles
 * 0x200/0x201/0x210/0x211 as solid pixels 1/2/3/4 -> CGRAM 1/2/3/4 and the 8x8 fallback tile 0x180 as solid
 * pixel 5 -> CGRAM 5. BG1 map word 0 = 0x0200 (tile 0x200), word 1 = 0x0180 (tile 0x180); BG2 map word $0400 =
 * 0x0200 (tile 0x200 at 4bpp).
 *
 * Hand derivation (8bpp pixel value = CGRAM index; shift 4, qx = (x >> 3) & 1, qy = (y >> 3) & 1):
 *   (4,4) TL 0x200 pixel 1 -> RED; (12,4) TR 0x201 pixel 2 -> GREEN; (4,12) BL 0x210 pixel 3 -> BLUE;
 *   (12,12) BR 0x211 pixel 4 -> YELLOW.
 * Pre-fix (8x8 fetch): (12,4) reads map word 1 = tile 0x180 pixel 5 -> MAGENTA (not GREEN) and (4,12) reads map
 *   word 32 (empty) -> tile 0 -> MAGENTA (not BLUE), so both named pixels fail before the 16x16 branch exists.
 * BG2 8x8 control (TM=$02): word $0400 tile 0x200 at 4bpp -> pixel 1 -> RED at (4,4); word $0401 is empty ->
 *   4bpp tile 0 at $6000 (the shared 8bpp fallback bytes) -> pixel 5 -> MAGENTA at (12,4).
 * Changed-size control: clear BGMODE bit 4 ($03) -> BG1 is 8x8; (12,4) reads BG1 word 1 = tile 0x180 -> MAGENTA
 *   while (4,4) stays RED.
 */
static void case_ppu_mode3_bg16(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x13u, 0x01u, 0x00u, 0x04u, 0x30u, "ppu-modes234-bg16", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0000u, 0x00u, 0x02u); /* BG1 word 0: 0x0200 */
  vram_put(s, 0x0001u, 0x80u, 0x01u); /* BG1 word 1: 0x0180 */
  vram_put(s, 0x0400u, 0x00u, 0x02u); /* BG2 word $0400: 0x0200 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);      /* TL 0x200 */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);   /* TR 0x201 */
  CHECK(ppu_pixel(s, 4u, 12u) == COL_BLUE);    /* BL 0x210 */
  CHECK(ppu_pixel(s, 12u, 12u) == COL_YELLOW); /* BR 0x211 */
  /* BG2 8x8 control. */
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_MAGENTA);
  /* Changed-size control: clear BGMODE bit 4 -> BG1 is 8x8. */
  pw(s, 0x05u, 0x03u);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_MAGENTA);
  CHECK(ppu_pixel(s, 12u, 4u) != COL_GREEN);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  free(snes);
  free(image);
}

/* ---- MODE-12: Mode 4 BG1 8bpp and BG2 2bpp 16x16 quadrants, with one changed-size control per layer ----
 * BGMODE=$34 (mode 4, bit 4 BG1 16x16 8bpp, bit 5 BG2 16x16 2bpp), TM=$01, BG1SC=$00, BG2SC=$04, BG12NBA=$30
 * (BG1 8bpp characters at byte $0000, BG2 2bpp at $6000), all scroll zero. The fixture writes the 8bpp tiles
 * 0x200/0x201/0x210/0x211 as solid pixels 1/2/3/4 and the fallback tile 0x180 as pixel 5; the 2bpp tiles
 * 0x300/0x301/0x310/0x311 as solid pixels 1/2/3/1 (2bpp has only three non-transparent values, so the
 * bottom-right quadrant repeats the top-left colour) and the fallback tile 0x100 as pixel 3. BG1 map word 0 =
 * 0x0200, word 1 = 0x0180; BG2 map word $0400 = 0x0300, word $0401 = 0x0100.
 *
 * Hand derivation (8bpp pixel = CGRAM index; 2bpp palette 0 * 4 + pixel = CGRAM pixel; qx/qy as above):
 *   BG1 (TM=$01): (4,4) TL 0x200 RED; (12,4) TR 0x201 GREEN; (4,12) BL 0x210 BLUE; (12,12) BR 0x211 YELLOW.
 *   BG2 (TM=$02): (4,4) TL 0x300 pixel 1 -> CGRAM 1 RED; (12,4) TR 0x301 pixel 2 -> GREEN; (4,12) BL 0x310
 *     pixel 3 -> BLUE; (12,12) BR 0x311 pixel 1 -> RED.
 * Pre-fix (8x8 fetch): BG1 (12,4) reads word 1 = tile 0x180 pixel 5 -> MAGENTA (not GREEN); BG2 (12,4) reads
 *   word $0401 = tile 0x100 pixel 3 -> BLUE (not GREEN), so each layer fails for its own reason.
 * BG2 changed-size control: clear BGMODE bit 5 ($14) -> BG2 is 8x8; (12,4) reads word $0401 = tile 0x100 ->
 *   BLUE while BG1's 16x16 pixel (12,4) stays GREEN.
 * BG1 changed-size control: restore bit 5 and clear bit 4 ($24) -> BG1 is 8x8; (12,4) reads word 1 = tile 0x180
 *   -> MAGENTA while BG2's 16x16 pixel (12,4) stays GREEN.
 */
static void case_ppu_mode4_bg16(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x34u, 0x01u, 0x00u, 0x04u, 0x30u, "ppu-modes234-bg16", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0000u, 0x00u, 0x02u); /* BG1 word 0: 0x0200 */
  vram_put(s, 0x0001u, 0x80u, 0x01u); /* BG1 word 1: 0x0180 */
  vram_put(s, 0x0400u, 0x00u, 0x03u); /* BG2 word $0400: 0x0300 */
  vram_put(s, 0x0401u, 0x00u, 0x01u); /* BG2 word $0401: 0x0100 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);      /* BG1 TL 0x200 */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);   /* BG1 TR 0x201 */
  CHECK(ppu_pixel(s, 4u, 12u) == COL_BLUE);    /* BG1 BL 0x210 */
  CHECK(ppu_pixel(s, 12u, 12u) == COL_YELLOW); /* BG1 BR 0x211 */
  /* BG2 2bpp 16x16 quadrants. */
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);    /* 0x300 pixel 1 */
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN); /* 0x301 pixel 2 */
  CHECK(ppu_pixel(s, 4u, 12u) == COL_BLUE);  /* 0x310 pixel 3 */
  CHECK(ppu_pixel(s, 12u, 12u) == COL_RED);  /* 0x311 pixel 1 */
  /* BG2 changed-size control: clear bit 5 -> BG2 is 8x8, BG1 stays 16x16. */
  pw(s, 0x05u, 0x14u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_BLUE);
  CHECK(ppu_pixel(s, 12u, 4u) != COL_GREEN);
  pw(s, 0x2Cu, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  /* BG1 changed-size control: restore bit 5, clear bit 4 -> BG1 is 8x8, BG2 stays 16x16. */
  pw(s, 0x05u, 0x24u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_MAGENTA);
  CHECK(ppu_pixel(s, 12u, 4u) != COL_GREEN);
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 12u, 4u) == COL_GREEN);
  free(snes);
  free(image);
}

/* ---- MODE-13: the 8x8 64x64-map probes shared by the three map64 cases ----
 * The case writes screen 0/1/2/3 word 0 (0x0000/0x0400/0x0800/0x0C00) with the depth's tiles 0/1/2/3, which are
 * solid pixels 1/2/3/4 -> CGRAM 1/2/3/4 (RED/GREEN/BLUE/YELLOW), and starts at HOFS=VOFS=0 with BG1SC=$03 (64x64:
 * hs=vs=2, extent 2 * 256 - 1 = 511 source pixels for 8x8).
 * Hand derivation (shift 3, so the screen bit is bit 8 of x+HOFS and y+VOFS; screen = hbit + vbit * hs):
 *   (0,0), HOFS 0, VOFS 0: screen 0 -> word 0x0000 -> RED.
 *   HOFS 256: x+HOFS = 256 -> bit 8 set -> screen 1 -> word 0x0400 -> GREEN.
 *   HOFS 0, VOFS 256: y+VOFS = 256 -> bit 8 set -> screen 0 + 2 = 2 -> word 0x0800 -> BLUE. The probe row stays
 *     y = 0 inside the 224-line frame; the screen row bit comes from y + VOFS.
 *   HOFS 256, VOFS 256: screen 1 + 2 = 3 -> word 0x0C00 -> YELLOW.
 * Control: BG1SC bits 1-0 cleared (32x32: hs=vs=1, extent 255); HOFS 256 wraps to 0 -> screen 0 -> RED, and the
 *   pixel is no longer YELLOW.
 */
static void ppu234_map64_probe(superfriendo_core_snes *snes) {
  superfriendo_core_sys *s = &snes->state;
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x01u); /* HOFS 256 */
  CHECK(s->snes_ppu_hofs[0] == 256u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN);
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x00u); /* HOFS 0 */
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x01u); /* VOFS 256 */
  CHECK(s->snes_ppu_vofs[0] == 256u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_BLUE);
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x01u); /* HOFS 256 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_YELLOW);
  /* Control: 32x32 map, HOFS 256 wraps to screen 0. */
  pw(s, 0x07u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  CHECK(ppu_pixel(s, 0u, 0u) != COL_YELLOW);
}

/* ---- MODE-13: Mode 2 64x64 maps, including the 16x16 doubled extent ----
 * BGMODE=$02 (8x8), TM=$01, BG1SC=$03 (64x64), BG12NBA=$31 (BG1 4bpp characters at $2000), all scroll zero. The
 * fixture writes tiles 0x100-0x103 (solid pixels 1/2/3/4 -> CGRAM 1/2/3/4). The case writes screen 0/1/2/3 word 0 =
 * 0x0100/0x0101/0x0102/0x0103. The shared probe asserts screen selection and the 32x32 control (see its comment).
 * 16x16 sub-scene: BGMODE=$12 selects BG1 16x16, so a screen covers 512x512 source pixels and BG1SC=$03 doubles the
 * extent to 2 * 512 - 1 = 1023. HOFS 512 -> x+HOFS = 512, bit 9 set -> screen 1 -> word 0x0400 = 0x0101, whose
 * top-left quadrant is tile 0x101 -> pixel 2 -> GREEN. Control: BG1SC=$00 (hs=1, extent 1 * 512 - 1 = 511) makes
 * HOFS 512 wrap to screen 0 -> word 0x0000 = 0x0100 -> RED, so the doubled extent is what selects screen 1. The
 * $210D register is 10-bit (the write handler masks with 0x3FF), so a HOFS of 1024 cannot be loaded and the
 * 1023-pixel wrap point is not reachable by a register write; this is a stated model limit of the probe.
 */
static void case_ppu_mode2_map64(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x02u, 0x01u, 0x03u, 0x04u, 0x31u, "ppu-modes234-map64", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0000u, 0x00u, 0x01u); /* screen 0 word 0: tile 0x100 */
  vram_put(s, 0x0400u, 0x01u, 0x01u); /* screen 1 word 0: tile 0x101 */
  vram_put(s, 0x0800u, 0x02u, 0x01u); /* screen 2 word 0: tile 0x102 */
  vram_put(s, 0x0C00u, 0x03u, 0x01u); /* screen 3 word 0: tile 0x103 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  ppu234_map64_probe(snes);
  /* 16x16 sub-scene: restore the 64x64 map, clear VOFS, set BG1 16x16 and HOFS 512. */
  pw(s, 0x07u, 0x03u);
  pw(s, 0x0Eu, 0x00u);
  pw(s, 0x0Eu, 0x00u); /* VOFS 0 */
  pw(s, 0x05u, 0x12u); /* BG1 16x16 */
  pw(s, 0x0Du, 0x00u);
  pw(s, 0x0Du, 0x02u); /* HOFS 512 */
  CHECK(s->snes_ppu_hofs[0] == 512u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_GREEN); /* screen 1, tile 0x101 */
  /* Control: BG1SC=$00 (32x32, extent 512) makes HOFS 512 wrap to screen 0. */
  pw(s, 0x07u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 0u, 0u) == COL_RED);
  CHECK(ppu_pixel(s, 0u, 0u) != COL_GREEN);
  free(snes);
  free(image);
}

/* ---- MODE-13: Mode 3 64x64 maps ----
 * BGMODE=$03, TM=$01, BG1SC=$03 (64x64), BG12NBA=$30 (BG1 8bpp characters at $0000). The fixture writes tiles
 * 0x200-0x203 as solid pixels 1/2/3/4 -> CGRAM 1/2/3/4. The case writes screen 0/1/2/3 word 0 =
 * 0x0200/0x0201/0x0202/0x0203; the shared probe asserts the same screen arithmetic as ppu.mode2-map64.
 */
static void case_ppu_mode3_map64(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x03u, 0x01u, 0x03u, 0x04u, 0x30u, "ppu-modes234-map64", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0000u, 0x00u, 0x02u); /* screen 0 word 0: tile 0x200 */
  vram_put(s, 0x0400u, 0x01u, 0x02u); /* screen 1 word 0: tile 0x201 */
  vram_put(s, 0x0800u, 0x02u, 0x02u); /* screen 2 word 0: tile 0x202 */
  vram_put(s, 0x0C00u, 0x03u, 0x02u); /* screen 3 word 0: tile 0x203 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  ppu234_map64_probe(snes);
  free(snes);
  free(image);
}

/* ---- MODE-13: Mode 4 64x64 maps ----
 * BGMODE=$04, TM=$01, BG1SC=$03 (64x64), BG12NBA=$30 (BG1 8bpp characters at $0000). The fixture writes tiles
 * 0x200-0x203 as solid pixels 1/2/3/4 -> CGRAM 1/2/3/4. The case writes screen 0/1/2/3 word 0 =
 * 0x0200/0x0201/0x0202/0x0203; the shared probe asserts the same screen arithmetic as ppu.mode2-map64. Mode 4's
 * BG3 offset table is the BG1 map at word 0, whose entries 0x0200-0x0203 leave bits 13/14 clear, so no OPT override
 * applies (a stated model rule).
 */
static void case_ppu_mode4_map64(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x04u, 0x01u, 0x03u, 0x04u, 0x30u, "ppu-modes234-map64", &image);
  superfriendo_core_sys *s = &snes->state;
  vram_put(s, 0x0000u, 0x00u, 0x02u); /* screen 0 word 0: tile 0x200 */
  vram_put(s, 0x0400u, 0x01u, 0x02u); /* screen 1 word 0: tile 0x201 */
  vram_put(s, 0x0800u, 0x02u, 0x02u); /* screen 2 word 0: tile 0x202 */
  vram_put(s, 0x0C00u, 0x03u, 0x02u); /* screen 3 word 0: tile 0x203 */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  ppu234_map64_probe(snes);
  free(snes);
  free(image);
}

/* Program the main-screen enable, the BG1 and BG2 horizontal scroll (write-twice latch; only one layer is enabled
 * per probe) and $2106, then lift forced blank and run two frame boundaries (a register write is visible from the
 * next line boundary, the existing model rule). */
static void ppu234_mosaic_apply(superfriendo_core_sys *s, uint32_t tm, uint32_t mosaic, uint32_t hofs) {
  pw(s, 0x2Cu, tm);
  pw(s, 0x0Du, hofs & 0xFFu);
  pw(s, 0x0Du, (hofs >> 8) & 0xFFu);
  pw(s, 0x0Fu, hofs & 0xFFu);
  pw(s, 0x0Fu, (hofs >> 8) & 0xFFu);
  pw(s, 0x06u, mosaic);
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 2u);
}

/* ---- MODE-14: Mode 2 mosaic at the screen-anchored block origin with the per-layer enable ----
 * Documented basis (snes.nesdev.org/wiki/PPU_registers; snes.nesdev.org/wiki/Backgrounds; plan 58-CONTEXT D-08):
 * $2106 bits 7-4 are the block size minus one (1 = 2x2 ... 2 = 3x3), bits 0-3 enable BG1-BG4. Modes 2-4 apply the
 * block to BG1/BG2 only. The block grid is screen-anchored at (0,0): the BG fetch is evaluated at the block origin
 * (origin = v - v % size) and the window/priority comparison stays at the actual pixel. Because the Mode 2 fetch
 * receives the origin coordinate, its OPT entry is evaluated at the mosaic-origin column: a stated model rule, and
 * the actual-pixel alternative is not tested.
 *
 * Scene: BGMODE=$02, TM=$01, BG1SC=$00, BG2SC=$04, BG12NBA=$31 (BG1 4bpp characters at $2000, BG2 4bpp at $6000),
 * all scroll zero. The fixture writes a per-pixel-column gradient tile per depth: pixel = (1 + column + row) mod 16,
 * so row 0 columns 0/1/2/3 carry pixel values 1/2/3/4 -> CGRAM 1/2/3/4 (red/green/blue/yellow). BG1 row 0 is a
 * uniform map of tile 0x100 (entry 0x0100) and BG2 row 0 of tile 0x200 (entry 0x0200); both entries leave the OPT
 * override bits 13/14 clear, so the BG3 table (BG3SC=$00, the BG1 map) never overrides here.
 *
 * Hand derivation (fetch = origin, then + HOFS; tile column = fetch & 7; row 0):
 *   $2106 = 0x11 (size 2, BG1): x=1 origin 0 -> column 0 -> pixel 1 RED; x=2 origin 2 -> column 2 -> pixel 3 BLUE.
 * Control 1 ($2106 = 0x10, BG1 disabled -> no mosaic): x=1 fetches column 1 -> pixel 2 GREEN.
 * Control 2 (per-layer, $2106 = 0x12 sets bit 1 only): TM=$02 mosaics BG2 (x=1 column 0 RED, x=2 column 2 BLUE)
 *   while TM=$01 shows BG1 unmosaicked (x=1 column 1 GREEN). The enable mutant (bit 0 for every layer) reads
 *   (0x12 & 1) = 0 and leaves BG2 unmosaicked -> x=1 GREEN, so this probe is its discriminator.
 * Control 3 (HOFS=1, $2106 = 0x11): the block grid stays screen-anchored, so x=1 keeps origin 0 and fetches
 *   source column 0 + 1 = 1 -> pixel 2 GREEN (x=2 origin 2 -> column 3 -> pixel 4 YELLOW). The origin mutant
 *   (origin(x + hofs)) computes origin(2) = 2 and then adds HOFS -> column 3 -> YELLOW at x=1, so this probe is
 *   its discriminator. */
static void case_ppu_mode2_mosaic(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x02u, 0x01u, 0x00u, 0x04u, 0x31u, "ppu-modes234-mosaic", &image);
  superfriendo_core_sys *s = &snes->state;
  ppu_map_fill(s, 0x0000u, 0x0100u, 32u); /* BG1 row 0: tile 0x100 */
  ppu_map_fill(s, 0x0400u, 0x0200u, 32u); /* BG2 row 0: tile 0x200 */
  ppu234_mosaic_apply(s, 0x01u, 0x11u, 0u);
  CHECK(s->snes_ppu_mosaic == 0x11u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);  /* origin 0 -> column 0 -> pixel 1 */
  CHECK(ppu_pixel(s, 2u, 0u) == COL_BLUE); /* origin 2 -> column 2 -> pixel 3 */
  /* Control 1: BG1 disabled -> no mosaic; x=1 fetches column 1 -> pixel 2. */
  ppu234_mosaic_apply(s, 0x01u, 0x10u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 1u, 0u) != COL_RED);
  /* Control 2: per-layer enable. Bit 1 only mosaics BG2; BG1 stays at the actual column. */
  ppu234_mosaic_apply(s, 0x02u, 0x12u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);
  CHECK(ppu_pixel(s, 2u, 0u) == COL_BLUE);
  ppu234_mosaic_apply(s, 0x01u, 0x12u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  /* Control 3: HOFS=1 keeps the block grid screen-anchored (origin 0 at x=1, fetch column 1). */
  ppu234_mosaic_apply(s, 0x01u, 0x11u, 1u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 2u, 0u) == COL_YELLOW); /* origin 2 -> fetch column 3 -> pixel 4 */
  free(snes);
  free(image);
}

/* ---- MODE-14: Mode 3 mosaic (8bpp BG1 and 4bpp BG2) with a size-3 probe ----
 * BGMODE=$03, TM=$01, BG1SC=$00, BG2SC=$04, BG12NBA=$30 (BG1 8bpp characters at $0000, BG2 4bpp at $6000). The
 * fixture's 8bpp tile 0x200 and 4bpp tile 0x200 carry the same per-pixel-column gradient (row 0 columns 0/1/2/3 ->
 * pixel 1/2/3/4 -> CGRAM 1/2/3/4). BG1 row 0 is a uniform map of 0x0200 and BG2 row 0 of 0x0200.
 *
 * Hand derivation (8bpp pixel = CGRAM index; 4bpp palette 0 * 16 + pixel = CGRAM index):
 *   $2106 = 0x11 (size 2, BG1): x=1 origin 0 -> column 0 RED; x=2 origin 2 -> column 2 BLUE.
 *   $2106 = 0x21 (size 3, BG1): x=1 origin 0 -> column 0 RED; x=3 origin 3 -> column 3 -> pixel 4 YELLOW. The size
 *     mutant (& 0x7) leaves nibble 2 as size 3, so this case does not add a kill to sys-mosaic-size.
 * Control 1 ($2106 = 0x20, BG1 disabled): x=1 fetches column 1 -> GREEN.
 * Control 2 (per-layer, $2106 = 0x12): TM=$02 mosaics BG2 (x=1 column 0 RED); TM=$01 leaves BG1 unmosaicked
 *   (x=1 column 1 GREEN).
 * Control 3 (HOFS=1, $2106 = 0x11): x=1 keeps origin 0 and fetches column 1 -> GREEN (the origin mutant fetches
 *   column 3 -> YELLOW). */
static void case_ppu_mode3_mosaic(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x03u, 0x01u, 0x00u, 0x04u, 0x30u, "ppu-modes234-mosaic", &image);
  superfriendo_core_sys *s = &snes->state;
  ppu_map_fill(s, 0x0000u, 0x0200u, 32u); /* BG1 row 0: 8bpp tile 0x200 */
  ppu_map_fill(s, 0x0400u, 0x0200u, 32u); /* BG2 row 0: 4bpp tile 0x200 */
  ppu234_mosaic_apply(s, 0x01u, 0x11u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);  /* origin 0 -> column 0 */
  CHECK(ppu_pixel(s, 2u, 0u) == COL_BLUE); /* origin 2 -> column 2 */
  /* Size 3: x=1 origin 0, x=3 origin 3. */
  ppu234_mosaic_apply(s, 0x01u, 0x21u, 0u);
  CHECK(s->snes_ppu_mosaic == 0x21u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);
  CHECK(ppu_pixel(s, 3u, 0u) == COL_YELLOW);
  /* Control 1: BG1 disabled -> no mosaic; x=1 fetches column 1. */
  ppu234_mosaic_apply(s, 0x01u, 0x20u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 1u, 0u) != COL_RED);
  /* Control 2: per-layer enable. */
  ppu234_mosaic_apply(s, 0x02u, 0x12u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);
  ppu234_mosaic_apply(s, 0x01u, 0x12u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  /* Control 3: HOFS=1 keeps the block grid screen-anchored. */
  ppu234_mosaic_apply(s, 0x01u, 0x11u, 1u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  free(snes);
  free(image);
}

/* ---- MODE-14: Mode 4 mosaic (8bpp BG1 and 2bpp BG2) with the 2bpp wrap in the HOFS control ----
 * BGMODE=$04, TM=$01, BG1SC=$00, BG2SC=$04, BG12NBA=$30 (BG1 8bpp characters at $0000, BG2 2bpp at $6000). The
 * fixture's 8bpp tile 0x200 carries the per-pixel-column gradient; the 2bpp tile 0x300 carries the same formula
 * mod 4, so row 0 columns 0/1/2/3 are pixels 1/2/3/0 -> CGRAM 1/2/3/transparent. BG1 row 0 is a uniform map of
 * 0x0200 and BG2 row 0 of 0x0300.
 *
 * Hand derivation (8bpp pixel = CGRAM index; 2bpp palette 0 * 4 + pixel = CGRAM pixel):
 *   $2106 = 0x11 (size 2, BG1): x=1 origin 0 -> column 0 RED; x=2 origin 2 -> column 2 BLUE.
 * Control 1 ($2106 = 0x10, BG1 disabled): x=1 fetches column 1 -> GREEN.
 * Control 2 (per-layer, $2106 = 0x12): TM=$02 mosaics BG2 (x=1 column 0 RED, x=2 column 2 BLUE); TM=$01 leaves
 *   BG1 unmosaicked (x=1 column 1 GREEN).
 * Control 3 (HOFS=1, $2106 = 0x11): x=1 keeps origin 0 and fetches column 1 -> GREEN (the origin mutant fetches
 *   column 3 -> YELLOW).
 * Control 4 (HOFS=1 on the 2bpp BG2 layer, $2106 = 0x12, TM=$02): x=1 fetches column 1 -> pixel 2 GREEN; the
 *   origin mutant fetches column 3 -> pixel 0, which is transparent, so the layer falls to the backdrop. */
static void case_ppu_mode4_mosaic(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x04u, 0x01u, 0x00u, 0x04u, 0x30u, "ppu-modes234-mosaic", &image);
  superfriendo_core_sys *s = &snes->state;
  ppu_map_fill(s, 0x0000u, 0x0200u, 32u); /* BG1 row 0: 8bpp tile 0x200 */
  ppu_map_fill(s, 0x0400u, 0x0300u, 32u); /* BG2 row 0: 2bpp tile 0x300 */
  ppu234_mosaic_apply(s, 0x01u, 0x11u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);  /* origin 0 -> column 0 */
  CHECK(ppu_pixel(s, 2u, 0u) == COL_BLUE); /* origin 2 -> column 2 */
  /* Control 1: BG1 disabled -> no mosaic; x=1 fetches column 1. */
  ppu234_mosaic_apply(s, 0x01u, 0x10u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 1u, 0u) != COL_RED);
  /* Control 2: per-layer enable. */
  ppu234_mosaic_apply(s, 0x02u, 0x12u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_RED);
  CHECK(ppu_pixel(s, 2u, 0u) == COL_BLUE);
  ppu234_mosaic_apply(s, 0x01u, 0x12u, 0u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  /* Control 3: HOFS=1 keeps the block grid screen-anchored. */
  ppu234_mosaic_apply(s, 0x01u, 0x11u, 1u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  /* Control 4: the same control on the 2bpp BG2 layer; column 3 there is transparent. */
  ppu234_mosaic_apply(s, 0x02u, 0x12u, 1u);
  CHECK(ppu_pixel(s, 1u, 0u) == COL_GREEN);
  free(snes);
  free(image);
}

/* ---- MODE-15: the two-rule leftmost OPT exception in Mode 2 ----
 * Documented basis (snes.nesdev.org/wiki/Offset-per-tile): the leftmost column of tiles is not affected by the
 * offsets, and the 0th entry applies instead to the second visible column. Both halves land together in
 * snes_opt_column: visible column 0 returns no override (the layer keeps its normal HOFS/VOFS) and visible column N
 * >= 1 reads table entry N - 1 + (BG3HOFS >> 3). With 16x16 cells the visible column is x >> 4 (cell-origin
 * sampling, matching the Mode 6 model rule); the per-8-pixel OPT-column alternative is not tested.
 *
 * Scene: BGMODE=$02, TM=$01, BG1SC=$00, BG2SC=$04, BG3SC=$08 (the fixture's OPT table at word $0800), BG12NBA=$31
 * (BG1 4bpp at $2000, BG2 4bpp at $6000). The fixture holds BG1 row 0 columns 0-4 = 4bpp tiles 0x200-0x204 (solid
 * pixels 1-5 -> CGRAM 1-5), BG2 row 0 columns 0-4 = tiles 0x300-0x304, and OPT entries 0 = 0x2008 (BG1 H 8),
 * 1 = 0x2010 (BG1 H 16) and 2 = 0x4008 (BG2 H 8).
 *
 * Hand derivation (visible column = x>>3; OPT index = column - 1 + (BG3HOFS>>3); BG1 fetch = x + entry value):
 *   x=4 (column 0): no override -> map col 0 -> tile 0x200 pixel 1 RED.
 *   x=8 (column 1): entry 0 -> H 8 -> xx=16 -> map col 2 -> tile 0x202 pixel 3 BLUE.
 *   x=16 (column 2): entry 1 -> H 16 -> xx=32 -> map col 4 -> tile 0x204 pixel 5 MAGENTA.
 * Control 1 (entries 0/1/2 cleared): x=8 -> map col 1 -> tile 0x201 pixel 2 GREEN; x=16 -> map col 2 -> BLUE.
 * Control 2 (BG3HOFS=8 moves the index one entry): x=8 -> entry 1 -> H 16 -> xx=24 -> map col 3 -> tile 0x203
 *   pixel 4 YELLOW; x=16 -> entry 2 is BG2 (bit 14), so no BG1 override -> map col 2 -> BLUE.
 * Control 3 (TM=$02, BG2): x=24 (column 3) -> entry 2 -> BG2 H 8 -> xx=32 -> BG2 col 4 -> tile 0x304 pixel 5
 *   MAGENTA; clearing bit 14 -> xx=24 -> col 3 -> tile 0x303 pixel 4 YELLOW. x=8 -> no BG2 override (entries 0/1
 *   are BG1) -> col 1 -> tile 0x201 pixel 2 GREEN.
 * Control 4 (16x16 sub-scene, BGMODE=$12, BG1SC=$0C): the visible column is x>>4. x=4 (column 0) -> no override ->
 *   xx=4 -> cell 0 (word $0C00, tile 0x110) local col 4 -> RED. x=24 (column 1) -> entry 0 H 8 -> xx=32 -> cell 2
 *   (word $0C02, tile 0x130) -> MAGENTA. Clearing bit 13 in entry 0 -> x=24 -> xx=24 -> cell 1 (word $0C01, tile
 *   0x120) local col 8 -> quadrant 0x121 -> YELLOW, so the override crosses the cell boundary. Words $0C03/$0C04
 *   mirror cells 1/2, so an 8x8-shift fetch reads the same entry and this case adds no kill to sys-bg-cell-shift.
 */
static void case_ppu_mode2_opt_left(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x02u, 0x01u, 0x00u, 0x04u, 0x31u, "ppu-modes234-opt-left", &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x09u, 0x08u); /* BG3 map at word $0800: the OPT table */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);      /* column 0: no override */
  CHECK(ppu_pixel(s, 8u, 4u) == COL_BLUE);     /* column 1: entry 0, H 8 */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_MAGENTA); /* column 2: entry 1, H 16 */
  /* Control 1: clear the three entries -> the layers' ordinary zero scroll. */
  vram_put(s, 0x0800u, 0x00u, 0x00u);
  vram_put(s, 0x0801u, 0x00u, 0x00u);
  vram_put(s, 0x0802u, 0x00u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_BLUE);
  /* Control 2: restore the entries and shift BG3HOFS by one entry. */
  vram_put(s, 0x0800u, 0x08u, 0x20u);
  vram_put(s, 0x0801u, 0x10u, 0x20u);
  vram_put(s, 0x0802u, 0x08u, 0x40u);
  pw(s, 0x11u, 0x08u);
  pw(s, 0x11u, 0x00u); /* BG3HOFS 8 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_BLUE);
  pw(s, 0x11u, 0x00u);
  pw(s, 0x11u, 0x00u); /* BG3HOFS 0 */
  /* Control 3: BG2 column 3 reads entry 2 (bit 14). */
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 24u, 4u) == COL_MAGENTA);
  vram_put(s, 0x0802u, 0x08u, 0x00u); /* bit 14 clear */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 24u, 4u) == COL_YELLOW);
  vram_put(s, 0x0802u, 0x08u, 0x40u); /* restore */
  /* Control 4: 16x16 cells sample the OPT column at the cell origin. */
  pw(s, 0x2Cu, 0x01u);
  pw(s, 0x05u, 0x12u); /* BGMODE: mode 2, BG1 16x16 */
  pw(s, 0x07u, 0x0Cu); /* BG1 map at word $0C00 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 24u, 4u) == COL_MAGENTA);
  vram_put(s, 0x0800u, 0x08u, 0x00u); /* bit 13 clear: no BG1 override */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 24u, 4u) == COL_YELLOW);
  free(snes);
  free(image);
}

/* ---- MODE-15: the two-rule leftmost OPT exception in Mode 4 ----
 * BGMODE=$04, TM=$01, BG1SC=$00, BG2SC=$04, BG3SC=$08, BG12NBA=$30 (BG1 8bpp at $0000, BG2 2bpp at $6000). The
 * fixture holds BG1 row 0 columns 0-4 = 8bpp tiles 0x200-0x204 (solid pixels 1-5 -> CGRAM 1-5), BG2 row 0 columns
 * 0-4 = 2bpp tiles 0x300-0x304 (pixels 1,2,3,1,3 -> CGRAM 1,2,3,1,3), and OPT entries 0 = 0x2008, 1 = 0x2010 and
 * 2 = 0x4008. Mode 4 reads one table row and bit 15 selects the axis, so all three entries are horizontal.
 *
 * Hand derivation (visible column = x>>3; OPT index = column - 1 + (BG3HOFS>>3); fetch = x + entry value):
 *   x=4 (column 0): no override -> tile 0x200 pixel 1 RED.
 *   x=8 (column 1): entry 0 -> H 8 -> xx=16 -> col 2 -> tile 0x202 pixel 3 BLUE.
 *   x=16 (column 2): entry 1 -> H 16 -> xx=32 -> col 4 -> tile 0x204 pixel 5 MAGENTA.
 * Control 1 (entries cleared): x=8 -> col 1 -> tile 0x201 pixel 2 GREEN; x=16 -> col 2 -> BLUE.
 * Control 2 (BG3HOFS=8): x=8 -> entry 1 -> H 16 -> xx=24 -> col 3 -> tile 0x203 pixel 4 YELLOW.
 * Control 3 (TM=$02, 2bpp BG2): x=24 (column 3) -> entry 2 -> BG2 H 8 -> xx=32 -> col 4 -> tile 0x304 pixel 3 ->
 *   CGRAM 3 BLUE; clearing bit 14 -> xx=24 -> col 3 -> tile 0x303 pixel 1 -> CGRAM 1 RED. x=8 -> no BG2 override
 *   (entries 0/1 are BG1) -> col 1 -> tile 0x301 pixel 2 -> CGRAM 2 GREEN.
 */
static void case_ppu_mode4_opt_left(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x04u, 0x01u, 0x00u, 0x04u, 0x30u, "ppu-modes234-opt-left", &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x09u, 0x08u); /* BG3 map at word $0800: the OPT table */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 4u, 4u) == COL_RED);      /* column 0: no override */
  CHECK(ppu_pixel(s, 8u, 4u) == COL_BLUE);     /* column 1: entry 0, H 8 */
  CHECK(ppu_pixel(s, 16u, 4u) == COL_MAGENTA); /* column 2: entry 1, H 16 */
  /* Control 1: clear the three entries -> the layers' ordinary zero scroll. */
  vram_put(s, 0x0800u, 0x00u, 0x00u);
  vram_put(s, 0x0801u, 0x00u, 0x00u);
  vram_put(s, 0x0802u, 0x00u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_BLUE);
  /* Control 2: restore the entries and shift BG3HOFS by one entry. */
  vram_put(s, 0x0800u, 0x08u, 0x20u);
  vram_put(s, 0x0801u, 0x10u, 0x20u);
  vram_put(s, 0x0802u, 0x08u, 0x40u);
  pw(s, 0x11u, 0x08u);
  pw(s, 0x11u, 0x00u); /* BG3HOFS 8 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 16u, 4u) == COL_BLUE);
  pw(s, 0x11u, 0x00u);
  pw(s, 0x11u, 0x00u); /* BG3HOFS 0 */
  /* Control 3: the 2bpp BG2 layer reads entry 2 at column 3. */
  pw(s, 0x2Cu, 0x02u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 8u, 4u) == COL_GREEN);
  CHECK(ppu_pixel(s, 24u, 4u) == COL_BLUE);
  vram_put(s, 0x0802u, 0x08u, 0x00u); /* bit 14 clear */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 24u, 4u) == COL_RED);
  free(snes);
  free(image);
}

/* ---- MODE-16: Mode 5 fixed-colour colour math on the main (odd) hires pixel ----
 * Documented basis (snes.nesdev.org/wiki/Backgrounds; snes.nesdev.org/wiki/PPU_registers; v1.13 FEATURES §1.2):
 * Mode 5 is forced hires with BG1 4bpp on the main screen and BG2 2bpp on the sub screen; model column x is hires
 * column x, the source column is x>>1, even = sub and odd = main. The documented colour-math target is the main
 * screen, and only the fixed-colour operand is to be used in Mode 5 (screen add/sub "should not be used"). The odd
 * pixel is therefore the main-screen target at the source column, mathed through snes_apply_color with the fixed
 * colour operand (CGWSEL bit 1 clear) and its per-channel add/subtract, half, clip/prevent and clamp rules; the even
 * (sub) pixel keeps the raw sub composite. The composition is done once and the math applied once, never recomposed.
 * Screen add/sub in Mode 5 is not_tested (the sources forbid it); hardware is not tested.
 *
 * Scene: BGMODE=$05, TM=$01 (BG1 main), TS=$02 (BG2 sub), BG1SC=$00, BG2SC=$04, BG12NBA=$32 (BG1 4bpp characters
 * at $4000, BG2 2bpp at $6000), all scroll zero. The fixture writes CGRAM 0-8 and the BG1 main tile 1 (solid pixel
 * 1, palette 0 -> CGRAM 1 RED) and the BG2 sub tile 1 (solid pixel 3, palette 0 -> CGRAM 3 BLUE). BG1 row 0 is a
 * uniform map of entry 0x0001 and BG2 row 0 of entry 0x0001.
 *
 * Hand derivation (odd source 1 at (3,4), even source 1 at (2,4); fixed colour (5,3,2); CGADSUB = 0x01 enables
 * layer 0 = BG1, add, no half):
 *   (3,4) odd: main composite CGRAM 1 = RED (31,0,0); (31,0,0) + (5,3,2) = (36,3,2) clamped to (31,3,2)
 *     = 31 + 3*32 + 2*1024 = 0x087F.
 *   (2,4) even: the raw sub composite = CGRAM 3 = BLUE (0x7C00), never mathed.
 * Pre-fix (Mode 6-only gate): the odd pixel is the un-mathed main composite RED, so the 0x087F assertion fails.
 * Controls: CGADSUB = 0x00 makes (3,4) the raw CGRAM 1 RED; changing the fixed green from 3 to 1 moves (3,4) by
 * exactly that operand to (31,1,2) = 0x083F; neither control moves the even (2,4) pixel. The restored state
 * re-reads (3,4) 0x087F after one extra unchanged frame (the render path is a pure function of machine state).
 */
static void case_ppu_mode5_color_math(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x05u, 0x01u, 0x00u, 0x04u, 0x32u, "ppu-mode5-math", &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x02u); /* TS: BG2 on the subscreen (the even hires pixel) */
  ppu_map_fill(s, 0x0000u, 0x0001u, 32u); /* BG1 row 0: tile 1 palette 0 (main) */
  ppu_map_fill(s, 0x0400u, 0x0001u, 32u); /* BG2 row 0: tile 1 palette 0 (sub) */
  pw(s, 0x30u, 0x00u); /* CGWSEL: fixed-colour operand, no direct colour */
  pw(s, 0x32u, 0x25u); /* fixed colour red 5 */
  pw(s, 0x32u, 0x43u); /* fixed colour green 3 */
  pw(s, 0x32u, 0x82u); /* fixed colour blue 2 */
  pw(s, 0x31u, 0x01u); /* CGADSUB: BG1 (layer 0) enable, add, no half */
  pw(s, 0x00u, 0x0Fu);
  ppu_run_frames(s, 3u);
  CHECK(ppu_pixel(s, 3u, 4u) == 0x087Fu);  /* odd main RED + (5,3,2) = (31,3,2) */
  CHECK(ppu_pixel(s, 2u, 4u) == COL_BLUE); /* even sub raw CGRAM 3 */
  /* Control: CGADSUB = 0 -> the odd pixel is the un-mathed main composite; the even pixel does not move. */
  pw(s, 0x31u, 0x00u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == COL_RED);
  CHECK(ppu_pixel(s, 2u, 4u) == COL_BLUE);
  /* Changed fixed colour: green 3 -> 1 -> the odd pixel moves by exactly that operand. */
  pw(s, 0x32u, 0x41u); /* fixed colour green 1 */
  pw(s, 0x31u, 0x01u);
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == 0x083Fu);  /* (31,0,0) + (5,1,2) = (31,1,2) */
  CHECK(ppu_pixel(s, 2u, 4u) == COL_BLUE); /* CGADSUB and the fixed colour never move the even pixel */
  /* Restore the plan's fixed colour and re-read the same pixel after one extra unchanged frame. */
  pw(s, 0x32u, 0x43u); /* fixed colour green 3 */
  ppu_run_frames(s, 2u);
  CHECK(ppu_pixel(s, 3u, 4u) == 0x087Fu);
  ppu_run_frames(s, 1u);
  CHECK(ppu_pixel(s, 3u, 4u) == 0x087Fu);
  free(snes);
  free(image);
}

/* ---- MODE-17: Mode 5 mosaic in the source-column domain ----
 * Documented basis (snes.nesdev.org/wiki/PPU_registers; snes.nesdev.org/wiki/Backgrounds; plan 58-CONTEXT D-11):
 * $2106 bits 7-4 are the block size minus one (1 = 2x2 ... 2 = 3x3), bits 0-2 enable BG1-BG3. Modes 5 and 6 are
 * forced hires: model column x is hires column x, the source column is x>>1, even = sub and odd = main. The block
 * size is in source pixels, so a size-N block is N source columns = 2N hires columns and N source lines tall, with
 * the same screen-anchored grid (origin = v - v % N) evaluated on the source column; the window gate stays at the
 * actual pixel. Mode 5 enables BG1 mosaic with bit 0 and BG2 mosaic with bit 1. OBJ is never mosaicked (no OBJ in
 * Mode 5 this phase). The hardware large-N mosaic table variant and hardware block timing are not tested.
 *
 * Scene: BGMODE=$05, TM=$01 (BG1 main), TS=$02 (BG2 sub), BG1SC=$00, BG2SC=$04, BG12NBA=$32 (BG1 4bpp characters
 * at $4000, BG2 2bpp at $6000), all scroll zero. The fixture holds one per-pixel-column gradient tile per depth:
 * 4bpp pixel = (1 + column + row) mod 16 and 2bpp pixel = (1 + column + row) mod 4. BG1 row 0 and BG2 row 0 are
 * uniform maps of entry 0x0001.
 *
 * Hand derivation (main parity odd, source = x>>1; the fetch is the block origin in the source column/row):
 *   $2106 = 0x11 (size 2, BG1): (3,0) source 1 origin (0,0) -> BG1 col 0 row 0 -> pixel 1 RED; (5,0) source 2
 *     origin (2,0) -> col 2 row 0 -> pixel 3 BLUE (the second block starts at source column 2).
 *   Vertical path: (3,3) origin row 2 -> col 0 row 2 -> pixel 3 BLUE; (3,5) origin row 4 -> col 0 row 4 -> pixel 5
 *     MAGENTA.
 * Pre-fix (fetch at the actual source column/row): (3,0) reads col 1 -> pixel 2 GREEN and (3,3) reads col 1 row 3 ->
 *   pixel 5 MAGENTA, so both named pixels fail before the source-domain origin exists.
 * Control 1 ($2106 = 0x10, BG1 disabled -> no mosaic): (3,0) fetches col 1 -> pixel 2 GREEN.
 * Control 2 ($2106 = 0x21, size 3): (3,3) origin row 3 -> col 0 row 3 -> pixel 4 YELLOW and (3,5) origin row 3 ->
 *   YELLOW, so both vertical probes fall in the first block.
 * Control 3 (BG2 sub, $2106 = 0x12 size 2 bit 1): (2,0) source 1 even origin (0,0) -> 2bpp col 0 row 0 -> pixel 1 ->
 *   CGRAM 1 RED; with $2106 = 0x10 (BG2 disabled) it fetches col 1 -> pixel 2 -> CGRAM 2 GREEN.
 */
static void case_ppu_mode5_mosaic(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x05u, 0x01u, 0x00u, 0x04u, 0x32u, "ppu-modes56-mosaic", &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x2Du, 0x02u); /* TS: BG2 on the subscreen (the even hires pixel) */
  ppu_map_fill(s, 0x0000u, 0x0001u, 32u); /* BG1 row 0: tile 1 palette 0 (main) */
  ppu_map_fill(s, 0x0400u, 0x0001u, 32u); /* BG2 row 0: tile 1 palette 0 (sub) */
  ppu234_mosaic_apply(s, 0x01u, 0x11u, 0u);
  CHECK(s->snes_ppu_mosaic == 0x11u);
  CHECK(ppu_pixel(s, 3u, 0u) == COL_RED);    /* source 1 origin 0 -> col 0 -> pixel 1 */
  CHECK(ppu_pixel(s, 5u, 0u) == COL_BLUE);   /* source 2 origin 2 -> col 2 -> pixel 3 */
  CHECK(ppu_pixel(s, 3u, 3u) == COL_BLUE);   /* origin row 2 -> col 0 row 2 -> pixel 3 */
  CHECK(ppu_pixel(s, 3u, 5u) == COL_MAGENTA); /* origin row 4 -> col 0 row 4 -> pixel 5 */
  /* Control 1: BG1 disabled -> no mosaic; (3,0) fetches the actual source column 1 -> pixel 2. */
  ppu234_mosaic_apply(s, 0x01u, 0x10u, 0u);
  CHECK(ppu_pixel(s, 3u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 3u, 0u) != COL_RED);
  /* Control 2: size 3 -> both vertical probes fall in the first block (origin row 3 -> pixel 4). */
  ppu234_mosaic_apply(s, 0x01u, 0x21u, 0u);
  CHECK(s->snes_ppu_mosaic == 0x21u);
  CHECK(ppu_pixel(s, 3u, 3u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 3u, 5u) == COL_YELLOW);
  /* Control 3: BG2 sub mosaic (bit 1). The even pixel follows the same source block. */
  ppu234_mosaic_apply(s, 0x01u, 0x12u, 0u);
  CHECK(ppu_pixel(s, 2u, 0u) == COL_RED); /* source 1 even origin 0 -> 2bpp col 0 -> pixel 1 */
  ppu234_mosaic_apply(s, 0x01u, 0x10u, 0u);
  CHECK(ppu_pixel(s, 2u, 0u) == COL_GREEN); /* BG2 disabled -> actual col 1 -> pixel 2 */
  free(snes);
  free(image);
}

/* ---- MODE-17: Mode 6 mosaic in the source-column domain ----
 * Same rule as ppu.mode5-mosaic (see its comment) with Mode 6's single BG1 layer. BGMODE=$06, TM=$01, TS=$00 (the
 * case asserts only the main/odd pixel), BG1SC=$00, BG3SC=$08 (the BG3 OPT table at word $0800 is left zero, so no
 * OPT override and the case isolates the mosaic rule), BG12NBA=$32 (BG1 4bpp characters at $4000), all scroll zero.
 * The fixture holds the same per-pixel-column 4bpp gradient tile 1; BG1 row 0 is a uniform map of entry 0x0001.
 *
 * Hand derivation (odd source = x>>1; fetch = block origin in the source column/row):
 *   $2106 = 0x11 (size 2, BG1): (3,0) source 1 origin (0,0) -> col 0 row 0 -> pixel 1 RED; (5,0) source 2 origin
 *     (2,0) -> col 2 row 0 -> pixel 3 BLUE.
 *   Vertical path: (3,3) origin row 2 -> col 0 row 2 -> pixel 3 BLUE; (3,5) origin row 4 -> col 0 row 4 -> pixel 5
 *     MAGENTA.
 * Pre-fix (fetch at the actual source column/row): (3,0) reads col 1 -> pixel 2 GREEN and (3,3) reads col 1 row 3 ->
 *   pixel 5 MAGENTA, so both named pixels fail before the source-domain origin exists.
 * Control 1 ($2106 = 0x10, BG1 disabled -> no mosaic): (3,0) fetches col 1 -> GREEN.
 * Control 2 ($2106 = 0x21, size 3): (3,3) origin row 3 -> pixel 4 YELLOW and (3,5) origin row 3 -> YELLOW.
 */
static void case_ppu_mode6_mosaic(void) {
  uint8_t *image;
  superfriendo_core_snes *snes =
      ppu234_machine(0x06u, 0x01u, 0x00u, 0x04u, 0x32u, "ppu-modes56-mosaic", &image);
  superfriendo_core_sys *s = &snes->state;
  pw(s, 0x09u, 0x08u); /* BG3 map at word $0800: the OPT table, left zero */
  ppu_map_fill(s, 0x0000u, 0x0001u, 32u); /* BG1 row 0: tile 1 palette 0 */
  ppu234_mosaic_apply(s, 0x01u, 0x11u, 0u);
  CHECK(s->snes_ppu_mosaic == 0x11u);
  CHECK(ppu_pixel(s, 3u, 0u) == COL_RED);     /* source 1 origin 0 -> col 0 -> pixel 1 */
  CHECK(ppu_pixel(s, 5u, 0u) == COL_BLUE);    /* source 2 origin 2 -> col 2 -> pixel 3 */
  CHECK(ppu_pixel(s, 3u, 3u) == COL_BLUE);    /* origin row 2 -> col 0 row 2 -> pixel 3 */
  CHECK(ppu_pixel(s, 3u, 5u) == COL_MAGENTA); /* origin row 4 -> col 0 row 4 -> pixel 5 */
  /* Control 1: BG1 disabled -> no mosaic; (3,0) fetches the actual source column 1 -> pixel 2. */
  ppu234_mosaic_apply(s, 0x01u, 0x10u, 0u);
  CHECK(ppu_pixel(s, 3u, 0u) == COL_GREEN);
  CHECK(ppu_pixel(s, 3u, 0u) != COL_RED);
  /* Control 2: size 3 -> both vertical probes fall in the first block (origin row 3 -> pixel 4). */
  ppu234_mosaic_apply(s, 0x01u, 0x21u, 0u);
  CHECK(s->snes_ppu_mosaic == 0x21u);
  CHECK(ppu_pixel(s, 3u, 3u) == COL_YELLOW);
  CHECK(ppu_pixel(s, 3u, 5u) == COL_YELLOW);
  free(snes);
  free(image);
}
