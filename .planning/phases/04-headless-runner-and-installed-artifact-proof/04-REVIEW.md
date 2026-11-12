---
phase: 04-headless-runner-and-installed-artifact-proof
reviewed: 2026-11-12T20:15:40Z
depth: standard
files_reviewed: 6
files_reviewed_list:
  - consumer/replay.c
  - consumer/expect.c
  - consumer/expect.h
  - scripts/phase4-runtime.sh
  - checks/perf-throughput.sh
  - checks/inventory.tsv
findings:
  critical: 0
  warning: 0
  info: 1
  total: 1
  necessity: 0
status: issues_found
---

# Phase 04: Code Review Report

**Reviewed:** 2026-11-12T20:15:40Z  
**Depth:** standard  
**Files Reviewed:** 6  
**Status:** issues_found

## Summary

Follow-up verification of the latest Plan 08 runtime-window corrections closed the two prior runtime-gate findings. `source_binding_ok` checks the candidate commit and clean worktree through Git before `create_runtime_snapshot` clones the candidate; the snapshot tree helper runs only after that binding check. The throughput emitter's 32 records are enforced by `sample_record_ok`, and the synthetic good fixture contains the matching metric and timing-scope fields. The evidence symlink controls now call `begin_window`, assert refusal before a runtime lock or consumption receipt is created, and verify the outside sentinel remains unchanged. The inventory's `throughput.runtime-control` reason matches `plan_check`'s expected row. The supplied `--approval-check` result passed; I did not rerun it. No real runtime lane, throughput sample, canonical check, or performance measurement was run. The earlier maintainability finding remains.

## Info

### IN-01: Replay lifecycle orchestration is too large to audit as one function

**Classification:** INFO  
**File:** consumer/replay.c:1517-2097, 2099-2456  
**Issue:** `run` spans roughly 580 lines and combines machine lifecycle, input scheduling, video/audio validation, output capture, assertion evaluation, and throughput timing. `main` is also several hundred lines and mixes argument parsing, package/input validation, execution, and report publication. This makes cleanup and report-schema changes difficult to verify consistently.  
**Fix:** Split the replay step/audio/video observers from lifecycle orchestration, and separate CLI parsing and throughput report emission into focused helpers with explicit inputs and cleanup ownership.

---

_Reviewed: 2026-11-12T20:15:40Z_  
_Reviewer: the agent (gsd-code-reviewer)_  
_Depth: standard_
