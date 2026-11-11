# Deferred Items — Phase 03 Plan 03-01

- **Observed during:** execution closeout.
  **Finding:** `gsd_run query find-phase 03` warns that `03-PLAN-REVIEW.md` and
  `03-PLANNING-CHECKS.md` are plan-shaped names outside the canonical executable
  plan naming pattern.
  **Scope:** These are existing review/check artifacts, not executable plans; the
  command still found all 15 canonical plans and the one completed summary.
  **Disposition:** Deferred as planning-artifact naming noise; no rename is needed
  to execute the current roadmap.
- **Observed during:** executor initialization.
  **Finding:** GSD emitted pre-existing warnings that the Codex model mappings
  changed since agent installation and that the project `preferences` config key
  is unknown to the installed tools.
  **Scope:** This plan dispatched no agents and did not change runtime or GSD
  configuration; all required local checks ran successfully.
  **Disposition:** Defer configuration reconciliation to a separate maintenance
  task.
- **Observed during:** broken-windows ledger update.
  **Finding:** The pre-existing open Phase 02 ledger row still says
  `c/core/sched.inc:48` is an unimplemented IRQ/NMI hook pending plan 02-10,
  although Phase 02 is complete.
  **Scope:** This predates Plan 03-01 and is unrelated to the facade import guard.
  **Disposition:** Left unchanged; the owning Phase 02 verifier should confirm
  whether the historical stub entry can be marked fixed.
