---
phase: 09-ppu-coverage-expansion
verified: 2026-12-02T09:45:00Z
status: passed
score: 4/4 roadmap criteria verified (PPU-04 satisfied at model level); 2 non-blocking warnings
covered_files:
  - .planning/phases/09-ppu-coverage-expansion/09-01-PLAN.md
  - .planning/phases/09-ppu-coverage-expansion/09-01-SUMMARY.md
  - .planning/phases/09-ppu-coverage-expansion/09-02-PLAN.md
  - .planning/phases/09-ppu-coverage-expansion/09-02-SUMMARY.md
  - .planning/phases/09-ppu-coverage-expansion/09-03-PLAN.md
  - .planning/phases/09-ppu-coverage-expansion/09-03-SUMMARY.md
  - .planning/phases/09-ppu-coverage-expansion/09-04-PLAN.md
  - .planning/phases/09-ppu-coverage-expansion/09-04-SUMMARY.md
  - .planning/phases/09-ppu-coverage-expansion/09-05-PLAN.md
  - .planning/phases/09-ppu-coverage-expansion/09-05-SUMMARY.md
  - .planning/phases/09-ppu-coverage-expansion/09-06-PLAN.md
  - .planning/phases/09-ppu-coverage-expansion/09-06-SUMMARY.md
  - .planning/phases/09-ppu-coverage-expansion/09-07-PLAN.md
  - .planning/phases/09-ppu-coverage-expansion/09-07-SUMMARY.md
  - .planning/phases/09-ppu-coverage-expansion/09-08-PLAN.md
  - .planning/phases/09-ppu-coverage-expansion/09-08-SUMMARY.md
  - c/core/sys.c
  - c/core/sys.h
  - checks/core-tests.expected
  - checks/mutants.tsv
  - claims/owner-local/scenario-prism-pad-001.claim
  - claims/ppu-model-001.claim
  - fixtures/prism-pad/prism-pad.s
  - tests/core/ppu_cases_m7.h
  - tests/core/ppu_cases_math.h
  - tests/core/ppu_cases_window.h
covered_digest: "v4:sha256:6338eeaa10423c39f62b1624251638b149862803f2d295d0399f3c258097a409"
behavior_unverified: 0
overrides_applied: 0
---

# Phase 9: PPU Coverage Expansion Verification Report

**Phase Goal:** A second original scenario, built from in-repo generators and the pinned cc65, exercises windows, colour math, mode 7 and mid-line effects on the modelled PPU, with hand-derived expectations, negative controls, mutants and honest not-tested lines.
**Verified:** 2026-12-02 (independent re-run on HEAD c279657, clean tree)
**Status:** passed (model level only; no hardware, accuracy or compatibility claim exists or is made here)
**Re-verification:** No, initial verification

## Checks I ran myself (separate CHECK_OUT dirs, deleted afterwards)

| Check | Result |
|-------|--------|
| `checks/core-tests.sh` | exit 0, 199 cases match `core-tests.expected`, none skipped |
| `checks/core-mutants.sh` | exit 0, preflight 65 mutants + survival control; "65 mutant(s) each detected by exactly its declared cases" |
| `checks/scenario-replay.sh` (Frog Hop) | exit 0 |
| `checks/prism-build.sh` | exit 0, reproducible ROM 548528ec...6fee, 32768 bytes |
| `checks/prism-replay.sh` | exit 0: short 27/27, wm 59/59, hd 40/40, m7 50/50; boundary and 65-assert refusal pass |
| `checks/prism-replay.sh --control` | seven controls each fail with their own reason (prism.wram-wrong, pixel-wrong, input-dropped, expect-refused, verdict-guard, content, stamp-stale) |
| `claim-lint`, `inventory-lint`, `bash32-compat` | exit 0 |
| `check-rights.sh --history` | exit 0, clean files=620 blobs=1471 |
| `check-ledger.sh` | exit 0, clean rows=48 |

## Goal Achievement

### Roadmap success criteria

| # | Criterion | Verdict | Evidence |
|---|-----------|---------|----------|
| 1 | Original assets only, ledger rows, rights pass | VERIFIED | `fixtures/prism-pad/*` all `in-repo-original`; the 9009-byte asset blob is `generated-build-only` (never committed); ROM is built by pinned cc65 and only pinned by `rom.sha256`. No added file other than text; largest added non-planning text file 263 KB is `core_tests.c` (source). No binary at all was added, so the 32 KiB bound holds. check-rights and check-ledger (both directions) pass. |
| 2 | Windows, colour math, mode 7, mid-line effects: hand-derived, semantic, each with a negative control | VERIFIED (see W2) | 8 `ppu.window-*`, 16 `ppu.math-*`, 14 `ppu.m7-*` cases, each with a control that changes the asserted pixel; Prism Pad asserts 68 hand-derived pixels. "Mid-line" is delivered as line-boundary HDMA effects (`ppu.math-hdma-bands`, `ppu.m7-hdma-lines`, Prism Pad `hd`); sub-scanline timing is an explicit `not_tested` line. |
| 3 | New PPU code has registered mutants, each killed by a case | VERIFIED (see W1) | 26 new mutants (8 sys-win, 10 sys-math, 8 sys-m7); the full sweep reports each detected by exactly its declared set. |
| 4 | Claims state profile, rung, not-tested; no hardware/accuracy/compat claim | VERIFIED | `ppu-model-001` (diagnostic-only, L0) and `scenario-prism-pad-001` (s0-ntsc-lorom, L4, owner-local). Every item you listed is a separate `not_tested` line: EXTBG/$2133, direct colour, OBJ in mode 7, y+1 quirk, origin masking, modes 0 and 2-6, sub-scanline timing for windows, colour math and mode 7, MR-C1. claim-lint passes. |

### Requirement coverage

| Requirement | Status | Evidence |
|-------------|--------|----------|
| PPU-04 | SATISFIED (model level) | Criteria 1-4 above; Frog Hop still passes (`scenario-replay` exit 0). |

## Skeptical probes

**(a) Independence of hand-derived expectations.** I re-derived from the rule tables, not from core output:
- Window (5): single [10,20]; logic OR/AND/XOR/XNOR table at probes 12, 17, 25, 40; W1-inverted OR; one-window ignores logic; no-enable invert. All match the asserted pixels.
- Colour math (5): add (15,23,7)=0x1EEF; add+half (7,11,3)=0x0D67; clamp (31,20,31)=0x7E9F; subscreen half (7,13,6)=0x19A7; transparent-operand half skipped. All match.
- Mode 7 (5): identity probes (255,223)->10, (17,3)->3, (8,8)->12; 2x scale; rotate-90 (0,0)->9, (10,0)->1; offset clip -1100 -> ox=-76 -> (100,0)->12; tile-0 fill. All match.
- Prism Pad m7 pixels (8+): f20 (255,223)=0x53f4, (8,8)=0x53ff; f26 (10,0)=0x095e; f36 (0,0)=0x5294, (255,0)=0x529f, (247,7)=0x2306; f46 (72,8)=0x53ff, (255,223)=0x53f4, and the palette colour arithmetic (p1, p2, p3, p4, p9, p10, p12). All match.
- All derivations use the plan rule tables; none depends on a run. The cases carry the arithmetic in comments.

**(b) Mutants die by exactly their declared sets.** Full sweep passes (declared-set equality is enforced by the script, `mutants.mismatch` otherwise). I also applied 20 mutants of my own (in a throwaway copy) to the core tests: 18 killed with a specific case (clamp-before-half, subscreen gated by TMW, OBJ nibble, COLDATA bit gating, clip/prevent swap, XOR-as-OR, AND-as-OR, one-window-uses-logic, M7 oy uses CX, py uses B, char high/low byte, offset clip sign, half-under-clip, OBJ palette 191/192 edge, backdrop enable bit, subscreen backdrop operand, M7 over mode 3, M7 over mode 1 as transparent). One was a no-op placeholder of mine (ignore). One real survivor, see W1.

**(c) Negative controls fail with their own reason.** The seven prism-replay controls each print a distinct reason. As an extra, I broke the mode-7 offset clip in a temp copy of the repo: `core-tests` failed in `ppu.m7-rotate90`, and the Prism Pad `m7` replay failed at pixels m7f46-0-0, m7f46-63-0, m7f46-0-100 while short, wm and hd stayed green, so the pixel files really bind the core.

**(d) Claims honest.** No "accurate", "compatible", "hardware" assertion on statement lines; the statements say "model", "matching hand-derived values for original in-test guests". The Prism Pad claim records run id and commit and says "single local run, not hosted, not repeated".

**(e) Rights.** No third-party asset or commercial ROM; ledger rows both ways verified by the script; history scan clean.

**(f) Scope.** Diff since f52a0fe and 3566fe9..HEAD touches only c/core, tests/core, checks, claims, fixtures/prism-pad, scripts, tools, docs/checks.md, docs/decisions deviations (DEV2-M5 and a one-line status), fixtures/LEDGER.tsv and .planning. `checks/wasm-replay.sh` and `consumer/replay.c` changed only before 3566fe9 (Phase 8). No tags, no `.github`, no libfuturo path, no gate decision file for G6, G7, G10, G11. No WASM run in Phase 9 (evidence stays scoped to 3c063a6).

## Warnings (non-blocking)

**W1 (closed 2026-12-02 by declaration). Mode 7 floor division of a negative fractional position is unpinned.** Closure: `claims/ppu-model-001.claim` and `claims/owner-local/scenario-prism-pad-001.claim` now carry a `not_tested` line for negative fractional mode 7 positions (floor rule is a model choice, no registered mutant pins it) and the MR-C1 half-colour model choice; the case and `sys-m7-floor-trunc` mutant (suggested name) remain unregistered, so the rule itself is still unpinned. Original finding: Rule R-M6 says px = X >> 8 (arithmetic floor). My mutant replacing `snes_m7_floor` with truncating `v / 256` survives the entire core-tests suite (exit 0) and no registered mutant covers it. All negative-position cases use matrices that give integer positions (HOFS -64, -8, -76), and the half-scale cases use non-negative positions. The claim does not list it under `not_tested`. Hardware floors, so the code is probably right, but the rule is unverified and the claim is silent. Suggested fix: one `ppu.m7-*` case with M7SEL 0x80, A=D=0x0080 and a negative offset giving X in (-256,0) (for example HOFS=-1, expect backdrop), plus a `sys-m7-floor-trunc` mutant (needs a DEV2-M5 count ruling), or add a `not_tested` line. Also: the half-before-clamp order has a case (`ppu.math-clamp`, my clamp-before-half mutant is killed) but no registered mutant; the mutants.tsv comment says so openly.

**W2. MR-C1 deviates from the adversarial correction and probably from hardware.** 09-ADVERSARIAL item 4 and 09-CONTEXT say half is NOT applied when the operand is the fixed colour; the plans pinned the opposite (Fullsnes reading) as model rule MR-C1. It is disclosed in the claim as a `not_tested` line, pinned by cases and a mutant (`sys-math-half-fixed-skipped`), so the claim stays honest, and the claim says the 09-CONTEXT reading would change those pixels. Not a Phase 9 failure, but the owner should know that the shipped model rule may disagree with the hardware; any later hardware evidence rung must revisit it.

## Housekeeping for the orchestrator (not code defects)

- `.planning/ROADMAP.md` Phase 9 plan checkboxes are still `[ ]` and the Phase 9 list entry is unchecked; STATE and the progress table need the Phase 9 completion update. ROADMAP plan line for 09-02 says "9 mutants" and 09-01..03 counts differ slightly from the final 8/10/8; cosmetic.
- This report is not a consumer of the verified-ledger; I did not edit core or test code.

## Gaps Summary

No blocking gaps. Phase 9 achieves PPU-04 at model level with reproducible build, 38 new semantic cases with controls, 26 mutants each killed by their declared cases, a second original scenario with 68 hand-derived pixels, and an honest claim set. Fix W1 (or declare it not_tested) before relying on negative mode 7 fractional positions.

_Verified: 2026-12-02_
_Verifier: Claude (gsd-verifier)_
