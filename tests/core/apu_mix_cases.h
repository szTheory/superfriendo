/*
 * apu_mix_cases.h - APU mix-characterization cases (Phase 74, plan 74-02; prefix apu.mix- and apu.mvol-).
 * Included once by core_tests.c after dma_cases.h, so load_apumix_image, case_failf, CHECK and the snes envelope
 * types are already visible.
 *
 * The fixtures are the original generated images under fixtures/apu-mix/ (fixtures/apu-mix/apu-mix.spec,
 * tools/gen-apumix.c, scripts/gen-apumix.sh), regenerated into $CHECK_OUT/fixtures/apumix-source/run-a by
 * ensure_apumix_fixtures. Each image is a 32 KiB LoROM guest that uploads a 572-byte SPC700 blob through the
 * clean-room IPL and then writes the $0010-$0016 WRAM handshake; the SPC program configures the DSP with echo
 * writes off, MVOL L/R $7F (dense/sparse) or 0 (muted), and per-voice VOL $7F / GAIN $7F. The three images differ
 * only in the declared one/two-byte deltas (sparse KON $50; muted MVOL L/R 0).
 *
 * Every expected value is a literal derived by hand from docs/apu/dsp-model.md and the authored guest operands;
 * the core's own output is never the oracle. The probe steps the snapshotted DSP with the SPC700 frozen so the
 * KON+9 window and the MVOL table are timing-insensitive.
 */
#include "apu_mix_probe.h"

#define APUMIX_CPX_OFFSET 0x4bu /* the guest's CPX #blob_bytes immediate (two bytes) in every apumix image; must equal
                                 * guest_cpx_immediate_offset in fixtures/apu-mix/apu-mix.spec, so a spec edit that moves
                                 * the CPX immediate must update this constant */

static superfriendo_core_snes *apu_mix_power_on_image(uint8_t *image, uint32_t image_bytes) {
  superfriendo_core_snes *snes = (superfriendo_core_snes *)calloc(1u, sizeof(superfriendo_core_snes));
  const char *refusal;
  if (snes == (superfriendo_core_snes *)0) case_failf("allocation failed");
  refusal = superfriendo_core_snes_power_on(snes, 0x0123456789ABCDEFULL, image, image_bytes);
  if (refusal != (const char *)0) case_failf("generated apumix image refused: %s", refusal);
  return snes;
}

/* Run the guest until it writes the done marker (WRAM $0016 == 1). The IPL upload takes several frames, so the
 * loop is bounded generously; a fault or a missing marker fails the case. */
static void apu_mix_ready(superfriendo_core_snes *snes) {
  superfriendo_core_sys *s = &snes->state;
  uint32_t guard = 0u;
  while (s->wram[0x16u] != 1u && guard < 2000u) {
    CHECK(superfriendo_core_sys_run(s, s->clock + 400000u) == SUPERFRIENDO_RUN_TARGET);
    guard += 1u;
  }
  if (s->fault != SUPERFRIENDO_FAULT_NONE)
    case_failf("apumix guest fault=%u clock=%llu pc=%04X", (unsigned)s->fault, (unsigned long long)s->clock, (unsigned)s->pc);
  if (s->wram[0x16u] != 1u) case_failf("apumix guest never reached the $0016 done marker (wram16=%u)", (unsigned)s->wram[0x16u]);
}

/* Echo is off at the register level: the SPC program sets FLG $20 (echo writes off), EFB 0, EVOL L/R 0, EON 0,
 * PMON 0 and NON 0, and KOFF stays 0 from init, so no echo path can contribute to the observed mix. */
static void apu_mix_check_echo_off(superfriendo_core_snes *snes) {
  const superfriendo_core_dsp *d = &snes->state.snes_dsp;
  CHECK(d->reg[0x6Cu] == 0x20u); /* FLG: echo writes off, unmute */
  CHECK(d->reg[0x0Du] == 0u);    /* EFB */
  CHECK(d->reg[0x2Cu] == 0u);    /* EVOL L */
  CHECK(d->reg[0x3Cu] == 0u);    /* EVOL R */
  CHECK(d->reg[0x4Du] == 0u);    /* EON */
  CHECK(d->reg[0x2Du] == 0u);    /* PMON */
  CHECK(d->reg[0x3Du] == 0u);    /* NON */
  CHECK(d->reg[0x5Cu] == 0u);    /* KOFF */
}

/* Observe the KON+9 window on the snapshotted DSP: a soft reset (FLG $80) stops every voice, one step clears the
 * running sum, FLG $20 restores the normal flag, then a KON write keys the mask. Calls 1-5 consume the five-sample
 * key-on delay and are silent; call 6 is the first processed sample at phase 0, where the newest-tap weight is 0,
 * so it is also silent; calls 7-8 are the interpolation ramp; call 9 is the first steady sample. out_l/out_r
 * receive the master pair per call (index 0 = call 1). */
static void apu_mix_kon_window(superfriendo_core_snes *snes, uint8_t mask, int32_t out_l[9], int32_t out_r[9]) {
  uint32_t i;
  superfriendo_core_dsp_write(&snes->state.snes_dsp, SUPERFRIENDO_DSP_FLG, 0x20u | 0x80u);
  apu_mix_step(snes, 1u);
  superfriendo_core_dsp_write(&snes->state.snes_dsp, SUPERFRIENDO_DSP_FLG, 0x20u);
  apu_mix_keyon(snes, mask);
  for (i = 0u; i < 9u; i++) {
    apu_mix_step(snes, 1u);
    out_l[i] = snes->state.snes_dsp.out_l;
    out_r[i] = snes->state.snes_dsp.out_r;
  }
}

/* apu.mix-dense (AUD-02): eight voices at nibbles 7,6,5,4,3,2,1,1. The per-voice post-envelope outputs at the first
 * steady sample are 28,448/24,384/20,320/16,256/12,192/8,128/4,064/4,064 and the contributions are
 * 28,225/24,193/20,161/16,129/12,096/8,064/4,032/4,032, summing to 116,932. The per-add 16-bit clamp saturates the
 * second add (28,225 + 24,193 = 52,418 > 32,767), so the master output is floor(32767*127/128) = 32,511. The muted
 * image keeps KON=$FF (every voice runs) while MVOL L/R=0 mutes the master stage, so a dead guest cannot pass as a mute. */
static void case_apu_mix_dense(void) {
  static const int32_t k_prev_out[8] = {28448, 24384, 20320, 16256, 12192, 8128, 4064, 4064};
  static const int32_t k_contrib[8] = {28225, 24193, 20161, 16129, 12096, 8064, 4032, 4032};
  uint32_t image_bytes = 0u;
  uint8_t *image = load_apumix_image("apumix-dense.sfc", &image_bytes);
  superfriendo_core_snes *snes = apu_mix_power_on_image(image, image_bytes);
  superfriendo_core_sys *s = &snes->state;
  uint32_t blob_bytes = (uint32_t)image[APUMIX_CPX_OFFSET] | ((uint32_t)image[APUMIX_CPX_OFFSET + 1u] << 8);
  int32_t out_l[9], out_r[9];
  int32_t running = 0;
  uint32_t v;

  apu_mix_ready(snes);
  /* WRAM $0010-$0016: $AA, $BB, the $CC echo, the execute echo of (blob_bytes+1)&$FF, the program's $5A/$A5,
   * and done=1. blob_bytes is read from the image's patched CPX immediate. */
  CHECK(s->wram[0x10u] == 0xAAu && s->wram[0x11u] == 0xBBu && s->wram[0x12u] == 0xCCu);
  CHECK(s->wram[0x13u] == (uint8_t)((blob_bytes + 1u) & 0xFFu));
  CHECK(s->wram[0x14u] == 0x5Au && s->wram[0x15u] == 0xA5u && s->wram[0x16u] == 1u);
  apu_mix_check_echo_off(snes);

  apu_mix_kon_window(snes, 0xFFu, out_l, out_r);
  /* Calls 1-6 are silent: five key-on-delay samples plus the phase-0 first sample whose newest-tap weight is 0. */
  for (v = 0u; v < 6u; v++) CHECK(out_l[v] == 0 && out_r[v] == 0);
  /* Calls 7-8 are the interpolation ramp; the dense master clamps at call 8. */
  CHECK(out_l[6] == 19365 && out_r[6] == 19365); /* pos 1: contributions sum 19,518 -> floor(19518*127/128) = 19,365 */
  CHECK(out_l[7] == 32511 && out_r[7] == 32511); /* pos 2: the running sum already clamps at 32,767 */
  CHECK(out_l[6] > 0 && out_l[7] > out_l[6]);
  /* Call 9 is the first fully steady sample; a tenth step repeats it. */
  CHECK(out_l[8] == 32511 && out_r[8] == 32511);
  apu_mix_step(snes, 1u);
  CHECK(s->snes_dsp.out_l == 32511 && s->snes_dsp.out_r == 32511);

  /* Per-voice post-envelope outputs and contributions at the first steady sample (call 9). */
  for (v = 0u; v < 8u; v++) {
    CHECK(s->snes_dsp.v_prev_out[v] == k_prev_out[v]);
    CHECK(apu_mix_contribution(snes, v, 0u) == k_contrib[v]);
    CHECK(apu_mix_contribution(snes, v, 1u) == k_contrib[v]);
    running += k_contrib[v];
  }
  CHECK(running == 116932);
  CHECK(k_contrib[0] + k_contrib[1] > 32767); /* the second add already saturates */

  /* In-case non-vacuity control: zero voice 0's VOL L and require its recomputed contribution to be 0 while the
   * other voices are unchanged; then restore. */
  {
    uint8_t saved = s->snes_dsp.reg[0x00u];
    superfriendo_core_dsp_write(&s->snes_dsp, 0x00u, 0u);
    CHECK(apu_mix_contribution(snes, 0u, 0u) == 0);
    for (v = 1u; v < 8u; v++) CHECK(apu_mix_contribution(snes, v, 0u) == k_contrib[v]);
    superfriendo_core_dsp_write(&s->snes_dsp, 0x00u, saved);
    CHECK(apu_mix_contribution(snes, 0u, 0u) == k_contrib[0]);
  }
  free(snes);
  free(image);

  /* Muted image: KON=$FF keeps every voice running (v_on=1, v_env>0) while MVOL L/R=0 makes the output exactly zero. */
  {
    uint32_t muted_bytes = 0u;
    uint8_t *muted = load_apumix_image("apumix-muted.sfc", &muted_bytes);
    superfriendo_core_snes *msnes = apu_mix_power_on_image(muted, muted_bytes);
    superfriendo_core_sys *ms = &msnes->state;
    apu_mix_ready(msnes);
    for (v = 0u; v < 8u; v++) CHECK(ms->snes_dsp.v_on[v] == 1u && ms->snes_dsp.v_env[v] > 0);
    apu_mix_step(msnes, 1u);
    CHECK(ms->snes_dsp.out_l == 0 && ms->snes_dsp.out_r == 0);
    free(msnes);
    free(muted);
  }
  printf("APU mix-dense handshake=ok echo=off window=0..0,19365,32511,32511 sum=116932 clamp=32767 master=32511 muted=v_on8,out0\n");
}

/* apu.mix-sparse (AUD-02): KON $50 keys voices 4 (nibble 3) and 6 (nibble 1) only. Their steady post-envelope outputs
 * are 12,192 and 4,064 and their contributions are 12,096 and 4,032, summing to 16,128 below the clamp, so the master
 * output is floor(16128*127/128) = 16,002. Every other voice was stopped by the soft reset and never re-keyed. */
static void case_apu_mix_sparse(void) {
  static const int32_t k_contrib4 = 12096, k_contrib6 = 4032;
  uint32_t image_bytes = 0u;
  uint8_t *image = load_apumix_image("apumix-sparse.sfc", &image_bytes);
  superfriendo_core_snes *snes = apu_mix_power_on_image(image, image_bytes);
  superfriendo_core_sys *s = &snes->state;
  int32_t out_l[9], out_r[9];
  uint32_t v;

  apu_mix_ready(snes);
  CHECK(s->wram[0x16u] == 1u);
  apu_mix_check_echo_off(snes);

  apu_mix_kon_window(snes, 0x50u, out_l, out_r);
  for (v = 0u; v < 6u; v++) CHECK(out_l[v] == 0 && out_r[v] == 0);
  CHECK(out_l[6] == 2669 && out_r[6] == 2669);   /* pos 1: 2,019 + 672 = 2,691 -> floor(2691*127/128) */
  CHECK(out_l[7] == 13335 && out_r[7] == 13335); /* pos 2: 10,081 + 3,360 = 13,441 -> floor(13441*127/128) */
  CHECK(out_l[8] == 16002 && out_r[8] == 16002); /* pos 3: steady 12,096 + 4,032 = 16,128 -> floor(16128*127/128) */
  CHECK(out_l[6] > 0 && out_l[7] > out_l[6] && out_l[8] > out_l[7]);
  apu_mix_step(snes, 1u);
  CHECK(s->snes_dsp.out_l == 16002 && s->snes_dsp.out_r == 16002);

  for (v = 0u; v < 8u; v++) {
    uint8_t want_on = (v == 4u || v == 6u) ? 1u : 0u;
    CHECK(s->snes_dsp.v_on[v] == want_on);
  }
  CHECK(s->snes_dsp.v_prev_out[4] == 12192 && s->snes_dsp.v_prev_out[6] == 4064);
  CHECK(apu_mix_contribution(snes, 4u, 0u) == k_contrib4);
  CHECK(apu_mix_contribution(snes, 6u, 0u) == k_contrib6);
  CHECK(k_contrib4 + k_contrib6 == 16128);
  CHECK(k_contrib4 + k_contrib6 <= 32767); /* never clamps */

  /* In-case control: zero voice 4's VOL L, require 0 and voice 6 unchanged, then restore. */
  {
    uint8_t saved = s->snes_dsp.reg[4u * 16u];
    superfriendo_core_dsp_write(&s->snes_dsp, 4u * 16u, 0u);
    CHECK(apu_mix_contribution(snes, 4u, 0u) == 0);
    CHECK(apu_mix_contribution(snes, 6u, 0u) == k_contrib6);
    superfriendo_core_dsp_write(&s->snes_dsp, 4u * 16u, saved);
    CHECK(apu_mix_contribution(snes, 4u, 0u) == k_contrib4);
  }
  free(snes);
  free(image);
  printf("APU mix-sparse window=0..0,2669,13335,16002 v_on=4,6 sum=16128 master=16002\n");
}

/* apu.mvol-dense (AUD-03): set MVOL L/R directly on the snapshotted DSP and pin the documented
 * floor(32767*MVOL/128) table for the dense base (the clamped sum 32,767): 0/255/16,383/32,511. The exact slope
 * 32,511 - 16,383 = 16,128 = 63*256 is the discriminator; the widened (unclamped-sum) counterfactual is
 * floor(116932*127/128) - floor(116932*64/128) = 57,552 and is explicitly rejected along with 0. The negative-rail
 * table (base -32,768) is 0/-256/-16,384/-32,512 and is exact under both floor and truncation, so the real floor pin
 * is a single voice VOL $80 (signed -128) at MVOL 127: floor(-28,448*127/128) = -28,226 (truncation gives -28,225). */
static void case_apu_mvol_dense(void) {
  static const uint8_t k_mvol[4] = {0u, 1u, 64u, 127u};
  static const int32_t k_dense[4] = {0, 255, 16383, 32511};
  uint32_t image_bytes = 0u;
  uint8_t *image = load_apumix_image("apumix-dense.sfc", &image_bytes);
  superfriendo_core_snes *snes = apu_mix_power_on_image(image, image_bytes);
  superfriendo_core_sys *s = &snes->state;
  uint32_t i, v;

  apu_mix_ready(snes);
  CHECK(s->wram[0x16u] == 1u);
  apu_mix_check_echo_off(snes);

  for (i = 0u; i < 4u; i++) {
    apu_mix_mvol(snes, k_mvol[i], k_mvol[i]);
    apu_mix_step(snes, 1u);
    if (s->snes_dsp.out_l != k_dense[i] || s->snes_dsp.out_r != k_dense[i])
      case_failf("MVOL %u expected %d, got %d/%d", (unsigned)k_mvol[i], (int)k_dense[i], (int)s->snes_dsp.out_l,
                 (int)s->snes_dsp.out_r);
  }
  CHECK(k_dense[3] - k_dense[2] == 16128);
  CHECK(63 * 256 == 16128);
  CHECK(apu_mix_floor_div128(116932 * 127) - apu_mix_floor_div128(116932 * 64) == 57552);
  CHECK(k_dense[3] - k_dense[2] != 57552);
  CHECK(k_dense[3] - k_dense[2] != 0);

  /* Negative-rail table (stated model rule; does not discriminate floor from truncation). */
  CHECK(apu_mix_floor_div128(-32768 * 0) == 0);
  CHECK(apu_mix_floor_div128(-32768 * 1) == -256);
  CHECK(apu_mix_floor_div128(-32768 * 64) == -16384);
  CHECK(apu_mix_floor_div128(-32768 * 127) == -32512);

  /* Negative-rail floor pin: voice 0 only at VOL L $80 (signed -128), MVOL L 127. */
  for (v = 0u; v < 8u; v++) superfriendo_core_dsp_write(&s->snes_dsp, v * 16u + 0u, 0u);
  superfriendo_core_dsp_write(&s->snes_dsp, 0x00u, 0x80u);
  apu_mix_mvol(snes, 127u, 127u);
  apu_mix_step(snes, 1u);
  CHECK(s->snes_dsp.out_l == -28226);
  CHECK(s->snes_dsp.out_l != -28225);

  free(snes);
  free(image);
  printf("APU mvol-dense table=0,255,16383,32511 slope=16128 widened=57552 rejected vol80=-28226\n");
}

/* apu.mvol-sparse (AUD-03): the sparse base is 16,128 (voices 4 and 6 only), so the documented
 * floor(16128*MVOL/128) table is 0/126/8,064/16,002 and the exact slope 16,002 - 8,064 = 7,938 = 63*126. */
static void case_apu_mvol_sparse(void) {
  static const uint8_t k_mvol[4] = {0u, 1u, 64u, 127u};
  static const int32_t k_sparse[4] = {0, 126, 8064, 16002};
  uint32_t image_bytes = 0u;
  uint8_t *image = load_apumix_image("apumix-sparse.sfc", &image_bytes);
  superfriendo_core_snes *snes = apu_mix_power_on_image(image, image_bytes);
  superfriendo_core_sys *s = &snes->state;
  uint32_t i;

  apu_mix_ready(snes);
  CHECK(s->wram[0x16u] == 1u);
  apu_mix_check_echo_off(snes);

  for (i = 0u; i < 4u; i++) {
    apu_mix_mvol(snes, k_mvol[i], k_mvol[i]);
    apu_mix_step(snes, 1u);
    if (s->snes_dsp.out_l != k_sparse[i] || s->snes_dsp.out_r != k_sparse[i])
      case_failf("MVOL %u expected %d, got %d/%d", (unsigned)k_mvol[i], (int)k_sparse[i], (int)s->snes_dsp.out_l,
                 (int)s->snes_dsp.out_r);
  }
  CHECK(k_sparse[3] - k_sparse[2] == 7938);
  CHECK(63 * 126 == 7938);
  CHECK(k_sparse[3] - k_sparse[2] != 0);

  free(snes);
  free(image);
  printf("APU mvol-sparse table=0,126,8064,16002 slope=7938 rejected\n");
}
