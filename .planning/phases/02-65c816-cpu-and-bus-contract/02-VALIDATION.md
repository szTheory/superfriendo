---
phase: "02"
slug: 65c816-cpu-and-bus-contract
status: validated
nyquist_compliant: true
wave_0_complete: true
created: "2026-11-10"
updated: "2026-11-11"
---

# Phase 02 — Validation Strategy and Results

This map reconciles the Phase 02 plan requirements with the implemented tests and the archived final runs. It is a coverage audit, not a claim of hardware accuracy or a phase-completion record.

## Validation architecture

| Property | Current contract |
|----------|------------------|
| Test runner | `scripts/check.sh` reads `checks/inventory.tsv`; each required row has a negative control. Host tests are `xkq-core-tests` and `xkq-cpu-vectors`, built through `scripts/lib/coretests.sh`. |
| Case inventory | `checks/core-tests.expected` exactly lists the 110 core cases. `checks/core-tests.sh` compares it with executed case IDs and rejects skipped/not-run/disabled output. |
| Required gate | `CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash scripts/check.sh --lane required --require-clean` |
| Scheduled gate | `/bin/bash scripts/check.sh --lane scheduled` |
| Focused row commands | `/bin/bash checks/<row-id>.sh`; the exact command for each row is in `checks/inventory.tsv`. |
| Retained evidence | `build/check/20261111T005608Z-80249/` and `build/check-scheduled-final-refresh/20261110T233603Z-44472/`, plus `build/full-set/` and the Phase 02 summaries. |

No checks or builds were launched for this audit. Conclusions below come from the recorded run artifacts and inspection of the actual test registrations, implementation seams, inventory, and check scripts.

## Final evidence

- Runtime source containing all four review fixes is committed at `c60caf9`; runtime code did not change after that commit. The final required clean-tree run began at `e30ed59`. Current closeout commit `287e1c3` changes planning files only.
- Final required gate `20261111T005608Z-80249` passed **36/36 required rows and 36/36 controls** at a clean tree. `results.tsv` records every required row as `PASS`; individual logs include the expected failing control signals. The lane ran at CMake parallel level 4.
- The original idle limit was met: run `20261111T004905Z-49187` passed 36/36 rows and controls in **127.01 s**, automatically classified `mode=idle`, `load1=8.37`, `ncpu=18`, against the unchanged **150 s** ceiling. The loaded measurement also passed at **188.93/240 s**. No idle deferral was needed or applied.
- Scheduled milestone run `20261110T233603Z-44472` passed four rows and three controls in **664.90 s**. The pinned full set reported `ran=5080400 pass=5080400 fail=0 ratchet=0 waived=0 skipped=0`; the wide seed sweep reported **4,097 runs** (4,096 generated seeds plus the canonical baseline). This scheduled run is milestone evidence and is not cited as claim evidence.
- Local full-set plan evidence is recorded in `build/full-set/` and `docs/checks.md`: run 1 found 37 mismatches in `ab.e.json`; the hand-derived `cpu.hand-regress-ab-plb-page` regression and CPU-only fix followed; run 2/final passed all 5,080,400 vectors with zero failures and no waivers. This was the bounded 02-16 fix sequence, not a continuing failure.

## Requirements coverage

| Requirement | Observable behavior and actual evidence | Result |
|-------------|------------------------------------------|--------|
| CPU-01 | `cpu-optable`, `cpu-tables-repro`, `cpu-mini-vectors`, `cpu-vectors-sample`, and `core-tests`. The CPU vector comparator checks each bus cycle and requires flat-mode clock delta `6 × null-value cycles + 8 × valued cycles`; the 24 hand-derived mini vectors pass, the pinned 3,060-test sample passes with all 256 opcodes implemented, and the scheduled full set passes 5,080,400 vectors. `core-tests` includes `cpu.recipe-shape` and the hand-derived edge cases. | Covered |
| CPU-02 | `cpu-vectors-controls` detects **11 live-file variants and 9 malformed-input cases**; `core-mutants` detects the 14 declared behavioral mutants while its `none` control correctly survives. `claims/cpu-65816-001.claim` and `claim-check` retain the flat 16 MB instruction-semantics scope and state that SNES timing/open-bus behavior is not established. | Covered |
| CPU-03 | `core-tests` covers `bus.hold-basic`, `bus.hold-monotone`, `bus.hold-no-latch-effect`, `bus.stall-width`, `sched.stall-baseline`, `sched.stall-a/b/c`, `sched.inject-mid-instruction`, `sched.hold-during-wai`, and refusal boundaries. `core-mutants` detects `bus-ignore-hold` and `bus-hold-changes-latch`. No coprocessor is implemented. | Covered |
| COR-04 | `power-on-golden` compares all golden rows; `core-tests` covers `power.ref-crosscheck`, seed repeatability/difference, region coupling and poison fill. `seed-sweep` checks 16 seeds plus four canonical fill overrides (20 runs) and its planted uninitialized-read control fails. `core-purity-mutations` detects entropy, clock, `rdrand`, date/time macro, and stored-seed plants. Scheduled `seed-sweep-wide` covers 4,096 generated seeds plus canonical. | Covered |
| COR-06 | Every test-side bus read goes through `rd()`, which checks the packed read invariant. `bus.pack-invariant` exercises 4,096 deterministic reads; actual registered cases also cover `bus.checked-read-fires`, `bus.unmapped-read`, `bus.unmapped-table`, `bus.latch-owners`, `bus.merge`, `bus.speed-oracle`, `bus.memsel`, `bus.peek-no-effect`, trace, flat-mode and hold behavior. `core-mutants` checks bus mutations against the declared cases. | Covered |
| COR-07 | `scheduler-adr` validates ADR 0002 and 0003, required ordered sections, all 18 sync points, known case IDs, and `EFFECT_OFFSET`; its four planted document defects are detected. `sched.equiv-p1/p2/p3` compare state and trace across two sync policies and four chunk sizes (24 matching run records); `sched.time-guard` and the `sched-skip-pre-write-sync` mutant cover the time and ordering contracts. | Covered |
| FIX-03 | `docs/decisions/G3-ssts65816.md` records the owner’s approval and exact pin `307c63f5673c8c6b861c52f71ddb89212a227480`; the sample and manifest are bound to their exact hashes. `check-ledger`, `check-rights`, `rights-detectors`, and scheduled `ssts65816-upstream-pin` passed. The G3 precondition passed during plan execution. | Covered for this approved fixture |

## Wave 0 gaps reconciled

All five gaps seeded in the original Wave 0 draft are closed by committed infrastructure and checked artifacts:

1. The test scaffold and idempotent host-test build exist; purity, facade-import and non-host-object rows protect the core/test boundary.
2. The exact `checks/core-tests.expected` inventory is checked, and `coretest.inventory` is the meaningful extra-case negative control.
3. `scheduler-adr` checks both ADR 0002 and ADR 0003; controls plant missing sections, sync points, an unknown case and a missing `EFFECT_OFFSET`.
4. Mutant, opcode-ratchet, fixture ledger, golden data, vector controls and inventory rows are committed and exercised by their required/scheduled checks.
5. The mini-vector set and hand-derived cases include DP pointer page-wrap and emulation-mode RMW behavior (`cpu.hand-dp-wrap-ind`, related wrap cases, and `cpu.hand-rmw-e1-dummy-write`).

## Per-task verification map

The 16 plans declare **43 tasks**. Each task is mapped below to the final behavioral check, artifact or bounded-fix outcome that verifies its acceptance. Final required and scheduled row results are archived under the run IDs above; plan-local lane measurements and task commit evidence remain in the corresponding `02-NN-SUMMARY.md` files.

| Task ID | Requirement | Actual evidence and outcome |
|---------|-------------|----------------------------|
| 02-01-T1 | COR-06 | `core-tests` exact case-list and build-boundary checks pass; `coretest.inventory` control detects an extra case. `core-purity`, `facade-imports`, `wasm-core-object`, and `check-names` pass in the final required lane. |
| 02-01-T2 | COR-06, CPU-03 | `core-tests` passes the actual `bus.*`, `sys.*`, `bus.hold-*`, and `tests/bus/unmapped.expect` behaviors; the checked-read helper applies the pack assertion to each read. |
| 02-01-T3 | COR-06 | Purity mutation plants and lane-budget self-tests are recorded in the 02-01 summary; final required gate is green. |
| 02-15-T1 | COR-06, CPU-03 | `core-mutants` detects all 14 declared mutants against their hand-derived core/mini/sample sets; the `none` control survives as expected. |
| 02-15-T2 | COR-06 | `scheduler-adr` checks ADR 0002 structure; `claim-lint` and required gate pass. Plan-local budget result is in 02-15 summary. |
| 02-02-T1 | COR-04 | `power-on-golden` compares the committed `poweron-v1` golden rows; its changed-byte control emits `poweron.stream-changed`. |
| 02-02-T2 | COR-04 | `core-tests` passes reference, region and seed cases; `core-mutants` detects `poweron-skip-wram-byte`. |
| 02-14-T1 | COR-04 | `core-tests` record output contains canonical seed, seed source, `poweron-v1`, override and `sync_policy`; `identity-validate` and `identity-determinism` pass with their controls. |
| 02-14-T2 | COR-04 | `core-purity-mutations` detects all 13 purity/source-seed plants, including entropy, clock, `rdrand`, date/time and stored-seed cases. |
| 02-03-T1 | CPU-01 | `cpu-tables-repro` passes; `core-tests` passes `cpu.opinfo-matches-tsv`. |
| 02-03-T2 | CPU-01 | `cpu-optable` passes its four planted inconsistencies; `cpu.recipe-shape` checks actual access shape against the recipes for the implemented opcodes. |
| 02-03-T3 | CPU-01 | Opcode/recipe documentation and the required lane are recorded in the plan summary; `claim-lint`, `cpu-optable`, and `cpu-tables-repro` pass in the final lane. |
| 02-04-T1 | CPU-01, CPU-02 | `cpu-mini-vectors` passes the hand-derived runner case; vector controls prove a corrupted expectation is rejected. |
| 02-04-T2 | CPU-01 | `cpu-mini-vectors` reports `ran=24 pass=24 fail=0 ratchet=0`; derivations are in `docs/cpu/mini-vectors.md`. |
| 02-04-T3 | CPU-01, CPU-02 | `core-tests` passes the actual CPU skeleton, `cpu.recipe-shape`, `bus.trace-record`, and `debug.hooks-off` cases. |
| 02-06-T1 | FIX-03 | The exact G3 owner decision and pin are committed in `docs/decisions/G3-ssts65816.md`; the scripted G3 precondition passed during plan execution. This row records an owner-authority decision, not a behavioral test. |
| 02-06-T2 | FIX-03, CPU-01, CPU-02 | The vendored pinned sample is ledger-bound; `cpu-vectors-sample` passes all 3,060 cases and `check-ledger` verifies the bound fixture. |
| 02-06-T3 | FIX-03, CPU-01 | `rights-detectors`, `identity-validate`, and scheduled `ssts65816-upstream-pin` pass; the same scheduled lane includes the full vector row. |
| 02-12-T1 | CPU-01 | Reset, mode and flag coverage passes in `cpu-mini-vectors`, `cpu-vectors-sample`, and the named core cases (`cpu.hand-reset-*`, XCE/REP/SEP, `debug.hooks-off`). |
| 02-12-T2 | CPU-01 | `core-mutants` passes after hand-derived expected-set upkeep for the new reset/mode cases. |
| 02-13-T1 | CPU-02 | `cpu-vectors-controls` reports 11 live-data variants and 9 parser cases detected; its control proves a required mismatch cannot pass vacuously. |
| 02-13-T2 | CPU-01, CPU-02 | `core-tests` passes `cpu.recipe-shape`; `core-mutants` validates declared core, mini and sample detections. |
| 02-07-T1 | CPU-01 | `cpu-vectors-sample` passes the pinned sample across all 256 implemented opcodes; full-set evidence completes the wider vector check. |
| 02-07-T2 | CPU-01 | `core-tests` passes the direct-page, pointer-wrap, bank-carry, I/O-cycle and open-bus cases, including `bus.cpu-open-bus-lda`. |
| 02-07-T3 | CPU-01 | `core-mutants` detects `cpu-abs-operand-order` with its declared core and sample cases; all mutant expectation sets pass. |
| 02-05-T1 | CPU-03, COR-07 | `core-tests` passes `sched.stall-baseline/a/b/c`, `sched.inject-mid-instruction`, WAI, STP, hold-during-WAI, width and refusal cases. |
| 02-05-T2 | COR-07 | `sched.equiv-p1/p2/p3` each emit equal state/trace digests for lazy/eager-access and chunks whole/1/7/1364; `sched.time-guard` passes and `core-mutants` detects skipped pre-write sync at `sched.equiv-p2`. |
| 02-05-T3 | COR-07 | `scheduler-adr` validates both ADRs and detects all four planted documentation defects. Plan-local required-lane evidence is in the 02-05 summary. |
| 02-08-T1 | CPU-01 | The pinned sample and full set pass; `core-tests` covers ALU, logic, compare, shifts and RMW behaviors. |
| 02-08-T2 | CPU-01 | `core-tests` passes `cpu.hand-adc-decimal-valid`, `cpu.hand-adc-decimal-invalid`, `cpu.hand-sbc-decimal`, and 16-bit arithmetic cases; vectors check bus cycles and costs. |
| 02-08-T3 | CPU-01 | `core-mutants` passes with the new RMW/decimal cases included in the final expectations. |
| 02-09-T1 | CPU-01 | Pinned sample and full-set vector checks pass; `core-tests` includes stack, control-flow, branch, call/return and bank-wrap cases. |
| 02-09-T2 | CPU-01 | `core-tests` passes `cpu.hand-branch-taken-px-e1`, indirect-JMP, JSL, stack-wrap, PC-wrap, PLP and XBA hand-derived cases. |
| 02-09-T3 | CPU-01 | `core-mutants` passes with the hand-derived branch, stack and pin-case expectations. |
| 02-10-T1 | CPU-01 | Sample and full vectors pass with the completed 256-opcode ratchet; `core-tests` passes COP/IRQ/NMI/MVN/RTI/WAI/STP hand cases. |
| 02-10-T2 | CPU-01, COR-07 | `core-tests` passes emulation/native IRQ and NMI entry, interrupt priority/masking, WAI wake, MVN interrupt boundary and `sched.poll-sample`. |
| 02-10-T3 | CPU-01, CPU-02 | `cpu-vectors-controls` and `core-mutants` pass after expectation upkeep; final required lane also passes inventory and claim checks. |
| 02-16-T1 | CPU-01 | The first local full-set run found a PLB page-wrap defect (37 failures in `ab.e.json`); this was the intended diagnostic result for the bounded fix sequence, not accepted as final coverage. |
| 02-16-T2 | CPU-01, CPU-02 | The hand-derived `cpu.hand-regress-ab-plb-page` regression was added before the fix; local full-set run 2/final then passed 5,080,400 with zero failures and waivers. |
| 02-16-T3 | CPU-01, CPU-02 | `cpu-vectors-controls` and `core-mutants` pass after the fix; the local full-set outcome and lane budget are recorded in `docs/checks.md` and 02-16 summary. |
| 02-11-T1 | CPU-01, CPU-02 | `claim-check`, `claim-lint`, `check-names`, and final required lane pass; the CPU claim states vector assumptions and excluded SNES behaviors. |
| 02-11-T2 | COR-04, COR-07 | Required `seed-sweep` covers 20 seed/fill runs and detects its planted uninitialized read; core claims pass claim-check and stay scoped to the model. |
| 02-11-T3 | CPU-01, CPU-02 | Scheduled full-set milestone evidence, 127.01 s idle and 188.93 s loaded budget results, and final clean-tree required gate all pass; scheduled rows are not claim citations. |

## Authority-only evidence and scope limits

| Item | Evidence / treatment |
|------|----------------------|
| G3 fixture approval | The owner-approved fixture decision is recorded verbatim and bound to the exact sample/manifest hashes in `docs/decisions/G3-ssts65816.md`. This is a recorded authority decision, not manual UAT. Future fixtures require their own approval. |
| Hardware accuracy and profile G4 | Not a Phase 02 requirement or claim. No hardware accuracy, SNES bus timing, or confirmed hardware profile is inferred from these tests. G4 and later profile gates remain unchanged. |

No manual UAT remains for behavior that is automatable within Phase 02. All seven requirements and all 43 declared plan tasks have mapped evidence; no new test was needed and no behavioral coverage gap remains.

## Sign-off

- [x] Every declared task maps to an actual check, decision artifact, or explicitly resolved diagnostic sequence.
- [x] All seven Phase 02 requirements have passing evidence within the stated scope.
- [x] Initial Wave 0 validation gaps are closed.
- [x] `nyquist_compliant: true`.

## Validation Audit 2026-11-11

| Metric | Count |
|---|---|
| Gaps found | 0 |
| Resolved | 0 |
| Escalated | 0 |
