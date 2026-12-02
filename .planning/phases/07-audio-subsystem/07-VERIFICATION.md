# Phase 7 verification (goal-backward), 2026-12-02

Scope: requirements APU-01..APU-04 against ROADMAP Phase 7 success criteria 1-4. The sections below were written from local standalone
runs before any lane window; the "Lane evidence" and "Independent verification" sections at the end (added 2026-12-02) supersede the
"no lane window" statements here. No hardware, accuracy or compatibility claim is made anywhere.

## Goal
"The SPC700 and S-DSP produce native 32 kHz stereo output verified at sample level. The APU port shortcut is removed, and every
audio claim states the IPL stance it rests on."

## Criterion 1: pinned independent SPC700 vectors with a failing negative control; independence and limits stated
Status: MET locally (unchanged by 07-07).
- `checks/spc700-vectors.sh`: 2,048 pinned SingleStepTests spc700 vectors (pin `67d15f49...`, approval `docs/decisions/G3-ssts-spc700.md`), 2,048/2,048 pass, ratchet 256 opcodes, no waivers; the control mode corrupts an expectation, mutates the core and plants an unused waiver and each is caught. Claim `apu-spc700-001` (L1, component-only profile) states JSMoo-based independence and limits (no timing, no I/O, no DSP, no IPL).
- Re-run after the integration touched `spc700.[ch]` (pending-DSP-write fields): 2048/2048 still pass.

## Criterion 2: voices, BRR, envelopes, echo/FIR, noise, PMON and DSP quirks at sample level; the Phase 3 port shortcut is gone
Status: MET for the modelled behaviour; DSP hardware quirks are NOT modelled (stated); port shortcut gone.

| Evidence | Where | Result |
|----------|-------|--------|
| Voices, BRR (all four filters, range clamp), ADSR/GAIN, noise, PMON, echo/FIR, master mix and mute at sample level, oracles hand-derived from `docs/apu/dsp-model.md` | `checks/dsp-tests.sh` (17 cases, planted failure and dropped-case controls) | pass |
| Integrated, end to end: a real 65816 guest (hand-assembled, in `tests/core/core_tests.c`) waits for `$AA`/`$BB`, uploads a 92-byte SPC700 program through the clean-room IPL protocol on `$2140-$2143`, executes it; the program programs the DSP through `$F2/$F3` and keys a BRR note; the test asserts the ARAM bytes, the DSP registers, the recorded port values (`$AA`, `$BB`, `$CC` echo, execute echo, `$5A`, `$A5`), `$2144` mirroring, ENVX 127, OUTX 31, ENDX bit 0 and the stream: one silent sample, then L 339, 1693, then 2032 x38 and R 169, 846, then 1016 x38 | `apu.ipl-upload-note` (derivation in the test comment: BRR 4096, kernel weights 341/1365/342/0 at phase 0, envelope 2032, volumes `$40/$20`, master `$40`) | pass on the first run, no expectation adjusted to fit |
| Negative controls | `apu.negative-controls`: a tampered BRR header (filter 1) must fail the same note assertion while the handshake still completes; a guest that sends `$CD` instead of `$CC` never gets the echo, uploads nothing, leaves `$AA/$BB` on the ports and the stream all zero | pass |
| Without APU traffic: all-zero stream, sample counts equal the Phase 4 count model to the remainder, `$AA/$BB` driven on the ports | `apu.silent-without-traffic`; existing `s0.audio-count`, `s0.audio-phase`, `s0.audio-range` unchanged and passing | pass |
| Port shortcut gone | `$2140-$217F` read driven SMP bytes (was undriven open bus); runner output labels `ipl=clean-room-original`, `audio=dsp-model-native-32khz`, `apu-port-shortcut=none` (was `not-executed`, `silent-count-model`, `open-bus`) | `s0-replay`, `runner-output` assert the new labels; `wasm-replay` string updated but NOT run (needs the wasm toolchain) |

Not modelled, stated in `claims/apu-integrated-001.claim` and `docs/apu/integration.md`: the hardware gaussian table (an original cubic B-spline
is used), register timing inside a sample and the 32 time slots, key-on and counter phase quirks, echo clamping order details, SMP bus
timing. The roadmap's "DSP quirks at sample level" therefore holds only for the quirks listed in `docs/apu/dsp-model.md`.

Model assumptions: 32 SMP cycles per 32 kHz sample, so one SMP cycle is 2684659/128000 master clocks (about 1.024 MHz), matching the
frozen profile's `smp_dsp_ratio` MODEL-ASSUMPTION; the SMP runs instruction-atomically in catch-up and may overshoot its target by one
instruction; `FLG = $E0` and zero ARAM at power-on are model defaults.

## Criterion 3: boot ROM per the owner's stance, IPL-fidelity line on every audio claim, no Nintendo IPL
Status: MET locally.
- G9 option (a): an original 64-byte routine (`docs/apu/ipl-clean-room.md`), no Nintendo IPL byte consulted or committed.
- `checks/audio-claim-ipl.sh`: 5 audio claims (`apu-spc700-001`, `apu-map-001`, `apu-dsp-001`, `apu-integrated-001`, `s0-diagnostic-001` now audio-scoped) carry the exact line; its control rejects a deleted line, a one-word change and a line-less synthetic claim.
- Every claim touched in 07-07 keeps the line; stale statements ("not wired", "open-bus shortcut", "silent count model") were corrected.
- Stated, not changed: `profiles/s0-ntsc-lorom.profile` still carries `ipl_source=not-executed;later-gate` and `apu_shortcut=labelled-silence;...`. Its hash is anchored in the G4 record and `phase4-audio-scope.md`, and `checks/audio-observer.sh` asserts those exact lines, so editing it is an owner-confirmed profile revision, not an autonomous change. The runner, not the profile, now carries the truthful labels.

## Criterion 4: the core emits raw native-rate stereo; a check fails if rate conversion or drift correction enters the core
Status: MET locally.
- `checks/apu04-native-rate.sh` scans `c/` and `include/` (now including the integrated `sys.[ch]`, facade and public header) for the pattern list and keeps the contract sentences in `c/apu/dsp.h`; its planted resampling comment is caught with `apu04.resampling` (`--control`). Comments added in 07-07 were reworded to pass the tripwire honestly, not to hide a converter.
- The facade returns the DSP ring bytes at 32,000 Hz S16LE stereo (`XKQ_S0_AUDIO_RATE_HZ`); the sample count per advance is the count model's, exactly as before. The tripwire cannot see a converter written without those words (stated in the claims).

## State, determinism, purity
- All APU state is inside the serialized fixed-size block: `XKQ_SNES_APU_STATE_BYTES` = 99,464 (65,712 SPC700 + 968 DSP, 8 of them explicit `pad0` + 16 counters + 32,768 ring); `sizeof(xkq_core_sys)` 529,632 (multiple of 16). Two identical guest runs serialize byte-identically (`apu.ipl-upload-note`); `sys.init-writes-every-byte` passes with the new members (one implicit padding gap in the DSP struct had to be made an explicit `pad0[8]`).
- `core-purity` (+ `--control`), `wasm-core-object` (+ `--control`: the wasm32 -mcpu=mvp object has no imports), `apu-purity`, `core-mutants` (14 mutants each caught by exactly its declared cases at that point; superseded by the W1 closure below, 39 mutants), `power-on-golden`-relevant folds unchanged.
- Existing tests adapted with justification (not loosened): `s0.audio-range` and `s0.dma-boundary` forge the audio clock/phase far into the future; they now also set the APU position (`snes_apu_dsp_n`, `snes_apu_cycles`) or move `snes_audio_clock` with the forged timeline, since replaying 2^62 clocks of SMP time is not a thing the core should do. `s0.seed-regions` byte-size constants gained `XKQ_SNES_APU_STATE_BYTES`.
- Frog Hop (`scenario-replay`): short 17/17, full 40/40 assertions held, digests equal on a second run; WRAM and pixel assertions unchanged (the scenario sends no APU traffic). Runner audio digest unchanged (`6bbfbc0a...`, all-zero stream).

## Evidence run, standalone, this session
`core-tests` (159 cases), `core-purity` (+control), `wasm-core-object` (+control), `core-mutants`, `audio-observer`, `runner-output`, `s0-replay`, `spc700-vectors`, `apu-tests`, `dsp-tests`, `apu-purity`, `apu04-native-rate`, `audio-claim-ipl` (+control), `check-ledger`, `check-rights --history`, `claim-lint` (+control), `inventory-lint`, `scenario-replay`.

## Remaining
1. A required-lane run (owner's frozen-candidate yes) to measure the new rows and the larger `core-tests` against `checks/lane-budget.tsv`.
2. `wasm-replay` (string labels updated, not run) and the scheduled `ssts-spc700-upstream-pin` need their windows.
3. The profile revision above; `docs/decisions/phase3-timing.md` and the libfuturo-proof records are historical and still describe the silent model.
4. Mechanical extras not done: `claim-check` with a real results file, and hosted CI.
5. DSP hardware quirks, the gaussian table, 32-slot timing and per-cycle SMP bus behaviour are not implemented; a later phase with real hardware evidence would be needed to claim any of them.

## Lane evidence (added 2026-12-02; local, retained only in ignored `build/evidence/phase7-lane/`)
Authority: `docs/decisions/standing-local-lane-approval-2026-12-02.md`. Nothing hosted, pushed or tagged.

| Run | Candidate | Result |
|-----|-----------|--------|
| required lane, run 1 (`lane.log`) | pre-9f21186 | FAIL: `names.registry` (the SPC700 component profile kind was registered twice); claim-check and identity-validate blocked behind it |
| required lane, run 2 (`lane2.log`) | pre-9f21186 | FAIL 46/48: `claim.malformed` (two integrated APU/PPU claim statements over the 200-byte limit) |
| required lane, run 3 (`lane3.log`) | pre-9f21186 | FAIL: `identity.not-last` (identity-validate was not the last row) |
| (a fourth earlier failing run, fixed by 9001d31/e1ade49; log not retained) | | FAIL on the over-long claim statements |
| required lane, run 4 (`lane4.log`) | 9f21186, clean | **PASS 48/48 required rows, 48 controls**, real 79.28 s (user 152.75, sys 142.78); slowest check-rights 32 s, core-tests 20 s, core-mutants 19 s, poison-differential 18 s, checker-selftest 17 s |
| required lane, run 5 (`lane5.log`, `--require-clean --out build/check-p7b`) | bc5fcbd, clean (claim wording and docs changed after run 4) | **PASS 48/48, 48 controls**, real 57.10 s (load not recorded) |
| owner-local lane (`lane-owner-local.log`) | 9f21186, clean (after `scripts/cc65-toolchain.sh --install`) | PASS 2/2: scenario-build 8 s, scenario-replay 45 s; 44.9 s |
| scheduled lane (`lane-scheduled.log`) | 9f21186 | first run FAIL 10/11: `ssts-spc700-upstream-pin` E_ENV (pinned vectors not fetched). Reported by the main session as passing every row after the pinned vectors were fetched (256 files, 256000 tests); that passing run's log is NOT retained. The independent verifier reproduced the pin check pass separately. |

The four failing runs found real defects (a duplicate registry kind, two over-long claim statements, a required-row order), all fixed in
commits 83860a1, 9001d31, e1ade49, 9f21186. They are listed here deliberately; the PASS is the fourth required run, not the first.
Timing against the budget (reported, not enforced): 79.28 s against the 150 s idle and 240 s loaded targets. The load average at that
run was not recorded, so idle versus loaded is unknown; it is below both. One measurement; `checks/lane-budget.tsv` has no Phase 7 rows.

## Independent verification (2026-12-02)
`07-INDEPENDENT-VERIFICATION.md` (fresh clone, mutation probes, full-set run). Verdict gaps_found: SC1 MET, SC3 MET, SC4 MET (keyword
tripwire plus count equality), SC2 PARTIAL (port shortcut gone; "DSP quirks at sample level" not met as written).
Resolution status:
- B1 (owner decision, OPEN): ROADMAP SC2 / APU-01 text says DSP quirks at sample level; the model uses an original B-spline and has no
  32-slot timing or key-on/counter-phase quirks. APU-01 is therefore NOT marked complete; it needs an owner amendment or override
  (recommended: amend to "modelled formulas", carry the gaussian table, 32-slot timing and quirks as a later requirement).
- W1 (OPEN, recorded): no APU/DSP/SPC700 mutants in `checks/mutants.tsv`; 8 of 17 hand probes survived (dsp.c:134, :196, :285, sys.c:436,
  spc700.c:496/:507/:508/:512). The 14 mutants in core-mutants say nothing about APU code. Next step: register mutants with killing cases.
- W2 (OPEN, recorded): the 2,048-test sample misses DIV V flag, DAA half-carry and DAS threshold boundary mutants that the full set kills.
- W3 (FIXED): `claims/apu-spc700-001.claim` no longer implies the full 256,000 set runs against the core in a lane; it states that no lane
  does. The verifier ran the core on the full set once manually (256,000/256,000), not lane evidence.
- W4 (OPEN, owner): stale S0 profile APU labels; memo `docs/decisions/s0-profile-apu-labels-revision-recommendation.md`; profile unchanged.
- W5 (FIXED): planning docs updated to the lane result.
- W6 (RECORDED): DSP oracles are derived from the model's own text, so the evidence is self-consistency, not hardware agreement.
- Count drift: required `core-tests` runs 160 cases (earlier text said 159).

## Verdict (2026-12-02)
APU-02, APU-03, APU-04: complete (local, model-level, lane-verified on 9f21186). APU-01: complete only for the modelled formulas; the
requirement text is not met as written, pending B1. Phase 7: executed and lane-verified; NOT marked complete until the owner decides B1. (Superseded by the final verdict below.)

## W1 gap closure (independent verification, 2026-12-02)
Closes W1 and the W2 boundary escapes of `07-INDEPENDENT-VERIFICATION.md`; the vendored 2,048-test sample is unchanged.
- Hand-derived tests added (each expectation derived in the comment beside it): `adsr` attack end at 0x7E0 / 0x7DF, `pitch-modulation` modulated pitch cap, right-channel checks in `echo-fir` and `echo-feedback`, new `div-ya-x` and `daa-das` cases in `apu-tests` (13 cases), new core case `apu.catch-up-boundary` (161 cases).
- `checks/mutants.tsv` now registers 19 APU mutants (12 `dsp-*`, 6 `spc-*`, `sys-apu-catchup-boundary`): 39 mutants plus `none`, each caught by exactly its declared cases (ruling DEV2-M4; new `dsp=`/`apu=` suites in `checks/core-mutants.sh`). All eight verifier survivors are now killed (dsp.c:134, :285, sys.c:436, spc700.c:496, :507, :508, :512) or proven equivalent (dsp.c:196 as a comparison constant, `> 0x3FFE`; the assignment twin `pitch = 0x3FFE` is a registered mutant and is killed). The :507 DAA probe is not equivalent: A=$9A, C=0, H=0 gives $00 with C set against $A0 with C clear.
- Standalone `core-mutants`: 18.3 s wall (was about 13.6 s for 20).
- Required lane on the clean tree 7310d22 (`scripts/check.sh --lane required --require-clean --out build/check-w1`): `CHECK RESULT: PASS (48/48 required, 48 controls)`, 94.77 s real, 1-minute load 12.22 at start (loaded host; within the 240 s loaded budget, above the 150 s idle figure, which is not the applicable target under that load). Slowest rows: check-rights 41 s, checker-selftest 26 s, core-mutants 26 s, core-tests 25 s, poison-differential 20 s.

## Owner batch, profile revision and final verdict (2026-12-02)
Authority: `docs/decisions/phase7-owner-batch-2026-12-02.md` (owner-direct "follow ur recs"), and the standing local lane approval.

Resolution of the open gaps, each re-read against the independent verification:
- B1 CLOSED by the owner's amendment: ROADMAP SC2 and APU-01 now say "modelled DSP formulas, lane-verified with hand-derived oracles"; hardware-accurate quirks (gaussian table, 32-slot timing, key-on/counter-phase quirks) are a later phase and need a G3-class fixture decision first. The original wording is preserved in the decision record. The claims' not-tested lines are unchanged and still list every unmodelled quirk.
- W1 CLOSED (19 APU mutants, each caught by exactly its declared cases; section above).
- W2 CLOSED for the boundary escapes by hand-derived `div-ya-x` and `daa-das` cases; the vendored 2,048-test sample is unchanged and still weaker than the full set, which no lane runs against the core (W3 wording fixed).
- W3, W5 FIXED earlier. W6 stays RECORDED and is now the stated strength of APU-01 (self-consistency with the model text, not hardware agreement).
- W4 CLOSED: S0 profile lines `ipl_source=clean-room-original;g9-option-a;ipl-fidelity-not-hardware;no-nintendo-bytes` and `apu_shortcut=none;spc700-dsp-model-native-32khz;no-hardware-audio-claim`; `owner_confirmed=G4:2026-12-02` and `owner_record` moved to the new `docs/decisions/G4-profile-revision-apu-labels.md` (new `profile_sha256` `3f445aa54f396bc9ae544376d7ec488d5edc167827c2ef5b47f7fa4a7beb5a17`; the old G4 record and hash `5271a745...` remain, with superseded notes on the Phase 3 and 4 records). Successor scope record `docs/decisions/phase7-audio-scope.md`; `checks/audio-observer.sh` now asserts the new labels (test-first: the checks were changed first and failed red, then the data followed). Installed package, runner (`consumer/replay.c`), `package-manifest`, `wasm-replay` and identity validation follow the new record path. `package-manifest --selftest` and `installed-runner --selftest` pass standalone. The hosted Phase 4 package stays valid for the old hash and is not re-run. `wasm-replay` itself still needs the wasm toolchain window (string and path edits only, not run).
- Open, non-blocking: the scheduled full-set row is not added (I4: the passing scheduled log is still not retained); `checks/lane-budget.tsv` has no Phase 6-7 rows.

Lane runs on the final tree (HEAD 7495725, clean, standing local approval; logs ignored under `build/`):
- Required: first attempt on 3783400 FAILED 45/48 (`runner-output`: the runner still hard-coded the old confirmation date; fixed in 7495725). Final: `scripts/check.sh --lane required --require-clean --out build/check-p7c` PASS 48/48 required, 48 controls, run 20261202T050035Z-68566, real 58.71 s (user 113.52, sys 108.42), 1-minute load 7.36 at start; slowest check-rights 22 s, core-mutants 18 s, core-tests 17 s.
- Owner-local: `--lane owner-local --out build/check-p7c-ol` PASS 2/2, 49.09 s, load 9.08 after the run (12.53 on the earlier reading), scenario-replay 49 s, scenario-build 10 s.
- Cheap gates: claim-lint (+control), inventory-lint, bash32-compat, `check-rights --history` pass.

Final verdict: **Phase 7 COMPLETE** as a local, model-level result under the amended contract. APU-01..APU-04 satisfied; no hardware, accuracy or compatibility claim. Remaining items are listed above and in `.planning/m2-MILESTONE-AUDIT.md`.
