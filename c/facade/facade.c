/*
 * facade.c - C ABI facade over the host-free diag-l0 core (contract: include/xkq/xkq.h).
 *
 * This file owns the allocator hooks, argument validation, status mapping and the
 * buffer rules. It never calls libc beyond the memory primitives (memcpy, memset) and
 * references only xkq_core_l0_* from the core (plan 01-09 checks both). Helpers are static
 * so the library exports exactly the xkq_ entry points and the core internals.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../core/l0_core.h"
#include "xkq/xkq.h"

struct xkq_machine {
  xkq_allocator alloc;
  uint8_t *content; /* facade-owned copy of the 32 content bytes, or NULL before the first load */
  xkq_core_l0 core;
};

_Static_assert(_Alignof(struct xkq_machine) <= 16, "machine alignment must be at most 16 (D-07)");
_Static_assert(sizeof(struct xkq_machine) <= 0xFFFFFFFFu, "machine size must fit the hook's uint32_t");

#define MACHINE_BYTES ((uint32_t)sizeof(struct xkq_machine))

/* Calls the allocation hook; a misaligned result counts as an allocation failure. */
static void *hook_alloc(const xkq_allocator *a, uint32_t bytes) {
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

xkq_status xkq_create(const char *profile_id, const xkq_allocator *alloc, xkq_machine **out,
                      const char **refusal_id) {
  struct xkq_machine *m;
  if (profile_id == NULL || alloc == NULL || out == NULL) return XKQ_INVALID_ARGUMENT;
  if (alloc->alloc == NULL || alloc->free == NULL) return XKQ_INVALID_ARGUMENT;
  if (!str_eq(profile_id, "diag-l0")) {
    if (refusal_id != NULL) *refusal_id = "profile.unsupported";
    return XKQ_UNSUPPORTED;
  }
  m = (struct xkq_machine *)hook_alloc(alloc, MACHINE_BYTES);
  if (m == NULL) return XKQ_RESOURCE_EXHAUSTED;
#ifndef XKQ_POISON_PROBE /* probe builds only (D-37b): let allocator poison reach the core's own init */
  memset(m, 0, sizeof(*m));
#endif
  m->alloc = *alloc;
  m->content = NULL;
  xkq_core_l0_init(&m->core);
  *out = m;
  if (refusal_id != NULL) *refusal_id = NULL;
  return XKQ_OK;
}

xkq_status xkq_destroy(xkq_machine **owned) {
  struct xkq_machine *m;
  xkq_allocator a;
  if (owned == NULL) return XKQ_INVALID_ARGUMENT;
  m = *owned;
  if (m == NULL) return XKQ_OK;
  a = m->alloc;
  if (m->content != NULL) a.free(a.ctx, m->content, XKQ_L0_CONTENT_SIZE);
  a.free(a.ctx, m, MACHINE_BYTES);
  *owned = NULL;
  return XKQ_OK;
}

xkq_status xkq_load(xkq_machine *m, const uint8_t *bytes, uint32_t size, uint64_t seed,
                    const char **refusal_id) {
  const char *why;
  uint8_t *copy;
  uint8_t *old;
  if (m == NULL || bytes == NULL) return XKQ_INVALID_ARGUMENT;
  why = xkq_core_l0_validate(bytes, size); /* borrowed bytes, before any allocation */
  if (why != NULL) {
    if (refusal_id != NULL) *refusal_id = why;
    return XKQ_UNSUPPORTED;
  }
  copy = (uint8_t *)hook_alloc(&m->alloc, XKQ_L0_CONTENT_SIZE);
  if (copy == NULL) return XKQ_RESOURCE_EXHAUSTED;
  memcpy(copy, bytes, XKQ_L0_CONTENT_SIZE);
  old = m->content;
  m->content = copy; /* swap: nothing before this line is observable */
  if (old != NULL) m->alloc.free(m->alloc.ctx, old, XKQ_L0_CONTENT_SIZE);
  xkq_core_l0_power_on(&m->core, copy, seed);
  if (refusal_id != NULL) *refusal_id = NULL;
  return XKQ_OK;
}

xkq_status xkq_set_input(xkq_machine *m, uint32_t port, uint32_t state, uint64_t at) {
  int32_t r;
  if (m == NULL) return XKQ_INVALID_ARGUMENT;
  if (m->core.loaded == 0u) return XKQ_BAD_STATE;
  r = xkq_core_l0_queue_input(&m->core, port, state, at);
  if (r == XKQ_CORE_OK) return XKQ_OK;
  if (r == XKQ_CORE_QUEUE_FULL) return XKQ_RESOURCE_EXHAUSTED;
  return XKQ_INVALID_ARGUMENT;
}

xkq_status xkq_advance(xkq_machine *m, uint64_t units, xkq_progress *out) {
  if (m == NULL || out == NULL) return XKQ_INVALID_ARGUMENT;
  if (m->core.loaded == 0u) return XKQ_BAD_STATE;
  if (units < 1u || units > XKQ_L0_MAX_ADVANCE) return XKQ_INVALID_ARGUMENT;
  xkq_core_l0_advance(&m->core, (uint32_t)units);
  out->ticks = m->core.ticks;
  out->frames = m->core.frames;
  out->events_applied = m->core.events_applied;
  out->latch_xor = m->core.latch_xor;
  out->scratch_lo = m->core.scratch_lo;
  out->scratch_hi = m->core.scratch_hi;
  out->audio_samples_total = m->core.audio_total;
  out->time_consumed = (uint64_t)m->core.last_units;
  return XKQ_OK;
}

xkq_status xkq_read_video(const xkq_machine *m, xkq_video_desc *desc, uint8_t *buf,
                          uint32_t capacity, uint32_t *needed) {
  uint32_t w;
  uint32_t h;
  uint32_t need;
  if (m == NULL || desc == NULL || needed == NULL) return XKQ_INVALID_ARGUMENT;
  if (buf == NULL && capacity > 0u) return XKQ_INVALID_ARGUMENT;
  if (xkq_core_l0_video_ready(&m->core) == 0u) return XKQ_BAD_STATE;
  w = xkq_core_l0_video_width(&m->core);
  h = xkq_core_l0_video_height(&m->core);
  need = w * h * 2u;
  if (buf != NULL && capacity < need) {
    *needed = need;
    return XKQ_BUFFER_TOO_SMALL;
  }
  if (buf != NULL) xkq_core_l0_video_write(&m->core, buf);
  memset(desc, 0, sizeof(*desc));
  desc->width = w;
  desc->height = h;
  desc->format = XKQ_VIDEO_FORMAT_15BIT_LE;
  desc->stride = w * 2u;
  desc->field = 0u;
  desc->reserved = 0u;
  desc->time_consumed = (uint64_t)m->core.ticks_per_frame;
  *needed = need;
  return XKQ_OK;
}

xkq_status xkq_read_audio(const xkq_machine *m, xkq_audio_desc *desc, uint8_t *buf,
                          uint32_t capacity, uint32_t *needed) {
  uint32_t samples;
  uint32_t need;
  if (m == NULL || desc == NULL || needed == NULL) return XKQ_INVALID_ARGUMENT;
  if (buf == NULL && capacity > 0u) return XKQ_INVALID_ARGUMENT;
  if (m->core.loaded == 0u || m->core.advanced == 0u) return XKQ_BAD_STATE;
  samples = xkq_core_l0_audio_samples(&m->core);
  need = samples * 4u;
  if (buf != NULL && capacity < need) {
    *needed = need;
    return XKQ_BUFFER_TOO_SMALL;
  }
  if (buf != NULL) xkq_core_l0_audio_write(&m->core, buf);
  memset(desc, 0, sizeof(*desc));
  desc->rate = m->core.audio_rate;
  desc->channels = 2u;
  desc->format = XKQ_AUDIO_FORMAT_S16LE_STEREO;
  desc->samples = samples;
  desc->time_consumed = (uint64_t)m->core.last_units;
  *needed = need;
  return XKQ_OK;
}

const char *xkq_status_name(xkq_status s) {
  switch (s) {
    case XKQ_OK: return "OK";
    case XKQ_INVALID_ARGUMENT: return "INVALID_ARGUMENT";
    case XKQ_UNSUPPORTED: return "UNSUPPORTED";
    case XKQ_BUFFER_TOO_SMALL: return "BUFFER_TOO_SMALL";
    case XKQ_RESOURCE_EXHAUSTED: return "RESOURCE_EXHAUSTED";
    case XKQ_BAD_STATE: return "BAD_STATE";
    default: return "UNKNOWN";
  }
}
