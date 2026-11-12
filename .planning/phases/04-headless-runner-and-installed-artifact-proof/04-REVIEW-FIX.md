---
phase: 04-headless-runner-and-installed-artifact-proof
fixed_at: 2026-11-12T19:37:07Z
review_path: .planning/phases/04-headless-runner-and-installed-artifact-proof/04-REVIEW.md
iteration: 3
findings_in_scope: 2
fixed: 2
skipped: 0
status: all_fixed
---

# Phase 04: Code Review Fix Report

**Fixed at:** 2026-11-12T19:37:07Z  
**Source review:** `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-REVIEW.md`  
**Iteration:** 3

**Summary:**
- Findings in scope: 2
- Fixed: 2
- Skipped: 0

## Fixed Issues

### CR-05: Runtime helpers still execute from the mutable checkout

**Files modified:** `scripts/phase4-runtime.sh`  
**Commit:** `7f2e4f8`  
**Status:** fixed: requires human verification  
**Applied fix:** Revalidate the active runtime snapshot immediately before invoking the lane-budget helper and before sourcing the timeout/run-row helper; both now execute from absolute snapshot paths. The synthetic snapshot control mutates the checkout helper copies and confirms the snapshot helper copies are used. Existing runtime authority, artifact bindings, output, timeouts, and stop policy remain intact.

### WR-02: Throughput report validation accepts contradictory or malformed fields

**Files modified:** `scripts/phase4-runtime.sh`  
**Commit:** `f41bed2`  
**Status:** fixed: requires human verification  
**Applied fix:** Require exactly 32 throughput fields and exactly one occurrence of every required key, including the metric and timing scope; compare the parsed elapsed-seconds value directly with the value derived from elapsed nanoseconds. Require exactly one progress, video, and audio digest, each with a recognized name, 64 hexadecimal characters, and the existing repeatability annotation. Synthetic controls reject duplicated fields, malformed digests, conflicting elapsed-seconds values, and elapsed-seconds values that disagree with elapsed nanoseconds.

## Verification

All checks ran in the **main checkout**, as `.planning/config.json` sets `workflow.use_worktrees=false`.

- `/bin/bash -n scripts/phase4-runtime.sh` passed.
- `/bin/bash scripts/phase4-runtime.sh --approval-check` passed, including the mutated-checkout-helper and malformed/duplicate/conflicting report controls.
- `/bin/bash checks/check-rights.sh --history` passed.
- `/bin/bash checks/rights-detectors.sh` passed.
- `git diff --check` passed.
- `--run-required`, `--run-throughput`, the canonical lane, and performance samples were not run. Runtime-window authority and the existing stop policy were not changed.

## Follow-up review findings resolved after the three-pass automatic cap

The final independent review found three additional runtime-gate issues. They
were corrected before Plan 08 validation continued:

- **CR-05, mutable tree helper before snapshot:** Check the candidate commit and
  clean worktree using Git before creating a runtime snapshot. The snapshot's
  `tree-hash.sh` is run only after this check. The synthetic control plants an
  executable in the mutable checkout helper path and confirms it is not invoked.
- **CR-06, incomplete throughput schema:** The validator and positive synthetic
  report now require all 32 fields emitted by the runner, including
  `throughput.metric` and `throughput.timing_scope`.
- **CR-07, symlinked evidence outputs:** The actual `begin_window` gate rejects
  symlinked evidence directories and output files before creating a runtime
  lock or consumption receipt. Synthetic controls verify outside sentinel files
  remain unchanged.

The final independent review closed these runtime blockers. It retained one
informational maintainability suggestion to split the long replay orchestration;
that suggestion is outside this plan's critical/warning fix scope. After these
changes, `--approval-check`, `--plan-check`, the throughput arithmetic and
negative controls, inventory lint, Bash 3.2 compatibility, rights history and
detector controls, and `git diff --check` passed. No runtime lane or performance
sample ran.

---

_Fixed: 2026-11-12T19:37:07Z_  
_Fixer: the agent (gsd-code-fixer)_  
_Iteration: 3_
