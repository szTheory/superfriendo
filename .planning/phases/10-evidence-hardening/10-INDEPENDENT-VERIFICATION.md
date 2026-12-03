# Phase 10 Independent Verification of Phases 8 and 9 (and the Phase 10 hardening work)

**Verifier:** fresh-context Claude agent (gsd-verifier role), 2026-12-02.
**Frozen candidate Y:** `cfb58c44faf24ff8b671c60590c91dca97b1e862`, exported as a single-commit clone (`b3d6d0f frozen candidate export`) at
`/private/tmp/claude-501/-Users-USER-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify.OgFZrG/clone`.

## Independence statement (read first)

- Independence here is **context freshness only**. Same model family, same repository conventions, same checkers. I had read no plan, no earlier report and no `10-*` file before Part A.
- The clone is a **single commit**. Any history-based check (`check-rights.sh --history` reported `RIGHTS clean files=576 blobs=0`) scans one commit and is **not** an independent review of history.
- **Read, not reproduced:** the Phase 8 WASM/WASI window (3c063a6), the retained scheduled-lane log (git-ignored `build/evidence`, absent), the full 256,000-vector spc700 run (the pinned vector cache is git-ignored and absent from the clone; I did not fetch it), all hosted CI, `scripts/check.sh` in any lane.
- Part A below was written to disk before the withheld bundle was opened. Part B (after Part A) compares with the withheld material.

## Part A: findings from the clone alone

### Method

Goal-backward from the Phase 8 and 9 goals and success criteria in `.planning/ROADMAP.md` (Phase 8 about line 340, Phase 9 about line 355), looking for the weakest evidence per claim. All commands ran with `/bin/bash` inside the clone, long ones in the background. My own mutants ran through a temporary copy of `checks/core-mutants.sh` pointed at my own table (the real script, its build and its per-case runner), so the observed failing sets are the real ones. Mutations of scripts ran in a second throw-away copy (`out/c3`), never in the tracked clone files; `git status --porcelain` in the clone was empty after every probe (probe files were backed up and restored).

### Verdict (Part A)

**passed, with warnings.** No blocker (B) found. Every check that the phase says passes did pass when I ran it, and every control I ran fired with its own reason. The warnings are places where a claim or registered mutant is **narrower than its wording**: the hand-written cases do not pin some rules to the degree the not_tested and claim text suggests, and a few guards inside the new scheduled scripts have no negative control. Warnings are listed under Gaps.

### Checks run (all in the clone, exit codes as observed)

| Check | Result |
|-------|--------|
| `checks/core-tests.sh` | exit 0, `core-tests: 201 cases match checks/core-tests.expected; none skipped` |
| `checks/core-mutants.sh --preflight` and full | exit 0, `core-mutants: 77 mutant(s) each detected by exactly their declared cases` (77 `MUTANT` lines, none surviving, none mismatched) |
| `checks/core-mutants.sh --control` | exit 1, `MUTANT none survived`, `FAIL-REASON: mutants.survived` (expected) |
| `checks/claim-lint.sh`, `checks/inventory-lint.sh`, `checks/bash32-compat.sh` | all exit 0 |
| `checks/claims-report.sh --check` | exit 0, `13 claim sections match a fresh generation and cover every claim file` |
| `checks/claims-report.sh --control` | exit 1, three controls shown rejected, last line `FAIL-REASON: claims.report-drift` (expected) |
| `checks/fuzz-parsers.sh` | exit 0, 19 s: rec 300000, header 60000, facade 8000 accepted/refused counts non-zero, outcome digests printed |
| `checks/fuzz-parsers.sh --control` | exit 1, last line `FAIL-REASON: fuzz.planted-oob`; rec plant died after 20 inputs, header plant after 9, allowlist selftest fired `fuzz.unknown-refusal`, clean run passed |
| `checks/check-rights.sh --history` | exit 0, `RIGHTS clean files=576 blobs=0` (single commit caveat above) |
| cc65 pin (`scripts/cc65-toolchain.sh --verify`, used by the rows) | passes (the rows below ran) |
| `checks/prism-build.sh` and `--control` | exit 0 `reproducible ROM 548528ec3736...6c8fee (32768 bytes)`; control exit 1 `prism.control-detected`, five mutations each own reason |
| `checks/prism-replay.sh` and `--control` | exit 0: short 27/27, wm 59/59, hd 40/40, m7 50/50, digests equal on a second m7 run, boundary pair, 65-assert refusal; pixels = 32 + 13 + 23 = **68** (matches the claim). Control exit 1 `prism.replay-control-detected`, seven mutations each own reason |
| `checks/scenario-build.sh`, `checks/scenario-replay.sh` and both `--control` | exit 0 (ROM `c1de745f...0dc03`); controls exit 1 with `scenario.control-detected` and `scenario.replay-control-detected` |

### Own mutants of `c/core/sys.c` (not registered; run through the real mutant runner against the full core case set)

Declared set was a placeholder (`ppu.m7-floor-neg`), so every row printed either `detected`, `survived`, or `mismatch ... observed=<set>`; the observed sets are the real killers. 32 mutants in two sweeps (29 + 3).

| # | Mutant (old -> new) | Result |
|---|---------------------|--------|
| 1 | `py < 0 \|\|` -> `py < -1 \|\|` | killed (`ppu.m7-floor-neg` only) |
| 2 | `py > 1023` -> `py > 1024` | **SURVIVED** |
| 3 | floor `-((-v + 255) / 256)` -> `-((-v + 254) / 256)` | **SURVIVED** |
| 4 | floor `v >= 0 ?` -> `v > 0 ?` | survived (equivalent: both give 0 at v = 0; control for the sweep) |
| 5 | floor `-((-v + 255) / 256)` -> `-((-v + 128) / 256)` (round half away from zero) | **SURVIVED** |
| 6 | floor positive side -> `(v + 128) / 256` | killed (`ppu.m7-floor-neg, ppu.m7-scale-half, ppu.m7-shear`) |
| 7 | plane `(py >> 3) * 128u` -> `* 127u` | killed (6 m7 cases) |
| 8 | char `tile * 64u` -> `* 63u` | killed (12 cases) |
| 9 | char high byte `(w*2u+1u)` -> `(w*2u)` | killed (14 cases) |
| 10 | `cx * 256)` -> `cx * 255)` | killed (`ppu.m7-offset-clip, ppu.m7-rotate90, ppu.m7-signext`) |
| 11 | `cy * 256)` -> `cy * 257)` | survived (near-equivalent: +128 on a numerator that is an exact multiple of 256 cannot change the floor) |
| 12 | `B * iy` -> `B * ix` | killed (`ppu.m7-rotate90, ppu.m7-shear`) |
| 13 | `if (over == 2u) return 0u;` -> `return 1u;` | killed (5 cases) |
| 14 | m7 compose `(enable & 1u)` -> `(enable & 3u)` | **SURVIVED** (TM bit 1 in mode 7 never exercised) |
| 15 | m7 compose window gate `screen` -> `0u` (sub screen uses TMW not TSW) | **SURVIVED** |
| 16 | `m - cy` oy term: `vofs - cy` -> `vofs + cy` | **SURVIVED** (see W3) |
| 17 | colour math `m - o` -> `o - m` | killed (`ppu.math-clamp, math-half, math-sub`) |
| 18 | `clip != 0u -> main_rgb = 0u` removed | killed (`ppu.math-clip-black, ppu.math-color-window`) |
| 19 | backdrop enable bit `>> 5` -> `>> 4` | killed (`ppu.math-layers`) |
| 20 | layer enable `(adsub >> layer)` -> `(adsub >> (layer & 1u))` | **SURVIVED** (BG3 colour-math enable bit untested) |
| 21 | subscreen transparent test `== 5u` -> `== 4u` | killed (4 cases) |
| 22 | clip field `& 3u` -> `& 1u` | killed (`ppu.math-color-window`) |
| 23 | prevent field `& 3u` -> `& 1u` | killed (`ppu.math-color-window`) |
| 24 | fixed colour B `& 0x1Fu` -> `& 0x0Fu` | killed (`ppu.math-clamp`) |
| 25 | window nibble `sel >> 4` -> `sel >> 3` | killed (`ppu.math-window-subscreen, ppu.window-layers`) |
| 26 | window logic `& 3u` -> `& 1u` | killed (`ppu.window-logic`) |
| 27 | red brightness `/ 15u` -> `/ 16u` | killed (many) |
| 28 | blue channel mask `& 31u` -> `& 15u` in brightness | killed (many) |
| 29 | HDMA offsets `{0,1,2,3}` -> `{0,1,2,2}` | killed (`ppu.hdma-patterns`) |
| 30 | m7 write pair masked `& 0xFFFFu` | survived (equivalent: the stored value is masked afterwards) |
| 31 | `sx` `: x` -> `: x + 0u` | survived (equivalent) |
| 32 | (the `none` survival control of the runner, run in both sweeps) | survived as designed |

Of 28 non-equivalent mutants, **8 survived** (rows 2, 3, 5, 14, 15, 16, 20, plus 11 which I class as near-equivalent). Three of the survivors (3, 5 and the shape of 2) sit directly on the Phase 10 floor fix.

### Own mutants / probes of scheduled-row and Phase 10 script code

| # | Target | Mutation or probe | Result |
|---|--------|-------------------|--------|
| S1 | `checks/prism-replay.sh` | remove the `[ "$ok" != "$n" ]` held-equals-asserted guard | `--control` still ends `prism.replay-control-detected` (**survives its own control**: no control exercises that guard) |
| S2 | `checks/prism-replay.sh` | remove the second-m7-run digest comparison and the `-z "$FIRST"` guard | `--control` still `prism.replay-control-detected` (**survives**: no `digest-unstable` control) |
| S3 | `checks/fuzz-parsers.sh` | disable the reach gate in `reach_gap` (`if (0 && ...)`) | with `XKQ_FUZZ_N=100` the clean script fails `fuzz.reach-gap` (the gate does fire); with the gate disabled the same run passes (exit 0) and `--control` still ends `fuzz.planted-oob` (**the control cannot see the reach gate being removed**; the gate itself is live) |
| S4 | `tests/fuzz` reach | plant `if ((reset & 0xFFu) == 0x7Bu) read rom[byte_count]` (about 1/256 of valid headers) in a copy of `sys.c` | found at header input 8964 (`fuzz.sanitizer-abort`) |
| S5 | `tests/fuzz` reach | plant `if (reset == 0x8123u) read rom[byte_count]` | **not found** by the default seed and budget (`fuzz-parsers: ... wall=18s`, exit 0). Consistent with the script's own text ("NOT coverage guided: a clean run proves only that N seeded inputs survived") |
| S6 | allowlist drift preflight | add `return "snes.zzz-new"` to `sys.c` | fails closed before any compile: `FAIL-REASON: fuzz.allowlist-drift ... "snes.zzz-new"` |
| S7 | `checks/spc700-vectors-full.sh` | not runnable (vector cache absent, exits 2 `ENV:`); only read | not mutated; see attack 5 |

### Own wrong-expectation probes (restored after each; clone clean)

| Probe | Result |
|-------|--------|
| m7 pixel f20 (8,8) `0x53ff` -> `0x53fe` | `prism-replay` exit 1: `assert-detail m7f20-8-8 got 21503 expected == 21502`, **but labelled** `FAIL-REASON: prism.wram-wrong m7 recording: 49 of 50` |
| wm `guest.wram.1f42.2 == 80` -> `81` | fails earlier, `FAIL-REASON: prism.expected-stale a committed expected file differs from the model` |
| hd first pixel assertion set to `0x0000` | exit 1, `ASSERT-FAIL hdf10-blend`, `39 of 40` held, labelled `prism.wram-wrong` |

### Phase 10 attacks (claims report, fuzz, mutants), probes run

| Probe | Result |
|-------|--------|
| claims-report: delete one `not_tested` line in a claim copy | `claims.report-drift` |
| claims-report: flip a rung in a claim copy | `claims.report-drift` |
| claims-report coverage-only: delete the mode 7 not_tested line from the report (it appears in two claims) | `claims.report-uncovered` names the other claim, so duplicate lines across claims do not mask one another |
| claims-report coverage-only: alter a not_tested line in place | `claims.report-uncovered` |
| claims-report: regenerate with `--write` after deleting a not_tested line | passes (expected: the diff is the review artefact) |
| claims-report: add a claim under `claims/sub/` or named `*.claim.txt` | **not detected** (both passes enumerate with the same `list_claims`) |
| claims-report: change `reviewed=` only | not detected (the report does not carry it) |

### Success criteria

**Phase 8**

| # | Criterion | Status | Evidence |
|---|-----------|--------|----------|
| 1 | Scheduled row runs all 256,000 pinned spc700 tests with a control the 2,048 sample misses | **read, not reproduced** | `checks/spc700-vectors-full.sh` header and logic read: pin preflight, 256 files x 1,000 tests, sanitized runner, requires `ran=256000 pass=256000 fail=0 ratchet=256000 waived=0 skipped=0`, control corrupts the last expectation and applies the DIV `y >= x` -> `y > x` mutant after proving the sample passes it. Cache absent: not runnable here. `ssts-spc700-upstream-pin.sh` and the sample (2048 lines, 8 per opcode) are present |
| 2 | Retained scheduled-lane log and a short summary in docs | read, not reproduced | `docs/checks.md` row (line 872) and `docs/evidence/phase8-evidence-digest.md` carry commit d03540f, 410.72 s, load 8.58/9.95, log sha256 and key lines. The log itself is git-ignored and absent: "not verifiable from the clone" |
| 3 | Lane-budget rows with measured times | partly | `checks/lane-budget.tsv` rows 06-06, 07-07, 08-01 hold **ceilings** (150/240) only; the measured values (79.28 s, 58.71 s) are in a comment above them and in `docs/checks.md`. See I3 |
| 4 | Native vs WASM replay executed and compared or stopped | read, not reproduced | digest record has native and wasi progress, video and audio digests equal field by field, `workload_content_sha256 c1de745f...e0dc03` equals the Frog Hop ROM hash my `scenario-build.sh` produced in the clone. The run itself (one window on 3c063a6) cannot be re-run; the log is absent |

**Phase 9**

| # | Criterion | Status | Evidence |
|---|-----------|--------|----------|
| 1 | Original assets only, ledger rows, rights checks | verified for the clone | `check-rights.sh --history` clean (single commit); the Prism Pad fixtures are generated from `tools/gen-prism-*.c` and `fixtures/prism-pad/assets.spec`; `prism-build` reports ROM identity and `S0-FIXTURES ... ledger=verified` |
| 2 | Hand-derived expectations, semantic, each with a negative control | verified with qualifications | four recordings replay; 68 pixel assertions; seven controls fire with own reasons; my three wrong-expectation probes fail (labelling note I4). Qualification: WRAM expectations are generated by `tools/prism-model.c` and pixels are hand-derived but follow the same author's rules (see Q3) |
| 3 | New PPU code has registered mutants each killed by a case | verified, with wide-gap warnings | 77 registered mutants all detected by exactly their declared set; my own mutants show rules the registered set leaves open (W1 to W4) |
| 4 | Claims state profile, rung and not-tested lines; no hardware, accuracy or compatibility claim | verified | `ppu-model-001` (`profile=diagnostic-only`, `rung=L0`) and `scenario-prism-pad-001` (`profile=s0-ntsc-lorom`, `rung=L4`) list not_tested lines including half-colour MR-C1, floor rounding, sub-scanline timing, "any independent oracle"; no claim or doc I found cites Prism Pad pixels as accuracy |

### Requirements

| Requirement | Status | Note |
|-------------|--------|------|
| HRD-01 | satisfied, partly read-only | items 1, 2, 4 are read from docs/logs absent in the clone; control and pin material are present |
| PPU-04 | satisfied with W1 to W4 | counts agree with disk: 38 new cases (8+16+14), 26 new mutants (8+10+8 by the table comments), 68 pixels |
| HRD-02 | satisfied | standalone and control behave as documented; reach and allowlist gates live (S3 note: no control for the reach gate) |
| HRD-03 | satisfied | drift and coverage passes both fire; report states it validates nothing |
| HRD-04 | satisfied | 77 + `none` = 78 rows plus header, `EXPECT_MUTANTS=77`, DEV2-M6 numbers match between `docs/decisions/phase2-deviations.md:36` and `docs/checks.md:1063` (76 s load 2.74 -> 90 s load 6.51, 14 s = 18 percent) |
| HRD-05 | this document | `claims/RUNGS.md` L4 row (line 26) and the note after it say replay reproducibility only, and "hand-derived inside the repo show model self-consistency only" |

### Specific questions (attack list)

1. **Mode 7 negative-fractional rounding.** `ppu.m7-floor-neg` uses A = D = 0x0080, HOFS/VOFS = -1 and -3 and M7SEL 0x80, so X = 128 * (x - 1) and px = floor(X/256) with X = -128 at x = 0 (floor -1, truncation 0). Hand derivation: -128/256 = -0.5, floor -1, outside the plane, transparent, backdrop; truncating division gives 0, WHITE. Correct. `sys-m7-floor-trunc` dies by exactly `ppu.m7-floor-neg` (observed in the full run); the four re-derived `sys-m7-*` rows (`mask13`, `offset-clip`, `oob-mode3`, `latch-shared`) each die by exactly their declared sets including the case. **But** the case only probes X fractional parts 0 and 0.5 (-128, -384, 128, 256, 2048); mutants 3 (`+254`) and 5 (round half away from zero, `+128`) survive. The floor rule is pinned against truncation, not against other rounding (W1).
2. **Half-colour with a fixed-colour operand.** The not_tested line is present in `ppu-model-001` (line 14 of 28) and in `scenario-prism-pad-001` (line 5 of 11), and is mirrored in `docs/claims-report.md` lines 181 and 235. It says model choice, Fullsnes reading, "not verified against hardware". It is not in either claim's `statement=`, so it is present but not prominent in a 28-line list (I5). No document I found cites Prism Pad pixels as accuracy.
3. **Circular hand derivation.** The Prism Pad WRAM block is produced by `tools/prism-model.c` from `consts.inc` and `inputs.spec` (never from the game source or an emulator run, by its header) and the committed expectation is compared with the model by `prism-expected.sh --check` (probe 2 above showed a changed WRAM value fails there before the replay). Pixels are hand-listed but follow the same rule text that `c/core/sys.c` implements. A pixel match therefore proves: the pinned ROM, replayed through this core, matches the authors' hand reading of their own rules (model self-consistency), and that those pixel probes can fail (probes). It proves nothing about hardware, and a rule the authors misread would be misread consistently on both sides. `claims/RUNGS.md` and the Prism claim say exactly this.
4. **mid-line / mid-scanline wording.** `grep` over the tree for mid-line forms outside not_tested lines found only: Phase 6 text (`ROADMAP.md:315`, `REQUIREMENTS.md:93`, "Mid-scanline register writes are timestamped", a Phase 6 criterion and out of scope here), and `docs/decisions/post-phase7-owner-batch-2026-12-02.md:22` ("windows, colour math, mode 7 and mid-line effects", the owner's original request, before the Phase 9 goal was narrowed). Every Phase 9 claim and goal wording says line-boundary and sub-scanline-not-tested. No positive unqualified claim found (I6 notes the two historical lines).
5. **DAA 0x99 -> 0x9A.** Not verifiable against the 256,000 set (cache absent). Semantics from `c/apu/spc700.c:507`: with C = 0, A = 0x9A the real rule adds 0x60 (carry set), giving 0xFA, then the low nibble 0xA > 9 adds 6, giving 0x00 with C set; the mutant skips the first add and gives 0xA0 with C clear. The two are **not equivalent**. The clone's own `checks/mutants.tsv:170` says the same ("it is not [equivalent]: A = $9A, C = 0, H = 0 gives $00 with C set, the mutant gives $A0 with C clear"). If this mutant survives the full set, the correct statement is "no test in the 256,000 has A = 0x9A with C = 0", not "equivalent". Whatever argument says equivalent would be wrong.
6. **WASM window.** Evidence read, not reproduced. What the clone supports: `docs/evidence/phase8-evidence-digest.md` lists the log sha256, source commit 3c063a6, tool versions, equal native/WASI digests for progress, video and audio, and the same workload hash as the Frog Hop ROM I rebuilt. What it cannot support: the log itself, the 25.22 s wall time, that the run happened on 3c063a6. The claim is "determinism control only" and "browser=not-tested", which the digest and `docs/checks.md` state.
7. **Lane evidence from `build/evidence`.** Not verifiable from the clone. The digest file states hashes of the originals only.
8. **Housekeeping drift (ROADMAP, REQUIREMENTS, PROJECT, no STATE).** Counts agree with disk: 38 cases, 26 mutants, 68 pixels, 77 + `none`. Phase 8 and 9 pointers name `08-VERIFICATION.md` and `09-VERIFICATION.md` which I do not have. ROADMAP progress table shows Phase 10 `0/0 Not started` and the Phase 10 checkbox unchecked while the Phase 10 code and claims exist at Y (expected before close). The Phase 9 plan list in ROADMAP names eight plans but the lines I read show 09-01 to 09-06 as checked; I did not verify 09-07 and 09-08 (not an artefact the clone has). No contradiction found.
9. **HRD-02 reach gate and control.** The plants reach their code (died after 20 and 9 inputs). The allowlist drift preflight fails closed (S6). The control cannot pass for the wrong reason in the sense that it requires a sanitizer abort in the plant and a clean run in the same seed/budget, but: (a) the plants die within 20 inputs, so the control proves reach of a shallow bug only; (b) S5 shows a rare equality bug is not found, which the script text says plainly; (c) removing the reach gate leaves `--control` green (S3), though the gate is live (it fires at `XKQ_FUZZ_N=100`); (d) the drift check greps only `snes.`, `content.`, `recording.` ids with `[a-z-]` characters (`preflight_allowlist`), so an id with a digit or a new prefix is not seen.
10. **HRD-03.** A not_tested line, rung, status, profile or statement change fails either the drift pass (any difference from a fresh generation) or the coverage pass (grep and awk over the committed report). The coverage pass is not independent of the generator in *which files exist*: both use `list_claims` (`find -maxdepth 1 -name '*.claim'`), so a claim in a nested directory or with another suffix is invisible to both. `reviewed=` and `evidence=` are covered only by the drift pass and `reviewed` not at all. The report states it validates nothing.
11. **HRD-04.** None of the 12 new mutants is equivalent (each was detected by a non-empty set in the full run), and every declared set matched observed exactly. The "accidentally narrow" side: `sys-m7-oob-low` mutates `px` only (my mutant 2 shows the `py` side upper boundary is not pinned at all, and mutant 1 only by the one case). DEV2-M6 count and record agree with `docs/checks.md:956`, `:1052`, `:1063` (61.65 s standalone at load 15.53, 77 detected).

### Gaps (Part A)

| ID | Sev | Gap | Evidence | Fix |
|----|-----|-----|----------|-----|
| W1 | W | The floor rule R-M6 is pinned against truncation only; rounding variants (`+128`, `+254`) survive. The claim text "pinned by the case ppu.m7-floor-neg and the registered mutant sys-m7-floor-trunc" (`claims/ppu-model-001.claim` last-but-three not_tested, `claims/owner-local/scenario-prism-pad-001.claim` line 12) reads stronger than a residue 0 / 128 probe | own mutants 3 and 5; `tests/core/ppu_cases_m7.h:529-585` uses only A = D = 0x0080 | add a probe with a fraction other than 0 and 0.5 (for example A = 0x0040 or 0x00C0 at a negative position) and a registered mutant for `+128`; or reword the claim to "truncation vs floor at a half-pixel position" |
| W2 | W | Mode 7 Y upper boundary `py > 1023` is unpinned (X side has `sys-m7-oob-boundary`) | own mutant 2 survives | add a `py == 1024` probe and a registered mutant |
| W3 | W | Plane texture repeats every 32 x 16 texels, so shifts by multiples of that are invisible; the `oy = clip(vofs - cy)` sign survives (the only `B` path, `rotate90`, shifts px by 256 = 8 periods) | own mutant 16 (also 11) | add a case where CY is non-zero and B acts on a shift not a multiple of 32, or a plane without that period |
| W4 | W | Untested rules: BG3 colour-math enable bit, mode 7 TM bit 1, mode 7 sub-screen window gate (TSW) | own mutants 20, 14, 15 survive | add cases or list them as not tested in `ppu-model-001` (the claim already lists "windows and colour math in modes 0 and 2-6" but not these) |
| I1 | I | `prism-replay.sh` held-count guard and second-run digest guard have no negative control | S1, S2 | add `prism.digest-unstable` and held-count controls, as the script already has for other guards |
| I2 | I | `fuzz-parsers.sh --control` has no scenario that removes or bypasses the reach gate; the drift grep covers only three prefixes and `[a-z-]` | S3, `preflight_allowlist` | add a control that runs at a tiny `XKQ_FUZZ_N` and requires `fuzz.reach-gap`; widen the grep or list prefixes from the facade |
| I3 | I | `lane-budget.tsv` rows hold ceilings only; "rows with measured times" (Phase 8 SC3) lives in a comment and `docs/checks.md` | `checks/lane-budget.tsv:30-36` | add a measured column or reword SC3 |
| I4 | I | Normal-run failure of a pixel assertion is labelled `prism.wram-wrong`, while the control names `prism.pixel-wrong` | probe A, `checks/prism-replay.sh` `run_full` | emit `prism.pixel-wrong` when the failing name is a `video.` assertion |
| I5 | I | The half-colour not_tested line is present but is one of 28 lines in `ppu-model-001` and not in the statement | `claims/ppu-model-001.claim` | optional: add "(see half-colour model choice)" to the statement |
| I6 | I | Historical "mid-line effects" wording remains in a decision record; `ppu-model-001` not_tested cites `09-CONTEXT` (a planning file) as the alternative reading | `docs/decisions/post-phase7-owner-batch-2026-12-02.md:22`, `docs/claims-report.md:181` | optional: name a stable doc path |
| I7 | I | `claims-report` coverage pass shares the claim enumerator with the generator; `reviewed=` and `evidence=` not independently covered | probes | document or enumerate with a separate `find` |
| I8 | I | DAA survivor: if the full set leaves 0x9A -> 0x99 alive, the right claim is "input absent from the set", not "equivalent" | semantics at `c/apu/spc700.c:507`, `checks/mutants.tsv:170` | state it that way; consider a one-off hand case (the sample's `daa-das` APU case already kills it) |

### Recommended actions (Part A)

1. Accept Phases 8 and 9 and the Phase 10 work as model-level evidence with the warnings above recorded; none blocks the next phase.
2. Close W1 and W2 cheaply with two core cases and two registered mutants (a DEV2-M6 count change), or soften the claim wording.
3. Add the two missing prism-replay controls and the reach-gate control (I1, I2).
4. State plainly in Phase 8 closure text that items 1, 2 and 4 are read, not reproduced, by this verification.

---

## Part B: comparison with the withheld bundle

**Not performed.** The brief permits opening the withheld bundle after Part A is written, but the instruction that launched this session said not to read the withheld bundle or the main tree's withheld planning files, and the permission system denied the one read attempted on the bundle. I did not work around either. Consequences:

- Part B has no comparison with `08-VERIFICATION.md`, `09-VERIFICATION.md`, `09-ADVERSARIAL.md` or any `10-*` file. I cannot say which of the Part A findings are new and which repeat earlier ones. Part A claims no independent discovery of W1 and W2 of the earlier reports (the brief and `REQUIREMENTS.md` already named them: the negative-fractional mode 7 position and the half-colour rule MR-C1).
- Disclosure: before the denial I ran one `find` over the bundle that listed file **names** (67 files). I read no file content from it.
- If the owner wants Part B, a follow-up pass with explicit permission to open `/private/tmp/claude-501/-Users-USER-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify.OgFZrG/withheld` is needed. Part A must not be edited by it.
