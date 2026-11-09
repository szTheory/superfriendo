/*
 * xkq.h - C facade of the emulator core (walking-skeleton slice, plan 01-04).
 *
 * This header is experimental (EXPERIMENTAL). There is no ABI promise and no API version: names, signatures and
 * behaviour may change in any commit. Every identifier here derives from the
 * registered prefix in docs/identifiers.tsv. The only machine profile that exists
 * is the original diagnostic toy machine `diag-l0`; it is not an SNES.
 *
 * BEHAVIOURAL CONTRACT (this comment block is the contract; tests assert it)
 *
 * Types. Fixed-width types only; no size_t, no pointer-sized fields in any
 * descriptor. The machine is opaque.
 *
 * Status. Every entry point except xkq_status_name returns an xkq_status:
 *   XKQ_OK                 success.
 *   XKQ_INVALID_ARGUMENT   the call is malformed: a required pointer is NULL, a value
 *                          is out of range, a buffer rule is broken, an input event
 *                          is out of order. The machine is unchanged.
 *   XKQ_UNSUPPORTED        the call is well formed but the profile refuses the
 *                          request (unknown profile id, content the profile does not
 *                          accept). A static refusal id names the cause.
 *   XKQ_BUFFER_TOO_SMALL   the caller buffer is smaller than *needed.
 *   XKQ_RESOURCE_EXHAUSTED an allocator hook returned NULL (or a pointer that is not
 *                          16-byte aligned) or the input queue (16 events) is full.
 *   XKQ_BAD_STATE          the call is not valid in the current lifecycle state.
 * On any failure every out-parameter is left untouched, except `*needed` where the
 * buffer rules below say it is written, and `*refusal_id` on a refusal.
 *
 * Refusals. Where a call has a `refusal_id` out-parameter, an UNSUPPORTED result
 * stores a static, NUL-terminated, never-owned, never-freed string there (for example
 * "profile.unsupported", "content.size"). On success `*refusal_id` is set to NULL.
 * `refusal_id` itself may be NULL, in which case nothing is stored.
 *
 * Ownership. The caller owns every buffer it passes in. `bytes` given to xkq_load is
 * borrowed for the duration of the call only; the machine keeps its own copy. The
 * machine never returns a pointer into its own state. xkq_destroy releases everything
 * the machine allocated.
 *
 * Allocator. There is no default: xkq_create requires both hooks. `alloc` returns
 * memory aligned to at least 16 bytes or NULL; `free` receives the pointer and the
 * same byte count that was requested (so arena allocators work). There is no realloc.
 * The hooks must not re-enter the machine and are the only callbacks the machine
 * ever makes. The machine allocates ONLY inside xkq_create (one block) and xkq_load
 * (one block for the content copy); xkq_advance, xkq_set_input and the read calls
 * never call a hook.
 *
 * Lifecycle. create -> load -> (set_input | advance | read)* -> destroy, and load may
 * be called again on a loaded machine (it replaces the content and powers on again).
 * The host serializes all calls on one instance; different instances are independent.
 *   xkq_create    validates the profile id, allocates, initialises. An unknown profile
 *                 is UNSUPPORTED with refusal "profile.unsupported" and `*out` is left
 *                 untouched. Only "diag-l0" (XKQ_SUPPORTED_PROFILES) is accepted.
 *   xkq_destroy   `xkq_destroy(NULL)` is INVALID_ARGUMENT; `xkq_destroy(&p)` with
 *                 `p == NULL` is an OK no-op; otherwise it frees and sets `*owned` to
 *                 NULL.
 *   xkq_load      order: validate the borrowed bytes, allocate the copy, copy, swap
 *                 the pointer, free the previous copy, power on from `seed`. Nothing
 *                 observable changes before the swap, so a refused load (and a load
 *                 that fails to allocate) leaves the session exactly as it was; a
 *                 refused load on an unloaded machine leaves it unloaded. The power-on
 *                 state is a pure function of the content and `seed`; there is no
 *                 default seed and no host entropy.
 *   xkq_set_input before load is BAD_STATE. Events are timestamped in the profile
 *                 time unit (diag-l0: tick). `port` must be 0, `state` at most 0xFFFF,
 *                 `at` not before the current time (the progress `ticks`), and `at`
 *                 strictly after the previously queued event. At most 16 events are
 *                 queued; the 17th pending event is RESOURCE_EXHAUSTED.
 *   xkq_advance   before load is BAD_STATE. `units` is 1..64 in the profile time unit.
 *                 `out` receives the progress record after the advance.
 *
 * Outputs are pull and copy-out. xkq_read_video and xkq_read_audio describe the last
 * successful xkq_advance, are idempotent (reading twice yields identical bytes), and
 * do not change the machine. Before the first advance after load both are BAD_STATE;
 * xkq_read_video is also BAD_STATE when the last advance completed no frame.
 * Buffer rules (both reads): `m`, `desc` and `needed` must be non-NULL. `buf == NULL`
 * with `capacity == 0` is a size query: it returns OK, fills `desc`, and writes the
 * byte count to `*needed`. `buf == NULL` with `capacity > 0` is INVALID_ARGUMENT.
 * `capacity` smaller than the byte count is BUFFER_TOO_SMALL: only `*needed` is
 * written, `desc` and `buf` are untouched. Otherwise the bytes are written, `desc` is
 * filled and `*needed` is the byte count. Descriptors are zeroed before they are
 * filled, so no padding or stale value reaches a hash. All multi-byte values in
 * buffers are little-endian.
 *
 * Progress. xkq_progress is eight uint64_t fields: ticks, frames, events_applied,
 * latch_xor, audio_samples_total and time_consumed are derived from the input;
 * scratch_lo and scratch_hi are derived from the power-on seed (policy
 * "l0-splitmix64-v0"). time_consumed is the number of units the last advance took.
 */
#ifndef XKQ_XKQ_H
#define XKQ_XKQ_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XKQ_SUPPORTED_PROFILES "diag-l0"

typedef int32_t xkq_status;
#define XKQ_OK 0
#define XKQ_INVALID_ARGUMENT 1
#define XKQ_UNSUPPORTED 2
#define XKQ_BUFFER_TOO_SMALL 3
#define XKQ_RESOURCE_EXHAUSTED 4
#define XKQ_BAD_STATE 5

/* Video format 1: 15-bit colour, one uint16_t per pixel, little-endian. */
#define XKQ_VIDEO_FORMAT_15BIT_LE 1
/* Audio format 1: signed 16-bit little-endian, interleaved stereo (L then R). */
#define XKQ_AUDIO_FORMAT_S16LE_STEREO 1

typedef struct xkq_machine xkq_machine;

typedef struct xkq_allocator {
  void *ctx;
  void *(*alloc)(void *ctx, uint32_t bytes);
  void (*free)(void *ctx, void *ptr, uint32_t bytes);
} xkq_allocator;

typedef struct xkq_progress {
  uint64_t ticks;
  uint64_t frames;
  uint64_t events_applied;
  uint64_t latch_xor;
  uint64_t scratch_lo;
  uint64_t scratch_hi;
  uint64_t audio_samples_total;
  uint64_t time_consumed;
} xkq_progress;

typedef struct xkq_video_desc {
  uint32_t width;
  uint32_t height;
  uint32_t format;
  uint32_t stride; /* bytes per row */
  uint32_t field;
  uint32_t reserved;
  uint64_t time_consumed;
} xkq_video_desc;

typedef struct xkq_audio_desc {
  uint32_t rate;
  uint32_t channels;
  uint32_t format;
  uint32_t samples; /* sample frames (one L and one R value each) */
  uint64_t time_consumed;
} xkq_audio_desc;

xkq_status xkq_create(const char *profile_id, const xkq_allocator *alloc, xkq_machine **out,
                      const char **refusal_id);
xkq_status xkq_destroy(xkq_machine **owned);
xkq_status xkq_load(xkq_machine *m, const uint8_t *bytes, uint32_t size, uint64_t seed,
                    const char **refusal_id);
xkq_status xkq_set_input(xkq_machine *m, uint32_t port, uint32_t state, uint64_t at);
xkq_status xkq_advance(xkq_machine *m, uint64_t units, xkq_progress *out);
xkq_status xkq_read_video(const xkq_machine *m, xkq_video_desc *desc, uint8_t *buf,
                          uint32_t capacity, uint32_t *needed);
xkq_status xkq_read_audio(const xkq_machine *m, xkq_audio_desc *desc, uint8_t *buf,
                          uint32_t capacity, uint32_t *needed);
const char *xkq_status_name(xkq_status s);

#ifdef __cplusplus
}
#endif

#endif /* XKQ_XKQ_H */
