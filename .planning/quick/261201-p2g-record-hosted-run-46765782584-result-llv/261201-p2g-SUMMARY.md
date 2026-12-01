---
phase: quick-261201-p2g
plan: 01
status: complete
requirements: [FND-05, FND-06]
commits: 2
---

# Quick 261201-p2g: Record hosted run 46765782584 result

Docs-only record of the single approved hosted run: conclusion failure, step `Install the pinned LLVM 21 bottle` failed (`Invalid tap name: '/users'`), required lane never started.

- Evidence check (detached H2 worktree): `FAIL-REASON: ci.evidence.job-not-success`, rc 1.
- No hosted lane wall time was measured; FND-05 and FND-06 stay Pending.
- `hosted_consumed=yes`; `--authority-check` now exits 1 with `ci.authority.runtime-window-consumed` (expected; checker unchanged).
- Homebrew mechanism recorded as likely, unconfirmed.
- claim-lint, inventory-lint, selftest exit 0. No GitHub write, push, enable, dispatch or rerun; Actions false, runs 1.
- required.yml, checks/ci-workflow.sh, G5-hosting.md unchanged.
- Commit 1: f0e07b9.

## Correction

The "Homebrew mechanism" statement stays. The bottle-download claim in the p2g PLAN and in the earlier docs was wrong: the log shows no bottle checksum line and 0.87 s between the formula check and the error. See quick 261201-pgn.

## Deviations

None.

## Self-Check: PASSED
