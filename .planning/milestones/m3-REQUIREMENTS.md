# Requirements: Superfriendo

**Defined:** 2026-11-09
**Core Value:** Every SNES/Super Famicom support claim is tied to a named profile and reproducible evidence, on a deterministic machine core independent of host concerns.

**Status of this document.** Every requirement below is a **proposed hypothesis** generated in auto mode from the owner's seed (`.planning/bootstrap/PROJECT-SEED.md`) and targeted research (`.planning/research/SUMMARY.md`). None is validated or owner-accepted merely because initialization proceeded without a question. Requirements validate only when shipped with evidence; a requirement is validated per row below (see Traceability for the evidence and its limits). The sequencing is a delivery order, not a limit on the project's ambition.

**Gate tags.** `[GATE: x]` marks a requirement whose start or completion depends on an open `blocking-human` owner decision listed in PROJECT.md → Open Decisions. A tagged requirement must not be worked around silently; the gate must be resolved or the work must stay within what the gate allows.

**Hardware facts.** SNES hardware statements in research are leads from community sources. A requirement that depends on one must re-derive it from primary documentation and tests before a claim cites it.

## v1 Requirements

Proposed scope for the first delivery sequence. The owner confirmed G4 on 2026-11-11 for the exact bounded S0 NTSC/LoROM tested software-model candidate; its hardware revision remains unqualified and `profile_scoped_claims=none`. This confirmation does not establish hardware accuracy or release authority. See `docs/decisions/G4-first-profile.md`.

### Foundations and Verification

- [x] **FND-01**: Developer can run one canonical local validation command that executes exactly the fast required CI checks and exits non-zero on any failure
- [x] **FND-02**: Developer can see an exact inventory of required automated checks; a required check that is missing, skipped or cancelled fails the run visibly
- [x] **FND-03**: Each important check has a negative control that is expected to fail (no-input, wrong-input and impossible-expectation controls for replay checks)
- [x] **FND-04**: Developer can see, per run, an identity record binding results to the exact source, build and fixture identity so stale artifacts cannot satisfy a new change
- [x] **FND-05**: CI runs the same canonical command for the required path, and each added CI job is justified by a distinct recurring failure class
- [x] **FND-06**: Maintainer can read a CI run's measured critical path and record any low-risk wait/cost improvement without removing a distinct check
- [x] **FND-07**: Project uses a neutral internal identifier prefix for the first ABI symbol, package identifier, file extension and save magic, chosen before any is produced
- [x] **FND-08**: Implementation language and build system are recorded as a decision with evidence from a tracer, and confirmed by the owner before CPU implementation begins `[GATE: language]`

### Profiles and Claims

- [x] **PRF-01**: Maintainer can read a profile record naming hardware revision stance, region/timing, cartridge mapping, peripherals, IPL source, power-on RAM pattern and phase, and SMP/DSP clock ratio
- [x] **PRF-02**: Every support claim names its profile, its evidence rung and what it does not cover ("not tested" list); no unqualified "works" or "accurate" label is produced
- [x] **PRF-03**: Evidence rungs (diagnostic, instruction vectors, self-checking suite, hardware-register ROM with authored notes, source-built homebrew replay, owner-local, physical) are defined, and each claim cites its rung
- [x] **PRF-04**: The machine refuses unsupported content or profiles with a clear error and leaves any active session unchanged
- [x] **PRF-05**: Maintainer confirms or amends the first hardware/region/cartridge/controller profile before any profile-scoped claim is made `[GATE: first-profile]`

### Core Boundary and Determinism

- [x] **COR-01**: The machine core performs no file, clock, device, thread or global-state access; the host supplies content, input and storage, and consumes video, audio and results
- [x] **COR-02**: Two independent machine instances can run in the same process without sharing mutable state, demonstrated by a test
- [x] **COR-03**: Given the same profile, content and input recording, two fresh runs produce identical machine progress, raw video and raw audio
- [x] **COR-04**: Power-on RAM and phase state come from a seeded pattern recorded in every run, with no host entropy or wall-clock input
- [x] **COR-05**: Each emitted frame is self-describing (dimensions, field/region, master clocks consumed) and no fixed frame-length constant is assumed
- [x] **COR-06**: Memory reads expose a value and driven-bit mask so open-bus behavior has an explicit owner; PPU1/PPU2/CPU latches are separate
- [x] **COR-07**: A scheduler decision record (ADR) exists before PPU/DMA work, defining per-access cost, catch-up points, and a test-only stepping mode of the same core as a reference (not a second core)
- [x] **COR-08**: Core API ownership, failure behavior and lifecycle order are documented and tested, including small/null output buffers and failed load preserving the active session

### CPU

- [x] **CPU-01**: The 65C816 executes the instruction set with per-bus-access cost accounting, verified against pinned independent instruction vectors `[GATE: fixture-rights]`
- [x] **CPU-02**: The vector check has a negative control, and its claim states that vectors assume a flat address space and prove instruction semantics only, not SNES bus timing
- [x] **CPU-03**: A second-bus-master stall seam (for a future coprocessor) is demonstrated in the bus design without implementing a coprocessor

### Machine Slice (first end-to-end)

- [x] **MAC-01**: A LoROM cartridge with header detection loads; copier-header, non-power-of-two and ambiguous-region inputs are refused visibly, with generated fixtures and refusal tests
- [x] **MAC-02**: The machine runs a master-clock timeline with scanline, NMI, vblank and IRQ events and basic DMA, with a guest-independent frame boundary decided by a diagnostic
- [x] **MAC-03**: A standard joypad on port 1 is readable by auto-poll and manual read, and a diagnostic records which input the latch captured
- [x] **MAC-04**: A minimal PPU produces a deterministic raw framebuffer sufficient to display an original diagnostic result
- [x] **MAC-05**: Audio output has the correct per-frame sample counts at the profile's SMP/DSP ratio; any APU port shortcut is labelled and backs no audio claim
- [x] **MAC-06**: An original diagnostic ROM, built from in-repo source, reports its verdict through guest-visible state a headless runner can assert, without needing SRAM

### Runner, Replay and Observation

- [x] **RUN-01**: Developer can run a headless runner on a content file and an input recording, and receive an exit code plus separately observable machine progress, raw video bytes and raw audio samples
- [x] **RUN-02**: A deterministic input recording stores explicit timing as timestamped events from a fresh isolated state, and the profile expands it to per-frame input where the profile requires
- [x] **RUN-03**: Replay checks assert semantic guest behavior (register/memory result, diagnostic report or game state) alongside frame and audio digests; digests alone are labelled repeatability observations
- [x] **RUN-04**: Audio checks assert sample counts and signal properties sufficient to catch silent, missing, truncated or stuck audio
- [x] **RUN-05**: Native and a second build target (for example wasm32-wasip1) replay the same recording to identical digests as a determinism control, without any browser claim `[GATE: browser-claim for any browser claim]`

### Packaging and Consumer

- [x] **PKG-01**: Developer can build a relocatable installable package (library, header, runner, SHA-256 manifest) with no ABI-stability promise
- [x] **PKG-02**: An installed-artifact consumer, built from a relocated copy of the package, passes its checks under sanitizers, proving the installed artifact and not just the source tree
- [x] **PKG-03**: The API/ABI version, behavior revision, state format, save format, content identity and profile remain distinct identifiers, added only when a real consumer needs them

### libfuturo Integration (scratch proof)

- [x] **LFU-01**: A scratch-clone adapter proof runs the machine through libfuturo for one profile and one content, and produces results byte-identical to the headless runner, labelled non-qualifying
- [x] **LFU-02**: Adapter refusal and negative controls pass, including failed load preserving the receiver and allocation-failure behavior
- [x] **LFU-03**: A gap list marks each libfuturo mismatch (input timing, stereo audio unit, fixed geometry, content/resource slots, observation, build/fetch path) as "profile rule" or "contract change" with its trigger; no libfuturo contract extension is proposed speculatively
- [ ] **LFU-04** (DEFERRED to the future milestone, not in scope of m1-m3): Any committed change to libfuturo or another sibling repo, and any qualified route requiring a public pinned origin, waits for owner authority `[GATE: sibling-repo, public-private]`

### Fixtures and Rights

- [x] **FIX-01**: Every fixture has a ledger entry with source, build steps, exact identity (hash), license, and redistribution finding; a hash is never treated as permission
- [x] **FIX-02**: Early diagnostics are original, generated from in-repo source with recorded toolchain, and require no third-party fixture
- [x] **FIX-03**: Each third-party test ROM, vector set or homebrew is vendored only after a ledger entry and owner approval for that fixture, pinned to an exact commit `[GATE: fixture-rights]`
  - Phase 2 completion covers the enforced per-fixture policy and the exact approved 65816 fixture (`docs/decisions/G3-ssts65816.md`). Every future third-party fixture still requires its own approval; this is not blanket permission.
- [x] **FIX-04**: No commercial ROMs, Nintendo test programs, private saves, credentials or protected firmware appear in source or public CI
- [x] **FIX-05**: Observational hardware tests are counted as evidence only with an authored expected-result note

### Playable Scenario (PPU, interrupts, HDMA)

- [x] **PPU-01**: BG modes 0 and 1, OBJ, scrolling, CGRAM/VRAM access, HDMA and NMI/IRQ behave as required by the chosen scenario, with mid-scanline register writes timestamped
- [x] **PPU-02**: A source-built, rights-cleared homebrew scenario replays from an input recording with semantic game-state assertions and frame digests, claimed as a scenario and not as compatibility `[GATE: fixture-rights]`
- [x] **HRD-01** (post-milestone-2, owner-approved 2026-12-02): the full 256,000-test spc700 set runs against the core in a scheduled row with a control; its passing log is retained; Phase 6-7 lane-budget rows exist; native-vs-WASM scenario replay is compared or stopped at an owner gate
- [x] **PPU-04** (post-milestone-2, owner-approved 2026-12-02): a second original-asset scenario covers windows, colour math, mode 7 and line-boundary HDMA effects (sub-scanline timing not tested) on the modelled PPU with hand-derived expectations, controls and mutants (model-level, no hardware claim)
- [x] **HRD-02** (Phase 10, owner-approved 2026-12-02, `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md`): parser fuzzing in a scheduled lane for the ROM header, replay and snapshot parsers (the snapshot target is met by the scheduled row `fuzz-snapshot-parser` of plan 11-05, with the declared limits), with a control that proves the harness detects a planted defect
- [x] **HRD-03** (Phase 10): a generated claims report lists every claim with profile, rung and not_tested lines, and fails on drift from the claim files
- [x] **HRD-04** (Phase 10): registered mutants cover the Phase 8-9 core code, including the mode-7 floor-vs-trunc case/mutant `sys-m7-floor-trunc`, each killed by exactly its declared cases, with a DEV2-M6 ruling for the mutant cap
- [x] **HRD-05** (Phase 10): a fresh-context independent verifier covers Phases 8 and 9, and the decision index states that L4 means replay reproducibility only
- [x] **STA-01** (Phase 11, owner-approved 2026-12-02, narrowed): a deterministic versioned snapshot of the S0 machine round-trips: snapshot at a chunk boundary plus replay of the remainder equals straight-through, natively, and under WASI for ONE recording (the S0 PASS guest with the `mid120` recording) in one consumed window on 37678e6 (determinism control only, not portability) (rewind, UI, L0 deferred)
- [x] **DBG-01** (Phase 11, narrowed; complete natively 2026-12-03, trace of a resumed run deferred and declared not_tested): a deterministic trace and a diff tool report the first divergence between two runs with a negative control (interactive debugger deferred)
- [x] **CRT-01** (Phase 12, owner-approved 2026-12-02, narrowed; complete for the native part 2026-12-03, local, model-level, L0 diagnostic-only): a HiROM map-mode `$21`/`$31` profile (`s0-ntsc-hirom`, core and facade only) maps ROM per the documented HiROM wiring and runs an original generated guest with hand-derived expectations, controls and mutants; ExHiROM is refused and pinned by a test; no runner, package, snapshot or WASI support in this slice
- [x] **CRT-02** (Phase 12, owner-approved 2026-12-02, narrowed; complete for the native part 2026-12-03, local, model-level, L0 diagnostic-only): LoROM battery SRAM (`s0-ntsc-lorom-sram`, core and facade only) has an `xkq-sram-v1` save file written and read through `xkq_sram_export`/`xkq_sram_import`, a power-cycle test with an original generated guest and wrong-size tests; snapshots of SRAM carts are refused; no runner flags
- [x] **PPU-03**: Whether the scenario needs the APU handshake is established before the scenario phase; if so, the IPL stance moves forward

### Audio Subsystem (SPC700 / DSP)

- [x] **APU-01**: The SPC700 and S-DSP produce 32 kHz stereo output covering voices, BRR, envelopes, echo/FIR, noise and pitch modulation as modelled formulas, lane-verified with hand-derived oracles; hardware-accurate quirks (gaussian table, 32-slot timing, key-on/counter-phase quirks) are a later phase and need a G3-class fixture decision first (amended by the owner 2026-12-02, `docs/decisions/phase7-owner-batch-2026-12-02.md`; original wording kept there)
- [x] **APU-02**: The SPC700 boot ROM is provided per the owner's stance (clean-room routine with an explicit "IPL fidelity" line, owner-supplied image loaded at runtime and never committed, or upload-only HLE labelled as a non-claim) `[GATE: ipl-stance]`
- [x] **APU-03**: The SPC700 passes pinned independent instruction vectors, with their independence and limits stated in any claim `[GATE: fixture-rights]`
- [x] **APU-04**: Resampling and drift correction stay outside the core; the core emits raw native-rate samples

### Performance and Milestone Hygiene

- [x] **PRF-10**: A performance lane measures emulated throughput on identified equal workloads with output and profile held constant, and no optimization lands without a measured bottleneck
- [x] **REL-01**: At each milestone close, `main` is green, open PRs are triaged, the rolling roadmap and lessons are updated, and the exact tested artifact is targeted for release only when rights, qualification and authority are ready
- [x] **REL-02**: Planning milestone numbers and software release versions are kept separate
- [x] **REL-03**: Any gate that blocks a release is named with its owner and next action; no new risk is silently accepted and no existing stop is lifted without the owner

## v2 Requirements

Acknowledged and deferred; each needs its own profile and evidence rung. Not in the current roadmap.

### Timing and Cartridge Breadth

- **TIM-01**: Cycle-level DMA/HDMA, DRAM refresh and IRQ/NMI edge behavior with a stated console-revision stance
- (CRT-01 and CRT-02 moved to v1 as Phase 12 requirements, narrowed: HiROM `$21`/`$31` with ExHiROM refused; LoROM battery SRAM; ExHiROM, HiROM SRAM and runner support stay deferred)
- **REG-01**: PAL region profile with its own diagnostics. STOPPED at the Phase 12 source gate (2026-12-02): the Nintendo manual gives only the `$213F` bit 4 PAL flag; the 312-line frame, 1364-clock line and 21.28137 MHz clock are community-sourced (fullsnes, snes.nesdev.org, wiki.superfamicom.org), which does not meet the primary-source criterion; stays v2 (reason recorded verbatim in `docs/decisions/phase12-pal-source-gate-2026-12-02.md`, from `.planning/phases/12-cartridge-and-region-breadth/12-CONTEXT.md` decision 9; the manual's negative was first read by one reviewer and re-read against the same PDF hash in plan 12-08)
- **PER-01**: Additional peripherals (mouse, multitap, light gun) with per-peripheral fixtures
- **COP-01**: Cartridge coprocessors one chip at a time, each gated on firmware rights `[GATE: firmware-rights]`

### Hosts and Tooling

- **HST-01**: Native interactive host (pacing, device audio, resampling, controller mapping)
- **HST-02**: Browser target with browser checks, only if promised `[GATE: browser-claim]`
- (STA-01 and DBG-01 moved to v1 as Phase 11 requirements, narrowed; rewind and an interactive debugger stay deferred)
- **PHY-01**: Physical hardware observation `[GATE: physical-hardware]`

## Out of Scope

| Feature | Reason |
|---------|--------|
| Commercial ROMs, Nintendo test programs, protected firmware in source or public CI | Rights; owner policy in AGENTS.md |
| "Plays X%" / "fully accurate" / "cycle-accurate" claims | Claims must name profile and evidence; a booting game or hash proves little |
| Matching another emulator's output as proof of correctness | Agreement cannot select the correct emulator; shared assumptions can share bugs |
| Copying another emulator's timing tables, API layout, thresholds, license or chip code | Does not transfer; provenance and licensing risk |
| Save states, rewind, netplay, frontends in the first delivery sequence | Not core to the first evidence-backed slice; deferred to v2 |
| Choosing a license, repository visibility or release in initialization | Owner decisions; kept open in PROJECT.md |
| Browser claims or recurring browser CI in v1 | No browser target promised; only a determinism control is proposed |
| Speculative libfuturo API extension or a long-lived duplicate host contract | Prove a specific SNES use case and record a concrete gap first |

## Traceability

Populated during roadmap creation (2026-11-09) and extended 2026-12-02 (HRD-01, PPU-04). Phase mapping follows `.planning/ROADMAP.md`; gate IDs refer to its Gate Register. "Pending" is no longer used (see Coverage); "Deferred" means blocked-human and moved to the future milestone; a requirement is validated per row below, at the scope and evidence stated in that row.

| Requirement | Phase | Status |
|-------------|-------|--------|
| FND-01 | Phase 1 | Complete |
| FND-02 | Phase 1 | Complete |
| FND-03 | Phase 1 | Complete |
| FND-04 | Phase 1 | Complete |
| FND-05 | Phase 4 | Complete: hosted run 46794378889 passed the canonical required lane (42/42, 61 s) and its retained artifact passes `--evidence-check`; earlier failures 46765782584, 46772683523, 46786464626 are recorded history |
| FND-06 | Phase 4 | Complete: measured hosted critical path recorded in 04-CI-REVIEW.md (run 46794378889: job 1m26s, lane 61 s, LLVM install 15 s), no check removed |
| FND-07 | Phase 1 | Complete |
| FND-08 | Phase 1 | Complete (gate G2 resolved 2026-11-09: owner confirmed C17 with CMake only; phases/01-*/LANGUAGE-DECISION.md) |
| PRF-01 | Phase 3 | Complete |
| PRF-02 | Phase 1 | Complete |
| PRF-03 | Phase 1 | Complete |
| PRF-04 | Phase 1 | Complete |
| PRF-05 | Phase 3 | Complete |
| COR-01 | Phase 1 | Complete |
| COR-02 | Phase 3 | Complete |
| COR-03 | Phase 3 | Complete |
| COR-04 | Phase 2 | Complete |
| COR-05 | Phase 3 | Complete |
| COR-06 | Phase 2 | Complete |
| COR-07 | Phase 2 | Complete |
| COR-08 | Phase 4 | Complete |
| CPU-01 | Phase 2 | Complete |
| CPU-02 | Phase 2 | Complete |
| CPU-03 | Phase 2 | Complete |
| MAC-01 | Phase 3 | Complete |
| MAC-02 | Phase 3 | Complete |
| MAC-03 | Phase 3 | Complete |
| MAC-04 | Phase 3 | Complete |
| MAC-05 | Phase 3 | Complete |
| MAC-06 | Phase 3 | Complete |
| RUN-01 | Phase 4 | Complete |
| RUN-02 | Phase 1 | Complete |
| RUN-03 | Phase 4 | Complete |
| RUN-04 | Phase 4 | Complete (observer-only per the 2026-11-12 owner interpretation, `docs/decisions/phase4-audio-scope.md`; `checks/audio-observer.sh --selftest` 16 cases and `--scope-record-check` re-confirmed passing 2026-12-01; S0 machine audio is counted silence, machine waveform work stays Phase 7, no waveform or audio-quality claim) |
| RUN-05 | Phase 4 | Complete |
| PKG-01 | Phase 4 | Complete |
| PKG-02 | Phase 4 | Complete |
| PKG-03 | Phase 4 | Complete |
| LFU-01 | Phase 5 | Complete as scoped (owner accepted 2026-12-02, docs/decisions/lfu01-scoped-acceptance-2026-12-02.md): non-qualifying scratch proof; raw audio byte-identical, raw video identical via documented lossless mapping, 5 of 9 progress columns match; runner progress and video digests are NOT reproducible through lf_* (contract gap, GAP-LIST.md); byte-identity is not claimed beyond this scope |
| LFU-02 | Phase 5 | Complete (25 controls pass incl. failed load preserving receiver and allocation failure at all 5 ordinals; docs/libfuturo-proof/RESULT.md) |
| LFU-03 | Phase 5 | Complete (7-row classified gap list, docs/libfuturo-proof/GAP-LIST.md) |
| LFU-04 | Phase 5 | Deferred: blocked-human (gates G6, G7), moved to the future milestone 2026-12-03; unchecked on purpose; no work is pending inside m1-m3; unblock via `docs/decisions/owner-decision-packet-g6-g7-g10-g11.md` |
| FIX-01 | Phase 1 | Complete |
| FIX-02 | Phase 1 | Complete |
| FIX-03 | Phase 2 | Complete — current pinned fixture approved at G3 |
| FIX-04 | Phase 1 | Complete |
| FIX-05 | Phase 6 | Complete (checks/claim-check.sh sweep; inside the passing required lane 48/48 on 9f21186, local, 2026-12-02) |
| PPU-01 | Phase 6 | Complete as a model-level result (16 ppu.* core cases with negative controls, six sys.c mutants; required lane PASS 48/48 on 9f21186, local, 79 s; independent verification 06-INDEPENDENT-VERIFICATION.md warnings closed) |
| PPU-02 | Phase 6 | Complete as an original-asset scenario (Frog Hop; not Castle Platformer, not compatibility): owner-local lane PASS 2/2 on 9f21186 (scenario-build 8 s, scenario-replay 45 s, run 20261202T041930Z-12157); the L4 claim is citable on that single local run with its not-tested list |
| PPU-03 | Phase 5 | Complete (static source reading; docs/decisions/PPU-03-apu-handshake.md) |
| APU-01 | Phase 7 | Complete as amended by the owner (2026-12-02): modelled formulas, lane-verified with hand-derived oracles (dsp-tests 17 cases, apu.ipl-upload-note sample stream, 19 APU mutants each caught). The oracles derive from the model's own text, so this is self-consistency, not hardware agreement; the gaussian table (an original cubic B-spline is used), 32-slot timing and key-on/counter-phase quirks are NOT modelled and stay in the claims' not-tested lines (`claims/apu-integrated-001.claim`) |
| APU-02 | Phase 7 | Complete (G9 option a: original clean-room routine; IPL-fidelity line enforced on 5 audio claims by `audio-claim-ipl`; no Nintendo IPL byte used; required lane 48/48 on 9f21186) |
| APU-03 | Phase 7 | Complete (2,048 pinned SingleStepTests spc700 vectors pass, 256-opcode ratchet, no waivers; the sample is weaker than the full set on DIV/DAA/DAS boundaries (W2); the full 256,000 set is hash-checked by the scheduled pin row and, since Phase 8, run against the core by the scheduled row `spc700-vectors-full`: 256,000/256,000 pass inside scheduled lane PASS 12/12 on d03540f, with the DIV-mutant control caught; that log is retained at git-ignored `build/evidence/scheduled-lane/d03540f-pass.log`, so only the summary in `docs/checks.md` and `docs/evidence/` is in the repo; required lane 48/48) |
| APU-04 | Phase 7 | Complete as a tripwire plus count equality (`apu04-native-rate` with planted control; the core emits raw 32 kHz S16 stereo; the check cannot see a keyword-free resampler; required lane 48/48) |
| HRD-01 | Phase 8 | Complete (local, model-level): scheduled row `spc700-vectors-full` 256,000/256,000 with two controls caught (41 s alone); scheduled lane PASS 12/12, 8 controls, 410.72 s on d03540f, log retained at git-ignored `build/evidence/scheduled-lane/d03540f-pass.log` (summary row in `docs/checks.md`); lane-budget rows 06-06, 07-07, 08-01; one native-vs-WASI Frog Hop `short.xkqr` window consumed on 3c063a6, PASS in 25.2 s, digests equal, determinism control only (no browser claim); `docs/decisions/phase8-9-owner-batch-2026-12-02.md`, `.planning/phases/08-hardening-slice/08-VERIFICATION.md` |
| PPU-04 | Phase 9 | Complete at model level: required lane PASS 48/48 and owner-local PASS 4/4 on ae19a05 (local, single runs); 38 new core cases, 26 new mutants, Prism Pad 68 hand-derived pixels; no hardware, accuracy or compatibility claim. Warnings W1 (negative fractional mode 7 position unpinned) and W2 (half-colour rule MR-C1 may differ from hardware; confirmed as a labelled model choice in `docs/decisions/phase9-half-colour-rule-2026-12-02.md`); see `.planning/phases/09-ppu-coverage-expansion/09-VERIFICATION.md` |
| HRD-02 | Phase 10 | Complete (local): scheduled row `fuzz-recording-parser` (seeded structure-aware driver `tests/fuzz/xkq_fuzz.c`: recording 300000, ROM header 60000, facade load 8000 inputs, 19 s) with planted-defect control `fuzz.planted-oob` and reach-gate control; snapshot target met by the scheduled row `fuzz-snapshot-parser` (plan 11-05: seeded layout-aware driver target `snap`, 2000 inputs, planted-defect control `fuzz.planted-oob` with a dropped DSP bound, a dropped fault refusal and a commit ahead of validation; native only, not coverage guided, S0 image only, no claim cites it); no new dependency or toolchain pin; `.planning/phases/10-evidence-hardening/10-VERIFICATION.md` |
| HRD-03 | Phase 10 | Complete (local): `checks/claims-report.sh --check` (required row `claims-report`, control `claims.report-drift`) regenerates `docs/claims-report.md` (13 claim sections) from the claim files and fails on drift or an uncovered claim; enumerator limits declared in `docs/checks.md` |
| HRD-04 | Phase 10 | Complete (local, model-level): 77 registered mutants plus the `none` control, including `sys-m7-floor-trunc`, each detected by exactly its declared cases (`checks/core-mutants.sh`, 55-61 s); DEV2-M6 ruling (cap 80, 77 used) in `docs/checks.md`; surviving rounding, `py > 1023`, centre-sign and BG3/TM/TSW gaps are declared `not_tested` lines |
| HRD-05 | Phase 10 | Complete: fresh-context independent verification of Phases 8 and 9 (`10-INDEPENDENT-VERIFICATION.md`, passed with warnings, unedited) with every finding dispositioned in `10-VERIFIER-RESPONSE.md`; L4 means replay reproducibility only (`claims/RUNGS.md` line 30, PROJECT.md Key Decisions); required lane PASS 49/49 on 771c2c3 |
| STA-01 | Phase 11 | Complete (narrowed, same approval; local, model-level, L0 diagnostic-only), exact scope: native snapshot round trip at four capture points, plus ONE WASI window consumed on 37678e6 (tree sha256 88561b3068cb5a3fbf021708af9e9935fbf5be0caf4e03b124a0bdca55f65a8d, owner "follow ur recs" 2026-12-03, run once, 19.79 s, PASS: WASI chunk-60 and final snapshots equal the native bytes and the WASI resume from the native snapshot reproduces them) for ONE recording only; a determinism control, not portability, no browser, throughput, hosted CI or hardware claim; digest `docs/evidence/phase11-wasm-window-digest.md`. Phase 11 closed natively 2026-12-03 (`11-VERIFICATION.md` now passed). Not the whole-Phase WASM claim: DBG-01 trace under WASM stays not tested. Independent verification: `.planning/phases/11-save-states-and-trace-tooling/11-INDEPENDENT-VERIFICATION.md` (PASS WITH WARNINGS, no blocker), every finding dispositioned in `11-VERIFIER-RESPONSE.md` (plan 11-09); the resume cursor is now derived from the snapshot, the window command carries `--expect-tree`. Evidence: claim `claims/state-snapshot-001.claim` (L0, diagnostic-only); required rows `core-tests`, `core-mutants` (91 mutants), `consumer-ctest`, `snapshot-roundtrip` (four capture points, six controls); scheduled seeded fuzz `fuzz-snapshot-parser` (not cited); `docs/checks.md` sections Phase 11 snapshot format, runner round trip, snapshot mutants, snapshot fuzz, claims; `checks/wasm-replay.sh --snapshot-selftest` run once under WASI |
| DBG-01 | Phase 11 | Complete for the native part (narrowed, same approval; local, model-level, L0 diagnostic-only): first-divergence trace and diff tool with a negative control; interactive debugger deferred. Native evidence done: claim `claims/debug-trace-001.claim` (L0, diagnostic-only); required rows `trace-determinism` (seven planted writers), `trace-diff` (48 hand-derived scenarios, 21 tool mutants), `core-tests`, `consumer-ctest`; native done, the trace of a resumed run deferred and declared; independent verification `11-INDEPENDENT-VERIFICATION.md` (PASS WITH WARNINGS), every finding dispositioned in `11-VERIFIER-RESPONSE.md` (plan 11-09); Phase 11 closed 2026-12-03 (`11-VERIFICATION.md` human_needed; the WASI window concerns STA-01 only) |
| CRT-01 | Phase 12 | Complete for the native part (narrowed, same approval; local, model-level, L0 diagnostic-only): core and facade profile `s0-ntsc-hirom` (not G4-confirmed, no profile record) maps ROM for HiROM `$21`/`$31` per hand-derived public wiring, runs an original generated guest from the HiROM reset vector, refuses ExHiROM (pinned), wrong-profile, ambiguous and truncated images; claim `cart-hirom-001`; no hardware observation, no runner, package, snapshot or WASI support; mutant table scheduled and not cited. Evidence pointers: required rows `core-tests`, `s0-replay`, `check-ledger` (the claim cites only these); response to the fresh-context verifier `.planning/phases/12-cartridge-and-region-breadth/12-VERIFIER-RESPONSE.md` (every finding dispositioned, none stopped); independent verification `.planning/phases/12-cartridge-and-region-breadth/12-INDEPENDENT-VERIFICATION.md` (PASS WITH WARNINGS, no blocker, committed unedited); verification inputs `.planning/phases/12-cartridge-and-region-breadth/12-VERIFICATION-INPUTS.md`; cumulative lane table in `docs/checks.md` (sections "Phase 12 final lane, cumulative accounting and budget verdict" and "Phase 12 plan 12-08"; final tree window PASS 52/52, 132.97 s on ff96ed9; a later reading on 37678e6 was 155.03 s at load 4.7, which misses the 150 s reported target by about 5 s, see `.planning/m3-MILESTONE-AUDIT.md`). |
| CRT-02 | Phase 12 | Complete for the native part (narrowed, same approval; local, model-level, L0 diagnostic-only): core and facade profile `s0-ntsc-lorom-sram` (not G4-confirmed, no profile record) models 2..32 KiB LoROM battery SRAM with an `xkq-sram-v1` file written and read through `xkq_sram_export` and `xkq_sram_import`, a power-cycle test with an original generated guest and wrong-size tests; snapshots of SRAM carts are refused; claim `cart-sram-001`; no battery hardware behaviour, no runner flags, no WASI support; mutant table scheduled and not cited. Evidence pointers: required rows `core-tests`, `s0-replay`, `check-ledger` (the claim cites only these); response to the fresh-context verifier `.planning/phases/12-cartridge-and-region-breadth/12-VERIFIER-RESPONSE.md` (every finding dispositioned, none stopped); independent verification `.planning/phases/12-cartridge-and-region-breadth/12-INDEPENDENT-VERIFICATION.md` (PASS WITH WARNINGS, no blocker, committed unedited); verification inputs `.planning/phases/12-cartridge-and-region-breadth/12-VERIFICATION-INPUTS.md`; cumulative lane table in `docs/checks.md` (sections "Phase 12 final lane, cumulative accounting and budget verdict" and "Phase 12 plan 12-08"; final tree window PASS 52/52, 132.97 s on ff96ed9; a later reading on 37678e6 was 155.03 s at load 4.7, which misses the 150 s reported target by about 5 s, see `.planning/m3-MILESTONE-AUDIT.md`). |
| PRF-10 | Phase 4 | Complete (installed throughput lane: three samples on 2026-11-12 and three on 2026-12-01 at 5278d4bd54dc, same workload, profile and output mode, outside the PR gate; required lane PASS 42/42 in 98.17 s loaded against the unchanged 240 s ceiling; idle 150 s not measured; evidence in 04-RUNTIME.md section "Consumed required-lane and throughput windows at 5278d4bd54dc" (2026-12-01); harness wall time and emulated throughput remain separate measurements) |
| REL-01 | Phase 5 | Complete: owner approved one local lane window (2026-12-02, "yes"); `scripts/check.sh --lane required --require-clean` on clean tree d1c80b8 PASS 42/42 required, 42 controls in 74 s (evidence build/evidence/phase5-lane/lane.log, not a qualified runtime window); no open PRs; roadmap, lessons and state updated; no release targeted (docs/milestone-1-close.md) |
| REL-02 | Phase 5 | Complete (docs/milestone-1-close.md; no tag or version) |
| REL-03 | Phase 5 | Complete (gates named with owner and next action in docs/milestone-1-close.md; none resolved) |

**Coverage:**
- Requirements: 68 total (58 v1 plus HRD-01, PPU-04, HRD-02..05, STA-01 and DBG-01 promoted for Phase 11, and CRT-01 and CRT-02 promoted for Phase 12, added under `docs/decisions/post-phase7-owner-batch-2026-12-02.md` and `docs/decisions/phase8-9-owner-batch-2026-12-02.md` and `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md`)
- Mapped to phases: 68
- Unmapped: 0 ✓
- Status: 67 Complete (several narrowed, see rows), 1 Deferred (LFU-04, blocked-human). Nothing is Pending.
- Planning milestones: m1 = Phases 1-5, m2 = Phases 6-9, m3 = Phases 10-12 (HRD-02..05, STA-01, DBG-01, CRT-01, CRT-02). Snapshot `.planning/milestones/m3-REQUIREMENTS.md`.
- v2 (not mapped, see above): TIM-01, REG-01 (stopped, PAL source gate), PER-01, COP-01, HST-01, HST-02, PHY-01. All are in ROADMAP section "Future milestone (not started)".

---
*Requirements defined: 2026-11-09*
*Last updated: 2026-12-03 at planning milestone 3 close (68 requirements mapped: 67 Complete, 1 Deferred)*
