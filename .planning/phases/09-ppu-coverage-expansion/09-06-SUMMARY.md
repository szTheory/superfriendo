---
phase: 09-ppu-coverage-expansion
plan: "06"
subsystem: fixtures
tags: [prism-pad, ca65, replay, window, colour-math, hdma, mode7]
requires: ["09-03", "09-05"]
provides:
  - fixtures/prism-pad/prism-pad.s (original game: init, NMI, stages 0-4, mode 7 presets)
  - fixtures/prism-pad/link.cfg, fixtures/prism-pad/rom.sha256
  - scripts/build-prism.sh (ROM, four recordings, identity record)
  - scripts/prism-replay-run.sh (one-run replay helper for 09-07)
affects: [09-07]
key-files:
  created:
    - fixtures/prism-pad/prism-pad.s
    - fixtures/prism-pad/link.cfg
    - fixtures/prism-pad/rom.sha256
    - scripts/build-prism.sh
    - scripts/prism-replay-run.sh
  modified:
    - fixtures/LEDGER.tsv
decisions:
  - "prism-replay-run.sh always rebuilds ROM and recordings (sub-second) so a stale file is never replayed; the consumer is rebuilt only when absent."
metrics:
  tasks: 3
  commits: 3
  files: 6
status: complete
commits: 3
plan_head_before: 9762df7ed82a9b7e76c6f4fd8198510b17fea459
plan_head_after: 3e8d90cf2fe370d61e4c0c93d1058474bf716545
actuals:
  tokens: 22000
  tasks: 3
  commits: 3
---

# Phase 9 Plan 06: Prism Pad game, build and replay Summary

The original Prism Pad ROM (32 KiB LoROM, pinned cc65 2.19 only) builds reproducibly and all four recordings replay through the sanitized consumer on the plan 01-03 core with zero ASSERT-FAIL lines.

## Commits
- c7df3d3: tracer (toolchain, init, NMI loop, edge detection, report block, build and replay scripts); short replays 27/27, wm correctly red
- 6350efc: stages 1-3 (window wipe, blend, HDMA gradient); wm and hd green
- 3e8d90c: stage 4 (mode 7 map and character DMA, four presets), ROM pin, three ledger rows

## Replay results (xkq-replay, profile s0-ntsc-lorom, ASAN abort_on_error)
| Recording | Assertions held |
|-----------|-----------------|
| short | 27/27 |
| wm | 59/59 |
| hd | 40/40 |
| m7 | 50/50 |

Two builds into separate directories are byte-identical for the ROM and all four recordings. ROM sha256 548528ec3736c53f13487e72b375235077ba6276ff921c964101169bd46c8fee, 32768 bytes, pinned in `fixtures/prism-pad/rom.sha256`.

## Which side was wrong where
None. Every expectation (model-derived state, hand-derived pixels) matched the game and the core on the first replay, so no game, model, expectation or core change was needed. No value was copied from an emulator run. The red steps were genuine: wm failed 37/59 with empty stage entries and m7 failed 25/50 before stage 4.

## Deviations from Plan
- **[Process] Stage code written in one pass.** The full game was written and verified once, then split into the three task commits by stubbing stage entries (stages 1-4 for the tracer, stage 4 for task 2), re-verifying each intermediate state (short green and wm red; short, wm, hd green and m7 red). The committed history is therefore faithful, but the code was not authored incrementally.
- **Assumption met.** INIDISP is $0F full brightness after init, as plan 05's pixel files assume.

## Verification
- All four `scripts/prism-replay-run.sh RUN` exit 0; `scripts/prism-expected.sh --check`, `check-ledger` (48 rows), `check-rights` and `check-rights --history`, `claim-lint`, `inventory-lint`, `bash32-compat` and the Frog Hop `scenario-replay` pass.
- `grep -cE '^(SETINI|APUIO0-3|MPYL|MPYM|MPYH)[[:space:]]*='` on the source prints 0; `git ls-files | grep -c '\.sfc$'` prints 0.
- The game uses only incrementing-source DMA, never writes $2133 (no name defined for it), never reads $2134-$2136, writes no audio port.

## Known Stubs
None.

## Threat Flags
None.

## Self-Check: PASSED
