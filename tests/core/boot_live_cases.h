/*
 * boot_live_cases.h - original live-guest cases (plan 32-01; GUEST-01/02/04).
 * Included by core_tests.c only under -DSUPERFRIENDO_BOOT_CASES, after boot_cases.h so its static helpers
 * (boot_load_env, boot_peek8/16, ppu_pixel, ppu_run_frames) are reusable. The live ROMs are built by
 * checks/boot-cases.sh and passed through SUPERFRIENDO_BOOT_LIVE / SUPERFRIENDO_BOOT_LIVE_CONTROL.
 *
 * Measured timing (see fixtures/boot/inputs.spec): the 137-byte DSP-driver upload (Plan 04) extends the
 * handshake, so the first table-colour field is snes_frame_id 3 (LIVE_FIRST_VIDEO_FRAME). On the built ROM
 * the WRAM shadow is snes_frame_id - 1 and a vblank OAM/CGRAM/shadow write lands after the field it
 * interrupts has rendered, so a published frame's pixels reflect the guest state one frame further back
 * than its shadow. The cases below are derived from that measured mapping (shadow = N - 1, pixels = N - 2).
 *
 * Every expected value is hand-derived from fixtures/boot/consts.inc and the inline art in
 * fixtures/boot/boot-guest.s, never the core's output. Each case has a non-vacuous swapped-ROM control
 * (checks/boot-cases.sh --control): the live cases fail on the control and base ROMs, and the control case
 * fails on the live ROM.
 */

#define BOOT_LIVE_FIRST_VIDEO_FRAME 3u

/* Advance forward to a completed-field index (snes_frame_id). Forward-only: every frame-indexed assertion
 * must run in non-decreasing order. */
static void boot_run_to_frame(superfriendo_core_snes *snes, uint32_t target) {
  if (snes->state.snes_frame_id > target) case_failf("boot.live already past frame %u", target);
  ppu_run_frames(&snes->state, target - snes->state.snes_frame_id);
  if (snes->state.snes_frame_id != target) case_failf("boot.live stopped at frame %u", snes->state.snes_frame_id);
}

/* Load and power on a live ROM without running to the verdict, so frame 0 (before the first completed field)
 * is observable. Mirrors boot_run_to_verdict's validation. */
static void boot_live_power_on(const char *var, superfriendo_core_snes **out_snes, uint8_t **out_img) {
  uint32_t count = 0u;
  uint8_t *img = boot_load_env(var, &count);
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  CHECK(snes != NULL);
  CHECK(count == 32768u);
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, img, count);
  if (refusal != (const char *)0) case_failf("boot.live image refused: %s", refusal);
  *out_snes = snes;
  *out_img = img;
}

/* Does any visible pixel hold one of the four LIVE_COLOUR_* values? */
static int boot_live_has_table_colour(const superfriendo_core_snes *snes) {
  uint32_t x, y;
  for (y = 0u; y < SUPERFRIENDO_SNES_VISIBLE_HEIGHT; y++) {
    for (x = 0u; x < SUPERFRIENDO_SNES_VISIBLE_WIDTH; x++) {
      uint32_t c = ppu_pixel(&snes->state, x, y);
      if (c == 0x7C1Fu || c == 0x7FE0u || c == 0x7FFFu || c == 0x001Fu) return 1;
    }
  }
  return 0;
}

/* boot-live: the shared 16-byte report is unchanged and the 24-byte shadow at $1F40 is written every frame.
 * Measured on the sound-enabled ROM (Plan 04): the shadow frame is snes_frame_id - 1 (the first table-colour
 * field is snes_frame_id 3 and its shadow already reads 2), so at BOOT_LIVE_FIRST_VIDEO_FRAME + 7 the guest
 * has advanced to shadow frame 9: x = (9 & 63) * 4 = 36, y = LIVE_OBJ_Y = 63, phase = 9 >> 4 = 0. */
static void case_boot_live_report(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_LIVE", &snes, &img);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 7u);
  CHECK(boot_peek8(snes, 0x1F00u) == 1u);          /* report version unchanged */
  CHECK(boot_peek16(snes, 0x1F01u) == 0x600Du);    /* verdict pass */
  CHECK(boot_peek16(snes, 0x1F03u) == 0x0000u);    /* failure bits */
  CHECK((boot_peek8(snes, 0x1F0Fu) & 1u) == 1u);   /* ppu_tile_result bit 0 */
  CHECK(boot_peek16(snes, 0x1F0Bu) == 0u);         /* nmi_count 0: no NMI */
  /* shadow $1F40: u32 frame, u16 x, u16 y, u16 phase (little-endian) */
  CHECK(boot_peek8(snes, 0x1F40u) == 9u);
  CHECK(boot_peek8(snes, 0x1F41u) == 0u);
  CHECK(boot_peek8(snes, 0x1F42u) == 0u);
  CHECK(boot_peek8(snes, 0x1F43u) == 0u);
  CHECK(boot_peek16(snes, 0x1F44u) == 36u);        /* x = (9 & 63) * 4 */
  CHECK(boot_peek16(snes, 0x1F46u) == 63u);        /* y = LIVE_OBJ_Y */
  CHECK(boot_peek16(snes, 0x1F48u) == 0u);         /* phase = 9 >> 4 */
  free(snes);
  free(img);
}

/* boot-live: frame-synced motion and the four-entry colour cycle. Measured on the sound-enabled ROM (Plan 04):
 * the WRAM shadow is snes_frame_id - 1 and the published pixels lag one more field, so at snes_frame_id N the
 * pixels show guest frame N-2. Hand-derived from that mapping:
 *   frame 0: no table colour anywhere.
 *   BOOT_LIVE_FIRST_VIDEO_FRAME (N=3): pixels show guest 1 (x 4, spans 4..19, colour 0), so pixel (8,72) is
 *     LIVE_COLOUR_0; the shadow already reads frame 2 / x 8.
 *   N=FIRST+7 (10) / +8 (11): shadow x 36 / 40, differing by LIVE_PIXEL_STEP = 4.
 *   N=FIRST+14 (17): shadow phase 1 (guest 16), but the published pixels still show guest 15 (x 60, colour 0)
 *     at (72,72) because the vblank CGRAM write lands after that field rendered.
 *   N=FIRST+15 (18): pixels now show guest 16 (x 64, colour 1, $7fe0) at (72,72), so the cycle is real. */
static void case_boot_live_frame(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  uint32_t x7, x8;
  boot_live_power_on("SUPERFRIENDO_BOOT_LIVE", &snes, &img);
  /* frame 0: nothing displayed yet, so no table colour */
  boot_run_to_frame(snes, 0u);
  CHECK(!boot_live_has_table_colour(snes));
  /* first table-colour field: pixels show guest 1 at x 4 (spans 4..19), shadow frame 2 / x 8 */
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME);
  CHECK(ppu_pixel(&snes->state, 8u, 72u) == 0x7C1Fu);
  CHECK(boot_peek8(snes, 0x1F40u) == 2u);
  CHECK(boot_peek16(snes, 0x1F44u) == 8u);
  /* +7 / +8: the shadow x advances by exactly LIVE_PIXEL_STEP */
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 7u);
  x7 = boot_peek16(snes, 0x1F44u);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 8u);
  x8 = boot_peek16(snes, 0x1F44u);
  CHECK(x7 == 36u);
  CHECK(x8 == 40u);
  CHECK(x8 - x7 == 4u);
  /* colour cycle: the shadow phase turns at N=17 while the pixels still show colour 0, then colour 1 at N=18 */
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 14u);
  CHECK(boot_peek16(snes, 0x1F48u) == 1u);         /* shadow phase 1 (guest 16) */
  CHECK(ppu_pixel(&snes->state, 72u, 72u) == 0x7C1Fu);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 15u);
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
  superfriendo_core_snes *snes;
  uint8_t *img;
  uint8_t band[16][32];
  uint32_t r, c;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_LIVE_CONTROL", &snes, &img);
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

/* boot-live: the original SPC700 DSP driver's effect (GUEST-03/GUEST-05 audio half). Hand-derived from
 * fixtures/boot/consts.inc: FLG $20 (mute clear), DIR $02, MVOL $40, VOLL $7F, SRCN $1F, pitch $0385,
 * ADSR1 $FF, ADSR2 $E0, GAIN $00, one KON; the live shadow reports the same values. The control ROM keeps
 * the muted $E0 FLG and the base silent payload, so every DSP assertion fails there; the base ROM's shadow
 * is the base extended block, so the shadow assertions fail there. */
static void case_boot_live_audio(void) {
  superfriendo_core_snes *snes;
  uint8_t *img;
  boot_run_to_verdict("SUPERFRIENDO_BOOT_LIVE", &snes, &img);
  boot_run_to_frame(snes, BOOT_LIVE_FIRST_VIDEO_FRAME + 7u);
  CHECK((snes->state.snes_dsp.reg[SUPERFRIENDO_DSP_FLG] & 0x40u) == 0u); /* mute clear */
  CHECK(snes->state.snes_dsp.reg[0x5Du] == 0x02u);              /* DIR page $0200 */
  CHECK(snes->state.snes_dsp.reg[0x0Cu] == 0x40u);              /* MVOL L */
  CHECK(snes->state.snes_dsp.reg[0x00u] == 0x7Fu);              /* VOLL */
  CHECK(snes->state.snes_dsp.reg[0x04u] == 0x1Fu);              /* SRCN -> DIR entry $027C */
  CHECK(snes->state.snes_dsp.reg[0x02u] == 0x85u);              /* pitch low */
  CHECK(snes->state.snes_dsp.reg[0x03u] == 0x03u);              /* pitch high -> $0385 */
  CHECK(snes->state.snes_dsp.reg[0x05u] == 0xFFu);              /* ADSR1 */
  CHECK(snes->state.snes_dsp.reg[0x06u] == 0xE0u);              /* ADSR2 */
  CHECK(snes->state.snes_dsp.v_on[0] == 1u);                    /* keyed on */
  CHECK(snes->state.snes_dsp.v_env[0] > 0);                     /* envelope active */
  CHECK(snes->state.snes_apu_dsp_n == snes->state.snes_audio_samples_total); /* settled sample count */
  /* the live shadow reports the same DSP program values */
  CHECK(boot_peek8(snes, 0x1F4Au) == 0x20u);        /* FLG */
  CHECK(boot_peek8(snes, 0x1F4Bu) == 0x02u);        /* DIR */
  CHECK(boot_peek8(snes, 0x1F4Cu) == 0x40u);        /* MVOL */
  CHECK(boot_peek16(snes, 0x1F4Du) == 0x0385u);     /* pitch 901 */
  CHECK(boot_peek8(snes, 0x1F4Fu) == 69u);          /* note A4 */
  CHECK(boot_peek16(snes, 0x1F50u) == 1u);          /* one key-on */
  CHECK(boot_peek16(snes, 0x1F52u) == 0u);          /* no key-off */
  free(snes);
  free(img);
}
