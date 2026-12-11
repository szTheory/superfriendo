/*
 * power_on.inc - policy poweron-v1 (plan 02-02; D-26, D-27, D-13, COR-04). Included by sys.c.
 * Derives the undefined power-on state from one 64-bit value the host supplies. Normative text:
 * docs/power-on.md section Formulas; an independent implementation of that text (tests/core/poweron_ref.c)
 * cross-checks every byte this file produces, and fixtures/seed/golden-v1.tsv pins three streams.
 *
 * Every region is derived from (value, region tag) alone, so adding a region never changes the others:
 *   region_key = mix(mix(value) ^ mix(DOMAIN + tag)),  word(j) = mix(region_key + (j + 1) * GAMMA)
 * The mixing step is the published splitmix64 finaliser, kept here as this file's own static copy (the
 * toy core in l0_core.c keeps its own; no core file calls another). Tags are append-only and never renumbered:
 * 1 wram, 2 cpu, 3 phase, 4 latches; 5..15 are reserved names (class O, not populated).
 * The value is not stored anywhere: only the derived outputs reach the state block.
 */

#define PO_GAMMA 0x9E3779B97F4A7C15ull
#define PO_DOMAIN 0x706F7765726F6E31ull /* ASCII "poweron1" */
#define PO_PHASE_MODULUS 357368u        /* 262 * 1364, a model constant of poweron-v1 (confirms no profile) */

#define PO_TAG_WRAM 1u
#define PO_TAG_CPU 2u
#define PO_TAG_PHASE 3u
#define PO_TAG_LATCHES 4u

static uint64_t po_mix(uint64_t z) {
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

static uint64_t po_region_key(uint64_t seed, uint64_t tag) {
  return po_mix(po_mix(seed) ^ po_mix(PO_DOMAIN + tag));
}

static uint64_t po_word(uint64_t key, uint64_t j) {
  return po_mix(key + (j + 1u) * PO_GAMMA);
}

void superfriendo_core_sys_power_on(superfriendo_core_sys *s, uint64_t seed) {
  uint64_t key;
  uint64_t w = 0u;
  uint32_t i;
  uint32_t n;
  uint32_t v;
  uint32_t z;
  uint32_t c;
  superfriendo_core_sys_init(s);

  /* tag 1: WRAM, byte i = byte (i % 8) of word (i / 8), little-endian */
  key = po_region_key(seed, PO_TAG_WRAM);
  for (i = 0u; i < SUPERFRIENDO_WRAM_BYTES; i++) {
    if ((i & 7u) == 0u) w = po_word(key, (uint64_t)(i >> 3));
    s->wram[i] = (uint8_t)((w >> (8u * (i & 7u))) & 0xFFu);
  }

  /* tag 2: the undefined register bits; everything the datasheet defines is written as known */
  key = po_region_key(seed, PO_TAG_CPU);
  w = po_word(key, 0u);
  s->c = (uint32_t)(w & 0xFFFFu);
  s->x = (uint32_t)((w >> 16) & 0xFFu);        /* XH is 0 in emulation mode */
  s->y = (uint32_t)((w >> 24) & 0xFFu);        /* YH is 0 in emulation mode */
  s->s = 0x0100u | (uint32_t)((w >> 32) & 0xFFu); /* SH is $01 in emulation mode */
  n = (uint32_t)((w >> 40) & 1u);
  v = (uint32_t)((w >> 41) & 1u);
  z = (uint32_t)((w >> 42) & 1u);
  c = (uint32_t)((w >> 43) & 1u);
  s->p = (n << 7) | (v << 6) | 0x30u | 0x04u | (z << 1) | c; /* M = X = 1, D = 0, I = 1 */
  s->d = 0u;
  s->dbr = 0u;
  s->pbr = 0u;
  s->pc = 0u; /* loaded later by the reset sequence */
  s->e = 1u;

  /* tag 3: phase, stored and never added to the clock */
  key = po_region_key(seed, PO_TAG_PHASE);
  s->phase0 = po_word(key, 0u) % PO_PHASE_MODULUS;

  /* tag 4: the CPU, PPU1 and PPU2 latches; byte 3 is computed and discarded (the fourth latch stays 0) */
  key = po_region_key(seed, PO_TAG_LATCHES);
  w = po_word(key, 0u);
  s->latch_cpu = (uint32_t)(w & 0xFFu);
  s->latch_ppu1 = (uint32_t)((w >> 8) & 0xFFu);
  s->latch_ppu2 = (uint32_t)((w >> 16) & 0xFFu);

  /* the reset request: the first CPU step after power-on runs the reset sequence (cpu_special.inc). It is
   * power-on state, not a debug hook; superfriendo_core_debug_set_regs clears it. */
  s->pend = SUPERFRIENDO_PEND_RESET;
}
