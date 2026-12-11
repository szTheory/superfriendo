/*
 * sched.inc - instruction-atomic runner and timing seams (plan 02-05; D-11, D-13..D-17).
 * Included before bus.inc so the access boundary can call sched_before_access(s, cost).
 */

static uint32_t sched_probe_offset(const superfriendo_core_sys *s, uint32_t addr24) {
  if (s->probe_enabled == 0u) return 0xFFFFFFFFu;
  return (addr24 - s->probe_base) & 0xFFFFFFu;
}

static void sched_probe_catch_up(superfriendo_core_sys *s, uint64_t t) {
  uint64_t period;
  if (s->probe_enabled == 0u) return;
  period = (uint64_t)(s->probe_div == 0u ? 1u : s->probe_div) * 8u;
  while (s->probe_clock <= t && t - s->probe_clock >= period) {
    uint32_t lfsr = s->probe_lfsr & 0xFFFFu;
    uint32_t lsb = lfsr & 1u;
    lfsr >>= 1;
    if (lsb != 0u) lfsr ^= 0xB400u;
    s->probe_lfsr = lfsr;
    s->probe_clock += period;
  }
}

static void sched_settle_to(superfriendo_core_sys *s, uint64_t t) {
  if (s->snes_enabled != 0u) snes_settle_events(s, t);
  else sched_probe_catch_up(s, t);
}

/* Preflight the entire next boundary before it changes time, a latch, memory, counters or trace.
 * The injected hold is considered here and committed only after every bound has passed. */
static uint32_t sched_before_access(superfriendo_core_sys *s, uint32_t cost) {
  uint64_t start = s->clock;
  uint64_t injected_until = 0u;
  uint64_t stall;
  uint32_t injection_fires = 0u;
  uint32_t injection_grows = 0u;
  if (s->fault != SUPERFRIENDO_FAULT_NONE) return 0u;
  /* A CPU quantum cannot issue a bus cycle while the DMA initiator owns the bus. */
  if (s->snes_enabled != 0u && s->snes_dma_active != 0u) return 0u;
  if (cost > SUPERFRIENDO_ACCESS_MAX || s->clock > SUPERFRIENDO_CLOCK_MAX - cost) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
    return 0u;
  }
  if (s->hold_until > start) start = s->hold_until;
  if (s->inj_len != 0u && s->accesses == s->inj_ordinal) {
    injection_fires = 1u;
    if (s->inj_len > SUPERFRIENDO_STALL_MAX || s->clock > SUPERFRIENDO_CLOCK_MAX - SUPERFRIENDO_ACCESS_MAX ||
        s->inj_len > SUPERFRIENDO_CLOCK_MAX - SUPERFRIENDO_ACCESS_MAX - s->clock) {
      superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
      return 0u;
    }
    injected_until = s->clock + s->inj_len;
    if (injected_until > start) {
      start = injected_until;
      injection_grows = 1u;
    }
  }
  stall = start - s->clock;
  if (start > SUPERFRIENDO_CLOCK_MAX - cost || stall > SUPERFRIENDO_STALL_MAX || s->stall_total > UINT64_MAX - stall ||
      s->accesses == UINT64_MAX || s->trace_count == UINT64_MAX) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
    return 0u;
  }
  if (s->snes_enabled != 0u && snes_events_preflight(s, start + (uint64_t)cost) == 0u) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
    return 0u;
  }
  if (injection_grows != 0u && superfriendo_core_bus_hold(s, SUPERFRIENDO_HOLD_EXT0, injected_until) != SUPERFRIENDO_REQUEST_OK) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
    return 0u;
  }
  if (injection_fires != 0u) s->inj_len = 0u;
  return 1u;
}

/* DMA shares the device, latch, trace and counter path but owns its own bus slots. It must not
 * re-enter CPU hold/injector handling; only the first aligned subaccess may have a start floor. */
static inline uint32_t sched_before_dma_access(superfriendo_core_sys *s, uint32_t cost, uint64_t start_floor,
                                               uint64_t *start_out) {
  uint64_t start = s->clock;
  uint64_t stall;
  if (s->fault != SUPERFRIENDO_FAULT_NONE) return 0u;
  if (cost == 0u || cost > SUPERFRIENDO_ACCESS_MAX || s->clock > SUPERFRIENDO_CLOCK_MAX - cost) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
    return 0u;
  }
  if (start_floor > start) start = start_floor;
  stall = start - s->clock;
  if (start > SUPERFRIENDO_CLOCK_MAX - cost || stall > SUPERFRIENDO_STALL_MAX ||
      s->stall_total > UINT64_MAX - stall || s->accesses == UINT64_MAX || s->trace_count == UINT64_MAX) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
    return 0u;
  }
  if (s->snes_enabled == 0u || snes_events_preflight(s, start + (uint64_t)cost) == 0u) {
    superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
    return 0u;
  }
  *start_out = start;
  return 1u;
}

static void sched_access_start(superfriendo_core_sys *s, uint32_t addr24, uint64_t start) {
  if (s->snes_enabled != 0u) snes_settle_events(s, start);
  else if (sched_probe_offset(s, addr24) < 16u) sched_probe_catch_up(s, start);
}

static void sched_after_access(superfriendo_core_sys *s) {
  if (s->snes_enabled != 0u) {
    snes_after_access(s);
    snes_settle_events(s, s->clock);
  }
  else if (s->sync_policy == 1u) sched_probe_catch_up(s, s->clock);
}

static uint32_t sched_poll_interrupts(superfriendo_core_sys *s) {
  if (s->snes_enabled != 0u) {
    /* Device state is current through this boundary; poll_clock still decides sample eligibility. */
    snes_settle_events(s, s->clock);
    if (s->fault != SUPERFRIENDO_FAULT_NONE) return 1u;
  }
  if (s->nmi_edge_at != ~(uint64_t)0u && s->nmi_edge_at <= s->poll_clock) {
    s->pend |= SUPERFRIENDO_PEND_NMI;
    return 0u;
  }
  if (s->irq_assert_at != ~(uint64_t)0u && s->irq_assert_at <= s->poll_clock && (s->pad0 & 0x04u) == 0u) {
    s->pend |= SUPERFRIENDO_PEND_IRQ;
  }
  return 0u;
}

static uint32_t sched_wai_wake(superfriendo_core_sys *s) {
  if (s->snes_enabled != 0u) snes_settle_events(s, s->clock);
  return s->nmi_edge_at <= s->clock || s->irq_assert_at <= s->clock;
}

static void sched_latch_wai_interrupt(superfriendo_core_sys *s) {
  if (s->nmi_edge_at <= s->clock) s->pend |= SUPERFRIENDO_PEND_NMI;
  else if (s->irq_assert_at <= s->clock && (s->p & 0x04u) == 0u) s->pend |= SUPERFRIENDO_PEND_IRQ;
}

uint32_t superfriendo_core_debug_arm_stall(superfriendo_core_sys *s, uint64_t ordinal, uint64_t len) {
  if (len > SUPERFRIENDO_STALL_MAX || (len != 0u &&
      (s->fault != SUPERFRIENDO_FAULT_NONE || s->clock > SUPERFRIENDO_CLOCK_MAX - SUPERFRIENDO_ACCESS_MAX ||
       len > SUPERFRIENDO_CLOCK_MAX - SUPERFRIENDO_ACCESS_MAX - s->clock))) return SUPERFRIENDO_REQUEST_REFUSED;
  s->inj_ordinal = ordinal;
  s->inj_len = len;
  return SUPERFRIENDO_REQUEST_OK;
}

void superfriendo_core_sched_irq(superfriendo_core_sys *s, uint64_t at) {
  s->irq_assert_at = at;
}

void superfriendo_core_sched_nmi(superfriendo_core_sys *s, uint64_t at) {
  s->nmi_edge_at = at;
}

uint32_t superfriendo_core_sys_run(superfriendo_core_sys *s, uint64_t target) {
  uint64_t frame_before = s->snes_frame_id;
  if (target > SUPERFRIENDO_RUN_TARGET_MAX) return SUPERFRIENDO_RUN_REFUSED;
  if (s->fault != SUPERFRIENDO_FAULT_NONE) return SUPERFRIENDO_RUN_FAULT;
  if (s->snes_enabled != 0u) {
    s->snes_pending_frame = 0u;
    sched_settle_to(s, s->clock);
    if (s->fault != SUPERFRIENDO_FAULT_NONE) return SUPERFRIENDO_RUN_FAULT;
    if (s->snes_frame_id != frame_before) return SUPERFRIENDO_RUN_TARGET;
  }
  for (;;) {
    uint32_t status;
    if (s->snes_enabled != 0u && (s->snes_dma_active != 0u || s->snes_dma_pending_mask != 0u)) {
      uint32_t yielded = 0u;
      if (snes_dma_service(s, target, frame_before, &yielded) == 0u || s->fault != SUPERFRIENDO_FAULT_NONE)
        return SUPERFRIENDO_RUN_FAULT;
      if (s->snes_frame_id != frame_before || yielded != 0u) break;
      continue;
    }
    if (s->clock >= target) break;
    if (s->halt == SUPERFRIENDO_HALT_STP) {
      if (s->snes_enabled != 0u) {
        uint64_t frame_clock;
        if (snes_next_frame_clock(s, &frame_clock) == 0u || frame_clock < s->clock) {
          superfriendo_core_fault_set(s, SUPERFRIENDO_FAULT_TIME_RANGE, SUPERFRIENDO_FAULT_STAGE_SCHED);
          return SUPERFRIENDO_RUN_FAULT;
        }
        s->clock = frame_clock <= target ? frame_clock : target;
      } else {
        s->clock = target;
      }
      sched_settle_to(s, s->clock);
      if (s->fault != SUPERFRIENDO_FAULT_NONE) return SUPERFRIENDO_RUN_FAULT;
      break;
    }
    status = superfriendo_core_cpu_step(s);
    if (status == SUPERFRIENDO_STEP_FAULT) return SUPERFRIENDO_RUN_FAULT;
    if (s->snes_enabled != 0u && s->snes_frame_id != frame_before) break;
  }
  sched_settle_to(s, s->clock);
  if (s->fault != SUPERFRIENDO_FAULT_NONE) return SUPERFRIENDO_RUN_FAULT;
  return SUPERFRIENDO_RUN_TARGET;
}

uint32_t superfriendo_core_debug_set_sync_policy(superfriendo_core_sys *s, uint32_t policy) {
  if (policy > 1u || s->accesses != 0u) return 1u;
  s->sync_policy = policy;
  return 0u;
}

void superfriendo_core_debug_enable_probe(superfriendo_core_sys *s, uint32_t base24) {
  s->probe_enabled = 1u;
  s->probe_base = base24 & 0xFFFFFFu;
  s->probe_clock = 0u;
  s->probe_lfsr = 0xACE1u;
  s->probe_div = 1u;
}

static uint32_t sched_put32(uint8_t *dst, uint32_t at, uint32_t value) {
  dst[at] = (uint8_t)value;
  dst[at + 1u] = (uint8_t)(value >> 8);
  dst[at + 2u] = (uint8_t)(value >> 16);
  dst[at + 3u] = (uint8_t)(value >> 24);
  return at + 4u;
}

static uint32_t sched_put64(uint8_t *dst, uint32_t at, uint64_t value) {
  uint32_t i;
  for (i = 0u; i < 8u; i++) dst[at + i] = (uint8_t)(value >> (8u * i));
  return at + 8u;
}

uint32_t superfriendo_core_sys_write_state(const superfriendo_core_sys *s, uint8_t *dst, uint32_t cap) {
  uint32_t at = 0u;
  uint32_t i;
  uint32_t expected = s->snes_enabled != 0u ? SUPERFRIENDO_SNES_STATE_BYTES : SUPERFRIENDO_SYS_STATE_BYTES;
  if (cap < expected) return 0u;
  at = sched_put64(dst, at, s->clock);
  at = sched_put64(dst, at, s->accesses);
  at = sched_put64(dst, at, s->hold_until);
  at = sched_put64(dst, at, s->stall_total);
  at = sched_put64(dst, at, s->inj_ordinal);
  at = sched_put64(dst, at, s->inj_len);
  at = sched_put64(dst, at, s->phase0);
  at += superfriendo_core_cpu_write_state(s, dst + at, cap - at);
  at = sched_put32(dst, at, s->flat_mode);
  at = sched_put32(dst, at, s->flat_bytes);
  at = sched_put32(dst, at, s->memsel);
  at = sched_put32(dst, at, s->hold_owner);
  at = sched_put32(dst, at, s->latch_cpu);
  at = sched_put32(dst, at, s->latch_ppu1);
  at = sched_put32(dst, at, s->latch_ppu2);
  at = sched_put32(dst, at, s->latch_cpuint);
  at = sched_put32(dst, at, s->pad0);
  at = sched_put32(dst, at, s->pad1);
  at = sched_put32(dst, at, s->pad2);
  at = sched_put32(dst, at, s->pad3);
  at = sched_put32(dst, at, s->pad4);
  at = sched_put32(dst, at, s->pad5);
  at = sched_put32(dst, at, s->pad6);
  at = sched_put32(dst, at, s->pad7);
  at = sched_put64(dst, at, s->probe_clock);
  at = sched_put32(dst, at, s->probe_enabled);
  at = sched_put32(dst, at, s->probe_base);
  at = sched_put32(dst, at, s->probe_lfsr);
  at = sched_put32(dst, at, s->probe_div);
  for (i = 0u; i < SUPERFRIENDO_WRAM_BYTES; i++) dst[at + i] = s->wram[i];
  at += SUPERFRIENDO_WRAM_BYTES;
  if (s->snes_enabled != 0u) {
    uint32_t extension = snes_write_state(s, dst + at, cap - at);
    if (extension != SUPERFRIENDO_SNES_STATE_EXTENSION_BYTES) return 0u;
    at += extension;
  }
  return at;
}
