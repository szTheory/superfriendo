---
phase: 02-65c816-cpu-and-bus-contract
fixed_at: 2026-11-10
review_path: .planning/phases/02-65c816-cpu-and-bus-contract/02-REVIEW.md
iteration: 1
findings_in_scope: 4
fixed: 0
skipped: 4
status: none_fixed
---

# Phase 02: Code Review Fix Report

**Fixed at:** 2026-11-10
**Source review:** `.planning/phases/02-65c816-cpu-and-bus-contract/02-REVIEW.md`
**Iteration:** 1

**Summary:**
- Findings in scope: 4
- Fixed and committed: 0
- Skipped after the authorized stop: 4

No source changes were committed. The edits listed below remain uncommitted in the main checkout. The focused core cases passed against an intermediate clock ceiling, but the ceiling was refined afterward and the final core source was not revalidated. The tree-hash post-fix regression failed, so work stopped as authorized. No full or scheduled gates ran.

## Parent reconciliation after the stop

The preceding paragraph describes the fixer handoff. The parent has now saved the complete proposed changes in [02-REVIEW-FIX-PENDING.patch](02-REVIEW-FIX-PENDING.patch) and restored the source files to their committed versions. The checkout therefore does not contain active unvalidated implementation edits. The patch also corrects the oracle mismatch by appending the fixed LF suffix to the independently obtained Git target bytes, clarifies the u64 clock wording, and updates the claim guide. No runtime command or retry was run after the failure. These additional edits are prepared, not verified fixes.

Patch SHA-256: `389c7a3ce3b6e6bdb29f63400a9e7f3f522ac5dba5f8214369bf8ac4c23e2650`. Both reverse application against the edited checkout and `git apply --check` against the restored source succeeded. This establishes patch applicability, not correctness. The patch covers eleven source/test/documentation paths, including `claims/RUNGS.md`.

The scheduled refresh, idle-budget measurement and final clean-tree gate allowances were not used. Their execution is stopped by the focused post-fix failure. The recommended next action is owner authorization to apply this patch, run one focused validation of its final contents, then use the remaining scheduled/quiet-idle/final-gate sequence only on success. Preserve all existing caps and stop again on failure.

## Skipped Issues

### CR-01: An accepted hold can wrap the master clock

**File:** `c/core/bus.inc:249-252`
**Reason:** Bus changes were made to refuse out-of-range holds, preflight time additions and raise a sticky time-range fault. Focused cases passed before the final clock ceiling changed from `2^62 + 12` to the u64 limit. No core rebuild or test was run after that refinement, so this finding is not counted as fixed. No commit was made.
**RED evidence:** `/private/tmp/superfriendo-reviewfix-core/tests/core/xkq-core-tests case bus.clock-refusal --root /Users/jon/projects/superfriendo` exited 1 against the old code: `s->fault != 0u` failed.
**Intermediate GREEN evidence:** The same command exited 0 after the implementation but before the final ceiling refinement.

### WR-01: Long stalls are truncated in each trace record

**File:** `c/core/bus.inc:163-167`
**Reason:** The attempted implementation keeps the trace at 24 bytes and rejects stalls larger than `UINT32_MAX`; `bus.stall-width` passed at the intermediate ceiling. The final core source was not rebuilt or tested after the clock ceiling refinement. No commit was made.
**RED evidence:** `/private/tmp/superfriendo-reviewfix-core/tests/core/xkq-core-tests case bus.stall-width --root /Users/jon/projects/superfriendo` exited 1 against the old code because a hold larger than `UINT32_MAX` was accepted.
**Intermediate GREEN evidence:** The same command exited 0 after the implementation but before the final ceiling refinement. It also checked rejection of an oversized injected length and that a `UINT32_MAX` stall is recorded exactly.

### WR-02: Symlink target hashing drops trailing newline bytes

**File:** `scripts/tree-hash.sh:32-34`
**Reason:** The production expression was changed to hash the `readlink` stream, and the regression oracle now reads exact symlink bytes from Git blobs. The focused post-fix regression failed at the first clean comparison because the oracle hashes the raw Git blob while `readlink` contributes its own final LF to the production hash stream. Work stopped without another edit or retry. No commit was made.
**RED evidence:** Before changing the production script, `/bin/bash tests/checks/tree-hash.sh` exited 1 at the comparison after `tree-hash.symlink-target-no-newline`; the old command substitution collapsed the target with a trailing newline.
**Post-fix evidence:** `/bin/bash tests/checks/tree-hash.sh` exited 1 immediately at the first clean reference-vs-batch comparison (output: `reference ... /batch differ: char 1, line 1`).

### IN-01: The rung guide describes a stale claim set

**File:** `claims/RUNGS.md:6-7`
**Reason:** The claim guide was not edited before the post-fix tree-hash failure stopped the work. No commit was made.

## Focused Validation Record

The sanitizer build was configured and built in `/private/tmp/superfriendo-reviewfix-core` from the main checkout. Both commands exited 0 before the final clock ceiling refinement:

```text
cmake -S /Users/jon/projects/superfriendo -B /private/tmp/superfriendo-reviewfix-core -DXKQ_BUILD_TESTS=ON -DXKQ_SANITIZE=ON
cmake --build /private/tmp/superfriendo-reviewfix-core --target xkq-core-tests --parallel 4
```

Intermediate focused GREEN commands (each exited 0, before the final clock ceiling refinement):

```text
/private/tmp/superfriendo-reviewfix-core/tests/core/xkq-core-tests case bus.stall-width --root /Users/jon/projects/superfriendo
/private/tmp/superfriendo-reviewfix-core/tests/core/xkq-core-tests case bus.clock-refusal --root /Users/jon/projects/superfriendo
/private/tmp/superfriendo-reviewfix-core/tests/core/xkq-core-tests case sched.inject-time-refusal --root /Users/jon/projects/superfriendo
/private/tmp/superfriendo-reviewfix-core/tests/core/xkq-core-tests case sched.inject-mid-instruction --root /Users/jon/projects/superfriendo
/private/tmp/superfriendo-reviewfix-core/tests/core/xkq-core-tests case sched.stall-a --root /Users/jon/projects/superfriendo
```

The first three RED commands and exact failure lines are recorded under CR-01 and WR-01. `sched.inject-time-refusal` also exited 1 against the old code because no time-range fault was raised for the near-u64 injection.

The rung-guide prose edit was **not** made. Worktree use was disabled by project config, so all edits were made in the main checkout. The following source and regression files are uncommitted and unvalidated as a complete fix set: `c/core/bus.inc`, `c/core/cpu_exec.inc`, `c/core/sched.inc`, `c/core/sys.h`, `checks/core-tests.expected`, `tests/core/core_tests.c`, `docs/adr/0002-bus-contract.md`, `docs/adr/0003-scheduler-and-stall-seam.md`, `scripts/tree-hash.sh`, and `tests/checks/tree-hash.sh`.

---

_Stopped: 2026-11-10_
_Fixer: the agent (gsd-code-fixer)_
_Iteration: 1_
