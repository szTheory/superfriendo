/*
 * cpu_exec.inc - the CPU part of the unity translation unit c/core/sys.c (plan 02-04; CPU-01, D-14, D-19,
 * D-20). Included after cpu_tables.inc, whose static const tables it reads. Not compiled on its own.
 *
 * This is the step skeleton: state snapshot, opcode fetch, NOP and WDM, and the fail-closed rule that every
 * other opcode performs its opcode fetch and then faults (never a silent NOP). Later plans add mnemonics to
 * the switch in xkq_core_cpu_step; the shapes of NOP and WDM come from docs/cpu/recipes.tsv (group 19a), not
 * from any vector:
 *   cycle 1  opcode fetch      PBR:PC        pins d p   (read, value used)
 *   cycle 2  internal cycle    PBR:PC+1      no pins    (a read with none of VDA, VPA, VPB: NOMEM, cost 6)
 * PC advances by 1 (NOP) or 2 (WDM), wrapping inside the program bank.
 */

/* Bits 4-6 of the trace pin byte from the machine state before the first cycle: e, m, x. M is bit 5 and X is
 * bit 4 of P. */
static uint32_t cpu_pins_snapshot(const xkq_core_sys *s) {
  return ((s->e & 1u) << 4) | (((s->p >> 5) & 1u) << 5) | (((s->p >> 4) & 1u) << 6);
}

/* The 24-bit address PBR:(PC + off), the offset wrapping inside the program bank. */
static uint32_t cpu_prog_addr(const xkq_core_sys *s, uint32_t off) {
  return ((s->pbr & 0xFFu) << 16) | ((s->pc + off) & 0xFFFFu);
}

/* Emulation mode keeps the high byte of S at $01 (datasheet: SH is forced to 1 while E=1). The pinned
 * SingleStepTests 65816 vectors start e=1 tests with an S whose high byte is not 1 and expect $01xx afterwards,
 * so the step forces it at the start and again at the end of an instruction; no stack cycle sees the stale byte. */
static void cpu_force_sh(xkq_core_sys *s) {
  if (s->e == 1u) s->s = 0x0100u | (s->s & 0xFFu);
}

/* Defined in cpu_special.inc (included after this file): the mode rules, XCE and the reset sequence. */
static void cpu_apply_mode(xkq_core_sys *s);
static void cpu_xce(xkq_core_sys *s);
static void cpu_reset_sequence(xkq_core_sys *s);

/* Group 19a with a flag effect: the opcode fetch is cycle 1 (done by the caller); cycle 2 is an internal read of
 * PBR:PC+1; P is committed after the last cycle, with the mode rules applied. PC advances by 1. */
static void cpu_op_flags(xkq_core_sys *s, uint32_t clear_mask, uint32_t set_mask) {
  (void)xkq_core_bus_read(s, cpu_prog_addr(s, 1u), 0u);
  s->pc = (s->pc + 1u) & 0xFFFFu;
  s->p = (s->p & ~clear_mask & 0xFFu) | set_mask;
  cpu_apply_mode(s);
}

/* Group 18s (REP, SEP): cycle 2 reads the immediate at PBR:PC+1 (VPA), cycle 3 is an internal read of the same
 * address; P is committed after the last cycle. PC advances by 2. */
static void cpu_op_repsep(xkq_core_sys *s, uint32_t is_sep) {
  uint32_t imm = xkq_core_bus_read(s, cpu_prog_addr(s, 1u), XKQ_PIN_VPA) & 0xFFu;
  (void)xkq_core_bus_read(s, cpu_prog_addr(s, 1u), 0u);
  s->pc = (s->pc + 2u) & 0xFFFFu;
  if (is_sep != 0u) s->p = (s->p | imm) & 0xFFu;
  else s->p = s->p & ~imm & 0xFFu;
  cpu_apply_mode(s);
}

uint32_t xkq_core_cpu_step(xkq_core_sys *s) {
  uint32_t op;
  uint32_t mn;
  uint32_t status;
  if (s->fault != 0u) return XKQ_STEP_FAULT;
  cpu_force_sh(s);
  if ((s->pend & XKQ_PEND_RESET) != 0u) {
    cpu_reset_sequence(s);
    status = XKQ_STEP_DONE;
  } else {
    s->pins_emx = cpu_pins_snapshot(s);
    op = xkq_core_bus_read(s, cpu_prog_addr(s, 0u), XKQ_PIN_VDA | XKQ_PIN_VPA) & 0xFFu;
    mn = (uint32_t)k_op_mnemonic[op];
    status = XKQ_STEP_DONE;
    switch (mn) {
      case XKQ_MN_NOP:
      case XKQ_MN_WDM:
        (void)xkq_core_bus_read(s, cpu_prog_addr(s, 1u), 0u);
        s->pc = (s->pc + (mn == XKQ_MN_NOP ? 1u : 2u)) & 0xFFFFu;
        break;
      case XKQ_MN_CLC: cpu_op_flags(s, 0x01u, 0u); break;
      case XKQ_MN_SEC: cpu_op_flags(s, 0u, 0x01u); break;
      case XKQ_MN_CLI: cpu_op_flags(s, 0x04u, 0u); break;
      case XKQ_MN_SEI: cpu_op_flags(s, 0u, 0x04u); break;
      case XKQ_MN_CLV: cpu_op_flags(s, 0x40u, 0u); break;
      case XKQ_MN_CLD: cpu_op_flags(s, 0x08u, 0u); break;
      case XKQ_MN_SED: cpu_op_flags(s, 0u, 0x08u); break;
      case XKQ_MN_REP: cpu_op_repsep(s, 0u); break;
      case XKQ_MN_SEP: cpu_op_repsep(s, 1u); break;
      case XKQ_MN_XCE:
        (void)xkq_core_bus_read(s, cpu_prog_addr(s, 1u), 0u);
        s->pc = (s->pc + 1u) & 0xFFFFu;
        cpu_xce(s);
        break;
      default:
        s->fault = XKQ_FAULT_UNIMPLEMENTED;
        status = XKQ_STEP_FAULT;
        break;
    }
  }
  cpu_force_sh(s);
  s->poll_clock = s->trace[(s->trace_count - 1u) & (uint64_t)(XKQ_TRACE_RECORDS - 1u)].t_start;
  s->pins_emx = 0u;
  return status;
}

/* 1 when every register is in range. */
static uint32_t cpu_regs_in_range(const xkq_core_sys *s) {
  if (s->c > 0xFFFFu || s->x > 0xFFFFu || s->y > 0xFFFFu || s->s > 0xFFFFu || s->d > 0xFFFFu || s->pc > 0xFFFFu) return 0u;
  if (s->dbr > 0xFFu || s->pbr > 0xFFu || s->p > 0xFFu || s->e > 1u) return 0u;
  return 1u;
}

uint32_t xkq_core_cpu_invariants(xkq_core_sys *s) {
  uint32_t r = 0u;
  if (s->e == 1u && ((s->p & 0x30u) != 0x30u)) r |= 1u;
  if (s->e == 1u && ((s->s >> 8) & 0xFFu) != 1u) r |= 2u;
  if ((s->p & 0x10u) != 0u && (((s->x >> 8) & 0xFFu) != 0u || ((s->y >> 8) & 0xFFu) != 0u)) r |= 4u;
  if (cpu_regs_in_range(s) == 0u) r |= 8u;
  if (r != 0u) s->fault = XKQ_FAULT_INVARIANT;
  return r;
}

uint32_t xkq_core_debug_set_regs(xkq_core_sys *s, uint32_t pc, uint32_t sp, uint32_t p, uint32_t a, uint32_t x,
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
  s->halt = 0u;
  s->pend = 0u;
  s->fault = 0u;
  s->pins_emx = 0u;
  return 0u;
}

/* Serialization: little endian, field by field, in this order (the order is the format):
 * u32 c x y s d pc dbr pbr p e halt pend pins_emx fault (14 x 4 bytes), then u64 poll_clock nmi_edge_at
 * irq_assert_at (3 x 8 bytes): XKQ_CPU_STATE_BYTES = 80. */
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

uint32_t xkq_core_cpu_write_state(const xkq_core_sys *s, uint8_t *dst, uint32_t cap) {
  uint32_t at = 0u;
  if (cap < XKQ_CPU_STATE_BYTES) return 0u;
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

uint32_t xkq_core_cpu_read_state(xkq_core_sys *s, const uint8_t *src, uint32_t len) {
  uint32_t i;
  if (len != XKQ_CPU_STATE_BYTES) return 1u;
  /* range checks first, so a refused buffer changes nothing (no local array: the wasm object keeps no stack) */
  for (i = 0u; i < 6u; i++) {
    if (cpu_get32(src, 4u * i) > 0xFFFFu) return 1u;
  }
  for (i = 6u; i < 9u; i++) {
    if (cpu_get32(src, 4u * i) > 0xFFu) return 1u;
  }
  if (cpu_get32(src, 36u) > 1u || cpu_get32(src, 40u) > XKQ_HALT_STP || cpu_get32(src, 44u) > 15u) return 1u;
  if ((cpu_get32(src, 48u) & ~0x70u) != 0u || cpu_get32(src, 52u) > XKQ_FAULT_INVARIANT) return 1u;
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
