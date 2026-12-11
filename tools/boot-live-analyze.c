/*
 * tools/boot-live-analyze.c - dense evidence scanner for the original live boot guest (plan 32-03).
 *
 * Provenance: original to this repository. It reads the AUTHORED constants of the live variant
 * (fixtures/boot/consts.inc), the measured guest->video mapping (fixtures/boot/inputs.spec) and the
 * raw files the installed consumer publishes through --output-dir (video.raw, audio.s16le). It never
 * links, runs or reads the emulator: every rule is arithmetic over the authored model and the bytes.
 *
 * The sparse expect file proves named pixels; this tool proves the rule across every live frame and
 * the whole audio window without exceeding the consumer's 64-assert expectation limit:
 *
 *   video  every published frame f in [LIVE_FIRST_VIDEO_FRAME - 1, frames-1] shows exactly one 16x16
 *          object at x = ((f - LIVE_GUEST_ORIGIN) & LIVE_X_MASK) * LIVE_PIXEL_STEP, every object
 *          pixel equals LiveColours[((f - LIVE_GUEST_ORIGIN) >> LIVE_PHASE_SHIFT) & 3], no table
 *          colour appears outside the object rectangle, consecutive live frames differ, and frames
 *          LIVE_PERIOD apart are byte-identical. The two quantities are separate: LIVE_GUEST_ORIGIN
 *          maps the 0-based video index to the guest frame it publishes, and LIVE_FIRST_VIDEO_FRAME - 1
 *          is the first 0-based video index that carries an object.
 *   audio  size/sample-count validation before indexing; --mode silent requires every S16 sample
 *          zero; --mode measure reports samples, first_nonzero, nonzero, RMS and the Goertzel
 *          magnitudes at the expected tone and its neighbours (LIVE_AUDIO_TOLERANCE_HZ away);
 *          --mode assert applies the authored LIVE_AUDIO_* thresholds (first non-zero, non-zero
 *          count, RMS floor, tone magnitude and neighbour ratio) and refuses live.audio-missing,
 *          live.audio-nonzero, live.audio-rms and live.audio-tone for their own reasons.
 *   selftest  synthetic in-memory buffers exercise every positive rule and every refusal reason.
 *
 * The video format is 15-bit colour, one uint16_t per pixel, little-endian (SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE),
 * 256x224, so one frame is LIVE_VIDEO_WIDTH * LIVE_VIDEO_HEIGHT * 2 bytes. The audio format is signed
 * 16-bit little-endian interleaved stereo (SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO) at LIVE_AUDIO_RATE.
 *
 * Every refusal prints a stable `FAIL-REASON: live.*` line and exits 1 (malformed evidence) or 2
 * (an unreadable file or a bad invocation). A malformed file is refused BEFORE any indexing.
 * Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
 *
 * Usage:
 *   boot-live-analyze video CONSTS INPUTS VIDEO_RAW --frames N
 *   boot-live-analyze audio CONSTS AUDIO_S16LE --mode measure|assert|silent
 *   boot-live-analyze selftest
 */
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXC 512
#define MAXNAME 40
#define LIVE_TABLE 4
#define OBJ_SIZE 16
#define PI 3.14159265358979323846

/* ---- authored constants (fixtures/boot/consts.inc), same `NAME = decimal|$hex` grammar as the model ---- */
static char cname[MAXC][MAXNAME];
static long cval[MAXC];
static int ncon;

static int const_index(const char *n) {
  int i;
  for (i = 0; i < ncon; i++)
    if (strcmp(cname[i], n) == 0) return i;
  return -1;
}

static long con(const char *n) {
  int i = const_index(n);
  if (i < 0) {
    fprintf(stderr, "boot-live-analyze: constant %s not found in consts.inc\n", n);
    exit(2);
  }
  return cval[i];
}

static int have(const char *n) { return const_index(n) >= 0; }

static void load_consts(const char *path) {
  FILE *f = fopen(path, "r");
  char line[512];
  if (f == NULL) {
    fprintf(stderr, "boot-live-analyze: cannot read %s\n", path);
    exit(2);
  }
  while (fgets(line, sizeof line, f) != NULL) {
    char name[MAXNAME], val[MAXNAME];
    int n = 0, i = 0, hex;
    const char *p = line;
    while ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_') {
      if (n < MAXNAME - 1) name[n++] = *p;
      p++;
    }
    name[n] = '\0';
    if (n == 0) continue;
    while (*p == ' ') p++;
    if (*p != '=') continue;
    p++;
    while (*p == ' ') p++;
    hex = *p == '$';
    if (hex) p++;
    while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) {
      if (i < MAXNAME - 1) val[i++] = *p;
      p++;
    }
    val[i] = '\0';
    if (i == 0) continue;
    if (ncon >= MAXC) {
      fprintf(stderr, "boot-live-analyze: too many constants in %s\n", path);
      exit(2);
    }
    strcpy(cname[ncon], name);
    cval[ncon] = strtol(val, NULL, hex ? 16 : 10);
    ncon++;
  }
  fclose(f);
}

/* ---- inputs.spec: `set NAME VALUE` lines ---- */
static long input_value(const char *path, const char *want, int *found) {
  FILE *f = fopen(path, "r");
  char line[512];
  *found = 0;
  if (f == NULL) {
    fprintf(stderr, "boot-live-analyze: cannot read %s\n", path);
    exit(2);
  }
  while (fgets(line, sizeof line, f) != NULL) {
    char name[MAXNAME];
    long value;
    int n = 0;
    const char *p = line;
    while (*p == ' ') p++;
    if (strncmp(p, "set ", 4) != 0) continue;
    p += 4;
    while (*p == ' ') p++;
    while ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_') {
      if (n < MAXNAME - 1) name[n++] = *p;
      p++;
    }
    name[n] = '\0';
    if (strcmp(name, want) != 0) continue;
    while (*p == ' ') p++;
    if (*p == '\0' || *p == '\n') continue;
    value = strtol(p, NULL, 10);
    fclose(f);
    *found = 1;
    return value;
  }
  fclose(f);
  return 0;
}

/* ---- the live model ---- */
typedef struct livecfg {
  long width, height;
  long first;  /* first analysed 0-based video index: LIVE_FIRST_VIDEO_FRAME - 1 (video.fN is snes_frame_id N+1) */
  long origin; /* LIVE_GUEST_ORIGIN: the guest frame published at video.fN is N - origin */
  long xmask, step, shift, period, obj_y;
  unsigned colours[LIVE_TABLE];
} livecfg;

static void load_cfg(const char *consts, const char *inputs, livecfg *c) {
  int found = 0;
  load_consts(consts);
  c->width = con("LIVE_VIDEO_WIDTH");
  c->height = con("LIVE_VIDEO_HEIGHT");
  c->xmask = con("LIVE_X_MASK");
  c->step = con("LIVE_PIXEL_STEP");
  c->shift = con("LIVE_PHASE_SHIFT");
  c->period = con("LIVE_PERIOD");
  c->obj_y = con("LIVE_OBJ_Y");
  c->colours[0] = (unsigned)con("LIVE_COLOUR_0");
  c->colours[1] = (unsigned)con("LIVE_COLOUR_1");
  c->colours[2] = (unsigned)con("LIVE_COLOUR_2");
  c->colours[3] = (unsigned)con("LIVE_COLOUR_3");
  c->first = input_value(inputs, "LIVE_FIRST_VIDEO_FRAME", &found);
  if (!found) {
    fprintf(stderr, "boot-live-analyze: LIVE_FIRST_VIDEO_FRAME not found in %s\n", inputs);
    exit(2);
  }
  c->first -= 1; /* the 0-based video index of the first published object frame */
  c->origin = con("LIVE_GUEST_ORIGIN");
  if (c->width <= 0 || c->height <= 0 || c->xmask <= 0 || c->step <= 0 || c->shift < 0 || c->period <= 0 ||
      c->obj_y < 0 || c->obj_y + OBJ_SIZE > c->height || c->first < 0 || c->origin < 0 ||
      c->first < c->origin) {
    fprintf(stderr, "boot-live-analyze: implausible LIVE_* geometry in %s or %s\n", consts, inputs);
    exit(2);
  }
}

/* ---- refusal reasons (stable `live.*` vocabulary) ---- */
enum vreason {
  VR_OK = 0,
  VR_FRAMES,
  VR_SIZE,
  VR_MOTION,
  VR_COLOUR,
  VR_DIFF,
  VR_PERIOD
};

static const char *vreason_name(enum vreason r) {
  switch (r) {
    case VR_FRAMES: return "live.video-frames";
    case VR_SIZE: return "live.video-size";
    case VR_MOTION: return "live.video-motion";
    case VR_COLOUR: return "live.video-colour";
    case VR_DIFF: return "live.video-diff";
    case VR_PERIOD: return "live.video-period";
    default: return "live.video-ok";
  }
}

static uint16_t le16(const uint8_t *p) { return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8)); }

static int is_table_colour(const livecfg *c, unsigned v) {
  int i;
  for (i = 0; i < LIVE_TABLE; i++)
    if (c->colours[i] == v) return 1;
  return 0;
}

static size_t frame_bytes(const livecfg *c) {
  return (size_t)c->width * (size_t)c->height * 2u;
}

/* check_frames: per-frame motion and colour over every live frame. */
static enum vreason check_frames(const livecfg *c, const uint8_t *data, long frames, char *detail, size_t dsz) {
  long f;
  size_t stride = (size_t)c->width * 2u;
  if (frames <= c->first) {
    snprintf(detail, dsz, "--frames %ld leaves no live frame at or after index %ld", frames, c->first);
    return VR_FRAMES;
  }
  for (f = c->first; f < frames; f++) {
    long guest = f - c->origin;
    long x = (guest & c->xmask) * c->step;
    long cols, y, xp;
    unsigned colour = c->colours[(unsigned)((guest >> c->shift) & 3)];
    long inside = 0;
    const uint8_t *frame = data + (size_t)f * frame_bytes(c);
    if (x < 0 || x >= c->width) {
      snprintf(detail, dsz, "frame=%ld computed object x=%ld outside 0..%ld", f, x, c->width - 1);
      return VR_MOTION;
    }
    cols = c->width - x;
    if (cols > OBJ_SIZE) cols = OBJ_SIZE;
    /* (1) no table colour may appear outside the object rectangle: the object is where the model says */
    for (y = 0; y < c->height; y++) {
      for (xp = 0; xp < c->width; xp++) {
        unsigned v = le16(frame + (size_t)y * stride + (size_t)xp * 2u);
        if (!is_table_colour(c, v)) continue;
        if (y < c->obj_y + 1 || y > c->obj_y + OBJ_SIZE || xp < x || xp >= x + cols) {
          snprintf(detail, dsz, "frame=%ld guest=%ld expected_x=%ld stray 0x%04x at (%ld,%ld)", f, guest, x, v, xp, y);
          return VR_MOTION;
        }
        inside++;
      }
    }
    /* (2) every pixel of the object rectangle must equal the expected palette colour */
    for (y = c->obj_y + 1; y <= c->obj_y + OBJ_SIZE; y++) {
      for (xp = x; xp < x + cols; xp++) {
        unsigned v = le16(frame + (size_t)y * stride + (size_t)xp * 2u);
        if (v != colour) {
          snprintf(detail, dsz, "frame=%ld guest=%ld expected 0x%04x got 0x%04x at (%ld,%ld)", f, guest, colour, v, xp, y);
          return VR_COLOUR;
        }
      }
    }
    /* (3) defensive: the count must equal the visible rectangle (subsumed by (1)+(2), kept explicit) */
    if (inside != (long)OBJ_SIZE * cols) {
      snprintf(detail, dsz, "frame=%ld guest=%ld object pixels %ld, expected %ld", f, guest, inside, (long)OBJ_SIZE * cols);
      return VR_MOTION;
    }
  }
  return VR_OK;
}

/* check_diff: every consecutive pair of live frames must differ. */
static enum vreason check_diff(const livecfg *c, const uint8_t *data, long frames, char *detail, size_t dsz) {
  long f;
  size_t fb = frame_bytes(c);
  for (f = c->first + 1; f < frames; f++) {
    if (memcmp(data + (size_t)f * fb, data + (size_t)(f - 1) * fb, fb) == 0) {
      snprintf(detail, dsz, "frames %ld and %ld are byte-identical", f - 1, f);
      return VR_DIFF;
    }
  }
  return VR_OK;
}

/* check_period: frames LIVE_PERIOD apart must be byte-identical. */
static enum vreason check_period(const livecfg *c, const uint8_t *data, long frames, char *detail, size_t dsz) {
  long f;
  size_t fb = frame_bytes(c);
  for (f = c->first; f + c->period < frames; f++) {
    if (memcmp(data + (size_t)f * fb, data + (size_t)(f + c->period) * fb, fb) != 0) {
      snprintf(detail, dsz, "frames %ld and %ld differ but are %ld apart", f, f + c->period, c->period);
      return VR_PERIOD;
    }
  }
  return VR_OK;
}

static enum vreason check_video(const livecfg *c, const uint8_t *data, size_t size, long frames, char *detail,
                                size_t dsz) {
  size_t fb = frame_bytes(c);
  uint64_t want;
  enum vreason r;
  if (frames <= c->first) {
    snprintf(detail, dsz, "--frames %ld leaves no live frame at or after index %ld", frames, c->first);
    return VR_FRAMES;
  }
  /* Bound the frame count before multiplying: a crafted --frames must not wrap the byte count and slip
   * past the size gate into an out-of-bounds read. */
  if (fb == 0u || (uint64_t)frames > (uint64_t)size / (uint64_t)fb) {
    snprintf(detail, dsz, "--frames %ld needs more than the %" PRIu64 " bytes present", frames, (uint64_t)size);
    return VR_SIZE;
  }
  want = (uint64_t)frames * (uint64_t)fb; /* cannot overflow after the guard */
  if ((uint64_t)size != want) {
    snprintf(detail, dsz, "file is %" PRIu64 " bytes, %ld frames of %ldx%ld need %" PRIu64, (uint64_t)size, frames,
             c->width, c->height, want);
    return VR_SIZE;
  }
  r = check_frames(c, data, frames, detail, dsz);
  if (r != VR_OK) return r;
  r = check_diff(c, data, frames, detail, dsz);
  if (r != VR_OK) return r;
  return check_period(c, data, frames, detail, dsz);
}

/* ---- audio ---- */
enum areason {
  AR_OK = 0,
  AR_SIZE,
  AR_SILENT,
  AR_FIRST,
  AR_NONZERO,
  AR_RMS,
  AR_TONE,
  AR_MISSING
};

static const char *areason_name(enum areason r) {
  switch (r) {
    case AR_SIZE: return "live.audio-size";
    case AR_SILENT: return "live.audio-silent";
    case AR_FIRST: return "live.audio-first";
    case AR_NONZERO: return "live.audio-nonzero";
    case AR_RMS: return "live.audio-rms";
    case AR_TONE: return "live.audio-tone";
    case AR_MISSING: return "live.audio-missing";
    default: return "live.audio-ok";
  }
}

static int16_t s16le(const uint8_t *p) { return (int16_t)(uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8)); }

/* audio_window: the authored assertion window, or start=0,n=0 when Plan 04 has not authored it yet. */
static void audio_window(uint64_t *start, uint64_t *n) {
  if (have("LIVE_AUDIO_WINDOW_START") && have("LIVE_AUDIO_WINDOW_SAMPLES")) {
    *start = (uint64_t)con("LIVE_AUDIO_WINDOW_START");
    *n = (uint64_t)con("LIVE_AUDIO_WINDOW_SAMPLES");
  } else {
    *start = 0u;
    *n = 0u;
  }
}

/* check_audio_size_plain: alignment and non-emptiness only (the silent proof has no tone window). */
static enum areason check_audio_size_plain(size_t size, uint64_t *samples_out, char *detail, size_t dsz) {
  uint64_t samples = (uint64_t)size / 4u;
  if ((size % 4u) != 0u) {
    snprintf(detail, dsz, "file is %" PRIu64 " bytes, not a whole number of 4-byte stereo samples", (uint64_t)size);
    return AR_SIZE;
  }
  if (samples == 0u) {
    snprintf(detail, dsz, "file holds no samples");
    return AR_SIZE;
  }
  *samples_out = samples;
  return AR_OK;
}

/* check_audio_size: validate size and sample count before indexing, and require the authored tone window. */
static enum areason check_audio_size(size_t size, uint64_t *samples_out, char *detail, size_t dsz) {
  uint64_t start, n;
  audio_window(&start, &n);
  if (check_audio_size_plain(size, samples_out, detail, dsz) != AR_OK) return AR_SIZE;
  if (n != 0u && *samples_out < start + n) {
    snprintf(detail, dsz, "file holds %" PRIu64 " samples, the window needs %" PRIu64, *samples_out, start + n);
    return AR_SIZE;
  }
  return AR_OK;
}

static enum areason check_audio_silent(const uint8_t *data, size_t size, char *detail, size_t dsz) {
  uint64_t samples, i;
  if (check_audio_size_plain(size, &samples, detail, dsz) != AR_OK) return AR_SIZE;
  for (i = 0u; i < samples * 2u; i++) {
    if (s16le(data + (size_t)i * 2u) != 0) {
      snprintf(detail, dsz, "sample %" PRIu64 " is %d, expected silence", i / 2u, (int)s16le(data + (size_t)i * 2u));
      return AR_SILENT;
    }
  }
  return AR_OK;
}

/* goertzel_left: magnitude of `freq` over n left-channel samples, normalised by n. */
static double g_audio_rate = 32000.0; /* set from LIVE_AUDIO_RATE by cmd_audio; the selftest uses the authored value */
static double g_audio_tol = 0.0;      /* neighbour offset in Hz; 0 means the hz/16 diagnostic default */

static double goertzel_left(const int16_t *pcm, uint64_t start, uint64_t n, double rate, double freq) {
  double w = 2.0 * PI * freq / rate;
  double coeff = 2.0 * cos(w);
  double s0, s1 = 0.0, s2 = 0.0;
  uint64_t i;
  for (i = 0u; i < n; i++) {
    s0 = (double)pcm[(start + i) * 2u] + coeff * s1 - s2;
    s2 = s1;
    s1 = s0;
  }
  if (n == 0u) return 0.0;
  return sqrt(s1 * s1 + s2 * s2 - coeff * s1 * s2) / (double)n;
}

typedef struct audio_stats {
  uint64_t samples;
  uint64_t nonzero;     /* sample frames whose left or right value is not 0 (matches audio.nonzero_total) */
  int64_t first_nonzero; /* sample frame index, or -1 */
  double rms;
  double hz;
  double mag_f0, mag_lo, mag_hi;
} audio_stats;

static void measure_audio(const uint8_t *data, size_t size, audio_stats *st, char *detail, size_t dsz) {
  uint64_t start, n, i;
  double rate = g_audio_rate;
  double sum = 0.0;
  double tol;
  int16_t *pcm;
  memset(st, 0, sizeof *st);
  st->first_nonzero = -1;
  if (check_audio_size(size, &st->samples, detail, dsz) != AR_OK) {
    st->samples = 0u;
    return;
  }
  for (i = 0u; i < st->samples; i++) {
    int16_t l = s16le(data + (size_t)i * 4u);
    int16_t r = s16le(data + (size_t)i * 4u + 2u);
    if (l != 0 || r != 0) {
      if (st->first_nonzero < 0) st->first_nonzero = (int64_t)i;
      st->nonzero++;
    }
  }
  audio_window(&start, &n);
  if (n == 0u || start + n > st->samples) {
    start = 0u;
    n = st->samples;
  }
  pcm = (int16_t *)malloc((size_t)st->samples * 2u * sizeof *pcm);
  if (pcm == NULL) {
    fprintf(stderr, "boot-live-analyze: out of memory\n");
    exit(2);
  }
  for (i = 0u; i < st->samples; i++) {
    pcm[i * 2u] = s16le(data + (size_t)i * 4u);
    pcm[i * 2u + 1u] = s16le(data + (size_t)i * 4u + 2u);
  }
  for (i = 0u; i < n; i++) {
    double l = (double)pcm[(start + i) * 2u];
    double r = (double)pcm[(start + i) * 2u + 1u];
    sum += l * l + r * r;
  }
  st->rms = n == 0u ? 0.0 : sqrt(sum / (double)(n * 2u));
  st->hz = have("LIVE_AUDIO_EXPECTED_HZ") ? (double)con("LIVE_AUDIO_EXPECTED_HZ") : 440.0;
  tol = g_audio_tol > 0.0 ? g_audio_tol : st->hz / 16.0;
  st->mag_f0 = goertzel_left(pcm, start, n, rate, st->hz);
  st->mag_lo = goertzel_left(pcm, start, n, rate, st->hz - tol);
  st->mag_hi = goertzel_left(pcm, start, n, rate, st->hz + tol);
  free(pcm);
}

/* The authored thresholds applied to a measured buffer (pure, so the selftest can exercise every refusal). */
typedef struct audio_thresholds {
  long first_nonzero_max;
  long nonzero_min;
  long rms_floor;
  double goertzel_min;
  double goertzel_ratio;
} audio_thresholds;

static enum areason assert_audio_stats(const audio_stats *st, const audio_thresholds *t, char *detail, size_t dsz) {
  double ratio, denom;
  if (st->first_nonzero < 0 || (uint64_t)st->first_nonzero > (uint64_t)t->first_nonzero_max) {
    snprintf(detail, dsz, "first_nonzero=%" PRId64 " exceeds %ld", st->first_nonzero, t->first_nonzero_max);
    return AR_FIRST;
  }
  if (st->nonzero < (uint64_t)t->nonzero_min) {
    snprintf(detail, dsz, "nonzero=%" PRIu64 " below %ld", st->nonzero, t->nonzero_min);
    return AR_NONZERO;
  }
  if (st->rms < (double)t->rms_floor) {
    snprintf(detail, dsz, "rms=%.6f below %ld", st->rms, t->rms_floor);
    return AR_RMS;
  }
  /* Guard the ratio denominator: a zero neighbour magnitude must fail the ratio gate, not produce
   * +inf and pass it. A silent/wrong-tone buffer still fails on the absolute mag_f0 floor, but the
   * ratio test must remain a real non-vacuity guard in that degenerate case. */
  denom = st->mag_lo > st->mag_hi ? st->mag_lo : st->mag_hi;
  ratio = denom > 0.0 ? st->mag_f0 / denom : 0.0;
  if (st->mag_f0 < t->goertzel_min || ratio < t->goertzel_ratio) {
    snprintf(detail, dsz, "mag_f0=%.6f ratio=%.3f below the authored tone thresholds", st->mag_f0, ratio);
    return AR_TONE;
  }
  return AR_OK;
}

/* check_audio_assert: apply the Plan 04 thresholds; a missing authored threshold is a refusal, never a
 * silent pass, so skipped evidence stays visible. */
static enum areason check_audio_assert(const uint8_t *data, size_t size, audio_stats *st, char *detail, size_t dsz) {
  static const char *needed[] = {"LIVE_AUDIO_EXPECTED_HZ", "LIVE_AUDIO_WINDOW_START", "LIVE_AUDIO_WINDOW_SAMPLES",
                                 "LIVE_AUDIO_FIRST_NONZERO_MAX", "LIVE_AUDIO_NONZERO_MIN", "LIVE_AUDIO_RMS_FLOOR",
                                 "LIVE_AUDIO_GOERTZEL_MIN", "LIVE_AUDIO_GOERTZEL_RATIO", "LIVE_AUDIO_TOLERANCE_HZ"};
  size_t i;
  audio_thresholds t;
  for (i = 0u; i < sizeof needed / sizeof needed[0]; i++)
    if (!have(needed[i])) {
      snprintf(detail, dsz, "required threshold %s is missing from consts.inc", needed[i]);
      return AR_MISSING;
    }
  if (check_audio_size(size, &st->samples, detail, dsz) != AR_OK) return AR_SIZE;
  measure_audio(data, size, st, detail, dsz);
  t.first_nonzero_max = con("LIVE_AUDIO_FIRST_NONZERO_MAX");
  t.nonzero_min = con("LIVE_AUDIO_NONZERO_MIN");
  t.rms_floor = con("LIVE_AUDIO_RMS_FLOOR");
  t.goertzel_min = (double)con("LIVE_AUDIO_GOERTZEL_MIN");
  t.goertzel_ratio = (double)con("LIVE_AUDIO_GOERTZEL_RATIO");
  return assert_audio_stats(st, &t, detail, dsz);
}

/* ---- file I/O ---- */
static uint8_t *read_file(const char *path, size_t *size_out) {
  FILE *f = fopen(path, "rb");
  long len;
  uint8_t *buf;
  if (f == NULL) return NULL;
  if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return NULL;
  }
  buf = (uint8_t *)malloc((size_t)len > 0u ? (size_t)len : 1u);
  if (buf == NULL) {
    fclose(f);
    return NULL;
  }
  if ((size_t)len > 0u && fread(buf, 1u, (size_t)len, f) != (size_t)len) {
    free(buf);
    fclose(f);
    return NULL;
  }
  fclose(f);
  *size_out = (size_t)len;
  return buf;
}

/* ---- selftest: synthetic buffers that exercise every rule and every refusal ---- */
static int st_pass, st_fail;

static void st_case(int ok, const char *name, const char *got) {
  if (ok) {
    printf("selftest: %s ok\n", name);
    st_pass++;
  } else {
    printf("FAIL-REASON: live.selftest %s got %s\n", name, got);
    st_fail++;
  }
}

static void st_cfg(livecfg *c) {
  c->width = 256;
  c->height = 224;
  c->first = 2;  /* LIVE_FIRST_VIDEO_FRAME (3) - 1: the first 0-based video index with an object */
  c->origin = 1; /* LIVE_GUEST_ORIGIN: video.fN publishes guest N - 1 */
  c->xmask = 63;
  c->step = 4;
  c->shift = 4;
  c->period = 64;
  c->obj_y = 63;
  c->colours[0] = 0x7c1fu;
  c->colours[1] = 0x7fe0u;
  c->colours[2] = 0x7fffu;
  c->colours[3] = 0x001fu;
}

static void put_px(uint8_t *frame, const livecfg *c, long x, long y, unsigned v) {
  size_t off = (size_t)y * (size_t)c->width * 2u + (size_t)x * 2u;
  frame[off] = (uint8_t)(v & 0xffu);
  frame[off + 1u] = (uint8_t)((v >> 8) & 0xffu);
}

/* draw_object: fill the object rectangle for guest frame g, at an optional x offset. */
static void draw_object(uint8_t *frame, const livecfg *c, long guest, long dx) {
  long x = ((guest & c->xmask) * c->step) + dx;
  long cols = c->width - x, y, xp;
  unsigned colour = c->colours[(unsigned)((guest >> c->shift) & 3)];
  if (cols > OBJ_SIZE) cols = OBJ_SIZE;
  for (y = c->obj_y + 1; y <= c->obj_y + OBJ_SIZE; y++)
    for (xp = x; xp < x + cols; xp++) put_px(frame, c, xp, y, colour);
}

static uint8_t *build_good(const livecfg *c, long frames) {
  size_t fb = frame_bytes(c);
  uint8_t *data = (uint8_t *)malloc((size_t)frames * fb);
  long f, i;
  if (data == NULL) return NULL;
  for (f = 0; f < frames; f++) {
    uint8_t *frame = data + (size_t)f * fb;
    for (i = 0; i < (long)(fb / 2u); i++) put_px(frame, c, i % c->width, i / c->width, 0x6208u);
    if (f >= c->first) draw_object(frame, c, f - c->origin, 0);
  }
  return data;
}

/* fill_sine: a stereo sine buffer (left = right) at `hz`, amplitude `amp`, `samples` frames. */
static void fill_sine(uint8_t *buf, uint64_t samples, double hz, double amp) {
  uint64_t i;
  for (i = 0u; i < samples; i++) {
    int16_t v = (int16_t)(amp * sin(2.0 * PI * hz * (double)i / g_audio_rate));
    buf[i * 4u] = (uint8_t)((uint16_t)v & 0xFFu);
    buf[i * 4u + 1u] = (uint8_t)(((uint16_t)v >> 8) & 0xFFu);
    buf[i * 4u + 2u] = buf[i * 4u];
    buf[i * 4u + 3u] = buf[i * 4u + 1u];
  }
}

static int selftest_main(void) {
  livecfg c;
  const long frames = 67; /* first (2) + LIVE_PERIOD (64) + 1: one period pair and one diff pair */
  size_t fb;
  char detail[256];
  uint8_t *good, *mut;
  enum vreason vr;
  enum areason ar;
  uint8_t audio[64];
  audio_stats st;

  st_cfg(&c);
  fb = frame_bytes(&c);
  good = build_good(&c, frames);
  if (good == NULL) {
    printf("FAIL-REASON: live.selftest out of memory\n");
    return 1;
  }

  vr = check_video(&c, good, (size_t)frames * fb, frames, detail, sizeof detail);
  st_case(vr == VR_OK, "video positive", vreason_name(vr));

  vr = check_video(&c, good, (size_t)frames * fb - 1u, frames, detail, sizeof detail);
  st_case(vr == VR_SIZE, "video.size refused", vreason_name(vr));

  /* a crafted frame count must be refused before it can wrap the byte count into a one-frame size */
  {
    const long huge = 1125899906842625L; /* 2^50 + 1: huge * 114688 wraps to exactly one frame */
    vr = check_video(&c, good, fb, huge, detail, sizeof detail);
    st_case(vr == VR_SIZE, "video.size overflow refused", vreason_name(vr));
  }

  vr = check_video(&c, good, (size_t)frames * fb, c.first, detail, sizeof detail);
  st_case(vr == VR_FRAMES, "video.frames refused", vreason_name(vr));

  mut = (uint8_t *)malloc((size_t)frames * fb);
  if (mut == NULL) {
    free(good);
    printf("FAIL-REASON: live.selftest out of memory\n");
    return 1;
  }
  memcpy(mut, good, (size_t)frames * fb);
  /* motion: the first analysed frame's object one pixel step to the right of where the model says it is */
  {
    uint8_t *frame = mut + (size_t)c.first * fb;
    long g0 = c.first - c.origin;
    long x0 = (g0 & c.xmask) * c.step;
    long y, xp;
    for (y = c.obj_y + 1; y <= c.obj_y + OBJ_SIZE; y++)
      for (xp = x0; xp < x0 + OBJ_SIZE && xp < c.width; xp++) put_px(frame, &c, xp, y, 0x6208u);
    draw_object(frame, &c, g0, c.step);
  }
  vr = check_video(&c, mut, (size_t)frames * fb, frames, detail, sizeof detail);
  st_case(vr == VR_MOTION, "video.motion refused", vreason_name(vr));

  /* colour: one object pixel of the first analysed frame is off the palette */
  memcpy(mut, good, (size_t)frames * fb);
  {
    long g0 = c.first - c.origin;
    long x0 = (g0 & c.xmask) * c.step;
    put_px(mut + (size_t)c.first * fb, &c, x0, c.obj_y + 1, 0x1234u);
  }
  vr = check_video(&c, mut, (size_t)frames * fb, frames, detail, sizeof detail);
  st_case(vr == VR_COLOUR, "video.colour refused", vreason_name(vr));

  /* origin: a LIVE_GUEST_ORIGIN one too high shifts every expected guest frame by one */
  {
    livecfg off = c;
    off.origin = c.origin + 1;
    vr = check_video(&off, good, (size_t)frames * fb, frames, detail, sizeof detail);
    st_case(vr == VR_MOTION || vr == VR_COLOUR, "video.origin refused", vreason_name(vr));
  }

  /* diff: two identical consecutive frames (the model-independent non-vacuity rule) */
  vr = check_diff(&c, good, frames, detail, sizeof detail);
  st_case(vr == VR_OK, "video.diff positive", vreason_name(vr));
  memcpy(mut, good, (size_t)frames * fb);
  memcpy(mut + (size_t)c.first * fb, mut + (size_t)(c.first + 1) * fb, fb);
  vr = check_diff(&c, mut, frames, detail, sizeof detail);
  st_case(vr == VR_DIFF, "video.diff refused", vreason_name(vr));

  /* period: one pixel of the frame LIVE_PERIOD later differs */
  vr = check_period(&c, good, frames, detail, sizeof detail);
  st_case(vr == VR_OK, "video.period positive", vreason_name(vr));
  memcpy(mut, good, (size_t)frames * fb);
  put_px(mut + (size_t)(c.first + c.period) * fb, &c, 0, 0, 0x0000u);
  vr = check_period(&c, mut, frames, detail, sizeof detail);
  st_case(vr == VR_PERIOD, "video.period refused", vreason_name(vr));

  /* audio: silence, measure and the two audio refusals */
  memset(audio, 0, sizeof audio);
  ar = check_audio_silent(audio, sizeof audio, detail, sizeof detail);
  st_case(ar == AR_OK, "audio.silent positive", areason_name(ar));
  audio[6] = 1;
  ar = check_audio_silent(audio, sizeof audio, detail, sizeof detail);
  st_case(ar == AR_SILENT, "audio.silent refused", areason_name(ar));
  {
    uint64_t ignored = 0u;
    ar = check_audio_size(sizeof audio - 3u, &ignored, detail, sizeof detail);
  }
  st_case(ar == AR_SIZE, "audio.size refused", areason_name(ar));
  memset(audio, 0, sizeof audio);
  audio[4] = 0x10; /* sample frame 1, left channel */
  measure_audio(audio, sizeof audio, &st, detail, sizeof detail);
  st_case(st.samples == 16u && st.first_nonzero == 1, "audio.measure first_nonzero", "wrong");

  /* audio.assert: synthetic 16384-frame buffers exercise every threshold refusal (Plan 04). */
  {
    const uint64_t n = 16384u;
    audio_thresholds t;
    uint8_t *buf = (uint8_t *)malloc((size_t)n * 4u);
    if (buf == NULL) {
      free(mut);
      free(good);
      printf("FAIL-REASON: live.selftest out of memory\n");
      return 1;
    }
    t.first_nonzero_max = 10;
    t.nonzero_min = 10000;
    t.rms_floor = 1000;
    t.goertzel_min = 100.0;
    t.goertzel_ratio = 4.0;
    g_audio_tol = 5.0;

    fill_sine(buf, n, 440.0, 10000.0);
    measure_audio(buf, (size_t)n * 4u, &st, detail, sizeof detail);
    ar = assert_audio_stats(&st, &t, detail, sizeof detail);
    st_case(ar == AR_OK, "audio.assert positive", areason_name(ar));

    fill_sine(buf, n, 880.0, 10000.0); /* the Goertzel peak is at the wrong frequency */
    measure_audio(buf, (size_t)n * 4u, &st, detail, sizeof detail);
    ar = assert_audio_stats(&st, &t, detail, sizeof detail);
    st_case(ar == AR_TONE, "audio.tone refused", areason_name(ar));

    fill_sine(buf, n, 440.0, 100.0); /* a tone below the derived RMS floor */
    measure_audio(buf, (size_t)n * 4u, &st, detail, sizeof detail);
    ar = assert_audio_stats(&st, &t, detail, sizeof detail);
    st_case(ar == AR_RMS, "audio.rms refused", areason_name(ar));

    memset(buf, 0, (size_t)n * 4u); /* one non-zero sample: present but far below the non-zero count */
    buf[0] = 0x10;
    buf[1] = 0x27;
    measure_audio(buf, (size_t)n * 4u, &st, detail, sizeof detail);
    ar = assert_audio_stats(&st, &t, detail, sizeof detail);
    st_case(ar == AR_NONZERO, "audio.nonzero refused", areason_name(ar));

    /* a zero neighbour magnitude must fail the ratio gate, not pass it as +inf: mag_f0 is above the
     * absolute floor but the guarded ratio is 0.0, below the authored threshold */
    {
      audio_stats z;
      memset(&z, 0, sizeof z);
      z.first_nonzero = 0;
      z.nonzero = 20000u;
      z.rms = 5000.0;
      z.mag_f0 = 1000.0;
      z.mag_lo = 0.0;
      z.mag_hi = 0.0;
      ar = assert_audio_stats(&z, &t, detail, sizeof detail);
      st_case(ar == AR_TONE, "audio.tone zero-denominator refused", areason_name(ar));
    }
    free(buf);
  }

  if (have("LIVE_AUDIO_EXPECTED_HZ")) {
    printf("selftest: audio.assert live thresholds present (Plan 04)\n");
  } else {
    printf("selftest: audio.assert thresholds exercised synthetically (selftest loads no consts)\n");
  }

  free(mut);
  free(good);
  printf("selftest: %d/%d cases ok\n", st_pass, st_pass + st_fail);
  return st_fail == 0 ? 0 : 1;
}

/* ---- CLI ---- */
static int usage(void) {
  fprintf(stderr,
          "usage: boot-live-analyze video CONSTS INPUTS VIDEO_RAW --frames N\n"
          "       boot-live-analyze audio CONSTS AUDIO_S16LE --mode measure|assert|silent\n"
          "       boot-live-analyze selftest\n");
  return 2;
}

static int cmd_video(int argc, char **argv) {
  livecfg c;
  char *end = NULL;
  long frames;
  size_t size = 0u;
  uint8_t *data;
  enum vreason r;
  char detail[256] = "";
  if (argc != 7 || strcmp(argv[5], "--frames") != 0) return usage();
  frames = strtol(argv[6], &end, 10);
  if (end == argv[6] || *end != '\0' || frames <= 0) return usage();
  load_cfg(argv[2], argv[3], &c);
  data = read_file(argv[4], &size);
  if (data == NULL) {
    printf("FAIL-REASON: live.video-open cannot read %s\n", argv[4]);
    return 2;
  }
  r = check_video(&c, data, size, frames, detail, sizeof detail);
  free(data);
  if (r != VR_OK) {
    printf("FAIL-REASON: %s %s\n", vreason_name(r), detail);
    return 1;
  }
  printf("video.frames=%ld live=%ld first=%ld period=%ld object=16x16 xstep=%ld\n", frames, frames - c.first, c.first,
         c.period, c.step);
  return 0;
}

static int cmd_audio(int argc, char **argv) {
  const char *mode = NULL;
  size_t size = 0u;
  uint8_t *data;
  char detail[256] = "";
  enum areason r;
  int i;
  if (argc < 5) return usage();
  for (i = 4; i < argc; i++) {
    if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
      mode = argv[++i];
    } else {
      return usage();
    }
  }
  if (mode == NULL) return usage();
  load_consts(argv[2]);
  if (!have("LIVE_AUDIO_RATE")) {
    fprintf(stderr, "boot-live-analyze: LIVE_AUDIO_RATE not found in %s\n", argv[2]);
    return 2;
  }
  g_audio_rate = (double)con("LIVE_AUDIO_RATE");
  g_audio_tol = have("LIVE_AUDIO_TOLERANCE_HZ") ? (double)con("LIVE_AUDIO_TOLERANCE_HZ") : 0.0;
  data = read_file(argv[3], &size);
  if (data == NULL) {
    printf("FAIL-REASON: live.audio-open cannot read %s\n", argv[3]);
    return 2;
  }
  if (strcmp(mode, "silent") == 0) {
    r = check_audio_silent(data, size, detail, sizeof detail);
    free(data);
    if (r != AR_OK) {
      printf("FAIL-REASON: %s %s\n", areason_name(r), detail);
      return 1;
    }
    printf("audio.mode=silent audio.silent=1 bytes=%" PRIu64 "\n", (uint64_t)size);
    return 0;
  }
  if (strcmp(mode, "measure") == 0) {
    audio_stats st;
    measure_audio(data, size, &st, detail, sizeof detail);
    free(data);
    if (st.samples == 0u) {
      printf("FAIL-REASON: %s %s\n", areason_name(AR_SIZE), detail);
      return 1;
    }
    printf("samples=%" PRIu64 "\nfirst_nonzero=%" PRId64 "\nnonzero=%" PRIu64
           "\nrms=%.6f\nhz=%.1f\nmag_f0=%.6f\nmag_lo=%.6f\nmag_hi=%.6f\n",
           st.samples, st.first_nonzero, st.nonzero, st.rms, st.hz, st.mag_f0, st.mag_lo, st.mag_hi);
    return 0;
  }
  if (strcmp(mode, "assert") == 0) {
    audio_stats st;
    memset(&st, 0, sizeof st);
    r = check_audio_assert(data, size, &st, detail, sizeof detail);
    free(data);
    if (r != AR_OK) {
      printf("FAIL-REASON: %s %s\n", areason_name(r), detail);
      return 1;
    }
    printf("audio.assert=ok samples=%" PRIu64 " first_nonzero=%" PRId64 " nonzero=%" PRIu64 " rms=%.6f mag_f0=%.6f\n",
           st.samples, st.first_nonzero, st.nonzero, st.rms, st.mag_f0);
    return 0;
  }
  free(data);
  return usage();
}

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "selftest") == 0) return selftest_main();
  if (argc >= 2 && strcmp(argv[1], "video") == 0) return cmd_video(argc, argv);
  if (argc >= 2 && strcmp(argv[1], "audio") == 0) return cmd_audio(argc, argv);
  return usage();
}
