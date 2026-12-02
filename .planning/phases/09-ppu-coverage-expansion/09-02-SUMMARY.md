---
phase: 09-ppu-coverage-expansion
plan: "02"
subsystem: ppu-core
tags: [ppu, colour-math, mode-1, mutants, claim, model-rule]
requires: [09-01]
provides:
  - mode-1 colour math (fixed colour and subscreen operand, add/subtract/half/clamp, layer enables, OBJ palettes 4-7, colour-window clip and prevent, COLDATA channel select, brightness last) in c/core/sys.c
  - snes_m1_compose now returns CGRAM index (bits 7:0) and source layer (bits 10:8) packed
  - 16 ppu.math-* cases and 10 sys-math-* mutants
affects: [09-03]
key-files:
  created:
    - tests/core/ppu_cases_math.h
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/mutants.tsv
    - checks/core-mutants.sh
    - claims/ppu-model-001.claim
decisions:
  - "MR-C1: half with a fixed-colour operand applies (Fullsnes reading); a model choice, not hardware-verified; pinned by 3 cases and mutant sys-math-half-fixed-skipped; claimed only as a model rule."
  - "snes_m1_compose returns index | (layer << 8) instead of an out-pointer, because address-taken locals made the WASM core object import __stack_pointer (wasm-core-object purity check)."
  - "5 new state words are serialized; 3 unserialized always-zero pad words (snes_ppu_math_pad) keep sizeof a multiple of 16."
metrics:
  tasks: 3
  commits: 4
  files: 8
status: complete
requirements-completed: [PPU-04]
plan_head_before: 16983d88993210ef1dd4dc5b52da799bbf2ebec5
plan_head_after: 3fe302a31a1e86db302d565632937821d8c75935
commits: 4
actuals:
  tokens: 14000
  tasks: 3
  commits: 4
---

# Phase 9 Plan 02: Mode-1 colour math Summary

Colour math in the model PPU on top of the plan 01 compose function, tracer-first (RED confirmed), with 16 hand-derived cases each carrying a control, 10 mutants killed by exactly their declared cases, and a narrowed claim. Model level only; no hardware, accuracy or compatibility claim.

## Commits

| Task | Commit | Content |
|------|--------|---------|
| 1 | a5d5e73 | state (5 words), $2130-$2132, preflight bounds, serialization, math pipeline, subscreen operand, OBJ gate (TM or TS), add/sub/half/clamp cases |
| 2 | 1e3b220 | twelve more cases (16 `ppu.math-*` in total) |
| fix | e8be264 | compose returns index and layer packed (WASM purity) |
| 3 | 3fe302a | 10 mutants, EXPECT_MUTANTS 57, narrowed claim |

`commits: 4` is measured from the persisted ledger (`16983d8..3fe302a`); this plan's commits only, the SUMMARY commit follows it.

## Evidence

- RED confirmed before the pipeline: `coretest.ppu.math-add line 124: MATH_PIX(s, 40u) == 0x1EEFu` (state fields existed, math did not).
- `checks/core-tests.sh`: 185 cases match the inventory, 16 `ppu.math-*`; every expected pixel was hand-derived in the case comments and passed on the first GREEN run (two arithmetic slips in comments only, corrected: 0x3DEF, 0x2F0D).
- Frog Hop digests identical to the 09-01 baseline after Task 1 and again after the final tree (direct `xkq-replay` on the full recording):
  - digest.progress=6040542a...065856f, digest.video=48c5250c...302cc5, digest.audio=4df44a5c...d74fc
  - scenario-replay: 17/17 short and 40/40 full assertions held, exit 0.
- `checks/core-mutants.sh --preflight` passes (57 mutants). Full sweep: 57 mutants each detected by exactly its declared cases, 32.7 s wall (user 92 s, system 18 s, 3.4x CPU) at 1-minute load about 5.1.
- Declared versus observed kill sets (all equal):
  - sys-math-sub-wrap, sys-math-add-clamp-32: ppu.math-clamp
  - sys-math-half-dropped: ppu.math-half, ppu.math-half-fixed, ppu.math-window-subscreen, ppu.math-clip-black
  - sys-math-half-transparent: ppu.math-half-fixed, ppu.math-window-subscreen
  - sys-math-half-under-clip: ppu.math-clip-black
  - sys-math-objpal-low, sys-math-objpal-high: ppu.math-obj-palette
  - sys-math-obj-gate-ts: ppu.math-obj-subscreen
  - sys-math-region-swap: ppu.math-color-window
  - sys-math-half-fixed-skipped (MR-C1): ppu.math-half, ppu.math-half-fixed, ppu.math-clip-black
- `checks/claim-lint.sh` passes (statement 196 bytes); inventory-lint, bash32-compat pass; `checks/check-rights.sh --history` clean (4 reviewed dispositions).
- `scripts/check.sh --lane required --out build/check-09-02`: PASS 48/48 required, 48 controls, 116 s wall (1:56) at 1-minute load about 10.5 at start (a first run at load 8.3 failed on the WASM purity finding below, 118 s). Slowest rows: check-rights 42 s, core-mutants 42 s, core-tests 30 s, poison-differential 28 s, identity-determinism 19 s. Out dir removed afterwards. No golden embedded the PPU state size or hash, so none was re-derived.

## Deviations from Plan

1. **[Rule 3 - blocking] WASM core-object purity.** The first required-lane run failed `wasm-core-object` (and its dependents claim-check and identity-validate) with `wasm.import __stack_pointer`: the colour-math pipeline took the address of two locals for the compose out-parameter. Fixed by changing `snes_m1_compose` to return `index | (layer << 8)` with no pointer parameter (commit e8be264). 09-03 consumes the compose function: it must use the packed return (`& 0xFF` index, `>> 8` source), not the old `uint32_t *layer` argument.
2. **[Rule 3 - blocking] sizeof alignment.** Five new `uint32_t` fields broke the D-04 `sizeof % 16` static assertion; added `snes_ppu_math_pad[3]`, zeroed in init, not serialized. `XKQ_SNES_PPU2_WORDS` rose by exactly 5 as planned.
3. **[Plan wording followed with one local re-pick]** COLDATA test bytes: used 0xE5, 0x05 (no enable), 0x64 (red+green 4, blue unchanged) as planned, plus 0x83 (blue only) as an extra probe. Statement text taken from the plan's tested 196-byte wording.
4. **[Process]** `scripts/check.sh` ran with `--out build/check-09-02` as instructed; standalone scripts used `build/check/work`.

No plan probe needed re-derivation as wrong this time; every hand value in the plan matched an independent re-derivation (the 09-01 OR/AND finding did not recur).

No auth gates. No stubs. Subscreen path now has its caller (the colour-math pipeline).

## Known Stubs

None.

## Threat Flags

None. T-09-03 mitigated (every channel clamped to 0..31 before packing, fixed colour bounded in the preflight, probes at sums of exactly 32 and negative differences); T-09-04 mitigated (a control in every case, 10 mutants each killed by exactly their declared cases, preflight before the sweep).

## Self-Check: PASSED

FOUND: tests/core/ppu_cases_math.h, c/core/sys.c, checks/mutants.tsv, claims/ppu-model-001.claim; commits a5d5e73, 1e3b220, e8be264, 3fe302a are ancestors of HEAD; `grep -c '^ppu.math' checks/core-tests.expected` = 16, `grep -c '^sys-math-' checks/mutants.tsv` = 10, `grep -c '^EXPECT_MUTANTS=57$' checks/core-mutants.sh` = 1.
