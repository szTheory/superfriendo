---
phase: 02-65c816-cpu-and-bus-contract
verified: 2026-11-11T02:04:23.295Z
status: passed
score: 5/5 must-haves verified
covered_files:
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-01-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-01-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-02-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-02-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-03-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-03-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-04-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-04-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-05-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-05-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-06-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-06-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-07-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-07-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-08-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-08-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-09-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-09-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-10-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-10-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-11-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-11-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-12-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-12-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-13-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-13-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-14-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-14-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-15-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-15-SUMMARY.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-16-PLAN.md
  - .planning/phases/02-65c816-cpu-and-bus-contract/02-16-SUMMARY.md
  - AGENTS.md
  - CMakeLists.txt
  - build/check-scheduled-final-refresh/20261110T233603Z-44472/logs/cpu-vectors-full.log
  - build/check-scheduled-final-refresh/20261110T233603Z-44472/logs/seed-sweep-wide.log
  - build/check-scheduled-final-refresh/20261110T233603Z-44472/logs/ssts65816-upstream-pin.log
  - build/check-scheduled-final-refresh/20261110T233603Z-44472/results.tsv
  - build/check/20261111T005608Z-80249/logs/core-mutants.control.log
  - build/check/20261111T005608Z-80249/logs/core-mutants.log
  - build/check/20261111T005608Z-80249/logs/core-tests.log
  - build/check/20261111T005608Z-80249/logs/cpu-vectors-controls.control.log
  - build/check/20261111T005608Z-80249/logs/cpu-vectors-controls.log
  - build/check/20261111T005608Z-80249/logs/cpu-vectors-sample.log
  - build/check/20261111T005608Z-80249/logs/identity-validate.log
  - build/check/20261111T005608Z-80249/logs/seed-sweep.log
  - build/check/20261111T005608Z-80249/results.tsv
  - build/full-set/final.log
  - c/core/bus.inc
  - c/core/cpu_exec.inc
  - c/core/cpu_modes.inc
  - c/core/cpu_special.inc
  - c/core/cpu_tables.inc
  - c/core/power_on.inc
  - c/core/sched.inc
  - c/core/sys.c
  - c/core/sys.h
  - checks/check-ledger.sh
  - checks/claim-check.sh
  - checks/core-mutants.sh
  - checks/core-purity-mutations.sh
  - checks/core-purity.sh
  - checks/core-tests.expected
  - checks/core-tests.sh
  - checks/cpu-implemented.txt
  - checks/cpu-optable.sh
  - checks/cpu-tables-repro.sh
  - checks/cpu-vectors-controls.sh
  - checks/cpu-vectors.pins
  - checks/cpu-vectors.sh
  - checks/identity-determinism.sh
  - checks/identity-validate.sh
  - checks/power-on-golden.sh
  - checks/rights-detectors.sh
  - checks/scheduler-adr.sh
  - checks/seed-sweep.sh
  - checks/ssts65816-upstream-pin.sh
  - claims/core-bus-001.claim
  - claims/core-power-on-001.claim
  - claims/core-scheduler-001.claim
  - claims/cpu-65816-001.claim
  - docs/adr/0002-bus-contract.md
  - docs/adr/0003-scheduler-and-stall-seam.md
  - docs/checks.md
  - docs/cpu/design.md
  - docs/cpu/mini-vectors.md
  - docs/cpu/opcodes.tsv
  - docs/cpu/recipes.tsv
  - docs/decisions/G3-ssts65816.md
  - docs/power-on.md
  - docs/power-on.tsv
  - docs/rights-guard.md
  - fixtures/LEDGER.tsv
  - fixtures/cpu/controls.txt
  - fixtures/cpu/mini-vectors.jsonl
  - fixtures/cpu/parser-cases.txt
  - fixtures/licenses/MIT.txt
  - fixtures/seed/golden-v1.tsv
  - fixtures/seed/sweep-seeds.txt
  - fixtures/third-party/ssts-65816/MANIFEST.tsv
  - fixtures/third-party/ssts-65816/sample.jsonl
  - profiles/cpu-65816-flat.profile
  - scripts/lib/coretests.sh
  - scripts/lib/identity-runs.sh
  - scripts/lib/identity.sh
  - scripts/lib/purity.sh
  - tests/bus/unmapped.expect
  - tests/core/CMakeLists.txt
  - tests/core/core_tests.c
  - tests/core/cpu_vectors.c
  - tests/core/poweron_ref.c
  - tests/core/poweron_ref.h
  - tests/core/vecjson.c
  - tests/core/vecjson.h
covered_digest: "v4:sha256:e823923ecfbc3fc24259239317b99555cc9b0e2f41074a24be4030276dae093c"
behavior_unverified: 0
overrides_applied: 0
decision_coverage:
  honored: 0
  total: 0
  not_honored: []
human_verification: []
---

# Phase 2: 65C816 CPU and Bus Contract Verification

**Phase Goal:** As a core developer, I want to execute the complete 65C816 instruction set with per-bus-access cost accounting checked against pinned external vectors and a fixed bus contract for driven-bit masks, seeded power-on state, scheduler synchronization and second-master stalls, so that I can build PPU and DMA behavior on a tested deterministic foundation.
**Verified:** 2026-11-11T02:04:23.295Z
**Status:** passed
**Re-verification:** No — initial verification

## User Flow Coverage

| Step | Expected | Evidence | Status |
|---|---|---|---|
| Select fixture and seed | Use a rights-approved, pinned dataset and a run-recorded seed. | [G3 approval](../../../docs/decisions/G3-ssts65816.md), [fixture ledger](../../../fixtures/LEDGER.tsv), [manifest](../../../fixtures/third-party/ssts-65816/MANIFEST.tsv), [run identity](../../../build/check/20261111T005608Z-80249/logs/identity-validate.log) | ✓ |
| Execute instructions | The runner calls the production core and compares registers, memory and bus cycles to external vectors. | [vector runner](../../../tests/core/cpu_vectors.c), [CMake linkage](../../../tests/core/CMakeLists.txt), [sample result](../../../build/check/20261111T005608Z-80249/logs/cpu-vectors-sample.log) | ✓ |
| Verify deterministic contracts | Tests cover bus masks, unmapped reads, seeded state, per-access cost and second-master stalls. | [core cases](../../../tests/core/core_tests.c), [bus](../../../c/core/bus.inc), [power-on](../../../c/core/power_on.inc), [scheduler](../../../c/core/sched.inc), [core results](../../../build/check/20261111T005608Z-80249/logs/core-tests.log) | ✓ |
| Establish the PPU/DMA foundation | Bus and scheduler contracts are verified before later device work; this phase does not claim PPU or DMA implementation. | [bus ADR](../../../docs/adr/0002-bus-contract.md), [scheduler ADR](../../../docs/adr/0003-scheduler-and-stall-seam.md) | ✓ |

Infrastructure/core-library phase: no user-facing UI, external-service UX or end-user CLI flow. The developer flow is exercised by archived required and scheduled runs; manual UAT is not applicable.

## Goal Achievement

### Observable Truths

| # | Truth | Status | Evidence |
|---|---|---|---|
| 1 | Pinned, ledgered sample passes with per-access cost; scheduled full set passes; corrupted expectation and broken opcode are detected. | ✓ VERIFIED | Required run 36/36; sample 3,060/3,060, zero failures/skips; vector controls reject corrupted register data; mutant cpu-nop-extra-io is detected; scheduled lane 4/4 and full vectors 5,080,400/5,080,400. See [required results](../../../build/check/20261111T005608Z-80249/results.tsv), [sample](../../../build/check/20261111T005608Z-80249/logs/cpu-vectors-sample.log), [controls](../../../build/check/20261111T005608Z-80249/logs/cpu-vectors-controls.log), [mutants](../../../build/check/20261111T005608Z-80249/logs/core-mutants.log), [scheduled full set](../../../build/check-scheduled-final-refresh/20261110T233603Z-44472/logs/cpu-vectors-full.log). |
| 2 | L1 CPU claim limits evidence to flat 16 MB instruction semantics, disclaims SNES timing/open bus, and states the vector independence limit. | ✓ VERIFIED | [CPU claim](../../../claims/cpu-65816-001.claim) explicitly states these limits; component-only profile makes no hardware-profile claim. |
| 3 | Bus read returns value and driven mask, names separate CPU/PPU1/PPU2 latches, and tests an unmapped read. | ✓ VERIFIED | [sys.h](../../../c/core/sys.h) and [bus.inc](../../../c/core/bus.inc) define and implement the packed contract and ownership; archived bus.unmapped-read, bus.latch-owners and bus.merge cases pass. |
| 4 | Seeded power-on is recorded, repeatable for equal seeds, swept across different seeds, and independent of host entropy/time. | ✓ VERIFIED | [power-on code](../../../c/core/power_on.inc); required identity records the fixed seed source and poweron-v1; reference/repeatability cases and purity mutations pass; scheduled sweep records 4,097 runs. |
| 5 | ADR fixes scheduler costs, sync points and same-core test stepping; bus seam stalls CPU without a coprocessor. | ✓ VERIFIED | [ADR 0003](../../../docs/adr/0003-scheduler-and-stall-seam.md), [scheduler code](../../../c/core/sched.inc); archived stall, injection and equivalence cases pass, and sched-skip-pre-write-sync is detected. No coprocessor is implemented. |

**Score:** 5/5 truths verified (0 present, behavior-unverified)

### Required Artifacts and Key Links

| Artifact / link | Status | Evidence |
|---|---|---|
| Core bus, CPU, power-on and scheduler units | ✓ VERIFIED, substantive and wired | sys.c includes the implementation units; CMake links tests to xkq. Source behavior is exercised by the archived core and vector runs. |
| Vector runner → pinned fixture | ✓ WIRED | Runner parses checked-in sample/full data, invokes xkq_core_cpu_step, and checks resulting state and bus trace; pin and ledger checks pass. |
| Core → run identity | ✓ WIRED | Identity helpers emit and validate seed, seed source, power-on policy and sync mode; required identity validation passes. |
| Test flow data | ✓ FLOWING | Pinned JSONL → parser → runner → linked core step/bus trace → expected register, memory and per-cycle comparisons. Expected values are external fixture data, not generated by xkq. |

No rendered or database-backed values exist in this phase.

### Behavioral Evidence

Existing authorized archived runs were inspected; no new test command was run during verification.

| Behavior | Evidence | Status |
|---|---|---|
| Sample and full vector execution | Required sample: 3,060 passed; scheduled full set: 5,080,400 passed, zero failures or skips | ✓ PASS |
| Negative controls | Corrupted-vector variants fail as expected; cpu-nop-extra-io mutant is detected; no-mutation control survives | ✓ PASS |
| Bus masks/latches/unmapped read | Required core log cases bus.unmapped-read, bus.latch-owners and bus.merge | ✓ PASS |
| Seed and scheduler behavior | Required core log reference, same-seed, stall and equivalence cases; required and scheduled seed sweeps | ✓ PASS |

### Requirements Coverage

| Requirement | Status | Evidence |
|---|---|---|
| CPU-01 | SATISFIED | Complete 256-opcode ratchet, hand cases, pinned sample and scheduled full vectors with bus-cycle/cost comparisons. |
| CPU-02 | SATISFIED | Corrupted data and opcode mutation are detected; claim states flat-space and non-tested scope. |
| CPU-03 | SATISFIED | Time-only hold seam and stall tests; no coprocessor implementation. |
| COR-04 | SATISFIED | Seeded source, reference/golden checks, run identity, distinct-seed sweeps and purity mutation controls. |
| COR-06 | SATISFIED | Packed read invariant, separate latches, unmapped-read and merge tests. Tracking row in REQUIREMENTS.md is stale Pending. |
| COR-07 | SATISFIED | ADR 0003, scheduler check, sync and same-core equivalence tests. |
| FIX-03 | SATISFIED | Owner approval, exact pin and fixture/manifest ledger binding; rights checks pass. Tracking row in REQUIREMENTS.md is stale Pending. |

The phase validation map covers all 43 plan tasks and these seven roadmap requirements; there are no additional Phase 2 requirements omitted by the plans.

### Test Quality Audit

The 110-case core suite has no skipped registered cases. The vector runner compares against pinned external expected data; separate power-on reference/golden data checks initialized state. Requirement-linked source scans found no disabled tests or expected-value writers that execute xkq to generate their own oracle. Assertions check values and behavior; the CPU claim records that external-vector agreement is not physical-hardware proof.

### Decision Coverage

The non-blocking decision checker could not parse a combined D-23/D-30 bullet in CONTEXT.md. It therefore reported 0/0 parsed decisions and no parsed missing decisions; this is a formatting warning, not a goal gap.

### Probe Execution

Not applicable: no probe script is declared by the phase plans or success criteria.

### Anti-Patterns Found

None blocking. Reviewed parser error returns are normal failure handling; future PPU/device rows and coprocessor notes are explicit future-phase boundaries.

### Human Verification Required

N/A — infrastructure/foundation phase without user-facing elements. All acceptance truths are covered by source and behavioral run evidence; behavior_unverified is zero.

### Scope and Gaps

No blocking gaps. The CPU claim is component-only L1 and matches one author's emulator model; hardware accuracy, SNES bus timing and open-bus behavior are not established. No G4 hardware profile is confirmed.

The debug-import ratchet is a documented transfer required before any future facade expansion. The current facade/header has no debug exposure; this verification does not claim the future guard is implemented. COR-06 and FIX-03 tracking labels need reconciliation by the phase owner, but their requirements are satisfied by actual source and evidence.

---

_Verified: 2026-11-11T02:04:23.295Z_
_Verifier: gsd-verifier_
