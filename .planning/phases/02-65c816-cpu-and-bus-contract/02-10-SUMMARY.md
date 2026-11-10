---
phase: 02-65c816-cpu-and-bus-contract
plan: 10
subsystem: cpu
tags: [65c816, interrupts, opcode-ratchet, deterministic-tests]
requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: CPU execution boundary, scheduler poll seam, opcode recipes, and pinned vectors from 02-09
provides:
  - BRK, COP, RTI, MVN, MVP, and ADR 0003 IRQ/NMI entry behavior
  - Complete 256-opcode ratchet with zero pinned unimplemented counts
  - Re-derived control and mutant expectations plus measured required-lane recovery
affects: [02-16, 02-11, CPU-01]
actuals:
  tokens: 23713
  tasks: 3
  commits: 9
commits: 9
plan_head_before: f31a6b55f74306d422532412ee3933969974c73c
plan_head_after: e5ed324c63e865f75fbd72237b912d8e113d783b
tech-stack:
  added: []
  patterns: [hand-derived interrupt cases, NUL-safe tree hashing, run/tree-bound build reuse, bounded independent identity lanes]
key-files:
  created:
    - scripts/lib/identity-runs.sh
    - tests/checks/identity-runs.sh
    - tests/checks/relocate-build-reuse.sh
    - tests/checks/tree-hash.sh
  modified:
    - c/core/cpu_special.inc
    - c/core/cpu_exec.inc
    - c/core/sched.inc
    - tests/core/core_tests.c
    - checks/cpu-implemented.txt
    - checks/cpu-vectors.sh
    - checks/mutants.tsv
    - docs/adr/0003-scheduler-and-stall-seam.md
    - docs/cpu/design.md
    - docs/checks.md
    - fixtures/cpu/controls.txt
    - fixtures/LEDGER.tsv
key-decisions:
  - "IRQ/NMI polling uses the I flag committed at the prior instruction boundary; interrupt and wake behavior remains hand-derived per ADR 0003."
  - "The final loaded lane result does not establish an idle result under the 150-second ceiling or hardware accuracy."
patterns-established:
  - "Control and mutant sets are re-derived from case assertions and keep exact expected failure sets."
  - "Optimization reuses only run/tree-bound setup while retaining isolated outputs and all lane controls."
requirements-completed: []
coverage:
  - id: D1
    description: All 256 opcode rows are ratcheted; the pinned sample and original mini vectors pass.
    verification:
      - kind: unit
        ref: "required lane 20261110T194322Z-87485: cpu-vectors-sample and cpu-mini-vectors"
        status: pass
    human_judgment: false
  - id: D2
    description: BRK/COP/RTI, block moves, hardware interrupt entry, wake, and halt cases are covered by vector-backed or labelled hand-derived tests.
    verification:
      - kind: unit
        ref: "required lane 20261110T194322Z-87485: core-tests and scheduler-adr"
        status: pass
    human_judgment: false
  - id: D3
    description: Controls, mutants, fixture ledger, documentation lint, and the required lane pass with unchanged ceilings and control inventory.
    verification:
      - kind: integration
        ref: "build/identity-optimization/approved-lane.log"
        status: pass
    human_judgment: false
metrics:
  duration: "not captured across checkpointed continuation"
  completed: 2026-11-10
status: complete
---

# Phase 02 Plan 10: CPU and Bus Contract Summary

**Complete the 256-opcode CPU ratchet with BRK/COP/RTI, block moves, and ADR 0003 IRQ/NMI entry.**

## Performance

- **Duration:** Not recoverable from the checkpointed execution record.
- **Completed:** 2026-11-10.
- **Tasks:** 3.
- **Files modified:** 29, including the summary.
- **Measured plan commits before metadata closeout:** 9 (`plan_head_before` and `plan_head_after` are recorded above).

The latest ordinary required-lane run passed **35/35 required checks and 35 controls** in 166.86 seconds at load 14.76 on 18 cores. It ran in loaded mode against the existing 240-second ceiling. This does not qualify the idle 150-second ceiling. The two earlier idle runs and their slow rows are preserved in [02-10-CHECKPOINT.md](./02-10-CHECKPOINT.md).

## Accomplishments

- Implemented the remaining five opcode groups, hardware IRQ/NMI entry, and the hand-derived interrupt, wake, halt, and block-move cases.
- Completed the opcode ratchet at 256, with both pinned unimplemented counts at zero; the sample passed 3060/3060 and the original mini set passed 24/24.
- Re-derived the BRK opcode-swap control and `bus-drop-emx` mutant set for the complete CPU. The required lane confirmed controls, mutants, fixture ledger, and documentation checks.
- Reduced repeated checker setup through owner-approved, bounded optimizations while preserving all checks, controls, ceilings, and the four-job limit.

## Task Commits

1. **Task 1: remaining opcode groups and completeness rule** — `76f7830`.
2. **Task 2: hardware interrupt entry** — RED `5483a00`; implementation `1376279`.
3. **Task 3: controls, mutants, documentation, and lane record** — `e5ed324`.

Additional checkpoint and approved optimization commits are `1678a9b`, `49344e5`, `1398cdf`, `acadc08`, and `0ed2658`. The final metadata commit records this summary, checkpoint, STATE, and ROADMAP updates.

## Files Created/Modified

- CPU execution and tests: `c/core/cpu_special.inc`, `c/core/cpu_exec.inc`, `c/core/sched.inc`, `tests/core/core_tests.c`, and `checks/core-tests.expected`.
- Vector ratchet and controls: `checks/cpu-implemented.txt`, `checks/cpu-vectors.sh`, `checks/cpu-vectors.pins`, `fixtures/cpu/mini-vectors.jsonl`, `fixtures/cpu/controls.txt`, `fixtures/LEDGER.tsv`, and `checks/mutants.tsv`.
- Bounded check-runner work: `scripts/tree-hash.sh`, `scripts/lib/identity-runs.sh`, `scripts/lib/identity.sh`, `checks/core-purity-mutations.sh`, `checks/identity-determinism.sh`, `checks/build-relocate.sh`, `checks/checker-selftest.sh`, and their regression tests under `tests/checks/`.
- Contract and evidence docs: `docs/adr/0003-scheduler-and-stall-seam.md`, `docs/cpu/design.md`, `docs/checks.md`, `docs/lessons.md`, and the execution checkpoint.

## Decisions Made

- IRQ/NMI sampling and entry shape follow ADR 0003; the tests are explicitly hand-derived because Phase 2 has no independent hardware oracle for interrupt, reset-sequencing, or wake behavior.
- Keep ABORT unimplemented and report remaining pointer-page, `$xxFFFF` bank-edge, and 16-bit zero-result coverage holes. No hardware-accuracy claim follows from these checks.
- Keep CPU-01 unmarked at the shared requirement level until its phase gate permits completion. The G3 approval for the pinned SingleStepTests 65816 fixture is already resolved and recorded.

## Deviations from Plan

### Owner-authorized lane optimization passes

After two idle runs remained over 150 seconds, the owner authorized focused checker improvements and bounded post-fix runs. The first pass batches regular-file hashes, avoids rebuilding the unchanged purity baseline for each isolated plant, and adds regression coverage for hash semantics and failure controls (`1398cdf`). After its one idle run remained over, a second approved pass overlaps two independent identity mini lanes with serial builds, permits run/tree-bound same-run sanitized build reuse for the separate relocation-control install, and avoids spawning parsers for missing log inputs (`0ed2658`). All controls passed; the final ordinary lane passed in loaded mode at 166.86 seconds. No ceiling or concurrency increase was made and no control was removed.

**Impact:** The required plan gate passed in the observed loaded mode. The 150-second idle result remains unqualified. No later CPU plan was started.

## Issues Encountered

The first two idle lane results were 262.66 and 207.87 seconds, both over the idle ceiling despite 35/35 checks and controls passing. The owner-approved changes reduced repeated hashing/build setup and identity critical-path time. The final loaded-mode run passed; there are no unresolved plan verification failures.

## User Setup Required

None.

## Next Phase Readiness

Plan 02-16 is next and was not started in this execution. CPU-01 remains pending its shared phase-level completion gate. The G3 approval for the already-pinned 65816 sample is resolved; separate approvals still apply to future fixtures.

---
*Phase: 02-65c816-cpu-and-bus-contract*
*Completed: 2026-11-10*

## Self-Check: PASSED

- Summary file exists.
- Task 1, both Task 2 commits, Task 3, and both optimization commits are ancestors of HEAD.
- The Task 3 diff contains no `c/core/` changes after its recorded start point.
