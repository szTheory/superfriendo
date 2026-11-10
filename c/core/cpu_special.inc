/*
 * cpu_special.inc - the mode rules, XCE and the reset sequence of the CPU part of c/core/sys.c (plan 02-12;
 * CPU-01 group (i), D-20, docs/cpu/design.md, datasheet 7.7-7.10 and section 2.25). Included after cpu_exec.inc,
 * which declares these static functions. Not compiled on its own.
 */

/* The mode rules applied when P or E has just been committed: while E = 1 the M and X flags read 1 (REP and
 * SEP cannot clear them); while the X flag is 1 the index high bytes are 0 (a later REP does not restore them). */
static void cpu_apply_mode(xkq_core_sys *s) {
  if (s->e == 1u) s->p |= 0x30u;
  /* two separate conditional stores: a pair of adjacent masks is vectorised into an SSE move on x86_64, which the
   * purity row rejects as a scalar floating-point instruction (the instruction is not used as one) */
  if ((s->p & 0x10u) != 0u) {
    if (s->x > 0xFFu) s->x &= 0xFFu;
    if (s->y > 0xFFu) s->y &= 0xFFu;
  }
}

/* XCE: carry and E exchange. To E = 1 the M and X flags become 1, the index high bytes 0 and the S high byte $01
 * (the last by cpu_force_sh at the end of the step); to E = 0 M and X stay 1. */
static void cpu_xce(xkq_core_sys *s) {
  uint32_t carry = s->p & 1u;
  uint32_t old_e = s->e & 1u;
  s->p = (s->p & ~1u & 0xFFu) | old_e;
  s->e = carry;
  cpu_apply_mode(s);
}

/* The reset sequence (docs/cpu/recipes.tsv group 22a in emulation mode, 7 cycles; datasheet note 10: RWB stays
 * high in the stack cycles, so they are reads and write nothing):
 *   1  opcode-fetch shaped read at PBR:PC   pins d p   (data discarded, PC not advanced)
 *   2  internal read at PBR:PC              no pins
 *   3  stack read at 0:S                    pin d      (the PBR slot is skipped in emulation mode)
 *   4  stack read at 0:S-1                  pin d
 *   5  stack read at 0:S-2                  pin d
 *   6  vector low byte at 0:$FFFC           pins d v
 *   7  vector high byte at 0:$FFFD          pins d v
 * RES forces D = 0, DBR = 0, PBR = 0, E = 1, M = X = 1, the D flag 0, I = 1, the index high bytes 0 and the S
 * high byte 1 before the first cycle; A, the low bytes of X, Y and S, and N V Z C are not initialised. S ends
 * three below where it started, wrapping inside page 1. Reset also clears WAI and STP and its own request bit. */
static void cpu_reset_sequence(xkq_core_sys *s) {
  uint32_t sl;
  uint32_t lo;
  uint32_t hi;
  s->d = 0u;
  s->dbr = 0u;
  s->pbr = 0u;
  s->e = 1u;
  s->p = (s->p | 0x34u) & ~0x08u & 0xFFu;
  cpu_apply_mode(s);
  s->s = 0x0100u | (s->s & 0xFFu);
  s->halt = XKQ_HALT_RUN;
  s->pins_emx = cpu_pins_snapshot(s);
  sl = s->s & 0xFFu;
  (void)xkq_core_bus_read(s, cpu_prog_addr(s, 0u), XKQ_PIN_VDA | XKQ_PIN_VPA);
  (void)xkq_core_bus_read(s, cpu_prog_addr(s, 0u), 0u);
  (void)xkq_core_bus_read(s, 0x000100u | sl, XKQ_PIN_VDA);
  (void)xkq_core_bus_read(s, 0x000100u | ((sl - 1u) & 0xFFu), XKQ_PIN_VDA);
  (void)xkq_core_bus_read(s, 0x000100u | ((sl - 2u) & 0xFFu), XKQ_PIN_VDA);
  s->s = 0x0100u | ((sl - 3u) & 0xFFu);
  lo = xkq_core_bus_read(s, 0x00FFFCu, XKQ_PIN_VDA | XKQ_PIN_VPB) & 0xFFu;
  hi = xkq_core_bus_read(s, 0x00FFFDu, XKQ_PIN_VDA | XKQ_PIN_VPB) & 0xFFu;
  s->pc = lo | (hi << 8);
  s->pend &= ~XKQ_PEND_RESET;
}
