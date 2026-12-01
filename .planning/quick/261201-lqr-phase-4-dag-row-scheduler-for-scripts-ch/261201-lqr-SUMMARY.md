---
phase: quick-261201-lqr
plan: 01
subsystem: canonical-check-runner
tags: [scheduler, dag, bash32, check.sh, phase4-unblock, run-05]
requires:
  - docs/decisions/phase4-owner-batch-2026-12-01.md (Q1, Q4)
provides:
  - scripts/check.sh worker-pool DAG row scheduler (--workers default 3, --dag)
  - checks/dag.tsv weights and audited edges, enforced by checks/inventory-lint.sh
  - scripts/tests/serial-golden.sh and scripts/tests/dag-scheduler.sh (run on demand, not inventory rows)
  - RUN-05 re-run recorded (determinism control only)
affects: [scripts/check.sh, scripts/lib/run-row.sh, scripts/lib/identity-runs.sh, checks/inventory-lint.sh, checks/checker-selftest.sh]
tech-stack:
  added: []
  patterns: [per-row job subshell with own marker/pid/watchdog, single-writer results.tsv, reorder buffer for console, list scheduling with weight cap]
key-files:
  created: [checks/dag.tsv, scripts/lib/dag.awk, scripts/tests/serial-golden.sh, scripts/tests/dag-scheduler.sh]
  modified: [scripts/check.sh, scripts/lib/run-row.sh, scripts/lib/identity-runs.sh, checks/inventory-lint.sh, checks/checker-selftest.sh, scripts/tests/dag-sim.py, docs/checks.md, .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md, .planning/REQUIREMENTS.md, .planning/STATE.md]
decisions:
  - "Declaration lives in checks/dag.tsv (not new inventory columns); scheduled and measured rows are weight 4 (exclusive); blocked rows use the single grammar E_BLOCKED:<first finished not-passed dependency id>"
  - "At exactly one row in flight the parent blocks on wait for that job instead of polling, so --workers 1 adds no 0.1s latency"
  - "State files are keyed by inventory index, not by row id, so duplicate ids (a golden scenario) cannot collide"
metrics:
  duration: "about 3h (start time not recorded)"
  completed: 2026-12-01
status: complete
commits: 3
plan_head_before: dfbb9e5667cd81576626d6b59c69542022825261
plan_head_after: 6ee0fcf4253cd793a7c56eb4ff5ee8498a6095f8
actuals:
  tokens: 23000
  tasks: 3
  commits: 3
---

# Phase quick-261201-lqr Plan 01: DAG row scheduler Summary

Worker-pool DAG scheduler in `scripts/check.sh` (default 3 workers, global cap 4 build jobs, audited `checks/dag.tsv`), with `--workers 1` proven byte-identical to the old serial runner and blocked dependents reported as counted failures. The Q4 RUN-05 re-run is recorded. Nothing was measured on the real lane; all lane-time figures below are simulations.

## Commits (all by this task; docs artifacts SUMMARY.md and STATE.md are left for the orchestrator)

| Task | Commit | Content |
|------|--------|---------|
| 1 (tracer) | 359e607 | golden capture taken from the unchanged runner first; per-row state, job subshells, worker slots, ordered console; default still 1; golden compare byte-identical |
| 2 | 6689128 | dag.awk, dag.tsv, inventory-lint dag assertions and control cases, gating, weight cap, E_BLOCKED, CMAKE_BUILD_PARALLEL_LEVEL export, identity-runs and checker-selftest pinned to --workers 1, dag-sim --weights, dag-scheduler.sh structural cases; default flipped to 3 as the last edit |
| 3 | 6ee0fcf | process-level cases (timeout under 3 workers, kill-all cancel TERM/INT, usage, harness control, real-rows), docs/checks.md, 04-RUNTIME.md, REQUIREMENTS.md |

STATE.md was edited (RUN-05 bullet, Q1 bullet, Current Execution Outcome sentence) but not committed, per the constraints.

## Simulated lane time (SIMULATION, not a measurement)

`dag-scheduler.sh sim-report`: logged durations of build/evidence/phase4-runtime-9038d34eca83/required.log, final checks/dag.tsv weights and edges.

| workers | simulated wall s |
|---------|------------------|
| 1 | 396 |
| 2 | 284 |
| 3 | 245 |
| 4 | 238 |

This is NOT soft-pedalled: 245 s at 3 workers is above the owner-quoted 207-222 s (that figure weighted only four rows) and above the 240 s loaded target, so the 240 s loaded target is NOT met at 3 workers in simulation, and the 150 s idle target is missed at every worker count. The planning-time estimate was 252 s at 3 and 238 s at 4; the final figures differ slightly (245 and 238) because the final edge set and weights are the audited ones. The owner's ceiling is the 4-job cap, not the estimate; no weight was lowered to improve the number, no target or timeout changed. Final weights: 4 for core-mutants, core-purity-mutations, build-relocate, core-tests, audio-observer, s0-replay, runner-output; 2 for identity-determinism; 1 for every other required row; 4 for the seven scheduled and measured rows.

Added-edge cost versus the owner-quoted shape: the five core-tests edges (shared core-tests-build directory) plus weight 4 on core-tests, audio-observer, s0-replay and runner-output moved the 3-worker figure from about 222 s to 245 s.

## What was validated

- `--workers 1` equals the old serial runner byte for byte on 7 golden scenarios (mixed outcome classes, all-pass, stale and ghost records, empty lane, scheduled lane, SIGTERM, SIGINT). Capture predates every edit of scripts/check.sh and scripts/lib/run-row.sh. Compare also run after the default flip.
- `scripts/tests/dag-scheduler.sh`: cycle, missing/bad weight/bad edge declarations (exit 3, nothing created, nothing run), blocked dependents with `E_BLOCKED:p` and `E_BLOCKED:d1` cascade, ordered console and results, producer record visible before dependent starts, worker cap, weight cap and exclusive weight 4, nested-caller fallback (NOTE; explicit `--workers 3` without `--dag` exits 2), CMAKE_BUILD_PARALLEL_LEVEL export (3 at three workers, unset at one), default concurrency, `--workers 1` never reads a dag file, timeout of a TERM-ignoring descendant under 3 workers while other rows keep their timeouts, kill-all cancel on TERM (143) and INT (130) with descendants dead and a never-started dependent printing nothing, `--workers` argument errors, and the `--control` that exits 1.
- `real-rows` (NON-QUALIFYING, scratch inventory of 27 real rows incl. core-mutants, s0-replay, runner-output, audio-observer, claim-check, identity-validate): both `--workers 1` (172 s) and `--workers 3` (129 s) exit 0, no RECONCILE line, no E_BLOCKED, results.tsv rows identical row for row and in inventory order, no fallback producer re-run (receipt and diag-l0.bin mtimes, `reusing installed package` line present). Wall times are informational and cover only a subset.
- inventory-lint plain and `--control` (first token still `inventory.removed-without-tombstone`, exit 1), bash32-compat, checker-selftest, claim-lint (plain and corpus), check-rights --history, dag-sim --selftest.
- The real `checks/identity-determinism.sh` row standalone (scratch work dir) passes (63 identical keys) and its `--control` exits 1; this proves the nested mini lanes run with `--workers 1` and never preflight the real dag.
- Protected files byte-unchanged: .github, scripts/phase4-runtime.sh, docs/decisions/G5-hosting.md, checks/inventory.tsv, checks/inventory.ids, checks/lane-budget.tsv, 04-HANDOFF.md.

## NOT validated

- No required-lane run on checks/inventory.tsv, no measured lane wall time, no throughput or hosted run, no behaviour under load, no `scripts/phase4-runtime.sh` run mode (only the read-only `--plan`, once, after the code commits, to read field names).
- Edges for writers the grep audit could not see, and direct clang compiles and nested helpers that the weight does not cap.
- Scheduled and measured rows were not exercised under the scheduler (weight 4, not audited).
- The 42-row real lane under three workers was never run in full; `real-rows` covers 27 rows at 129 s vs 172 s only.
- `--workers 1` has the identical output but runs the new job-subshell machinery; the 0.1 s poll latency does not apply at one worker because the parent blocks on `wait` when exactly one row is in flight (scenario b wall 0.6 s total).

## Caller audit (all callers of scripts/check.sh)

| Caller | Disposition |
|--------|-------------|
| scripts/lib/identity-runs.sh (used by checks/identity-determinism.sh, a REQUIRED row) | fixed: `--workers 1` on both nested runs; real row and control run and pass |
| checks/checker-selftest.sh | explicit `--workers 1` on all three runner invocations |
| tests/checks/identity-runs.sh | mock runner ignores extra args; passes inside checker-selftest |
| checks/measure-tracer.sh:212, scripts/lane-budget.sh:71, scripts/phase4-runtime.sh:1523 | unchanged; they time the canonical default, which is now 3 workers, so figures before and after the flip are not comparable (documented in docs/checks.md Lane duration log) |
| checks/ci-workflow.sh | command string only, unchanged |

## Write-set audit highlights

shared `core-tests-build`: six rows call coretests_build (rm -rf and rebuild unless the stamp matches); the five others now depend on core-tests. Fallback re-runs inside s0-replay, runner-output and audio-observer rewrite fixtures, consumer-build and prefix-moved, so those three rows plus core-tests are weight 4 (exclusive). consumer-build double writer audio-observer / consumer-ctest: audio-observer exclusive, consumer-ctest never rebuilds in the lane. `purity` directory: core-purity, facade-imports and wasm-core-object write distinct names. Residual risk listed in the dag.tsv header.

## Deviations from Plan

None that changed scope. Notes: (1) state files are keyed by inventory index rather than sanitised row id, because the golden scenario with duplicate ids would collide; (2) the parent blocks on `wait` when exactly one row is in flight, avoiding polling latency at `--workers 1`; (3) the final simulated 3-worker figure is 245 s, not the planning-time 252 s.

## Known Stubs

None.

## Threat Flags

None beyond the plan's register (the scheduler adds no network surface). T-lqr-08 mitigation (nested callers) is exercised by the real identity-determinism run.

## Frozen-candidate facts for the owner's one-line lane approval

These must be re-read after the orchestrator's docs commit; the values here are from the working tree after commit 6ee0fcf, with STATE.md modified and this directory untracked (worktree=dirty), so the final HEAD and tree hash will differ.

- HEAD at the end of this task: 6ee0fcf4253cd793a7c56eb4ff5ee8498a6095f8 (code; the orchestrator's docs commit will advance it).
- `scripts/tree-hash.sh` right now: 6a39a5bddf7694d30bf3439cb7485ffe2636d04a82d844b15ee8b9514fc7b20b worktree=dirty (not citable).
- Exact command: `/bin/bash scripts/check.sh --lane required --require-clean` (now default 3 workers; unchanged text in scripts/phase4-runtime.sh, so the approval-record `required_command` check still matches).
- Approval-record fields (read-only `phase4-runtime.sh --plan`, format `xkq-phase4-runtime-proposal-v1`): source_commit, source_tree_sha256, worktree, package_manifest_sha256, source_identity_sha256, installed_runner_sha256, installed_library_sha256, installed_header_sha256, package_source_commit, package_source_tree_sha256, profile=s0-ntsc-lorom, profile_sha256, content_sha256, recording_sha256, expectation_sha256, build_id, compiler, cmake_version, target, flags_sha256, requested_master_clocks=100000, seed, input_event, output_mode, timing_scope, local_required_command, local_required_runs=1, throughput_command, throughput_samples=3, throughput_warmups=0, throughput_timeout_each_seconds=60, throughput_timeout_total_seconds=180, hosted_runs=0, idle_target_seconds=150, loaded_target_seconds=240, maximum_build_jobs=4, run_failure_policy, host_os, host_arch, host_model, host_cpu_count, host_uptime_snapshot, evidence_path.
- Package prerequisites MUST be regenerated: the plan output shows `package_source_commit=4e6a5e26ac4952d0f139f17855d2504abd5304ad` and `package_source_tree_sha256=ed2168274e6978d65b092de973a8c29af4a1100777657e5264215c3e97e9fb2b`, bound to a previous candidate, and `proposal_status=incomplete` with the binding_note "commit/tree and installed package/workload hashes must agree before owner window approval". They were not regenerated here (not authorised).
- Expectation to set with the owner: the simulation says the lane lands near 245 s at 3 workers, which would miss the 240 s loaded target; that is a prediction, not a measurement.

## Self-Check: PASSED

Created files exist (checks/dag.tsv, scripts/lib/dag.awk, scripts/tests/serial-golden.sh, scripts/tests/dag-scheduler.sh); commits 359e607, 6689128 and 6ee0fcf are ancestors of HEAD; protected-file diff is empty; all verify chains in Tasks 1 to 3 passed.
