/*
 * expect.h - the expectation engine of the harness (plan 01-06, D-16, D-19, RUN-02).
 *
 * An expectation file holds hand-derived assertions; the engine never produces a value, it only
 * compares. Grammar (ASCII, LF only; a final line without LF is accepted):
 *   # comment                         the arithmetic behind each assertion goes in these lines
 *   (blank line)
 *   assert ID FIELD OP VALUE          exactly five single-space separated tokens
 * ID     1..32 characters of [a-z0-9-], unique in the file.
 * OP     ==   equal                  VALUE a number
 *        >=   at least               VALUE a number
 *        in   inclusive range        VALUE [A,B] with A <= B, no spaces
 * Number canonical decimal (no sign, no leading zeros) or 0x followed by 1..16 lowercase hex digits.
 * FIELD
 *   progress.NAME     NAME one of ticks frames events_applied latch_xor scratch_lo scratch_hi
 *                     audio_samples_total time_consumed (the final superfriendo_progress)
 *   video.frames      number of video frames the consumer read
 *   video.fN.w        width of the Nth video frame read (N from 0, below 64)
 *   video.fN.h        height of the Nth video frame read
 *   video.fN.px(X,Y)  the u16 pixel at column X, row Y of the Nth video frame (little-endian read
 *                     of the copied-out buffer)
 *   audio.chunks      number of audio chunks (one per advance)
 *   audio.fN.samples  sample frames in the Nth audio chunk read (the consumer advances 4 ticks at
 *                     a time, so for a 4-tick frame profile chunk N covers frame N)
 *   audio.fN.nonzero  sample frames in chunk N whose left or right value is not 0
 *   audio.fN.first_sign_change  smallest index i > 0 in chunk N where the sign of the left value
 *                     differs from the sign of sample 0; 0 if the sign never changes
 *   audio.samples_total  sample frames over all chunks
 *   audio.nonzero_total  sample frames with a non-zero left or right value over all chunks
 *   audio.distinct_values distinct S16 values over all samples, both channels (counts up to 64)
 *
 * Any deviation from the grammar, an unknown field, an over-limit file or a file without a
 * single assertion (it would judge nothing) is the refusal id
 * "expect.syntax" and no run is started. A field that names a frame or chunk the run never
 * produced makes its assertion fail (it is not a syntax error).
 */
#ifndef SUPERFRIENDO_EXPECT_H
#define SUPERFRIENDO_EXPECT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "superfriendo/superfriendo.h"

#define EXPECT_MAX_ASSERTS 64u
#define EXPECT_MAX_FRAMES 64u
#define EXPECT_MAX_PX_FRAME 1024u
#define EXPECT_WRAM_BYTES 131072u
#define EXPECT_MAX_LINE 256u
#define EXPECT_MAX_FILE 16384u
#define EXPECT_ID_MAX 32u
#define EXPECT_DISTINCT_CAP 64u

typedef struct expect_assert {
  char id[EXPECT_ID_MAX + 1u];
  char field[48]; /* for messages */
  int kind;
  uint32_t index; /* progress field number, or frame / chunk number N */
  uint32_t x, y;  /* pixel column and row */
  int op;
  uint64_t a, b;
  int px_have;    /* video.fN.px: the pixel was captured */
  uint64_t px_val;
} expect_assert;

typedef struct expect {
  expect_assert asserts[EXPECT_MAX_ASSERTS];
  uint32_t count;
  /* observations */
  uint64_t progress[8];
  int have_progress;
  uint64_t video_frames, audio_chunks;
  uint64_t audio_samples_total, audio_nonzero_total;
  uint8_t guest_report[SUPERFRIENDO_S0_REPORT_BYTES];
  int have_guest_report;
  int16_t distinct[EXPECT_DISTINCT_CAP];
  uint32_t distinct_count;
  struct {
    int have;
    uint32_t w, h;
  } frame[EXPECT_MAX_FRAMES];
  struct {
    int have;
    uint64_t samples, nonzero, first_sign_change;
  } chunk[EXPECT_MAX_FRAMES];
} expect;

/* Zero the observations and assertions. */
void expect_init(expect *e);

/* Parse an expectation file. Returns NULL or the static refusal id "expect.syntax". */
const char *expect_parse(expect *e, const char *text, size_t len);

/* Observations. `index` is the 0-based number of the frame / chunk in read order. */
void expect_video_frame(expect *e, uint64_t index, const superfriendo_video_desc *d, const uint8_t *px, uint32_t len);
/* Validate the descriptor and exact S16LE-stereo payload before recording it. Returns NULL on a
 * valid chunk, including a zero-sample chunk whose payload pointer is NULL, or a stable error id. */
const char *expect_audio_chunk(expect *e, uint64_t index, const superfriendo_audio_desc *d, const uint8_t *data,
                               uint32_t len);
void expect_guest_report(expect *e, const uint8_t *report, uint32_t len);
int expect_has_guest_verdict(const expect *e);
/* A guest.report.verdict or any guest.wram assertion: the semantic guest assertion an S0 run needs. */
int expect_has_guest_semantic(const expect *e);
/* Fill every guest.wram assertion through `read` (offset, destination, length; returns 0 on
 * success). Returns 0 on success or nonzero when a read failed (the assertion then stays unobserved). */
typedef int (*expect_wram_reader)(void *ctx, uint32_t offset, uint8_t *dst, uint32_t length);
int expect_collect_wram(expect *e, expect_wram_reader read, void *ctx);
/* Resume: seed the observation totals from the restored machine so frame and chunk indices continue the
 * straight-through numbering. Nonzero and distinct-value observations start empty (the tail only). */
void expect_seed_resumed(expect *e, uint64_t video_frames, uint64_t audio_chunks, uint64_t audio_samples_total);
void expect_final_progress(expect *e, const superfriendo_progress *p);

/* Print `ASSERT-OK ID` or `ASSERT-FAIL ID` (then one `assert-detail` line) per assertion, in file
 * order when out is non-NULL. A NULL stream evaluates without printing. Returns the number of failed
 * assertions. */
unsigned expect_evaluate(const expect *e, FILE *out);

#endif /* SUPERFRIENDO_EXPECT_H */
