---
phase: 02-65c816-cpu-and-bus-contract
plan: 10
type: execution-checkpoint
status: blocked
task: 3
---

# Phase 02 Plan 10 Checkpoint

**Plan status: incomplete.** Task 3 is stopped at the required lane-budget gate. Do not treat this checkpoint as a plan summary or completion record.

## Completed work

- Task 1 committed as `76f7830` (`feat(02-10): implement remaining CPU opcode groups`). Its tracer verification passed.
- Task 2 committed as `5483a00` (`test(02-10): add failing hardware interrupt cases`) and `1376279` (`feat(02-10): implement hardware interrupt entry`). Its RED evidence and focused verification passed.
- Task 3's controls, mutant declarations, ledger, and documentation checks passed. The required lane's time gate did not.

## Lane evidence

Both allowed required-lane runs completed all **35/35 required checks and 35 controls** successfully, but each exceeded the 150-second idle ceiling:

| Run | Load / cores | Measured wall time | Ceiling | Verdict | Slowest rows |
| --- | --- | ---: | ---: | --- | --- |
| Initial run `20261110T180134Z-23876` | load1 5.48 / 18; idle | 262.66 s | 150 s | over | `core-mutants` 46 s; `core-purity-mutations` 44 s; `checker-selftest` 40 s; `core-tests` 24 s; `identity-determinism` 22 s |
| One permitted idle remeasure `20261110T180832Z-60513` | load1 5.71 / 18; idle | 207.87 s | 150 s | over | `core-mutants` 36 s; `core-purity-mutations` 34 s; `checker-selftest` 31 s; `identity-determinism` 22 s; `check-rights` 15 s |

The remeasure's recorded lane output is in `build/lane-budget/02-10.log`; its detailed timing and results are under `build/check/20261110T180832Z-60513/`. The initial run's measured values and row timings were captured before the lane runner rotated its generated logs.

## Cost diagnosis

- `core-mutants` rebuilds and runs each declared mutant in an isolated temporary copy so every mutant's exact failing case set is checked. Its job count is already bounded at four.
- `core-purity-mutations` runs separate planted violations through the purity detectors, each in an isolated temporary root. Its job count is already bounded at four.
- `checker-selftest` exercises the real check runner against synthetic inventories for distinct failure and control-result classes.

These are separate required evidence classes. Inspection found no duplicate setup or redundant control that can be removed safely within Task 3's declared files; no measured evidence supports raising the concurrency bound. The second run improved by 54.79 seconds but remained 57.87 seconds over the idle ceiling.

## Blocker and handoff

The plan requires the lane to finish within its ceiling after the one idle remeasure, or for execution to stop and report its three slowest rows. Execution is stopped accordingly. The parent orchestrator reviewed this checkpoint against Task 3 and the saved lane output; no concrete in-scope reduction was identified. The next actor is the owner. Recommendation: authorize a focused check-runner optimization pass beyond the current task file list, preserving all checks, current ceilings, and the four-job bound, with at most one new lane attempt after a concrete measured fix. This scope and renewed attempt have not been approved. The plan remains incomplete and autonomous execution is stopped. No third lane run, ceiling increase, control removal, concurrency expansion, or plan 02-16 work is authorized by this checkpoint.

Task 3 edits remain in the working tree for review and continuation:

- `checks/mutants.tsv`
- `docs/checks.md`
- `docs/cpu/design.md`
- `fixtures/LEDGER.tsv`
- `fixtures/cpu/controls.txt`

No `02-10-SUMMARY.md` was created, and the roadmap progress was not advanced.
