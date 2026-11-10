/*
 * sys.c - unity root of the 65C816 machine core (plan 02-01; D-01). Parts are .inc files included
 * below; this file is the only translation unit, so the purity rows judge it as one object. Header
 * rules (no libc, no heap, no mutable globals, explicit loops, scalar returns) are in sys.h.
 */
#include "sys.h"

#include "sched.inc"

#include "bus.inc"

void xkq_core_sys_init(xkq_core_sys *s) {
  uint32_t i;
  s->clock = 0u;
  s->accesses = 0u;
  s->hold_until = 0u;
  s->stall_total = 0u;
  s->inj_ordinal = 0u;
  s->inj_len = 0u;
  s->probe_clock = 0u;
  s->trace_count = 0u;
  s->trace_mark = 0u;
  s->trace_fold = 0xcbf29ce484222325ull;
  s->phase0 = 0u;
  s->poll_clock = ~(uint64_t)0u;
  s->nmi_edge_at = ~(uint64_t)0u;
  s->irq_assert_at = ~(uint64_t)0u;
  s->flat_mode = 0u;
  s->flat_bytes = 0u;
  s->memsel = 0u;
  s->hold_owner = XKQ_HOLD_NONE;
  s->latch_cpu = 0u;
  s->latch_ppu1 = 0u;
  s->latch_ppu2 = 0u;
  s->latch_cpuint = 0u;
  s->trace_overflow = 0u;
  s->c = 0u;
  s->x = 0u;
  s->y = 0u;
  s->s = 0u;
  s->d = 0u;
  s->pc = 0u;
  s->dbr = 0u;
  s->pbr = 0u;
  s->p = 0u;
  s->e = 0u;
  s->halt = 0u;
  s->pend = 0u;
  s->pins_emx = 0u;
  s->fault = 0u;
  s->sync_policy = 0u;
  s->probe_enabled = 0u;
  s->probe_base = 0u;
  s->probe_lfsr = 0xACE1u;
  s->probe_div = 1u;
  s->pad0 = 0u;
  s->pad1 = 0u;
  s->pad2 = 0u;
  s->pad3 = 0u;
  s->pad4 = 0u;
  s->pad5 = 0u;
  s->pad6 = 0u;
  s->pad7 = 0u;
  for (i = 0u; i < XKQ_TRACE_RECORDS; i++) {
    s->trace[i].t_start = 0u;
    s->trace[i].w0 = 0u;
    s->trace[i].w1 = 0u;
    s->trace[i].cost = 0u;
    s->trace[i].stall = 0u;
  }
  for (i = 0u; i < XKQ_WRAM_BYTES; i++) s->wram[i] = 0u;
}

uint32_t xkq_core_debug_set_flat(xkq_core_sys *s, uint32_t tail_bytes) {
  if (tail_bytes < XKQ_FLAT_BYTES || s->accesses != 0u) return 1u;
  s->flat_mode = 1u;
  s->flat_bytes = XKQ_FLAT_BYTES;
  return 0u;
}

void xkq_core_debug_set_latch(xkq_core_sys *s, uint32_t owner, uint32_t value) {
  uint32_t v = value & 0xFFu;
  if (owner == XKQ_LATCH_CPU) s->latch_cpu = v;
  else if (owner == XKQ_LATCH_PPU1) s->latch_ppu1 = v;
  else if (owner == XKQ_LATCH_PPU2) s->latch_ppu2 = v;
  else if (owner == XKQ_LATCH_CPUINT) s->latch_cpuint = v;
}

void xkq_core_debug_trace_mark(xkq_core_sys *s) {
  s->trace_mark = s->trace_count;
}

#include "power_on.inc"

#include "cpu_tables.inc"

#include "cpu_modes.inc"

#include "cpu_exec.inc"

#include "cpu_special.inc"

static const char k_empty_name[1] = {0};

uint32_t xkq_core_cpu_opinfo(uint32_t op) {
  uint32_t i = op & 0xFFu;
  return (uint32_t)k_op_mnemonic[i] | ((uint32_t)k_op_mode[i] << 8) | ((uint32_t)k_op_bytes[i] << 16) |
         ((uint32_t)k_op_cycles[i] << 20) | ((uint32_t)k_op_class[i] << 25) | ((uint32_t)k_op_width[i] << 28);
}

const char *xkq_core_cpu_mnemonic_name(uint32_t id) {
  if (id >= 92u) return k_empty_name;
  return k_mn_names[id];
}

const char *xkq_core_cpu_mode_name(uint32_t id) {
  if (id >= 24u) return k_empty_name;
  return k_mode_names[id];
}
