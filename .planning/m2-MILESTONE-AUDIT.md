---
milestone: planning-milestone-2-phases-6-9
scope: Phases 6-9 (PPU-01, PPU-02, FIX-05, APU-01..APU-04, HRD-01, PPU-04); scope extended 2026-12-02 to Phases 6-9
audited: 2026-12-02
status: passed
release: none (planning label only; no tag, version or release)
scores:
  requirements: "7/7 as amended; DSP accuracy open (PPU-01, PPU-02, FIX-05, APU-01 as amended by the owner, APU-02, APU-03, APU-04; plus HRD-01 and PPU-04 added by owner batches, both complete at model level)"
  phases: "Phases 6-9 complete (model-level, local)"
  integration: "pass (required lane 48/48 in 58.71 s, owner-local 2/2, local, 7495725)"
---

# Phases 6-9 audit (scope extended 2026-12-02 from Phases 6-7)

Planning label, not a software version. Planning milestone 2 = Phases 6-9 (milestone 1 = Phases 1-5; milestone 3 = Phases 10-12, audited in `.planning/m3-MILESTONE-AUDIT.md`).

## Phase 8-9 closure (2026-12-02)

Phase 8 (hardening slice, HRD-01) and Phase 9 (PPU coverage expansion, PPU-04) were approved by the owner (`docs/decisions/post-phase7-owner-batch-2026-12-02.md`, `docs/decisions/phase8-9-owner-batch-2026-12-02.md`) and executed locally. Phase 8, `.planning/phases/08-hardening-slice/08-VERIFICATION.md`: scheduled row `spc700-vectors-full` 256,000/256,000 with controls caught; scheduled lane PASS 12/12, 8 controls, 410.72 s on d03540f with the log retained (git-ignored; digest in `docs/evidence/phase8-evidence-digest.md`); lane-budget rows 06-06, 07-07, 08-01; one native-vs-WASI Frog Hop window consumed on 3c063a6, PASS in 25.2 s, determinism control only. Phase 9, `.planning/phases/09-ppu-coverage-expansion/09-VERIFICATION.md`: passed at model level, two non-blocking warnings (W1 closed by a `not_tested` declaration, W2 MR-C1 confirmed as a labelled model choice in `docs/decisions/phase9-half-colour-rule-2026-12-02.md`); required lane PASS 48/48 and owner-local PASS 4/4 on ae19a05, single local runs. No hardware, accuracy or compatibility claim; G6, G7, G10, G11 untouched. Config note: `.planning/config.json` has `git.create_tag=true`; it was deliberately not exercised, so no tag, version or release exists.

## Verdict: passed (closure update 2026-12-02)

Closure: the owner's "follow ur recs" (`docs/decisions/phase7-owner-batch-2026-12-02.md`) amended APU-01 and SC2 to modelled formulas and approved the S0 profile APU-label revision; W1 and the W2 boundary escapes are closed (19 APU mutants, hand-derived cases); final required lane on clean 7495725 PASS 48/48, 48 controls, 58.71 s (load 7.36 at start); owner-local 2/2, 49.09 s. Gaps 1, 2, 4 below are closed; 3 is partly closed (boundary cases killed, the full set still not run in a lane); 5, 6, 7 remain as stated. The list below is the original audit text.

Original intent: a source-built, rights-cleared scenario replayed with semantic assertions on a modelled PPU/HDMA/interrupt core, and a
native-rate SPC700/S-DSP with the IPL stance stated in every audio claim. Delivered as local, model-level, scenario-scoped results. No
hardware-accuracy or compatibility claim exists anywhere.

## Evidence
- Required lane PASS 48/48 + 48 controls, 79.28 s, clean 9f21186 (150 s idle / 240 s loaded targets, reported only; load not recorded).
- Owner-local lane PASS 2/2 (scenario-build, scenario-replay), pinned cc65. `scenario-frog-hop-001` (L4) structurally accepted against that run.
- Scheduled lane: ssts-spc700-upstream-pin first failed E_ENV (vectors not fetched), reported passing after fetch (log not retained;
  the independent verifier reproduced the pass and a 256,000/256,000 manual core run).
- Four earlier failing required runs found real defects (registry duplicate kind, two over-long claim statements, row order); fixed, not hidden.
- Independent verifications: `06-INDEPENDENT-VERIFICATION.md` (warnings closed), `07-INDEPENDENT-VERIFICATION.md` (gaps_found).
- Cheap gates after the doc changes: claim-lint, inventory-lint, audio-claim-ipl pass; required lane re-run after the claim/doc changes: PASS 48/48, 48 controls, 57.10 s, clean bc5fcbd (`--require-clean --out build/check-p7b`).

## Gaps (recorded, none hidden)
1. B1 (owner): ROADMAP SC2/APU-01 "DSP quirks at sample level" unmet; model has a B-spline, no gaussian table, no 32-slot timing, no key-on/counter-phase quirks. APU-01 unchecked.
2. W1: no mutants registered for c/apu/* and the APU part of sys.c; 8 of 17 probes survived.
3. CLOSED (Phase 8): W2, the 2,048-test spc700 sample misses DIV/DAA/DAS boundary mutants the full set kills. The scheduled row `spc700-vectors-full` now runs all 256,000 tests against the core (pass, 137 s in lane, 41 s alone; DIV-mutant control caught). Residual: the DAA 0x99->0x9A mutant survives even the full set.
4. W4 (owner): S0 profile APU labels stale (`ipl_source`, `apu_shortcut`) and enforced by audio-observer; memo `docs/decisions/s0-profile-apu-labels-revision-recommendation.md`; profile unchanged.
5. W6: DSP oracles derive from the model's own text (self-consistency, not hardware).
6. CLOSED (Phase 8): the scheduled-lane pass log is retained (`build/evidence/scheduled-lane/d03540f-pass.log`, git-ignored, digest in `docs/evidence/phase8-evidence-digest.md`); lane-budget.tsv has rows 06-06, 07-07, 08-01; Frog Hop `short.xkqr` native vs WASI digests are equal (window consumed on 3c063a6; determinism control only).
7. Carried from milestone 1: LFU-04 (G6, G7), G10 licence, G11 name/trademark; release not targeted. G6, G7, G10, G11 were not touched.

## Recommended next phases (rolling, owner confirms; updated at closure)
1. Phase 8 candidate: DSP/SPC accuracy (gaussian table, 32-slot timing, key-on and counter-phase quirks) from primary documentation and independent vectors; first needs a G3-class fixture decision.
2. Small hardening slice: a scheduled row running the core on the full spc700 set, retain the passing scheduled log, Phase 6-7 rows in `checks/lane-budget.tsv`, native-vs-WASM replay of the scenario and run `wasm-replay` (needs its window).
3. Further PPU coverage (windows, colour math, mode 7, mid-line effects) driven by a second scenario.
4. Timing fidelity and profile breadth (deferred TIM-01, CRT-01 and similar) at a milestone discussion.
5. LFU-04 and release readiness only after G6, G7, G10, G11 are decided.

Original list (before closure):
1. Hardening slice: register APU/DSP/SPC mutants with killing cases (W1), add a scheduled full-set spc700 core row (W2/W3), record Phase 6-7 lane-budget rows.
2. Owner decisions: amend APU-01 (B1) and approve the profile revision (W4); then a short follow-up to re-run the required lane.
3. Accuracy phase for the DSP: gaussian table, 32-slot timing and quirks from primary documentation and independent vectors (needs a G3-class fixture decision).
4. Further PPU coverage (windows, colour math, mode 7, mid-line effects) driven by a second scenario, plus wasm/native replay equality.
5. LFU-04 and release readiness only after G6, G7, G10, G11 are decided.

## Phase 10 addendum (Evidence Hardening, 2026-12-02)

Phase 10 is hardening of Phases 1-9 evidence, recorded here in the same style; these Phase 10-12 records were originally absorbed here; as of 2026-12-03 they belong to planning milestone 3 and are audited in `.planning/m3-MILESTONE-AUDIT.md`, which supersedes this section. No release, tag or version exists.

Verdict: passed (`.planning/phases/10-evidence-hardening/10-VERIFICATION.md`, 4/4 success criteria, HRD-02..05 complete, local and model-level).

Evidence
- Required lane PASS 49/49 + 49 controls on clean 771c2c3, 102.82 s at load 5.21 (idle ceiling 150 s). Two earlier 10-05 attempts failed for real reasons (tree changed under the run; claim statement over 200 bytes), fixed and recorded in `10-VERIFIER-RESPONSE.md`.
- Scheduled rows: `fuzz-recording-parser` (seeded recording 300000, header 60000, facade 8000; control `fuzz.planted-oob` plus a reach-gate control); `fuzz-snapshot-parser` is planned and not_tested until Phase 11.
- `checks/claims-report.sh --check`: 13 claim sections regenerate from claim files, drift fails (`claims.report-drift`).
- 77 registered mutants (DEV2-M6 cap 80), each killed by exactly its declared cases, including `sys-m7-floor-trunc`.
- Independent verification of Phases 8-9: `10-INDEPENDENT-VERIFICATION.md` (passed with warnings, unedited), every finding dispositioned in `10-VERIFIER-RESPONSE.md`. L4 means replay reproducibility only.

Gaps and warnings (recorded, none hidden)
1. W1-W4: other floor-rounding variants, `py > 1023`, the vertical centre sign, BG3 colour-math enable, mode 7 TM bit 1 and the mode 7 sub-screen TSW gate survive hand-written cases; declared as `not_tested` lines in `claims/ppu-model-001.claim`. Headroom 77 of 80 mutants left unspent.
2. Fuzzing is seeded, not coverage guided; a rare equality-gated defect is not found.
3. Independence is context freshness only (same model family, single-commit clone); Phase 8 WASM window, retained scheduled log and the full 256,000 run were read, not reproduced.
4. Lane-budget rows hold ceilings only; measured values are recorded beside them.
5. Carried: LFU-04 (G6, G7), G10 licence, G11 name/trademark. Not touched.

## Phase 11 addendum (Save States and Trace Tooling, 2026-12-03)

Phase 11 is recorded here in the same style as Phase 10; these Phase 10-12 records were originally absorbed here; as of 2026-12-03 they belong to planning milestone 3 and are audited in `.planning/m3-MILESTONE-AUDIT.md`, which supersedes this section. No release, tag or version exists.

Verdict: human_needed at the time, now passed (`.planning/phases/11-save-states-and-trace-tooling/11-VERIFICATION.md`). Native half delivered (DBG-01 complete for the native part). Addendum 2026-12-03: the WASI half of ROADMAP success criterion 1 ran once on 37678e6 under an owner yes (PASS, 19.79 s, one recording, determinism control only, not portability; `docs/evidence/phase11-wasm-window-digest.md`), so STA-01 is Complete, narrowed.

Evidence
- Snapshot round trip at four capture points natively, six controls; 91 registered core mutants; scheduled seeded `fuzz-snapshot-parser` (not cited); trace determinism with seven planted writers; trace-diff 48 hand-derived scenarios and 21 tool mutants.
- Fresh-context independent verification (`11-INDEPENDENT-VERIFICATION.md`, PASS WITH WARNINGS) with every finding dispositioned in `11-VERIFIER-RESPONSE.md`. Required lane 52/52 on the 11-09 run, 140.10 s idle.

Open owner item
1. WASM window ask on the final clean HEAD: run `scripts/wasm-window-ask.sh` on that HEAD, read the printed command (it carries `--expect-tree`), approve with a one-line yes quoting the hash, then one `checks/wasm-replay.sh --snapshot-selftest`. Any later commit invalidates the ask. CLOSED 2026-12-03: approved and run once on 37678e6, PASS (window consumed).

Gaps and warnings (recorded, none hidden)
1. Claims are L0 diagnostic-only; no hardware, accuracy or compatibility claim.
2. The trace of a resumed run is deferred and declared not_tested.
3. Independence is context freshness only.
4. Carried: LFU-04 (G6, G7), G10 licence, G11 name/trademark. Not touched.

## Phase 12 addendum (Cartridge and Region Breadth, 2026-12-03)

Phase 12 is recorded here in the same style as Phases 10 and 11; these Phase 10-12 records were originally absorbed here; as of 2026-12-03 they belong to planning milestone 3 and are audited in `.planning/m3-MILESTONE-AUDIT.md`, which supersedes this section. No release, tag or version exists.

Verdict: complete for the native part, narrowed (CRT-01, CRT-02), local, model-level, L0 diagnostic-only; REG-01 (PAL) stopped at the source gate and stays v2. Independent verification (`.planning/phases/12-cartridge-and-region-breadth/12-INDEPENDENT-VERIFICATION.md`, PASS WITH WARNINGS, no blocker) with every finding dispositioned in `12-VERIFIER-RESPONSE.md`; two test blind spots and one claim overstatement were fixed (HiROM work-RAM and `$7D` low-half peek rows, SRAM version-0 refusal, the trace sentence of `cart-sram-001`); the verifier's three real survivors are now killed by permanent test rows.

Evidence
- HiROM `$21`/`$31` (ExHiROM refused and pinned) and LoROM battery SRAM with the `xkq-sram-v1` file, power-cycle guest and wrong-size tests; claims `cart-hirom-001` and `cart-sram-001`; required lane PASS 52/52 on ff96ed9, 132.97 s idle (single run; B12m 132.26 s, target +6.0 s met, ceiling 150 s unchanged); the 91-mutant required sweep unchanged; two scheduled mutant tables of 8 rows, not cited.
- The verifier's blind HiROM table (930,027 ROM rows) and blind SRAM file and refusal ladder found no disagreement with the core. PAL: the Nintendo manual (Book I) negative was re-read against the recorded PDF hash (`docs/decisions/phase12-pal-source-gate-2026-12-02.md`).

Open owner items (neither is a blocker)
1. Optional: accept two cross-checked community sources for a diagnostic-only PAL model-assumption slice (default: PAL stays stopped).
2. CLOSED 2026-12-03: the Phase 11 WASM window ran once on the post-Phase-12 frozen hash 37678e6, PASS; consumed.

Gaps and warnings (recorded, none hidden)
1. Claims are L0 diagnostic-only; no hardware, accuracy or compatibility claim; both profiles are candidates, not G4-confirmed.
2. The HiROM wiring in the blind check was recalled, not re-fetched; the lane was read, not reproduced, by the verifier; independence is context freshness only.
3. The default fuzz target does not reach the HiROM validator; HiROM and SRAM mutant tables are scheduled and not cited.
4. Carried: LFU-04 (G6, G7), G10 licence, G11 name/trademark. Not touched.
