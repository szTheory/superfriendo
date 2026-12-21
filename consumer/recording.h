/*
 * recording.h - the input-recording parser of the harness (plan 01-05, D-18, RUN-02).
 *
 * The parser lives in the consumer, never in the core or the facade (COR-01): the core only
 * ever receives (port, state, at). Plain C17 with libc.
 *
 * Grammar (ASCII, LF only):
 *   line 1            XKQR 1
 *   header, in order  profile=ID  time_unit=UNIT  content_sha256=64 lowercase hex
 *                     content_size=DEC  seed=16 lowercase hex  end=DEC
 *   separator         ---
 *   events            at=DEC port=DEC state=HHHH   (4 lowercase hex; at strictly increasing
 *                     and below the exclusive requested `end`; a state is effective from `at`
 *                     inclusive. An atomic instruction may consume time past the requested end.)
 * Units are profile-owned: diag-l0 uses `tick`; s0-ntsc-lorom uses `master-clock`.
 * Limits: at most 4096 events, end 1..600000000 units (about 1678 NTSC frames of master clocks), lines at most 128 bytes, file at most 1 MiB.
 *
 * Every refusal is a static string of the form "recording.ID"; success is NULL. A refusal
 * means no run is started.
 */
#ifndef SUPERFRIENDO_RECORDING_H
#define SUPERFRIENDO_RECORDING_H

#include <stddef.h>
#include <stdint.h>

#define REC_MAX_EVENTS 4096u
#define REC_MAX_END 600000000u
#define REC_MAX_LINE 128u
#define REC_MAX_FILE (1024u * 1024u)

typedef struct rec_event {
  uint64_t at;
  uint32_t port;
  uint32_t state;
} rec_event;

typedef struct rec_recording {
  char profile[33];
  char time_unit[17];
  uint8_t content_sha256[32]; /* decoded from the header */
  uint32_t content_size;
  uint64_t seed;
  uint64_t end;
  uint32_t event_count;
  rec_event events[REC_MAX_EVENTS];
} rec_recording;

/* Parse `len` bytes. Returns NULL on success or a static refusal id. `out` is zeroed first. */
const char *rec_parse(const uint8_t *buf, size_t len, rec_recording *out);

/* Compare the content the recording names with the bytes actually loaded:
 * "recording.content-size" or "recording.content-hash", else NULL. */
const char *rec_check_content(const rec_recording *r, const uint8_t *bytes, size_t size);

/* Content identity digest: delegates to the harness SHA-256 helper (consumer/sha256.c). */
void rec_sha256(const uint8_t *data, size_t len, uint8_t out[32]);

#endif /* SUPERFRIENDO_RECORDING_H */
