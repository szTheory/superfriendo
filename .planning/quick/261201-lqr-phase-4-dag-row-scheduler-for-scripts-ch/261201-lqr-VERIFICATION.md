---
phase: quick-261201-lqr
verified: 2026-12-01T21:35:00Z
status: passed
score: 12/12 must-haves verified
covered_files:
  - .planning/quick/261201-lqr-phase-4-dag-row-scheduler-for-scripts-ch/261201-lqr-PLAN.md
  - .planning/quick/261201-lqr-phase-4-dag-row-scheduler-for-scripts-ch/261201-lqr-SUMMARY.md
  - checks/dag.tsv
  - scripts/check.sh
  - scripts/lib/dag.awk
  - scripts/lib/run-row.sh
covered_digest: "v4:sha256:666069dc3eae317cbd6f144cb34a1153ebff7003da7b761a0f3906ac6a960382"
behavior_unverified: 0
gaps: []
warnings:
  - "abort_rows/start_row: R_STATE=1 is set before R_PID is assigned (R_PID initialised to 0); a signal in that window would `kill -TERM 0` the runner's own process group"
  - "on_exit runs abort_rows on normal exit and signals the stale pgid and watchdog pid of every finished row (pid-reuse hazard, low probability)"
  - "real-rows scratch comparison covered 27 of 42 required rows; the other 15 (core-purity family, identity-determinism, cpu-tables-repro and similar) are concurrency-audited statically only"
---

# Quick 261201-lqr: DAG row scheduler verification

**Goal:** Q1 DAG row scheduler for scripts/check.sh (owner batch 2026-12-01) plus RUN-05 bookkeeping.
**Status:** passed, with three low-severity warnings. No BLOCKER and no FAILED truth.
**Hard stops honoured:** `--lane required` was never run on checks/inventory.tsv, scripts/phase4-runtime.sh was never run, there was no throughput or hosted run, and no tracked file was edited. build/check holds only an old ci-workflow dir from 15:22, before the commits. All my scratch output is under the scratchpad. Every script ran under /bin/bash.

## Truths

| # | Truth | Status | Evidence |
|---|-------|--------|----------|
| 1 | `--workers 1` is byte-identical to the pre-change runner | VERIFIED | Independent probe, not the executor's golden. I extracted dfbb9e5 and HEAD with `git archive` into scratch git repos. I ran both against a 24-line scratch inventory in the `required` and `scheduled` lanes, covering PASS, a FAIL-REASON token, E_FAILED, E_ENV, E_SKIPPED (text and rc 77), E_CRASH, E_TIMEOUT with a descendant, control passed, wrong reason, wrong exit and missing, retired rows, E_MISSING, a bad timeout and a row id with a space. Console (normalised), stderr, results.tsv, work/ tree and every log were identical, and exit codes matched (3 and 0). The only diff was the SLOWEST tie order for 0s/1s durations, which is timing noise. `serial-golden.sh compare` also passes (7 scenarios). Exit codes and no dag read are asserted by the `default-and-serial` and `export` cases. |
| 2 | `--workers N` default 3, `--dag`, non-default inventory fallback or exit 2 | VERIFIED | check.sh lines 21-48 plus the `nested` and `workers-arg` cases. |
| 3 | Weights are real build parallelism and CMAKE_BUILD_PARALLEL_LEVEL equals the weight | VERIFIED | My own probe: 12 independent rows with weights 1,2,3,1,2,4,1,2,4,1,3,1 at 3 and 4 workers. Every row saw L equal to its weight and there were no mismatches. Peak weight was 4 and peak rows 3. checks/dag.tsv weights match the plan (build-relocate, core-mutants, core-purity-mutations, core-tests, audio-observer, s0-replay and runner-output at 4; identity-determinism at 2). |
| 4 | Per-row state is per-row | VERIFIED | Parallel arrays keyed by inventory index. Each row has its own `$STATE/$i.mark`, `.pid` and `.res`, plus its own job subshell, watchdog and CHILD/WD (row_job). run_row takes MARKFILE and PIDFILE. |
| 5 | results.tsv has a single writer, producer records are visible before dependents start, inventory-order rewrite | VERIFIED | `record()` is called only from the parent (finish_row, block_row, cancel). The rewrite is in inventory order, with RUN-COMPLETE appended after. Cases `order` and `producer` pass. My probe's results.tsv was in inventory order. |
| 6 | E_BLOCKED is never silent | VERIFIED | My probe (A fails, B blocked by A, C blocked by B, E blocked by C, F times out and blocks G, H E_MISSING blocks I). Every dependent printed `FAIL x 0s E_BLOCKED:<first not-passed dep>` and got a FAIL record with exit 1. The cascade worked, unrelated D passed, the exit code was 3 (reconcile E_MISSING) and counts were honest (1/9). |
| 7 | dag.tsv covers all 42 required rows and lint enforces it | VERIFIED | All 42 rows are declared, no ids are missing, and every edge in scripts/tests/dag-sim.edges.tsv (wildcards expanded) is present. `inventory-lint.sh` passes. `--control` exits 1 with `inventory.removed-without-tombstone`. dag.awk has no gawk-only features. |
| 8 | Nested callers audited | VERIFIED | identity-runs.sh passes `--workers 1` on both mini runs, and checker-selftest passes it on all three runner invocations. lane-budget, measure-tracer and phase4-runtime keep the canonical default. phase4-runtime sets the global MARK, and run_row still falls back to it (`mark=${4:-${MARK:-}}`). libfuturo-spike.sh runs a scratch copy, not this runner. I did not run identity-determinism (heavy builds), so this is verified by diff and review only. |
| 9 | Negative controls exist and pass | VERIFIED | I re-ran `dag-scheduler.sh` (all 13 non-real-rows cases ok, including timeout3 with a TERM-ignoring descendant, cancel-term and cancel-int with descendants gone). `--control` exits 1 as it must. `sim-report` runs. bash32-compat passes. `dag-sim.py --selftest` ok. |
| 10 | Protected files unchanged | VERIFIED | `git diff dfbb9e5 HEAD` over .github, scripts/phase4-runtime.sh, docs/decisions/G5-hosting.md, checks/inventory.tsv, checks/inventory.ids, checks/lane-budget.tsv and 04-HANDOFF.md is empty. The 13 changed files are exactly the plan's set, and no timeout or target changed. |
| 11 | Simulated times reported without softening | VERIFIED | The sim-report I re-ran gives 396 / 284 / 245 / 238 s at 1-4 workers, matching the SUMMARY, docs/checks.md and STATE.md. All three say plainly that the 150s target is missed and the 240s loaded target is not met at 3 workers (simulation only). The plan's 252s planning figure was superseded by the final dag.tsv, and that is disclosed. |
| 12 | RUN-05 bookkeeping justified | VERIFIED | evidence.tsv at build/evidence/phase04-wasi-replay/run.2w6ORD/evidence/ has `native_exit_status=0` and `wasi_exit_status=0`. Four native/WASI digest pairs are equal (progress, video, audio, streams), and the same recording `frame-red.xkqr` and profile `s0-ntsc-lorom` were used. Source commit is dfbb9e5, and nothing in the file mentions a browser. REQUIREMENTS.md (`[x]`, Complete) and 04-RUNTIME.md and STATE.md describe it as `determinism_control_only`. Q4 scope is respected: no lane window is claimed and FND-06 is not claimed. |

## Warnings (not blockers)

1. **PID 0 window in start_row/abort_rows (scripts/check.sh).** `start_row` sets `R_STATE[i]=1` before the job is forked and assigns `R_PID[i]=$!` afterward, and `R_PID` starts at 0. A TERM/INT/HUP trap that runs between those two statements makes `abort_rows` execute `kill -TERM 0` and `kill -KILL 0`, which signal the runner's whole process group, including a piped `tee`. The window is microseconds and the group is dying anyway, but the fix is cheap: guard on `R_PID[i] -gt 0`, or set state after the pid.
2. **Stale pgid sweep on normal exit.** `on_exit` always calls `abort_rows`. For finished rows (state 2) it re-reads `$STATE/$i.pid` and sends `kill -KILL -- -GROUP` and `kill_tree WATCHDOG` to ids that may have been recycled by unrelated processes after a long lane. Pid wraparound within a roughly 4-minute lane is unlikely, and a hit would need a group leader at the same pid. Limiting the sweep to rows with a live pid or to abnormal exits would remove the risk.
3. **real-rows coverage.** The 27-row NON-QUALIFYING comparison (27/27 PASS at `--workers 1` and `3`, no E_BLOCKED, no fallback re-run, identical results) did not exercise 15 required rows concurrently. Their weights and edges rest on the static write-set audit in checks/dag.tsv, which itself names the residual (direct clang compiles and nested helpers are not capped). The first real lane window will be the first true test.

Minor and informational: .planning/STATE.md is modified but uncommitted, and the task directory is untracked. The orchestrator is presumably committing both.

## Behavioral spot-checks run

| Behavior | Result |
|----------|--------|
| old vs new `--workers 1`, 24-row outcome-class matrix, 2 lanes | identical except the SLOWEST ordering of timing ties |
| `--workers 3` blocked cascade, timeout, E_MISSING | correct E_BLOCKED grammar, order and counts |
| weight cap and CMAKE export, 12 rows, workers 3 and 4 | max weight 4, level equals weight |
| dag-scheduler.sh (all fast cases), `--control`, sim-report | pass, control fails as required |
| serial-golden compare, inventory-lint (+control), bash32-compat, dag-sim selftest | pass |

## Verdict

The phase goal is achieved. The scheduler, `--workers 1` byte-identity, E_BLOCKED, the cap, kill-all cancel and timeouts all hold under independent probing. The protected files are untouched and the RUN-05 evidence supports its bookkeeping. The three warnings should be considered for a follow-up hardening patch but do not block.

_Verified: 2026-12-01_
_Verifier: Claude (gsd-verifier)_
