/*
 * ppu_fixture.h - the one generated-PPU-fixture reader and replayer (plans 58-02..60-02). Included by core_tests.c
 * after ppu_cases.h and before every case header that replays a fixture (ppu_cases_obj.h, ppu_cases_modes234.h and
 * ppu_cases_modes0.h), so the parser lives once instead of once per header.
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
