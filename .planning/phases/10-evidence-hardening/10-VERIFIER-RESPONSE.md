# Phase 10 plan 05: response to the independent verification

Verifier output: `.planning/phases/10-evidence-hardening/10-INDEPENDENT-VERIFICATION.md` (committed unedited in 1759300; verdict "passed, with warnings", no blocker; frozen candidate cfb58c4). This file is the only place the findings are dispositioned; the verifier file was not edited.

Date 2026-12-02. Executor: plan 10-05. Decision-index row (HRD-05 evidence): `.planning/PROJECT.md` Key Decisions and `claims/RUNGS.md` line 30 (L4 means replay reproducibility only).

## Part B, done by the executor (the verifier could not do it)

The verifier did not open the withheld bundle (its session forbade it and the permission system denied the read). The executor read the withheld `08-VERIFICATION.md`, `09-VERIFICATION.md` and `09-ADVERSARIAL.md` (bundle at `.../scratchpad/xkq-verify.OgFZrG/withheld`; its directory listing needed `find`, a plain `ls` of the top level printed nothing). Comparison:

| Verifier finding | Earlier report | New or repeat |
|------------------|----------------|---------------|
| W1 floor rounding pinned only against truncation | 09-VERIFICATION W1 found truncation survived (closed by declaration, then pinned by case `ppu.m7-floor-neg` and mutant `sys-m7-floor-trunc` in plan 10-01). Nothing earlier tried a rounding variant. | Repeat for truncation (fixed by 10-01); NEW for "other rounding survives, the claim reads stronger than the probe" |
| W2 `py > 1023` unpinned | not in any earlier report | new |
| W3 vertical centre sign hidden by texture period | not earlier (09-VERIFICATION killed "M7 oy uses CX" and "py uses B", not the `vofs - cy` sign) | new |
| W4 BG3 colour-math enable, TM bit 1 in mode 7, mode 7 sub-screen TSW gate | 09-ADVERSARIAL item 10 asked for TSW-as-TMW and TM/TS swap mutants and 09-VERIFICATION killed "subscreen gated by TMW" in mode 1; mode 7 compose gate and BG3 bit not mentioned | new (the mode 1 gate is a repeat that is killed) |
| I1 prism-replay guards without controls | Phase 10 script, not earlier | new |
| I2 reach gate without control, drift grep prefixes | Phase 10 script | new |
| I3 lane-budget rows hold ceilings only | 08-VERIFICATION records the rows as ceilings with measured values beside them | repeat of a known structure, new as a finding |
| I4 pixel failure labelled `prism.wram-wrong` | not earlier | new |
| I5 half-colour not_tested not prominent | 09-VERIFICATION W2 (MR-C1) found and disclosed it | repeat (prominence angle new) |
| I6 historical "mid-line" wording, 09-CONTEXT cited as a source | not earlier | new |
| I7 claims-report enumerator shared | Phase 10 script | new |
| I8 DAA 0x9A survivor must not be called equivalent | 08-VERIFICATION says "equivalent-looking ... survives even the full set"; `checks/mutants.tsv` (Phase 8) already says "it is not [equivalent]" | repeat, wording sharpened |

## Disposition table

Classes: fixed (commit), declared (not_tested line or documented limit), disproved, stopped. No finding is stopped: nothing needs a change under `c/` or `consumer/`.

| Id | Sev | Verifier claim | Executor check | Disposition | Action and commit |
|----|-----|----------------|----------------|-------------|-------------------|
| W1 | W | floor rule pinned only against truncation; `+128` and `+254` variants survive | re-read `ppu_cases_m7.h` `ppu.m7-floor-neg`: A = D = 0x0080, X = 128*(x-1), residues 0 and 128 only. Hand check: with `+254`, X = -128 gives -((128+254)/256) = -1 (same as floor), X = -384 gives -((384+254)/256) = -2 (same). With `+128`, X = -128 gives -((128+128)/256) = -1, X = -384 gives -((384+128)/256) = -2, equal to floor at residues 0 and 128 in this range, so the survival is real | fixed (claim reworded) and the residue declared | 6da5018: both claims now say the case and mutant distinguish floor from truncation at fractional parts 0 and one half only and that other rounding variants survive. No new case or mutant: the DEV2-M6 ceiling of 80 (77 now) stays unspent; adding a probe at another residue plus a `+128` mutant is a possible later row |
| W2 | W | `py > 1023` upper row boundary unpinned | mutant 2 survives per the verifier; the x side has `sys-m7-oob-boundary`; not re-run by the executor | declared | 6da5018: new `not_tested` line in `claims/ppu-model-001.claim` |
| W3 | W | texture period 32 by 16 hides the `vofs - cy` sign | not re-run; the argument (period) read from the case set | declared | 6da5018: new `not_tested` line |
| W4 | W | BG3 colour-math enable bit, TM bit 1 in mode 7, mode 7 sub-screen TSW gate untested | not re-run; checked: the CGADSUB values the cases write (`grep` of `math_cfg_new` and `c.cgadsub` in `tests/core/ppu_cases_*.h`) are 0x00, 0x01, 0x02, 0x10, 0x20, 0x41, 0x81, 0xC1, so bit 2 (BG3) is never set; the mode 7 TM bit 1 and TSW gate cases were not found by reading | declared | 6da5018: new `not_tested` line naming all three |
| I1 | I | held-count guard and second-run digest guard have no control | S1 and S2 are probes of guards that only trip if the replay exits 0 with missing `ASSERT-OK` lines or is non-repeatable; neither can be produced without editing the replay binary | declared | 3ce52be: header note in `checks/prism-replay.sh`; f0cede0: `docs/checks.md` limits |
| I2 | I | no control removes the reach gate; drift grep covers three prefixes and `[a-z-]` | reproduced the logic: `clean_runs` with 100 iterations fails `fuzz.reach-gap` | fixed (control and digits), prefix limit declared | 6f226a8: control step 3b (clean build at 100 iterations per target must report `fuzz.reach-gap`); negative control in a throw-away copy with `reach_gap` forced to `exit 0` gave `control reach gate did not fire` and `FAIL-REASON: fuzz.control-passed`; id classes widened to `[a-z0-9-]` (the drift preflight still equals); prefix limit in `docs/checks.md` (f0cede0) |
| I3 | I | `lane-budget.tsv` rows hold ceilings only | read `checks/lane-budget.tsv`: true; measured times are in the comment above and in `docs/checks.md` | declared | f0cede0: stated in `docs/checks.md`; Phase 8 SC3 is read as "ceilings in the rows, measured values recorded beside them". No column added (it would change the lane-budget parser, a check for a wording gap) |
| I4 | I | pixel failure labelled `prism.wram-wrong` | reproduced: changing `m7f20-0-0` to 0x529e gave `ASSERT-FAIL m7f20-0-0` and the old label; after the fix the same plant printed `FAIL-REASON: prism.pixel-wrong m7 recording: 49 of 50 assertions held (exit 1)`; fixture restored with `git checkout --` | fixed | 3ce52be |
| I5 | I | half-colour not_tested not prominent in a 28-line list | read the claim: true | fixed | the first attempt (6da5018) widened `statement=` past the 200-byte limit and `claim-check` failed the required lane (`claim.malformed`, found by the 10-05 lane run, my miss: I had run claim-lint and claims-report but not claim-check); corrected in the next claims commit by reverting the statement and moving the half-colour line to the first `not_tested` position of `ppu-model-001` |
| I6 | I | historical "mid-line effects" in a decision record; `09-CONTEXT` cited as a source | grep: `docs/decisions/post-phase7-owner-batch-2026-12-02.md:22` is the owner's original request wording; the not_tested line cited a planning file | fixed for the citation, accepted for the record | 6da5018: line now cites `docs/decisions/phase9-half-colour-rule-2026-12-02.md`; the decision record line is a dated owner request, not edited (a decision record is not rewritten after the fact); every Phase 9 claim says line boundary |
| I7 | I | coverage pass shares the claim enumerator; `reviewed=` and `evidence=` only in the drift pass | read `list_claims`: true | declared | f0cede0: `docs/checks.md` limit; a stray claim file is a review item |
| I8 | I | DAA survivor must be described as "input absent", not "equivalent" | read-only scan of `build/third-party/ssts-spc700/v1/df.json` (opcode 0xDF, 1,000 tests): 3 tests with A = 0x9A, all with C = 1 and H = 1; none with C = 0. The mutant differs from the core only at A = 0x9A with C = 0, so by derivation it cannot be killed by the DAA file. Survival in a full run was not executed here | fixed (wording, supported by repo-reproducible scan, run not claimed) | f0cede0: `checks/mutants.tsv` comment states the scan, the derivation and that a full-set run was not made |

Verifier sub-items not in the gap table:

- Own mutants 4, 30, 31 (equivalent): confirmed by derivation (4: at v = 0 both forms give 0; 30: stored value masked afterwards; 31: `x + 0u`). Mutant 11 (`cy * 257`): the verifier's argument (+128 on an exact multiple of 256 cannot change the floor) read and accepted. No action.
- S5 (a rare equality bug is not found by the seeded fuzz): already stated by the script ("NOT coverage guided"); accepted, no change.
- Probe "claims-report nested directory not detected" and "`reviewed=` only change not detected": I7.
- Recommended action 4 (state that Phase 8 items 1, 2 and 4 were read, not reproduced): declared in `docs/checks.md` limits (f0cede0); the Phase 8 SC1, SC2 and SC4 evidence remains the owner-run records in `docs/checks.md` and `docs/evidence/phase8-evidence-digest.md`; the verifier could not reproduce the 256,000 run, the retained log or the WASM window from a single-commit clone.
- Question 8 (ROADMAP shows Phase 10 `0/0`): expected until phase close, an orchestrator housekeeping item, not touched here.

Stopped findings: none. `git diff --stat cfb58c4 -- c/core c/apu c/facade consumer include` is empty (checked below in the SUMMARY).

## Tree change and re-run

The tree changed after the frozen candidate (claims, checks, docs), so the re-run is required.

Follow-up candidate Z = `771c2c3` (clean tree, budget row `10-05` committed in fc15c79). Local, standalone rows, never the whole scheduled lane; no hosted, WASM, throughput, fetch or sibling run.

| row | candidate | result | real s | load (1-min) at start |
|-----|-----------|--------|--------|-----------------------|
| required lane `scripts/lane-budget.sh --plan 10-05` | 771c2c3 | `CHECK RESULT: PASS (49/49 required, 49 controls)` run 20261202T200220Z-55138; `BUDGET plan=10-05 real=102.82 load1=5.21 ncpu=18 mode=idle ceiling=150 verdict=ok` | 102.82 | 5.21 (idle mode, 150 s ceiling) |
| claims-report `--check`, claim-lint, inventory-lint, bash32-compat, check-names | 771c2c3 | each exit 0 (13 claim sections match) | 1, 0, 0, 1, 1 | 5.64 |
| check-rights `--history` | 771c2c3 | `RIGHTS clean files=648 blobs=1536` | 20 | 5.64 |
| core-mutants standalone | 771c2c3 | `77 mutant(s) each detected by exactly its declared cases` (only a `mutants.tsv` comment changed; run anyway) | 55 | 7.02 |
| prism-replay, then `--control` (script changed) | 771c2c3 | run exit 0; control exit 1 with `prism.replay-control-detected` (seven mutations, own reasons) | 15, 15 | 8.21, 7.53 |
| fuzz-parsers standalone and `--control` (changed in 6f226a8; fuzz files unchanged since) | 6f226a8 | run: `FUZZ-OK` x3, wall 18 s; control: `control reach gate fired: ... fuzz.reach-gap target header`, last line `FAIL-REASON: fuzz.planted-oob`; control of the new control (reach gate forced to `exit 0` in a throw-away copy): `FAIL-REASON: fuzz.control-passed` | 18, 23 | n/a (about 5 to 6) |

Three slowest required rows: core-mutants 61 s, check-rights 24 s, core-tests 20 s (then checker-selftest 12 s, poison-differential 11 s).

Two earlier lane attempts on the way, both failed and are recorded because they are real evidence of the process, not hidden:
1. Run on fc15c79 failed at `s0-replay` and `audio-observer` with `relocate.build` (package manifest: "compiled build id does not match the current source tree"): I created the untracked response file while the lane ran, changing the tree under it. Tree discipline problem of mine, no code defect; the run was repeated on a clean tree.
2. Run on 36bba0c failed at `claim-check` (`claim.malformed statement is over 200 bytes`): a real defect of my first claims commit (see I5), found by the lane. Fixed in 771c2c3.
Both attempts also ran within 115 s and 103 s, below the 150 s ceiling.

Final evidence for HRD-02 to HRD-05: the 10-04 candidate (7c9ba92, doc commit cfb58c4 for the verifier) stands for what the verifier saw; the follow-up candidate 771c2c3 is the final tree. Its required lane (49/49, 102.82 s idle) and the standalone rows above supersede the 10-04 lane for every row whose files changed (claims, prism-replay, fuzz-parsers, mutants.tsv comment). `git diff --stat cfb58c4 HEAD -- c/core c/apu c/facade consumer include` is empty: no source under `c/` or `consumer/` changed; no real defect in those was found.

## Close of the record (HRD-05)

- Verifier output: `.planning/phases/10-evidence-hardening/10-INDEPENDENT-VERIFICATION.md` (exists, unedited, 1759300). Response: this file, one row per finding id (W1 to W4, I1 to I8, plus the sub-items). Decision-index row: `.planning/PROJECT.md` Key Decisions and `claims/RUNGS.md` line 30.
- Open items for the orchestrator: none stopped. Optional follow-up rows if the owner wants them: a mode 7 case at a fractional residue other than 0 and 0.5 plus a `+128` mutant (W1), a `py == 1024` probe (W2), a non-zero CY case (W3), BG3/TM bit 1/TSW mode 7 cases (W4); each uses the DEV2-M6 headroom (77 of 80, up to three rows).
- Verifier limits stated by itself and kept: single-commit clone (history scan not independent), Phase 8 items 1, 2 and 4 read not reproduced, same model family (independence is context freshness only).

