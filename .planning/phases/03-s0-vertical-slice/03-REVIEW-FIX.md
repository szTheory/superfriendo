---
phase: 03-s0-vertical-slice
fixed_at: 2026-11-11T21:16:39Z
review_path: .planning/phases/03-s0-vertical-slice/03-REVIEW.md
iteration: 1
findings_in_scope: 1
fixed: 1
skipped: 0
status: all_fixed
---

# Phase 03: Code Review Fix Report

**Fixed at:** 2026-11-11T21:16:39Z  
**Source review:** `.planning/phases/03-s0-vertical-slice/03-REVIEW.md`  
**Iteration:** 1

**Summary:**
- Findings in scope: 1
- Fixed: 1
- Skipped: 0

## Fixed Issues

### WR-01: Malformed audio chunks still inflate expectation totals

**Files modified:** `consumer/expect.c`, `consumer/expect.h`, `consumer/replay.c`, `checks/l0-replay.sh`, `checks/s0-replay.sh`, `checks/inventory.tsv`, `docs/checks.md`
**Commit:** `b6f3dfc`
**Status:** fixed: requires human verification
**Applied fix:** The expectation observer now checks stereo channels, S16LE-stereo format, non-null data when bytes are present, and exact sample-count/payload length before decoding or recording a chunk. It compares the sample count with `len / 4` and rejects partial frames without multiplying an untrusted count. Replay aborts on malformed observations before updating chunk totals or printing digests. L0 runner regressions inject bad channels, format, truncation, extra payload and the maximum descriptor sample count; S0 also verifies that a valid zero-sample chunk accepts a NULL payload.

**Baseline reproducer:** Calling the actual `expect_audio_chunk()` with one channel, one sample and four payload bytes printed `ASSERT-OK claimed-total` and `ASSERT-OK claimed-chunk` for assertions on `audio.samples_total` and `audio.f0.samples`.

**Verification:** Build and focused checks ran in the main checkout (`workflow.use_worktrees=false`), not an isolated worktree. `build-relocate.sh` and its ASan/UBSan smoke passed; `bash -n` and `git diff --check` passed; `inventory-lint.sh` passed; `check-rights.sh --history` passed (349 files, 813 blobs, four exact false-positive dispositions). `l0-replay.sh` and `l0-controls.sh` passed. Their `--control` modes were captured and checked for their declared first failure results (`l0.assertions` and `controls.no-failure`). `s0-replay.sh` passed, including the zero-length NULL-payload check. `s0-replay.sh --control` completed its controls and exited 1 with its expected final `s0.assertions` result. The full required lane and scheduled vector/mutant sweeps were not run in this fix pass.

---

_Fixed: 2026-11-11T21:16:39Z_  
_Fixer: the agent (gsd-code-fixer)_  
_Iteration: 1_
