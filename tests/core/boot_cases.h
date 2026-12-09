/*
 * boot_cases.h - original boot-envelope guest cases (plan 23-01; BOOT-03).
 * Included by core_tests.c only under -DXKQ_BOOT_CASES, so the required xkq-core-tests target and its
 * inventory are unchanged (the guest ROM needs the owner-local pinned cc65, which the install-free
 * required lane must not require). The guest ROMs are the generated boot fixture built by
 * checks/boot-cases.sh and passed through the XKQ_BOOT_ROM / XKQ_BOOT_WRONG_HANDSHAKE /
 * XKQ_BOOT_WRONG_UPLOAD environment variables.
 * Every expected value is a hand-derived constant (the arithmetic is in the comments) and mirrors
 * tools/boot-model.c; it is never the core's own output. Every case carries a negative control: the
 * normal case fails on each variant ROM, and each control case fails on the normal ROM
 * (checks/boot-cases.sh --control asserts exactly that).
 */

/* Load a generated boot ROM from an environment path; a stable reason when the variable is unset. */
static uint8_t *boot_load_env(const char *var, uint32_t *bytes) {
  const char *path = getenv(var);
  char full[1024];
  FILE *fp;
  long end;
  uint8_t *image;
  size_t got;
  if (path == NULL || path[0] == '\0') case_failf("boot.env %s is not set", var);
  if (path[0] == '/') snprintf(full, sizeof full, "%s", path);
  else snprintf(full, sizeof full, "%s/%s", g_root, path);
  fp = fopen(full, "rb");
  if (fp == NULL) case_failf("boot.env cannot open %s=%s", var, full);
  if (fseek(fp, 0L, SEEK_END) != 0 || (end = ftell(fp)) <= 0L || fseek(fp, 0L, SEEK_SET) != 0) {
    fclose(fp);
    case_failf("boot.env cannot size %s", full);
  }
  image = (uint8_t *)malloc((size_t)end);
  if (image == NULL) {
    fclose(fp);
    case_failf("boot.env allocation failed");
  }
  got = fread(image, 1u, (size_t)end, fp);
  if (fclose(fp) != 0 || got != (size_t)end) {
    free(image);
    case_failf("boot.env short read %s", full);
  }
  *bytes = (uint32_t)end;
  return image;
}

/* Non-mutating WRAM read through the bank-$7E mirror (never xkq_core_bus_read: this is a peek). */
static uint32_t boot_peek8(xkq_core_snes *snes, uint32_t off) {
  return XKQ_BUS_BYTE(xkq_core_bus_peek(&snes->state, 0x7E0000u | (off & 0xFFFFu)));
}
static uint32_t boot_peek16(xkq_core_snes *snes, uint32_t off) {
  return boot_peek8(snes, off) | (boot_peek8(snes, off + 1u) << 8);
}

/* Run the guest until its S0 verdict ($600D or $DEAD) appears or the watchdog expires. The guest is
 * bounded; a run past 8 frames (8 * 1364 * 262 master clocks) is a defect, never a pass. */
static void boot_run_to_verdict(const char *var, xkq_core_snes **out_snes, uint8_t **out_img) {
  uint32_t count = 0u;
  uint8_t *img = boot_load_env(var, &count);
  xkq_core_snes *snes = (xkq_core_snes *)calloc(1u, sizeof(xkq_core_snes));
  const char *refusal;
  uint64_t start;
  uint32_t verdict = 0u;
  CHECK(snes != NULL);
  CHECK(count == 32768u);
  refusal = xkq_core_snes_power_on(snes, 0x0123456789ABCDEFULL, img, count);
  if (refusal != (const char *)0) case_failf("boot image refused: %s", refusal);
  start = snes->state.clock;
  while (snes->state.clock - start < 8u * 1364u * 262u) {
    uint32_t st = xkq_core_sys_run(&snes->state, snes->state.clock + 8192u);
    if (st != XKQ_RUN_TARGET || snes->state.fault != XKQ_FAULT_NONE)
      case_failf("boot run status=%u fault=%u pc=%04x", (unsigned)st, (unsigned)snes->state.fault,
                 (unsigned)snes->state.pc);
    verdict = boot_peek16(snes, 0x1F01u);
    if (verdict == 0x600Du || verdict == 0xDEADu) break;
  }
  if (verdict != 0x600Du && verdict != 0xDEADu)
    case_failf("boot.timeout no verdict within 8 frames (clock %llu)",
               (unsigned long long)(snes->state.clock - start));
  *out_snes = snes;
  *out_img = img;
}

/* Normal ROM: the documented handshake completes and the semantic report is all-pass.
 * Hand-derived (fixtures/boot/consts.inc): version 1; verdict $600D; failure_bits 0; extended
 * magic $424F; signature $BBAA = SIG1<<8|SIG0; command $CC; index count 18 = SPC_PAYLOAD_LEN;
 * ack $5A $A5 $C3 $3C (the payload immediates); ppu_tile_result bit 0; frame-ready 1. */
static void case_boot_handshake(void) {
  xkq_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("XKQ_BOOT_ROM", &snes, &img);
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);
  CHECK(boot_peek16(snes, 0x1F40u) == 0x424Fu);
  CHECK(boot_peek16(snes, 0x1F42u) == 0xBBAAu);
  CHECK(boot_peek8(snes, 0x1F44u) == 0xCCu);
  CHECK(boot_peek8(snes, 0x1F45u) == 18u);
  CHECK(boot_peek8(snes, 0x1F46u) == 0x5Au);
  CHECK(boot_peek8(snes, 0x1F47u) == 0xA5u);
  CHECK(boot_peek8(snes, 0x1F48u) == 0xC3u);
  CHECK(boot_peek8(snes, 0x1F49u) == 0x3Cu);
  CHECK((boot_peek8(snes, 0x1F0Fu) & 1u) == 1u); /* ppu_tile_result bit 0: CGRAM readback matched */
  CHECK(boot_peek8(snes, 0x1F4Cu) == 1u);        /* frame-ready */
  CHECK(boot_peek16(snes, 0x1F4Du) == 0x0000u);  /* extended failure mirror is clean */
  free(snes);
  free(img);
}

/* Wrong-handshake control: the guest expects signature byte $AB but the port shows $AA, so the
 * signature poll times out -> verdict $DEAD, failure bit 0 only; the handshake is skipped, so the
 * observed signature and index count stay 0. */
static void case_boot_handshake_control(void) {
  xkq_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("XKQ_BOOT_WRONG_HANDSHAKE", &snes, &img);
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0xDEADu);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0001u);
  CHECK(boot_peek16(snes, 0x1F42u) == 0x0000u);
  CHECK(boot_peek8(snes, 0x1F45u) == 0u);
  free(snes);
  free(img);
}

/* Wrong-upload control: the guest writes running index + 1, the routine echoes that, and the poll for
 * the unmodified index never matches -> verdict $DEAD, failure bit 2 only. The signature and command
 * were observed before the first bad index, so they are set; the index count stays 0. */
static void case_boot_upload_control(void) {
  xkq_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("XKQ_BOOT_WRONG_UPLOAD", &snes, &img);
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0xDEADu);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0004u);
  CHECK(boot_peek16(snes, 0x1F42u) == 0xBBAAu);
  CHECK(boot_peek8(snes, 0x1F44u) == 0xCCu);
  CHECK(boot_peek8(snes, 0x1F45u) == 0u);
  free(snes);
  free(img);
}
