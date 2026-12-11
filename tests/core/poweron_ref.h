/*
 * poweron_ref.h - independent reference implementation of policy poweron-v1 (plan 02-02; D-29).
 * Written only from docs/power-on.md section Formulas. It includes no core part and shares no code with
 * c/core/power_on.inc; the core-tests cases power.ref-crosscheck and power.region-coupling compare every byte
 * the core produces with it, and power.splitmix-published anchors its mixing step to the published vectors.
 */
#ifndef SUPERFRIENDO_POWERON_REF_H
#define SUPERFRIENDO_POWERON_REF_H

#include <stdint.h>

/* Standard splitmix64 for state s0: output j (from 0) is mix(s0 + (j + 1) * gamma). */
uint64_t ref_splitmix(uint64_t seed0, uint64_t j);

/* word(seed, tag, j) of the Formulas section. */
uint64_t ref_word(uint64_t seed, uint64_t tag, uint64_t j);

/* Byte i of the region (seed, tag); the size only bounds i (returns 0 for i >= size) and never changes a byte. */
uint32_t ref_region_byte(uint64_t seed, uint64_t tag, uint32_t size, uint32_t i);

typedef struct ref_cpu_regs {
  uint32_t a;
  uint32_t x;
  uint32_t y;
  uint32_t s;
  uint32_t d;
  uint32_t pc;
  uint32_t dbr;
  uint32_t pbr;
  uint32_t p;
  uint32_t e;
} ref_cpu_regs;

/* The CPU registers power-on gives (tag 2 word 0 plus the documented values). */
void ref_cpu(uint64_t seed, ref_cpu_regs *out);

/* phase0 = word(seed, 3, 0) mod 357368. */
uint64_t ref_phase0(uint64_t seed);

/* Latch bytes of tag 4 word 0: which 0 = CPU, 1 = PPU1, 2 = PPU2, 3 = the discarded byte. */
uint32_t ref_latch(uint64_t seed, uint32_t which);

#endif /* SUPERFRIENDO_POWERON_REF_H */
