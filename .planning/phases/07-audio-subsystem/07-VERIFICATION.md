# Phase 7 verification (goal-backward), 2026-12-02

Scope: requirements APU-01..APU-04 against ROADMAP Phase 7 success criteria 1-4. Local standalone evidence only. NO lane window
(required, scheduled, owner-local, throughput) was run; every "pass" below is a single standalone check run, not lane evidence, and
`checks/lane-budget.tsv` is not re-measured for the new rows. No hardware, accuracy or compatibility claim is made anywhere.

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
- `core-purity` (+ `--control`), `wasm-core-object` (+ `--control`: the wasm32 -mcpu=mvp object has no imports), `apu-purity`, `core-mutants` (14 mutants each caught by exactly its declared cases), `power-on-golden`-relevant folds unchanged.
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
