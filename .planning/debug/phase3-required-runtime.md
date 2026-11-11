---
status: investigating
trigger: "Phase 3 preapproval correctness passes, loaded runtime gate fails"
trigger_origin: tool-observed preapproval result
created: 2026-11-11T22:04:15.151641+00:00
updated: 2026-11-11T22:04:15.151641+00:00
goal: find_root_cause_only
---

## Current Focus

hypothesis: Host contention and avoidable per-process setup may dominate the measured runtime.
next_action: Gather bounded stage/process evidence; compare repeated compilation and Git-blob startup hypotheses without a whole-lane retry.
reasoning_checkpoint: Preserve 39 rows/controls, fourteen mutants plus none, process isolation, four jobs, 150/240 ceilings and all retry stops.

## Symptoms

expected: Exact committed candidate passes all required checks and the same-log 150s idle / 240s loaded budget.
actual: Clean eadd786 candidate passes 39/39 rows and 39 controls; same-log real319.13s is over loaded240s.
error: BUDGET plan=03-14 real=319.13 load1=51.00 ncpu=18 mode=loaded ceiling=240 verdict=over.
timeline: Pre-review bcc1ad9 passed228.03s loaded at load27.57; earlier270.89s attempt failed correctness and runtime. Review-fixed eadd786 now passes correctness but costs319.13s under much higher host load. Seven nonplanning consumer/check/doc paths changed; core, fixture, profile, rights and mutant semantics unchanged.
repro: /usr/bin/time -p /bin/bash /tmp/superfriendo-phase03-final-regression.sh > build/lane-budget/03-preapproval.log 2>&1; parse that SAME log using scripts/lane-budget.sh --plan03-14 --from-log. The whole-lane repro is measured and currently stopped from further retries; use bounded focused stage experiments for diagnosis.

## Evidence

- build/lane-budget/03-preapproval.log: run20261111T215310Z-35116, clean eadd786f3d818d60313f6c79735c88340e9f269e, 39rows/controls PASS; REGRESSION_GATE_EXIT0; real319.13 user114.80 sys146.72.
- Same-log parser: loaded51.00 /18CPUs, ceiling240, over. Slowest core-mutants56s, check-rights44s, ledger25s, core-tests18s, checker-selftest17s.
- System process-name/CPU read only: heavy virtualization executable, other host work; no authority to stop it. Observed cmake/parent exited before attribution; no proved abandoned project process found. No processes changed, no foreground activation.
- Current core-mutants starts a new binary for each of139cases per mutant, compiles common hosted tests for every mutant, all14mutations target .inc implementation files (not sys.h). Cases use _Noreturn exit1, so naive all-in-one process batching would change failure isolation and exact-set detection; preserve that contract.
- Rights history batch-checks types but uses one git cat-file blob process plus membership grep per historic blob; potential process-startup target, not yet a measured root cause.

## Ranked hypotheses and predictions

1. Host contention causes broad slowdown: same immutable-workload stages grow across rows, with no attributable project leftovers. Do not stop unrelated work or invent a host-readiness gate.
2. Redundant mutant compilation contributes avoidable time: sharing only immutable hosted test/vector objects within ONE current run could reduce compile stages while keeping each mutated core, case process and exact detector set independent. Measure compile share before any patch; no persistent cache, changed includes, altered compile flags or skipped baseline.
3. Per-blob Git processes dominate rights cost: bounded same-input extraction comparison predicts batched object read cuts process overhead without changing blob/path/line/literal or detector behavior. Security-sensitive change would require complete detector verification/review; diagnosis only now.

## Authority and constraints

Phase approval includes scoped diagnosis/reversible fixes and focused tests. This session is DIAGNOSE ONLY: no implementation edits, no threshold/retry renewal, no dependency/cache/concurrency additions. No further whole required/scheduled/vector/mutant sweeps; at most bounded focused stage/none-control experiments for actual timings, background four jobs. Do not kill unrelated processes, take focus, change host settings, wait on a new readiness heuristic or request routine acknowledgements. Return concrete root cause/proposal and evidence; parent decides implementation scope and any material owner question.

## Resolution

root_cause: pending
fix: not applied
verification: correctness PASS; runtime budget FAIL
files_changed: none in diagnosis
