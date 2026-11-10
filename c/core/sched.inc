/*
 * sched.inc - instruction-atomic runner and timing seams (plan 02-05; D-11, D-13..D-17).
 * Included before bus.inc so the access boundary can call sched_before_access().
 */

static void sched_settle_to(xkq_core_sys *s, uint64_t t) {
  (void)s;
  (void)t;
}

static void sched_before_access(xkq_core_sys *s) {
  if (s->inj_len != 0u && s->accesses == s->inj_ordinal) {
    uint64_t until = s->clock + s->inj_len;
    xkq_core_bus_hold(s, XKQ_HOLD_EXT0, until);
    s->inj_len = 0u;
  }
}

static uint32_t sched_poll_interrupts(xkq_core_sys *s) {
  if (s->nmi_edge_at != ~(uint64_t)0u && s->nmi_edge_at <= s->poll_clock) {
    s->pend |= XKQ_PEND_NMI;
    s->fault = XKQ_FAULT_UNIMPLEMENTED;
    return 1u;
  }
  if (s->irq_assert_at != ~(uint64_t)0u && s->irq_assert_at <= s->poll_clock && (s->p & 0x04u) == 0u) {
    s->pend |= XKQ_PEND_IRQ;
    s->fault = XKQ_FAULT_UNIMPLEMENTED;
    return 1u;
  }
  return 0u;
}

static uint32_t sched_wai_wake(const xkq_core_sys *s) {
  return s->nmi_edge_at <= s->clock || s->irq_assert_at <= s->clock;
}

void xkq_core_debug_arm_stall(xkq_core_sys *s, uint64_t ordinal, uint64_t len) {
  s->inj_ordinal = ordinal;
  s->inj_len = len;
}

void xkq_core_sched_irq(xkq_core_sys *s, uint64_t at) {
  s->irq_assert_at = at;
}

void xkq_core_sched_nmi(xkq_core_sys *s, uint64_t at) {
  s->nmi_edge_at = at;
}

uint32_t xkq_core_sys_run(xkq_core_sys *s, uint64_t target) {
  while (s->clock < target) {
    uint32_t status;
    if (s->halt == XKQ_HALT_STP) {
      s->clock = target;
      break;
    }
    status = xkq_core_cpu_step(s);
    if (status == XKQ_STEP_FAULT) return XKQ_RUN_FAULT;
  }
  sched_settle_to(s, s->clock);
  return XKQ_RUN_TARGET;
}
