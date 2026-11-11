---
phase: 03-s0-vertical-slice
plan: "12"
subsystem: audio
tags: [snes, c17, rational-sample-count, silent-audio, s0]

requires:
  - phase: 03-10
    provides: [candidate frame timestamps, deterministic S0 execution]
  - phase: 03-11
    provides: [timestamped S0 input and installed replay]
provides:
  - Per-instance overflow-checked rational audio count and serialized phase.
  - S0 public progress and repeatable zero-filled stereo sample chunks.
  - Independent core and installed-consumer count checks with distinct audio controls.
affects: [03-13, MAC-05, audio-count-model, G4]

actuals:
  tokens: 17058
  tasks: 2
  commits: 3
plan_head_before: d7a02c8887344d6c11598d3e0a032db44cb9fffb
plan_head_after: 8a4333f2784931897f5a40042cbc8f14171b7c8d

tech-stack:
  added: []
  patterns:
    - Quotient/remainder sample counting on canonical master-clock event timestamps.
    - Independently authored integer oracles reconcile raw chunk totals with progress and frame boundaries.

key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/03-12-task1-red-evidence.json
    - .planning/phases/03-s0-vertical-slice/03-12-task2-red-public.json
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - c/facade/facade.c
    - consumer/replay.c
    - consumer/tests/contract.c
    - checks/core-tests.expected
    - checks/s0-replay.sh
    - include/xkq/xkq.h
    - docs/decisions/phase3-timing.md
    - docs/checks.md

key-decisions:
  - "Keep the candidate sample clock at epoch 0 with the explicit 4000/2684659 ratio and integer cumulative floor arithmetic; do not alter poweron-v1 phase state."
  - "Expose S0 audio as repeatable zero-filled S16LE stereo bytes with exact sample counts and elapsed master clocks; label it as a silent count model only."
  - "Compare per-frame deltas at exact beam-wrap clocks and report instruction overshoot separately from frame duration."

patterns-established:
  - "Core and host count oracles use independent arithmetic and do not import production constants or functions."
  - "Each public audio chunk must reconcile descriptor count, byte length, silent content, progress total, and actual elapsed clocks."

requirements-completed: [MAC-05, COR-03, COR-05, PRF-01]

coverage:
  - id: D1
    description: Per-instance rational sample counts survive partial frames, variable advances, serialization, and checked limits.
    requirement: MAC-05
    verification:
      - kind: unit
        ref: checks/core-tests.sh — s0.audio-count, s0.audio-phase, s0.audio-range
        status: pass
    human_judgment: false
  - id: D2
    description: Installed S0 consumers receive exact counted silent chunks; frame and cumulative counts, bytes, zero-sample chunks, and missing/truncated/count controls are checked independently.
    requirement: COR-03
    verification:
      - kind: integration
        ref: checks/s0-replay.sh and checks/s0-replay.sh --control
        status: pass
    human_judgment: false
  - id: D3
    description: Output labels make the silent APU shortcut and unexecuted IPL visible without claiming DSP or hardware audio accuracy.
    requirement: PRF-01
    verification:
      - kind: integration
        ref: checks/s0-replay.sh — profile, audio, APU-port and IPL labels
        status: pass
    human_judgment: false

metrics:
  duration: 68min
  started: "2026-11-11T16:41:51Z"
  completed: 2026-11-11T17:49:19Z
  status: complete
---

# Phase 03 Plan 12: Rational Silent Audio Counts Summary

**S0 now reports an overflow-checked rational sample count and repeatable zero-filled stereo chunks, verified independently at actual progress and frame clocks.**

## Performance

- **Duration:** 68 minutes (started 2026-11-11T16:41:51Z; completed 2026-11-11T17:49:19Z)
- **Tasks:** 2
- **Files modified:** 13 across implementation, tests, evidence, and documentation
- **Task commits:** 3, measured from `plan_head_before` through `plan_head_after`

## Accomplishments

- Added a per-instance, fixed-width rational sample accumulator to the S0 system state. It advances at canonical event timestamps, guards arithmetic, serializes its epoch/count/remainder, and records exact frame sample deltas. The legacy `poweron-v1` stream remains unchanged.
- Exposed cumulative S0 progress and a repeatable native-rate stereo S16LE chunk with exactly four zero bytes per sample frame. L0 waveform output remains intact.
- Added an independent installed-consumer oracle, exact frame-boundary reconciliation, a real zero-sample chunk check, and distinct missing, truncated, and wrong-count controls.
- Kept all results explicitly diagnostic: `audio=silent-count-model`, `apu-port-shortcut=open-bus`, and `ipl=not-executed`. The profile remains unqualified and G4 remains open.

## Task Commits

1. **Task 1 RED:** `214796a` — `test(03-12): add failing rational audio count assertion`
2. **Task 1 GREEN:** `ee788bc` — `feat(03-12): implement rational silent sample phase`
3. **Task 2:** `8a4333f` — `feat(03-12): expose rational silent sample chunks`

The separate GSD metadata commit was created after this summary; its hash is reported in the execution handoff.

## Count Model and Evidence

The candidate assumptions are master clock 21,477,272 Hz, SMP 1,024,000 Hz, and DSP output 32,000 sample frames/s. Their reduced candidate ratio is 4,000/2,684,659 sample frames per master clock, with epoch 0 and remainder 0. The cumulative rule is `floor(t × 4000 / 2684659)`, not a rounded samples-per-frame constant. This is model arithmetic, not measured hardware timing.

For seed `0123456789abcdef`, the first frame boundary is 98,801 clocks and the next is 456,169. The independent host oracle computes cumulative totals 147 and 679, so the observed frame deltas are 147 and 532. The consumer’s actual progress reaches 98,816 and 456,184, respectively: each has a 15-clock instruction overshoot, with no sample in either tail. At final progress 500,008, chunk observations total 744 samples and 2,976 silent bytes. A replay requesting end 500,001 stops at 500,008 and observes a valid final chunk with 0 samples and 0 bytes; the next model sample boundary is 500,018.

The core RED was a real assertion failure: `s0.audio-count` expected 74 samples at 50,000 clocks and observed 0. Persisted evidence is `.planning/phases/03-s0-vertical-slice/03-12-task1-red-evidence.json`; `gsd_run check tdd-red-evidence` returned `RED_EVIDENCE_OK`. After implementation, the independent count/phase/range cases passed with the full 136-case core suite.

Task 2 also captured the public regression before facade work: the PASS guest and 500,008-clock endpoint matched, while public progress/audio totals were 0 instead of 744 samples and 2,976 bytes. The saved record is `.planning/phases/03-s0-vertical-slice/03-12-task2-red-public.json`.

## Verification

| Check | Result | Evidence |
|---|---|---|
| `/bin/bash checks/core-tests.sh && /bin/bash checks/power-on-golden.sh && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | Pass | Fresh output under `build/check/superfriendo-03-12-task1`; 136 core cases, 39 unchanged power-on goldens, purity/import checks, and import-free wasm core object. |
| Same tracer gate after Task 1 | Pass | Repeated the complete chain under `build/check/superfriendo-03-12-tracer` before Task 2 expansion. |
| `/bin/bash checks/s0-replay.sh` | Pass, exit 0 | Fresh relocated build under `build/check/superfriendo-03-12-task2-final5`; measured runtime 13 seconds. Guest PASS/FAIL, 147/532 frame samples, 744 cumulative samples, 2,976 zero bytes, and the valid empty chunk all passed. |
| `/bin/bash checks/s0-replay.sh --control` | Expected exit 1; wrapper passed | `build/check/superfriendo-03-12-task2-final5/s0-replay-control.log` proves the positive oracle first, then distinct `s0.audio-missing`, `s0.audio-truncated`, and `s0.audio-count` failures, followed by the retained impossible-guest control. The truncated control also checks untouched outputs on buffer refusal. |
| `/bin/bash checks/l0-replay.sh` | Pass | The L0 synthesized waveform and its existing 20 assertions remained green; 2,133 samples and 8,532 bytes were observed. |
| `/bin/bash checks/s0-profile.sh` | Pass | Candidate remains incomplete for owner G4; no profile-scoped claim was created. |
| `/bin/bash checks/facade-imports.sh` | Pass | Only allowlisted memory primitives and internal core symbols; no mutable static sections. |

No CPU behavior changed, so scheduled full CPU vectors were not part of this plan’s verification. All audio checks used the source-built diagnostic, seed `0123456789abcdef`, and the installed relocated consumer; no game ROMs or extra packages were used.

## TDD Gate Compliance

- Task 1 ran the named assertion against the old behavior and recorded an actual failure before implementing the count model. `RED_EVIDENCE_OK` confirmed the expected target case failed rather than a build or inventory check.
- The same independent assertion passed after implementation. The tracer verification chain was rerun end-to-end before Task 2.
- Task 2 preserved its own public behavioral RED before changing the facade. Its independent count and byte assertions pass after integration.

## Decisions Made

- Keep the candidate phase epoch independent of the existing seeded beam phase and preserve the old power-on golden stream.
- Use exact video boundary clocks for per-frame attribution, actual progress clocks for cumulative totals, and explicit overshoot fields to show their difference.
- Keep silent bytes as count evidence only; do not infer a waveform, DSP quality, or hardware accuracy.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Updated the stale public S0 audio contract probes.**
- **Found during:** Task 2 required installed-consumer verification.
- **Issue:** The public header and `consumer/tests/contract.c` still required S0 progress and size queries to report zero samples and zero bytes, which became false when the planned counted stream was exposed.
- **Fix:** Updated the header contract and the installed contract probes to use an independent rational oracle, verify descriptor/sample/byte counts, copy and inspect silent bytes, and compare repeated reads.
- **Files modified:** `include/xkq/xkq.h`, `consumer/tests/contract.c`.
- **Verification:** The relocated `s0-replay` check and its report/buffer contract cases passed.
- **Committed in:** `8a4333f`.

**Total deviations:** 1 auto-fixed correctness issue (Rule 1).
**Impact on plan:** The additional contract-test/header edits were required to keep the public contract truthful; no architectural change, new dependency, or hardware claim was added.

## Issues Encountered

- The expectation field `audio.fN.samples` indexes audio advance chunks, not video frames. The installed checker therefore reports explicit `audio.frame.N` records derived from observed descriptor totals reconciled to actual progress intervals and exact video boundary clocks; it retains the existing chunk-index semantics.
- A zero-chunk probe ending at 500,009 advanced to 500,030 and crossed the next sample threshold. The test end was moved to 500,001, which deterministically completes at 500,008 and verifies a genuine zero-sample descriptor without changing the model.
- No edits to `c/core/sched.inc` were needed: all canonical S0 event-time paths already pass through `snes_settle_events()` in `sys.c`, where the accumulator advances.

## Known Stubs

None introduced. A full scan of the plan’s changed files found no new TODO/FIXME, placeholder, or unconnected data path.

## Threat Flags

None. The change adds no network, authentication, filesystem, or trust-boundary surface; arithmetic and returned byte counts are explicitly checked.

## User Setup Required

None.

## Next Phase Readiness

Plan 03-13 can use the new serialized count state and public chunk observations for repeat/isolation comparisons. G4 remains an owner decision; this plan provides model-consistency evidence only and does not authorize profile-scoped accuracy claims.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*

## Self-Check: PASSED

- Summary and both task RED evidence records exist.
- Task commits `214796a`, `ee788bc`, and `8a4333f` are ancestors of the current plan head.
