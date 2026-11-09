# The canonical check command

`scripts/check.sh` is the one local command that runs the project's required checks.
It reads one inventory, `checks/inventory.tsv`, runs exactly the rows of one lane in
file order, runs each row's negative control, writes the records itself, and compares
inventory against records so that a missing, skipped, cancelled or timed-out check
shows up as a failure with a reason code instead of a quiet pass.

It is plain `/bin/bash` 3.2 (stock macOS), awk, sort and git. It knows nothing about the
implementation language, so it still runs when a build is broken. No network is used
inside a check; toolchain acquisition is a separate bootstrap step, and a missing
tool on a required row is exit 2 with a message naming the install command, never a skip.

## Running it

```
scripts/check.sh                       # lane=required
scripts/check.sh --lane scheduled
scripts/check.sh --inventory PATH --checks-dir DIR --out DIR   # test seam, see below
```

Stdout is one `PASS|FAIL id Ns` line per row of the lane (a `FAIL` line ends with its
reason code and is followed by the last lines of the row's log), `RECONCILE REASON id`
lines for inventory violations, a `SLOWEST:` line, and last

```
CHECK RESULT: PASS|FAIL (P/N required, M controls, lane=L) run=RUN_ID
```

Rows in other lanes print `NOT RUN BY THIS COMMAND (lane=X): id [why]` so they stay
visible; `retired` rows are silent. Relative paths are relative to the repository root.

`--inventory`, `--checks-dir` and `--out` exist so the self-test can drive the real
runner against synthetic inventories. Normal use never sets them. The out directory is
wiped at the start of every run (the runner refuses one that contains the repository).

## Exit codes

| Code | Meaning |
|------|---------|
| 0 | Every row of the lane and its control passed, and reconciliation is clean |
| 1 | A check or a control failed (including skip, timeout, crash, bad control) |
| 2 | Environment or precondition: a missing tool, bad usage, no sha256 tool |
| 3 | Inventory or reconciliation violation (any `RECONCILE` line) |
| 129, 130, 143 | Cancelled by HUP, INT or TERM; `INCOMPLETE run=ID` is printed |

When several apply the order is: cancelled, then 3, then 2, then 1.

## Lanes

`required` is the fast path and the future CI job. `scheduled`, `measured` and
`owner-local` are run on request. `tracer-rust` holds the Rust language-tracer rows.
`planned` rows have `cmd` `-`, are never run, and exist so a failure class stays on
record (`fuzz-recording-parser`, `miri-facade`, `perf-throughput`, `wasm-digest`).
`retired` rows are tombstones for removed ids and are never run.

## The inventory

`checks/inventory.tsv` is the single source of truth. Columns, TAB separated, with a
header row and `#` comment lines:

| Column | Content |
|--------|---------|
| id | `[a-z0-9][a-z0-9-]*`, unique |
| lane | one of the lanes above |
| rung | `L0` to `L6`, the evidence kind this check produces |
| cmd | run as `/bin/bash -c "$cmd"` from the repo root; convention `/bin/bash checks/ID.sh [args]`; `-` only for planned and retired rows |
| timeout_s | positive integer; the row is killed at this limit |
| control_cmd | negative control, or `no-control: REASON` with a non-empty reason |
| control_reason | the token the control must report (a placeholder such as `-` for `no-control:` rows) |
| why | one sentence naming the failure class the row catches |

Only `cmd` and `control_cmd` are ever executed. `checks/inventory-lint.sh` checks the
schema and fails on an id that was removed since `HEAD` without a `retired` row; keep
tombstones in the file for good.

## The row contract

- Exit 0 passes. Exit 1 reports a defect and may print `FAIL-REASON: TOKEN [detail]`.
  Exit 2 is environment or precondition. Exit 77, or a stdout line `SKIPPED`, is a
  skip and fails the required lane. Any other code is a crash.
- The control runs only after the row passed. It must exit exactly 1 and print
  `FAIL-REASON: TOKEN` with TOKEN equal to `control_reason`. TOKEN is the first word
  after `FAIL-REASON: `; the rest of the line is detail. Exit 0, 2, 3 or a wrong token fails
  the row.
- Environment exported to every row: `CHECK_RUN_ID`, `CHECK_LANE`, `CHECK_OUT`
  (`build/check/work`, a fixed path created empty at the start of a run),
  `CHECK_RESULTS` (results.tsv so far), `CHECK_INVENTORY`, `CHECK_TREE_SHA256`,
  `CHECK_BUILD_ID` (first 16 hex of the tree hash) and `LC_ALL=C`.
- A script run directly (`/bin/bash checks/ID.sh`) is for feedback only. A script that
  needs `CHECK_OUT` defaults it to `build/check/work`, and one that needs `CHECK_BUILD_ID`
  sets it from `scripts/tree-hash.sh` when unset. Evidence comes from `scripts/check.sh`.
- Helpers that are not checks live in `scripts/lib/`. Every top-level `checks/*.sh`
  must be referenced by a row's `cmd` or `control_cmd`, else `E_ORPHAN`.

## Record files

Under `build/check/RUN_ID/` (ignored by git, rebuilt every run; written by the runner only):

- `results.tsv`: columns `run_id id outcome exit reason start_s dur_s control_outcome`,
  one line per row in inventory order, then the sentinel `RUN-COMPLETE required=N passed=N`
  last. A run without the sentinel is incomplete.
- `timing.txt`: `id start_s dur_s` per row, kept apart from the records (1 s resolution).
- `reconcile.txt`: the `RECONCILE` lines of the run.
- `logs/ID.log` and `logs/ID.control.log`: row and control output.

`scripts/tree-hash.sh` prints `TREE_SHA256 worktree=clean|dirty`: the sha256 of sorted
`mode path content-sha256` lines over `git ls-files -z -c -o --exclude-standard`, read
from working-tree bytes with no other exclusion list. `build/` must be git-ignored for
the hash to be stable across a run; until it is, `worktree=` may read `dirty`.

## Reason codes

| Code | Meaning |
|------|---------|
| E_MISSING | a lane row has no record (script absent, or `cmd` is `-`), or the lane has no rows |
| E_SKIPPED | exit 77 or a `SKIPPED` line |
| E_CANCELLED | the run was signalled while the row ran |
| E_TIMEOUT | the row outlived `timeout_s` |
| E_DUPLICATE | an inventory id listed twice, or an id with two records |
| E_UNLISTED | a record whose id is not a row of the lane |
| E_STALE | a record carrying another run's id |
| E_ORPHAN | a `checks/*.sh` that no row references |
| E_ENV | the row exited 2: a tool or precondition is missing |
| E_FAILED | exit 1 without a `FAIL-REASON:` line (otherwise the token is the reason) |
| E_CRASH | any other exit code |
| E_CONTROL_PASSED | the control exited 0, like the passing check |
| E_CONTROL_WRONG_EXIT | the control exited something other than 1 |
| E_CONTROL_WRONG_REASON | the control exited 1 with a missing or different token |
| E_CONTROL_MISSING | the row has no control and no `no-control: REASON` |

## Self-test

`checks/checker-selftest.sh` is the first required row. It builds synthetic inventories
in a temp dir and drives the real runner entry point through `--inventory`,
`--checks-dir` and `--out`, asserting exit code and reason token for each failure class
above, plus SIGTERM mid-run and an all-pass positive case. Its control asserts a
deliberately wrong expectation. Named residual: mutating a copy of the runner to prove
the self-test fails is deferred.

## CI forward-compatibility (G5 open)

No CI is configured and the CI host decision (G5) is open. When CI arrives:

- The one required job runs `scripts/check.sh` with no path filter and no `if:`. A
  path-filtered workflow leaves a required check Pending, and an `if:`-skipped job
  reports success, so either would let a check disappear without a failure.
- CODEOWNERS and required-check configuration wait for G5.
- Add a job only for a distinct recurring failure class, and read each run's critical path.
