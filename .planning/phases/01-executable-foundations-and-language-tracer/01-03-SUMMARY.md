---
phase: 01-executable-foundations-and-language-tracer
plan: 03
subsystem: verification-harness
tags: [bash32, check-runner, inventory, negative-controls, reconciliation]
requires: []
provides:
  - "scripts/check.sh canonical command (bash 3.2) with lanes, controls, records, reconciliation"
  - "checks/inventory.tsv single inventory (3 required rows, 4 planned rows)"
  - "checker-selftest, bash32-compat, inventory-lint required rows"
  - "docs/checks.md row contract, exit codes, reason codes, CI forward-compat rules"
affects: [every later plan that registers a check row]
tech-stack:
  added: []
  patterns: ["runner-owned records with RUN-COMPLETE sentinel", "control inside the row judged by exit 1 plus FAIL-REASON token", "background child + watchdog + marker-file timeout"]
key-files:
  created:
    - scripts/check.sh
    - scripts/tree-hash.sh
    - scripts/lib/reconcile.awk
    - scripts/lib/run-row.sh
    - checks/inventory.tsv
    - checks/checker-selftest.sh
    - checks/bash32-compat.sh
    - checks/inventory-lint.sh
    - docs/checks.md
  modified: []
key-decisions:
  - "run-row.sh is sourced (not executed) so the runner's trap can kill the live child tree"
  - "Empty lane, blank no-control reason and missing control are failures (E_MISSING lane=NAME, E_CONTROL_MISSING), never a pass"
  - "results.tsv has no header line; the sentinel is the last line"
  - "worktree= reads dirty until plan 01-01 git-ignores build/ (D-23: no exclusion list added here)"
status: complete
metrics:
  duration: "about 35 min"
  completed: 2026-11-09
actuals:
  tokens: 8900
  tasks: 3
  commits: 3
plan_head_before: 8560d5a7827716fda826eea7feaacde347baa21b
plan_head_after: 85e633c7c4536f0de659c0afbd46c593edb8ef32
---

# Phase 1 Plan 03: Canonical check command Summary

One bash 3.2 command, `scripts/check.sh`, runs exactly the inventoried rows of a lane with per-row negative controls, writes its own records, and reconciles them so a missing, skipped, cancelled, stale or timed-out check always fails with a reason code.

## What was built

- **Task 1 (tracer, ca2d517):** `scripts/check.sh` (181 lines, ceiling 300), `scripts/tree-hash.sh` (source_tree_sha256 over working-tree bytes, `worktree=clean|dirty`), `scripts/lib/run-row.sh` (background child, `wait`, watchdog with marker file, process-tree kill), `scripts/lib/reconcile.awk` (E_MISSING, E_DUPLICATE, E_UNLISTED, E_STALE, E_ORPHAN), `checks/bash32-compat.sh` (shebang, `/bin/bash -n`, bash-4 construct scan that passes its own source, planted-offender control) and the first inventory row. `scripts/check.sh --lane required` passed with its control end to end on the first run.
- **Task 2 (d26286d):** `checks/checker-selftest.sh` drives the real runner through `--inventory/--checks-dir/--out` on synthetic inventories: 21 `CASE` lines, all ok. Covers all-pass plus sentinel and record columns, removed script, unregistered script, skip via 77 and via `SKIPPED`, SIGTERM mid-run (143 and `INCOMPLETE` within 3 s), timeout, duplicate id, stale record, extra record, control exit 0 / exit 2 / wrong token, env failure, blank `no-control:`, crash, plain `FAIL-REASON` token, planned lane line, empty lane. `--control` asserts a wrong expectation and exits 1 with `selftest.case-mismatch`. Registered as the first required row.
- **Task 3 (85e633c):** `checks/inventory-lint.sh` (schema, control rules, tombstone rule against `git show HEAD:`; `--baseline` and `--control`), four planned rows (fuzz-recording-parser, miri-facade, perf-throughput, wasm-digest), `docs/checks.md` with the Exit codes, Lanes, Reason codes and CI forward-compatibility (G5 open) sections.

## Verification

- `scripts/check.sh --lane required` exits 0: `CHECK RESULT: PASS (3/3 required, 3 controls, lane=required)`; rows in order checker-selftest, bash32-compat, inventory-lint; 4 `NOT RUN BY THIS COMMAND (lane=planned)` lines; results.tsv ends `RUN-COMPLETE required=3 passed=3`.
- `scripts/check.sh --bogus` exits 2; an unregistered `checks/zz-orphan.sh` made the run exit 3 with `RECONCILE E_ORPHAN zz-orphan.sh` (file removed afterwards).
- Controls: `bash32-compat.sh --control`, `checker-selftest.sh --control`, `inventory-lint.sh --control` each exit 1 with their expected token.
- `scripts/tree-hash.sh` prints 64 hex plus `worktree=`; two consecutive runs on an unchanged tree were identical.
- inventory-lint probed by hand against 11 malformed rows (columns, id, lane, rung, timeout, cmd, control, why, duplicate); each produced its token.

## Deviations from Plan

### Auto-fixed / additions

**1. [Rule 2 - Missing critical functionality] E_CONTROL_MISSING reason code**
- **Issue:** the plan's reason list has no code for a required row with an empty control or `no-control:` with a blank reason, but FND-02 forbids a row passing without its control.
- **Fix:** the runner fails such a row with `E_CONTROL_MISSING` (the selftest case `no-control-blank` asserts it, and `docs/checks.md` lists it). Inventory-lint rejects the same input at lint time.
- **Commits:** ca2d517, d26286d, 85e633c

**2. [Rule 2 - Missing critical functionality] Empty lane fails**
- **Issue:** a lane with zero rows would print `CHECK RESULT: PASS (0/0 ...)`, a silent pass.
- **Fix:** reconciliation reports `RECONCILE E_MISSING lane=NAME` (exit 3). Selftest case `empty-lane`.
- **Commit:** ca2d517

**3. [Rule 2 - Safety] Out-dir wipe guard**
- **Issue:** the runner wipes `--out`; a wrong value could delete the repository.
- **Fix:** refuses any out dir that contains the repository root or is `/`.
- **Commit:** ca2d517

**4. [Interpretation] run-row.sh is sourced, results.tsv has no header**
- run-row.sh defines `run_row`/`kill_tree` and is sourced by check.sh so the runner's trap owns the child pid. results.tsv carries data lines plus the sentinel only, so readers such as claim-check (plan 01-11) can match `$2`/`$3` without skipping a header.

**5. [Interpretation] Standalone defaults**
- The three check scripts here default `CHECK_OUT` only (the contract's second default, `CHECK_BUILD_ID` via tree-hash, is documented in docs/checks.md for scripts that consume it); none of these three reads a build id, and a tree hash per standalone run would only add cost.

None of these changes a locked decision (D-09..D-14, D-23).

## Notes for later plans

- `build/` is not git-ignored yet (plan 01-01 owns `.gitignore` in this wave), so `worktree=` and the tree hash include `build/` files and read `dirty` here; no exclusion list was added (D-23). The runner computes the hash right after wiping the out dir. Re-check tree-hash stability after 01-01 merges.
- The runner prints an extra first line `check run=... lane=... tree=... worktree=...` and a `SLOWEST:` line; the last line is always `CHECK RESULT:`.
- Selftest takes about 7 to 9 s (21 nested runner invocations, each computing the tree hash, plus the timeout and SIGTERM cases); watch it as the tree grows.
- Plan 01-12 mini-runs rely on E_ORPHAN scanning only top-level `CHECKS_DIR/*.sh` and on references from any row's `cmd` or `control_cmd`; that is what the reconcile awk does.
- A deleted inventory tombstone fails inventory-lint like any removed id, by design.

## Known Stubs

None. Planned-lane rows have `cmd` `-` by design (fuzz, Miri, perf, wasm-digest) and are tracked by D-13, not stubs.

## Threat Flags

None beyond the plan's threat model. T-01-05 (only `cmd`/`control_cmd` evaluated, all expansions quoted), T-01-06 (runner-owned records, E_STALE/E_UNLISTED/E_DUPLICATE) and T-01-07 (watchdog timeout, trap kills the child tree) are implemented and exercised by the selftest.

## Self-Check: PASSED

- Files present: scripts/check.sh, scripts/tree-hash.sh, scripts/lib/reconcile.awk, scripts/lib/run-row.sh, checks/inventory.tsv, checks/checker-selftest.sh, checks/bash32-compat.sh, checks/inventory-lint.sh, docs/checks.md.
- Commits present on the branch: ca2d517, d26286d, 85e633c. STATE.md and ROADMAP.md were not modified.
