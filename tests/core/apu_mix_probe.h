/*
 * apu_mix_probe.h - the DSP snapshot/step/contribution probe shared by the apu.mix-* and apu.mvol-* cases
 * (Phase 74, plan 74-02). Included by apu_mix_cases.h (never a .c under tests/core, and it names no core
 * source file and includes no core part, so coretest.core-recompiled stays clean).
 *
 * The cases snapshot the DSP after the generated apumix guest reaches its WRAM $0016 ready marker and then step
 * the DSP directly with the SPC700 frozen, so the KON+9 window and the MVOL table are independent of machine
 * scheduling. Every value these helpers return is compared against a hand-derived literal in the case; the
 * core's own output is never the oracle.
 *
 * The hand derivation (docs/apu/dsp-model.md): a range-12 BRR nibble n decodes to n*2048; GAIN $7F gives
 * envelope 2032; the f=0 B-spline weights (341,1365,342,0; sum 2048) applied to a constant block give
 * floor(sum/2048)*2 = 4096n at steady state, so out = floor(4096n*2032/2048) = 4064n and each voice contributes
 * floor(4064n*VOL/128). During the interpolation ramp the sample position advances one decoded sample per call
 * at pitch $1000, so the call-k processed sample (k = 1..) has phase 0 and position k-6.
 */
#ifndef SUPERFRIENDO_APU_MIX_PROBE_H
#define SUPERFRIENDO_APU_MIX_PROBE_H

#include <stdint.h>

/* floor(n/128) for a signed 32-bit numerator: C truncates toward zero, so subtract one when the remainder is
 * negative. This is the model's mathematical floor (docs/apu/dsp-model.md), the hand oracle for the per-voice
 * contribution and the master-volume stage; it never calls into the core. */
static int32_t apu_mix_floor_div128(int32_t n) {
  int32_t q = n / 128;
  int32_t r = n % 128;
  if (r < 0) q -= 1;
  return q;
}

/* Step the snapshotted DSP n samples with the SPC700 frozen (the audio RAM is the machine's ARAM). */
static void apu_mix_step(superfriendo_core_snes *snes, uint32_t n) {
  uint32_t i;
  for (i = 0u; i < n; i++) superfriendo_core_dsp_sample(&snes->state.snes_dsp, snes->state.snes_spc.ram);
}

static void apu_mix_keyoff(superfriendo_core_snes *snes, uint8_t mask) {
  superfriendo_core_dsp_write(&snes->state.snes_dsp, SUPERFRIENDO_DSP_KOFF, mask);
}

static void apu_mix_keyon(superfriendo_core_snes *snes, uint8_t mask) {
  superfriendo_core_dsp_write(&snes->state.snes_dsp, SUPERFRIENDO_DSP_KON, mask);
}

static void apu_mix_mvol(superfriendo_core_snes *snes, uint8_t left, uint8_t right) {
  superfriendo_core_dsp_write(&snes->state.snes_dsp, 0x0Cu, left);
  superfriendo_core_dsp_write(&snes->state.snes_dsp, 0x1Cu, right);
}

static void apu_mix_set_voice_vol(superfriendo_core_snes *snes, uint32_t v, uint8_t left, uint8_t right) {
  superfriendo_core_dsp_write(&snes->state.snes_dsp, v * 16u + 0u, left);
  superfriendo_core_dsp_write(&snes->state.snes_dsp, v * 16u + 1u, right);
}

/* The per-voice contribution to the running sum: floor(post_envelope_output * signed_vol / 128). The 8-bit
 * volume is signed, so 0x80..0xFF decode to -128..-1. */
static int32_t apu_mix_contribution(superfriendo_core_snes *snes, uint32_t v, uint32_t channel) {
  const superfriendo_core_dsp *d = &snes->state.snes_dsp;
  int32_t vol = (int32_t)d->reg[v * 16u + (channel == 0u ? 0u : 1u)];
  if (vol >= 0x80) vol -= 256;
  return apu_mix_floor_div128(d->v_prev_out[v] * vol);
}

#endif
