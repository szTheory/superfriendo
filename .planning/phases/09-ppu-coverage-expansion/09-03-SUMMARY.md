---
phase: 09-ppu-coverage-expansion
plan: "03"
subsystem: ppu-core
tags: [ppu, mode-7, latch, mutants, claim, model-rule]
requires: [09-02]
provides:
  - mode 7 BG1 (8.8 matrix, 13-bit centre and offsets, M7SEL flips and screen-over modes, own write-twice latch shared with $210D/$210E) in c/core/sys.c, composed through the shared window and colour-math path
  - 14 ppu.m7-* cases and 8 sys-m7-* mutants; final Phase 9 mutant total 65 (66 rows)
affects: [09-04]
key-files:
  created:
    - tests/core/ppu_cases_m7.h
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
  - "snes_compose dispatches mode 7 or mode 1; snes_m1_color (colour math) uses it for both main and sub screen, so windows and math apply to mode 7 BG1 through one path."
  - "Signed 8.8 positions are floored with a division helper; no shift of a negative value, no address-taken locals (UBSan and WASM purity)."
  - "10 state words added and serialized; snes_ppu_math_pad shrank from 3 to 1 word to keep sizeof % 16 == 0."
metrics:
  tasks: 3
  commits: 2
status: complete
requirements-completed: [PPU-04]
plan_head_before: c6b2894b8800cea7c81c7db6cd0bd37e1f9ba8cf
plan_head_after: 12941ef37643054cf7b161607d98f83e31683c85
commits: 2
actuals:
  tokens: 16000
  tasks: 3
  commits: 2
---

# Phase 9 Plan 03: Mode 7 BG1 Summary

Mode 7 BG1 at model level with its own latch, 14 hand-derived cases each with a control, 8 mutants each killed by exactly its (corrected) declared cases, and a widened claim with separate not_tested lines. No hardware or accuracy claim.

## Commits

| Task | Commit | Content |
|------|--------|---------|
| 1 and 2 | c142dc4 | state, latch, compose branch, all 14 ppu.m7-* cases (written in one file in one pass, so Tasks 1 and 2 share a commit) |
| 3 | 12941ef | 8 mutants, EXPECT_MUTANTS 65, claim, DEV2-M5 total |

`commits: 2` is measured from the persisted ledger (`c6b2894..HEAD`); this SUMMARY commit follows.

## Evidence

- RED: with HEAD core files the test build fails (the m7 state fields do not exist). GREEN on the first run with the new core: 199 cases match the inventory, 14 `ppu.m7-*`, under ASan/UBSan.
- Every plan probe agreed with an independent hand evaluation of the rule table (a small script of R-M1..R-M7, not the core); no pixel probe was wrong.
- Frog Hop digests identical to the baseline before and after (direct `xkq-replay`): progress 6040542a...065856f, video 48c5250c...302cc5, audio 4df44a5c...d74fc; scenario-replay 40/40 held, exit 0, run again at the end.
- Mutant sweep: 65 mutants, each detected by exactly its declared cases; 48.1 s wall (user 147 s, 3.5x CPU) at 1-minute load about 9-14 (the 09-02 sweep was 32.7 s for 57 mutants at load 5; the extra time is mostly load). An earlier run took 55 s with two mismatches (below).
- Declared vs observed (all equal after correction):
  - sys-m7-sx16: ppu.m7-rotate90, ppu.m7-signext
  - sys-m7-mask13: ppu.m7-latch, offset-clip, rotate90, signext, tile0, transparent, wrap
  - sys-m7-offset-clip: ppu.m7-offset-clip, rotate90, signext, tile0, transparent
  - sys-m7-oob-boundary: ppu.m7-offset-clip
  - sys-m7-oob-mode3: ppu.m7-offset-clip, wrap, transparent, tile0
  - sys-m7-hflip, sys-m7-vflip: ppu.m7-flip
  - sys-m7-latch-shared: ppu.m7-latch, scale-half, rotate90, shear, signext
  - sys-win-tmw-as-tsw gained ppu.m7-layer-gates; no other earlier row changed.
- `checks/claim-lint.sh` (statement 195 bytes), inventory-lint, bash32-compat, `check-rights.sh --history` (clean, 4 reviewed dispositions) pass.
- `scripts/check.sh --lane required --out build/check-09-03`: PASS 48/48 required, 48 controls, 116.6 s wall (1:56) at 1-minute load about 9 at start and 20 at the end. Out dir removed. No golden embedded the PPU state size, so none was re-derived.

## Deviations from Plan

1. **[Plan wrong] Flip mutant shape `x ^ 0x7F` is equivalent.** It equals (255 - x) + 128, and 128 is a multiple of the plane's 32 px / 16 px period, so no case can kill it. Replaced by `256u - x` and `256u - y` (killed by ppu.m7-flip only).
2. **[Plan wrong] Declared sets.** The plan's candidates for oob-mode3 (tile0 only), offset-clip and latch-shared were incomplete or wrong; sets were re-derived from operands. The plane repeats every 32 px horizontally and 16 vertically, so errors that are multiples of those are invisible in wrap mode. Latch-shared is not killed by ppu.m7-offset-clip because CX cancels (px = Sx + HOFS).
3. **[Own derivation wrong, sweep corrected] mask13.** My first declared set (latch, signext) missed that any intermediate write value above 0x1FFF trips the bus-time preflight, so every case with a 13-bit register write byte of 0x20 or more is killed. Re-derived by that byte rule; the sweep matched.
4. **[Rule 2 - test strength] ppu.m7-rotate90 and ppu.m7-signext run at M7SEL 0x80.** Under wrap a lost sign extension (error of 256*k px) is hidden by the periodic plane; with transparent outside the sx16 mutant is killed.
5. **[Process] Tasks 1 and 2 share one commit** (one test file written in one pass); RED was shown by restoring the HEAD core files for one run and putting the edits back (no stash used).
6. The struct pad shrank to 1 word (plan said only "raise XKQ_SNES_PPU2_WORDS by 10").

No auth gates. No stubs. 09-02's note on the packed compose return was honoured (no out-params).

## Known Stubs

None.

## Threat Flags

None. T-09-05 mitigated (extreme values 0x1FFF, 0xFF00, -1100, 1200 run under the sanitized build; products in 32-bit signed with bounded operands; every VRAM index masked; raw fields bounded in the preflight). T-09-06 mitigated (control in every case, 8 mutants with exact sets, interleaved-latch order asserted in ppu.m7-latch).

## Self-Check: PASSED

FOUND: tests/core/ppu_cases_m7.h, c/core/sys.c, checks/mutants.tsv, claims/ppu-model-001.claim; commits c142dc4 and 12941ef are ancestors of HEAD; `grep -c '^ppu.m7' checks/core-tests.expected` = 14, `grep -c '^sys-m7-' checks/mutants.tsv` = 8, `grep -c '^EXPECT_MUTANTS=65$' checks/core-mutants.sh` = 1.
