/*
 * l0_core.h - host-free core of the original diagnostic toy machine `diag-l0` (not an SNES).
 *
 * Rules this directory follows (D-07, D-08, D-30..D-33, D-37b; checked by plan 01-09):
 *  - only stdint.h and stddef.h from the compiler resource directory; no libc, no heap,
 *    no clock, no host callbacks, no floats, no mutable globals;
 *  - the whole machine is one fixed-size state block the caller provides; all-zero is a
 *    valid (unloaded) state and superfriendo_core_l0_init still writes every field itself;
 *  - codegen: no aggregate copies or initialisers, no address-taken locals, no function
 *    pointers, every fill and copy is an explicit loop, so the wasm32 object has no imports;
 *  - fixed-width integers only (no size_t in the state), wrapping arithmetic on unsigned
 *    types, serialisation field by field little-endian.
 */
#ifndef SUPERFRIENDO_L0_CORE_H
#define SUPERFRIENDO_L0_CORE_H

#include <stddef.h>
#include <stdint.h>

#define SUPERFRIENDO_L0_CONTENT_SIZE 32u
#define SUPERFRIENDO_L0_QUEUE_CAP 16u
#define SUPERFRIENDO_L0_MAX_ADVANCE 64u
#define SUPERFRIENDO_L0_MAX_TPF 16u

/* Result codes of superfriendo_core_l0_queue_input (the facade maps them to its status codes). */
#define SUPERFRIENDO_CORE_OK 0
#define SUPERFRIENDO_CORE_BAD_ARG 1
#define SUPERFRIENDO_CORE_QUEUE_FULL 2

typedef struct superfriendo_core_l0 {
  /* progress record */
  uint64_t ticks;
  uint64_t frames;
  uint64_t events_applied;
  uint64_t latch_xor;
  uint64_t scratch_lo; /* power-on derived */
  uint64_t scratch_hi; /* power-on derived */
  uint64_t audio_total;
  uint64_t phase; /* square-wave phase in samples, continues across frames */
  /* last advance (what the read calls describe) */
  uint64_t adv_first_frame; /* index F of the first frame completed by the last advance */
  uint64_t adv_phase0;      /* phase before that frame's samples */
  /* input queue (ring of SUPERFRIENDO_L0_QUEUE_CAP) */
  uint64_t q_at[SUPERFRIENDO_L0_QUEUE_CAP];
  uint32_t q_state[SUPERFRIENDO_L0_QUEUE_CAP];
  uint32_t q_head;
  uint32_t q_count;
  /* machine state */
  uint32_t latch; /* current input state, 0..0xFFFF */
  uint32_t loaded;
  uint32_t advanced; /* an advance has completed since the last power-on */
  uint32_t last_units;
  uint32_t adv_frames;  /* frames completed by the last advance, 0..SUPERFRIENDO_L0_MAX_ADVANCE */
  uint32_t adv_samples; /* audio samples produced by the last advance */
  uint32_t adv_latch[SUPERFRIENDO_L0_MAX_ADVANCE]; /* latch at the tick that completed each frame */
  /* content parameters (parsed from the validated 32 bytes at power-on) */
  uint32_t ticks_per_frame;
  uint32_t video_w;
  uint32_t video_h;
  uint32_t video_h_tall;
  uint32_t audio_rate;
  uint32_t audio_num;
  uint32_t audio_den;
  uint32_t amplitude;
  uint32_t base_half_period;
} superfriendo_core_l0;

_Static_assert(_Alignof(superfriendo_core_l0) <= 16, "state alignment must be at most 16 (D-07)");

/* Write every field of the state (unloaded machine). */
void superfriendo_core_l0_init(superfriendo_core_l0 *s);

/* Validate borrowed content bytes. Returns NULL if acceptable, else a static refusal id. */
const char *superfriendo_core_l0_validate(const uint8_t *bytes, uint32_t size);

/* Reset the state as init does, then parse validated content and power on from `seed`
 * (policy l0-splitmix64-v0). */
void superfriendo_core_l0_power_on(superfriendo_core_l0 *s, const uint8_t *content, uint64_t seed);

/* Queue an input event. Returns SUPERFRIENDO_CORE_OK, SUPERFRIENDO_CORE_BAD_ARG or SUPERFRIENDO_CORE_QUEUE_FULL. */
int32_t superfriendo_core_l0_queue_input(superfriendo_core_l0 *s, uint32_t port, uint32_t state, uint64_t at);

/* Advance `units` ticks (1..SUPERFRIENDO_L0_MAX_ADVANCE, checked by the caller). */
void superfriendo_core_l0_advance(superfriendo_core_l0 *s, uint32_t units);

/* Last completed frame of the last advance: 1 if there is one, else 0. */
uint32_t superfriendo_core_l0_video_ready(const superfriendo_core_l0 *s);
uint32_t superfriendo_core_l0_video_width(const superfriendo_core_l0 *s);
uint32_t superfriendo_core_l0_video_height(const superfriendo_core_l0 *s);
/* Writes width*height*2 bytes (15-bit pixels, little-endian). */
void superfriendo_core_l0_video_write(const superfriendo_core_l0 *s, uint8_t *dst);

/* Audio produced by the last advance. */
uint32_t superfriendo_core_l0_audio_samples(const superfriendo_core_l0 *s);
/* Writes audio_samples*4 bytes: S16 little-endian, L then R. */
void superfriendo_core_l0_audio_write(const superfriendo_core_l0 *s, uint8_t *dst);

#endif /* SUPERFRIENDO_L0_CORE_H */
