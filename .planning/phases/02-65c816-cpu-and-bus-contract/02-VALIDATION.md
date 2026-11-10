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
| CPU-01 | semantics vs original oracles, hand-derived (RESET, NMI/IRQ/BRK/COP entry, WAI wake, STP, XCE/REP/SEP, MVN edge, decimal, DP/stack wrap) | `cpu-mini-vectors`, `core-tests` (`cpu.hand-*`) | unit | `bash checks/cpu-vectors.sh --set mini` | Wave 0 |
| CPU-01/02 | pinned sample passes; ratchet: listed opcodes pass, unlisted fail `fault=1`, final = all 256 | `cpu-vectors-sample` (L1) | vectors | `bash checks/cpu-vectors.sh --set sample` | Wave 0 (after G3) |
| CPU-02 | negative controls fire exactly once on the right field; no-op mutant surviving is reported | `cpu-vectors-controls`, `core-mutants` | control | `bash checks/cpu-vectors-controls.sh`, `bash checks/core-mutants.sh` | Wave 0 |
| CPU-01/02 | full set `ran=5080400`, pin intact | `cpu-vectors-full`, `ssts65816-upstream-pin` (scheduled, L1) | scheduled | `bash checks/cpu-vectors.sh --set full` (first local run and capped CPU fix loop in 02-16; exactly one aggregate `^ran=` line per log, per-file lines prefixed `file=`); `scripts/check.sh --lane scheduled` (recorded run in 02-11) | Wave 0 |
| CPU-03 | hold cases A/B/C, injector between two accesses of one instruction, hold changes no latch/value | `core-tests` (`bus.hold-A/B/C`, `sched.inject`), `core-mutants` (`ignore-hold`, `hold-changes-latch`) | unit + mutant | `bash checks/core-tests.sh` | Wave 0 |
| COR-04 | golden streams, region coupling, sweep, no stored seed, no entropy/clock/rdrand | `power-on-golden`, `seed-sweep`, `core-purity-mutations` (`seed-stored`, `entropy-call`, `clock-call`, `rdrand`, `date-time-macro`), `core-tests` (`power.poison-fill`), scheduled `seed-sweep-wide` | golden + control | `bash checks/power-on-golden.sh`, `bash checks/seed-sweep.sh` | Wave 0 |
| COR-04 | run record carries seed/policy (and `sync_policy`, `cpu_vectors.full`); override rejected in required record | `identity-validate` (extended) | record | `bash checks/identity-validate.sh` | exists, extend |
| COR-06 | pack invariant on every read (checking helper `rd()`, `coretest.unchecked-read`, `bus.checked-read-fires`), unmapped read, latch owners, driven mask fail-closed, speed oracle | `core-tests` (`bus.pack-invariant`, `bus.unmapped-read`, `bus.unmapped-table`, `bus.latch-owners`, `bus.speed-oracle`, `debug.hooks-off`), `core-mutants` | unit + mutant | `bash checks/core-tests.sh` | Wave 0 |
| COR-07 | ADR 0003 sections present (incl. `EFFECT_OFFSET`); P1-P3 x LAZY/EAGER_ACCESS x chunks {whole,1,7,1364} equal; sync policy printed in run lines; time guard 2^62; skip-pre-write-sync mutant diverges | `scheduler-adr`, `core-tests` (`sched.equiv-*`, `sched.time-guard`), `core-mutants` | doc + unit | `bash checks/scheduler-adr.sh` | Wave 0 |
| FIX-03 | ledger rows + bound decision file; tp-approved/missing/declined/sha-mismatch | `check-ledger`, `check-rights`, `rights-detectors` (extended), `ssts65816-upstream-pin` | static | `bash checks/rights-detectors.sh` | exists, extend |

### Sampling Rate
- **Per task commit:** the owning row's quick command, `core-purity`, `wasm-core-object`, and (when `checks/`, `scripts/` change) `bash32-compat`, `inventory-lint`.
- **Per wave merge:** `scripts/lane-budget.sh --plan <id>` (runs `scripts/check.sh --lane required` timed and enforces the plan's ceiling in `checks/lane-budget.tsv`, ending at 150 s idle, 240 s loaded); duration recorded in `docs/checks.md`.
- **Phase gate:** one scheduled full-set run (`ran=5080400`, pin, duration, `CHECK RESULT:` line) copied by command from its logs into `02-SCHEDULED-EVIDENCE.md` and committed; then `scripts/check.sh --require-clean` green as the last step; `/gsd-verify-work` (which writes `02-VERIFICATION.md`).

### Wave 0 Gaps
- [ ] `tests/core/` scaffold, `scripts/lib/coretests.sh` (idempotent, stamp = tree hash), `XKQ_BUILD_TESTS` option. (planned: 02-01 Task 1)
- [ ] **A required-case inventory for `core-tests`**, for example `checks/core-tests.expected` compared exactly with the binary's printed case ids (fail on missing/renamed/skipped), mirroring `checks/tests.expected` for the consumer. D-17/D-33 name case ids but no expected-list file; add it so "tests silently stop running" is covered (project rule). (planned: 02-01 Task 1, `checks/core-tests.expected`, control `coretest.inventory`)
- [ ] ADR 0002 has no parsing row (only 0003 has `scheduler-adr`); either extend that row to both ADRs or accept that 0002 is review-only and say so in `docs/checks.md`. (chosen: extend; 02-05 Task 3 parses both ADRs, with a plant per ADR in the control; ADR 0002 itself is written by 02-15 Task 2)
- [ ] `checks/mutants.tsv` with the `none` mutant; `checks/cpu-implemented.txt`; `fixtures/cpu/mini-vectors.jsonl`; golden/sweep fixtures with ledger rows; inventory.ids appends; control scripts per row. (planned: 02-15 T1, 02-04 T1-T2, 02-02 T1, 02-13 T1, 02-11 T2)
- [ ] Hand-derived DP-wrap edge cases (fact 6) and E-mode RMW cases in the mini set so they exist before the sample arrives. (planned: 02-04 Task 2, vectors 9011-9018)


---

## Per-Task Verification Map

Populated by the planner from the final PLAN.md task list. Every check row also runs inside `scripts/check.sh` (required lane) unless its lane says otherwise; each row's control is part of the same inventory row.

Execution order is by wave (one plan per wave): 02-01 (1), 02-15 (2), 02-02 (3), 02-14 (4), 02-03 (5), 02-04 (6), 02-06 (7), 02-12 (8), 02-13 (9), 02-07 (10), 02-05 (11), 02-08 (12), 02-09 (13), 02-10 (14), 02-16 (15), 02-11 (16). Plan numbers keep the 02-CONTEXT.md references (02-06 = G3 intake, 02-11 = close). Splits made to keep plans under the review-size cap: 02-15 (`core-mutants` row and ADR 0002) out of 02-01; 02-14 (run record, identity keys and validation, purity plants) out of 02-02; 02-12 (reset sequence and flag/REP/SEP/XCE opcodes) out of 02-04, with 02-13 (controls row, CPU mutants, recipe-shape oracle) split in turn out of 02-12; 02-05 runs after 02-07 because its probe program needs CPU loads and stores; 02-16 (first local full-set run and CPU fixes, fix authority limited to `cpu_special.inc`, `cpu_exec.inc`, `cpu_modes.inc` and proven table corrections, stop-and-report for `bus.inc`, `sys.h`, `sys.c`, `power_on.inc`, `sched.inc`) out of 02-10 in plan-check iteration 2, so 02-11 depends on 02-16 and stays the recording step. 02-06 was reviewed for a split and accepted unsplit. 02-13 depends explicitly on 02-06 because its sample variants and sample mutant suite read the vendored sample. Every plan's last task runs `scripts/lane-budget.sh --plan <id>`, which runs the required lane timed and compares it with the plan's ceiling in `checks/lane-budget.tsv` (ending at 150 s idle / 240 s loaded); a single `over` verdict is re-measured once at idle; one that survives is fixed without removing a control or the plan stops and reports. The gate itself is proven by 02-01 Task 3 self-tests: `--ceiling-s 1` exits 1 with `verdict=over`, an unparsed `real` or load average exits 2 with `BUDGET-ERROR:`. The duration is logged in `docs/checks.md`.

| Task ID | Plan | Wave | Requirement | Test Type | Automated Command | Control / failure signal | File Exists | Status |
|---------|------|------|-------------|-----------|-------------------|--------------------------|-------------|--------|
| 02-01-T1 | 02-01 | 1 | COR-06 | tracer (unit) | `bash checks/core-tests.sh` (+ core-purity, wasm-core-object, facade-imports) | `--control` -> `coretest.inventory`; plants -> `coretest.core-recompiled`, `coretest.unchecked-read` | Wave 0 (new) | ⬜ pending |
| 02-01-T2 | 02-01 | 1 | COR-06, CPU-03 | unit (hand-derived) | `bash checks/core-tests.sh` (21 bus/sys cases incl. `bus.checked-read-fires`, tests/bus/unmapped.expect; every read through `rd()`) | `FAIL-REASON: coretest.bus.*`, `pack-invariant` | Wave 0 (new) | ⬜ pending |
| 02-01-T3 | 02-01 | 1 | COR-06 | purity + budget | `bash checks/core-purity-mutations.sh`; `bash scripts/lane-budget.sh --plan 02-01` (27/27); self-tests `--from-log ... --ceiling-s 1` (exit 1) and `--from-log` / `--uptime-from` with unparsed values (exit 2) | plants fn-table, cross-file-call detected; `verdict=over`; `BUDGET-ERROR: real unparsed`, `BUDGET-ERROR: load1 unparsed` | Wave 0 (new) | ⬜ pending |
| 02-15-T1 | 02-15 | 2 | COR-06, CPU-03 | tracer (mutant) | `bash checks/core-mutants.sh` | `--control` -> `mutants.survived`; `mutants.mismatch`, `mutants.not-applied` | Wave 0 (new) | ⬜ pending |
| 02-15-T2 | 02-15 | 2 | COR-06 | doc + budget | `bash checks/claim-lint.sh`; `bash scripts/lane-budget.sh --plan 02-15` (28/28) | claim-lint finding; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-02-T1 | 02-02 | 3 | COR-04 | tracer (golden) | `bash checks/power-on-golden.sh` | `--control` -> `poweron.stream-changed` | Wave 0 (new) | ⬜ pending |
| 02-02-T2 | 02-02 | 3 | COR-04 | unit + mutant + budget | `bash checks/core-tests.sh` (power.*); `bash checks/core-mutants.sh`; `bash scripts/lane-budget.sh --plan 02-02` (29/29) | `poweron-skip-wram-byte` detected; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-14-T1 | 02-14 | 4 | COR-04 | tracer (record) | `bash checks/identity-validate.sh --control`; `bash checks/identity-determinism.sh`; required lane (run-identity.txt `core.seed=`) | `identity.override-in-record`, `identity.seed-source` plants; `identity.plant-undetected` | exists, extend | ⬜ pending |
| 02-14-T2 | 02-14 | 4 | COR-04 | purity + budget | `bash checks/core-purity-mutations.sh`; `bash scripts/lane-budget.sh --plan 02-14` (29/29) | 5 purity plants detected; `verdict=over` | exists, extend | ⬜ pending |
| 02-03-T1 | 02-03 | 5 | CPU-01 | tracer (repro) | `bash checks/cpu-tables-repro.sh`; `bash checks/core-tests.sh` (cpu.opinfo-matches-tsv) | `--control` -> `cpu-tables.nonrepro` | Wave 0 (new) | ⬜ pending |
| 02-03-T2 | 02-03 | 5 | CPU-01 | static | `bash checks/cpu-optable.sh` | `--control` -> `optable.inconsistent` (4 plants) | Wave 0 (new) | ⬜ pending |
| 02-03-T3 | 02-03 | 5 | CPU-01 | doc + budget | `bash checks/claim-lint.sh`; `bash scripts/lane-budget.sh --plan 02-03` (31/31) | claim-lint finding; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-04-T1 | 02-04 | 6 | CPU-01, CPU-02 | tracer (vectors) | `bash checks/cpu-vectors.sh --set mini` (boundary appends `pins_emx` to the trace pin byte in `bus.inc`) | `--control` -> `cpu.vector-mismatch` | Wave 0 (new) | ⬜ pending |
| 02-04-T2 | 02-04 | 6 | CPU-01 | vectors (original) | `bash checks/cpu-vectors.sh --set mini` (`ran=24 pass=4 ratchet=20`) | `cpu.ratchet`, `cpu.vector-count` | Wave 0 (new) | ⬜ pending |
| 02-04-T3 | 02-04 | 6 | CPU-01 | unit + budget | `bash checks/core-tests.sh` (cpu.*, extended `bus.trace-record` pin byte incl. E/M/X bits); `bash checks/core-mutants.sh` (sets re-derived by hand); `bash scripts/lane-budget.sh --plan 02-04` (32/32) | `FAIL-REASON: coretest.cpu.*`, `coretest.bus.trace-record`; `mutants.mismatch`; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-06-T1 | 02-06 | 7 | FIX-03 | precondition (hard stop) | `bash scripts/g3-precondition.sh` (G3 lines + D-23 reply) | `PRECONDITION FAILED:` -> plan halts | Wave 0 (new) | ⬜ pending |
| 02-06-T2 | 02-06 | 7 | FIX-03, CPU-01, CPU-02 | tracer (L1 vectors) | `bash checks/cpu-vectors.sh --set sample`; `bash checks/check-ledger.sh`; `scripts/ssts65816-fetch.sh --check-archive` on planted tarballs | `--control` -> `cpu.vector-mismatch`; unbound row -> `ledger.third-party-unapproved`; `FETCH REFUSED: non-regular` | Wave 0 (new) | ⬜ pending |
| 02-06-T3 | 02-06 | 7 | FIX-03, CPU-01 | detectors + scheduled + budget | `bash checks/rights-detectors.sh`; `bash checks/ssts65816-upstream-pin.sh`; `bash checks/identity-validate.sh --control`; `bash scripts/lane-budget.sh --plan 02-06` (33/33) | tp-decision-* negatives; `--control` -> `ssts.pin-drift`; full `--control` -> `cpu.vector-mismatch`; `identity.vectors-full` plant | exists, extend | ⬜ pending |
| 02-12-T1 | 02-12 | 8 | CPU-01 | tracer (vectors) | `bash checks/cpu-vectors.sh --set sample` (`pass=144 ratchet=2916`); core-tests reset cases, amended `debug.hooks-off` | `cpu.vector-mismatch`, `coretest.cpu.hand-*` | Wave 0 (new) | ⬜ pending |
| 02-12-T2 | 02-12 | 8 | CPU-01 | mutant upkeep + budget | `bash checks/core-mutants.sh`; `bash scripts/lane-budget.sh --plan 02-12` (33/33) | `mutants.mismatch`; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-13-T1 | 02-13 | 9 | CPU-02 | tracer (control) | `bash checks/cpu-vectors-controls.sh` | `--control` -> `cpuctl.no-failure`; `cpuctl.variant` | Wave 0 (new) | ⬜ pending |
| 02-13-T2 | 02-13 | 9 | CPU-02, CPU-01 | mutant + oracle + budget | `bash checks/core-mutants.sh` (mini, sample suites); core-tests cpu.recipe-shape; `bash scripts/lane-budget.sh --plan 02-13` (34/34) | `mutants.survived`, `mutants.mismatch`; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-07-T1 | 02-07 | 10 | CPU-01 | tracer (vectors) | `bash checks/cpu-vectors.sh --set sample` (`pass=948 ratchet=2112`) | `cpu.vector-mismatch`, `cpu.ratchet` | Wave 0 (new) | ⬜ pending |
| 02-07-T2 | 02-07 | 10 | CPU-01 | unit (hand-derived) | `bash checks/core-tests.sh` (cpu.hand-dp-*, bus.cpu-open-bus-lda) | `FAIL-REASON: coretest.*` | Wave 0 (new) | ⬜ pending |
| 02-07-T3 | 02-07 | 10 | CPU-01 | mutant + upkeep + budget | `bash checks/core-mutants.sh` (cpu-abs-operand-order; all core= sets re-derived); `bash scripts/lane-budget.sh --plan 02-07` (34/34) | `mutants.survived`, `mutants.mismatch`; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-05-T1 | 02-05 | 11 | CPU-03, COR-07 | tracer (stall) | `bash checks/core-tests.sh` (sched.stall-a/b/c, inject, wai, stp) | `FAIL-REASON: coretest.sched.*` (42/142/92/42/52 clocks) | Wave 0 (new) | ⬜ pending |
| 02-05-T2 | 02-05 | 11 | COR-07 | unit + mutant | `bash checks/core-tests.sh` (sched.equiv-p1..p3 with `RUN ... sync_policy=` lines, time-guard; `record` prints `sync_policy=`); `bash checks/core-mutants.sh` | `sched-skip-pre-write-sync` detected | Wave 0 (new) | ⬜ pending |
| 02-05-T3 | 02-05 | 11 | COR-07 | doc structure + budget | `bash checks/scheduler-adr.sh` (ADR 0002 + 0003, `EFFECT_OFFSET`); `bash scripts/lane-budget.sh --plan 02-05` (35/35) | `--control` -> `adr.section-missing` (4 plants); `adr.case-unknown`, `adr.effect-offset` | Wave 0 (new) | ⬜ pending |
| 02-08-T1 | 02-08 | 12 | CPU-01 | tracer (vectors) | `bash checks/cpu-vectors.sh --set sample` | `cpu.vector-mismatch`, `cpu.ratchet` | Wave 0 (new) | ⬜ pending |
| 02-08-T2 | 02-08 | 12 | CPU-01 | vectors + unit | `bash checks/cpu-vectors.sh --set sample` (`pass=2568 ratchet=492`); core-tests decimal/RMW cases | `coretest.cpu.hand-*` | Wave 0 (new) | ⬜ pending |
| 02-08-T3 | 02-08 | 12 | CPU-01 | mutant upkeep + budget | `bash checks/core-mutants.sh`; `bash scripts/lane-budget.sh --plan 02-08` (35/35) | `mutants.mismatch`; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-09-T1 | 02-09 | 13 | CPU-01 | tracer (vectors) | `bash checks/cpu-vectors.sh --set sample` (`pass=3012 ratchet=48`) | `cpu.vector-mismatch` | Wave 0 (new) | ⬜ pending |
| 02-09-T2 | 02-09 | 13 | CPU-01 | unit (hand-derived) | `bash checks/core-tests.sh` (stack, branch, pointer-bank cases) | `coretest.cpu.hand-*` | Wave 0 (new) | ⬜ pending |
| 02-09-T3 | 02-09 | 13 | CPU-01 | mutant upkeep + budget | `bash checks/core-mutants.sh`; `bash scripts/lane-budget.sh --plan 02-09` (35/35) | `mutants.mismatch`; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-10-T1 | 02-10 | 14 | CPU-01 | tracer (vectors) | `bash checks/cpu-vectors.sh --set sample` (`pass=3060 ratchet=0`); `bash checks/core-tests.sh` (`cpu.fault-sticky` replaces `cpu.unimplemented-fault`) | `cpu.ratchet incomplete` on a shrunk ratchet copy; `coretest.inventory` | Wave 0 (new) | ⬜ pending |
| 02-10-T2 | 02-10 | 14 | CPU-01, COR-07 | unit (hand-derived) | `bash checks/core-tests.sh` (interrupt entry, wake, MVN, recipe-shape all 256); `bash checks/scheduler-adr.sh` | `coretest.cpu.hand-*`, `adr.case-unknown` | Wave 0 (new) | ⬜ pending |
| 02-10-T3 | 02-10 | 14 | CPU-01, CPU-02 | control + mutant upkeep + budget | `bash checks/cpu-vectors-controls.sh`; `bash checks/core-mutants.sh`; `bash scripts/lane-budget.sh --plan 02-10` (35/35) | `cpuctl.variant`, `mutants.mismatch`; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-16-T1 | 02-16 | 15 | CPU-01 | tracer (full set, local) | `bash checks/cpu-vectors.sh --set full` into `build/full-set/run-1.log` (exactly one `^ran=` line, `ran=5080400`); `full-1` row in docs/checks.md | exit 2 naming the fetch command if the cache is absent; `ssts.count`; zero or several `^ran=` lines | Wave 0 (new) | ⬜ pending |
| 02-16-T2 | 02-16 | 15 | CPU-01, CPU-02 | capped CPU fix loop | per round: sample, mini, `core-tests`, `core-mutants`, `power-on-golden`, `core-purity`, `wasm-core-object`, full set; final `build/full-set/final.log` `ran=5080400 ... fail=0`, `exit=0`; `git diff --quiet <base> HEAD` over `bus.inc sys.h sys.c power_on.inc sched.inc` | `cpu.vector-mismatch`, `coretest.cpu.hand-regress-*`, `mutants.mismatch`; contract file changed; cap (4 runs, 12 fixes) reached -> stop report | Wave 0 (new) | ⬜ pending |
| 02-16-T3 | 02-16 | 15 | CPU-01, CPU-02 | control + mutant upkeep + budget | `bash checks/cpu-vectors-controls.sh`; `bash checks/core-mutants.sh`; `bash scripts/lane-budget.sh --plan 02-16` (35/35) | `cpuctl.variant`, `mutants.mismatch`; `verdict=over` | Wave 0 (new) | ⬜ pending |
| 02-11-T1 | 02-11 | 16 | CPU-02 | tracer (claim) | `bash scripts/item-b-precondition.sh`; required lane (claim-check with sweep cases); `bash checks/check-names.sh` | `PRECONDITION FAILED:`; `claim.profile-unconfirmed` sweep cases; claim-check `--control` -> `claim.evidence-not-passed` | exists, extend | ⬜ pending |
| 02-11-T2 | 02-11 | 16 | COR-04, COR-07 | sweep + claims | `bash checks/seed-sweep.sh` (`SWEEP ... sync_policy=lazy`); `XKQ_SWEEP_N=64 bash checks/seed-sweep.sh --wide`; required lane (36/36); `DEV2-03 ack=autonomous-default` line for the RUNGS.md L0 row | `--control` -> `sweep.seed-dependent`; `sweep.collision` | Wave 0 (new) | ⬜ pending |
| 02-11-T3 | 02-11 | 16 | CPU-01, CPU-02 | scheduled evidence + budget + clean gate | `scripts/check.sh --lane scheduled --out build/check-scheduled` (log-copied into `02-SCHEDULED-EVIDENCE.md`, committed; exactly one `^ran=` line); untracked GSD state such as `.planning/state.json` committed and other unrelated paths moved out before the clean gate (tree-hash counts every untracked path); `bash scripts/lane-budget.sh --plan 02-11 --mode idle`, then `--mode loaded`; then `scripts/check.sh --require-clean` last | `ran=5080400` absent; result line not byte-identical to the log; `verdict=over`; `REQUIRE-CLEAN: worktree dirty` | exists | ⬜ pending |

---

## Manual-Only Verifications

| Item | Why manual | Evidence |
|------|------------|----------|
| G3 approval | owner decision (recorded, verbatim reply in `docs/decisions/G3-ssts65816.md`) | decision file |
| Scheduled full-set vector run | needs network and about 3.5 GB disk; run by 02-11 Task 3 (first local run and CPU fixes in 02-16), evidence copied from logs into `02-SCHEDULED-EVIDENCE.md` | `ran=5080400`, `CHECK RESULT: PASS` |

---

## Sign-Off

- [ ] All tasks have an automated command or a documented manual-only reason
- [ ] Wave 0 gaps closed
- [ ] `nyquist_compliant: true` set by validate-phase
