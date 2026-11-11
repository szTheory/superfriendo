---
phase: 03-s0-vertical-slice
plan: "07"
subsystem: emulator-core
tags: [c17, snes, scheduler, framebuffer, headless-consumer]
requires:
  - phase: 03-06
    provides: canonical S0 machine, source-built guest diagnostics, installed headless replay
provides:
  - bounded S0 beam and frame events on the canonical master-clock timeline
  - public forced-blank frame copy-out with dimensions, field, region and actual frame interval
  - C3 candidate decision supported by original diagnostic event traces
affects: [03-08, 03-09, 03-10, 03-11]
actuals:
  tokens: 12150
  tasks: 2
  commits: 4
commits: 4
plan_head_before: 2f0ec27723cba6ac68f2b981210b7d3592567f97
plan_head_after: 9b6025bfff597e0e065a4f0bb0cef59208e6b0b9
tech-stack:
  added: []
  patterns:
    - bounded per-instance event catch-up with overflow preflight
    - field-wise serialization beyond the unchanged legacy state prefix
    - actual-clock progress and loss-free completed-frame pull/copy-out
key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/03-07-task2-red-evidence.json
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - c/core/sched.inc
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - include/xkq/xkq.h
    - c/facade/facade.c
    - consumer/replay.c
    - checks/s0-replay.sh
    - docs/decisions/phase3-timing.md
    - consumer/tests/contract.c
    - checks/mutants.tsv
key-decisions:
  - "For this candidate, close output frames at the line-261 to line-0 wrap; V-Blank start at line 224 does not close a frame."
  - "Derive the first output interval from the existing poweron-v1 phase; report later frame durations from actual event timestamps."
  - "Preserve instruction-atomic progress separately from the exact frame boundary timestamp."
  - "Keep the black forced-blank frame, non-interlaced field and NTSC region explicitly candidate-only; no hardware qualification is claimed."
patterns-established:
  - "S0 scheduled events use the canonical master clock, bounded catch-up and checked arithmetic before bus effects."
  - "Consumers advance from returned progress, hash every descriptor field, and read one completed frame at a time."
requirements-completed: [COR-05, PRF-01]
coverage:
  - id: D1
    description: "S0 line, V-Blank and frame events publish one guest-independent forced-blank frame, including the initial partial interval."
    requirement: MAC-02
    verification:
      - kind: unit
        ref: "/bin/bash checks/core-tests.sh — 120 cases including frame thresholds, duration, guest modes and overflow"
        status: pass
    human_judgment: false
  - id: D2
    description: "The installed consumer receives every completed frame with dimensions, field, region, byte length and actual frame clocks while L0 remains compatible."
    requirement: COR-05
    verification:
      - kind: integration
        ref: "/bin/bash checks/s0-replay.sh and /bin/bash checks/l0-replay.sh"
        status: pass
      - kind: integration
        ref: "/bin/bash checks/facade-imports.sh"
        status: pass
    human_judgment: false
  - id: D3
    description: "The C3 model choice and its source-diagnostic trace distinguish V-Blank from frame wrap without claiming hardware timing."
    requirement: PRF-01
    verification:
      - kind: unit
        ref: "tests/core/core_tests.c#s0.guest-pass source trace and docs/decisions/phase3-timing.md"
        status: pass
      - kind: integration
        ref: "/bin/bash checks/s0-profile.sh — profile remains candidate and G4 remains open"
        status: pass
    human_judgment: false
duration: 40m
started: "2026-11-11T04:07:36-05:00"
completed_at: "2026-11-11T04:47:51-05:00"
completed: "2026-11-11"
status: complete
---

# Phase 3 Plan 07: Candidate S0 frame scheduling and consumer metadata Summary

**A bounded S0 beam scheduler now publishes black 256×224 frames with candidate boundary timing, field and region metadata, and actual frame intervals through the installed consumer.**

## Performance

- **Duration:** approximately 40 minutes, measured from the first plan commit to summary creation.
- **Started:** 2026-11-11 04:07:36 EST (first recorded plan commit; preparatory inspection preceded it).
- **Completed:** 2026-11-11 04:47:51 EST.
- **Tasks:** 2/2.
- **Files changed by the task commits:** 14.

## Accomplishments

- Added bounded line, V-Blank and line-261-to-0 frame events to the existing S0 scheduler. Guest loops, WAI and STP reach frame boundaries; the first frame is independent of guest verdict writes.
- Added a zero-filled forced-blank framebuffer, serialized frame/beam state after the unchanged legacy prefix, and public frame progress with actual frame-boundary duration.
- Exposed video width, height, stride, format, non-interlaced field, candidate NTSC region and frame clocks through the facade. The installed runner copies frames idempotently and advances from actual returned progress.
- Recorded the C3 diagnostic result as a deterministic candidate-model observation. V-Blank leaves `frame_id=0`; wrap closes frame 1 at the exact event timestamp despite CPU instruction overshoot.
- Kept legacy flat and L0 contracts intact, including descriptor numeric value zero and digest compatibility.

## Task Commits

Each task was committed atomically, with TDD RED and GREEN separated:

1. **Task 1 RED:** `71dee41` — `test(03-07): add failing S0 frame boundary assertion`.
2. **Task 1 GREEN:** `b34d77a` — `feat(03-07): add S0 beam and frame scheduler`.
3. **Task 2 RED:** `0763eec` — `test(03-07): add failing installed frame observation`.
4. **Task 2 GREEN:** `9b6025b` — `feat(03-07): expose timed S0 frames to the consumer`.

## RED / GREEN Evidence

- Task 1 RED: `03-07-task1-red-evidence.json` records the pre-implementation S0 run returning at clock 98,802 instead of the independently computed first wrap at 98,801. The target assertion failed semantically, and the core frame test passed after the scheduler change.
- Task 2 RED: `03-07-task2-red-evidence.json` records the installed xkq-replay failing `s0.first-frame` after it advanced the source-built guest to requested end 100,000. The guest verdict passed, but progress and copied video both remained zero. `gsd_run check tdd-red-evidence` classified the complete TAP report as `RED_EVIDENCE_OK`.
- Task 2 GREEN: the same installed-frame TAP test now passes and reports frame 1 at event clock 98,801. Final progress at clock 100,012 includes instruction-atomic overshoot; the frame descriptor retains the exact 98,801-clock interval.

Independent arithmetic for recording seed `0123456789abcdef` uses the existing `poweron-v1` tag-3 formula: the word is `0x7b76646ff306009f`, so `phase0 = word mod 357368 = 258567`. The candidate field length is `1364 × 262 = 357368`; therefore the first partial interval is `357368 − 258567 = 98801`, and requested end 100,000 crosses it by 1,199 clocks. The later full interval ends at 456,169 and is 357,368 clocks.

## Verification

- `CMAKE_BUILD_PARALLEL_LEVEL=4 CHECK_OUT=build/check/plan03-07-task1-final /bin/bash checks/core-tests.sh && /bin/bash checks/cpu-vectors.sh --set mini && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` — pass. The inventory matched 120 cases; all were run, with no skips. The mini vector set passed 24 vectors. Core purity and the import-free WASM object checks passed.
- The tracer post-commit rerun of the same Task 1 command passed.
- `CHECK_OUT=build/check/plan03-07-task2-green /bin/bash checks/s0-replay.sh` — pass. The short recording produced zero frames. The two-frame recording copied 98,801-clock and 357,368-clock intervals with descriptors `256×224`, stride 512, format 1, field 0, region 1 and 114,688 bytes.
- `CHECK_OUT=build/check/plan03-07-task2-green /bin/bash checks/s0-replay.sh --frame-tap` — pass; the installed consumer reported one frame at the first wrap.
- `CHECK_OUT=build/check/plan03-07-task2-green /bin/bash checks/l0-replay.sh` — pass, including 20 hand-derived assertions and the existing three digests.
- `CHECK_OUT=build/check/plan03-07-task2-green /bin/bash checks/facade-imports.sh` — pass.
- `CHECK_OUT=build/check/plan03-07-task2-green /bin/bash checks/s0-profile.sh` — pass; the profile remains candidate and G4 remains open.
- `CHECK_OUT=build/check/plan03-07-mutants-rerun /bin/bash checks/core-mutants.sh` — all 14 mutants were detected by exactly their declared cases, with at most four workers. The new loop/frame overshoot test also detects `bus-double-charge`, so that exact expected set was updated.
- `CHECK_OUT=build/check/plan03-07-mutants-rerun /bin/bash checks/core-mutants.sh --control` — expected control failure observed: `none` survived and the harness emitted `FAIL-REASON: mutants.survived`.
- Fresh generated S0 fixture verification reported five outputs and a verified source ledger.

## Files Created or Modified

- `c/core/sys.h`, `c/core/sys.c`, `c/core/sched.inc` — candidate beam/frame state and event scheduling.
- `tests/core/core_tests.c`, `checks/core-tests.expected` — timing thresholds, frame duration, guest modes, continuation, source-diagnostic trace and overflow assertions.
- `include/xkq/xkq.h`, `c/facade/facade.c` — public field/region/duration semantics and frame copy-out.
- `consumer/replay.c`, `checks/s0-replay.sh`, `consumer/tests/contract.c` — installed-runner frame collection, buffer contract controls and L0 descriptor compatibility.
- `checks/mutants.tsv` — exact expected case set for the bus double-charge mutant after new coverage.
- `docs/decisions/phase3-timing.md` — C3 candidate choice and source-diagnostic evidence.
- `.planning/phases/03-s0-vertical-slice/03-07-task1-red-evidence.json`, `.planning/phases/03-s0-vertical-slice/03-07-task2-red-evidence.json` — machine-checked TDD evidence.

## Decisions Made

- Output-frame completion occurs at the candidate line-261 to line-0 wrap. V-Blank begins at line 224 but does not close a frame.
- The first interval runs from the power-on phase epoch to the first wrap. Later frame durations are the difference between actual wrap timestamps.
- Public progress can include bounded instruction overshoot; video metadata reports the exact frame-boundary interval.
- No short line, interlaced field, alternating duration or skipped clock is modeled. Those omissions are assumptions, not hardware claims.

## Deviations from Plan

**1. [Rule 3 - Auto-fix blocking issue] Updated the exact bus double-charge mutant expectation.**

- **Found during:** Task 1 mutant verification.
- **Issue:** The new `s0.frame-guest-modes` case detected `bus-double-charge`, so the mutant harness rejected the stale hand-derived case set.
- **Fix:** Added `s0.frame-guest-modes` to that one mutant's exact expectation; reran all 14 mutants and confirmed each exact case set, then confirmed the `none` control still fails as designed.
- **Files modified:** `checks/mutants.tsv`.
- **Verification:** `checks/core-mutants.sh` and `checks/core-mutants.sh --control` with `CMAKE_BUILD_PARALLEL_LEVEL=4`.

**2. [Rule 3 - Auto-fix blocking issue] Updated the existing L0 descriptor contract after replacing `reserved` with `region`.**

- **Found during:** Task 2 facade integration.
- **Issue:** Existing L0 consumer contract assertions referenced the replaced experimental `reserved` field.
- **Fix:** Updated those assertions to require `XKQ_VIDEO_REGION_NONE` (numeric zero), preserving L0 behavior and digest values.
- **Files modified:** `consumer/tests/contract.c`.
- **Verification:** S0 replay and L0 replay both passed.

**Total deviations:** 2 narrow verification/compatibility updates. The planned scheduler, facade, runner, and timing scope is complete.

## Scope and Limits

The public frame currently contains black forced-blank pixels by design; this plan establishes frame ownership and timing before PPU rendering. It does not implement the full PPU or audio path, establish hardware accuracy, or close the Phase 3 G4 owner gate. The profile remains candidate-only, with `profile_scoped_claims=none`.

MAC-02 remains globally pending: this plan verifies its frame/timeline portion, while the required NMI/IRQ and basic DMA behavior is still planned in 03-08 and 03-10. COR-05 remains complete. PRF-01 is complete because the readable profile record contains the required fields and `checks/s0-profile.sh` passed; that check did not confirm G4.

## Self-Check: PASSED

- Summary and both RED evidence files exist.
- Task commits `71dee41`, `b34d77a`, `0763eec` and `9b6025b` are ancestors of HEAD.
- `git diff --check` passed.
