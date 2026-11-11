---
phase: 03-s0-vertical-slice
fixed_at: 2026-11-11T21:32:54Z
source_verification: .planning/phases/03-s0-vertical-slice/03-REVIEW-FIX-VERIFICATION.md
finding: WR-01 zero-null control gap
commit: e7f627dd5dd6e8b47226adb151275696f6111083
status: fixed
---

# Phase 03: WR-01 Control Repair

## Change

The replay now fails if the requested `zero-null` mutation never reaches a zero-sample chunk. Before calling `expect_audio_chunk`, it verifies that the mutation was applied and that the actual observer arguments are `data == NULL`, `len == 0`, and `samples == 0`. It prints `AUDIO-OBSERVED zero-null data=NULL bytes=0 samples=0 accepted=1` only after that observer call succeeds. The shell control requires exactly one marker, in addition to the successful assertions and zero-chunk evidence.

Commit: `e7f627dd5dd6e8b47226adb151275696f6111083` (`fix(03): verify zero-null observer control is applied`).

## Evidence

Focused S0 replay and control logs are retained at `build/check/wr01-control-fix/`:

- `source-identity.txt` records the commands, baseline commit `73c05574d3a7bb3030130734d647b98c98512e43`, and exact precommit source tree identity `2f2276c9c82247eb90925d23efe2c38b2c694bbbff65806adff8cf14173a3452` (`worktree=dirty`). The built consumer reports the matching build ID `2f2276c9c82247eb`.
- `s0-replay.log` records the focused S0 replay pass (`RUNNER_EXIT=0`) and one observer-accepted marker.
- `s0-replay-control.log` records the control run, one marker, and its expected exit 1 with first reason `s0.assertions`.

`bash -n checks/s0-replay.sh`, `git diff --check`, `inventory-lint.sh`, and `check-rights.sh --history` passed. The history scan reported 351 files, 820 blobs, and four exact false-positive dispositions. These checks ran in the main checkout with `workflow.use_worktrees=false`. The full required lane and scheduled vector/mutant sweeps were not run.

---

_Fixer: the agent (gsd-code-fixer)_
