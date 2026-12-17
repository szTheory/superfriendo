/*
 * ppu_cases_modes234.h - Modes 2-4 completeness diagnostics (plan 58-02; MODE-12, MODE-13). Included by core_tests.c
 * after ppu_cases_mosaic.h. Same rules as the other PPU case headers: original in-test register scripts and tiles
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
