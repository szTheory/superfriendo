# Phase 7 independent verification (2026-12-01 session, read-only on source)

Method: goal-backward from ROADMAP Phase 7 SC1-4, REQUIREMENTS APU-01..APU-04, claims/apu-*.claim, c/apu + c/core/sys.c, checks/, docs/apu/,
docs/decisions/phase6-7-owner-batch-*.md. 07-VERIFICATION.md and 07-SUMMARY-apu.md were read only after the findings below were formed.
No scripts/check.sh lane was run, nothing committed, nothing in libfuturo/siblings touched. A fresh `git clone` of HEAD 9f21186 under the session
scratchpad was used for all runs and all mutation probes; the main tree was not modified (only this file was written).

## Verdict
Phase 7 is substantively achieved as a LOCAL, MODEL-LEVEL result, and the claims are honest about it (no overclaim found in the claim files).
But the roadmap contract is NOT met as literally written for SC2/APU-01 ("DSP quirks at sample level"; the model uses an original B-spline, not the
hardware gaussian table, and has no 32-slot timing). Status: **gaps_found (1 blocker against the written contract, 6 warnings, 4 info)**.
The blocker is an owner decision (amend or override the contract text), not a code defect.

## Checks run (all in a fresh clone of 9f21186 unless noted)
| Check | Result |
|-------|--------|
| checks/core-tests.sh | PASS 160 cases match core-tests.expected, none skipped (16.7 s; 07-VERIFICATION says 159, trivial drift) |
| checks/spc700-vectors.sh | PASS ran=2048 pass=2048 fail=0 ratchet=2048 waived=0 skipped=0 (0.7 s) |
| checks/apu-tests.sh / dsp-tests.sh | PASS 11 / 17 cases as inventoried |
| checks/apu04-native-rate.sh, audio-claim-ipl.sh (AUDIO n=5), apu-purity.sh, claim-lint.sh, inventory-lint.sh, check-ledger.sh | PASS |
| checks/check-rights.sh --history | clean (564 files, 1347 blobs, 4 reviewed false-positive dispositions) |
| checks/ssts-spc700-upstream-pin.sh (cache from main tree, CHECK_OUT in scratchpad) | PASS: 256 files, LICENSE and re-derived sample equal the pin |
| Independent extra: core vs the FULL pinned set (converted to jsonl by me, runner built from c/apu/spc700.c) | PASS ran=256000 pass=256000 fail=0 (11.7 s). Stronger than the claim; but no lane runs this |
| build/evidence/phase7-lane/lane4.log | `CHECK RESULT: PASS (48/48 required, 48 controls)`, real 79.28 s |
| lane-owner-local.log | PASS 2/2 (scenario-build 8 s, scenario-replay 45 s); lane-scheduled.log shows FAIL 10/11, the failing row being ssts-spc700-upstream-pin `E_ENV` (cache not fetched); the later passing re-run is not in the retained log, but I reproduced the pass above |

## Success criteria
**SC1 (pinned independent SPC700 vectors, failing negative control, independence and limits stated): MET.**
- 2,048-test sample (first 8 per opcode, all 256 opcodes), pin 67d15f49..., ledger rows fixtures/LEDGER.tsv:42-44 bound to docs/decisions/G3-ssts-spc700.md. Full RAM compare (65,536 bytes) so stray writes fail. Control corrupts an expectation, mutates a comparison and plants an unused waiver (checks/spc700-vectors.sh header).
- claims/apu-spc700-001.claim:`not_tested=independence` says JSMoo-based, single-model, flat 64 KB, not hardware. "Independent" is therefore only independent of this codebase; the claim says so. Honest.
- Counts are consistent: 2,048 = 256 x 8 (sample, required lane); 256,000 = 256 files x 1,000 (full set, verified by me); "ratchet 256 opcodes" is the opcode list (checks/spc700-ratchet.txt, 258 lines incl. header), runner prints `ratchet=2048` as a test count. Not a discrepancy, but reads confusingly (info I3).
- Weakness (W2, W3): see below.

**SC2 (voices, BRR, envelopes, echo/FIR, noise, pitch modulation and DSP quirks at sample level; port shortcut gone): PARTIAL. Port shortcut gone: MET. Quirks: NOT MET as written.**
- Sample-level oracles exist and are semantic: 17 dsp-tests cases (brr-ranges, brr-filters, kernel, voice-output, adsr, gain-and-release, endx-loop-end, pitch, pitch-modulation, noise, echo-write, echo-fir, echo-feedback, master-flg, ...) with hand-derived numbers and planted-failure controls; integrated `apu.ipl-upload-note` asserts ARAM bytes, DSP registers, port handshake values, ENVX/ENDX and the hand-derived sample stream, with `apu.negative-controls` (tampered BRR header, stalled handshake) and `apu.silent-without-traffic`. The only digest in tests/apu is `determinism` (dsp_tests.c:407-423, twice-equal), labelled repeatability; no hash-only test found.
- Port shortcut: `$2140-$217F` driven by the SMP (docs/apu/integration.md); `$AA/$BB` observed by a 65816 guest in the test.
- BUT the oracles are derived from docs/apu/dsp-model.md, which is the model's own text (docs/apu/dsp-model.md "Limits"; claims/apu-dsp-001.claim). They prove the code implements the formulas, not that the formulas equal hardware. The roadmap's "DSP quirks" (key-on and counter phase quirks, 32 time slots, gaussian table, echo clamping order) are explicitly NOT modelled (claims/apu-dsp-001.claim not_tested lines 4-5; claims/apu-integrated-001.claim). The "interpolation kernel is an original cubic B-spline" means real programs will not match hardware in level and band-limiting. See B1.

**SC3 (boot ROM per owner stance; IPL-fidelity line on every audio claim; no Nintendo IPL committed or used in CI): MET.**
- G9 option (a) recorded owner-direct (docs/decisions/phase6-7-owner-batch-2026-12-02.md). Original 64-byte routine at c/apu/spc700.c:40-45, listing in docs/apu/ipl-clean-room.md, which differs from the real IPL after the first 3 bytes (`CD EF BD`, MOV X,#$EF / MOV SP,X, forced by any sane stack init) and the reset vector `C0 FF` (forced by the ROM base); it omits the real RAM-clear loop. By my from-memory comparison I found no copied sequence; check-rights --history clean.
- checks/audio-claim-ipl.sh finds 5 audio claims (apu-spc700, apu-map, apu-dsp, apu-integrated, s0-diagnostic) all with the exact line; its control rejects a deleted line, one changed word and a line-less synthetic claim. Gap: detection of "audio claim" is by id/evidence/statement keyword, so a claim worded without those keywords would escape (info I4).

**SC4 (raw native-rate stereo; check fails if resampling/drift correction enters the core): MET, with the check being a tripwire.**
- facade returns the DSP ring at 32 kHz S16LE (c/facade/facade.c:285; include/xkq/xkq.h:124,147); 21,477,272 x 4000/2,684,659 = 32,000 exactly. Behavioural backing: `apu.ipl-upload-note` asserts `snes_apu_dsp_n == snes_audio_samples_total == s0_audio_reference_total(...)`, so a changed output count fails.
- checks/apu04-native-rate.sh is a case-insensitive keyword grep over c/ and include/ (resampl, drift, 44100, 48000, sinc, ...) plus two anchor sentences in c/apu/dsp.h; the control plants a resampling comment and is caught. It cannot see a keyword-free resampler; the claims state this. "native-rate" is as strong as the count-equality test plus the grep, nothing more. Also: the 44.1/48 kHz words are banned even in comments, so a legitimate future doc line would need rewording (info).

## Requirements
| Req | Verdict |
|-----|---------|
| APU-01 | PARTIAL. Satisfied locally for the modelled formulas; "DSP quirk programs asserted at sample level" is not delivered. REQUIREMENTS.md:99 is `[x]` with the limitation only in the traceability row (line 201). Needs an owner amendment/override (B1). |
| APU-02 | Satisfied locally (G9 a, clean-room routine, line enforced on 5 claims). |
| APU-03 | Satisfied locally. Evidence is the 2,048 sample, plus my full-set run 256,000/256,000 (not lane evidence). Weak mutation detection on the sample (W2). |
| APU-04 | Satisfied locally as tripwire + count-equality; limits stated. |

## Specific questions
(a) Overclaims. Claim files: none found. Each claim is L0 (rung) diagnostic-only except apu-spc700-001 at L1/profile `apu-spc700-flat`; every one lists gaussian table, 32-slot timing, IPL fidelity, hardware equivalence, "resampling scan is a pattern tripwire", SMP ratio as MODEL-ASSUMPTION. Soft spots: (1) apu-spc700-001 `not_tested` line 13 says "the full 256,000-test set runs only in the scheduled lane (pin check)". The pin check only hashes the files and re-derives the sample (checks/ssts-spc700-upstream-pin.sh header); no lane executes the core against the full set. Reads as if it did (W3). (2) 07-VERIFICATION.md/REQUIREMENTS state "core-mutants 14 mutants" as part of the APU evidence; none of those 14 touches APU code (W2). (3) Statement "match hand-derived values" in apu-dsp-001 is true but the derivation is the model's own text (stated).
(b) Hash-only tests: none in tests/apu or the apu.* core cases (semantic assertions throughout). The Phase 4 runner audio digest of the silent stream is a hash of zeros, but accompanied by count and zero-sample assertions.
(c) Mutation survivors: checks/mutants.tsv has 0 rows for c/apu/* and none for the APU part of c/core/sys.c (146 rows: bus.inc 8... ; sys.c 6 rows, all pre-Phase 7 areas). Probes in the scratch clone (17 valid probes, 9 killed, 8 survived):
 - SURVIVED all of dsp-tests, core-tests: dsp.c:134 attack end threshold `0x7E0`->`0x7E1`; dsp.c:196 pitch cap `0x3FFF`->`0x3FFE`; dsp.c:285 right-channel EVOL shift `>>7`->`>>6` (the left twin at :284 was killed by echo-fir, so the right channel's master/echo path has no asymmetric test); sys.c:436 SMP catch-up `cycles < target`->`<=` (survived core-tests).
 - SURVIVED spc700-vectors sample: spc700.c:496 DIV V flag `y >= x`->`y > x`; :507 DAA `0x99`->`0x9A`; :508 DAA half-carry `> 9`->`> 10`; :512 DAS `0x99`->`0x9A`. Against the full 256,000 set: :496, :508, :512 are killed; :507 survives (likely an equivalent mutant). So the 8-per-opcode sample is measurably weaker than the full set.
 - KILLED: dsp.c:195 (PMON shift), :270 (COEF7 shift), :275 (echo low-bit clear), :167 (noise tap), :96 (filter 3), :153 (env clamp), :141 (sustain decrease), :284 (left EVOL); spc700.c:497 (DIV branch).
 Mutants are not registered; dsp-tests/spc700-vectors have their own planted controls but those are not mutation coverage.
(d) Profile mismatch. profiles/s0-ntsc-lorom.profile lines `ipl_source=not-executed;later-gate` and `apu_shortcut=labelled-silence;port-shortcut;no-audio-claim` are 2 of about 65 lines, both false for the integrated model (an IPL runs; ports are driven; the DSP emits non-silent samples when a guest uploads a program). The profile is hash-bound (sha256 5271a745...) in G4-first-profile.md and phase4-audio-scope.md, and `checks/audio-observer.sh:52-57` REQUIRES the stale strings plus `machine_audio_scope=counted-silence-no-audio-claim`, so a required check currently enforces a statement the model has outgrown. `checks/s0-replay.sh:771` and `scripts/lib/identity.sh:261` copy the stale labels into every S0 run's identity record while consumer/replay.c:1125,1144,2090-2092 prints `ipl=clean-room-original`, `audio=dsp-model-native-32khz`, `apu-port-shortcut=none` in the same run: the evidence record contradicts the runner output. Misleading text elsewhere: docs/checks.md:117 (counted-silence/no-audio-claim), docs/decisions/phase4-audio-scope.md:8, phase3-timing.md, PPU-03-apu-handshake.md:81-88 (historical, accurate for Phase 3). Mitigations: the stale labels stay true for the S0 diagnostic, which sends no APU traffic (the claim s0-diagnostic-001 says it does not exercise audio); `profile_scoped_claims=none`; and a pending-owner memo exists (docs/decisions/s0-profile-apu-labels-revision-recommendation.md) with the exact two-line change and the file list. It is a documentation/evidence-consistency defect, not a claim overreach (W4).
(e) Rights: no Nintendo IPL bytes (see SC3); vector provenance is MIT, licence sha256 9b9e332e... equals ledger and owner record; ledger rows 42-44 present, check-ledger clean; check-rights --history clean; no commercial ROM or SPC image added (the only uploaded program is an original hand-assembled blob in tests/core/core_tests.c). The vectors are fetched at scheduled time into git-ignored build/; the committed 670,595-byte sample matches the approved byte count. No issue found.
(f) Lane budget. Measured 79.28 s real (user 152.75 s, sys 142.78 s) for 48/48 rows on 9f21186 (lane4.log), against 150 s idle / 240 s loaded, i.e. 53% / 33% of ceiling. Load average at that run is not recorded in the retained log, so idle-vs-loaded is unknown; either way within budget. Per-row timeouts (spc700-vectors 240, apu-tests 120, dsp-tests 120, apu-purity 120) are far looser than the 0.4-0.7 s measured and are harmless. checks/lane-budget.tsv has no Phase 7 plan rows (last is 04-10 at 150/240) and scripts/lane-budget.sh was not run for Phase 7; the pass is a single measurement (I1).
(g) Docs consistency: see W5.

## Gaps
| ID | Sev | Gap | Evidence |
|----|-----|-----|----------|
| B1 | BLOCKER (contract; owner decision) | SC2/APU-01 require "DSP quirks at sample level" and the roadmap says hardware-like DSP; the model has an original cubic B-spline instead of the gaussian table, no 32-slot timing, no key-on/counter-phase quirks. APU-01 is ticked `[x]` and ROADMAP SC2 text is unchanged, with no `overrides:` entry. Honestly disclosed in claims, docs/apu/dsp-model.md and ROADMAP line 331 ("DSP hardware quirks remain unmodelled"). | ROADMAP.md:324; REQUIREMENTS.md:99,201; claims/apu-dsp-001.claim not_tested lines; c/apu/dsp.h:14. Fix: owner amends SC2/APU-01 to "modelled formulas" or records an override; or leave the requirement open and carry a quirk/gaussian item forward. |
| W1 | WARNING | No APU/DSP/SPC700 mutants in checks/mutants.tsv; 8 of 17 hand probes survived (list in (c)), including the integrated catch-up comparison in sys.c. 07-VERIFICATION's "core-mutants 14 caught" says nothing about APU code. | checks/mutants.tsv (0 apu/dsp/spc rows); probes above. Fix: register at least the survivors with tests that kill them (right-channel EVOL asymmetric case, attack threshold at 2016, pitch cap, SMP/DSP catch-up boundary). |
| W2 | WARNING | The vendored sample (8 tests/opcode) does not kill DIV-V, DAA and DAS boundary mutants that the full set kills. | probes spc700.c:496/508/512. |
| W3 | WARNING | Full 256,000-test set is never executed against the core in any lane; claim wording "runs only in the scheduled lane (pin check)" implies it is. I ran it once manually: 256,000/256,000. | claims/apu-spc700-001.claim:13; checks/ssts-spc700-upstream-pin.sh header. Fix: reword, or add a scheduled row that runs the core on the full set (11.7 s here) and cite it. |
| W4 | WARNING | Stale S0 profile APU labels enforced by audio-observer and copied into identity records; contradicts the runner labels. Owner-gated, memo ready. | profiles/s0-ntsc-lorom.profile; checks/audio-observer.sh:52-57; s0-replay.sh:771; scripts/lib/identity.sh:261; consumer/replay.c:2090-2092. |
| W5 | WARNING | Planning docs are stale or mutually inconsistent: ROADMAP.md:29 leaves Phase 7 `[ ]` and the Progress table says "Executed locally, lane window pending" although lane4.log is a 48/48 PASS on HEAD (also Phase 6 is `[x]` at line 28 while the progress table says "0/TBD Not started"); REQUIREMENTS.md:201-204 say "lane window not run" while APU-01..04 are `[x]`; STATE.md frontmatter still says current_phase 05, completed_phases 5, percent 71 and its Phase 7 note says the lane was not run. The lane result is not recorded in any tracked planning file (only in ignored build/evidence). | files/lines cited. |
| W6 | WARNING | The oracles for SC2 are circular by design (model text -> hand derivation -> test), so "sample-level" evidence shows self-consistency only; no independent DSP vector set or hardware measurement is in the repo. Stated in the claims, so not an overclaim, but it caps APU-01 at "model" strength. | docs/apu/dsp-model.md "Limits". |
| I1 | INFO | Required lane 79.28 s passes budget; no Phase 7 row in lane-budget.tsv; load average not recorded. | lane4.log, checks/lane-budget.tsv. |
| I2 | INFO | APU-04 and audio-claim-ipl are keyword detectors; both have planted controls and honest not_tested lines. | checks/apu04-native-rate.sh; checks/audio-claim-ipl.sh. |
| I3 | INFO | "ratchet 256 opcodes" (list) vs runner `ratchet=2048` (tests) and 2,048 vs 256,000 are consistent but easy to misread; docs/apu/spc700-vectors.md is clear. | checks/spc700-vectors.sh:6. |
| I4 | INFO | ssts-spc700-upstream-pin passed for me with the fetched set, but the retained lane-scheduled.log shows the earlier E_ENV failure; capture the passing run so the scheduled record is not red. | build/evidence/phase7-lane/lane-scheduled.log. |

## Recommended actions
1. Owner: amend ROADMAP SC2 and APU-01 wording (or record an override) so "DSP quirks" matches the modelled scope; keep a v2 item for the gaussian table, 32-slot timing and quirks.
2. Register mutants for c/apu/*.c and the APU part of sys.c in checks/mutants.tsv with killing cases (see W1).
3. Reword the apu-spc700-001 not_tested line 13, or add a scheduled full-set core run.
4. Decide the profile APU-label revision (memo already written) and fix identity-record/runner-label contradiction.
5. Update ROADMAP (Phase 7 checkbox and progress rows), REQUIREMENTS traceability and STATE to record the 48/48, 79.28 s lane result on 9f21186.
