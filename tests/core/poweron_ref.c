/*
 * poweron_ref.c - independent reference implementation of policy poweron-v1 (see poweron_ref.h). Written from
 * docs/power-on.md section Formulas only: hosted C, no core include, no shared helper.
 */
#include "poweron_ref.h"

static const uint64_t K_GAMMA = 0x9E3779B97F4A7C15ull;
static const uint64_t K_DOMAIN = 0x706F7765726F6E31ull;
static const uint64_t K_M1 = 0xBF58476D1CE4E5B9ull;
static const uint64_t K_M2 = 0x94D049BB133111EBull;

/* The finaliser: two xor-shift-multiply rounds and a final xor-shift. */
static uint64_t finalise(uint64_t v) {
  uint64_t a = v ^ (v >> 30);
  uint64_t b = a * K_M1;
  uint64_t c = b ^ (b >> 27);
  uint64_t d = c * K_M2;
  return d ^ (d >> 31);
}

uint64_t ref_splitmix(uint64_t seed0, uint64_t j) {
  return finalise(seed0 + (j + 1u) * K_GAMMA);
}

uint64_t ref_word(uint64_t seed, uint64_t tag, uint64_t j) {
  uint64_t key = finalise(finalise(seed) ^ finalise(K_DOMAIN + tag));
  return ref_splitmix(key, j);
}

uint32_t ref_region_byte(uint64_t seed, uint64_t tag, uint32_t size, uint32_t i) {
  uint64_t w;
  if (i >= size) return 0u;
  w = ref_word(seed, tag, (uint64_t)(i / 8u));
  return (uint32_t)((w >> (8u * (i % 8u))) & 0xFFu);
}

void ref_cpu(uint64_t seed, ref_cpu_regs *out) {
  uint64_t w = ref_word(seed, 2u, 0u);
  uint32_t flag_n = (uint32_t)((w >> 40) & 1u);
  uint32_t flag_v = (uint32_t)((w >> 41) & 1u);
  uint32_t flag_z = (uint32_t)((w >> 42) & 1u);
  uint32_t flag_c = (uint32_t)((w >> 43) & 1u);
  uint32_t sl = (uint32_t)((w >> 32) & 0xFFu);
  out->a = (uint32_t)(w & 0xFFFFu);
  out->x = (uint32_t)((w >> 16) & 0xFFu);
  out->y = (uint32_t)((w >> 24) & 0xFFu);
  out->s = 0x0100u + sl;
  out->d = 0u;
  out->pc = 0u;
  out->dbr = 0u;
  out->pbr = 0u;
  out->e = 1u;
  /* M and X are bits 5 and 4 ($20 + $10), I is bit 2, D is bit 3 (clear) */
  out->p = 0x80u * flag_n + 0x40u * flag_v + 0x20u + 0x10u + 0x04u + 0x02u * flag_z + flag_c;
}

uint64_t ref_phase0(uint64_t seed) {
  return ref_word(seed, 3u, 0u) % (262u * 1364u);
}

uint32_t ref_latch(uint64_t seed, uint32_t which) {
  uint64_t w = ref_word(seed, 4u, 0u);
  return (uint32_t)((w >> (8u * (which & 3u))) & 0xFFu);
}
