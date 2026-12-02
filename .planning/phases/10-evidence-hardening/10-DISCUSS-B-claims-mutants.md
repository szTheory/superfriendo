# Phase 10 discuss, lens B: generated claims report (HRD-03) and mutants (HRD-04)

Read-only investigation 2026-12-02; nothing was run, so every "killed by" set below is a hand derivation the plan must confirm by sweep.

## 1. Claims report (HRD-03)
Facts read: claims are `key=value` files (`id status profile rung statement evidence= not_tested= reviewed`, L3 adds `expected_note=`);
`checks/claim-check.sh` already writes `build/check/work/claim-summary.txt` (per claim rung, profile, worktree, one `not tested:` line per entry),
but it is untracked, carries a worktree value, and is not compared with anything. `claims/owner-local/*.claim` (Frog Hop, Prism Pad) sit outside `claims/*.claim`.
`ppu-model-001` alone has 25 not_tested lines.

Design: a committed, generated, deterministic report plus a drift check, no new dependency.
- New `checks/claims-report.sh` (bash, `LC_ALL=C`, ASCII only). `--write` regenerates `docs/claims-report.md`; `--check` (the lane command) regenerates to a temp file and `diff`s.
- Content per claim, sorted by id: id, status, profile, rung with name (L0 diagnostic ...), statement, each evidence id with its inventory rung, every not_tested line verbatim, reviewed date.
  Owner-local claims go in a second section marked "owner-local, citable only on its recorded run". Footer: counts per rung and "no hardware profile confirmed" (reuse the clause logic of claim-check).
  Excluded on purpose: worktree state, timestamps, commit ids, run results (those vary; PASS evidence stays claim-check's job).
- Inventory row: id `claims-report`, lane required, rung L0, cmd `/bin/bash checks/claims-report.sh --check`, timeout 30,
  control `/bin/bash checks/claims-report.sh --control`, control_reason `claims.report-drift`, why "a claim, its rung or a not_tested line changes without the generated report changing".
  Weight 1, depends on `claim-check` in `checks/dag.tsv`; append the id to `checks/inventory.ids`; add the row to docs/checks.md (the existing rows all have one). Time: reads about 14 small files, under 2 s.
- Control (negative, mirrors claim-check's temp-copy style): copy claims to a temp dir, delete one not_tested line (second control: flip a rung), run `--check` against the committed report, require exit 1 with `FAIL-REASON: claims.report-drift`; positive control: untouched copy passes.
  Also fail with `claims.report-uncovered` if a claim file has no section or the report names an id with no file.
- `claim-lint --corpus` scans docs/, so the report is also checked for unqualified works/accurate wording for free.
- Not a hardware claim: report header states the rungs are evidence kinds (RUNGS.md), no ranking.
- Autonomous default; no owner decision. Open choice for the plan: file location `docs/claims-report.md` (recommended, linted) vs `claims/REPORT.md` (would sit next to the `claims/*.claim` glob; avoid).

## 2. Decision index note (HRD-05 part)
The "decision index" is the Key Decisions table in `.planning/PROJECT.md` (STATE.md line 102 says so; docs/decisions has no index file).
`claims/RUNGS.md` already carries "L4 means replay reproducibility against the repo's own model, not an independent oracle". Add one Key Decisions row:
"L4 means replay reproducibility only | a recording reproduces its recorded outputs on this build; hand-derived expectations are model self-consistency; no compatibility or hardware meaning | Accepted (RUNGS.md note)". Autonomous; wording only.

## 3. Mutant cap and DEV2-M6
Facts: `checks/core-mutants.sh:74` pins `EXPECT_MUTANTS=65` (66 rows with `none`); preflight fails on any other count. The cap history is in `docs/decisions/phase2-deviations.md` lines 27-34:
M1 (12 plus none), M2 (14), M3 (20), M4 (39), M5 (65; "any further mutant needs a new ruling"). All were `ack=autonomous-default` orchestrator rulings, each widening by a named batch.
Sweep cost: 48.1 s wall standalone at load 9-14 (user 147 s, 3.5x CPU), 53 s as a lane row, row timeout 300 s; required lane 98 s (ae19a05), target 150 s idle / 240 s loaded.
DEV2-M6 must decide: (a) the new ceiling, (b) whether the cap is a count or a time budget, (c) what happens at the next overflow, (d) the ack class (roadmap/owner approval of Phase 10 HRD-04 names the ruling, so cite the 2026-12-02 approval; the count itself is still an autonomous default).
Options: A) raise to a named count again (65 + the batch below = 78), same "any further needs a ruling". Simple, repeats the ratchet.
B) Count ceiling 80 plus a time trigger: the sweep must stay under 90 s wall at idle; if a batch would exceed it, new mutants go to a scheduled row, not the required lane. C) drop the pin: loses the guard against silent mutant deletion; reject.
Recommendation: B. Keep EXPECT_MUTANTS exact (78) so deletion is still caught, record 80 as ceiling and the 90 s trigger in DEV2-M6; measure the sweep before and after.
Lane impact: about 0.8 s per mutant in-lane, so 13 more means about +11 s on core-mutants, required lane about 110 s idle (under 150).

## 4. Mode 7 floor vs trunc (09-VERIFICATION W1, `sys-m7-floor-trunc`)
Source today (`c/core/sys.c:962-964`): `static int32_t snes_m7_floor(int32_t v) { return v >= 0 ? v / 256 : -((-v + 255) / 256); }` = floor. Rule R-M6 (09-03-PLAN.md:80): "px = X >> 8 and py = Y >> 8 (arithmetic floor)". So the source matches the model rule; only the pin is missing.
Hand case `ppu.m7-floor-neg`: M7SEL 0x80 (outside plane is transparent), A = D = 0x0080, B = C = 0, CX = CY = 0, HOFS = -1, VOFS = 0, tile (0,0) pixel non-zero, TM = 1.
Probe x = 0, y = 0: ox = clip(-1 - 0) = -1, ix = -1, X = 0x80 * -1 + 0 = -128, floor(-128/256) = -1 so px = -1 is outside and the pixel is the backdrop; trunc gives 0, so tile pixel (0,0) shows. Probe x = 1: ix = 0, px = 0 in both (control). Mirror with VOFS = -1 for py.
Mutant: old `return v >= 0 ? v / 256 : -((-v + 255) / 256);` (occurs once) new `return v / 256;`, expect `core=ppu.m7-floor-neg`. Also feasible for the second sibling, since px and py share the helper: one mutant covers both.
Expected kill set: only the new case, because the earlier negative cases (HOFS -64, -8, -76) all give integer positions (W1 finding).
After landing: replace the not_tested line "mode 7 position rounding for a negative fractional position ..." in `claims/ppu-model-001.claim` and the matching line in `claims/owner-local/scenario-prism-pad-001.claim` with "the floor rule is the model's R-M6, hardware rounding not tested"; the claims report (section 1) then regenerates.

## 5. Phase 8-9 core code without a registered mutant
Phase 8 added no core logic: its code is `checks/` shell, `consumer/replay.c` (34 lines) and `checks/wasm-replay.sh`; those are covered by their own controls (determinism control, spc700-vectors-full DIV-mutant control), not by mutants.tsv. State that in the plan; no mutant row.
Phase 9 has 26 mutants (8 window, 10 math, 8 mode 7) but gaps. Proposed batch (every old text confirmed to occur exactly once in c/core/sys.c by grep -cF; kill sets to be derived by hand, then confirmed by sweep):
1. sys-m7-floor-trunc (section 4).
2. sys-m7-s13-sign: `if ((raw & 0x1000u) != 0u) v -= 0x2000;` to `v -= 0;`. Negative CX/CY/HOFS cases.
3. sys-m7-clip-neg: `return n >= 0 ? m : m - 1024;` to `return m;`. ppu.m7-offset-clip (n = -1100) likely.
4. sys-m7-oob-low: `px < 0 ||` to `px < -1 ||` (the old text occurs once). Killed by the new floor case (px = -1).
5. sys-m7-fill-tile0: `if (over == 3u)` to `if (over == 1u)`. ppu.m7-tile0 likely.
6. sys-hdma-repeat-bit: `(counter & 0x80u) != 0u ? 2u : 0u` to `(counter & 0x40u) != 0u ? 2u : 0u`. ppu.hdma-counter likely.
7. sys-hdma-init-start: `s->snes_dma_regs[c][8] = s->snes_dma_regs[c][2];` to `[3]`.
8. sys-hdma-indirect-step: `at = (at + 2u) & 0xFFFFu;` to `+ 1u`. ppu.hdma-indirect.
9. sys-hdma-mode3-length: `{1u, 2u, 2u, 4u, 4u}` to `{1u, 2u, 2u, 2u, 4u}`. ppu.hdma-patterns.
10. sys-hdma-zero-ends: `if (counter == 0u) {` to `if (counter == 0xFFu) {`.
11. sys-hdma-refuse-pattern: `(s->snes_dma_regs[c][0] & 7u) > 4u` to `> 5u`. Needs a pattern-5 refusal assertion; if none exists, add one tiny case or drop the row.
12. sys-render-brightness-div: `((raw & 31u) * brightness) / 15u;` to `/ 16u` (the bare `/ 15u;` occurs 3 times, so use the full red/green/blue line).
13. sys-render-forceblank: `(s->snes_ppu_inidisp & 0x80u) == 0u && brightness != 0u` to `(s->snes_ppu_inidisp & 0x80u) == 0u`.
Total 13, so 65 + 13 = 78. Rows 5, 11-13 are the likeliest to need a new case or to be equivalent; the plan drops any row the sweep shows is equivalent (document it as the file already does for dsp pitch).
Also noted in 09-VERIFICATION: the half-before-clamp order has a case but no mutant; add it as a 14th only if M6 ceiling 80 is accepted (`v = v >> 1;` to move after clamp is multi-line, so probably infeasible with single-line unique-old-text; skip).

## 6. not_tested lines the plan must carry or add
- Keep: all existing ppu-model-001 lines except the negative-fraction line (replaced, section 4).
- Add: "fuzz/snapshot parser: not_tested until Phase 11" belongs to lens A; here add to the report: "claims report lists claims; it does not validate their statements".
- Add: "mutant kills prove the cases detect these single-line substitutions only; they are not coverage of every Phase 8-9 expression and not a hardware claim".
- Add: "consumer/replay.c and wasm-replay.sh are guarded by controls, not mutants".

## 7. Owner decisions needed
None blocking. Autonomous defaults to record: DEV2-M6 (recommend B above), report location and name, the Key Decisions L4 row. Confirm at discuss only if the owner wants a different ceiling than 80 or wants the report under `claims/`.
