---
phase: 02-65c816-cpu-and-bus-contract
plan: 05
subsystem: scheduler
tags: [c17, 65c816, bus, scheduler, deterministic-core]

requires:
  - phase: 02-07
    provides: implemented CPU loads, stores and probe-window access needed by the equivalence program
provides:
  - Instruction-atomic run loop, hold injector, WAI/STP idle behavior and timestamped IRQ/NMI sampling hook
  - LAZY and EAGER_ACCESS probe synchronization with state/trace equivalence across three programs and four target chunkings
  - ADR 0003, its structural checker and registered required lane
affects: [phase-02-cpu, phase-03-timeline, bus, scheduler, checks]

actuals:
  tokens: 12970
  tasks: 3
  commits: 4
commits: 4
plan_head_before: 8c439d4e299f8a204846d672b9e889f4923cdeae
plan_head_after: 637c48a9ec552d93e4f26f09f626aca24ea6931a

tech-stack:
  added: []
  patterns: [same-core sync-policy reference, field-wise little-endian machine-state serialization, trace count and fold identity]

key-files:
  created: [c/core/sched.inc, checks/scheduler-adr.sh, docs/adr/0003-scheduler-and-stall-seam.md]
  modified: [c/core/sys.h, c/core/sys.c, c/core/bus.inc, tests/core/core_tests.c, checks/mutants.tsv, docs/checks.md]

key-decisions:
  - "LAZY is the shipping sync policy; EAGER_ACCESS is the same-core comparison policy, with EAGER_TICK deferred until Phase 3 has a component that needs it."
  - "Machine time is an unsigned master-clock count, and targets above 2^62 are refused before state changes."
  - "The 32-record ring is bounded observation storage; trace count and fold carry the whole-run trace identity."

patterns-established:
  - "Components catch up at named synchronization points and must not read another component's current mutable state."
  - "Equivalence checks compare serialized state, trace count/fold and SHA-256 across policies and target chunkings."

requirements-completed: [COR-07, CPU-03]
coverage:
  - id: D1
    description: "Run loop, hold seam, WAI/STP behavior, time guard, probe synchronization and policy/chunk equivalence in the shared core."
    requirement: COR-07
    verification:
      - kind: unit
        ref: "/bin/bash checks/core-tests.sh"
        status: pass
      - kind: integration
        ref: "/bin/bash checks/core-mutants.sh (including sched-skip-pre-write-sync)"
        status: pass
    human_judgment: false
  - id: D2
    description: "Scheduler contract ADR and a checker that validates both ADRs and the Phase 2 sync-point cases."
    requirement: CPU-03
    verification:
      - kind: other
        ref: "/bin/bash checks/scheduler-adr.sh and --control"
        status: pass
      - kind: other
        ref: "/bin/bash checks/claim-lint.sh"
        status: pass
    human_judgment: false

duration: 60min
completed: 2026-11-10
status: complete
---

# Phase 02 Plan 05: Scheduler ADR, Sync Policies, and Stall Seam Summary

**Instruction-atomic scheduling, a monotone CPU hold seam, same-core LAZY/EAGER_ACCESS equivalence, and ADR 0003 with an enforced sync-point table**

## Performance

- **Duration:** 60 min
- **Started:** 2026-11-10T14:35:35Z
- **Completed:** 2026-11-10T15:35:04Z
- **Tasks:** 3
- **Files modified:** 18

## Accomplishments

- Added the run loop, one-shot hold injector, WAI idle steps, STP target advance, time guard, and timestamped IRQ/NMI poll hooks.
- Added the deterministic probe and checked serialized state, trace identity and SHA-256 across P1/P2/P3, both sync policies and four target chunk sizes. The 14-mutant budget remains within its accepted cap; the pre-write-sync mutant is detected by P2.
- Recorded the scheduler contract in ADR 0003 and registered a checker that validates both bus/scheduler ADRs, the S01-S18 table, all Phase 2 case links, `EFFECT_OFFSET`, and four planted-defect controls.
- Measured the required lane at 35/35 checks and 35 controls in 192.77 seconds under loaded conditions, below its 240-second ceiling.

## Task Commits

1. **Task 1: Stall seam, run loop, WAI and STP** - `98cb287` (`feat`)
2. **Task 2: TDD RED evidence** - `befbbaa` (`test`)
3. **Task 2: Sync policies, probe device, serialization and equivalence** - `c99100e` (`feat`)
4. **Task 3: ADR 0003 and scheduler ADR check** - `637c48a` (`docs`)

The final plan metadata commit contains this summary and the ROADMAP/STATE updates.

## Files Created/Modified

- `c/core/sched.inc` - Run loop, settle hook, probe, serialization, policy, interrupt hooks and stall injector.
- `c/core/bus.inc`, `c/core/sys.h`, `c/core/sys.c` - Probe synchronization points, scheduler state and initialization.
- `tests/core/core_tests.c`, `tests/core/CMakeLists.txt`, `checks/core-tests.expected`, `checks/core-tests.sh` - Scheduler cases, SHA-256 linkage and RUN-line output.
- `checks/mutants.tsv` - Added pre-write-sync mutant and hand-derived expectations for scheduler and NOP cases.
- `scripts/lib/identity.sh` - Added `core.sync_policy` to the identity record.
- `docs/adr/0003-scheduler-and-stall-seam.md`, `checks/scheduler-adr.sh`, `checks/inventory.tsv`, `checks/inventory.ids`, `docs/checks.md` - ADR, checker, required check registration and lane measurement.
- `.planning/phases/02-65c816-cpu-and-bus-contract/02-05-TDD-RED.json` - Machine-readable evidence for the pre-implementation failing scheduler test.
- `.planning/WINDOWS.md` - Open record for the intentionally deferred IRQ/NMI entry sequence.

## Decisions Made

- Use LAZY as the default and EAGER_ACCESS as a reference policy on the same core; defer EAGER_TICK until a real component needs it.
- Compare full trace identity through count and rolling fold while allowing the fixed 32-record ring to overflow during a whole-program run.
- Keep the facade advance contract provisional until Phase 3 connects it to a concrete consumer.

## Deviations from Plan

None. The 14-mutant ceiling, including the new pre-write-sync mutant and excluding the `none` control, follows the accepted DEV2-01/M1/M2 records.

## Issues Encountered

- The first P2 equivalence assertion incorrectly required the bounded trace ring not to overflow. The plan explicitly expects P2 to exceed the 32-record ring, so the assertion was narrowed to the common target clock; equivalence still compares the complete trace count and fold, serialized state and SHA-256. The full core suite then passed.
- Hand re-derivation confirmed `sched.hold-during-wai` does not fail the double-charge mutant because both the hold and run target are relative to the WAI completion clock; its mutant expectation remains unchanged.

## Known Stubs

| File | Line | Reason |
|------|------|--------|
| `c/core/sched.inc` | 48 | IRQ/NMI sampling is present, but entry returns `XKQ_FAULT_UNIMPLEMENTED` until plan 02-10 implements interrupt entry. This is the explicit Phase 2 boundary and is recorded as an open stub in `.planning/WINDOWS.md`. |

## TDD Gate Compliance

- RED commit `befbbaa` added `sched.time-guard`; the current-run evidence report returned `RED_EVIDENCE_OK` and showed the target assertion fail before implementation.
- GREEN commit `c99100e` made the case pass with the full 77-case core suite. No refactor commit was needed.

## Verification Evidence

- `/bin/bash checks/core-tests.sh` — 77 cases pass; P1, P2 and P3 have identical state SHA-256, trace count and fold across LAZY/EAGER_ACCESS and all four chunk sizes.
- `/bin/bash checks/core-mutants.sh` — all 14 mutants detected by exactly their hand-declared cases; `sched-skip-pre-write-sync` is detected by `sched.equiv-p2`.
- `/bin/bash checks/core-mutants.sh --control` — expected exit 1; the comment-only `none` mutant survives.
- `/bin/bash checks/core-purity.sh`, `checks/core-purity-mutations.sh`, `checks/wasm-core-object.sh`, and `checks/facade-imports.sh` — pass.
- `/bin/bash checks/scheduler-adr.sh` — pass; `--control` detects all four planted defects and exits 1 with `adr.section-missing`.
- `/bin/bash checks/claim-lint.sh` — pass.
- `/bin/bash scripts/lane-budget.sh --plan 02-05` — `CHECK RESULT: PASS (35/35 required, 35 controls)`; 192.77 seconds, load 13.00, 18 CPUs, loaded ceiling 240 seconds. Slowest checks: `core-purity-mutations` 34s, `checker-selftest` 33s, `core-mutants` 24s, `identity-determinism` 23s, `check-rights` 12s. These are distinct mutation/control and rights-check classes; the measurement did not identify a redundant same-target build/setup to remove without reducing evidence.

## User Setup Required

None.

## Next Phase Readiness

The scheduler contract and stall seam are ready for the later timeline plan. No Phase 3 behavior or hardware profile is claimed. The planned interrupt-entry stub remains tracked for plan 02-10.

## Self-Check: PASSED

The summary exists, all four task commits are ancestors of the task head, and the measured task commit count is four.

---
*Phase: 02-65c816-cpu-and-bus-contract*
*Completed: 2026-11-10*
