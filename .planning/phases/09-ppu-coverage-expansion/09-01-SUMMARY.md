---
phase: 09-ppu-coverage-expansion
plan: "01"
subsystem: ppu-core
tags: [ppu, windows, mode-1, mutants, claim]
requires: []
provides:
  - mode-1 window masking (two windows, invert, OR/AND/XOR/XNOR, per-layer nibbles, TMW gating) in c/core/sys.c
  - snes_m1_compose (CGRAM index + source layer + main/sub screen selector) for plans 09-02 and 09-03
  - 8 ppu.window-* cases and 8 sys-win-* mutants
affects: [09-02, 09-03]
key-files:
  created:
    - tests/core/ppu_cases_window.h
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/mutants.tsv
    - checks/core-mutants.sh
    - claims/ppu-model-001.claim
    - docs/decisions/phase2-deviations.md
decisions:
  - "Window rules live in four single-purpose helpers (inside, term, area, masked) so every mutant `old` text is unique and one line."
  - "snes_m1_color stays as a thin wrapper over snes_m1_compose (screen 0), so mode-1 output is unchanged (Frog Hop digests identical)."
metrics:
  tasks: 3
  commits: 3
  files: 9
status: complete
requirements-completed: [PPU-04]
plan_head_before: 1f690b29cfeb9570503f7203abdb6919c9d6d15e
plan_head_after: 770f1b0b01f19927ba3e6cba60d7ff954832be29
commits: 3
actuals:
  tokens: 6100
  tasks: 3
  commits: 3
---

# Phase 9 Plan 01: Mode-1 windows Summary

Mode-1 windows (per-layer masking, two windows, invert, four logic modes, TMW gating) in the model PPU, tracer-first, with 8 hand-derived cases and controls, 8 mutants killed by exactly their declared cases, and a narrowed claim. Model level only; no hardware claim.

`commits: 3` counts this plan's commits only (6af78dd, 5618e99, 770f1b0). The range `plan_head_before..plan_head_after` also holds the interleaved 09-04 commits of the concurrent executor, so a raw `rev-list --count` over it is not this plan's count.

## Commits

| Task | Commit | Content |
|------|--------|---------|
| 1 tracer | 6af78dd | window state (12 words), registers, preflight bounds, serialization, helpers, compose refactor, ppu.window-single |
| 2 | 5618e99 | seven remaining window cases |
| 3 | 770f1b0 | 8 mutants, EXPECT_MUTANTS 47, claim, DEV2-M5 |

## Evidence

- RED confirmed before the rendering change: `coretest.ppu.window-single line 119: WIN_PIX(s, 10u) == WIN_BD`.
- `checks/core-tests.sh`: 169 cases match the inventory, 8 `ppu.window-*`; about 14.5 s wall.
- Frog Hop digests before and after the compose refactor are identical (direct `xkq-replay` on the full recording):
  - digest.progress=6040542aa2fa93e315883667de17b3bf2ce88320685ff062544a9f60e065856f
  - digest.video=48c5250c5b573c64468fd4b05ee57e4a153d4dd5d20193a3fa065773a3302cc5
  - digest.audio=4df44a5c9652bf38ca9e84458081157925319300bcd583ef6ca464537c1d74fc
  - scenario-replay: 17/17 short and 40/40 full assertions held; baseline row 16.8 s wall.
- `checks/core-mutants.sh --preflight` passes (47 mutants); full sweep: 47 mutants each detected by exactly its declared cases, 19.3 s wall (user 50 s), 8 new rows adding about 1 s over the 18.3 s of the 39-row sweep.
- Mutant observed sets (all equal to the declared sets): edge-left and edge-right: single, invert, empty, edges; invert-dropped: invert, empty, noenable, logic; noenable-invert: noenable; or-as-and and xnor-as-xor: logic; empty-swapped: empty; tmw-as-tsw: all eight window cases.
- `checks/claim-lint.sh` passes; `checks/check-rights.sh --history` clean (4 reviewed dispositions).
- `scripts/check.sh --lane required --out build/check-09-01`: PASS 48/48 required, 48 controls, 62.6 s wall, 1-minute load about 3.7 at start. No golden embedded the PPU state size or hash, so none was re-derived.

## Deviations from Plan

1. **[Plan expectation wrong - hand derivation kept]** ppu.window-logic control: the plan says logic 0 versus 1 changes x = 17 and 25. With both windows enabled x = 17 is inside both, so OR and AND both give masked; the pair differs at x = 12 and x = 25. The case asserts 12 and 25 differ and 17 agrees. The hand table was right and the plan text was wrong; no check weakened.
2. **[Rule 3 - process]** `scripts/check.sh` refuses to wipe the default `build/check` (it holds the other executor's and owner's `ci-workflow`, `nzm-scratch-*`, `phase04-*` dirs), so the required lane ran with `--out build/check-09-01`, removed afterwards. The standalone scripts (`core-tests`, `scenario-replay`, `core-mutants`) use `build/check/work` as planned.
3. Task 1 `<files>` also needed the sys.h state fields to compile the RED case; the RED failure is the pixel assertion at x = 10, not a compile error.

No auth gates. No stubs introduced (BG4 nibble and colour-window nibble are stored by design and listed in the claim as not_tested; the screen selector's sub path has no caller until plan 09-02).

## Known Stubs

None.

## Threat Flags

None. T-09-01 mitigated (12 preflight bounds plus the 8-bit hostile-write loop in ppu.window-tm-tsw); T-09-02 mitigated (controls and 8 killed mutants).

## Self-Check: PASSED

FOUND: tests/core/ppu_cases_window.h, c/core/sys.c, checks/mutants.tsv; commits 6af78dd, 5618e99, 770f1b0 are ancestors of HEAD; `grep -c '^ppu.window' checks/core-tests.expected` = 8, `grep -c '^sys-win-' checks/mutants.tsv` = 8, EXPECT_MUTANTS=47.
