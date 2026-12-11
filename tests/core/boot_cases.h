/*
 * boot_cases.h - original boot-envelope guest cases (plan 23-01; BOOT-03).
 * Included by core_tests.c only under -DSUPERFRIENDO_BOOT_CASES, so the required superfriendo-core-tests target and its
 * inventory are unchanged (the guest ROM needs the owner-local pinned cc65, which the install-free
 * required lane must not require). The guest ROMs are the generated boot fixture built by
 * checks/boot-cases.sh and passed through the SUPERFRIENDO_BOOT_ROM / SUPERFRIENDO_BOOT_WRONG_HANDSHAKE /
 * SUPERFRIENDO_BOOT_WRONG_UPLOAD / SUPERFRIENDO_BOOT_FRAME_CONTROL / SUPERFRIENDO_BOOT_WRONG_REGISTER / SUPERFRIENDO_BOOT_TILE16 /
 * SUPERFRIENDO_BOOT_TILE16_CONTROL / SUPERFRIENDO_BOOT_MOSAIC / SUPERFRIENDO_BOOT_MOSAIC_CONTROL environment variables.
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

/* Non-mutating WRAM read through the bank-$7E mirror (never superfriendo_core_bus_read: this is a peek). */
static uint32_t boot_peek8(superfriendo_core_snes *snes, uint32_t off) {
  return SUPERFRIENDO_BUS_BYTE(superfriendo_core_bus_peek(&snes->state, 0x7E0000u | (off & 0xFFFFu)));
}
static uint32_t boot_peek16(superfriendo_core_snes *snes, uint32_t off) {
  return boot_peek8(snes, off) | (boot_peek8(snes, off + 1u) << 8);
}

/* Run the guest until its S0 verdict ($600D or $DEAD) appears or the watchdog expires. The guest is
 * bounded; a run past 8 frames (8 * 1364 * 262 master clocks) is a defect, never a pass. */
static void boot_run_to_verdict(const char *var, superfriendo_core_snes **out_snes, uint8_t **out_img) {
  uint32_t count = 0u;
  uint8_t *img = boot_load_env(var, &count);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  uint64_t start;
  uint32_t verdict = 0u;
  CHECK(snes != NULL);
  CHECK(count == 32768u);
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, img, count);
  if (refusal != (const char *)0) case_failf("boot image refused: %s", refusal);
  start = snes->state.clock;
  while (snes->state.clock - start < 8u * 1364u * 262u) {
    uint32_t st = superfriendo_core_sys_run(&snes->state, snes->state.clock + 8192u);
    if (st != SUPERFRIENDO_RUN_TARGET || snes->state.fault != SUPERFRIENDO_FAULT_NONE)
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
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_ROM", &snes, &img);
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
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_WRONG_HANDSHAKE", &snes, &img);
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
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_WRONG_UPLOAD", &snes, &img);
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0xDEADu);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0004u);
  CHECK(boot_peek16(snes, 0x1F42u) == 0xBBAAu);
  CHECK(boot_peek8(snes, 0x1F44u) == 0xCCu);
  CHECK(boot_peek8(snes, 0x1F45u) == 0u);
  free(snes);
  free(img);
}

/* Run the guest to the model-derived last static frame: video.frames = 7 (frame indices 0..6), so the
 * machine must publish its 7th frame (snes_frame_id 7). The scene is static after setup, so this frame
 * is the asserted one; an early frame would be timing-dependent. */
static void boot_run_to_last_frame(superfriendo_core_snes *snes) {
  uint32_t target = 7u;
  if (snes->state.snes_frame_id > target) case_failf("boot.frame already past frame %u", target);
  ppu_run_frames(&snes->state, target - snes->state.snes_frame_id);
  if (snes->state.snes_frame_id != target) case_failf("boot.frame stopped at frame %u", snes->state.snes_frame_id);
}

/* Normal ROM: the full Mode 1 scene on the last static frame. Hand-derived (fixtures/boot/assets.spec and
 * consts.inc), never the core's output:
 *   BG1 tile 1 palette 0 -> CGRAM 1 = (10,20,5) = 10 + 640 + 5120 = 5770 = 0x168a.
 *   BG2 tile 2 palette 0 -> CGRAM 2 = (4,6,8)   = 4 + 192 + 8192 = 8388 = 0x20c4.
 *   BG3 tile 1 palette 1 -> CGRAM 5 = (31,31,0) = 31 + 992 + 0   = 1023 = 0x03ff.
 *   OBJ pixel 1 palette 0 -> CGRAM 129 = (31,0,31) = 31 + 0 + 31744 = 31775 = 0x7c1f.
 *   backdrop CGRAM 0 = (8,16,24) = 8 + 512 + 24576 = 25096 = 0x6208.
 * Colour math adds the fixed colour (0,0,k) to BG1 only; CGWSEL $10 prevents math outside the colour
 * window W1 = [0,63]. The HDMA COLDATA gradient writes blue k = y/16 (bands 0..12), then holds 12:
 *   x=32 (inside), y=112 (k=7):  (10,20,12) = 10 + 640 + 12288 = 12938 = 0x328a
 *   x=80 (outside), y=112:        plain BG1 = 0x168a
 *   x=32, y=16  (k=1):           (10,20,6)  = 10 + 640 + 6144  = 6794  = 0x1a8a
 *   x=32, y=207 (k=12):          (10,20,17) = 10 + 640 + 17408 = 18058 = 0x468a
 *   x=32, y=223 (held k=12):     0x468a */
static void case_boot_frame(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_ROM", &snes, &img);
  boot_run_to_last_frame(snes);
  /* semantic report (fixtures/boot/consts.inc) */
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);
  CHECK((boot_peek8(snes, 0x1F0Fu) & 1u) == 1u);
  CHECK(boot_peek8(snes, 0x1F4Cu) == 1u);
  /* scene shadows at $1F50 */
  CHECK(boot_peek8(snes, 0x1F50u) == 0x01u); /* BGMODE */
  CHECK(boot_peek8(snes, 0x1F51u) == 0x00u); /* BG1SC */
  CHECK(boot_peek8(snes, 0x1F52u) == 0x04u); /* BG2SC */
  CHECK(boot_peek8(snes, 0x1F53u) == 0x08u); /* BG3SC */
  CHECK(boot_peek8(snes, 0x1F54u) == 0x32u); /* BG12NBA */
  CHECK(boot_peek8(snes, 0x1F55u) == 0x04u); /* BG34NBA */
  CHECK(boot_peek8(snes, 0x1F56u) == 0x03u); /* OBSEL */
  CHECK(boot_peek16(snes, 0x1F58u) == 0u);   /* BG1HOFS */
  CHECK(boot_peek16(snes, 0x1F62u) == 0u);   /* BG3VOFS */
  CHECK(boot_peek8(snes, 0x1F64u) == 0x10u); /* CGWSEL */
  CHECK(boot_peek8(snes, 0x1F65u) == 0x01u); /* CGADSUB */
  CHECK(boot_peek8(snes, 0x1F68u) == 0x20u); /* WOBJSEL: colour window W1 */
  CHECK(boot_peek8(snes, 0x1F69u) == 0x00u); /* WH0 = 0 */
  CHECK(boot_peek8(snes, 0x1F6Au) == 63u);   /* WH1 = 63 */
  CHECK(boot_peek8(snes, 0x1F6Fu) == 0x17u); /* TM = BG1|BG2|BG3|OBJ */
  CHECK(boot_peek8(snes, 0x1F73u) == 0x0Fu); /* INIDISP */
  CHECK(boot_peek8(snes, 0x1F74u) == 0x01u); /* HDMAEN */
  /* named pixels on the last static frame */
  CHECK(ppu_pixel(&snes->state, 32u, 112u) == 0x328Au);  /* BG1 + blue 7, inside the window */
  CHECK(ppu_pixel(&snes->state, 80u, 112u) == 0x168Au);  /* BG1 plain, outside the window */
  CHECK(ppu_pixel(&snes->state, 32u, 16u) == 0x1A8Au);   /* gradient band 1 */
  CHECK(ppu_pixel(&snes->state, 32u, 207u) == 0x468Au);  /* gradient band 12 */
  CHECK(ppu_pixel(&snes->state, 32u, 223u) == 0x468Au);  /* held last gradient value */
  CHECK(ppu_pixel(&snes->state, 128u, 112u) == 0x20C4u); /* BG2 */
  CHECK(ppu_pixel(&snes->state, 192u, 112u) == 0x03FFu); /* BG3 */
  CHECK(ppu_pixel(&snes->state, 232u, 72u) == 0x7C1Fu);  /* OBJ */
  CHECK(ppu_pixel(&snes->state, 248u, 112u) == 0x6208u); /* backdrop */
  CHECK(ppu_pixel(&snes->state, 32u, 112u) != ppu_pixel(&snes->state, 32u, 0u)); /* the gradient is real */
  free(snes);
  free(img);
}

/* Frame control: TM clears the BG2 (bit 1) and OBJ (bit 4) bits ($17 & $ED = $05), so those pixels fall
 * through to the backdrop. BG1 and BG3 are unchanged, so exactly the intended layers changed. */
static void case_boot_frame_control(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_FRAME_CONTROL", &snes, &img);
  boot_run_to_last_frame(snes);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek8(snes, 0x1F6Fu) == 0x05u); /* TM without BG2 and OBJ */
  CHECK(ppu_pixel(&snes->state, 128u, 112u) == 0x6208u); /* BG2 -> backdrop */
  CHECK(ppu_pixel(&snes->state, 232u, 72u) == 0x6208u);  /* OBJ -> backdrop */
  CHECK(ppu_pixel(&snes->state, 80u, 112u) == 0x168Au);  /* BG1 outside the window unchanged */
  CHECK(ppu_pixel(&snes->state, 32u, 112u) == 0x328Au);  /* BG1 math unchanged */
  CHECK(ppu_pixel(&snes->state, 192u, 112u) == 0x03FFu); /* BG3 unchanged */
  CHECK(ppu_pixel(&snes->state, 128u, 112u) != 0x20C4u);
  CHECK(ppu_pixel(&snes->state, 232u, 72u) != 0x7C1Fu);
  free(snes);
  free(img);
}

/* Wrong register: the control writes CGWSEL = 0 and CGADSUB = 0, so no colour math runs. The normally
 * blended band pixel is now plain BG1; the other layers are unchanged and the guest still reports pass. */
static void case_boot_wrong_register(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_WRONG_REGISTER", &snes, &img);
  boot_run_to_last_frame(snes);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek8(snes, 0x1F64u) == 0x00u); /* CGWSEL */
  CHECK(boot_peek8(snes, 0x1F65u) == 0x00u); /* CGADSUB */
  CHECK(ppu_pixel(&snes->state, 32u, 112u) == 0x168Au);  /* band pixel unblended */
  CHECK(ppu_pixel(&snes->state, 80u, 112u) == 0x168Au);  /* outside pixel unchanged */
  CHECK(ppu_pixel(&snes->state, 128u, 112u) == 0x20C4u); /* BG2 unchanged */
  CHECK(ppu_pixel(&snes->state, 32u, 112u) != 0x328Au);
  free(snes);
  free(img);
}

/* boot-tile16 (BOOT-01): the 16x16 BG1-BG3 sparse quadrant-probe scene on the last static frame.
 * Hand-derived from fixtures/boot/consts.inc and the inline art in fixtures/boot/boot-guest.s, never the
 * core's output. BGMODE $71 (mode 1 + BG1 bit 4 + BG2 bit 5 + BG3 bit 6); BG1SC $10, BG2SC $14, BG3SC $18;
 * BG12NBA $65 (BG1 chars $A000, BG2 $C000), BG34NBA $07 (BG3 chars $E000); TM $07; CGWSEL/CGADSUB/HDMAEN 0.
 * The probe base is T=2 because a blank map cell (entry 0) fetches tiles 0/1/16/17, which stay blank; the
 * probe tiles 2/3/18/19 are solid indices 1/2/3/4, so each quadrant is a plain CGRAM colour:
 *   BG1 palette 0 (4bpp): CGRAM 1..4 = 0x001f 0x03e0 0x7c00 0x03ff.
 *   BG2 palette 1 (4bpp): CGRAM 17..20 = 0x0110 0x2200 0x4008 0x4210.
 *   BG3 palette 2 (2bpp): CGRAM 9..11 = 0x0018 0x0300 0x6000; tile 19 is blank (a 2bpp tile has no index 4),
 *   so the +17 quadrant falls through to the backdrop CGRAM 0 = 0x6208. */
static void case_boot_frame_tile16(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_TILE16", &snes, &img);
  boot_run_to_last_frame(snes);
  /* semantic report (fixtures/boot/consts.inc) */
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);
  CHECK((boot_peek8(snes, 0x1F0Fu) & 1u) == 1u);
  CHECK(boot_peek8(snes, 0x1F4Cu) == 1u);
  /* 12 hand-derived quadrant pixels: stored top-left, +1, +16, +17 per layer. Checked before the
   * scene shadows so a swapped ROM fails on a pixel assertion, proving the pixels are non-vacuous. */
  CHECK(ppu_pixel(&snes->state, 0u, 0u) == 0x001Fu);  /* BG1 TL: tile 2, CGRAM 1 */
  CHECK(ppu_pixel(&snes->state, 8u, 0u) == 0x03E0u);  /* BG1 TR: tile 3, CGRAM 2 */
  CHECK(ppu_pixel(&snes->state, 0u, 8u) == 0x7C00u);  /* BG1 BL: tile 18, CGRAM 3 */
  CHECK(ppu_pixel(&snes->state, 8u, 8u) == 0x03FFu);  /* BG1 BR: tile 19, CGRAM 4 */
  CHECK(ppu_pixel(&snes->state, 32u, 0u) == 0x0110u); /* BG2 TL: tile 2, CGRAM 17 */
  CHECK(ppu_pixel(&snes->state, 40u, 0u) == 0x2200u); /* BG2 TR: tile 3, CGRAM 18 */
  CHECK(ppu_pixel(&snes->state, 32u, 8u) == 0x4008u); /* BG2 BL: tile 18, CGRAM 19 */
  CHECK(ppu_pixel(&snes->state, 40u, 8u) == 0x4210u); /* BG2 BR: tile 19, CGRAM 20 */
  CHECK(ppu_pixel(&snes->state, 64u, 0u) == 0x0018u); /* BG3 TL: tile 2, CGRAM 9 */
  CHECK(ppu_pixel(&snes->state, 72u, 0u) == 0x0300u); /* BG3 TR: tile 3, CGRAM 10 */
  CHECK(ppu_pixel(&snes->state, 64u, 8u) == 0x6000u); /* BG3 BL: tile 18, CGRAM 11 */
  CHECK(ppu_pixel(&snes->state, 72u, 8u) == 0x6208u); /* BG3 BR: tile 19 blank -> backdrop */
  /* variant scene shadows at $1F50 */
  CHECK(boot_peek8(snes, 0x1F50u) == 0x71u); /* BGMODE: BG1/BG2/BG3 all 16x16 */
  CHECK(boot_peek8(snes, 0x1F51u) == 0x10u); /* BG1SC */
  CHECK(boot_peek8(snes, 0x1F52u) == 0x14u); /* BG2SC */
  CHECK(boot_peek8(snes, 0x1F53u) == 0x18u); /* BG3SC */
  CHECK(boot_peek8(snes, 0x1F54u) == 0x65u); /* BG12NBA */
  CHECK(boot_peek8(snes, 0x1F55u) == 0x07u); /* BG34NBA */
  CHECK(boot_peek8(snes, 0x1F6Fu) == 0x07u); /* TM: BG1|BG2|BG3 */
  CHECK(boot_peek8(snes, 0x1F64u) == 0x00u); /* CGWSEL */
  CHECK(boot_peek8(snes, 0x1F65u) == 0x00u); /* CGADSUB */
  CHECK(boot_peek8(snes, 0x1F74u) == 0x00u); /* HDMAEN */
  free(snes);
  free(img);
}

/* boot-mosaic (BOOT-02): the $2106 6x6 mosaic over the scrolled BG1 stripe, on the last static frame.
 * Hand-derived from fixtures/boot/consts.inc and the inline art in fixtures/boot/boot-guest.s, never the
 * core's output. $2106 = $51 (nibble 5 -> size 6; bit 0 -> BG1 only); BG1 scroll HOFS = 3, VOFS = 2; the base
 * window W1 = [0,63] and colour math (CGWSEL $10, CGADSUB $01 add BG1, HDMA blue k = y/16) are kept; TM $17.
 * BG1 tile 1 is a vertical stripe: column c -> index [1,2,5][c % 3] -> CGRAM 1 (0x168a), 2 (0x20c4), 5 (0x03ff).
 * The grid is screen-anchored (origin = v - v % 6); the fetch is at the origin, the window/math at the actual
 * pixel; OBJ is never mosaicked. One 16x16 OBJ (priority 3, palette 0) sits at x 62..77, y 96..111. */
static void case_boot_frame_mosaic(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_MOSAIC", &snes, &img);
  boot_run_to_last_frame(snes);
  /* semantic report (fixtures/boot/consts.inc) */
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);
  CHECK((boot_peek8(snes, 0x1F0Fu) & 1u) == 1u);
  CHECK(boot_peek8(snes, 0x1F4Cu) == 1u);
  /* (1) screen-anchored origin: origin(7,0) = (6,0); fetch (9,2) -> column 1 -> stripe index 2 -> 0x20c4.
   * y=0 band 0 adds no blue. A scroll-anchored origin would fetch column 6 -> stripe index 1 -> 0x168a.
   * Checked before the scene shadows so a swapped ROM fails on a pixel assertion. */
  CHECK(ppu_pixel(&snes->state, 7u, 0u) == 0x20C4u);
  /* (2) actual-pixel window/math: origin(63)=origin(64)=60; fetch (63,110) -> stripe index 2 -> CGRAM 2.
   * x=63 inside W1 with y=112 band 7 -> (4,6,15) = 0x3cc4; x=64 outside W1 -> no math -> 0x20c4. */
  CHECK(ppu_pixel(&snes->state, 63u, 112u) == 0x3CC4u);
  CHECK(ppu_pixel(&snes->state, 64u, 112u) == 0x20C4u);
  /* (3) OBJ is never mosaicked: (63,100) is inside the sprite -> CGRAM 129 = 0x7c1f, priority 3 beats BG1.
   * The BG1 origin (60,96) is outside the sprite, so a mosaicked OBJ would show the BG origin 0x38c4. */
  CHECK(ppu_pixel(&snes->state, 63u, 100u) == 0x7C1Fu);
  /* (4) asymmetric enable: BG2 unmosaicked at x=160 (column 20 entry 0), so BG3 (column 20 tile 1 palette 1)
   * shows CGRAM 5 = 0x03ff; a mosaicked BG2 would fetch origin 156 -> column 19 -> CGRAM 2 = 0x20c4. */
  CHECK(ppu_pixel(&snes->state, 160u, 112u) == 0x03FFu);
  /* variant scene shadows at $1F50: base registers unchanged, the nonzero scroll and the raw $2106 */
  CHECK(boot_peek8(snes, 0x1F50u) == 0x01u); /* BGMODE: base mode 1, all 8x8 */
  CHECK(boot_peek8(snes, 0x1F6Fu) == 0x17u); /* TM: BG1|BG2|BG3|OBJ (unchanged base main screen) */
  CHECK(boot_peek16(snes, 0x1F58u) == 0x0003u); /* BG1HOFS = BG1HOFS_MOSAIC_VAL */
  CHECK(boot_peek16(snes, 0x1F5Au) == 0x0002u); /* BG1VOFS = BG1VOFS_MOSAIC_VAL */
  CHECK(boot_peek8(snes, 0x1F75u) == 0x51u);    /* EXT_MOSAIC = MOSAIC_VAL */
  free(snes);
  free(img);
}

/* boot-tile16-control (BOOT-03): the same sparse quadrant-probe scene with BG2's BGMODE bit 5 cleared
 * ($71 -> $51), so BG2 falls back to 8x8 while BG1 (bit 4) and BG3 (bit 6) stay 16x16. Hand-derived from
 * fixtures/boot/consts.inc and the inline art, never the core's output.
 * In 8x8 mode BG2 maps by x>>3, y>>3: the probe entry written at map (row 0, col 2) now renders at screen
 * x 16..23 (8x8 column 2), so the 16x16 probe coordinates 32..47 read unwritten map cells (entry 0 -> tile 0
 * blank -> transparent -> backdrop). BG1 and BG3 quadrants are unchanged.
 *   BG1 palette 0 (4bpp): 0x001f 0x03e0 0x7c00 0x03ff.
 *   BG3 palette 2 (2bpp): 0x0018 0x0300 0x6000; the +17 tile is blank -> backdrop 0x6208.
 *   BG2 probe coordinates 32/40 x 0/8: 8x8 map columns 4/5, rows 0/1, all entry 0 -> backdrop 0x6208. */
static void case_boot_frame_tile16_control(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_TILE16_CONTROL", &snes, &img);
  boot_run_to_last_frame(snes);
  /* semantic report (fixtures/boot/consts.inc) */
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);
  CHECK(boot_peek8(snes, 0x1F4Cu) == 1u);
  /* the BG2 probe coordinates fall to the backdrop: BG2 is 8x8, so x 32..47 reads map columns 4/5.
   * Checked before the scene shadows so a swapped ROM fails on a pixel assertion. */
  CHECK(ppu_pixel(&snes->state, 32u, 0u) == 0x6208u); /* BG2 stored TL quadrant -> backdrop */
  CHECK(ppu_pixel(&snes->state, 40u, 0u) == 0x6208u); /* BG2 +1 quadrant -> backdrop */
  CHECK(ppu_pixel(&snes->state, 32u, 8u) == 0x6208u); /* BG2 +16 quadrant -> backdrop */
  CHECK(ppu_pixel(&snes->state, 40u, 8u) == 0x6208u); /* BG2 +17 quadrant -> backdrop */
  /* BG1 and BG3 quadrants are unchanged (their 16x16 bits stay set) */
  CHECK(ppu_pixel(&snes->state, 0u, 0u) == 0x001Fu);  /* BG1 TL */
  CHECK(ppu_pixel(&snes->state, 8u, 0u) == 0x03E0u);  /* BG1 TR */
  CHECK(ppu_pixel(&snes->state, 0u, 8u) == 0x7C00u);  /* BG1 BL */
  CHECK(ppu_pixel(&snes->state, 8u, 8u) == 0x03FFu);  /* BG1 BR */
  CHECK(ppu_pixel(&snes->state, 64u, 0u) == 0x0018u); /* BG3 TL */
  CHECK(ppu_pixel(&snes->state, 72u, 0u) == 0x0300u); /* BG3 TR */
  CHECK(ppu_pixel(&snes->state, 64u, 8u) == 0x6000u); /* BG3 BL */
  CHECK(ppu_pixel(&snes->state, 72u, 8u) == 0x6208u); /* BG3 BR: blank -> backdrop */
  /* variant scene shadows: BGMODE $51 (BG2 8x8), the rest as the positive tile16 variant */
  CHECK(boot_peek8(snes, 0x1F50u) == 0x51u); /* BGMODE: BG2 bit 5 cleared */
  CHECK(boot_peek8(snes, 0x1F51u) == 0x10u); /* BG1SC */
  CHECK(boot_peek8(snes, 0x1F52u) == 0x14u); /* BG2SC */
  CHECK(boot_peek8(snes, 0x1F53u) == 0x18u); /* BG3SC */
  CHECK(boot_peek8(snes, 0x1F54u) == 0x65u); /* BG12NBA */
  CHECK(boot_peek8(snes, 0x1F55u) == 0x07u); /* BG34NBA */
  CHECK(boot_peek8(snes, 0x1F6Fu) == 0x07u); /* TM: BG1|BG2|BG3 */
  CHECK(boot_peek8(snes, 0x1F74u) == 0x00u); /* HDMAEN */
  free(snes);
  free(img);
}

/* boot-mosaic-control (BOOT-03): the same scrolled stripe scene with $2106 cleared to $00 (size nibble 0 ->
 * 1x1 identity, no layer enabled), so every BG1 pixel reads the actual-pixel stripe colour instead of the
 * block origin. Hand-derived from fixtures/boot/consts.inc and the inline art, never the core's output.
 * BG1 scroll HOFS = 3, VOFS = 2; the base window W1 = [0,63] and colour math (CGWSEL $10, CGADSUB $01 add
 * BG1, HDMA blue k = y/16) are kept; TM $17. The stripe column c -> index [1,2,5][c % 3] -> CGRAM 1 (0x168a),
 * 2 (0x20c4), 5 (0x03ff).
 *   (7,0):   actual pixel x 7 -> xx 10 -> column 2 -> index 5 -> 0x03ff (the origin fetch reads 0x20c4).
 *   (63,112): actual pixel x 63 -> xx 66 -> column 2 -> index 5 -> 0x03ff; inside W1 at band 7 adds blue 7
 *             -> (31,31,7) = 31 + 992 + 7168 = 8191 = 0x1fff.
 *   (64,112): actual pixel x 64 -> xx 67 -> column 3 -> index 1 -> 0x168a; outside W1 -> no math.
 *   (63,100): the 16x16 OBJ is never mosaicked -> CGRAM 129 = 0x7c1f (unchanged).
 *   (160,112): BG2/BG3 are unmosaicked -> BG3 CGRAM 5 = 0x03ff (unchanged). */
static void case_boot_frame_mosaic_control(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_MOSAIC_CONTROL", &snes, &img);
  boot_run_to_last_frame(snes);
  /* semantic report (fixtures/boot/consts.inc) */
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);
  CHECK(boot_peek8(snes, 0x1F4Cu) == 1u);
  /* the BG1 origin probe now reads the actual-pixel stripe colour, not the origin colour. Checked
   * before the scene shadows so a swapped ROM fails on a pixel assertion. */
  CHECK(ppu_pixel(&snes->state, 7u, 0u) == 0x03FFu);
  CHECK(ppu_pixel(&snes->state, 7u, 0u) != 0x20C4u);
  /* the window/math decision is still evaluated at the actual pixel */
  CHECK(ppu_pixel(&snes->state, 63u, 112u) == 0x1FFFu);
  CHECK(ppu_pixel(&snes->state, 64u, 112u) == 0x168Au);
  /* the OBJ and the unmosaicked BG3 probe are unchanged */
  CHECK(ppu_pixel(&snes->state, 63u, 100u) == 0x7C1Fu);
  CHECK(ppu_pixel(&snes->state, 160u, 112u) == 0x03FFu);
  /* variant scene shadows: base registers, the nonzero scroll, and the cleared raw $2106 */
  CHECK(boot_peek8(snes, 0x1F50u) == 0x01u);     /* BGMODE: base mode 1, all 8x8 */
  CHECK(boot_peek8(snes, 0x1F6Fu) == 0x17u);     /* TM: BG1|BG2|BG3|OBJ */
  CHECK(boot_peek16(snes, 0x1F58u) == 0x0003u);  /* BG1HOFS = BG1HOFS_MOSAIC_VAL */
  CHECK(boot_peek16(snes, 0x1F5Au) == 0x0002u);  /* BG1VOFS = BG1VOFS_MOSAIC_VAL */
  CHECK(boot_peek8(snes, 0x1F75u) == 0x00u);     /* EXT_MOSAIC = MOSAIC_CONTROL_VAL */
  free(snes);
  free(img);
}
