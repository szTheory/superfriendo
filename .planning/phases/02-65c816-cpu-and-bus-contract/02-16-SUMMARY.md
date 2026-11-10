---
phase: 02-65c816-cpu-and-bus-contract
plan: 16
subsystem: testing
tags: [65c816, cpu-vectors, regression, lane-budget]
requires:
  - phase: 02-10
    provides: Complete 256-opcode CPU and fixed bus, scheduler, and power-on contracts.
provides:
  - The pinned full vector set ran twice locally; after one CPU-only correction, all 5,080,400 vectors passed.
  - A hand-derived PLB boundary regression plus passing CPU controls, mutants, and required lane.
affects: [02-11, Phase 2 CPU evidence]
actuals:
  tokens: 3242
  tasks: 3
  commits: 4
tech-stack:
  added: []
  patterns:
    - Bounded full-set run/fix loop with a distinct regression committed before its implementation fix.
    - Evidence records distinguish per-file summaries from per-file trace observations.
key-files:
  created: []
  modified:
    - c/core/cpu_special.inc
    - checks/core-tests.expected
    - checks/mutants.tsv
    - docs/checks.md
    - docs/cpu/design.md
    - tests/core/core_tests.c
key-decisions:
  - "Emulation-mode PLB reads from full S+1 before the instruction-step boundary restores stack high, as specified by WDC W65C816S Table 5-7 group 22b."
requirements-completed: []
coverage:
  - id: D1
    description: The pinned full vector set converges to 5,080,400 passing rows after one CPU fix.
    verification:
      - kind: integration
        ref: checks/cpu-vectors.sh --set full (build/full-set/final.log)
        status: pass
    human_judgment: false
  - id: D2
    description: The PLB stack-boundary regression fails before the fix and passes after it; controls and mutants remain effective.
    verification:
      - kind: unit
        ref: checks/core-tests.sh#cpu.hand-regress-ab-plb-page
        status: pass
      - kind: integration
        ref: checks/cpu-vectors-controls.sh and checks/core-mutants.sh
        status: pass
    human_judgment: false
  - id: D3
    description: The required verification lane passes within the 02-16 idle ceiling.
    verification:
      - kind: integration
        ref: scripts/lane-budget.sh --plan 02-16
        status: pass
    human_judgment: false
duration: 29min
completed: 2026-11-10
status: complete
commits: 4
plan_head_before: 142cf353b0949c33e14dfba2b479c394226cc1c3
plan_head_after: 4d2fa61c12e5bbeaa534837e1ae71c901db70a86
---

# Phase 2 Plan 16: Full 65C816 Vectors and PLB Boundary Summary

**All 5,080,400 pinned 65C816 vectors pass after fixing emulation-mode PLB to read from full S+1.**

## Performance

- **Duration:** 29 minutes
- **Started:** 2026-11-10T20:07:39Z
- **Completed:** 2026-11-10T20:36:28Z
- **Tasks:** 3
- **Files modified:** 6

## Accomplishments

- Full-set run 1 covered all 5,080,400 vectors and found 37 failures in `ab.e.json`. The first mismatch was PLB test `ab e 75`, where cycle 3 expected address `$0200` and observed `$0100`.
- Added `cpu.hand-regress-ab-plb-page` from the WDC stack-pull recipe, confirmed it failed before the fix, then corrected the PLB pull in `c/core/cpu_special.inc`. Full-set run 2 passed all 5,080,400 vectors with no waivers.
- CPU sample and mini vectors, 107 core tests, 14 mutants, power-on golden checks, purity checks, wasm object checks, facade imports, controls, ledger, and claim lint passed. The required lane passed 35/35 checks and 35 controls in 109.75 seconds against the 150-second idle ceiling.

## Task Commits

1. **Task 1: Record the first full-set run** - `d62c5d5` (docs)
2. **Task 2: Add the red PLB regression** - `7123fb6` (test)
3. **Task 2: Fix emulation-mode PLB stack pull** - `cd78e26` (fix)
4. **Task 3: Record full-set and lane evidence** - `4d2fa61` (docs)

## Files Created/Modified

- `c/core/cpu_special.inc` - PLB now reads using the complete emulation-mode S+1 value before step-boundary normalization.
- `tests/core/core_tests.c` and `checks/core-tests.expected` - Added the hand-derived PLB page-boundary regression.
- `checks/mutants.tsv` - Added the regression to the manually re-derived `bus-drop-emx` mutation expectations.
- `docs/cpu/design.md` - Records the PLB wrap behavior and this plan's full-set oracle limits.
- `docs/checks.md` - Records both full-set runs, the one-fix summary, and the measured 02-16 lane row.

## Decisions Made

- PLB in emulation mode performs its pull from full `S+1`; the stack-high restoration occurs at the instruction-step boundary. The regression derivation cites [WDC W65C816S datasheet, Table 5-7 group 22b](https://www.westerndesigncenter.com/wdc/documentation/w65c816s.pdf).
- The full set is local evidence for this bounded fix plan. Future full-set runs remain in the scheduled lane and are not cited by claims.

## Deviations from Plan

Task 1's acceptance text expected `grep -c '^file='` to count 512 lines. The runner prefixes both its 512 per-file summaries and its 512 per-file trace observations with `file=`, so the literal prefix count is 1,024. The runner was left unchanged; `docs/checks.md` records both record types, and the per-file summary count was verified using the `file=... ran=...` shape. The full-set aggregate and total vector count were valid.

## Issues Encountered

The first full run exposed a CPU-only PLB stack-address defect. The WDC pull sequence and stack boundary rule identified the fix within plan authority; the hand-derived regression and second full run verified it. No contract-file changes or waivers were needed.

## User Setup Required

None.

## Next Phase Readiness

Plan 02-16 is complete. Plan 02-11 remains the next Phase 2 plan for claim and phase-close evidence. CPU-01 remains pending at the shared phase gate; this plan does not close that phase requirement. No user action is needed for this plan.

## Self-Check: PASSED

---
*Phase: 02-65c816-cpu-and-bus-contract*
*Completed: 2026-11-10*
