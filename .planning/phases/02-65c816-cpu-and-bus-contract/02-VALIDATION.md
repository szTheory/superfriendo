---
phase: "02"
slug: 65c816-cpu-and-bus-contract
# status lifecycle: draft (seeded by plan-phase) → validated (set by validate-phase §6)
status: draft
nyquist_compliant: false
wave_0_complete: false
created: "2026-11-10"
---

# Phase 02 — Validation Strategy

> Per-phase validation contract for feedback sampling during execution.
> Source: `02-RESEARCH.md` § Validation Architecture (copied below), reconciled with `02-CONTEXT.md` D-33.

---

## Validation Architecture

### Test Framework
| Property | Value |
|----------|-------|
| Framework | Project check runner `scripts/check.sh` (inventory rows, each with a negative control) + host C test executables `xkq-core-tests`, `xkq-cpu-vectors` built by `scripts/lib/coretests.sh` (CMake `XKQ_BUILD_TESTS=ON`, sanitized, never installed) |
| Config | `checks/inventory.tsv` (columns: id, lane, rung, command, timeout, control command, control token, failure caught) and append-only `checks/inventory.ids` |
| Quick run | `/bin/bash checks/<row-id>.sh` (the row owned by the task) plus `/bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` after any C change |
| Full suite | `scripts/check.sh` (required lane); `scripts/check.sh --lane scheduled` for the three scheduled rows; milestone evidence `scripts/check.sh --require-clean` on a clean tree |

### Phase Requirements -> Test Map
| Req | Behavior | Check id(s) (D-33) | Type | Command | Exists |
|-----|----------|--------------------|------|---------|--------|
| CPU-01 | opcode/mode tables self-consistent and reproducible | `cpu-optable`, `cpu-tables-repro` | static + control | `bash checks/cpu-optable.sh`, `bash checks/cpu-tables-repro.sh` | Wave 0 |
| CPU-01 | per-access cost accounting (6/8 clock-delta per vector; access shape equals recipes) | `core-tests` (`cpu.recipe-shape`, `bus.cost-*`), `cpu-vectors-sample` | unit + vectors | `bash checks/core-tests.sh` | Wave 0 |
| CPU-01 | semantics vs original oracles, hand-derived (RESET, NMI/IRQ/BRK/COP entry, WAI wake, STP, XCE/REP/SEP, MVN edge, decimal, DP/stack wrap) | `cpu-mini-vectors`, `core-tests` (`cpu.hand-*`) | unit | `bash checks/cpu-mini-vectors.sh` | Wave 0 |
| CPU-01/02 | pinned sample passes; ratchet: listed opcodes pass, unlisted fail `fault=1`, final = all 256 | `cpu-vectors-sample` (L1) | vectors | `bash checks/cpu-vectors-sample.sh` | Wave 0 (after G3) |
| CPU-02 | negative controls fire exactly once on the right field; no-op mutant surviving is reported | `cpu-vectors-controls`, `core-mutants` | control | `bash checks/cpu-vectors-controls.sh`, `bash checks/core-mutants.sh` | Wave 0 |
| CPU-01/02 | full set `ran=5080400`, pin intact | `cpu-vectors-full`, `ssts65816-upstream-pin` (scheduled, L1) | scheduled | `scripts/check.sh --lane scheduled` | Wave 0 |
| CPU-03 | hold cases A/B/C, injector between two accesses of one instruction, hold changes no latch/value | `core-tests` (`bus.hold-A/B/C`, `sched.inject`), `core-mutants` (`ignore-hold`, `hold-changes-latch`) | unit + mutant | `bash checks/core-tests.sh` | Wave 0 |
| COR-04 | golden streams, region coupling, sweep, no stored seed, no entropy/clock/rdrand | `power-on-golden`, `seed-sweep`, `core-purity-mutations` (`seed-stored`, `entropy-call`, `clock-call`, `rdrand`, `date-time-macro`), `core-tests` (`power.poison-fill`), scheduled `seed-sweep-wide` | golden + control | `bash checks/power-on-golden.sh`, `bash checks/seed-sweep.sh` | Wave 0 |
| COR-04 | run record carries seed/policy; override rejected in required record | `identity-validate` (extended) | record | `bash checks/identity-validate.sh` | exists, extend |
| COR-06 | pack invariant on every read, unmapped read, latch owners, driven mask fail-closed, speed oracle | `core-tests` (`bus.pack`, `bus.unmapped`, `bus.latch-owners`, `bus.speed-oracle`, `bus.debug-hooks-off`), `core-mutants` | unit + mutant | `bash checks/core-tests.sh` | Wave 0 |
| COR-07 | ADR 0003 sections present; P1-P3 x LAZY/EAGER_ACCESS x chunks {whole,1,7,1364} equal; time guard 2^62; skip-pre-write-sync mutant diverges | `scheduler-adr`, `core-tests` (`sched.equiv-*`, `sched.time-guard`), `core-mutants` | doc + unit | `bash checks/scheduler-adr.sh` | Wave 0 |
| FIX-03 | ledger rows + bound decision file; tp-approved/missing/declined/sha-mismatch | `check-ledger`, `check-rights`, `rights-detectors` (extended), `ssts65816-upstream-pin` | static | `bash checks/rights-detectors.sh` | exists, extend |

### Sampling Rate
- **Per task commit:** the owning row's quick command, `core-purity`, `wasm-core-object`, and (when `checks/`, `scripts/` change) `bash32-compat`, `inventory-lint`.
- **Per wave merge:** `scripts/check.sh`, duration recorded (target at most 150 s idle, 240 s loaded).
- **Phase gate:** `scripts/check.sh --require-clean` green; one scheduled full-set run (`ran=5080400`, pin, duration) recorded in `02-VERIFICATION.md`; `/gsd-verify-work`.

### Wave 0 Gaps
- [ ] `tests/core/` scaffold, `scripts/lib/coretests.sh` (idempotent, stamp = tree hash), `XKQ_BUILD_TESTS` option.
- [ ] **A required-case inventory for `core-tests`**, for example `checks/core-tests.expected` compared exactly with the binary's printed case ids (fail on missing/renamed/skipped), mirroring `checks/tests.expected` for the consumer. D-17/D-33 name case ids but no expected-list file; add it so "tests silently stop running" is covered (project rule).
- [ ] ADR 0002 has no parsing row (only 0003 has `scheduler-adr`); either extend that row to both ADRs or accept that 0002 is review-only and say so in `docs/checks.md`.
- [ ] `checks/mutants.tsv` with the `none` mutant; `checks/cpu-implemented.txt`; `fixtures/cpu/mini-vectors.jsonl`; golden/sweep fixtures with ledger rows; inventory.ids appends; control scripts per row.
- [ ] Hand-derived DP-wrap edge cases (fact 6) and E-mode RMW cases in the mini set so they exist before the sample arrives.


---

## Per-Task Verification Map

Populated by the planner from the final PLAN.md task list. Every check row also runs inside `scripts/check.sh` (required lane) unless its lane says otherwise; each row's control is part of the same inventory row.

| Task ID | Plan | Wave | Requirement | Test Type | Automated Command | Control / failure signal | File Exists | Status |
|---------|------|------|-------------|-----------|-------------------|--------------------------|-------------|--------|
| (planner fills) | | | | | | | | ⬜ pending |

---

## Manual-Only Verifications

| Item | Why manual | Evidence |
|------|------------|----------|
| G3 approval | owner decision (recorded, verbatim reply in `docs/decisions/G3-ssts65816.md`) | decision file |
| Scheduled full-set vector run | needs network and about 3.5 GB disk; recorded in `02-VERIFICATION.md` | `ran=5080400` |

---

## Sign-Off

- [ ] All tasks have an automated command or a documented manual-only reason
- [ ] Wave 0 gaps closed
- [ ] `nyquist_compliant: true` set by validate-phase
