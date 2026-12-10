/*
 * boot_live_cases.h - original live-guest cases (plan 32-01; GUEST-01/02/04).
 * Included by core_tests.c only under -DXKQ_BOOT_CASES, after boot_cases.h so its static helpers
 * (boot_load_env, boot_peek8/16, ppu_pixel, ppu_run_frames) are reusable. The live ROMs are built by
 * checks/boot-cases.sh and passed through XKQ_BOOT_LIVE / XKQ_BOOT_LIVE_CONTROL.
 *
 * Measured timing (see fixtures/boot/inputs.spec): the live setup runs inside the initial partial field, so
 * the guest's frame 0 is the first completed field the core publishes (snes_frame_id 1; the replay's 0-based
 * video.f index is this value minus 1). A vblank OAM/CGRAM/shadow write lands after the field it interrupts
 * has already rendered, so a published frame's pixels reflect the guest state two frames back while its WRAM
 * shadow already shows the state one frame back. The colour assertion below uses the measured pixel pair
 * (BOOT_LIVE_FIRST_VIDEO_FRAME + 16 / + 17), not the pre-measurement +15 / +16 assumption.
 *
 * Every expected value is hand-derived from fixtures/boot/consts.inc and the inline art in
 * fixtures/boot/boot-guest.s, never the core's output. Each case has a non-vacuous swapped-ROM control
 * (checks/boot-cases.sh --control): the live cases fail on the control and base ROMs, and the control case
 * fails on the live ROM.
 */

#define BOOT_LIVE_FIRST_VIDEO_FRAME 1u

/* Advance forward to a completed-field index (snes_frame_id). Forward-only: every frame-indexed assertion
 * must run in non-decreasing order. */
static void boot_run_to_frame(xkq_core_snes *snes, uint32_t target) {
  if (snes->state.snes_frame_id > target) case_failf("boot.live already past frame %u", target);
  ppu_run_frames(&snes->state, target - snes->state.snes_frame_id);
  if (snes->state.snes_frame_id != target) case_failf("boot.live stopped at frame %u", snes->state.snes_frame_id);
}

/* Load and power on a live ROM without running to the verdict, so frame 0 (before the first completed field)
 * is observable. Mirrors boot_run_to_verdict's validation. */
static void boot_live_power_on(const char *var, xkq_core_snes **out_snes, uint8_t **out_img) {
  uint32_t count = 0u;
  uint8_t *img = boot_load_env(var, &count);
  xkq_core_snes *snes = (xkq_core_snes *)calloc(1u, sizeof(xkq_core_snes));
  const char *refusal;
  CHECK(snes != NULL);
  CHECK(count == 32768u);
  refusal = xkq_core_snes_power_on(snes, 0x0123456789ABCDEFULL, img, count);
  if (refusal != (const char *)0) case_failf("boot.live image refused: %s", refusal);
  *out_snes = snes;
  *out_img = img;
}

/* Does any visible pixel hold one of the four LIVE_COLOUR_* values? */
static int boot_live_has_table_colour(const xkq_core_snes *snes) {
  uint32_t x, y;
  for (y = 0u; y < XKQ_SNES_VISIBLE_HEIGHT; y++) {
    for (x = 0u; x < XKQ_SNES_VISIBLE_WIDTH; x++) {
      uint32_t c = ppu_pixel(&snes->state, x, y);
      if (c == 0x7C1Fu || c == 0x7FE0u || c == 0x7FFFu || c == 0x001Fu) return 1;
    }
  }
  return 0;
}

/* boot-live: the shared 16-byte report is unchanged and the 24-byte shadow at $1F40 is written every frame.
 * At BOOT_LIVE_FIRST_VIDEO_FRAME + 7 the guest has advanced 7 vblank edges: shadow frame 7, x = (7 & 63)*4 =
 * 28, y = LIVE_OBJ_Y = 63, phase = 7 >> 4 = 0. */
static void case_boot_live_report(void) {
  xkq_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("XKQ_BOOT_LIVE", &snes, &img);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 7u);
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);          /* report version unchanged */
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);    /* verdict pass */
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);    /* failure bits */
  CHECK((boot_peek8(snes, 0x1F0Fu) & 1u) == 1u);   /* ppu_tile_result bit 0 */
  CHECK(boot_peek16(snes, 0x1F0Bu) == 0u);         /* nmi_count 0: no NMI */
  /* shadow $1F40: u32 frame, u16 x, u16 y, u16 phase (little-endian) */
  CHECK(boot_peek8(snes, 0x1F40u) == 7u);
  CHECK(boot_peek8(snes, 0x1F41u) == 0u);
  CHECK(boot_peek8(snes, 0x1F42u) == 0u);
  CHECK(boot_peek8(snes, 0x1F43u) == 0u);
  CHECK(boot_peek16(snes, 0x1F44u) == 28u);        /* x = (7 & 63) * 4 */
  CHECK(boot_peek16(snes, 0x1F46u) == 63u);        /* y = LIVE_OBJ_Y */
  CHECK(boot_peek16(snes, 0x1F48u) == 0u);         /* phase = 7 >> 4 */
  free(snes);
  free(img);
}

/* boot-live: frame-synced motion and the four-entry colour cycle. Hand-derived:
 *   frame 0 (before the first completed field): no LIVE_COLOUR_* pixel anywhere.
 *   BOOT_LIVE_FIRST_VIDEO_FRAME: object x 0 -> pixel (0+8, 63+1+8) = (8,72) is CGRAM 129 = LIVE_COLOUR_0
 *     ($7c1f), shadow frame 0 / x 0.
 *   +7 / +8: shadow x 28 / 32 -> differs by LIVE_PIXEL_STEP = 4.
 *   +15: shadow frame 15, phase 0; pixel (60+8, 72) = (68,72) is colour 0.
 *   +16: shadow frame 16, phase 1; the published pixels still show the previous field's colour 0 at (72,72)
 *     because the vblank CGRAM write lands after that field rendered.
 *   +17: pixels now show colour 1 ($7fe0) at (72,72), so the cycle is real and not a static colour. */
static void case_boot_live_frame(void) {
  xkq_core_snes *snes;
  uint8_t *img;
  uint32_t x7, x8;
  boot_live_power_on("XKQ_BOOT_LIVE", &snes, &img);
  /* frame 0: nothing displayed yet, so no table colour */
  boot_run_to_frame(snes, 0u);
  CHECK(!boot_live_has_table_colour(snes));
  /* first completed field: guest frame 0, object at x 0, colour 0 */
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME);
  CHECK(ppu_pixel(&snes->state, 8u, 72u) == 0x7C1Fu);
  CHECK(boot_peek8(snes, 0x1F40u) == 0u);
  CHECK(boot_peek16(snes, 0x1F44u) == 0u);
  /* +7 / +8: the shadow x advances by exactly LIVE_PIXEL_STEP */
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 7u);
  x7 = boot_peek16(snes, 0x1F44u);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 8u);
  x8 = boot_peek16(snes, 0x1F44u);
  CHECK(x7 == 28u);
  CHECK(x8 == 32u);
  CHECK(x8 - x7 == 4u);
  /* colour cycle: colour 0 then colour 1 one published frame later */
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 15u);
  CHECK(boot_peek16(snes, 0x1F48u) == 0u);         /* shadow phase 0 */
  CHECK(ppu_pixel(&snes->state, 68u, 72u) == 0x7C1Fu);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 16u);
  CHECK(boot_peek16(snes, 0x1F48u) == 1u);         /* shadow phase 1 */
  CHECK(ppu_pixel(&snes->state, 72u, 72u) == 0x7C1Fu);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 17u);
  CHECK(ppu_pixel(&snes->state, 72u, 72u) == 0x7FE0u);
  CHECK(ppu_pixel(&snes->state, 72u, 72u) != 0x7C1Fu);
  free(snes);
  free(img);
}

/* boot-live-control: the same scene static and muted. The initial shadow (frame 0, x 0, phase 0, the muted
 * LIVE_CONTROL_* sound values, pad 0) is the final state, and two consecutive video frames are byte-identical
 * over the 16x16 object band (rows 64..79, columns 0..15). The shadow asserts LIVE_CONTROL_*, not LIVE_*, so
 * Plan 04 can change the live DSP values without breaking this case. */
static void case_boot_live_frame_control(void) {
  xkq_core_snes *snes;
  uint8_t *img;
  uint8_t band[16][32];
  uint32_t r, c;
  boot_run_to_verdict("XKQ_BOOT_LIVE_CONTROL", &snes, &img);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 9u);
  /* the object is rendered (colour 0) and the band is captured at the first of two frames */
  CHECK(ppu_pixel(&snes->state, 8u, 72u) == 0x7C1Fu);
  for (r = 0u; r < 16u; r++) {
    for (c = 0u; c < 16u; c++) {
      uint32_t p = ppu_pixel(&snes->state, c, 64u + r);
      band[r][c * 2u] = (uint8_t)(p & 0xFFu);
      band[r][c * 2u + 1u] = (uint8_t)(p >> 8);
    }
  }
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 10u);
  for (r = 0u; r < 16u; r++) {
    uint8_t row[32];
    for (c = 0u; c < 16u; c++) {
      uint32_t p = ppu_pixel(&snes->state, c, 64u + r);
      row[c * 2u] = (uint8_t)(p & 0xFFu);
      row[c * 2u + 1u] = (uint8_t)(p >> 8);
    }
    CHECK(memcmp(band[r], row, sizeof row) == 0);
  }
  /* the shared report is still all-pass */
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);
  /* shadow $1F40: static frame 0, x 0, y 63, phase 0, muted control sound values, zero pad */
  CHECK(boot_peek8(snes, 0x1F40u) == 0u);
  CHECK(boot_peek8(snes, 0x1F41u) == 0u);
  CHECK(boot_peek8(snes, 0x1F42u) == 0u);
  CHECK(boot_peek8(snes, 0x1F43u) == 0u);
  CHECK(boot_peek16(snes, 0x1F44u) == 0u);
  CHECK(boot_peek16(snes, 0x1F46u) == 63u);
  CHECK(boot_peek16(snes, 0x1F48u) == 0u);
  CHECK(boot_peek8(snes, 0x1F4Au) == 0xE0u);       /* LIVE_CONTROL_FLG */
  CHECK(boot_peek8(snes, 0x1F4Bu) == 0x00u);       /* LIVE_CONTROL_DIR */
  CHECK(boot_peek8(snes, 0x1F4Cu) == 0x00u);       /* LIVE_CONTROL_MVOL */
  CHECK(boot_peek16(snes, 0x1F4Du) == 0u);         /* LIVE_CONTROL_PITCH */
  CHECK(boot_peek8(snes, 0x1F4Fu) == 0x00u);       /* LIVE_CONTROL_NOTE */
  CHECK(boot_peek16(snes, 0x1F50u) == 0u);         /* LIVE_CONTROL_KON_COUNT */
  CHECK(boot_peek16(snes, 0x1F52u) == 0u);         /* LIVE_CONTROL_KOFF_COUNT */
  CHECK(boot_peek16(snes, 0x1F54u) == 0u);         /* pad */
  CHECK(boot_peek16(snes, 0x1F56u) == 0u);
  free(snes);
  free(img);
}
