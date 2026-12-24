/*
 * audio_stats.h - the one dependency-free audio measurement helper of the harness (Phase 73, AUD-01).
 *
 * Written from scratch for this repository; no code is copied from another project. It turns the
 * copied S16LE stereo sample bytes of a run into five integer metrics so audio can be observed
 * instead of eyeballed. It measures the MODEL STREAM ONLY: it makes no fidelity, waveform,
 * hardware or compatibility claim, and it never touches the core, the facade or a serialized state.
 *
 * Input is S16LE stereo in stream order (L0, R0, L1, R1, ...), decoded bytewise so the helper is
 * endian-independent. The accumulator is named audio_stats_accumulator to avoid the unrelated
 * audio_stats struct in tools/boot-live-analyze.c.
 *
 * The five metrics (all integer, no floats):
 *   frames             complete sample frames fed so far (len/4 accumulated); samples = 2*frames.
 *   dc_offset_milli    mean of both channels times 1000, rounded half away from zero, sign of the
 *                      sample sum, 0 for an empty stream. Computed as q*1000 + round(r*1000/n) with
 *                      q = sum/n and r = sum%n so the product never overflows.
 *   clip_fraction_ppm  count(sample == INT16_MIN or sample == INT16_MAX) * 1000000 / samples,
 *                      rounded half up, both rails and both channels, 0 when empty.
 *   nonuniform         adjacent unequal sample pairs in stream order, carrying the previous sample
 *                      across chunks, 0 when empty.
 *   rms                nearest-integer sqrt(sum_squares/samples): r = floor(sqrt(S/n)) then r++ when
 *                      4*(S - r*r*n) >= (4*r+1)*n, 0 when empty.
 *   peak               max |sample| computed in int32 so INT16_MIN is safe, 0 when empty.
 *
 * audio_stats_update returns NULL on success or a stable id string ("audio-stats.range") when the
 * input is refused (len % 4 != 0, a NULL pointer with len > 0, or any accumulator overflow). A
 * zero-length update is a no-op that preserves the carry. audio_stats_format writes one line:
 *   AUDIO-STATS frames=<F> dc_offset_milli=<D> clip_fraction_ppm=<C> nonuniform=<U> rms=<R> peak=<P>
 * with single spaces and no trailing space, and returns the snprintf result: >= cap means the line
 * was truncated, and a negative value means a metric cannot be represented (report audio-stats.range).
 */
#ifndef SUPERFRIENDO_AUDIO_STATS_H
#define SUPERFRIENDO_AUDIO_STATS_H

#include <stddef.h>
#include <stdint.h>

typedef struct audio_stats_accumulator {
  uint64_t frames;      /* complete sample frames: len/4 accumulated */
  uint64_t samples;     /* sample count: 2*frames */
  int64_t sum;          /* sum of every sample */
  uint64_t sum_squares; /* sum of v*v over every sample */
  uint64_t clip_count;  /* samples equal to INT16_MIN or INT16_MAX */
  uint64_t nonuniform;  /* adjacent unequal sample pairs in stream order */
  int32_t peak;         /* max |v| */
  int32_t prev;         /* previous sample in stream order */
  int have_prev;        /* 1 once prev holds a sample */
} audio_stats_accumulator;

void audio_stats_init(audio_stats_accumulator *st);

/* NULL on success, or the stable id "audio-stats.range" on refusal. */
const char *audio_stats_update(audio_stats_accumulator *st, const uint8_t *bytes, size_t len);

/* Returns the snprintf result: >= cap on truncation, negative on an unrepresentable metric. */
int audio_stats_format(const audio_stats_accumulator *st, char *buf, size_t cap);

#ifdef AUDIO_STATS_SELFTEST
/* Runs the 13 hand-derived cases; returns 0 when all pass, 1 otherwise. */
int audio_stats_selftest(void (*report)(const char *name, int pass));
#endif

#endif /* SUPERFRIENDO_AUDIO_STATS_H */
