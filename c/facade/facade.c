/*
 * facade.c - experimental facade over the canonical host-free machine cores.
 *
 * This file owns the allocator hooks, argument validation, status mapping and the
 * buffer rules. It references only production superfriendo_core_l0_* and superfriendo_core_snes_* entries. Helpers are static
 * so the library exports exactly the superfriendo_ entry points and the core internals.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../core/l0_core.h"
#include "../core/sys.h"

/* Capture the core's fault code and stage values before the public header is included, so the public
 * constants below can be tied to them with a distinct identifier (a public/core divergence fails the
 * build instead of comparing a macro to itself). */
enum {
  SUPERFRIENDO_CORE_FAULT_NONE = SUPERFRIENDO_FAULT_NONE,
  SUPERFRIENDO_CORE_FAULT_UNIMPLEMENTED = SUPERFRIENDO_FAULT_UNIMPLEMENTED,
  SUPERFRIENDO_CORE_FAULT_INVARIANT = SUPERFRIENDO_FAULT_INVARIANT,
  SUPERFRIENDO_CORE_FAULT_TIME_RANGE = SUPERFRIENDO_FAULT_TIME_RANGE,
  SUPERFRIENDO_CORE_STAGE_NONE = SUPERFRIENDO_FAULT_STAGE_NONE,
  SUPERFRIENDO_CORE_STAGE_CPU_DECODE = SUPERFRIENDO_FAULT_STAGE_CPU_DECODE,
  SUPERFRIENDO_CORE_STAGE_CPU_UNIMPLEMENTED = SUPERFRIENDO_FAULT_STAGE_CPU_UNIMPLEMENTED,
  SUPERFRIENDO_CORE_STAGE_CPU_INVARIANT = SUPERFRIENDO_FAULT_STAGE_CPU_INVARIANT,
  SUPERFRIENDO_CORE_STAGE_SCHED = SUPERFRIENDO_FAULT_STAGE_SCHED,
  SUPERFRIENDO_CORE_STAGE_BUS = SUPERFRIENDO_FAULT_STAGE_BUS,
  SUPERFRIENDO_CORE_STAGE_EVENT = SUPERFRIENDO_FAULT_STAGE_EVENT,
  SUPERFRIENDO_CORE_STAGE_DMA = SUPERFRIENDO_FAULT_STAGE_DMA,
  SUPERFRIENDO_CORE_HALT_RUN = SUPERFRIENDO_HALT_RUN,
  SUPERFRIENDO_CORE_HALT_WAI = SUPERFRIENDO_HALT_WAI,
  SUPERFRIENDO_CORE_HALT_STP = SUPERFRIENDO_HALT_STP,
};

#include "superfriendo/superfriendo.h"

enum { MACHINE_KIND_L0 = 1u, MACHINE_KIND_S0 = 2u };

struct superfriendo_machine {
  superfriendo_allocator alloc;
  uint8_t *content; /* facade-owned content, or NULL before the first successful load */
  uint32_t content_size;
  uint32_t kind;
  uint32_t cart_mapping;      /* 0 LoROM, 1 HiROM; the per-machine cart profile chosen by superfriendo_create (S0 only) */
  uint32_t cart_sram_allowed; /* 1 only for the battery profile s0-ntsc-lorom-sram */
  uint32_t advanced;
  uint32_t last_audio_samples;
  uint64_t last_master_delta;
  union {
    superfriendo_core_l0 l0;
    superfriendo_core_snes s0;
  } core;
};

_Static_assert(_Alignof(struct superfriendo_machine) <= 16, "machine alignment must be at most 16 (D-07)");
_Static_assert(sizeof(struct superfriendo_machine) <= 0xFFFFFFFFu, "machine size must fit the hook's uint32_t");

#define MACHINE_BYTES ((uint32_t)sizeof(struct superfriendo_machine))

_Static_assert(SUPERFRIENDO_S0_SNAPSHOT_BYTES == SUPERFRIENDO_SNAPSHOT_BYTES, "public snapshot size must equal the core format size");

/* Calls the allocation hook; a misaligned result counts as an allocation failure. */
static void *hook_alloc(const superfriendo_allocator *a, uint32_t bytes) {
  void *p = a->alloc(a->ctx, bytes);
  if (p != NULL && (((uintptr_t)p) & 15u) != 0u) {
    a->free(a->ctx, p, bytes);
    return NULL;
  }
  return p;
}

static int str_eq(const char *a, const char *b) {
  while (*a != '\0' && *a == *b) {
    a++;
    b++;
  }
  return *a == *b;
}

superfriendo_status superfriendo_create(const char *profile_id, const superfriendo_allocator *alloc, superfriendo_machine **out,
                      const char **refusal_id) {
  struct superfriendo_machine *m;
  uint32_t kind;
  uint32_t cart_mapping = 0u;
  uint32_t cart_sram_allowed = 0u;
  if (profile_id == NULL || alloc == NULL || out == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (alloc->alloc == NULL || alloc->free == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (str_eq(profile_id, "diag-l0")) {
    kind = MACHINE_KIND_L0;
  } else if (str_eq(profile_id, "s0-ntsc-lorom")) {
    kind = MACHINE_KIND_S0;
  } else if (str_eq(profile_id, "s0-ntsc-hirom")) {
    kind = MACHINE_KIND_S0;
    cart_mapping = 1u;
  } else if (str_eq(profile_id, "s0-ntsc-lorom-sram")) {
    kind = MACHINE_KIND_S0;
    cart_sram_allowed = 1u;
  } else {
    if (refusal_id != NULL) *refusal_id = "profile.unsupported";
    return SUPERFRIENDO_UNSUPPORTED;
  }
  m = (struct superfriendo_machine *)hook_alloc(alloc, MACHINE_BYTES);
  if (m == NULL) return SUPERFRIENDO_RESOURCE_EXHAUSTED;
#ifndef SUPERFRIENDO_POISON_PROBE /* probe builds only (D-37b): let allocator poison reach the core's own init */
  memset(m, 0, sizeof(*m));
#endif
  m->alloc = *alloc;
  m->content = NULL;
  m->content_size = 0u;
  m->kind = kind;
  m->cart_mapping = cart_mapping;
  m->cart_sram_allowed = cart_sram_allowed;
  m->advanced = 0u;
  m->last_audio_samples = 0u;
  m->last_master_delta = 0u;
  if (kind == MACHINE_KIND_L0) {
    superfriendo_core_l0_init(&m->core.l0);
  } else {
    superfriendo_core_sys_init(&m->core.s0.state);
    m->core.s0.rom.bytes = (const uint8_t *)0;
    m->core.s0.rom.byte_count = 0u;
  }
  *out = m;
  if (refusal_id != NULL) *refusal_id = NULL;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_destroy(superfriendo_machine **owned) {
  struct superfriendo_machine *m;
  superfriendo_allocator a;
  if (owned == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  m = *owned;
  if (m == NULL) return SUPERFRIENDO_OK;
  a = m->alloc;
  if (m->content != NULL) a.free(a.ctx, m->content, m->content_size);
  a.free(a.ctx, m, MACHINE_BYTES);
  *owned = NULL;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_load(superfriendo_machine *m, const uint8_t *bytes, uint32_t size, uint64_t seed,
                    const char **refusal_id) {
  const char *why;
  uint32_t copy_size;
  uint8_t *copy;
  uint8_t *old;
  uint32_t old_size;
  if (m == NULL || bytes == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind == MACHINE_KIND_L0) {
    why = superfriendo_core_l0_validate(bytes, size);
    copy_size = SUPERFRIENDO_L0_CONTENT_SIZE;
  } else {
    why = superfriendo_core_snes_validate_cart(bytes, size, m->cart_mapping, m->cart_sram_allowed);
    copy_size = size;
  }
  /* Validate borrowed content before any allocation or state change. */
  if (why != NULL) {
    if (refusal_id != NULL) *refusal_id = why;
    return SUPERFRIENDO_UNSUPPORTED;
  }
  copy = (uint8_t *)hook_alloc(&m->alloc, copy_size);
  if (copy == NULL) return SUPERFRIENDO_RESOURCE_EXHAUSTED;
  memcpy(copy, bytes, copy_size);
  if (m->kind == MACHINE_KIND_S0) {
    why = superfriendo_core_snes_power_on_cart(&m->core.s0, seed, copy, copy_size, m->cart_mapping, m->cart_sram_allowed);
    if (why != (const char *)0) {
      m->alloc.free(m->alloc.ctx, copy, copy_size);
      if (refusal_id != NULL) *refusal_id = why;
      return SUPERFRIENDO_UNSUPPORTED;
    }
  }
  old = m->content;
  old_size = m->content_size;
  m->content = copy; /* swap: nothing before this line is observable */
  m->content_size = copy_size;
  if (old != NULL) m->alloc.free(m->alloc.ctx, old, old_size);
  if (m->kind == MACHINE_KIND_L0) superfriendo_core_l0_power_on(&m->core.l0, copy, seed);
  m->advanced = 0u;
  m->last_audio_samples = 0u;
  m->last_master_delta = 0u;
  if (refusal_id != NULL) *refusal_id = NULL;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_set_input(superfriendo_machine *m, uint32_t port, uint32_t state, uint64_t at) {
  int32_t r;
  if (m == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind == MACHINE_KIND_L0) {
    if (m->core.l0.loaded == 0u) return SUPERFRIENDO_BAD_STATE;
    r = superfriendo_core_l0_queue_input(&m->core.l0, port, state, at);
  } else {
    if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
    r = superfriendo_core_snes_queue_input(&m->core.s0.state, port, state, at);
  }
  if (r == SUPERFRIENDO_CORE_OK || r == SUPERFRIENDO_SNES_INPUT_OK) return SUPERFRIENDO_OK;
  if (r == SUPERFRIENDO_CORE_QUEUE_FULL || r == SUPERFRIENDO_SNES_INPUT_QUEUE_FULL) return SUPERFRIENDO_RESOURCE_EXHAUSTED;
  return SUPERFRIENDO_INVALID_ARGUMENT;
}

superfriendo_status superfriendo_advance(superfriendo_machine *m, uint64_t units, superfriendo_progress *out) {
  uint64_t before;
  uint64_t frames_before;
  uint64_t audio_before;
  uint64_t target;
  uint32_t run;
  if (m == NULL || out == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind == MACHINE_KIND_L0) {
    if (m->core.l0.loaded == 0u) return SUPERFRIENDO_BAD_STATE;
    if (units < 1u || units > SUPERFRIENDO_L0_MAX_ADVANCE) return SUPERFRIENDO_INVALID_ARGUMENT;
    superfriendo_core_l0_advance(&m->core.l0, (uint32_t)units);
    out->ticks = m->core.l0.ticks;
    out->frames = m->core.l0.frames;
    out->events_applied = m->core.l0.events_applied;
    out->latch_xor = m->core.l0.latch_xor;
    out->scratch_lo = m->core.l0.scratch_lo;
    out->scratch_hi = m->core.l0.scratch_hi;
    out->audio_samples_total = m->core.l0.audio_total;
    out->time_consumed = (uint64_t)m->core.l0.last_units;
    return SUPERFRIENDO_OK;
  }
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  if (units < 1u || units > (uint64_t)SUPERFRIENDO_S0_MAX_ADVANCE) return SUPERFRIENDO_INVALID_ARGUMENT;
  before = m->core.s0.state.clock;
  frames_before = m->core.s0.state.snes_frame_id;
  audio_before = m->core.s0.state.snes_audio_samples_total;
  if (before > SUPERFRIENDO_RUN_TARGET_MAX || units > SUPERFRIENDO_RUN_TARGET_MAX - before) return SUPERFRIENDO_INVALID_ARGUMENT;
  target = before + units;
  run = superfriendo_core_sys_run(&m->core.s0.state, target);
  if (run != SUPERFRIENDO_RUN_TARGET || m->core.s0.state.clock < before ||
      m->core.s0.state.snes_frame_id < frames_before ||
      m->core.s0.state.snes_frame_id - frames_before > 1u) return SUPERFRIENDO_BAD_STATE;
  if (m->core.s0.state.snes_audio_samples_total < audio_before ||
      m->core.s0.state.snes_audio_samples_total - audio_before > UINT32_MAX) return SUPERFRIENDO_BAD_STATE;
  m->last_master_delta = m->core.s0.state.clock - before;
  m->last_audio_samples = (uint32_t)(m->core.s0.state.snes_audio_samples_total - audio_before);
  m->advanced = 1u;
  out->ticks = m->core.s0.state.clock;
  out->frames = m->core.s0.state.snes_frame_id;
  out->events_applied = m->core.s0.state.snes_input_applied;
  out->latch_xor = 0u;
  out->scratch_lo = 0u;
  out->scratch_hi = 0u;
  out->audio_samples_total = m->core.s0.state.snes_audio_samples_total;
  out->time_consumed = m->last_master_delta;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_read_video(const superfriendo_machine *m, superfriendo_video_desc *desc, uint8_t *buf,
                          uint32_t capacity, uint32_t *needed) {
  uint32_t w;
  uint32_t h;
  uint32_t need;
  uint32_t i;
  if (m == NULL || desc == NULL || needed == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (buf == NULL && capacity > 0u) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind == MACHINE_KIND_S0) {
    const superfriendo_core_sys *s = &m->core.s0.state;
    if (m->content == NULL || m->advanced == 0u || s->snes_pending_frame == 0u ||
        s->snes_frame_id == 0u || s->snes_frame_time == 0u || s->snes_field != SUPERFRIENDO_VIDEO_FIELD_NONINTERLACED ||
        s->snes_region != SUPERFRIENDO_SNES_REGION_NTSC)
      return SUPERFRIENDO_BAD_STATE;
    w = SUPERFRIENDO_SNES_VISIBLE_WIDTH;
    h = SUPERFRIENDO_SNES_VISIBLE_HEIGHT;
    need = w * h * 2u;
    if (buf != NULL && capacity < need) {
      *needed = need;
      return SUPERFRIENDO_BUFFER_TOO_SMALL;
    }
    if (buf != NULL) {
      for (i = 0u; i < SUPERFRIENDO_SNES_FRAME_BYTES; i++) buf[i] = s->snes_framebuffer[i];
    }
    memset(desc, 0, sizeof(*desc));
    desc->width = w;
    desc->height = h;
    desc->format = SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE;
    desc->stride = w * 2u;
    desc->field = SUPERFRIENDO_VIDEO_FIELD_NONINTERLACED;
    desc->region = SUPERFRIENDO_VIDEO_REGION_NTSC;
    desc->time_consumed = s->snes_frame_time;
    *needed = need;
    return SUPERFRIENDO_OK;
  }
  if (m->kind != MACHINE_KIND_L0) return SUPERFRIENDO_BAD_STATE;
  if (superfriendo_core_l0_video_ready(&m->core.l0) == 0u) return SUPERFRIENDO_BAD_STATE;
  w = superfriendo_core_l0_video_width(&m->core.l0);
  h = superfriendo_core_l0_video_height(&m->core.l0);
  need = w * h * 2u;
  if (buf != NULL && capacity < need) {
    *needed = need;
    return SUPERFRIENDO_BUFFER_TOO_SMALL;
  }
  if (buf != NULL) superfriendo_core_l0_video_write(&m->core.l0, buf);
  memset(desc, 0, sizeof(*desc));
  desc->width = w;
  desc->height = h;
  desc->format = SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE;
  desc->stride = w * 2u;
  desc->field = 0u;
  desc->region = SUPERFRIENDO_VIDEO_REGION_NONE;
  desc->time_consumed = (uint64_t)m->core.l0.ticks_per_frame;
  *needed = need;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_read_audio(const superfriendo_machine *m, superfriendo_audio_desc *desc, uint8_t *buf,
                          uint32_t capacity, uint32_t *needed) {
  uint32_t samples;
  uint32_t need;
  if (m == NULL || desc == NULL || needed == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (buf == NULL && capacity > 0u) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind == MACHINE_KIND_S0) {
    samples = m->last_audio_samples;
    if (samples > UINT32_MAX / 4u) return SUPERFRIENDO_BAD_STATE;
    need = samples * 4u;
    if (m->content == NULL || m->advanced == 0u) return SUPERFRIENDO_BAD_STATE;
    if (buf != NULL && capacity < need) {
      *needed = need;
      return SUPERFRIENDO_BUFFER_TOO_SMALL;
    }
    /* 07-07: the DSP stream of the last advance, raw native 32 kHz S16LE stereo, rate untouched; all-zero without APU traffic. */
    if (buf != NULL && samples != 0u &&
        superfriendo_core_snes_audio_copy(&m->core.s0.state, m->core.s0.state.snes_audio_samples_total - (uint64_t)samples,
                                 samples, buf) == 0u) return SUPERFRIENDO_BAD_STATE;
    memset(desc, 0, sizeof(*desc));
    desc->rate = SUPERFRIENDO_S0_AUDIO_RATE_HZ;
    desc->channels = 2u;
    desc->format = SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO;
    desc->samples = samples;
    desc->time_consumed = m->last_master_delta;
    *needed = need;
    return SUPERFRIENDO_OK;
  }
  if (m->core.l0.loaded == 0u || m->core.l0.advanced == 0u) return SUPERFRIENDO_BAD_STATE;
  samples = superfriendo_core_l0_audio_samples(&m->core.l0);
  need = samples * 4u;
  if (buf != NULL && capacity < need) {
    *needed = need;
    return SUPERFRIENDO_BUFFER_TOO_SMALL;
  }
  if (buf != NULL) superfriendo_core_l0_audio_write(&m->core.l0, buf);
  memset(desc, 0, sizeof(*desc));
  desc->rate = m->core.l0.audio_rate;
  desc->channels = 2u;
  desc->format = SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO;
  desc->samples = samples;
  desc->time_consumed = (uint64_t)m->core.l0.last_units;
  *needed = need;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_read_report(const superfriendo_machine *m, uint8_t *buf, uint32_t capacity,
                           uint32_t *needed) {
  uint32_t i;
  if (m == NULL || needed == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (buf == NULL && capacity > 0u) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  if (buf != NULL && capacity < SUPERFRIENDO_S0_REPORT_BYTES) {
    *needed = SUPERFRIENDO_S0_REPORT_BYTES;
    return SUPERFRIENDO_BUFFER_TOO_SMALL;
  }
  if (buf != NULL) {
    for (i = 0u; i < SUPERFRIENDO_S0_REPORT_BYTES; i++) {
      buf[i] = m->core.s0.state.wram[0x1F00u + i];
    }
  }
  *needed = SUPERFRIENDO_S0_REPORT_BYTES;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_read_wram(const superfriendo_machine *m, uint32_t offset, uint8_t *buf, uint32_t length) {
  if (m == NULL || buf == NULL || length == 0u) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  if (offset > SUPERFRIENDO_S0_WRAM_BYTES || length > SUPERFRIENDO_S0_WRAM_BYTES - offset) return SUPERFRIENDO_INVALID_ARGUMENT;
  memcpy(buf, &m->core.s0.state.wram[offset], length);
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_snapshot(const superfriendo_machine *m, uint8_t *buf, uint32_t capacity, uint32_t *needed) {
  const char *why = (const char *)0;
  if (m == NULL || needed == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (buf == NULL && capacity > 0u) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  if (superfriendo_core_snes_snapshot_refusal(&m->core.s0) != (const char *)0) return SUPERFRIENDO_UNSUPPORTED; /* before any size query (B3) */
  if (m->core.s0.state.fault != SUPERFRIENDO_FAULT_NONE) return SUPERFRIENDO_UNSUPPORTED;
  if (buf == NULL || capacity < SUPERFRIENDO_SNAPSHOT_BYTES) {
    *needed = SUPERFRIENDO_SNAPSHOT_BYTES;
    return buf == NULL ? SUPERFRIENDO_OK : SUPERFRIENDO_BUFFER_TOO_SMALL;
  }
  if (superfriendo_core_snes_snapshot_write(&m->core.s0, m->advanced, m->last_audio_samples, m->last_master_delta, buf,
                                   capacity, &why) != SUPERFRIENDO_SNAPSHOT_BYTES) return SUPERFRIENDO_UNSUPPORTED;
  *needed = SUPERFRIENDO_SNAPSHOT_BYTES;
  return SUPERFRIENDO_OK;
}

_Static_assert(sizeof(superfriendo_trace_record) == sizeof(superfriendo_core_trace) && sizeof(superfriendo_trace_record) == 24u,
               "public trace record must equal the core record");
_Static_assert(offsetof(superfriendo_trace_record, t_start) == offsetof(superfriendo_core_trace, t_start) &&
                   offsetof(superfriendo_trace_record, w0) == offsetof(superfriendo_core_trace, w0) &&
                   offsetof(superfriendo_trace_record, w1) == offsetof(superfriendo_core_trace, w1) &&
                   offsetof(superfriendo_trace_record, cost) == offsetof(superfriendo_core_trace, cost) &&
                   offsetof(superfriendo_trace_record, stall) == offsetof(superfriendo_core_trace, stall),
               "public trace record layout must equal the core record layout");

/* The public fault codes and stages must equal the core values captured above. */
_Static_assert(SUPERFRIENDO_FAULT_NONE == SUPERFRIENDO_CORE_FAULT_NONE && SUPERFRIENDO_FAULT_UNIMPLEMENTED == SUPERFRIENDO_CORE_FAULT_UNIMPLEMENTED &&
                   SUPERFRIENDO_FAULT_INVARIANT == SUPERFRIENDO_CORE_FAULT_INVARIANT && SUPERFRIENDO_FAULT_TIME_RANGE == SUPERFRIENDO_CORE_FAULT_TIME_RANGE,
               "public fault codes must equal the core fault codes");
_Static_assert(SUPERFRIENDO_FAULT_STAGE_NONE == SUPERFRIENDO_CORE_STAGE_NONE && SUPERFRIENDO_FAULT_STAGE_CPU_DECODE == SUPERFRIENDO_CORE_STAGE_CPU_DECODE &&
                   SUPERFRIENDO_FAULT_STAGE_CPU_UNIMPLEMENTED == SUPERFRIENDO_CORE_STAGE_CPU_UNIMPLEMENTED &&
                   SUPERFRIENDO_FAULT_STAGE_CPU_INVARIANT == SUPERFRIENDO_CORE_STAGE_CPU_INVARIANT &&
                   SUPERFRIENDO_FAULT_STAGE_SCHED == SUPERFRIENDO_CORE_STAGE_SCHED && SUPERFRIENDO_FAULT_STAGE_BUS == SUPERFRIENDO_CORE_STAGE_BUS &&
                   SUPERFRIENDO_FAULT_STAGE_EVENT == SUPERFRIENDO_CORE_STAGE_EVENT && SUPERFRIENDO_FAULT_STAGE_DMA == SUPERFRIENDO_CORE_STAGE_DMA,
               "public fault stages must equal the core fault stages");
/* The public halt values must equal the core values captured above. */
_Static_assert(SUPERFRIENDO_HALT_RUN == SUPERFRIENDO_CORE_HALT_RUN && SUPERFRIENDO_HALT_WAI == SUPERFRIENDO_CORE_HALT_WAI &&
                   SUPERFRIENDO_HALT_STP == SUPERFRIENDO_CORE_HALT_STP,
               "public halt values must equal the core halt values");
/* The public record mirrors the core block field for field. The core block sits at the tail of superfriendo_core_sys
 * (absolute offsets near 529744), while the public record starts at 0, so compare block-relative deltas. */
_Static_assert(offsetof(superfriendo_fault_info, code) == 0u, "public fault record must start at code");
_Static_assert(offsetof(superfriendo_core_sys, fault_stage) - offsetof(superfriendo_core_sys, fault_code) ==
                   offsetof(superfriendo_fault_info, stage) - offsetof(superfriendo_fault_info, code),
               "public fault record stage delta must match the core block");
_Static_assert(offsetof(superfriendo_core_sys, fault_pc) - offsetof(superfriendo_core_sys, fault_code) ==
                   offsetof(superfriendo_fault_info, pc) - offsetof(superfriendo_fault_info, code),
               "public fault record pc delta must match the core block");
_Static_assert(offsetof(superfriendo_core_sys, fault_pbr) - offsetof(superfriendo_core_sys, fault_code) ==
                   offsetof(superfriendo_fault_info, pbr) - offsetof(superfriendo_fault_info, code),
               "public fault record pbr delta must match the core block");
_Static_assert(offsetof(superfriendo_core_sys, fault_opcode) - offsetof(superfriendo_core_sys, fault_code) ==
                   offsetof(superfriendo_fault_info, opcode) - offsetof(superfriendo_fault_info, code),
               "public fault record opcode delta must match the core block");
_Static_assert(offsetof(superfriendo_core_sys, fault_clock) - offsetof(superfriendo_core_sys, fault_code) ==
                   offsetof(superfriendo_fault_info, clock) - offsetof(superfriendo_fault_info, code),
               "public fault record clock delta must match the core block");

superfriendo_status superfriendo_trace_count(const superfriendo_machine *m, uint64_t *records, uint64_t *dma_bytes) {
  if (m == NULL || records == NULL || dma_bytes == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  superfriendo_core_snes_trace_counters(&m->core.s0.state, records, dma_bytes);
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_trace_read(const superfriendo_machine *m, uint64_t ordinal, superfriendo_trace_record *out) {
  superfriendo_core_trace rec;
  if (m == NULL || out == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  if (superfriendo_core_snes_trace_read(&m->core.s0.state, ordinal, &rec) == 0u) return SUPERFRIENDO_INVALID_ARGUMENT;
  out->t_start = rec.t_start;
  out->w0 = rec.w0;
  out->w1 = rec.w1;
  out->cost = rec.cost;
  out->stall = rec.stall;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_read_fault(const superfriendo_machine *m, superfriendo_fault_info *out) {
  if (m == NULL || out == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  memset(out, 0, sizeof *out);
  out->code = m->core.s0.state.fault_code;
  out->stage = m->core.s0.state.fault_stage;
  out->pc = m->core.s0.state.fault_pc;
  out->pbr = m->core.s0.state.fault_pbr;
  out->opcode = m->core.s0.state.fault_opcode;
  out->clock = m->core.s0.state.fault_clock;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_read_admission(const superfriendo_machine *m, superfriendo_admission_info *out) {
  if (m == NULL || out == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  memset(out, 0, sizeof *out);
  out->source_bytes = m->core.s0.cart.admit.source_bytes;
  out->mapped_bytes = m->core.s0.cart.admit.mapped_bytes;
  out->mapping = m->core.s0.cart.admit.mapping;
  out->mapping_source = m->core.s0.cart.admit.mapping_source;
  out->region_source = m->core.s0.cart.admit.region_source;
  out->size_source = m->core.s0.cart.admit.size_source;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_read_observation(const superfriendo_machine *m, superfriendo_observation *out) {
  if (m == NULL || out == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  memset(out, 0, sizeof *out);
  out->pc = m->core.s0.state.pc;
  out->pbr = m->core.s0.state.pbr;
  out->halt = m->core.s0.state.halt;
  out->backdrop_rgb565 = superfriendo_core_snes_backdrop(&m->core.s0.state);
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_restore(superfriendo_machine *m, const uint8_t *bytes, uint32_t size, const char **refusal_id,
                       superfriendo_progress *progress_out) {
  const char *why;
  uint32_t advanced;
  uint32_t last_audio_samples;
  uint64_t last_master_delta;
  if (m == NULL || bytes == NULL || progress_out == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) {
    if (refusal_id != NULL) *refusal_id = "snapshot.profile";
    return SUPERFRIENDO_UNSUPPORTED;
  }
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  why = superfriendo_core_snes_snapshot_refusal(&m->core.s0); /* before parsing (B3) */
  if (why != (const char *)0) {
    if (refusal_id != NULL) *refusal_id = why;
    return SUPERFRIENDO_UNSUPPORTED;
  }
  why = superfriendo_core_snes_snapshot_restore(&m->core.s0, bytes, size, &advanced, &last_audio_samples, &last_master_delta);
  if (why != (const char *)0) {
    if (refusal_id != NULL) *refusal_id = why;
    return SUPERFRIENDO_UNSUPPORTED;
  }
  m->advanced = advanced;
  m->last_audio_samples = last_audio_samples;
  m->last_master_delta = last_master_delta;
  progress_out->ticks = m->core.s0.state.clock;
  progress_out->frames = m->core.s0.state.snes_frame_id;
  progress_out->events_applied = m->core.s0.state.snes_input_applied;
  progress_out->latch_xor = 0u;
  progress_out->scratch_lo = 0u;
  progress_out->scratch_hi = 0u;
  progress_out->audio_samples_total = m->core.s0.state.snes_audio_samples_total;
  progress_out->time_consumed = last_master_delta;
  if (refusal_id != NULL) *refusal_id = NULL;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_sram_export(const superfriendo_machine *m, uint8_t *buf, uint32_t capacity, uint32_t *needed) {
  uint32_t total;
  if (m == NULL || needed == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (buf == NULL && capacity > 0u) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  total = superfriendo_core_snes_sram_export_size(&m->core.s0);
  if (superfriendo_core_snes_sram_gate(&m->core.s0) == 1u || total == 0u) return SUPERFRIENDO_UNSUPPORTED; /* no battery RAM */
  if (buf == NULL) {
    *needed = total;
    return SUPERFRIENDO_OK;
  }
  if (capacity < total) {
    *needed = total;
    return SUPERFRIENDO_BUFFER_TOO_SMALL;
  }
  if (superfriendo_core_snes_sram_export(&m->core.s0, buf, capacity) != total) return SUPERFRIENDO_UNSUPPORTED;
  *needed = total;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_sram_import(superfriendo_machine *m, const uint8_t *bytes, uint32_t size, const char **refusal_id) {
  const char *why;
  uint32_t gate;
  if (m == NULL || bytes == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) {
    if (refusal_id != NULL) *refusal_id = "sram.unsupported";
    return SUPERFRIENDO_UNSUPPORTED;
  }
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  gate = superfriendo_core_snes_sram_gate(&m->core.s0);
  if (gate == 1u) {
    if (refusal_id != NULL) *refusal_id = "sram.unsupported";
    return SUPERFRIENDO_UNSUPPORTED;
  }
  if (gate == 2u) return SUPERFRIENDO_BAD_STATE; /* time has been consumed: the refusal id is left untouched */
  why = superfriendo_core_snes_sram_import(&m->core.s0, bytes, size);
  if (why != (const char *)0) {
    if (refusal_id != NULL) *refusal_id = why;
    return SUPERFRIENDO_UNSUPPORTED;
  }
  if (refusal_id != NULL) *refusal_id = NULL;
  return SUPERFRIENDO_OK;
}

superfriendo_status superfriendo_sram_view(superfriendo_machine *m, uint8_t **bytes, uint32_t *size) {
  if (m == NULL || bytes == NULL || size == NULL) return SUPERFRIENDO_INVALID_ARGUMENT;
  if (m->kind != MACHINE_KIND_S0) return SUPERFRIENDO_UNSUPPORTED;
  if (m->content == NULL) return SUPERFRIENDO_BAD_STATE;
  if (m->core.s0.cart.sram_allowed != 1u || m->core.s0.cart.sram_size == 0u ||
      m->core.s0.cart.sram_size > SUPERFRIENDO_SNES_SRAM_MAX_BYTES) return SUPERFRIENDO_UNSUPPORTED;
  *bytes = m->core.s0.cart.sram;
  *size = m->core.s0.cart.sram_size;
  return SUPERFRIENDO_OK;
}

const char *superfriendo_status_name(superfriendo_status s) {
  switch (s) {
    case SUPERFRIENDO_OK: return "OK";
    case SUPERFRIENDO_INVALID_ARGUMENT: return "INVALID_ARGUMENT";
    case SUPERFRIENDO_UNSUPPORTED: return "UNSUPPORTED";
    case SUPERFRIENDO_BUFFER_TOO_SMALL: return "BUFFER_TOO_SMALL";
    case SUPERFRIENDO_RESOURCE_EXHAUSTED: return "RESOURCE_EXHAUSTED";
    case SUPERFRIENDO_BAD_STATE: return "BAD_STATE";
    default: return "UNKNOWN";
  }
}
