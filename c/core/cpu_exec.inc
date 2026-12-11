/*
 * cpu_exec.inc - the CPU part of the unity translation unit c/core/sys.c (plan 02-04; CPU-01, D-14, D-19,
 * D-20). Included after cpu_tables.inc, whose static const tables it reads. Not compiled on its own.
 *
 * The opcode step and arithmetic/logical data path. The shapes of NOP and WDM come from docs/cpu/recipes.tsv
 * (group 19a), not from any vector:
 *   cycle 1  opcode fetch      PBR:PC        pins d p   (read, value used)
 *   cycle 2  internal cycle    PBR:PC+1      no pins    (a read with none of VDA, VPA, VPB: NOMEM, cost 6)
 * PC advances by 1 (NOP) or 2 (WDM), wrapping inside the program bank.
 */

/* Bits 4-6 of the trace pin byte from the machine state before the first cycle: e, m, x. M is bit 5 and X is
 * bit 4 of P. */
static uint32_t cpu_pins_snapshot(const superfriendo_core_sys *s) {
  return ((s->e & 1u) << 4) | (((s->p >> 5) & 1u) << 5) | (((s->p >> 4) & 1u) << 6);
}

/* The 24-bit address PBR:(PC + off), the offset wrapping inside the program bank. */
static uint32_t cpu_prog_addr(const superfriendo_core_sys *s, uint32_t off) {
  return ((s->pbr & 0xFFu) << 16) | ((s->pc + off) & 0xFFFFu);
}

/* Emulation mode keeps the high byte of S at $01 (datasheet: SH is forced to 1 while E=1). The pinned
 * SingleStepTests 65816 vectors start e=1 tests with an S whose high byte is not 1 and expect $01xx afterwards,
 * so the step forces it at the start and again at the end of an instruction; no stack cycle sees the stale byte. */
static void cpu_force_sh(superfriendo_core_sys *s) {
  if (s->e == 1u) s->s = 0x0100u | (s->s & 0xFFu);
}

/* Defined in cpu_special.inc (included after this file): the mode rules, XCE and the reset sequence. */
static void cpu_apply_mode(superfriendo_core_sys *s);
static void cpu_xce(superfriendo_core_sys *s);
static void cpu_reset_sequence(superfriendo_core_sys *s);
static void cpu_op_branch(superfriendo_core_sys *s, uint32_t mn);
static void cpu_op_jump(superfriendo_core_sys *s, uint32_t op, uint32_t mn);
static void cpu_op_stack(superfriendo_core_sys *s, uint32_t op, uint32_t mn);
static void cpu_op_software_interrupt(superfriendo_core_sys *s, uint32_t mn);
static void cpu_op_rti(superfriendo_core_sys *s);
static uint32_t cpu_op_block_move(superfriendo_core_sys *s, uint32_t mn);
static void cpu_op_interrupt_entry(superfriendo_core_sys *s);
static void cpu_op_xba(superfriendo_core_sys *s);

/* Group 19a with a flag effect: the opcode fetch is cycle 1 (done by the caller); cycle 2 is an internal read of
 * PBR:PC+1; P is committed after the last cycle, with the mode rules applied. PC advances by 1. */
static void cpu_op_flags(superfriendo_core_sys *s, uint32_t clear_mask, uint32_t set_mask) {
  (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 1u), 0u);
  s->pc = (s->pc + 1u) & 0xFFFFu;
  s->p = (s->p & ~clear_mask & 0xFFu) | set_mask;
  cpu_apply_mode(s);
}

/* Group 18s (REP, SEP): cycle 2 reads the immediate at PBR:PC+1 (VPA), cycle 3 is an internal read of the same
 * address; P is committed after the last cycle. PC advances by 2. */
static void cpu_op_repsep(superfriendo_core_sys *s, uint32_t is_sep) {
  uint32_t imm = superfriendo_core_bus_read(s, cpu_prog_addr(s, 1u), SUPERFRIENDO_PIN_VPA) & 0xFFu;
  (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 1u), 0u);
  s->pc = (s->pc + 2u) & 0xFFFFu;
  if (is_sep != 0u) s->p = (s->p | imm) & 0xFFu;
  else s->p = s->p & ~imm & 0xFFu;
  cpu_apply_mode(s);
}

/* N and Z of a result at the destination width (wide = 1: 16 bit), the other flags unchanged. */
static void cpu_set_nz(superfriendo_core_sys *s, uint32_t v, uint32_t wide) {
  uint32_t n = wide != 0u ? (v >> 15) & 1u : (v >> 7) & 1u;
  uint32_t z = (wide != 0u ? v & 0xFFFFu : v & 0xFFu) == 0u ? 1u : 0u;
  s->p = (s->p & ~0x82u & 0xFFu) | (n << 7) | (z << 1);
}

/* 1 when the accumulator (is_acc = 1, flag M) or the index registers (flag X) are 16 bit. */
static uint32_t cpu_wide(const superfriendo_core_sys *s, uint32_t is_acc) {
  return (s->p & (is_acc != 0u ? 0x20u : 0x10u)) == 0u ? 1u : 0u;
}

static uint32_t cpu_mask(uint32_t wide) { return wide != 0u ? 0xFFFFu : 0xFFu; }

static uint32_t cpu_operand(superfriendo_core_sys *s, uint32_t op) {
  uint32_t mode = (uint32_t)k_op_mode[op];
  uint32_t wide = cpu_wide(s, 1u);
  uint32_t value;
  uint32_t bytes = (uint32_t)k_op_bytes[op];
  if (mode == SUPERFRIENDO_MODE_IMM) {
    value = cpu_fetch_byte(s, 1u);
    if (wide != 0u) value |= cpu_fetch_byte(s, 2u) << 8;
    bytes = 2u + wide;
  } else {
    value = cpu_data_read(s, cpu_resolve(s, mode, CPU_CLS_READ), wide);
  }
  s->pc = (s->pc + bytes) & 0xFFFFu;
  return value & cpu_mask(wide);
}

static void cpu_set_carry(superfriendo_core_sys *s, uint32_t carry) {
  s->p = (s->p & ~0x01u & 0xFFu) | (carry & 1u);
}

static void cpu_set_zero(superfriendo_core_sys *s, uint32_t value, uint32_t wide) {
  uint32_t zero = (value & cpu_mask(wide)) == 0u ? 1u : 0u;
  s->p = (s->p & ~0x02u & 0xFFu) | (zero << 1);
}

static void cpu_set_cv(superfriendo_core_sys *s, uint32_t carry, uint32_t overflow) {
  s->p = (s->p & ~0x41u & 0xFFu) | (carry & 1u) | ((overflow & 1u) << 6);
}

static void cpu_store_a(superfriendo_core_sys *s, uint32_t value, uint32_t wide) {
  if (wide != 0u) s->c = value & 0xFFFFu;
  else s->c = (s->c & 0xFF00u) | (value & 0xFFu);
}

static void cpu_op_logic(superfriendo_core_sys *s, uint32_t op, uint32_t mn) {
  uint32_t wide = cpu_wide(s, 1u);
  uint32_t mask = cpu_mask(wide);
  uint32_t a = s->c & mask;
  uint32_t b = cpu_operand(s, op);
  uint32_t result;
  if (mn == SUPERFRIENDO_MN_ORA) result = a | b;
  else if (mn == SUPERFRIENDO_MN_AND) result = a & b;
  else result = a ^ b;
  result &= mask;
  cpu_store_a(s, result, wide);
  cpu_set_nz(s, result, wide);
}

/* ADC/SBC use binary overflow; decimal mode adjusts each nibble independently. ADC's V sees adjusted lower
 * nibbles and the unadjusted top result. SBC's C and V are from the binary subtraction, while N and Z use the
 * final adjusted result. */
static void cpu_op_adc_sbc(superfriendo_core_sys *s, uint32_t op, uint32_t is_sbc) {
  uint32_t wide = cpu_wide(s, 1u);
  uint32_t mask = cpu_mask(wide);
  uint32_t sign = wide != 0u ? 0x8000u : 0x80u;
  uint32_t bits = wide != 0u ? 16u : 8u;
  uint32_t a = s->c & mask;
  uint32_t b = cpu_operand(s, op);
  uint32_t result;
  uint32_t carry;
  uint32_t overflow;
  if ((s->p & 0x08u) != 0u && is_sbc == 0u) {
    uint32_t decimal_carry = s->p & 1u;
    uint32_t pre = 0u;
    uint32_t shift;
    result = 0u;
    for (shift = 0u; shift < bits; shift += 4u) {
      uint32_t ad = (a >> shift) & 0x0Fu;
      uint32_t bd = (b >> shift) & 0x0Fu;
      uint32_t sum = ad + bd + decimal_carry;
      uint32_t adjusted = sum >= 10u ? (sum + 6u) & 0x0Fu : sum;
      result |= adjusted << shift;
      pre |= ((shift == bits - 4u ? sum : adjusted) & 0x0Fu) << shift;
      decimal_carry = sum >= 10u ? 1u : 0u;
    }
    carry = decimal_carry;
    overflow = ((~(a ^ b) & (a ^ pre) & sign) != 0u) ? 1u : 0u;
  } else if ((s->p & 0x08u) != 0u) {
    uint32_t borrow = (s->p & 1u) == 0u ? 1u : 0u;
    uint32_t binary_borrow = borrow;
    uint32_t binary_sub = b + binary_borrow;
    uint32_t binary_result = (a - binary_sub) & mask;
    uint32_t shift;
    carry = a >= binary_sub ? 1u : 0u;
    overflow = (((a ^ b) & (a ^ binary_result) & sign) != 0u) ? 1u : 0u;
    result = 0u;
    for (shift = 0u; shift < bits; shift += 4u) {
      int32_t digit = (int32_t)((a >> shift) & 0x0Fu) - (int32_t)((b >> shift) & 0x0Fu) - (int32_t)borrow;
      if (digit < 0) {
        digit -= 6;
        borrow = 1u;
      } else {
        borrow = 0u;
      }
      result |= ((uint32_t)digit & 0x0Fu) << shift;
    }
  } else if (is_sbc == 0u) {
    uint32_t sum = a + b + (s->p & 1u);
    result = sum & mask;
    carry = sum > mask ? 1u : 0u;
    overflow = ((~(a ^ b) & (a ^ result) & sign) != 0u) ? 1u : 0u;
  } else {
    uint32_t borrow = (s->p & 1u) == 0u ? 1u : 0u;
    uint32_t sub = b + borrow;
    result = (a - sub) & mask;
    carry = a >= sub ? 1u : 0u;
    overflow = (((a ^ b) & (a ^ result) & sign) != 0u) ? 1u : 0u;
  }
  cpu_store_a(s, result, wide);
  cpu_set_cv(s, carry, overflow);
  cpu_set_nz(s, result, wide);
}

static void cpu_op_compare(superfriendo_core_sys *s, uint32_t op, uint32_t mn) {
  uint32_t is_acc = mn == SUPERFRIENDO_MN_CMP ? 1u : 0u;
  uint32_t wide = cpu_wide(s, is_acc);
  uint32_t mask = cpu_mask(wide);
  uint32_t left;
  uint32_t right;
  uint32_t result;
  if (mn == SUPERFRIENDO_MN_CMP) left = s->c & mask;
  else if (mn == SUPERFRIENDO_MN_CPX) left = s->x & mask;
  else left = s->y & mask;
  if (mn == SUPERFRIENDO_MN_CMP) right = cpu_operand(s, op);
  else {
    uint32_t mode = (uint32_t)k_op_mode[op];
    if (mode == SUPERFRIENDO_MODE_IMM) {
      right = cpu_fetch_byte(s, 1u);
      if (wide != 0u) right |= cpu_fetch_byte(s, 2u) << 8;
      s->pc = (s->pc + 2u + wide) & 0xFFFFu;
    } else {
      right = cpu_data_read(s, cpu_resolve(s, mode, CPU_CLS_READ), wide);
      s->pc = (s->pc + (uint32_t)k_op_bytes[op]) & 0xFFFFu;
    }
  }
  right &= mask;
  result = (left - right) & mask;
  cpu_set_carry(s, left >= right ? 1u : 0u);
  cpu_set_nz(s, result, wide);
}

static void cpu_op_bit(superfriendo_core_sys *s, uint32_t op) {
  uint32_t wide = cpu_wide(s, 1u);
  uint32_t mask = cpu_mask(wide);
  uint32_t mode = (uint32_t)k_op_mode[op];
  uint32_t value;
  if (mode == SUPERFRIENDO_MODE_IMM) {
    value = cpu_fetch_byte(s, 1u);
    if (wide != 0u) value |= cpu_fetch_byte(s, 2u) << 8;
    s->pc = (s->pc + 2u + wide) & 0xFFFFu;
    cpu_set_zero(s, (s->c & mask) & value, wide);
    return;
  }
  value = cpu_data_read(s, cpu_resolve(s, mode, CPU_CLS_READ), wide);
  s->pc = (s->pc + (uint32_t)k_op_bytes[op]) & 0xFFFFu;
  s->p = s->p & ~0xC2u & 0xFFu;
  if ((value & (wide != 0u ? 0x8000u : 0x80u)) != 0u) s->p |= 0x80u;
  if ((value & (wide != 0u ? 0x4000u : 0x40u)) != 0u) s->p |= 0x40u;
  if (((s->c & mask) & value & mask) == 0u) s->p |= 0x02u;
}

static uint32_t cpu_rmw_read(superfriendo_core_sys *s, uint32_t addr) {
  return superfriendo_core_bus_read(s, addr, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_MLB) & 0xFFu;
}

static void cpu_rmw_write(superfriendo_core_sys *s, uint32_t addr, uint32_t value) {
  superfriendo_core_bus_write(s, addr, value & 0xFFu, SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_MLB);
}

static uint32_t cpu_rmw_result(superfriendo_core_sys *s, uint32_t mn, uint32_t value, uint32_t wide) {
  uint32_t mask = cpu_mask(wide);
  uint32_t sign = wide != 0u ? 0x8000u : 0x80u;
  uint32_t carry_in = s->p & 1u;
  uint32_t carry_out = 0u;
  uint32_t result = value & mask;
  if (mn == SUPERFRIENDO_MN_ASL || mn == SUPERFRIENDO_MN_ROL) {
    carry_out = (result & sign) != 0u ? 1u : 0u;
    result = ((result << 1) | (mn == SUPERFRIENDO_MN_ROL ? carry_in : 0u)) & mask;
    cpu_set_carry(s, carry_out);
    cpu_set_nz(s, result, wide);
  } else if (mn == SUPERFRIENDO_MN_LSR || mn == SUPERFRIENDO_MN_ROR) {
    carry_out = result & 1u;
    result = (result >> 1) | (mn == SUPERFRIENDO_MN_ROR ? (carry_in << (wide != 0u ? 15u : 7u)) : 0u);
    cpu_set_carry(s, carry_out);
    cpu_set_nz(s, result, wide);
  } else if (mn == SUPERFRIENDO_MN_INC) {
    result = (result + 1u) & mask;
    cpu_set_nz(s, result, wide);
  } else if (mn == SUPERFRIENDO_MN_DEC) {
    result = (result - 1u) & mask;
    cpu_set_nz(s, result, wide);
  } else if (mn == SUPERFRIENDO_MN_TSB) {
    cpu_set_zero(s, (s->c & mask) & result, wide);
    result = (result | (s->c & mask)) & mask;
  } else {
    cpu_set_zero(s, (s->c & mask) & result, wide);
    result = (result & ~(s->c & mask)) & mask;
  }
  return result;
}

static void cpu_op_rmw(superfriendo_core_sys *s, uint32_t op, uint32_t mn) {
  uint32_t wide = cpu_wide(s, 1u);
  uint32_t mode = (uint32_t)k_op_mode[op];
  uint32_t mask = cpu_mask(wide);
  uint32_t value;
  uint32_t result;
  uint32_t r;
  uint32_t lo_addr;
  uint32_t hi_addr;
  uint32_t old_modify;
  uint32_t modify_addr;
  if (mode == SUPERFRIENDO_MODE_ACC) {
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    s->pc = (s->pc + 1u) & 0xFFFFu;
    value = s->c & mask;
    result = cpu_rmw_result(s, mn, value, wide);
    cpu_store_a(s, result, wide);
    return;
  }
  r = cpu_resolve(s, mode, CPU_CLS_RMW);
  lo_addr = cpu_data_addr(r, 0u);
  hi_addr = cpu_data_addr(r, 1u);
  value = cpu_rmw_read(s, lo_addr);
  if (wide != 0u) value |= cpu_rmw_read(s, hi_addr) << 8;
  s->pc = (s->pc + (uint32_t)k_op_bytes[op]) & 0xFFFFu;
  modify_addr = wide != 0u ? hi_addr : lo_addr;
  old_modify = wide != 0u ? (value >> 8) & 0xFFu : value & 0xFFu;
  if (s->e == 1u) superfriendo_core_bus_write(s, modify_addr, old_modify, SUPERFRIENDO_PIN_WR | SUPERFRIENDO_PIN_MLB);
  else (void)superfriendo_core_bus_read(s, modify_addr, SUPERFRIENDO_PIN_MLB);
  result = cpu_rmw_result(s, mn, value, wide);
  if (wide != 0u) cpu_rmw_write(s, hi_addr, result >> 8);
  cpu_rmw_write(s, lo_addr, result);
}

/* Group 1 loads: reg 0 = A (width M), 1 = X, 2 = Y (width X). Immediate: cycles 2 and 3 fetch the operand
 * bytes (group 18); every other mode resolves an address and reads one or two bytes (low byte first). */
static void cpu_op_load(superfriendo_core_sys *s, uint32_t op, uint32_t reg) {
  uint32_t mode = (uint32_t)k_op_mode[op];
  uint32_t wide = cpu_wide(s, reg == 0u ? 1u : 0u);
  uint32_t v;
  uint32_t bytes = (uint32_t)k_op_bytes[op];
  if (mode == SUPERFRIENDO_MODE_IMM) {
    v = cpu_fetch_byte(s, 1u);
    if (wide != 0u) v |= cpu_fetch_byte(s, 2u) << 8;
    bytes = 2u + wide;
  } else {
    v = cpu_data_read(s, cpu_resolve(s, mode, CPU_CLS_READ), wide);
  }
  s->pc = (s->pc + bytes) & 0xFFFFu;
  if (reg == 0u) s->c = wide != 0u ? v : (s->c & 0xFF00u) | v;
  else if (reg == 1u) s->x = v;
  else s->y = v;
  cpu_set_nz(s, v, wide);
}

/* Group 1 stores: reg 0 = STA (width M), 1 = STX, 2 = STY (width X), 3 = STZ (width M, stores zero). */
static void cpu_op_store(superfriendo_core_sys *s, uint32_t op, uint32_t reg) {
  uint32_t wide = cpu_wide(s, reg == 0u || reg == 3u ? 1u : 0u);
  uint32_t r = cpu_resolve(s, (uint32_t)k_op_mode[op], CPU_CLS_WRITE);
  uint32_t v = 0u;
  if (reg == 0u) v = s->c;
  else if (reg == 1u) v = s->x;
  else if (reg == 2u) v = s->y;
  cpu_data_write(s, r, wide, v);
  s->pc = (s->pc + (uint32_t)k_op_bytes[op]) & 0xFFFFu;
}

/* Register transfers, register increments and decrements (recipe groups 19a and 8: the opcode fetch and one internal
 * read of PBR:PC+1; PC advances by 1). The 16-bit pair TCD TDC TCS TSC ignores M; the index transfers follow X
 * (an X = 1 register holds a zero high byte); TXS and TCS in emulation mode write only the low byte of S; no flags
 * for TCS and TXS; N and Z from the result at the destination width. */
static void cpu_op_implied(superfriendo_core_sys *s, uint32_t mn) {
  uint32_t xw = cpu_wide(s, 0u);
  uint32_t mw = cpu_wide(s, 1u);
  uint32_t v;
  cpu_io_at(s, cpu_prog_addr(s, 1u));
  s->pc = (s->pc + 1u) & 0xFFFFu;
  switch (mn) {
    case SUPERFRIENDO_MN_TAX: v = s->c & (xw != 0u ? 0xFFFFu : 0xFFu); s->x = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_TAY: v = s->c & (xw != 0u ? 0xFFFFu : 0xFFu); s->y = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_TXA:
      v = s->x & (mw != 0u ? 0xFFFFu : 0xFFu);
      s->c = mw != 0u ? v : (s->c & 0xFF00u) | v;
      cpu_set_nz(s, v, mw);
      break;
    case SUPERFRIENDO_MN_TYA:
      v = s->y & (mw != 0u ? 0xFFFFu : 0xFFu);
      s->c = mw != 0u ? v : (s->c & 0xFF00u) | v;
      cpu_set_nz(s, v, mw);
      break;
    case SUPERFRIENDO_MN_TXY: v = s->x; s->y = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_TYX: v = s->y; s->x = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_TSX: v = s->s & (xw != 0u ? 0xFFFFu : 0xFFu); s->x = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_TXS: s->s = s->e == 1u ? 0x0100u | (s->x & 0xFFu) : s->x & 0xFFFFu; break;
    case SUPERFRIENDO_MN_TCS: s->s = s->e == 1u ? 0x0100u | (s->c & 0xFFu) : s->c & 0xFFFFu; break;
    case SUPERFRIENDO_MN_TSC: s->c = s->s & 0xFFFFu; cpu_set_nz(s, s->c, 1u); break;
    case SUPERFRIENDO_MN_TCD: s->d = s->c & 0xFFFFu; cpu_set_nz(s, s->d, 1u); break;
    case SUPERFRIENDO_MN_TDC: s->c = s->d & 0xFFFFu; cpu_set_nz(s, s->c, 1u); break;
    case SUPERFRIENDO_MN_INX: v = (s->x + 1u) & (xw != 0u ? 0xFFFFu : 0xFFu); s->x = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_DEX: v = (s->x - 1u) & (xw != 0u ? 0xFFFFu : 0xFFu); s->x = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_INY: v = (s->y + 1u) & (xw != 0u ? 0xFFFFu : 0xFFu); s->y = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_DEY: v = (s->y - 1u) & (xw != 0u ? 0xFFFFu : 0xFFu); s->y = v; cpu_set_nz(s, v, xw); break;
    case SUPERFRIENDO_MN_INC:
      v = (s->c + 1u) & (mw != 0u ? 0xFFFFu : 0xFFu);
      s->c = mw != 0u ? v : (s->c & 0xFF00u) | v;
      cpu_set_nz(s, v, mw);
      break;
    default:
      v = (s->c - 1u) & (mw != 0u ? 0xFFFFu : 0xFFu);
      s->c = mw != 0u ? v : (s->c & 0xFF00u) | v;
      cpu_set_nz(s, v, mw);
      break;
  }
}

uint32_t superfriendo_core_cpu_step(superfriendo_core_sys *s) {
  uint32_t op;
  uint32_t mn;
  uint32_t status;
  uint32_t sample_new_i = 0u;
  uint32_t old_i = s->p & 0x04u;
  /* Live opcode scratch: 0 until an opcode is fetched, so a fault between steps (scheduler, event, DMA)
   * captures 0 while a fault during an instruction captures the in-flight opcode. */
  s->cpu_opcode = 0u;
  if (s->fault != 0u) return SUPERFRIENDO_STEP_FAULT;
  cpu_force_sh(s);
  if (s->halt == SUPERFRIENDO_HALT_STP && (s->pend & SUPERFRIENDO_PEND_RESET) == 0u) return SUPERFRIENDO_STEP_HALTED;
  if (s->halt == SUPERFRIENDO_HALT_WAI && (s->pend & SUPERFRIENDO_PEND_RESET) == 0u) {
    if (sched_wai_wake(s) == 0u) {
      superfriendo_core_bus_idle(s, SUPERFRIENDO_BUS_NO_ADDR);
      if (s->fault != SUPERFRIENDO_FAULT_NONE) return SUPERFRIENDO_STEP_FAULT;
      s->poll_clock = s->trace[(s->trace_count - 1u) & (uint64_t)(SUPERFRIENDO_TRACE_RECORDS - 1u)].t_start;
      return SUPERFRIENDO_STEP_DONE;
    }
    s->halt = SUPERFRIENDO_HALT_RUN;
    sched_latch_wai_interrupt(s);
  }
  if ((s->pend & SUPERFRIENDO_PEND_RESET) != 0u) {
    cpu_reset_sequence(s);
    status = SUPERFRIENDO_STEP_DONE;
    sample_new_i = 1u;
  } else {
    if (sched_poll_interrupts(s) != 0u) return SUPERFRIENDO_STEP_FAULT;
    if ((s->pend & (SUPERFRIENDO_PEND_NMI | SUPERFRIENDO_PEND_IRQ)) != 0u) {
      s->pins_emx = cpu_pins_snapshot(s);
      cpu_op_interrupt_entry(s);
      status = SUPERFRIENDO_STEP_DONE;
      sample_new_i = 1u;
      goto step_finish;
    }
    s->pins_emx = cpu_pins_snapshot(s);
    op = superfriendo_core_bus_read(s, cpu_prog_addr(s, 0u), SUPERFRIENDO_PIN_VDA | SUPERFRIENDO_PIN_VPA) & 0xFFu;
    s->cpu_opcode = op;
    mn = (uint32_t)k_op_mnemonic[op];
    status = SUPERFRIENDO_STEP_DONE;
    switch (mn) {
      case SUPERFRIENDO_MN_NOP:
      case SUPERFRIENDO_MN_WDM:
        (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 1u), 0u);
        s->pc = (s->pc + (mn == SUPERFRIENDO_MN_NOP ? 1u : 2u)) & 0xFFFFu;
        break;
      case SUPERFRIENDO_MN_WAI:
      case SUPERFRIENDO_MN_STP:
        cpu_io_at(s, cpu_prog_addr(s, 1u));
        cpu_io_at(s, cpu_prog_addr(s, 1u));
        s->pc = (s->pc + 1u) & 0xFFFFu;
        s->halt = mn == SUPERFRIENDO_MN_WAI ? SUPERFRIENDO_HALT_WAI : SUPERFRIENDO_HALT_STP;
        break;
      case SUPERFRIENDO_MN_CLC: cpu_op_flags(s, 0x01u, 0u); break;
      case SUPERFRIENDO_MN_SEC: cpu_op_flags(s, 0u, 0x01u); break;
      case SUPERFRIENDO_MN_CLI: cpu_op_flags(s, 0x04u, 0u); break;
      case SUPERFRIENDO_MN_SEI: cpu_op_flags(s, 0u, 0x04u); break;
      case SUPERFRIENDO_MN_CLV: cpu_op_flags(s, 0x40u, 0u); break;
      case SUPERFRIENDO_MN_CLD: cpu_op_flags(s, 0x08u, 0u); break;
      case SUPERFRIENDO_MN_SED: cpu_op_flags(s, 0u, 0x08u); break;
      case SUPERFRIENDO_MN_REP: cpu_op_repsep(s, 0u); break;
      case SUPERFRIENDO_MN_SEP: cpu_op_repsep(s, 1u); break;
      case SUPERFRIENDO_MN_XCE:
        (void)superfriendo_core_bus_read(s, cpu_prog_addr(s, 1u), 0u);
        s->pc = (s->pc + 1u) & 0xFFFFu;
        cpu_xce(s);
        break;
      case SUPERFRIENDO_MN_BPL:
      case SUPERFRIENDO_MN_BMI:
      case SUPERFRIENDO_MN_BVC:
      case SUPERFRIENDO_MN_BVS:
      case SUPERFRIENDO_MN_BCC:
      case SUPERFRIENDO_MN_BCS:
      case SUPERFRIENDO_MN_BNE:
      case SUPERFRIENDO_MN_BEQ:
      case SUPERFRIENDO_MN_BRA:
      case SUPERFRIENDO_MN_BRL:
        cpu_op_branch(s, mn);
        break;
      case SUPERFRIENDO_MN_JMP:
      case SUPERFRIENDO_MN_JML:
      case SUPERFRIENDO_MN_JSR:
      case SUPERFRIENDO_MN_JSL:
      case SUPERFRIENDO_MN_RTS:
      case SUPERFRIENDO_MN_RTL:
        cpu_op_jump(s, op, mn);
        break;
      case SUPERFRIENDO_MN_PHA:
      case SUPERFRIENDO_MN_PHX:
      case SUPERFRIENDO_MN_PHY:
      case SUPERFRIENDO_MN_PHP:
      case SUPERFRIENDO_MN_PHB:
      case SUPERFRIENDO_MN_PHD:
      case SUPERFRIENDO_MN_PHK:
      case SUPERFRIENDO_MN_PLA:
      case SUPERFRIENDO_MN_PLX:
      case SUPERFRIENDO_MN_PLY:
      case SUPERFRIENDO_MN_PLP:
      case SUPERFRIENDO_MN_PLB:
      case SUPERFRIENDO_MN_PLD:
      case SUPERFRIENDO_MN_PEA:
      case SUPERFRIENDO_MN_PEI:
      case SUPERFRIENDO_MN_PER:
        cpu_op_stack(s, op, mn);
        break;
      case SUPERFRIENDO_MN_XBA:
        cpu_op_xba(s);
        break;
      case SUPERFRIENDO_MN_BRK:
      case SUPERFRIENDO_MN_COP:
        cpu_op_software_interrupt(s, mn);
        break;
      case SUPERFRIENDO_MN_RTI:
        cpu_op_rti(s);
        break;
      case SUPERFRIENDO_MN_MVN:
      case SUPERFRIENDO_MN_MVP:
        status = cpu_op_block_move(s, mn);
        break;
      case SUPERFRIENDO_MN_LDA: cpu_op_load(s, op, 0u); break;
      case SUPERFRIENDO_MN_LDX: cpu_op_load(s, op, 1u); break;
      case SUPERFRIENDO_MN_LDY: cpu_op_load(s, op, 2u); break;
      case SUPERFRIENDO_MN_STA: cpu_op_store(s, op, 0u); break;
      case SUPERFRIENDO_MN_STX: cpu_op_store(s, op, 1u); break;
      case SUPERFRIENDO_MN_STY: cpu_op_store(s, op, 2u); break;
      case SUPERFRIENDO_MN_STZ: cpu_op_store(s, op, 3u); break;
      case SUPERFRIENDO_MN_ADC: cpu_op_adc_sbc(s, op, 0u); break;
      case SUPERFRIENDO_MN_SBC: cpu_op_adc_sbc(s, op, 1u); break;
      case SUPERFRIENDO_MN_ORA:
      case SUPERFRIENDO_MN_AND:
      case SUPERFRIENDO_MN_EOR:
        cpu_op_logic(s, op, mn);
        break;
      case SUPERFRIENDO_MN_CMP:
      case SUPERFRIENDO_MN_CPX:
      case SUPERFRIENDO_MN_CPY:
        cpu_op_compare(s, op, mn);
        break;
      case SUPERFRIENDO_MN_BIT: cpu_op_bit(s, op); break;
      case SUPERFRIENDO_MN_ASL:
      case SUPERFRIENDO_MN_LSR:
      case SUPERFRIENDO_MN_ROL:
      case SUPERFRIENDO_MN_ROR:
      case SUPERFRIENDO_MN_TSB:
      case SUPERFRIENDO_MN_TRB:
        cpu_op_rmw(s, op, mn);
        break;
      case SUPERFRIENDO_MN_TAX: case SUPERFRIENDO_MN_TAY: case SUPERFRIENDO_MN_TXA: case SUPERFRIENDO_MN_TYA: case SUPERFRIENDO_MN_TXY: case SUPERFRIENDO_MN_TYX:
      case SUPERFRIENDO_MN_TSX: case SUPERFRIENDO_MN_TXS: case SUPERFRIENDO_MN_TCS: case SUPERFRIENDO_MN_TSC: case SUPERFRIENDO_MN_TCD: case SUPERFRIENDO_MN_TDC:
      case SUPERFRIENDO_MN_INX: case SUPERFRIENDO_MN_INY: case SUPERFRIENDO_MN_DEX: case SUPERFRIENDO_MN_DEY:
        cpu_op_implied(s, mn);
        break;
      case SUPERFRIENDO_MN_INC:
      case SUPERFRIENDO_MN_DEC:
        cpu_op_rmw(s, op, mn);
        break;
      default:
        superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_UNIMPLEMENTED, SUPERFRIENDO_FAULT_STAGE_CPU_DECODE);
        status = SUPERFRIENDO_STEP_FAULT;
        break;
    }
    if (mn == SUPERFRIENDO_MN_RTI) sample_new_i = 1u;
  }
step_finish:
  s->cpu_opcode = 0u;
  if (s->fault != SUPERFRIENDO_FAULT_NONE) {
    s->pins_emx = 0u;
    return SUPERFRIENDO_STEP_FAULT;
  }
  cpu_force_sh(s);
  s->poll_clock = s->trace[(s->trace_count - 1u) & (uint64_t)(SUPERFRIENDO_TRACE_RECORDS - 1u)].t_start;
  /* pad0 retains the I value sampled at the previous instruction boundary. RTI and RESET expose their new I. */
  s->pad0 = sample_new_i != 0u ? s->p & 0x04u : old_i;
  s->pins_emx = 0u;
  return status;
}

/* 1 when every register is in range. */
static uint32_t cpu_regs_in_range(const superfriendo_core_sys *s) {
  if (s->c > 0xFFFFu || s->x > 0xFFFFu || s->y > 0xFFFFu || s->s > 0xFFFFu || s->d > 0xFFFFu || s->pc > 0xFFFFu) return 0u;
  if (s->dbr > 0xFFu || s->pbr > 0xFFu || s->p > 0xFFu || s->e > 1u) return 0u;
  return 1u;
}

uint32_t superfriendo_core_cpu_invariants(superfriendo_core_sys *s) {
  uint32_t r = 0u;
  if (s->e == 1u && ((s->p & 0x30u) != 0x30u)) r |= 1u;
  if (s->e == 1u && ((s->s >> 8) & 0xFFu) != 1u) r |= 2u;
  if ((s->p & 0x10u) != 0u && (((s->x >> 8) & 0xFFu) != 0u || ((s->y >> 8) & 0xFFu) != 0u)) r |= 4u;
  if (cpu_regs_in_range(s) == 0u) r |= 8u;
  if (r != 0u) superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_INVARIANT, SUPERFRIENDO_FAULT_STAGE_CPU_INVARIANT);
  return r;
}

uint32_t superfriendo_core_debug_set_regs(superfriendo_core_sys *s, uint32_t pc, uint32_t sp, uint32_t p, uint32_t a, uint32_t x,
                                 uint32_t y, uint32_t dbr, uint32_t d, uint32_t pbr, uint32_t e) {
  if (pc > 0xFFFFu || sp > 0xFFFFu || a > 0xFFFFu || x > 0xFFFFu || y > 0xFFFFu || d > 0xFFFFu) return 1u;
  if (p > 0xFFu || dbr > 0xFFu || pbr > 0xFFu || e > 1u) return 1u;
  s->pc = pc;
  s->s = sp;
  s->p = p;
  s->c = a;
  s->x = x;
  s->y = y;
  s->dbr = dbr;
  s->d = d;
  s->pbr = pbr;
  s->e = e;
  s->pad0 = p & 0x04u;
  s->halt = 0u;
  s->pend = 0u;
  superfriendo_core_fault_clear(s);
  s->pins_emx = 0u;
  return 0u;
}

/* Serialization: little endian, field by field, in this order (the order is the format):
 * u32 c x y s d pc dbr pbr p e halt pend pins_emx fault (14 x 4 bytes), then u64 poll_clock nmi_edge_at
 * irq_assert_at (3 x 8 bytes): SUPERFRIENDO_CPU_STATE_BYTES = 80. */
static uint32_t cpu_put32(uint8_t *dst, uint32_t at, uint32_t v) {
  dst[at] = (uint8_t)(v & 0xFFu);
  dst[at + 1u] = (uint8_t)((v >> 8) & 0xFFu);
  dst[at + 2u] = (uint8_t)((v >> 16) & 0xFFu);
  dst[at + 3u] = (uint8_t)((v >> 24) & 0xFFu);
  return at + 4u;
}

static uint32_t cpu_put64(uint8_t *dst, uint32_t at, uint64_t v) {
  uint32_t i;
  for (i = 0u; i < 8u; i++) dst[at + i] = (uint8_t)((v >> (8u * i)) & 0xFFu);
  return at + 8u;
}

static uint32_t cpu_get32(const uint8_t *src, uint32_t at) {
  return (uint32_t)src[at] | ((uint32_t)src[at + 1u] << 8) | ((uint32_t)src[at + 2u] << 16) |
         ((uint32_t)src[at + 3u] << 24);
}

static uint64_t cpu_get64(const uint8_t *src, uint32_t at) {
  uint64_t v = 0u;
  uint32_t i;
  for (i = 0u; i < 8u; i++) v |= (uint64_t)src[at + i] << (8u * i);
  return v;
}

uint32_t superfriendo_core_cpu_write_state(const superfriendo_core_sys *s, uint8_t *dst, uint32_t cap) {
  uint32_t at = 0u;
  if (cap < SUPERFRIENDO_CPU_STATE_BYTES) return 0u;
  at = cpu_put32(dst, at, s->c);
  at = cpu_put32(dst, at, s->x);
  at = cpu_put32(dst, at, s->y);
  at = cpu_put32(dst, at, s->s);
  at = cpu_put32(dst, at, s->d);
  at = cpu_put32(dst, at, s->pc);
  at = cpu_put32(dst, at, s->dbr);
  at = cpu_put32(dst, at, s->pbr);
  at = cpu_put32(dst, at, s->p);
  at = cpu_put32(dst, at, s->e);
  at = cpu_put32(dst, at, s->halt);
  at = cpu_put32(dst, at, s->pend);
  at = cpu_put32(dst, at, s->pins_emx);
  at = cpu_put32(dst, at, s->fault);
  at = cpu_put64(dst, at, s->poll_clock);
  at = cpu_put64(dst, at, s->nmi_edge_at);
  at = cpu_put64(dst, at, s->irq_assert_at);
  return at;
}

/* Range rules of a serialized CPU block, shared by superfriendo_core_cpu_read_state and the snapshot validator (snap.inc):
 * returns 1 when every field is in range. No local array: the wasm object keeps no stack. */
static uint32_t cpu_state_ranges_ok(const uint8_t *src) {
  uint32_t i;
  for (i = 0u; i < 6u; i++) {
    if (cpu_get32(src, 4u * i) > 0xFFFFu) return 0u;
  }
  for (i = 6u; i < 9u; i++) {
    if (cpu_get32(src, 4u * i) > 0xFFu) return 0u;
  }
  if (cpu_get32(src, 36u) > 1u || cpu_get32(src, 40u) > SUPERFRIENDO_HALT_STP || cpu_get32(src, 44u) > 15u) return 0u;
  if ((cpu_get32(src, 48u) & ~0x70u) != 0u || cpu_get32(src, 52u) > SUPERFRIENDO_FAULT_INVARIANT) return 0u;
  return 1u;
}

uint32_t superfriendo_core_cpu_read_state(superfriendo_core_sys *s, const uint8_t *src, uint32_t len) {
  if (len != SUPERFRIENDO_CPU_STATE_BYTES) return 1u;
  /* range checks first, so a refused buffer changes nothing */
  if (cpu_state_ranges_ok(src) == 0u) return 1u;
  s->c = cpu_get32(src, 0u);
  s->x = cpu_get32(src, 4u);
  s->y = cpu_get32(src, 8u);
  s->s = cpu_get32(src, 12u);
  s->d = cpu_get32(src, 16u);
  s->pc = cpu_get32(src, 20u);
  s->dbr = cpu_get32(src, 24u);
  s->pbr = cpu_get32(src, 28u);
  s->p = cpu_get32(src, 32u);
  s->e = cpu_get32(src, 36u);
  s->halt = cpu_get32(src, 40u);
  s->pend = cpu_get32(src, 44u);
  s->pins_emx = cpu_get32(src, 48u);
  s->fault = cpu_get32(src, 52u);
  s->poll_clock = cpu_get64(src, 56u);
  s->nmi_edge_at = cpu_get64(src, 64u);
  s->irq_assert_at = cpu_get64(src, 72u);
  return 0u;
}
