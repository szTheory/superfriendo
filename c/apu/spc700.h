/*
 * spc700.h - host-free SPC700 (the SNES audio CPU) core with its APU memory map (plans 07-02, 07-03). Plan 07-07
 * includes spc700.c in the unity core (c/core/sys.c) and connects its four ports to $2140-$2143; it is still a
 * standalone unit under c/apu/ with its own tests.
 *
 * Rules this directory follows (the same as the top of c/core/sys.h; checked by checks/apu-purity.sh):
 *  - only stdint.h and stddef.h; no libc, no heap, no clock, no host callbacks, no floats, no mutable globals;
 *  - the whole unit is one fixed-size state block the caller provides; all-zero is a valid state and
 *    superfriendo_core_spc700_init still writes every field itself;
 *  - codegen: no struct returns, no address-taken locals, no function pointers, no aggregate copies or
 *    initialisers, every fill and copy is an explicit loop, all tables static const, every helper static,
 *    every exported name starts superfriendo_core_, so the object has no imports beyond memcpy/memset/memmove/memcmp;
 *  - fixed-width integers only, wrapping arithmetic on unsigned types;
 *  - unity root: c/apu/spc700.c is the only translation unit of this unit.
 *
 * Instruction core (07-02): the 256 opcodes with documented register, flag and memory results. The direct page is
 * $0000 or $0100 by PSW.P; direct-page indexing and 16-bit direct-page pointers wrap inside the page. SLEEP and
 * STOP only advance PC by one (no halt semantics). `flat` selects the plain 64 KB RAM map the single-step vectors
 * assume (no I/O, no ROM overlay, no timers).
 *
 * APU map (07-03, `flat` = 0):
 *   $0000-$00EF RAM; $00F0-$00FF I/O; $0100-$FFFF RAM, except that $FFC0-$FFFF reads the 64-byte boot ROM while
 *   CONTROL bit 7 is set (writes always reach the RAM beneath). I/O: $F0 TEST (stored, no effect), $F1 CONTROL
 *   (bits 0-2 timer enables, bit 4 clears the input latches $F4/$F5, bit 5 clears $F6/$F7, bit 7 boot ROM enable),
 *   $F2 DSP address, $F3 DSP data (a 128-byte register file kept here as plain storage until the S-DSP unit is
 *   integrated), $F4-$F7 four ports (a read returns the byte the main CPU wrote, a write sets the byte the main CPU
 *   reads: two separate sets of four), $F8-$F9 plain RAM, $FA-$FC timer targets, $FD-$FF timer outputs (4-bit, a read
 *   clears). Timers 0 and 1 tick every 128 SMP cycles, timer 2 every 16; counting happens once per instruction.
 *   Reads of the write-only registers $F0, $F1 and $FA-$FC return 0 (a modelling choice, not a claim).
 * Boot ROM: an ORIGINAL clean-room routine implementing the documented upload protocol only (see
 * docs/apu/ipl-clean-room.md). IPL fidelity: it is not byte-equivalent to the Nintendo IPL; boot timing and
 * post-boot state are not claimed equivalent.
 */
#ifndef SUPERFRIENDO_SPC700_H
#define SUPERFRIENDO_SPC700_H

#include <stddef.h>
#include <stdint.h>

#define SUPERFRIENDO_SPC700_PSW_C 0x01u
#define SUPERFRIENDO_SPC700_PSW_Z 0x02u
#define SUPERFRIENDO_SPC700_PSW_I 0x04u
#define SUPERFRIENDO_SPC700_PSW_H 0x08u
#define SUPERFRIENDO_SPC700_PSW_B 0x10u
#define SUPERFRIENDO_SPC700_PSW_P 0x20u
#define SUPERFRIENDO_SPC700_PSW_V 0x40u
#define SUPERFRIENDO_SPC700_PSW_N 0x80u

#define SUPERFRIENDO_SPC700_ROM_BASE 0xFFC0u
#define SUPERFRIENDO_SPC700_ROM_SIZE 64u

typedef struct superfriendo_core_spc700 {
  uint16_t pc;
  uint8_t ctl;       /* $F1 as last written: bits 0-2 timer enables, bit 7 boot ROM enable */
  uint8_t flat;      /* 1: every access is plain RAM (single-step vector map); reset leaves it alone */
  uint8_t a, x, y, sp, psw;
  uint8_t test;      /* $F0 */
  uint8_t dsp_addr;  /* $F2 */
  uint8_t in[4];     /* main CPU to SMP: what $F4-$F7 read */
  uint8_t out[4];    /* SMP to main CPU: what the main CPU reads at $2140-$2143 */
  uint8_t timer_target[3];
  uint8_t timer_stage[3]; /* stage-2 counters */
  uint8_t timer_out[3];   /* 4-bit output counters */
  uint16_t timer_div[3];  /* stage-1 cycle accumulators */
  uint8_t dsp_wr_flag; /* 1 after a $F3 write the machine has not yet forwarded to the S-DSP (07-07), else 0 */
  uint8_t dsp_wr_addr; /* register of that write */
  uint8_t dsp_wr_val;  /* value of that write */
  uint8_t pad0[3];
  uint64_t cycles;   /* documented instruction cycle counts accumulated by superfriendo_core_spc700_step */
  uint8_t dsp_reg[128];
  uint8_t ram[65536];
} superfriendo_core_spc700;

/* Writes every field: every register 0, flat 0, cycles 0, RAM 0. Not a hardware reset. */
void superfriendo_core_spc700_init(superfriendo_core_spc700 *s);

/* Boot state (flat mode is left as it is): ports and timers cleared, boot ROM enabled, SP 0 (the boot ROM sets it), PSW 0, PC from the ROM reset vector. RAM is untouched. */
void superfriendo_core_spc700_reset(superfriendo_core_spc700 *s);

/* Executes one instruction and returns its cycle count (documented table; taken branches add 2). */
uint32_t superfriendo_core_spc700_step(superfriendo_core_spc700 *s);

/* Main-CPU side of the four ports: write sets what $F4+n reads; read returns what $F4+n last wrote. n is masked to 0..3. */
void superfriendo_core_spc700_port_write(superfriendo_core_spc700 *s, uint32_t n, uint8_t v);
uint8_t superfriendo_core_spc700_port_read(const superfriendo_core_spc700 *s, uint32_t n);

#endif
