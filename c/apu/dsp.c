/*
 * dsp.c - the S-DSP model (plans 07-04, 07-05). Source-mapped BRR and envelope equations are tracked in
 * docs/apu/source-map.md; integer scale, floor, clamp, wrap and event scheduling remain repository model conventions
 * where the source does not specify them. The Phase 14 literal expectations are independently derived from that map.
 */
#include "dsp.h"

/* envelope and noise rate table: an event fires when (counter + offset) % period == 0; rate 0 never fires */
static const uint16_t dsp_period[32] = {
  1, 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80,
  64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1
};
static const uint16_t dsp_offset[32] = {
  0, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536,
  0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 0, 0, 0
};

static int32_t clamp16(int32_t v) {
  if (v > 32767) return 32767;
  if (v < -32768) return -32768;
  return v;
}

/* Fixed-point floor division uses positive power-of-two divisors from 2 through 2048.
 * The reachable numerators stay in int32_t: decoded/history samples are 16-bit,
 * envelope products combine those with an 11-bit value, PMON combines a 14-bit
 * pitch with a sample divided by 32, and the eight bounded 16-bit FIR terms use
 * signed 8-bit coefficients. */
static int32_t dsp_floor_div(int32_t numerator, int32_t denominator) {
  int32_t quotient = numerator / denominator;
  int32_t remainder = numerator % denominator;
  if (remainder < 0) quotient -= 1;
  return quotient;
}

/* Decode two's-complement bit patterns by unsigned magnitude, not out-of-range signed casts. */
static int32_t s8(uint8_t v) { return (v < 0x80u) ? (int32_t)v : (int32_t)v - 256; }
static int32_t s16(uint16_t v) { return (v < 0x8000u) ? (int32_t)v : (int32_t)v - 65536; }

static uint32_t rate_event(const superfriendo_core_dsp *d, uint32_t rate) {
  if (rate == 0) return 0;
  return ((d->counter + dsp_offset[rate]) % dsp_period[rate]) == 0;
}

int32_t superfriendo_core_dsp_kernel(uint32_t f, uint32_t k) {
  int32_t ff = (int32_t)(f & 0xFFu);
  int32_t a = 256 - ff;
  int32_t f2 = ff * ff;
  int32_t w0 = (a * a * a + 24576) / 49152;
  int32_t w1 = (3 * ff * f2 - 1536 * f2 + 67108864 + 24576) / 49152;
  int32_t w3 = (ff * f2 + 24576) / 49152;
  if (k == 0) return w0;
  if (k == 1) return w1;
  if (k == 3) return w3;
  return 2048 - w0 - w1 - w3;
}

void superfriendo_core_dsp_init(superfriendo_core_dsp *d) {
  uint32_t i, j;
  for (i = 0; i < 128u; i++) d->reg[i] = 0;
  d->counter = 0;
  d->echo_pos = 0;
  d->kon_latch = 0;
  d->out_l = 0;
  d->out_r = 0;
  for (i = 0; i < 8u; i++) {
    d->fir_l[i] = 0;
    d->fir_r[i] = 0;
    d->v_addr[i] = 0;
    d->v_counter[i] = 0;
    d->v_env[i] = 0;
    d->v_prev_out[i] = 0;
    for (j = 0; j < 16u; j++) d->v_buf[i][j] = 0;
    for (j = 0; j < 3u; j++) d->v_hist[i][j] = 0;
    d->v_mode[i] = 0;
    d->v_on[i] = 0;
    d->v_kon_delay[i] = 0;
  }
  for (i = 0; i < 8u; i++) d->pad0[i] = 0;
  d->noise = 0x4000u;
}

void superfriendo_core_dsp_write(superfriendo_core_dsp *d, uint32_t addr, uint8_t v) {
  addr &= 0x7Fu;
  if (addr == SUPERFRIENDO_DSP_ENDX) { d->reg[addr] = 0; return; } /* any write clears ENDX */
  if (addr == SUPERFRIENDO_DSP_KON) d->kon_latch |= v;
  if ((addr & 0x0Fu) == 8u || (addr & 0x0Fu) == 9u) return; /* ENVX and OUTX are read-only */
  d->reg[addr] = v;
}

uint8_t superfriendo_core_dsp_read(const superfriendo_core_dsp *d, uint32_t addr) { return d->reg[addr & 0x7Fu]; }

/* decode the BRR block at v_addr into v_buf (15-bit samples) */
static void decode_block(superfriendo_core_dsp *d, uint32_t v, const uint8_t *ram) {
  uint32_t a = d->v_addr[v];
  uint32_t hdr = ram[a & 0xFFFFu];
  uint32_t range = hdr >> 4;
  uint32_t filter = (hdr >> 2) & 3u;
  uint32_t i;
  int32_t n, s, p1, p2;
  for (i = 0; i < 16u; i++) {
    uint32_t byte = ram[(a + 1u + (i >> 1)) & 0xFFFFu];
    int32_t scale;
    n = (int32_t)((i & 1u) ? (byte & 0xFu) : (byte >> 4));
    if (n >= 8) n -= 16;
    if (range <= 12u) {
      scale = (int32_t)(1u << range); /* range <= 12, so this unsigned factor fits int32_t */
      s = dsp_floor_div(n * scale, 2);
    }
    else s = (n < 0) ? -2048 : 0;
    p1 = (i >= 1u) ? d->v_buf[v][i - 1u] : d->v_hist[v][2];
    p2 = (i >= 2u) ? d->v_buf[v][i - 2u] : ((i == 1u) ? d->v_hist[v][2] : d->v_hist[v][1]);
    if (filter == 1u) s += p1 + dsp_floor_div(-p1, 16);
    else if (filter == 2u) s += (p1 * 2) + dsp_floor_div(-(p1 * 3), 32) - p2 + dsp_floor_div(p2, 16);
    else if (filter == 3u) s += (p1 * 2) + dsp_floor_div(-(p1 * 13), 64) - p2 + dsp_floor_div(p2 * 3, 16);
    s = clamp16(s);
    /* Explicit signed 15-bit wrap after int16 clamp; this adjustment remains representable in int32_t. */
    if (s > 16383) s -= 32768;
    else if (s < -16384) s += 32768;
    d->v_buf[v][i] = s;
  }
}

static int32_t seq(const superfriendo_core_dsp *d, uint32_t v, int32_t k) {
  return (k >= 0) ? d->v_buf[v][k] : d->v_hist[v][3 + k];
}

static void key_on(superfriendo_core_dsp *d, uint32_t v, const uint8_t *ram) {
  uint32_t dir = ((uint32_t)d->reg[0x5D] << 8) + ((uint32_t)d->reg[(v << 4) + 4u] * 4u);
  d->v_addr[v] = (uint16_t)(ram[dir & 0xFFFFu] | ((uint32_t)ram[(dir + 1u) & 0xFFFFu] << 8));
  d->v_counter[v] = 0;
  d->v_env[v] = 0;
  d->v_mode[v] = SUPERFRIENDO_DSP_MODE_ATTACK;
  d->v_hist[v][0] = 0;
  d->v_hist[v][1] = 0;
  d->v_hist[v][2] = 0;
  d->v_prev_out[v] = 0;
  d->v_kon_delay[v] = 5;
  d->v_on[v] = 1;
  d->reg[SUPERFRIENDO_DSP_ENDX] = (uint8_t)(d->reg[SUPERFRIENDO_DSP_ENDX] & ~(1u << v));
  decode_block(d, v, ram);
}

static void update_env(superfriendo_core_dsp *d, uint32_t v) {
  uint32_t vb = v << 4;
  uint32_t a1 = d->reg[vb + 5u], a2 = d->reg[vb + 6u], g = d->reg[vb + 7u];
  uint32_t rate;
  int32_t env = d->v_env[v];
  if (d->v_mode[v] == SUPERFRIENDO_DSP_MODE_RELEASE) {
    env -= 8;
  } else if (a1 & 0x80u) {
    if (d->v_mode[v] == SUPERFRIENDO_DSP_MODE_ATTACK) {
      rate = (a1 & 0xFu) * 2u + 1u;
      if (rate_event(d, rate)) env += (rate == 31u) ? 1024 : 32;
      if (env >= 0x7E0) d->v_mode[v] = SUPERFRIENDO_DSP_MODE_DECAY;
    } else if (d->v_mode[v] == SUPERFRIENDO_DSP_MODE_DECAY) {
      rate = ((a1 >> 4) & 7u) * 2u + 16u;
      if (rate_event(d, rate)) env -= dsp_floor_div(env - 1, 256) + 1;
      if (dsp_floor_div(env, 256) <= (int32_t)(a2 >> 5)) d->v_mode[v] = SUPERFRIENDO_DSP_MODE_SUSTAIN;
    } else {
      rate = a2 & 0x1Fu;
      if (rate_event(d, rate)) env -= dsp_floor_div(env - 1, 256) + 1;
    }
  } else if (!(g & 0x80u)) {
    env = (int32_t)(g & 0x7Fu) << 4;
  } else if (rate_event(d, g & 0x1Fu)) {
    switch ((g >> 5) & 3u) {
      case 0: env -= 32; break;
      case 1: env -= dsp_floor_div(env - 1, 256) + 1; break;
      case 2: env += 32; break;
      default: env += (env < 0x600) ? 32 : 8; break;
    }
  }
  if (env > 0x7FF) env = 0x7FF;
  if (env < 0) env = 0;
  d->v_env[v] = env;
}

void superfriendo_core_dsp_sample(superfriendo_core_dsp *d, uint8_t *ram) {
  uint32_t v, i;
  uint32_t flg = d->reg[SUPERFRIENDO_DSP_FLG];
  int32_t sum_l = 0, sum_r = 0, echo_l = 0, echo_r = 0;
  uint32_t kon = d->kon_latch;
  uint32_t koff = d->reg[SUPERFRIENDO_DSP_KOFF];

  d->kon_latch = 0;
  d->counter = (d->counter == 0) ? 0x77FFu : d->counter - 1u;
  if (rate_event(d, flg & 0x1Fu)) d->noise = (d->noise >> 1) | (((d->noise << 14) ^ (d->noise << 13)) & 0x4000u);

  for (v = 0; v < 8u; v++) {
    uint32_t vb = v << 4;
    int32_t pitch, smp, out, w0, w1, w2, w3, x0, x1, x2, x3, pos;
    uint32_t f;

    if (flg & 0x80u) { /* soft reset: every voice off */
      d->v_on[v] = 0; d->v_env[v] = 0; d->v_kon_delay[v] = 0; d->v_mode[v] = SUPERFRIENDO_DSP_MODE_RELEASE;
    }
    if (kon & (1u << v)) key_on(d, v, ram);
    if ((koff & (1u << v)) && d->v_on[v]) d->v_mode[v] = SUPERFRIENDO_DSP_MODE_RELEASE;

    if (d->v_kon_delay[v]) { /* the five silent samples after key-on */
      d->v_kon_delay[v] = (uint8_t)(d->v_kon_delay[v] - 1u);
      d->v_prev_out[v] = 0;
      d->reg[vb + 8u] = 0;
      d->reg[vb + 9u] = 0;
      continue;
    }
    if (!d->v_on[v]) {
      d->v_prev_out[v] = 0;
      d->reg[vb + 8u] = 0;
      d->reg[vb + 9u] = 0;
      continue;
    }

    pitch = (int32_t)((((uint32_t)d->reg[vb + 3u] & 0x3Fu) << 8) | d->reg[vb + 2u]);
    if ((d->reg[0x2D] & (1u << v)) && v > 0u) {
      pitch += dsp_floor_div(dsp_floor_div(d->v_prev_out[v - 1u], 32) * pitch, 1024);
    }
    if (pitch > 0x3FFF) pitch = 0x3FFF;
    if (pitch < 0) pitch = 0;

    if (d->reg[0x3D] & (1u << v)) {
      smp = s16((uint16_t)(d->noise << 1));
    } else {
      pos = (int32_t)(d->v_counter[v] >> 12);
      f = (d->v_counter[v] >> 4) & 0xFFu;
      x0 = seq(d, v, pos - 3);
      x1 = seq(d, v, pos - 2);
      x2 = seq(d, v, pos - 1);
      x3 = seq(d, v, pos);
      w0 = superfriendo_core_dsp_kernel(f, 0);
      w1 = superfriendo_core_dsp_kernel(f, 1);
      w2 = superfriendo_core_dsp_kernel(f, 2);
      w3 = superfriendo_core_dsp_kernel(f, 3);
      smp = clamp16(dsp_floor_div(x0 * w0 + x1 * w1 + x2 * w2 + x3 * w3, 2048) * 2);
    }

    update_env(d, v);
    out = dsp_floor_div(smp * d->v_env[v], 2048);
    d->v_prev_out[v] = out;
    d->reg[vb + 8u] = (uint8_t)(d->v_env[v] / 16);
    d->reg[vb + 9u] = (uint8_t)(dsp_floor_div(out, 256) % 256);

    sum_l = clamp16(sum_l + dsp_floor_div(out * s8(d->reg[vb]), 128));
    sum_r = clamp16(sum_r + dsp_floor_div(out * s8(d->reg[vb + 1u]), 128));
    if (d->reg[0x4D] & (1u << v)) {
      echo_l = clamp16(echo_l + dsp_floor_div(out * s8(d->reg[vb]), 128));
      echo_r = clamp16(echo_r + dsp_floor_div(out * s8(d->reg[vb + 1u]), 128));
    }

    /* advance the pitch counter; at the end of a block follow the end and loop flags */
    d->v_counter[v] += (uint32_t)pitch;
    while (d->v_counter[v] >= (16u << 12)) {
      uint32_t hdr = ram[d->v_addr[v]];
      d->v_counter[v] -= (16u << 12);
      d->v_hist[v][0] = d->v_buf[v][13];
      d->v_hist[v][1] = d->v_buf[v][14];
      d->v_hist[v][2] = d->v_buf[v][15];
      if (hdr & 1u) {
        uint32_t dir = ((uint32_t)d->reg[0x5D] << 8) + ((uint32_t)d->reg[vb + 4u] * 4u);
        d->reg[SUPERFRIENDO_DSP_ENDX] = (uint8_t)(d->reg[SUPERFRIENDO_DSP_ENDX] | (1u << v));
        if (hdr & 2u) {
          d->v_addr[v] = (uint16_t)(ram[(dir + 2u) & 0xFFFFu] | ((uint32_t)ram[(dir + 3u) & 0xFFFFu] << 8));
        } else {
          d->v_on[v] = 0;
          d->v_env[v] = 0;
          break;
        }
      } else {
        d->v_addr[v] = (uint16_t)(d->v_addr[v] + 9u);
      }
      decode_block(d, v, ram);
    }
  }

  /* echo: read the oldest buffered pair, filter, feed back, write */
  {
    uint32_t edl = d->reg[0x7D] & 0xFu;
    uint32_t len = edl ? edl * 2048u : 4u;
    uint32_t a = ((uint32_t)d->reg[0x6D] << 8) + d->echo_pos;
    int32_t el = s16((uint16_t)((uint32_t)ram[a & 0xFFFFu] | ((uint32_t)ram[(a + 1u) & 0xFFFFu] << 8)));
    int32_t er = s16((uint16_t)((uint32_t)ram[(a + 2u) & 0xFFFFu] | ((uint32_t)ram[(a + 3u) & 0xFFFFu] << 8)));
    int32_t accl = 0, accr = 0, firl, firr;
    uint16_t inl_word, inr_word;
    for (i = 0; i < 7u; i++) { d->fir_l[i] = d->fir_l[i + 1u]; d->fir_r[i] = d->fir_r[i + 1u]; }
    d->fir_l[7] = dsp_floor_div(el, 2);
    d->fir_r[7] = dsp_floor_div(er, 2);
    for (i = 0; i < 7u; i++) {
      accl += d->fir_l[i] * s8(d->reg[(i << 4) + 0x0Fu]);
      accr += d->fir_r[i] * s8(d->reg[(i << 4) + 0x0Fu]);
    }
    accl = clamp16(dsp_floor_div(accl, 64));
    accr = clamp16(dsp_floor_div(accr, 64));
    accl = clamp16(accl + dsp_floor_div(d->fir_l[7] * s8(d->reg[0x7F]), 64));
    accr = clamp16(accr + dsp_floor_div(d->fir_r[7] * s8(d->reg[0x7F]), 64));
    firl = clamp16(accl * 2);
    firr = clamp16(accr * 2);
    if (!(flg & 0x20u)) {
      inl_word = (uint16_t)clamp16(echo_l + dsp_floor_div(firl * s8(d->reg[0x0D]), 128));
      inr_word = (uint16_t)clamp16(echo_r + dsp_floor_div(firr * s8(d->reg[0x0D]), 128));
      inl_word = (uint16_t)(inl_word & 0xFFFEu);
      inr_word = (uint16_t)(inr_word & 0xFFFEu);
      ram[a & 0xFFFFu] = (uint8_t)(inl_word & 0x00FFu);
      ram[(a + 1u) & 0xFFFFu] = (uint8_t)(inl_word >> 8);
      ram[(a + 2u) & 0xFFFFu] = (uint8_t)(inr_word & 0x00FFu);
      ram[(a + 3u) & 0xFFFFu] = (uint8_t)(inr_word >> 8);
    }
    d->echo_pos += 4u;
    if (d->echo_pos >= len) d->echo_pos = 0;
    d->out_l = clamp16(dsp_floor_div(sum_l * s8(d->reg[0x0C]), 128) +
                        dsp_floor_div(firl * s8(d->reg[0x2C]), 128));
    d->out_r = clamp16(dsp_floor_div(sum_r * s8(d->reg[0x1C]), 128) +
                        dsp_floor_div(firr * s8(d->reg[0x3C]), 128));
  }
  if (flg & 0x40u) { d->out_l = 0; d->out_r = 0; }
}
