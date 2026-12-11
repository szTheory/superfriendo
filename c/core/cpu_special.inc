/*
 * cpu_special.inc - control-flow, stack, mode and reset instructions for c/core/sys.c (CPU-01 groups (i), (vii),
 * (viii), D-20, docs/cpu/recipes.tsv and docs/cpu/design.md). Included after cpu_exec.inc,
 * which declares these static functions. Not compiled on its own.
 */

/* The mode rules applied when P or E has just been committed: while E = 1 the M and X flags read 1 (REP and
 * SEP cannot clear them); while the X flag is 1 the index high bytes are 0 (a later REP does not restore them). */
static void cpu_apply_mode(superfriendo_core_sys *s) {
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
static void cpu_xce(superfriendo_core_sys *s) {
  uint32_t carry = s->p & 1u;
  uint32_t old_e = s->e & 1u;
  s->p = (s->p & ~1u & 0xFFu) | old_e;
  s->e = carry;
  cpu_apply_mode(s);
}

/* Branch conditions use the incoming P value; branch address arithmetic wraps within PBR. */
static uint32_t cpu_branch_taken(const superfriendo_core_sys *s, uint32_t mn) {
  if (mn == SUPERFRIENDO_MN_BPL) return (s->p & 0x80u) == 0u ? 1u : 0u;
  if (mn == SUPERFRIENDO_MN_BMI) return (s->p & 0x80u) != 0u ? 1u : 0u;
  if (mn == SUPERFRIENDO_MN_BVC) return (s->p & 0x40u) == 0u ? 1u : 0u;
  if (mn == SUPERFRIENDO_MN_BVS) return (s->p & 0x40u) != 0u ? 1u : 0u;
  if (mn == SUPERFRIENDO_MN_BCC) return (s->p & 0x01u) == 0u ? 1u : 0u;
  if (mn == SUPERFRIENDO_MN_BCS) return (s->p & 0x01u) != 0u ? 1u : 0u;
  if (mn == SUPERFRIENDO_MN_BNE) return (s->p & 0x02u) == 0u ? 1u : 0u;
  if (mn == SUPERFRIENDO_MN_BEQ) return (s->p & 0x02u) != 0u ? 1u : 0u;
  return 1u;
}

static void cpu_op_branch(superfriendo_core_sys *s, uint32_t mn) {
  uint32_t offset;
  uint32_t base;
  uint32_t target;
  uint32_t disp;
  uint32_t taken;
  if (mn == SUPERFRIENDO_MN_BRL) {
    offset = cpu_fetch_byte(s, 1u) | (cpu_fetch_byte(s, 2u) << 8);
    cpu_io_at(s, cpu_prog_addr(s, 2u));
    disp = offset < 0x8000u ? offset : (offset | 0xFFFF0000u);
    s->pc = (s->pc + 3u + disp) & 0xFFFFu;
    return;
  }
  offset = cpu_fetch_byte(s, 1u);
  base = (s->pc + 2u) & 0xFFFFu;
  taken = cpu_branch_taken(s, mn);
  target = base;
  if (taken != 0u) {
    disp = offset < 0x80u ? offset : (offset | 0xFFFFFF00u);
    target = (base + disp) & 0xFFFFu;
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    if (s->e == 1u && ((base ^ target) & 0xFF00u) != 0u) cpu_io_at(s, cpu_prog_addr(s, 1u));
  }
  s->pc = target;
}

/* Old-style emulation stack operations wrap on page 1. The new-style calls and stack-relative values use all
 * sixteen S bits, may access below page 1, and rely on cpu_force_sh() at the step boundary to restore SH. */
static uint32_t cpu_stack_addr(const superfriendo_core_sys *s, uint32_t old_style) {
  if (old_style != 0u && s->e == 1u) return 0x0100u | (s->s & 0xFFu);
  return s->s & 0xFFFFu;
}

static void cpu_stack_push(superfriendo_core_sys *s, uint32_t value, uint32_t old_style) {
  uint32_t addr = cpu_stack_addr(s, old_style);
  superfriendo_core_bus_write(s, addr, value & 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  if (old_style != 0u && s->e == 1u) s->s = 0x0100u | ((s->s - 1u) & 0xFFu);
  else s->s = (s->s - 1u) & 0xFFFFu;
}

static uint32_t cpu_stack_pull(superfriendo_core_sys *s, uint32_t old_style) {
  uint32_t value;
  if (old_style != 0u && s->e == 1u) s->s = 0x0100u | ((s->s + 1u) & 0xFFu);
  else s->s = (s->s + 1u) & 0xFFFFu;
  value = cpu_data_byte(s, cpu_stack_addr(s, old_style));
  return value;
}

static void cpu_stack_push_value(superfriendo_core_sys *s, uint32_t value, uint32_t wide, uint32_t old_style) {
  if (wide != 0u) cpu_stack_push(s, value >> 8, old_style);
  cpu_stack_push(s, value, old_style);
}

static uint32_t cpu_stack_pull_value(superfriendo_core_sys *s, uint32_t wide, uint32_t old_style) {
  uint32_t value = cpu_stack_pull(s, old_style);
  if (wide != 0u) value |= cpu_stack_pull(s, old_style) << 8;
  return value;
}

static void cpu_op_stack(superfriendo_core_sys *s, uint32_t op, uint32_t mn) {
  uint32_t wide;
  uint32_t value;
  uint32_t lo;
  uint32_t hi;
  uint32_t off;
  uint32_t addr;
  if (mn == SUPERFRIENDO_MN_PHA || mn == SUPERFRIENDO_MN_PHX || mn == SUPERFRIENDO_MN_PHY || mn == SUPERFRIENDO_MN_PHP ||
      mn == SUPERFRIENDO_MN_PHB || mn == SUPERFRIENDO_MN_PHD || mn == SUPERFRIENDO_MN_PHK) {
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    s->pc = (s->pc + 1u) & 0xFFFFu;
    if (mn == SUPERFRIENDO_MN_PHA) {
      wide = cpu_wide(s, 1u);
      cpu_stack_push_value(s, s->c, wide, 1u);
    } else if (mn == SUPERFRIENDO_MN_PHX || mn == SUPERFRIENDO_MN_PHY) {
      wide = cpu_wide(s, 0u);
      cpu_stack_push_value(s, mn == SUPERFRIENDO_MN_PHX ? s->x : s->y, wide, 1u);
    } else if (mn == SUPERFRIENDO_MN_PHP) cpu_stack_push(s, s->p, 1u);
    else if (mn == SUPERFRIENDO_MN_PHB) cpu_stack_push(s, s->dbr, 1u);
    else if (mn == SUPERFRIENDO_MN_PHK) cpu_stack_push(s, s->pbr, 1u);
    else cpu_stack_push_value(s, s->d, 1u, 0u);
    return;
  }
  if (mn == SUPERFRIENDO_MN_PLA || mn == SUPERFRIENDO_MN_PLX || mn == SUPERFRIENDO_MN_PLY || mn == SUPERFRIENDO_MN_PLP ||
      mn == SUPERFRIENDO_MN_PLB || mn == SUPERFRIENDO_MN_PLD) {
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    s->pc = (s->pc + 1u) & 0xFFFFu;
    if (mn == SUPERFRIENDO_MN_PLA) {
      wide = cpu_wide(s, 1u);
      value = cpu_stack_pull_value(s, wide, 1u);
      cpu_store_a(s, value, wide);
      cpu_set_nz(s, value, wide);
    } else if (mn == SUPERFRIENDO_MN_PLX || mn == SUPERFRIENDO_MN_PLY) {
      wide = cpu_wide(s, 0u);
      value = cpu_stack_pull_value(s, wide, 1u);
      if (mn == SUPERFRIENDO_MN_PLX) s->x = value;
      else s->y = value;
      cpu_set_nz(s, value, wide);
    } else if (mn == SUPERFRIENDO_MN_PLP) {
      s->p = cpu_stack_pull(s, 1u);
      cpu_apply_mode(s);
    } else if (mn == SUPERFRIENDO_MN_PLB) {
      /* Table 5-7 group 22b addresses PLB with the full S+1 value; the emulation boundary restores SH after the step. */
      s->dbr = cpu_stack_pull(s, 0u);
      cpu_set_nz(s, s->dbr, 0u);
    } else {
      value = cpu_stack_pull_value(s, 1u, 0u);
      s->d = value;
      cpu_set_nz(s, value, 1u);
    }
    return;
  }
  if (mn == SUPERFRIENDO_MN_PEA) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    s->pc = (s->pc + (uint32_t)k_op_bytes[op]) & 0xFFFFu;
    cpu_stack_push_value(s, lo | (hi << 8), 1u, 0u);
    return;
  }
  if (mn == SUPERFRIENDO_MN_PEI) {
    off = cpu_fetch_byte(s, 1u);
    if ((s->d & 0xFFu) != 0u) cpu_io_at(s, cpu_prog_addr(s, 1u));
    addr = cpu_dp_flat(s, off);
    lo = cpu_data_byte(s, addr);
    hi = cpu_data_byte(s, (addr + 1u) & 0xFFFFu);
    s->pc = (s->pc + (uint32_t)k_op_bytes[op]) & 0xFFFFu;
    cpu_stack_push_value(s, lo | (hi << 8), 1u, 0u);
    return;
  }
  if (mn == SUPERFRIENDO_MN_PER) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 2u), 0u);
    value = lo | (hi << 8);
    off = value < 0x8000u ? value : (value | 0xFFFF0000u);
    value = (s->pc + (uint32_t)k_op_bytes[op] + off) & 0xFFFFu;
    s->pc = (s->pc + (uint32_t)k_op_bytes[op]) & 0xFFFFu;
    cpu_stack_push_value(s, value, 1u, 0u);
  }
}

static void cpu_op_jump(superfriendo_core_sys *s, uint32_t op, uint32_t mn) {
  uint32_t mode = (uint32_t)k_op_mode[op];
  uint32_t lo;
  uint32_t hi;
  uint32_t bank;
  uint32_t addr;
  uint32_t ret;
  uint32_t target;
  if (mn == SUPERFRIENDO_MN_JMP && mode == SUPERFRIENDO_MODE_ABS) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    s->pc = lo | (hi << 8);
  } else if (mn == SUPERFRIENDO_MN_JMP && mode == SUPERFRIENDO_MODE_ABSI) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    addr = lo | (hi << 8);
    lo = cpu_data_byte(s, addr);
    hi = cpu_data_byte(s, (addr + 1u) & 0xFFFFu);
    s->pc = lo | (hi << 8);
  } else if (mn == SUPERFRIENDO_MN_JMP && mode == SUPERFRIENDO_MODE_ABSXI) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    cpu_io_at(s, cpu_prog_addr(s, 2u));
    addr = ((lo | (hi << 8)) + cpu_idx_reg(s, 0u)) & 0xFFFFu;
    bank = (s->pbr & 0xFFu) << 16;
    lo = cpu_data_byte(s, bank | addr);
    hi = cpu_data_byte(s, bank | ((addr + 1u) & 0xFFFFu));
    s->pc = lo | (hi << 8);
  } else if ((mn == SUPERFRIENDO_MN_JML || mn == SUPERFRIENDO_MN_JMP) && mode == SUPERFRIENDO_MODE_LONG) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    bank = cpu_fetch_byte(s, 3u);
    s->pc = lo | (hi << 8);
    s->pbr = bank;
  } else if (mn == SUPERFRIENDO_MN_JML && mode == SUPERFRIENDO_MODE_ABSI) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    addr = lo | (hi << 8);
    lo = cpu_data_byte(s, addr);
    hi = cpu_data_byte(s, (addr + 1u) & 0xFFFFu);
    bank = cpu_data_byte(s, (addr + 2u) & 0xFFFFu);
    s->pc = lo | (hi << 8);
    s->pbr = bank;
  } else if (mn == SUPERFRIENDO_MN_JSR && mode == SUPERFRIENDO_MODE_ABS) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    ret = (s->pc + 2u) & 0xFFFFu;
    cpu_io_at(s, cpu_prog_addr(s, 2u));
    cpu_stack_push_value(s, ret, 1u, 1u);
    s->pc = lo | (hi << 8);
  } else if (mn == SUPERFRIENDO_MN_JSR && mode == SUPERFRIENDO_MODE_ABSXI) {
    lo = cpu_fetch_byte(s, 1u);
    ret = (s->pc + 2u) & 0xFFFFu;
    cpu_stack_push_value(s, ret, 1u, 0u);
    hi = cpu_fetch_byte(s, 2u);
    cpu_io_at(s, cpu_prog_addr(s, 2u));
    addr = ((lo | (hi << 8)) + cpu_idx_reg(s, 0u)) & 0xFFFFu;
    bank = (s->pbr & 0xFFu) << 16;
    lo = cpu_data_byte(s, bank | addr);
    hi = cpu_data_byte(s, bank | ((addr + 1u) & 0xFFFFu));
    s->pc = lo | (hi << 8);
  } else if (mn == SUPERFRIENDO_MN_JSL) {
    lo = cpu_fetch_byte(s, 1u);
    hi = cpu_fetch_byte(s, 2u);
    ret = (s->pc + 3u) & 0xFFFFu;
    addr = cpu_stack_addr(s, 0u);
    cpu_stack_push(s, s->pbr, 0u);
    cpu_io_at(s, addr);
    target = cpu_fetch_byte(s, 3u);
    cpu_stack_push_value(s, ret, 1u, 0u);
    s->pc = lo | (hi << 8);
    s->pbr = target;
  } else if (mn == SUPERFRIENDO_MN_RTS) {
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    lo = cpu_stack_pull(s, 1u);
    hi = cpu_stack_pull(s, 1u);
    cpu_io_at(s, cpu_stack_addr(s, 1u));
    s->pc = ((lo | (hi << 8)) + 1u) & 0xFFFFu;
  } else if (mn == SUPERFRIENDO_MN_RTL) {
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    lo = cpu_stack_pull(s, 0u);
    hi = cpu_stack_pull(s, 0u);
    bank = cpu_stack_pull(s, 0u);
    s->pc = ((lo | (hi << 8)) + 1u) & 0xFFFFu;
    s->pbr = bank;
  }
}

static void cpu_op_xba(superfriendo_core_sys *s) {
  uint32_t value = s->c & 0xFFFFu;
  cpu_io_at(s, cpu_prog_addr(s, 1u));
  cpu_io_at(s, cpu_prog_addr(s, 1u));
  s->pc = (s->pc + 1u) & 0xFFFFu;
  s->c = ((value & 0xFFu) << 8) | (value >> 8);
  cpu_set_nz(s, s->c & 0xFFu, 0u);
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
static void cpu_reset_sequence(superfriendo_core_sys *s) {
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
  s->halt = SUPERFRIENDO_HALT_RUN;
  superfriendo_core_fault_clear(s);
  s->pins_emx = cpu_pins_snapshot(s);
  sl = s->s & 0xFFu;
  (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 0u), SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPA);
  (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 0u), 0u);
  (void)superfriendo_core_bus_read(s, 0x000100u | sl, SUPERFRIENDO_PIN_VDA);
  (void)superfriendo_core_bus_read(s, 0x000100u | ((sl - 1u) & 0xFFu), SUPERFRIENDO_PIN_VDA);
  (void)superfriendo_core_bus_read(s, 0x000100u | ((sl - 2u) & 0xFFu), SUPERFRIENDO_PIN_VDA);
  s->s = 0x0100u | ((sl - 3u) & 0xFFu);
  lo = superfriendo_core_bus_read(s, 0x00FFFCu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPB) & 0xFFu;
  hi = superfriendo_core_bus_read(s, 0x00FFFDu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPB) & 0xFFu;
  s->pc = lo | (hi << 8);
  s->pend &= ~SUPERFRIENDO_PEND_RESET;
}

/* Hardware IRQ/NMI entry follows Table 5-7 group 22a and ADR 0003 S13; Phase 2 has no pin oracle. */
static void cpu_op_interrupt_entry(superfriendo_core_sys *s) {
  uint32_t nmi = (s->pend & SUPERFRIENDO_PEND_NMI) != 0u;
  uint32_t vector;
  uint32_t pushed_p = s->p & 0xFFu;
  uint32_t lo;
  uint32_t hi;
  (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 0u), SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPA);
  (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 0u), 0u);
  if (s->e == 0u) cpu_stack_push(s, s->pbr, 1u);
  cpu_stack_push_value(s, s->pc, 1u, 1u);
  if (s->e != 0u) pushed_p &= ~0x10u;
  cpu_stack_push(s, pushed_p, 1u);
  if (s->e != 0u) vector = nmi != 0u ? 0xFFFAu : 0xFFFEu;
  else vector = nmi != 0u ? 0xFFEAu : 0xFFEEu;
  lo = superfriendo_core_bus_read(s, vector, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPB) & 0xFFu;
  hi = superfriendo_core_bus_read(s, vector + 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPB) & 0xFFu;
  s->pc = lo | (hi << 8);
  s->pbr = 0u;
  s->p = (s->p | 0x04u) & ~0x08u & 0xFFu;
  if (nmi != 0u) {
    s->pend &= ~SUPERFRIENDO_PEND_NMI;
    s->nmi_edge_at = ~(uint64_t)0u;
  } else {
    s->pend &= ~SUPERFRIENDO_PEND_IRQ;
  }
}

/* BRK and COP use the software-interrupt recipe (datasheet Table 5-7 group 22j). */
static void cpu_op_software_interrupt(superfriendo_core_sys *s, uint32_t mn) {
  uint32_t ret = (s->pc + 2u) & 0xFFFFu;
  uint32_t vector;
  uint32_t pushed_p = s->p & 0xFFu;
  uint32_t lo;
  uint32_t hi;
  (void)cpu_fetch_byte(s, 1u);
  if (s->e == 0u) cpu_stack_push(s, s->pbr, 1u);
  cpu_stack_push_value(s, ret, 1u, 1u);
  if (s->e == 1u && mn == SUPERFRIENDO_MN_BRK) pushed_p |= 0x10u;
  cpu_stack_push(s, pushed_p, 1u);
  if (s->e != 0u) vector = mn == SUPERFRIENDO_MN_COP ? 0xFFF4u : 0xFFFEu;
  else vector = mn == SUPERFRIENDO_MN_COP ? 0xFFE4u : 0xFFE6u;
  lo = superfriendo_core_bus_read(s, vector, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPB) & 0xFFu;
  hi = superfriendo_core_bus_read(s, vector + 1u, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPB) & 0xFFu;
  s->pc = lo | (hi << 8);
  s->pbr = 0u;
  s->p = (s->p | 0x04u) & ~0x08u & 0xFFu;
}

/* RTI restores P before the next instruction poll, then PC and native PBR. */
static void cpu_op_rti(superfriendo_core_sys *s) {
  uint32_t p;
  uint32_t lo;
  uint32_t hi;
  uint32_t bank = 0u;
  cpu_io_at(s, cpu_prog_addr(s, 1u));
  cpu_io_at(s, cpu_prog_addr(s, 1u));
  p = cpu_stack_pull(s, 1u);
  lo = cpu_stack_pull(s, 1u);
  hi = cpu_stack_pull(s, 1u);
  if (s->e == 0u) bank = cpu_stack_pull(s, 1u);
  s->p = p & 0xFFu;
  s->pc = lo | (hi << 8);
  if (s->e == 0u) s->pbr = bank;
  cpu_apply_mode(s);
}

/* Each block-move step copies one byte; a 16-bit C value counts independently of M. */
static uint32_t cpu_op_block_move(superfriendo_core_sys *s, uint32_t mn) {
  uint32_t dest = cpu_fetch_byte(s, 1u);
  uint32_t src = cpu_fetch_byte(s, 2u);
  uint32_t wide = cpu_wide(s, 0u);
  uint32_t mask = wide != 0u ? 0xFFFFu : 0x00FFu;
  uint32_t addr = (src << 16) | (s->x & mask);
  uint32_t out = (dest << 16) | (s->y & mask);
  uint32_t value = cpu_data_byte(s, addr);
  superfriendo_core_bus_write(s, out, value, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_WR);
  cpu_io_at(s, out);
  cpu_io_at(s, out);
  if (mn == SUPERFRIENDO_MN_MVN) {
    s->x = (s->x + 1u) & mask;
    s->y = (s->y + 1u) & mask;
  } else {
    s->x = (s->x - 1u) & mask;
    s->y = (s->y - 1u) & mask;
  }
  s->c = (s->c - 1u) & 0xFFFFu;
  s->dbr = dest;
  if (s->c == 0xFFFFu) {
    s->pc = (s->pc + 3u) & 0xFFFFu;
    return SUPERFRIENDO_STEP_DONE;
  }
  return SUPERFRIENDO_STEP_CONTINUE;
}
