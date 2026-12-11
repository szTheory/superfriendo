/*
 * l0_core.c - host-free diag-l0 toy machine (see l0_core.h for the rules this file follows
 * and fixtures/l0/diag-l0.spec for the content layout and tick semantics).
 */
#include "l0_core.h"

/* ---- little-endian helpers (field by field, never a cast of the byte pointer) ---- */

static uint32_t rd16(const uint8_t *p, uint32_t off) {
  return (uint32_t)p[off] | ((uint32_t)p[off + 1u] << 8);
}

static uint32_t rd32(const uint8_t *p, uint32_t off) {
  return (uint32_t)p[off] | ((uint32_t)p[off + 1u] << 8) | ((uint32_t)p[off + 2u] << 16) |
         ((uint32_t)p[off + 3u] << 24);
}

static const uint8_t k_magic[8] = {0x58u, 0x4Bu, 0x51u, 0x4Cu, 0x30u, 0x00u, 0x00u, 0x00u};

static int dim_ok(uint32_t d) { return d == 16u || d == 32u; }

const char *superfriendo_core_l0_validate(const uint8_t *bytes, uint32_t size) {
  uint32_t i;
  uint32_t tpf;
  uint32_t num;
  uint32_t den;
  if (size != SUPERFRIENDO_L0_CONTENT_SIZE) return "content.size";
  for (i = 0u; i < 8u; i++) {
    if (bytes[i] != k_magic[i]) return "content.magic";
  }
  if (bytes[8] != 1u) return "content.version";
  if (bytes[9] != 1u) return "content.kind";
  if (rd32(bytes, 28u) != 0u) return "content.reserved";
  tpf = rd16(bytes, 10u);
  num = rd16(bytes, 20u);
  den = rd16(bytes, 22u);
  if (tpf == 0u || tpf > SUPERFRIENDO_L0_MAX_TPF) return "content.param";
  if (!dim_ok(rd16(bytes, 12u)) || !dim_ok(rd16(bytes, 14u)) || !dim_ok(rd16(bytes, 16u))) {
    return "content.param";
  }
  if (den == 0u || num > 400u * den) return "content.param";
  /* A zero half period would divide by zero; an amplitude above 32767 has no S16 negative. */
  if (rd16(bytes, 26u) == 0u || rd16(bytes, 24u) > 32767u) return "content.param";
  return (const char *)0;
}

/* ---- splitmix64 mixing step, written from the published algorithm description ---- */

static uint64_t sm_mix(uint64_t x) {
  uint64_t z = x;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

#define SM_GAMMA 0x9E3779B97F4A7C15ull

/* ---- init and power-on ---- */

void superfriendo_core_l0_init(superfriendo_core_l0 *s) {
  uint32_t i;
  s->ticks = 0u;
  s->frames = 0u;
  s->events_applied = 0u;
  s->latch_xor = 0u; /* poison-probe-field */
  s->scratch_lo = 0u;
  s->scratch_hi = 0u;
  s->audio_total = 0u;
  s->phase = 0u;
  s->adv_first_frame = 0u;
  s->adv_phase0 = 0u;
  for (i = 0u; i < SUPERFRIENDO_L0_QUEUE_CAP; i++) {
    s->q_at[i] = 0u;
    s->q_state[i] = 0u;
  }
  s->q_head = 0u;
  s->q_count = 0u;
  s->latch = 0u;
  s->loaded = 0u;
  s->advanced = 0u;
  s->last_units = 0u;
  s->adv_frames = 0u;
  s->adv_samples = 0u;
  for (i = 0u; i < SUPERFRIENDO_L0_MAX_ADVANCE; i++) s->adv_latch[i] = 0u;
  s->ticks_per_frame = 0u;
  s->video_w = 0u;
  s->video_h = 0u;
  s->video_h_tall = 0u;
  s->audio_rate = 0u;
  s->audio_num = 0u;
  s->audio_den = 0u;
  s->amplitude = 0u;
  s->base_half_period = 0u;
}

void superfriendo_core_l0_power_on(superfriendo_core_l0 *s, const uint8_t *content, uint64_t seed) {
  /* Reset every field to the unloaded state first, so each state field has exactly one reset write
   * (in init) whether the machine was just created or is being loaded again. Then set what the
   * content and the seed define. */
  superfriendo_core_l0_init(s);
  s->ticks_per_frame = rd16(content, 10u);
  s->video_w = rd16(content, 12u);
  s->video_h = rd16(content, 14u);
  s->video_h_tall = rd16(content, 16u);
  s->audio_rate = rd16(content, 18u);
  s->audio_num = rd16(content, 20u);
  s->audio_den = rd16(content, 22u);
  s->amplitude = rd16(content, 24u);
  s->base_half_period = rd16(content, 26u);
  s->scratch_lo = sm_mix(seed + SM_GAMMA);
  s->scratch_hi = sm_mix(seed + SM_GAMMA + SM_GAMMA);
  s->loaded = 1u;
}

/* ---- input ---- */

int32_t superfriendo_core_l0_queue_input(superfriendo_core_l0 *s, uint32_t port, uint32_t state, uint64_t at) {
  uint32_t tail;
  if (port != 0u || state > 0xFFFFu) return SUPERFRIENDO_CORE_BAD_ARG;
  if (at < s->ticks) return SUPERFRIENDO_CORE_BAD_ARG;
  if (s->q_count > 0u) {
    tail = (s->q_head + s->q_count - 1u) % SUPERFRIENDO_L0_QUEUE_CAP;
    if (at <= s->q_at[tail]) return SUPERFRIENDO_CORE_BAD_ARG;
  }
  if (s->q_count >= SUPERFRIENDO_L0_QUEUE_CAP) return SUPERFRIENDO_CORE_QUEUE_FULL;
  tail = (s->q_head + s->q_count) % SUPERFRIENDO_L0_QUEUE_CAP;
  s->q_at[tail] = at;
  s->q_state[tail] = state;
  s->q_count += 1u;
  return SUPERFRIENDO_CORE_OK;
}

/* ---- audio helpers shared by advance (counts) and audio_write (samples) ---- */

/* Samples of frame F: floor((F+1)*num/den) - floor(F*num/den) (133, 133, 134 for 400/3). */
static uint32_t frame_samples(const superfriendo_core_l0 *s, uint64_t f) {
  uint64_t hi = ((f + 1u) * (uint64_t)s->audio_num) / (uint64_t)s->audio_den;
  uint64_t lo = (f * (uint64_t)s->audio_num) / (uint64_t)s->audio_den;
  return (uint32_t)(hi - lo);
}

/* half period in samples: base * (1 + trailing zero bits of the latch); latch must be non-zero */
static uint32_t half_period(const superfriendo_core_l0 *s, uint32_t latch) {
  uint32_t tz = 0u;
  uint32_t v = latch;
  while ((v & 1u) == 0u) {
    tz += 1u;
    v >>= 1;
  }
  return s->base_half_period * (1u + tz);
}

/* ---- advance ---- */

void superfriendo_core_l0_advance(superfriendo_core_l0 *s, uint32_t units) {
  uint32_t u;
  uint64_t f;
  uint32_t n;
  s->adv_frames = 0u;
  s->adv_samples = 0u;
  s->last_units = units;
  for (u = 0u; u < units; u++) {
    if (s->q_count > 0u && s->q_at[s->q_head] == s->ticks) {
      s->latch = s->q_state[s->q_head];
      s->q_head = (s->q_head + 1u) % SUPERFRIENDO_L0_QUEUE_CAP;
      s->q_count -= 1u;
      s->events_applied += 1u;
    }
    s->latch_xor = ((s->latch_xor << 1) | (s->latch_xor >> 63)) ^ (uint64_t)s->latch;
    s->ticks += 1u;
    if (s->ticks % (uint64_t)s->ticks_per_frame == 0u) {
      f = s->frames;
      s->frames += 1u;
      if (s->adv_frames == 0u) {
        s->adv_first_frame = f;
        s->adv_phase0 = s->phase;
      }
      s->adv_latch[s->adv_frames] = s->latch;
      s->adv_frames += 1u;
      n = frame_samples(s, f);
      s->adv_samples += n;
      s->audio_total += n;
      if (s->latch == 0u) {
        s->phase = 0u;
      } else {
        s->phase += n;
      }
    }
  }
  s->advanced = 1u;
}

/* ---- video ---- */

uint32_t superfriendo_core_l0_video_ready(const superfriendo_core_l0 *s) {
  return (s->loaded != 0u && s->advanced != 0u && s->adv_frames > 0u) ? 1u : 0u;
}

uint32_t superfriendo_core_l0_video_width(const superfriendo_core_l0 *s) { return s->video_w; }

uint32_t superfriendo_core_l0_video_height(const superfriendo_core_l0 *s) {
  uint32_t latch = s->adv_latch[s->adv_frames - 1u];
  return ((latch & 0x80u) != 0u) ? s->video_h_tall : s->video_h;
}

void superfriendo_core_l0_video_write(const superfriendo_core_l0 *s, uint8_t *dst) {
  uint32_t latch = s->adv_latch[s->adv_frames - 1u];
  uint32_t w = s->video_w;
  uint32_t h = superfriendo_core_l0_video_height(s);
  uint32_t cw = w / 4u;
  uint32_t ch = h / 4u;
  uint32_t x;
  uint32_t y;
  uint32_t cell;
  uint32_t o = 0u;
  for (y = 0u; y < h; y++) {
    for (x = 0u; x < w; x++) {
      cell = (y / ch) * 4u + (x / cw);
      if (((latch >> cell) & 1u) != 0u) {
        dst[o] = 0xFFu;
        dst[o + 1u] = 0x7Fu;
      } else {
        dst[o] = 0x00u;
        dst[o + 1u] = 0x00u;
      }
      o += 2u;
    }
  }
}

/* ---- audio ---- */

uint32_t superfriendo_core_l0_audio_samples(const superfriendo_core_l0 *s) { return s->adv_samples; }

void superfriendo_core_l0_audio_write(const superfriendo_core_l0 *s, uint8_t *dst) {
  uint64_t phase = s->adv_phase0;
  uint32_t j;
  uint32_t k;
  uint32_t n;
  uint32_t latch;
  uint32_t half;
  uint32_t v;
  uint32_t o = 0u;
  for (j = 0u; j < s->adv_frames; j++) {
    n = frame_samples(s, s->adv_first_frame + (uint64_t)j);
    latch = s->adv_latch[j];
    if (latch == 0u) {
      for (k = 0u; k < n; k++) {
        dst[o] = 0u;
        dst[o + 1u] = 0u;
        dst[o + 2u] = 0u;
        dst[o + 3u] = 0u;
        o += 4u;
      }
      phase = 0u;
    } else {
      half = half_period(s, latch);
      for (k = 0u; k < n; k++) {
        /* even half-periods are +amplitude, odd ones -amplitude (two's complement S16) */
        v = (((phase / (uint64_t)half) & 1u) == 0u) ? s->amplitude : ((0x10000u - s->amplitude) & 0xFFFFu);
        dst[o] = (uint8_t)(v & 0xFFu);
        dst[o + 1u] = (uint8_t)((v >> 8) & 0xFFu);
        dst[o + 2u] = dst[o];
        dst[o + 3u] = dst[o + 1u];
        o += 4u;
        phase += 1u;
      }
    }
  }
}
