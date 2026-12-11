/*
 * dsp.h - host-free S-DSP model, a STANDALONE unit (plans 07-04 and 07-05): eight BRR voices, ADSR and GAIN
 * envelopes, noise, pitch modulation, a four-point interpolator, echo with an 8-tap FIR, master volume and mute.
 * It produces one stereo S16 pair per call at the native 32 kHz rate; nothing here changes the rate of the
 * produced stream. Plan 07-07 includes this file in the unity core (c/core/sys.c) and the machine calls it once per 32
 * SMP cycles; it is still a standalone unit under c/apu/ with its own tests.
 *
 * Rules: the same as the top of c/apu/spc700.h and c/core/sys.h (no libc, no heap, no clock, no float, no mutable
 * globals, all-zero is a valid state and superfriendo_core_dsp_init still writes every field, no function pointers, no struct
 * returns, no address-taken locals, every helper static, every exported name starts superfriendo_core_). The 64 KB audio RAM
 * is a parameter of superfriendo_core_dsp_sample, never part of the state.
 *
 * What this model is and is not (docs/apu/dsp-model.md): one whole sample is processed per call, not 32 hardware
 * time slots; register read and write timing inside a sample, the hardware gaussian interpolation table and the
 * hardware's exact key-on and counter phase quirks are NOT modelled. The interpolator is an original cubic B-spline
 * kernel with weights summing to 2048. Oracles in tests/apu/dsp_tests.c are hand-derived from the formulas in
 * docs/apu/dsp-model.md.
 */
#ifndef SUPERFRIENDO_DSP_H
#define SUPERFRIENDO_DSP_H

#include <stddef.h>
#include <stdint.h>

/* register offsets */
#define SUPERFRIENDO_DSP_FLG 0x6Cu
#define SUPERFRIENDO_DSP_KON 0x4Cu
#define SUPERFRIENDO_DSP_KOFF 0x5Cu
#define SUPERFRIENDO_DSP_ENDX 0x7Cu

#define SUPERFRIENDO_DSP_MODE_ATTACK 0u
#define SUPERFRIENDO_DSP_MODE_DECAY 1u
#define SUPERFRIENDO_DSP_MODE_SUSTAIN 2u
#define SUPERFRIENDO_DSP_MODE_RELEASE 3u

typedef struct superfriendo_core_dsp {
  uint8_t reg[128];
  uint32_t counter;   /* global envelope and noise counter, counts down 0x77FF..0 */
  uint32_t echo_pos;  /* byte offset inside the echo buffer */
  uint32_t kon_latch; /* KON bits written since the last sample */
  int32_t out_l, out_r; /* the last produced stereo pair (S16 range) */
  int32_t fir_l[8], fir_r[8];
  uint16_t v_addr[8];     /* address of the current BRR block */
  uint32_t v_counter[8];  /* pitch counter: bits 15..12 sample index in the block, bits 11..4 interpolation phase */
  int32_t v_env[8];       /* 11-bit envelope */
  int32_t v_prev_out[8];  /* post-envelope output of the last sample (pitch modulation input) */
  int32_t v_buf[8][16];   /* the current block's 16 decoded 15-bit samples */
  int32_t v_hist[8][3];   /* the last three decoded samples before the current block */
  uint8_t v_mode[8];
  uint8_t v_on[8];
  uint8_t v_kon_delay[8];
  uint8_t pad0[8]; /* explicit: the three bytes of alignment before noise are owned, so init writes every byte (07-07) */
  uint32_t noise;     /* 15-bit LFSR, init 0x4000 (last in the struct so the constant store stays a plain integer store) */
} superfriendo_core_dsp;

/* Writes every field. */
void superfriendo_core_dsp_init(superfriendo_core_dsp *d);

/* Register write with side effects (KON latches, ENDX write clears, FLG reset acts on the next sample). addr is masked to 0..127. */
void superfriendo_core_dsp_write(superfriendo_core_dsp *d, uint32_t addr, uint8_t v);
uint8_t superfriendo_core_dsp_read(const superfriendo_core_dsp *d, uint32_t addr);

/* Runs one 32 kHz sample against the 64 KB audio RAM `ram` and leaves the stereo pair in out_l and out_r. */
void superfriendo_core_dsp_sample(superfriendo_core_dsp *d, uint8_t *ram);

/* Interpolator weight k (0..3, oldest to newest sample) for phase f (0..255); the four weights of one phase sum to 2048. */
int32_t superfriendo_core_dsp_kernel(uint32_t f, uint32_t k);

#endif
