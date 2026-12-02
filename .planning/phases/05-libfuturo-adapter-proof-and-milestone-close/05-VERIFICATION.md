---
phase: 05-libfuturo-adapter-proof-and-milestone-close
verified: 2026-12-01T00:00:00Z
status: gaps_found
score: 3/5 criteria verified outright; 2 verified only with scoped wording (see overclaims)
---

# Phase 5 Verification

Adversarial read of the docs, adapter sources, driver script and the retained `build/libfuturo-proof/{results.txt,controls.log}`. The adapter-proof driver, check.sh and phase4-runtime.sh were NOT run. Verdicts rest on the retained results file plus static reading.

## Per-criterion verdicts

| # | Criterion | Verdict | Evidence / reason |
|---|-----------|---------|-------------------|
| 1 | Byte-identical results through libfuturo, non-qualifying, owner checkout untouched | PARTIAL (honest in RESULT.md, overclaimed in requirement/roadmap wording) | results.txt: raw audio IDENTICAL; video IDENTICAL only after the adapter's 5-to-8-bit mapping is inverted (the RGB24 bytes crossing `lf_*` are not the runner's bytes); 5 of 9 progress columns identical; progress digest and video digest NOT reproducible; audio digest only as a reconstruction from assumed profile constants; guest report not observable. `owner_checkout_unchanged=yes`, `libfuturo_files_edited=0`, guard (HEAD plus status-sha256 on every exit path via trap, clone is `--local`) is present and sound; libfuturo HEAD still 4177a43e. RESULT.md is candid. LFU-01 text ("byte-identical to the headless runner") does not hold as written. |
| 2 | Refusal and negative controls, failed load preserves receiver, allocation-failure | VERIFIED | controls.log: 25 PASS, 0 FAIL, 5 allocation ordinals each with `live=0`, snapshot/media refusal, unsupported content/profile. Weakness: `control_wrong_expected_digest` compares the video hash with all-zeros, which can never pass; it proves little about oracle sensitivity. The input-removed and other-seed controls are the real sensitivity evidence. |
| 3 | Gap list classes six mismatches as profile rule or contract change with triggers; no speculative extension; sibling commit/route left to owner | VERIFIED | GAP-LIST.md has 7 rows covering all six named areas (+ time unit), each with class and trigger; "Owner decisions raised (not resolved)" present; no libfuturo commit made. Row 7 class is "profile rule (build); contract/authority question", a mixed label, acceptable. |
| 4 | Castle Platformer APU handshake established by source reading, consequence recorded | VERIFIED (static scope stated) | Spot check against pinned commit 79e2eb4e: Makefile line 4 `API_MODULES` is exactly the cited list (no snesgss); no `214[0-3]`/`APUIO` hit in fetched game files; commit-pinned submodule `reset-snes.s` line 112 is "Registers $2123 - $2133" and no APUIO hit; `interrupts.s` line 37 reads only `RDNMI`. Conclusion ("not required as far as static reading shows", Phase 6 before 7, G9 unchanged) follows. Doc states the remaining uncertainty and that this is a recommendation, not a decision. I did not fetch `routines/screen.s` (path guess failed; it lives in the submodule), so the WAI-loop claim is unchecked. |
| 5 | Milestone-close record: main green on canonical command, PRs triaged, roadmap/lessons updated, milestone label separate from version, release targeted or gates named | PARTIAL, honestly disclosed | docs/milestone-1-close.md says plainly the required lane was NOT run for Phase 5, cites only the Phase 4 pass (42/42) plus four standalone preflights, names gates G6/G7/G10/G11/G8/G9 with owner and next action, states no tag/version/release. So "main green on the canonical command" is not demonstrated for the final state; the criterion is unmet as literally written and the record does not pretend otherwise. REL-02/03 hold. |

## Requirements

| Req | Status | Note |
|-----|--------|------|
| LFU-01 | Overclaimed as `[x]` | Text says byte-identical; truth is scoped (see fix 1). |
| LFU-02 | Satisfied | |
| LFU-03 | Satisfied | |
| LFU-04 | Pending, correct | Left unchecked, gated. |
| PPU-03 | Satisfied (static) | |
| REL-01 | Overclaimed as `[x]` | "main is green" rests on the Phase 4 pass; Phase 5 lane unrun. The traceability row says "with stated scope" but the checkbox is plain `[x]`. |
| REL-02 | Satisfied | |
| REL-03 | Satisfied | |

## Other checks

- Unsupported words: no unqualified "works/accurate/compatible" claims in RESULT/GAP-LIST/close; every hit is in a negation or "not a claim" context.
- Copied libfuturo text: none found. Adapter sources carry no libfuturo license text, comments describe their own purpose, they include only the public header. (I did not diff against libfuturo bodies line by line; a similarity scan is not done.)
- Provenance wording: RESULT.md says the proof reuses libfuturo's dispatcher source compiled unmodified at build time with `-D` renames. Nothing of it is committed here. Consistent.
- Run identity: results ran on a dirty worktree (RESULT.md says so). Reference package was a fresh build, not the retained candidate; disclosed.

## Overclaims to fix (precise)

1. `.planning/REQUIREMENTS.md` LFU-01 line 77 and ROADMAP Phase 5 criterion 1: replace "byte-identical results" with the scoped claim: "raw audio byte-identical; raw video identical after a documented lossless inverse mapping; five progress columns identical; runner progress and video replay digests not reproducible through lf_* (GAP-LIST row 6)". Either keep the traceability row's "stated scope" wording and un-check the box, or amend the requirement text so `[x]` is true as written.
2. REQUIREMENTS REL-01 (line 107) and ROADMAP criterion 5: do not mark plain `[x]`. Mark partial, or reword to "main green evidenced by the last recorded lane pass (Phase 4, 42/42 at 5278d4bd54dc) plus standalone preflights; Phase 5 lane window pending owner yes".
3. `docs/milestone-1-close.md` line 8: the PR check names `szTheory/xkq` and a date of 2026-12-01; confirm the date (today is 2026-12-01 per session context, RESULT.md says the run was 2026-12-01) and fix whichever is wrong. ROADMAP "completed 2026-12-02" for Phase 5 and Phase 4 should match.
4. RESULT.md: describe `control_wrong_expected_digest` (all-zeros comparison) as a harness self-check, not as oracle-sensitivity evidence; the input-removed control is the sensitivity evidence. Optionally add a control that corrupts one byte of the actual output hash input.
5. PPU-03 doc item 4: add the submodule path (`snesdev-common/routines/screen.s`) for the `Screen__WaitFrame` citation; that line was not independently confirmed here.

Status: gaps_found (documentation overclaims in two requirement lines; no code or evidence defects found; no release/tag exists; no libfuturo edit occurred).
