---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "04"
subsystem: testing
tags: [audio-observer, s16le, consumer, scope]
requires:
  - phase: 04
    provides: installed runner, production audio expectation parser and S0 counted-silence contract
provides:
  - Original changing stereo signal and negative controls through the production observer
  - Accountable observer-only RUN-04 interpretation bound to the unchanged S0 profile
affects: [phase-04-wasi-replay, phase-07-audio]
actuals:
  tokens: 7645
  tasks: 3
  commits: 5
tech-stack:
  added: []
  patterns: [Synthetic signals exercise the production observer without changing machine output]
key-files:
  created: [consumer/tests/audio-observer.c, checks/audio-observer.sh]
  modified: [consumer/CMakeLists.txt, consumer/expect.c, checks/inventory.tsv, checks/inventory.ids, docs/checks.md, docs/decisions/phase4-audio-scope.md]
key-decisions:
  - "Phase 4 audio coverage is observer-only; S0 stays counted silence and machine waveform work remains in Phase 7."
patterns-established:
  - "Use original synthetic S16LE samples to test observer behavior independently from machine audio generation."
requirements-completed: [RUN-04, RUN-03]
coverage:
  - id: D1
    description: "Production audio observer distinguishes a changing stereo signal from silence, stuck samples, absent chunks and malformed input."
    requirement: RUN-04
    verification:
      - kind: integration
        ref: "/bin/bash checks/audio-observer.sh --selftest"
        status: pass
      - kind: other
        ref: "/bin/bash checks/inventory-lint.sh"
        status: pass
      - kind: other
        ref: "/bin/bash checks/check-rights.sh --history"
        status: pass
    human_judgment: false
  - id: D2
    description: "Observer-only scope is bound to the actual owner decision and unchanged counted-silence profile."
    requirement: RUN-03
    verification:
      - kind: other
        ref: "/bin/bash checks/audio-observer.sh --scope-record-check"
        status: pass
    human_judgment: false
duration: not recorded (resumed from checkpoint)
completed: 2026-11-12
status: complete
---

# Phase 4 Plan 4: Audio Observer Controls Summary

The production observer now has original signal controls, and the actual owner decision limits Phase 4 audio evidence to observation while S0 remains intentionally silent.

## Performance

- **Duration:** Not recorded; resumed from an owner-approved checkpoint.
- **Started:** 2026-11-12 (original start time unavailable).
- **Completed:** 2026-11-12.
- **Tasks:** 3.
- **Files modified:** 8 plan deliverables.

## Accomplishments

- Exercised `expect_audio_chunk` and `expect_evaluate` with a hand-authored alternating stereo S16LE signal and independently calculated expectations.
- Added 16 named cases covering the changing signal, equal-count silence, constant samples, missing chunks, null and malformed descriptors, alignment, truncation, count mismatches, zero-length input, overflow and repeated indexes. The evaluator-bypass control detects a bypass.
- Recorded the owner's actual observer-only interpretation and validated it against the unchanged `s0-ntsc-lorom` profile. S0 audio remains counted silence; machine waveform implementation and evidence remain Phase 7 work.

## Task Commits

1. **Task 1: Exercise a real nonzero synthetic signal** — `a2767c3` (test).
2. **Task 2: Add malformed signal controls and inventory** — `38ab7c3`, `1c3f22d` (test/fix).
3. **Task 3: Record the bounded RUN-04 interpretation** — `ebef518` (decision record).

**Plan metadata:** this summary commit.

## Files Created/Modified

- `consumer/tests/audio-observer.c` — original signal and malformed-input cases against the production observer.
- `checks/audio-observer.sh` — focused build, controls, scope-record validation and required-check wrapper.
- `consumer/CMakeLists.txt`, `consumer/expect.c` — non-installed test target and ordered-chunk assertion support.
- `checks/inventory.tsv`, `checks/inventory.ids`, `docs/checks.md` — accountable inventory and check documentation.
- `docs/decisions/phase4-audio-scope.md` — actual owner response and observer-only scope boundary.

## Decisions Made

- The owner selected observer-only Phase 4 signal coverage. The test detects broken audio assertions but does not claim the machine produces a waveform. The S0 profile and its counted-silence behavior are unchanged.

## Deviations from Plan

None. Work resumed from the already-approved owner decision; it was not asked again.

## Verification Results

- `/bin/bash checks/audio-observer.sh --selftest` — passed all 16 cases; clean signal passed and silence, stuck, missing, malformed and overflow controls were attributed as expected. Evaluator-bypass control was detected.
- `/bin/bash checks/inventory-lint.sh` — passed.
- `/bin/bash checks/check-rights.sh --history` — passed; four exact historical false-positive dispositions reviewed and 400 current files / 970 blobs scanned.
- `/bin/bash checks/audio-observer.sh --scope-record-check` — passed; the actual owner scope record is bound to the unchanged counted-silence model.

These checks establish observer behavior and decision-record consistency only. They do not test S0 waveform generation, SPC700/S-DSP behavior, protected IPL execution, or audio/hardware accuracy.

## Issues Encountered

None for this plan. Phase 7 still owns machine waveform implementation and evidence.

## Next Phase Readiness

Plan 04-05 is ready to resume. Its exact SDK archive and project-local acquisition scope were approved separately; archive notice inspection must complete before SDK installation is promoted or SDK tools run.

## Self-Check: PASSED

All three plan tasks are complete, the actual owner decision is validated, required controls pass, and no machine audio claim was added.
