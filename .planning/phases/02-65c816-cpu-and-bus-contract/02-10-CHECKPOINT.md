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

## Owner authorization — 2026-11-10

The owner replied: “Authorize optimization and one post-fix run”. This approves a
focused check-runner optimization beyond Task 3's original file list, preserving
all checks and controls, the 150-second idle / 240-second loaded ceilings, and the
four-job cap. Focused diagnosis and verification may proceed. At most one renewed
full required-lane run is allowed after a concrete measured fix; it is not an
allowance for another unmodified retry. Renewed full-lane runs consumed: **1/1** (finished; runtime gate failed).
The earlier stop remains the fallback if that run fails. No CPU claim or roadmap
completion has been advanced by this authorization.

## Concrete optimization and focused evidence

Regular-file SHA calls are batched through the existing native tool, retaining
identical hash bytes and the original portable fallback. The checker self-test
now compares both paths against the original per-file definition on clean and
dirty fixture trees with unusual names, modes, symlinks, deletion, and ignored
files, and verifies newline-path refusal.

The purity mutation runner checks the unchanged core once, then runs every
self-contained plant through the same full two-target detector in its own root.
All 13 plant reports are byte-identical to the pre-change reports; the benign
plant still produces the expected failing control. A deliberately impure baseline
also fails with `mutations.baseline`. No persistent object cache, new dependency,
removed detector layer, or concurrency change was introduced.

Focused same-environment timings: tree hash 0.86 → 0.07 s, checker self-test
22.85 → 8.74 s, purity mutation suite 22.70 → 5.81 s. Timing/output files are in
`build/runner-optimization/`. Full-lane performance is still unproven at this point.

The single approved post-fix run used the ordinary `scripts/lane-budget.sh --plan 02-10` command, without mode or ceiling overrides. Its full output is saved to `build/runner-optimization/approved-lane.log`. No tracked files changed while it ran.

## Approved post-fix run — stopped again

Run `20261110T191830Z-74849` completed **35/35 required checks and 35 controls**
with functional PASS, but the unchanged runtime gate failed:

- `real=165.24`, `load1=7.38`, `ncpu=18`, `mode=idle`, `ceiling=150`, `verdict=over`.
- Slowest rows: `identity-determinism` 30 s, `core-mutants` 17 s, `core-tests` 16 s,
  `check-rights` 12 s, `checker-selftest` 11 s.
- Relative to the preceding 207.87 s run, observed wall time was 42.63 s lower;
  both were idle-mode runs, but background load differed, so this is not a
  controlled attribution of the entire improvement to the code changes.
- The focused equal-workload comparisons establish the hashing and repeated-build
  reductions separately. Hash-contract regressions and all existing lane controls
  passed in the approved run.

The one renewed full-lane allowance is exhausted. No retry, ceiling change,
concurrency expansion, later CPU plan, or plan completion follows from this result.
The recommendation is to inspect the remaining identity/setup cost before any
new run is authorized; the two independent relocated builds must retain their
separate outputs and stale-artifact checks. The owner is the next decision actor.
No action is needed merely to keep this stop in force.
