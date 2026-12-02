/*
 * spc700.h - host-free SPC700 (the SNES audio CPU) instruction core, a STANDALONE unit (plan 07-02).
 * Nothing in c/core, the facade or the public header refers to this file; a later plan integrates it.
 *
 * Rules this directory follows (the same as the top of c/core/sys.h; checked by checks/apu-purity.sh):
 *  - only stdint.h and stddef.h; no libc, no heap, no clock, no host callbacks, no floats, no mutable globals;
 *  - the whole unit is one fixed-size state block the caller provides; all-zero is a valid state and
 *    xkq_core_spc700_init still writes every field itself;
 *  - codegen: no struct returns, no address-taken locals, no function pointers, no aggregate copies or
 *    initialisers, every fill and copy is an explicit loop, all tables static const, every helper static,
 *    every exported name starts xkq_core_, so the object has no imports beyond memcpy/memset/memmove/memcmp;
 *  - fixed-width integers only, wrapping arithmetic on unsigned types;
 *  - unity root: c/apu/spc700.c is the only translation unit of this unit.
 *
 * Scope of the instruction core: the 256 opcodes with documented register, flag and memory results. The
 * direct page is $0000 or $0100 by PSW.P; direct-page indexing and 16-bit direct-page pointers wrap inside the
 * page. SLEEP and STOP only advance PC by one (no halt semantics). Plan 07-03 adds the APU map (ports, timers,
 * IPL) in the same unit; `flat` selects the plain 64 KB RAM map the single-step vectors assume.
 */
#ifndef XKQ_SPC700_H
#define XKQ_SPC700_H

#include <stddef.h>
#include <stdint.h>

#define XKQ_SPC700_PSW_C 0x01u
#define XKQ_SPC700_PSW_Z 0x02u
#define XKQ_SPC700_PSW_I 0x04u
#define XKQ_SPC700_PSW_H 0x08u
#define XKQ_SPC700_PSW_B 0x10u
#define XKQ_SPC700_PSW_P 0x20u
#define XKQ_SPC700_PSW_V 0x40u
#define XKQ_SPC700_PSW_N 0x80u

typedef struct xkq_core_spc700 {
  uint16_t pc;
  uint8_t a, x, y, sp, psw;
  uint8_t flat;      /* 1: every access is plain RAM (single-step vector map); 0 is reserved for plan 07-03 */
  uint8_t pad0;
  uint32_t pad1;
  uint64_t cycles;   /* documented instruction cycle counts accumulated by xkq_core_spc700_step */
  uint8_t ram[65536];
} xkq_core_spc700;

/* Writes every field: every register 0, flat 0, cycles 0, RAM 0. */
void xkq_core_spc700_init(xkq_core_spc700 *s);

/* Executes one instruction and returns its cycle count (documented table; taken branches add 2). */
uint32_t xkq_core_spc700_step(xkq_core_spc700 *s);

#endif
