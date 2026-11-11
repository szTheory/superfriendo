---
phase: 03-s0-vertical-slice
plan: "09"
subsystem: ppu
tags: [snes, ppu, vram, cgram, mode-0, bg1, 65816, raw-video]

requires:
  - phase: 03-08
    provides: [S0 guest report, candidate frame boundary, installed replay runner]
provides:
  - Per-instance VRAM, CGRAM, register and raw-frame state for a bounded mode-0 BG1 path
  - Guest-programmed original PASS/FAIL glyphs with copied-pixel assertions
affects: [phase-03-dma, s0-video, core-tests, fixture-ledger]

actuals:
  tokens: 16274
  tasks: 2
  commits: 7
plan_head_before: c1acd4904b52e24be51015ac87be953350f8732b
plan_head_after: 52149921751a8e14679ebe1a9aa50f5dffe78bd3

tech-stack:
  added: []
  patterns:
    - Guest VRAM and CGRAM uploads use the canonical CPU bus and feed a per-instance renderer.
    - Host assertions judge selected copied pixels independently from the guest WRAM verdict.

key-files:
  created: []
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - c/core/bus.inc
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - docs/decisions/phase3-timing.md
    - tools/gen-s0.c
    - fixtures/s0/diag-s0.spec
    - fixtures/LEDGER.tsv
    - checks/s0-replay.sh
    - consumer/replay.c
    - docs/power-on.tsv
    - docs/power-on.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md

key-decisions:
  - "Support only a 32x32, 8x8-tile, zero-scroll mode-0 BG1; other layers, modes, remapping and hardware timing remain outside evidence."
  - "Initialize new PPU state to explicit zero model defaults outside the existing poweron-v1 seed streams."
  - "Use VMAIN=$80 for contiguous one-word font uploads; VMAIN=$81 selects a 32-word step while bit 7 selects the high data port for increments."

patterns-established:
  - "Mode-0 BG1 glyph rows use two plane bytes and a 16-byte tile stride; palette groups advance by four colors."
  - "Guest results select graphics through their own arithmetic branch; the runner checks frame pixels and WRAM report as separate observations."

requirements-completed: [MAC-04, MAC-06, COR-05]
coverage:
  - id: D1
    description: "A bounded per-instance mode-0 BG1 renderer emits deterministic 256x224 raw frames from guest PPU state."
    requirement: MAC-04
    verification:
      - kind: unit
        ref: "/bin/bash checks/core-tests.sh; /bin/bash checks/power-on-golden.sh; /bin/bash checks/core-purity.sh; /bin/bash checks/wasm-core-object.sh"
        status: pass
    human_judgment: false
  - id: D2
    description: "Original source-built guests upload distinct PASS and FAIL glyphs; copied pixels fail independently from a correct WRAM verdict."
    requirement: MAC-06
    verification:
      - kind: integration
        ref: "/bin/bash checks/s0-source.sh; /bin/bash checks/check-ledger.sh; /bin/bash checks/s0-replay.sh; /bin/bash checks/claim-lint.sh"
        status: pass
    human_judgment: false
  - id: D3
    description: "The PPU defaults are recorded separately from poweron-v1 and do not change its WRAM, CPU, phase or latch stream."
    requirement: COR-05
    verification:
      - kind: unit
        ref: "/bin/bash checks/power-on-golden.sh"
        status: pass
    human_judgment: false

duration: 74min (minimum from first retained artifact)
completed: 2026-11-11
status: complete
---

# Phase 03 Plan 09: Minimal PPU and Guest PASS/FAIL Glyphs Summary

**A narrow mode-0 BG1 renderer now displays original guest-uploaded PASS and FAIL labels in copied raw video, with independent pixel and WRAM assertions.**

## Performance

- **Duration:** At least 74 minutes from the earliest retained work artifact; preparation began earlier.
- **First retained artifact:** 2026-11-11T11:31:00Z
- **Task 2 commit:** 2026-11-11T12:43:08Z
- **Tasks:** 2
- **Files modified:** 14

## Accomplishments

- Added per-instance VRAM, CGRAM and PPU register state, bounded CPU-bus ports, explicit peek/read behavior, field-wise serialization, and C3 raw-frame rendering. Existing serialized state remains a prefix; the poweron-v1 WRAM, CPU, phase and latch streams were not changed.
- Implemented only a 32x32, 8x8-tile, zero-scroll mode-0 BG1 path. BG1 uses two bitplanes with a 16-byte tile stride, map word addresses and palette groups of four. Unsupported modes and VRAM remapping are explicit limits.
- Added original readable ASCII glyph bitmaps to the tracked S0 generator. The guest's own comparison selects green PASS or red FAIL graphics and writes all tiles, map entries, and colors through PPU ports.
- Added runner assertions for several pixels in both results, background pixels, dimensions and byte count. A wrong-color control fails while the PASS WRAM verdict remains correct.
- Recorded zero PPU model defaults in the additive s0-ppu-v1 power-on table rows. They are deterministic project defaults and are not hardware power-on measurements or seeded bytes.

## Red/Green Evidence and Implementation Findings

- Task 1 first observed a blank raw frame where the independent guest-glyph pixel was expected. Before implementation, source review corrected the fixture's BG1SC=$04 map address to VRAM word $0400 / byte $0800, and narrowed mode-0 BG1 to 2bpp with a 16-byte tile stride. Separate tests cover selector increments 1/32/128/128 words and VRAM wrap.
- Task 2's pre-change public-runner assertion expected green at `video.f0.px(0,0)` while the PASS guest's report was still `0x600d`; the copied pixel was 0 and the runner reported `ASSERT-FAIL ppu-green` and `FAIL-REASON: s0.assertions` (exit 1). The evidence is retained at `build/check/work/03-09-task2-red.log`. After adding the original guest upload, that same assertion passed unchanged.
- Integrated glyph output exposed a selector error: `$81` selects selector 1, a 32-word step, even though bit 7 chooses increment after `$2119`. Only the first addressed tile data rendered. The generator now uses `$80` for selector 0's one-word step; later rows and map entries then rendered and passed their unchanged oracle. The VMAIN table and limits are recorded in `docs/decisions/phase3-timing.md`.
- Local raw and visual QA files are preserved under `build/check/work/visual-qa/`: `diag-s0-pass.raw/.ppm/.png` and `diag-s0-fail.raw/.ppm/.png`. The enlarged PNGs were visually inspected; they show green PASS and red FAIL on black.

## Verification

- Task 1 tracer lane passed after implementation: 127 core cases, power-on golden checks, core purity, and import-free wasm object checks.
- Task 2 exact lane passed: source reproduction, 19-row fixture ledger, moved-prefix installed replay with ASan/UBSan, and claim lint.
- After the guest fixture change, a fresh unmutated core baseline passed all 127 cases. All 14 declared core mutants were detected by their expected cases with the configured four-job cap. The `none` control produced its expected survivor rejection.
- No test cases were skipped. `G4` remains pending; these tests establish only the named deterministic model slice, not broad PPU or hardware accuracy.

## Task Commits

1. **Task 1: failing PPU glyph assertion** - `2ad51d1` (test)
2. **Task 1: bounded PPU port and peek tests** - `7b7be82` (test)
3. **Task 1: corrected guest VRAM increment setup** - `8088e63` (test)
4. **Task 1: VMAIN selector coverage** - `cbb3373` (test)
5. **Task 1: corrected BG1 map address** - `9979eae` (test)
6. **Task 1: narrow mode-0 BG1 renderer** - `1cc7d2f` (feat)
7. **Task 2: guest PASS/FAIL graphics and pixel checks** - `5214992` (feat)

## Files Created/Modified

- `c/core/sys.h`, `c/core/sys.c`, `c/core/bus.inc` - per-instance PPU state, ports, state output, and the bounded renderer.
- `tests/core/core_tests.c`, `checks/core-tests.expected` - guest-authored glyph, bounds, VMAIN, latch, timing, and forced-blank coverage.
- `docs/decisions/phase3-timing.md`, `docs/power-on.tsv`, `docs/power-on.md` - model limits, source-backed register behavior, and independent zero defaults.
- `tools/gen-s0.c`, `fixtures/s0/diag-s0.spec`, `fixtures/LEDGER.tsv` - original glyph program and deterministic generated-fixture identity.
- `checks/s0-replay.sh`, `consumer/replay.c` - copied-pixel checks and removal of the old blanket-black-frame assumption.
- `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md` - task verification rows recorded as passed.

## Decisions Made

- Keep rendering core-owned and derive all pixels from guest-programmed per-instance PPU state; no host status overlay, font asset, new package, or license choice was added.
- Keep frame snapshot timing, floor brightness scaling, and zero state defaults as explicit deterministic model assumptions. The result does not establish hardware accuracy.

## Deviations from Plan

### Necessary narrow dependencies

1. The installed runner still required every S0 frame byte to be zero, which contradicted the planned guest graphics. Removed that obsolete check while keeping descriptor bounds, copied-buffer idempotence and independent pixel assertions.
2. Updated `docs/power-on.md` alongside the requested TSV so its physical-power-on caveat distinguishes unknown console values from s0-ppu-v1's explicit zero model defaults.
3. Moved the generated diagnostic's NMI and IRQ bodies to `$FF00` and `$FF20` to leave room for the two source-emitted upload paths. The vector/source checks and integrated guest tests pass.

## Issues Encountered

The first contiguous font upload used `$81`, whose selector is 32 words; it wrote successive rows away from the intended tile. The pixel oracle exposed the defect. `$80` preserves high-port increment and selects the required one-word step. No fixture oracle was weakened.

## Known Stubs

None. Other PPU modes, layers, scroll, raster effects, and remapping remain explicit unsupported limits of this plan's model.

## Next Phase Readiness

The next DMA slice can use guest-visible BG1 state and copied pixels as integration evidence. G4 remains a blocking owner decision before Phase 3 exit or any profile-scoped claim; no broader PPU or hardware claim is made here. No user setup is required for this plan.

## Self-Check: PASSED

- Summary file exists at the expected phase path.
- All seven task commits are ancestors of the current plan head.
- Stub and threat-surface scans found no new stubs or unplanned trust boundaries.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
