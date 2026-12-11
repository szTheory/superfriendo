/*
 * cpu_modes.inc - the data addressing modes of the CPU part of c/core/sys.c (plan 02-07; CPU-01, D-18, B order
 * (ii)-(iv)). Included after cpu_tables.inc and before cpu_exec.inc. Not compiled on its own.
 *
 * Contract: cpu_resolve(s, mode, cls) performs every cycle of the mode that comes before the data cycles (the
 * operand fetches with VPA, the pointer reads with VDA, the internal cycles of docs/cpu/recipes.tsv conditions
 * `dl` and `px`/`x16`) and returns the effective address of the first data byte as `ea | wrap << 24`:
 *   wrap 0  the successor of a multi-byte access is ea + 1 modulo 2^24 (absolute and long data)
 *   wrap 1  the successor stays inside bank 0, modulo 2^16 (direct page, stack)
 *   wrap 2  the successor stays inside the bank of ea (reserved for the program-bank modes of later plans)
 * cls is the access class of the opcode: 0 = reads its operand (R), 1 = writes it (W), 2 = read-modify-write
 * (RMW). RMW indexing follows the write rule. The indexing internal cycle of the absolute and (d),y modes is
 * present for a write or RMW always and for a read when the index crosses a page or the index registers are 16 bit
 * (Table 5-7 note 4); it sits at the uncorrected address (the base with only the low byte of the sum applied). A
 * direct mode takes one extra internal cycle when DL is not zero (note 2).
 * The PC is not advanced here: operand offsets are relative to the opcode address, the executor advances it.
 */

#define CPU_WRAP24 0u
#define CPU_WRAP16 1u
#define CPU_CLS_READ 0u
#define CPU_CLS_WRITE 1u
#define CPU_CLS_RMW 2u

static uint32_t cpu_prog_addr(const superfriendo_core_sys *s, uint32_t off);

/* An opcode form that is not implemented yet: the step faults closed (never a silent NOP) and reports it. */
static uint32_t cpu_fault_unimplemented(superfriendo_core_sys *s) {
  superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_UNIMPLEMENTED, SUPERFRIENDO_FAULT_STAGE_CPU_UNIMPLEMENTED);
  return SUPERFRIENDO_STEP_FAULT;
}

/* An operand byte at PBR:(PC + off) (pin VPA). */
static uint32_t cpu_fetch_byte(superfriendo_core_sys *s, uint32_t off) {
  return superfriendo_core_bus_read(s, cpu_prog_addr(s, off), SUPERFRIENDO_PIN_VPA) & 0xFFu;
}

/* An internal cycle (no pins: no device is touched) at `addr`. */
static void cpu_io_at(superfriendo_core_sys *s, uint32_t addr) {
  (void)superfriendo_core_bus_read(s, addr, 0u);
}

/* A data byte (pin VDA). */
static uint32_t cpu_data_byte(superfriendo_core_sys *s, uint32_t addr) {
  return superfriendo_core_bus_read(s, addr, SUPERFRIENDO_PIN_VDA) & 0xFFu;
}

/* The index register Y (use_y = 1) or X, as the width flag shows it. */
static uint32_t cpu_idx_reg(const superfriendo_core_sys *s, uint32_t use_y) {
  uint32_t v = use_y != 0u ? s->y : s->x;
  if ((s->p & 0x10u) != 0u) v &= 0xFFu;
  return v & 0xFFFFu;
}

/* The direct-page address D + off + add modulo 2^16 in bank 0; with E = 1 and DL = 0 the offset sum wraps inside
 * the page (datasheet 7.2), which is the rule of d,x d,y (d) (d,x) and (d),y but not of [d] and [d],y. */
static uint32_t cpu_dp_page(const superfriendo_core_sys *s, uint32_t off, uint32_t add) {
  if (s->e == 1u && (s->d & 0xFFu) == 0u) return (s->d + ((off + add) & 0xFFu)) & 0xFFFFu;
  return (s->d + off + add) & 0xFFFFu;
}

/* The same without the page wrap (the long pointer bytes continue into the next page). */
static uint32_t cpu_dp_flat(const superfriendo_core_sys *s, uint32_t off) {
  return (s->d + off) & 0xFFFFu;
}

/* The indexing internal cycle of an absolute or (d),y access: `base` is the 24-bit unindexed address. */
static void cpu_index_io(superfriendo_core_sys *s, uint32_t base, uint32_t idx, uint32_t cls) {
  uint32_t sum = (base & 0xFFFFu) + idx;
  uint32_t crossed = (sum ^ (base & 0xFFFFu)) & 0x1FF00u;
  if (cls != CPU_CLS_READ || crossed != 0u || (s->p & 0x10u) == 0u) {
    cpu_io_at(s, (base & 0xFFFF00u) | ((base + idx) & 0xFFu));
  }
}

/* Absolute family: a, a,x, a,y (three cycles of operand and data bank) and al, al,x (long). */
static uint32_t cpu_res_absolute(superfriendo_core_sys *s, uint32_t mode, uint32_t cls) {
  uint32_t lo;
  uint32_t hi;
  uint32_t bank = (s->dbr & 0xFFu);
  uint32_t base;
  uint32_t idx = 0u;
  lo = cpu_fetch_byte(s, 1u);
  hi = cpu_fetch_byte(s, 2u);
  if (mode == SUPERFRIENDO_MODE_LONG || mode == SUPERFRIENDO_MODE_LONGX) bank = cpu_fetch_byte(s, 3u);
  base = (bank << 16) | (hi << 8) | lo;
  if (mode == SUPERFRIENDO_MODE_ABSX || mode == SUPERFRIENDO_MODE_ABSY) {
    idx = cpu_idx_reg(s, mode == SUPERFRIENDO_MODE_ABSY ? 1u : 0u);
    cpu_index_io(s, base, idx, cls);
  }
  if (mode == SUPERFRIENDO_MODE_LONGX) idx = cpu_idx_reg(s, 0u);
  return ((base + idx) & 0xFFFFFFu) | (CPU_WRAP24 << 24);
}

/* Direct family: d, d,x, d,y. */
static uint32_t cpu_res_direct(superfriendo_core_sys *s, uint32_t mode) {
  uint32_t off = cpu_fetch_byte(s, 1u);
  uint32_t idx = 0u;
  if ((s->d & 0xFFu) != 0u) cpu_io_at(s, cpu_prog_addr(s, 1u));
  if (mode != SUPERFRIENDO_MODE_DP) {
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    idx = cpu_idx_reg(s, mode == SUPERFRIENDO_MODE_DPY ? 1u : 0u);
  }
  return cpu_dp_page(s, off, idx) | (CPU_WRAP16 << 24);
}

/* Direct indirect family: (d), (d,x), (d),y (16-bit pointer and the data bank) and [d], [d],y (24-bit pointer). */
static uint32_t cpu_res_indirect(superfriendo_core_sys *s, uint32_t mode, uint32_t cls) {
  uint32_t off = cpu_fetch_byte(s, 1u);
  uint32_t add = 0u;
  uint32_t lo;
  uint32_t hi;
  uint32_t bank;
  uint32_t base;
  uint32_t idx = 0u;
  if ((s->d & 0xFFu) != 0u) cpu_io_at(s, cpu_prog_addr(s, 1u));
  if (mode == SUPERFRIENDO_MODE_DPXI) {
    cpu_io_at(s, cpu_prog_addr(s, 1u));
    add = cpu_idx_reg(s, 0u);
  }
  if (mode == SUPERFRIENDO_MODE_DPIL || mode == SUPERFRIENDO_MODE_DPILY) {
    lo = cpu_data_byte(s, cpu_dp_flat(s, off));
    hi = cpu_data_byte(s, cpu_dp_flat(s, off + 1u));
    bank = cpu_data_byte(s, cpu_dp_flat(s, off + 2u));
    base = (bank << 16) | (hi << 8) | lo;
    if (mode == SUPERFRIENDO_MODE_DPILY) idx = cpu_idx_reg(s, 1u);
  } else {
    lo = cpu_data_byte(s, cpu_dp_page(s, off, add));
    hi = cpu_data_byte(s, cpu_dp_page(s, off, add + 1u));
    base = ((s->dbr & 0xFFu) << 16) | (hi << 8) | lo;
    if (mode == SUPERFRIENDO_MODE_DPIY) {
      idx = cpu_idx_reg(s, 1u);
      cpu_index_io(s, base, idx, cls);
    }
  }
  return ((base + idx) & 0xFFFFFFu) | (CPU_WRAP24 << 24);
}

/* Stack-relative family: d,s and (d,s),y. */
static uint32_t cpu_res_stack(superfriendo_core_sys *s, uint32_t mode) {
  uint32_t so = cpu_fetch_byte(s, 1u);
  uint32_t at = (s->s + so) & 0xFFFFu;
  uint32_t lo;
  uint32_t hi;
  uint32_t base;
  cpu_io_at(s, cpu_prog_addr(s, 1u));
  if (mode == SUPERFRIENDO_MODE_SR) return at | (CPU_WRAP16 << 24);
  lo = cpu_data_byte(s, at);
  hi = cpu_data_byte(s, (at + 1u) & 0xFFFFu);
  cpu_io_at(s, (at + 1u) & 0xFFFFu);
  base = ((s->dbr & 0xFFu) << 16) | (hi << 8) | lo;
  return ((base + cpu_idx_reg(s, 1u)) & 0xFFFFFFu) | (CPU_WRAP24 << 24);
}

static uint32_t cpu_resolve(superfriendo_core_sys *s, uint32_t mode, uint32_t cls) {
  switch (mode) {
    case SUPERFRIENDO_MODE_ABS:
    case SUPERFRIENDO_MODE_ABSX:
    case SUPERFRIENDO_MODE_ABSY:
    case SUPERFRIENDO_MODE_LONG:
    case SUPERFRIENDO_MODE_LONGX:
      return cpu_res_absolute(s, mode, cls);
    case SUPERFRIENDO_MODE_DP:
    case SUPERFRIENDO_MODE_DPX:
    case SUPERFRIENDO_MODE_DPY:
      return cpu_res_direct(s, mode);
    case SUPERFRIENDO_MODE_DPI:
    case SUPERFRIENDO_MODE_DPXI:
    case SUPERFRIENDO_MODE_DPIY:
    case SUPERFRIENDO_MODE_DPIL:
    case SUPERFRIENDO_MODE_DPILY:
      return cpu_res_indirect(s, mode, cls);
    case SUPERFRIENDO_MODE_SR:
    case SUPERFRIENDO_MODE_SRIY:
      return cpu_res_stack(s, mode);
    default:
      (void)cpu_fault_unimplemented(s);
      return 0u;
  }
}

/* The address of byte k (0 or 1) of a data access resolved to `r`: the successor follows the wrap kind. */
static uint32_t cpu_data_addr(uint32_t r, uint32_t k) {
  uint32_t ea = r & 0xFFFFFFu;
  if ((r >> 24) != CPU_WRAP24) return (ea & 0xFF0000u) | ((ea + k) & 0xFFFFu);
  return (ea + k) & 0xFFFFFFu;
}

/* A data read of one or (wide = 1) two bytes, low byte first. */
static uint32_t cpu_data_read(superfriendo_core_sys *s, uint32_t r, uint32_t wide) {
  uint32_t v = cpu_data_byte(s, cpu_data_addr(r, 0u));
  if (wide != 0u) v |= cpu_data_byte(s, cpu_data_addr(r, 1u)) << 8;
  return v;
}

/* A data write of one or (wide = 1) two bytes, low byte first. */
static void cpu_data_write(superfriendo_core_sys *s, uint32_t r, uint32_t wide, uint32_t v) {
  superfriendo_core_bus_write(s, cpu_data_addr(r, 0u), v & 0xFFu, SUPERFRIENDO_PIN_VDA);
  if (wide != 0u) superfriendo_core_bus_write(s, cpu_data_addr(r, 1u), (v >> 8) & 0xFFu, SUPERFRIENDO_PIN_VDA);
}
