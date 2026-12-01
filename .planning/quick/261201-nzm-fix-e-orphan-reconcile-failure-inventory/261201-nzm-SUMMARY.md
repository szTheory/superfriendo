---
phase: quick-261201-nzm
plan: 01
subsystem: checks
status: complete
commits: 2
plan_head_before: c7e1097b78e0
plan_head_after: 01a454f6c93f27b3b9199d7b73c252cb3e958ed6
actuals:
  tasks: 3
  commits: 2
key-files:
  modified: [checks/inventory.tsv, checks/inventory.ids, checks/dag.tsv, docs/checks.md, .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md, .planning/STATE.md]
  created: [scripts/tests/lane-accounting.sh]
---

# Quick 261201-nzm: E_ORPHAN inventory fix Summary

Three scheduled inventory rows (package-manifest, installed-runner, ci-workflow) now reference the three orphan scripts, and a no-execution reconcile preflight proves it.

## Commits
- b1cc515: rows, ids, dag rows, docs, scripts/tests/lane-accounting.sh (Tasks 1 and 2)
- 01a454f: 04-RUNTIME.md consumed-window section (Task 3)
- STATE.md edited but left uncommitted for the orchestrator, as instructed.

## Results
- Required lane still exactly 42 rows; inventory diff adds only 3 scheduled 8-column lines; no existing row changed.
- inventory-lint passes; `--control` exits 1.
- Rows use `no-control:` (no script has a failing control mode), rung L0, plain `/bin/bash checks/ID.sh --selftest`. Timeouts: package-manifest 300, installed-runner 600 (floor), ci-workflow 120.
- Measured standalone `--selftest` times (single runs, scratch CHECK_OUT, loaded shared machine): package-manifest 16s, ci-workflow 5s, installed-runner 11s. All exit 0.
- lane-accounting.sh: positive (42 required rows, zero reconcile lines), negative-orphan-fake, negative-orphan-stripped-ref, negative-missing all ok; `--control` exits 1 with `FAIL-REASON: lane-accounting.orphan`.
- Pre-fix preflight: reconcile over `git show HEAD:checks/inventory.tsv` with synthetic all-PASS results reports exactly 3 orphans: ci-workflow.sh, installed-runner.sh, package-manifest.sh. Post-fix: 0.
- dag-scheduler.sh fast cases: all ok.
- Re-confirmed from run-required.out before recording: 83.19s real, load 42.85, 18 CPUs, mode loaded, ceiling 240, verdict ok; consumption row `exit=3,budget_exit=1,identity_exit=0`; run 20261201T221355Z-22343, tree 8ff458d74b6b6c0e.

## Deviations
None. Docs wording: the E_ORPHAN reason-code row now says any lane clears it.

## Not validated
- No lane, phase4-runtime, throughput, hosted or GitHub action was run. The new scheduled rows have not been run through `check.sh --lane scheduled` (only each script standalone). Row behavior under the runner's exported env and under a loaded host is unmeasured. No qualification claimed. The candidate moved; a new one must be frozen before any window request.
