---
phase: 03-s0-vertical-slice
plan: "10"
subsystem: dma
tags: [snes, basic-dma, shared-bus, cpu-hold, s0, guest-report]

requires:
  - phase: 03-09
    provides: [guest-programmed PPU state, raw-frame checks, source-built S0 runner]
provides:
  - Bounded eight-channel basic DMA over the shared bus, with resumable CPU holds and event/frame catch-up
  - Original S0 DMA uploads, guest-owned transfer transcript, VRAM readback, and a completion assertion bit
affects: [03-11-input-capture, scheduler, core-tests, S0-fixture-ledger]

actuals:
  tokens: 25145
  tasks: 2
  commits: 4
plan_head_before: 01bb349ad8f59bd4076e1bd41a69f4ff62370399
plan_head_after: 9926079a1acbce0645fb6e56bb2844e71fd152db

tech-stack:
  added: []
  patterns:
    - DMA initiator reads and writes use the shared bus boundary; CPU hold time is charged once per byte.
    - Bounded DMA service yields only at byte/frame/target boundaries and serializes its resume state.
    - Guest-authored WRAM transcript and PPU readback prove upload completion independently from raw pixels.

key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/03-10-task1-red-dma-transfer.json
    - .planning/phases/03-s0-vertical-slice/03-10-task2-red-dma.json
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - c/core/sched.inc
    - c/core/bus.inc
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/mutants.tsv
    - checks/s0-replay.sh
    - tools/gen-s0.c
    - fixtures/s0/diag-s0.spec
    - fixtures/LEDGER.tsv
    - docs/adr/0003-scheduler-and-stall-seam.md
    - include/xkq/xkq.h
    - consumer/tests/contract.c
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md
    - .planning/WINDOWS.md

key-decisions:
  - "Basic DMA is a candidate model: one four-clock A-bus access and one four-clock B-bus access per byte, with one eight-clock CPU wait charge and no recursive hold charge."
  - "Keep the S0 report's public input fields unchanged; use the adjacent guest-owned WRAM transcript and ppu_tile_result bit 0 for DMA completion/readback."
  - "HDMA and hardware-accuracy claims remain out of scope; G4 stays open."

patterns-established:
  - "Use independent transfer traces, guest report assertions, and copied-pixel expectations; no single hash or report field stands in for the others."
  - "Distinguish exact scheduled event clocks from the first completed-byte observation after a held transfer crosses an event."

requirements-completed: [MAC-02, MAC-04, MAC-06]

coverage:
  - id: D1
    description: "General DMA moves guest bytes through the shared bus, holds and resumes the CPU, yields across events/frames, and refuses unsafe time boundaries."
    requirement: MAC-02
    verification:
      - kind: unit
        ref: "CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/core-tests.sh; /tmp/superfriendo-03-10-core-tests-dma-final.log"
        status: pass
      - kind: unit
        ref: "/bin/bash checks/cpu-vectors.sh --set mini; /bin/bash checks/core-purity.sh; /bin/bash checks/wasm-core-object.sh"
        status: pass
      - kind: other
        ref: "/bin/bash checks/core-mutants.sh (14 exact sets); --control (none survives); /tmp/superfriendo-03-10-mutants-dma-final.log"
        status: pass
    human_judgment: false
  - id: D2
    description: "Original PASS/FAIL guest graphics depend on DMA transcript checks and VRAM readback, with independent pixels and runtime controls."
    requirement: MAC-06
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/work /bin/bash checks/s0-source.sh && /bin/bash checks/check-ledger.sh && CHECK_OUT=build/check/work /bin/bash checks/s0-replay.sh && /bin/bash checks/scheduler-adr.sh"
        status: pass
      - kind: integration
        ref: "/tmp/superfriendo-03-10-task2-replay-final.log (16 controls; PASS/FAIL reports and raw pixels)"
        status: pass
    human_judgment: false
  - id: D3
    description: "The mode-0 PPU displays the original DMA-uploaded PASS/FAIL glyphs while retaining the CPU-written glyph oracle."
    requirement: MAC-04
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/work /bin/bash checks/s0-replay.sh (graphics-pass and graphics-fail raw-pixel assertions)"
        status: pass
    human_judgment: false

duration: 95min
completed: 2026-11-11
status: complete
---

# Phase 03 Plan 10: Shared-Bus DMA and S0 Guest Proof Summary

**Bounded basic DMA now uploads original S0 graphics through the shared bus, holds and resumes the CPU across scheduled events, and reports completion only after guest transcript checks and VRAM readback.**

## Performance

- **Duration:** 95 minutes from the first retained RED artifact.
- **Started:** 2026-11-11T13:10:00Z (first task RED commit)
- **Completed:** 2026-11-11T14:44:52Z
- **Tasks:** 2
- **Files modified:** 18, including verification and planning evidence.

## Accomplishments

- Implemented `$420B` and `$43x0-$43xA` for eight-channel basic DMA, transfer modes 0-7, A-to-B/B-to-A direction, fixed/increment/decrement source addressing, channel priority, and zero count as 65,536 bytes. DMA reads and writes retain common bus masks, latches, traces, and costs. Each byte charges the CPU hold once.
- Bounded service preflights clock, stall, access, and trace accounting; refuses an unserviceable unit before data, addresses, counts, trace, or stall change; and resumes across target/frame yields. Serialization carries active channel and remaining transfer state while keeping the legacy state prefix intact.
- Added original guest DMA uploads for PASS/FAIL tiles and palette, an independent CPU-written `C` glyph, a guest-owned WRAM transcript at `$7E:1F10-$7E:1F1E`, and readback of every uploaded tile byte. The guest sets `ppu_tile_result` bit 0 only after transcript validation and VRAM readback. `manual_input` and `auto_input` retain their existing zero/unused meaning; the public report remains 16 bytes.
- Kept the PPU verdict and copied raw pixels independent. Replay controls reject early-time expectations, corrupted DMA count, event-order errors, and wrong glyph pixels with assertion failures.

## Red/Green Evidence

- Task 1's independent RED is recorded in `03-10-task1-red-dma-transfer.json`: the named guest case expected VRAM `A5 5A 3C C3` and read `00 00 00 00` before DMA existed. The same case passes in the final 130-case core suite.
- Task 2's pre-change RED is recorded in `03-10-task2-red-dma.json`: the original guest still produced its arithmetic PASS verdict, but `guest.report.ppu_tile_result` was 0 and the new `dma-completion` assertion failed with `FAIL-REASON: s0.assertions`.
- The first integrated guest run exposed a separate transcript bug: an interrupt between `LDA #1` and the completion-marker store let the NMI/IRQ handler clobber A, so the transcript stored the wrong marker (`0xC2` was observed instead of `1`). Saving and restoring A with `PHA`/`PLA` in each handler fixed the actual cause.

## Verification Evidence

- Task 1 verification passed: 130 core cases with none skipped; 24/24 mini CPU vectors; Mach-O/ELF purity; and an import-free wasm core object. The tracer gate repeated this chain before Task 2. Logs: `/tmp/superfriendo-03-10-task1-core-final.log`, `task1-mini-final.log`, `task1-purity-final.log`, `task1-wasm-final.log`, and `/tmp/superfriendo-03-10-tracer-*.log`.
- After the DMA guest was regenerated, a fresh unmutated core baseline again passed all 130 cases with none skipped. It proves the supported `2^62` target separately from coherent near-`UINT64_MAX` refusal, zero-count completion, held enabled NMI/IRQ becoming pending and later CPU resume, and frame/event continuation.
- The final guest core run requested 90,000 clocks and observed the PASS report at 90,012 and the FAIL report at 90,016. This is an observation at the requested run boundary, not an exact verdict-write timestamp. For the PASS seed, line 224 is scheduled at 46,969; the held service observed the event after its whole byte at 46,976. The DMA interval observed in the candidate run is 3,056 through 52,208. The first frame wrap is scheduled at 98,801 and observed at 98,812. These are model/test observations, not hardware timing claims.
- Final Task 2 chain passed: `checks/s0-source.sh` regenerated five byte-identical outputs; `checks/check-ledger.sh` reported 19 clean rows; `checks/s0-replay.sh` passed 16 controls and reported guest PASS/FAIL with independent raw pixels; `checks/scheduler-adr.sh` accepted both ADRs and their ordered sections. Logs: `/tmp/superfriendo-03-10-task2-{source,ledger,replay,adr}-final.log`.
- With that fresh baseline established, the final four-job mutation run detected all 14 mutants with their exact declared case sets. The `--control` run printed `MUTANT none survived` and its required `FAIL-REASON: mutants.survived`. Only the measured `bus-double-charge` set changed: its guest FAIL and 90k state/report views now complete, while the PASS guest retains its separate frame-wrap assertion. This was derived from full observed sets; other 13 rows stayed unchanged.

## Task Commits

1. **Task 1 RED:** `c768e89` (`test(03-10): add failing guest DMA transfer case`)
2. **Task 1 implementation:** `497f9e0` (`feat(03-10): implement shared-bus basic DMA service`)
3. **Task 2 guest integration:** `ca43b13` (`feat(03-10): make original S0 graphics depend on DMA`)
4. **Regression deadlines and mutant oracle:** `9926079` (`fix(03-10): align core guest checks with DMA completion`)

## Deviations from Plan

- Added `include/xkq/xkq.h` and `consumer/tests/contract.c` so the installed report contract documents and tests the reserved completion bit without repurposing input fields or widening the public report.
- Updated the core source-guest horizon after its old 48,000-clock report check stopped before the long transfer ended at 52,208. The test now observes the scheduled V-Blank first, then checks reports at a 90,000-clock request; the view-state case also checks both DMA completion bits. The test independently checks the subsequent frame boundary.
- Updated only the observed `bus-double-charge` mutant set after the fresh baseline and exact matrix: `s0.guest-fail` and `s0.view-state` pass at their current report checkpoints; `s0.guest-pass` remains detected. No cases were skipped and no blanket expectation changes were made.
- Kept the source-spec no-SRAM assertion phrase on one line and refreshed its ledger hash and generated-row source references. This wording-only edit did not change generated ROM bytes.
- Resolved two stale broken-windows entries for interrupt hooks and SNES event settlement after confirming the live code and tests now implement them. Added an open ledger entry for the intentionally unsupported open-bus register masks in `c/core/bus.inc`.

## Known Stubs

- `c/core/bus.inc:41` retains open-bus driven masks for unsupported SNES device registers. The guest DMA proof uses the supported WRAM/PPU paths only; this explicit limitation is recorded in `.planning/WINDOWS.md` and does not block this plan's goal.

## Decisions Made

- Keep one four-clock A-bus transfer and one four-clock B-bus transfer per byte, with one eight-clock CPU wait charge; DMA owns the access records and never recursively enters the CPU hold path.
- Use an adjacent guest-owned WRAM transcript and a reserved completion bit, while preserving all existing public input-field meanings and report capacity.
- Keep HDMA, refresh fidelity, broader unsupported device registers, and hardware accuracy outside this plan. G4 remains open, and no profile-scoped claim follows from these tests.

## User Setup Required

None for this plan. G4 remains a blocking owner decision before Phase 3 exit or any profile-scoped claim.

## Next Phase Readiness

Plan 03-11 can exercise controller captures through the existing public fields; the DMA extension has not claimed those fields. No user action is needed to continue within the approved Phase 3 scope.

## Self-Check: PASSED

- Summary exists at the expected phase path.
- All four task commits are ancestors of the plan head recorded above.
- The implementation and consumer files cited by the summary are present; the stub scan found only the documented unsupported open-bus register rows.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
