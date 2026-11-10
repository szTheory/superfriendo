---
phase: 02-65c816-cpu-and-bus-contract
plan: 08
subsystem: cpu
tags: [65c816, adc, sbc, decimal, rmw, vectors]

requires:
  - phase: 02-05
    provides: CPU addressing, cycle recipes, and the per-access bus contract
provides:
  - ALU, compare, BIT, shift, increment/decrement, TSB/TRB and decimal ADC/SBC execution
  - Hand-derived RMW bus checks and eight new CPU cases
  - 214-opcode vector ratchet with pinned sample and mini counts
affects: [Phase 02 CPU execution, CPU vector checks, core mutant expectations]

actuals:
  tokens: 7409
  tasks: 3
  commits: 5

tech-stack:
  added: []
  patterns:
    - Per-nibble decimal adjustment with width-aware result flags
    - Hand-derived bus assertions for RMW pins, data and write order

key-files:
  created:
    - .planning/phases/02-65c816-cpu-and-bus-contract/02-08-TDD-RED.json
  modified:
    - c/core/cpu_exec.inc
    - c/core/cpu_modes.inc
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/cpu-implemented.txt
    - checks/mutants.tsv
    - docs/cpu/mini-vectors.md
    - docs/cpu/design.md
    - docs/checks.md

key-decisions:
  - "ADC decimal carry adjusts per nibble; V uses adjusted low digits and the unadjusted top digit. SBC C/V remain binary while N/Z use the decimal result."
  - "Emulation-mode RMW writes the original byte on the modify cycle with WR and MLB but no VDA; native 16-bit RMW writes high byte first."

requirements-completed: []
requirements-blocked: [CPU-01]
coverage:
  - id: D1
    description: "Group-2 ALU, bit, compare and RMW behavior, including decimal arithmetic"
    requirement: CPU-01
    verification:
      - kind: unit
        ref: "/bin/bash checks/core-tests.sh"
        status: pass
      - kind: integration
        ref: "/bin/bash checks/cpu-vectors.sh --set sample; /bin/bash checks/cpu-vectors.sh --set mini"
        status: pass
    human_judgment: false
  - id: D2
    description: "Mutation expectations and the required check lane remain effective"
    verification:
      - kind: other
        ref: "/bin/bash checks/core-mutants.sh"
        status: pass
      - kind: other
        ref: "/bin/bash scripts/lane-budget.sh --plan 02-08"
        status: pass
    human_judgment: false

duration: 41min
completed: 2026-11-10
status: complete
commits: 5
plan_head_before: 011a0431092af4eed50f140a3f3037ae80ba94fc
plan_head_after: 0e0f69bf4490037ec7afedf523ea71f4a89f56ba
---

# Phase 02 Plan 08: CPU ALU and RMW Contract Summary

Added ALU and read-modify-write behavior through the reused CPU resolver, including decimal ADC/SBC; pinned vectors now pass for 214 implemented opcodes.

## Accomplishments

- Implemented logic, compare, BIT, shifts, increments/decrements, TSB/TRB and binary plus decimal ADC/SBC. Decimal ADC/SBC applies the research fact 10 per-nibble rule in 8- and 16-bit widths.
- Added eight hand-derived CPU cases for valid and invalid decimal arithmetic, 16-bit zero, immediate BIT, TSB/TRB flags and RMW bus ordering. The core suite passes all 85 cases.
- Added the 30 ADC/SBC opcodes after candidate sample and mini runs passed. Final sample result: 3,060 run, 2,568 pass, 0 fail, ratchet 492. Final mini result: 24 run, 19 pass, 0 fail, ratchet 5.
- Reconciled mini-vector notes for 9017, 9018, 9023 and 9024. The JSONL fixture and its ledger hash did not change.
- Re-derived mutant expectations from the test assertions and opcode modes. All 14 mutants were detected by exactly their declared cases; `none` remains the survivor control.
- Recorded the required lane result: 35/35 required checks passed in 199.74 seconds under the loaded 240-second ceiling. Slowest checks were checker-selftest (35s), core-purity-mutations (32s), core-mutants (24s), identity-determinism (21s), and check-rights (16s). A standalone mutant sweep repeated the lane's sweep (21.74s plus 24s); the plan requires both results, so the duplication is recorded for future planning.

## TDD Gate Compliance

- **RED:** `cpu.hand-adc-decimal-valid` failed on its expected accumulator/PC assertion. It observed A=$1238 and PC=$3000; the classifier returned `RED_EVIDENCE_OK`. The failure showed ADC was not yet dispatched, so it did not isolate decimal correction from the missing ADC execution path. The exact TAP report and semantic assessment are in [02-08-TDD-RED.json](./02-08-TDD-RED.json).
- **GREEN:** Wired ADC/SBC execution and implemented per-digit adjustment. The hand cases, sample vectors and mini vectors pass.
- **REFACTOR:** No separate refactor was needed.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Advanced PC for CPX/CPY memory operands**

- **Found during:** Task 1 sample-vector run
- **Issue:** 48 CPX/CPY memory vectors disagreed because the compare path did not advance PC after consuming its operand.
- **Fix:** Advanced PC by the encoded operand length after resolving the memory operand.
- **Files modified:** `c/core/cpu_exec.inc`
- **Verification:** Sample vectors and the post-commit tracer rerun passed.
- **Committed in:** `33ca18b`

**Total deviations:** 1 auto-fixed bug. All planned tasks completed.

## Issues Encountered

The first mutant run found two stale declarations. The RMW pin assertion only distinguishes `bus-drop-emx` in emulation mode; native 16-bit E/M/X bits are clear. The absolute-operand mutation affects every implemented `a`, `a,x`, `a,y`, `al`, `al,x`, `(a)` and `(a,x)` opcode, so its sample expectation was derived from those opcode-table modes. The corrected mutant run passed.

The `cpu-recipe-shape` condition evaluator already handled `e0`, `e1` and `m16`; no change was needed there.

## Verification Results

- `/bin/bash checks/core-tests.sh`: 85 cases passed, none skipped.
- `/bin/bash checks/cpu-vectors.sh --set sample`: 3,060 run, 2,568 pass, 0 fail, ratchet 492.
- `/bin/bash checks/cpu-vectors.sh --set mini`: 24 run, 19 pass, 0 fail, ratchet 5.
- `/bin/bash checks/check-ledger.sh`: clean, 12 rows.
- `core-purity`, `core-purity-mutations`, `wasm-core-object`, `facade-imports`, and `cpu-tables-repro`: passed.
- `/bin/bash checks/core-mutants.sh` and `/bin/bash checks/claim-lint.sh`: passed.
- `/bin/bash scripts/lane-budget.sh --plan 02-08`: 35/35 required checks and controls passed; verdict `ok` at 199.74 seconds, load 11.21, ceiling 240 seconds.

## User Setup Required

None.

## Next Phase Readiness

Plan 02-08 is complete. No hardware-accuracy claim is made from the sample vectors. No next plan or phase was started.

CPU-01 remains pending at phase level. The shared-requirement gate reports it blocked while other Phase 02 plans that reference it still lack summaries; this plan completes the group-2 contribution, not the whole instruction-set requirement.

## Self-Check: PASSED

- Summary file exists at the required path.
- The five plan commits are ancestors of the recorded plan head.

---
*Phase: 02-65c816-cpu-and-bus-contract*
*Completed: 2026-11-10*
