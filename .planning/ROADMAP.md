# Roadmap: Superfriendo

## Overview

Superfriendo starts with an executable harness instead of a research phase. Phase 1 runs an original diagnostic end to end through a host-free core skeleton and produces the evidence the owner needs to confirm the implementation language. Phase 2 fixes the 65C816 and its bus contract against independent vectors. Phase 3 delivers the first real machine slice on an original LoROM diagnostic. Phase 4 puts that slice behind a headless runner and an installed, relocated package. Phase 5 checks libfuturo with a scratch adapter and closes the candidate first planning milestone. Phases 6 and 7 add a rights-cleared playable scenario (PPU, HDMA, interrupts) and the SPC700/S-DSP audio subsystem. Phase 8 hardens the evidence (full-set spc700 scheduled row, retained scheduled log, lane-budget rows, one native-vs-WASM scenario replay window). Phase 9 expands PPU coverage (windows, colour math, mode 7, line-boundary HDMA effects) with a second original scenario, at model level. Phases 10-12 (planning milestone 3) harden evidence (fuzzing, generated claims report, mutants, independent verifier), add a versioned snapshot and first-divergence trace tooling, and add HiROM and LoROM battery SRAM at diagnostic level; PAL stopped at its source gate.

Every claim names its profile, its evidence rung and what it does not cover. All requirements are still proposed hypotheses (see REQUIREMENTS.md). The phase order is a hypothesis built from `.planning/research/SUMMARY.md` and is open to owner review. This is a rolling roadmap: Phases 1-3 are detailed, Phases 4-5 are moderately detailed and Phases 6-9 were kept deliberately light until the gates and experiments before them resolved (all of Phases 1-12 are now complete at the scopes stated in their rows).

**Milestone labels (defined once).** Planning milestone 1 (m1) = Phases 1-5; planning milestone 2 (m2) = Phases 6-9; planning milestone 3 (m3) = Phases 10-12. All are planning labels only (owner batch `docs/decisions/milestone-3-close-owner-batch-2026-12-03.md`). Everything not done is in [Future milestone (not started)](#future-milestone-not-started).

**Planning milestone vs software version.** "Planning milestone 1" (candidate: Phases 1-5) is a planning label. It is not a software version and does not promise a release. Release targeting happens only at a milestone close, and only when rights, qualification and authority are ready (REL-01..03).

**Gates.** A `blocking-human` decision that a phase depends on appears as a named gate on that phase, with its owner, what is needed and when. This roadmap resolves none of them. The consolidated list is in [Gate Register](#gate-register).

## Phases

> **Planning milestone 1 (Phases 1-5) is closed WITHOUT a release (2026-12-02).** Audit: `.planning/m1-MILESTONE-AUDIT.md`; archived snapshot: `.planning/milestones/m1-ROADMAP.md`. Planning milestone 2 (Phases 6-9) was later executed locally; see `.planning/m2-MILESTONE-AUDIT.md`. Planning milestone 3 (Phases 10-12) is closed locally, WITHOUT a release or tag (2026-12-03): audit `.planning/m3-MILESTONE-AUDIT.md`, snapshot `.planning/milestones/m3-ROADMAP.md`. G6, G7, G10 and G11 remain open; see the future-milestone section and `docs/decisions/owner-decision-packet-g6-g7-g10-g11.md`.

**Phase Numbering:**
- Integer phases (1, 2, 3): Planned milestone work
- Decimal phases (2.1, 2.2): Urgent insertions (marked with INSERTED)

Decimal phases appear between their surrounding integers in numeric order.

- [x] **Phase 1: Executable Foundations and Language Tracer** - Canonical check command, original L0 diagnostic with negative controls, run identity, fixture ledger, claim records, and the tracer evidence for the language decision (completed 2026-11-09)
- [x] **Phase 2: 65C816 CPU and Bus Contract** - 65C816 with per-access cost against pinned vectors; open-bus mask, seeded power-on state, scheduler ADR and second-bus-master seam fixed before PPU/DMA (completed 2026-11-10)
- [x] **Phase 3: S0 Vertical Slice** - First end-to-end machine: LoROM, timeline, NMI/IRQ, basic DMA, minimal PPU, port-1 joypad, silent audio at correct counts, original diagnostic verdict (completed 2026-11-11)
- [x] **Phase 4: Headless Runner and Installed-Artifact Proof** - Headless runner with separate outputs and semantic replay checks, relocatable package proven through a moved consumer, cross-target determinism control, CI and performance lane (closed 2026-12-02; LFU-01 accepted as scoped by the owner: runner progress/video digests not reproducible through lf_*; REL-01 closed by local lane pass 42/42; see 05-VERIFICATION.md and m1-MILESTONE-AUDIT.md)
- [x] **Phase 5: libfuturo Adapter Proof and Milestone Close** - Scratch, non-qualifying libfuturo adapter with a classified gap list; APU-handshake question answered (no handshake in the candidate; Phase 6 before 7 stays, G9 unchanged); first planning milestone closed without a release (closed 2026-12-02; LFU-01 accepted as scoped by the owner: runner progress/video digests not reproducible through lf_*; REL-01 closed by local lane pass 42/42; see 05-VERIFICATION.md and m1-MILESTONE-AUDIT.md)
- [x] **Phase 6: First Playable Scenario** - PPU, HDMA and interrupt behaviour sufficient for a source-built, rights-cleared homebrew scenario replayed with semantic game-state assertions (complete 2026-12-02: required lane 48/48, owner-local lane 2/2 on 9f21186; scenario claim only, not compatibility)
- [x] **Phase 7: Audio Subsystem** - SPC700 and S-DSP at native 32 kHz stereo, verified as modelled DSP formulas with hand-derived oracles, with the boot ROM provided per the owner's IPL stance (complete 2026-12-02 under the owner's amendment of SC2/APU-01: required lane 48/48 in 58.7 s and owner-local 2/2 on 7495725, local; model-level, no hardware claim; see 07-VERIFICATION.md)
- [x] **Phase 8: Hardening Slice** - Scheduled full-set spc700 core row with a control, a retained scheduled-lane log, Phase 6-7 lane-budget rows, native-vs-WASM scenario replay (the WASM run is a runtime window; stops for a one-line owner yes if it exceeds the standing local approval). Owner-approved 2026-12-02 (`docs/decisions/post-phase7-owner-batch-2026-12-02.md`); complete 2026-12-02, local, model-level: the one WASM window was granted by `docs/decisions/phase8-9-owner-batch-2026-12-02.md` and consumed on 3c063a6 (determinism control only; see `08-VERIFICATION.md`)
- [x] **Phase 9: PPU Coverage Expansion** - Windows, colour math, mode 7 and line-boundary HDMA effects (sub-scanline timing not tested) driven by a second original-asset scenario built with the pinned cc65 and in-repo generators; model-level, no hardware claim. Owner-approved 2026-12-02 (same record); complete 2026-12-02 at model level (required lane 48/48, owner-local 4/4; two non-blocking warnings, see `09-VERIFICATION.md`)
- [x] **Phase 10: Evidence Hardening** - scheduled parser fuzzing, generated claims report, Phase 8-9 mutants, independent verifier (owner-approved 2026-12-02)
- [x] **Phase 11: Save States and Trace Tooling** - versioned snapshot with round-trip check, trace/diff tooling (owner-approved 2026-12-02); complete 2026-12-03, local, model-level (`11-VERIFICATION.md` passed). Success criterion 1 is met natively and under WASI for one recording only (one window consumed on 37678e6, PASS, determinism control, not portability; `docs/evidence/phase11-wasm-window-digest.md`)
- [x] **Phase 12: Cartridge and Region Breadth** - HiROM, battery SRAM, PAL only with a primary source (owner-approved 2026-12-02); complete for the native part 2026-12-03, local, model-level, L0 diagnostic-only, narrowed: HiROM `$21`/`$31` (ExHiROM refused) and LoROM battery SRAM (snapshots of SRAM carts refused) on core and facade profiles that are not G4-confirmed; no hardware observation, no runner, package, snapshot or WASI support; PAL stopped at the source gate (REG-01 stays v2, `docs/decisions/phase12-pal-source-gate-2026-12-02.md`); fresh-context verification PASS WITH WARNINGS, every finding dispositioned in `12-VERIFIER-RESPONSE.md`

## Phase Details

### Phase 1: Executable Foundations and Language Tracer
**Goal**: The developer can run one canonical command that builds and exercises an original L0 diagnostic end to end (host-free core skeleton, C-callable facade, relocated C consumer) with negative controls, a run identity record, a fixture ledger and claim records. The tracer evidence lets the owner confirm the implementation language before any CPU code is written.
**Mode:** mvp
**Depends on**: Nothing (first phase)
**Requirements**: FND-01, FND-02, FND-03, FND-04, FND-07, FND-08, FIX-01, FIX-02, FIX-04, PRF-02, PRF-03, PRF-04, COR-01, RUN-02
**Success Criteria** (what must be TRUE):
  1. The canonical local command (placeholder `scripts/check.sh`) runs exactly the inventoried required checks and exits non-zero when any of them fails. Deliberately removing, skipping or cancelling a required check makes the run fail visibly.
  2. An original L0 diagnostic, generated from in-repo source with its toolchain recorded, runs from a fresh isolated state and an input recording of timestamped events. It goes through the core skeleton, the facade and a C consumer built from a relocated copy, and reports machine progress, raw video and raw audio as separate outputs. Its no-input, wrong-input and impossible-expectation controls fail as expected.
  3. Every run writes an identity record that binds its results to the exact source, build, fixture and profile identity, and an artifact from a different source revision cannot satisfy the check. The fixture ledger records source, build steps, hash, license and redistribution finding for every fixture. A check fails on any binary fixture that has no ledger entry, and no commercial ROM, Nintendo program, private save, credential or protected firmware is present.
  4. A check enforces that the core performs no file, clock, device, thread or global-state access, and it fails on a deliberate violation. Unsupported content or an unsupported profile is refused with a clear error and leaves the session unchanged. The L0 claim record names its profile, evidence rung (rungs L0-L6 defined) and "not tested" list, and a check rejects an unqualified "works" or "accurate" label.
  5. The neutral internal identifier prefix is recorded before any ABI symbol, package identifier, file extension or save magic exists. A language decision record presents the tracer evidence for the owner: relocated-consumer run, allocation-failure injection through caller hooks on the create path, the scratch libfuturo build-hook spike (gate 2a), and toolchain acquisition cost. Phase 1 closes when the owner confirms the language. If the owner has not confirmed, the record is marked blocked and Phase 2 does not start.
**Gates**:
  - **G1 Toolchain acceptance** (blocking-human; owner). Needed: accept or decline installing a pinned toolchain the machine does not have (research recommends a pinned rustup toolchain; `rustc`/`cargo` are absent locally). When: before the tracer installs anything. The tracer may begin before G1 using locally present tools (Apple clang, CMake). If G1 is declined, the language record says which candidates could not be traced.
  - **G2 Implementation language and build system** (blocking-human; owner). Needed: confirm or amend from the tracer evidence. The research recommendation is Rust, about 60/40 over C17 + CMake, and is not decided. When: Phase 1 exit, before Phase 2 writes CPU code.
  - Handled by avoidance, not by gate: no third-party code is copied while the license is unselected (independent helpers with their own test vectors, per C13). The libfuturo spike runs in a scratch clone only, the owner's checkout is never edited and nothing is committed upstream.
**Plans**: 17/17 plans complete

Plans:
**Wave 1**
- [x] 01-01-PLAN.md — Prefix collision probe, owner prefix and deviations checkpoint (incl. D-34 amendments AMD-01/02), ADR, identifier registry, .gitignore (FND-07)
- [x] 01-02-PLAN.md — Gate G1 toolchain decision (checkpoint), pinned bootstrap script authored, not run (FND-08)
- [x] 01-03-PLAN.md — Canonical command scripts/check.sh, inventory, records, checker self-test, inventory lint (FND-01..03)

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 01-04-PLAN.md — Walking skeleton: generated diag-l0 content, C17 core, facade, moved prefix, sanitized consumer smoke, reproducible artifacts (FIX-02, COR-01)

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 01-05-PLAN.md — Strict recording parser, xkq-replay of the good recording, every refusal as an inventoried CTest case (RUN-02)

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 01-06-PLAN.md — SHA-256 oracle and vectors, three separate digests, hand-derived expectations (RUN-02, FIX-02)

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 01-07-PLAN.md — D-21 controls in an exact-set wrapper, seed determinism, allocator-poison differential (FND-03, RUN-02)

**Wave 6** *(blocked on Wave 5 completion)*
- [x] 01-08-PLAN.md — Refusal twin, unsupported profile, allocation-failure sweep, lifecycle and buffer contract tests (PRF-04, COR-01)

**Wave 7** *(blocked on Wave 6 completion)*
- [x] 01-09-PLAN.md — Core purity on plain objects (Mach-O, ELF, wasm32) with mutation controls; facade import ratchet (COR-01)

**Wave 8** *(blocked on Wave 7 completion)*
- [x] 01-10-PLAN.md — Fixture ledger, rights tripwire with two-tier ROM-header check, detector controls, advisory gitleaks (FIX-01, FIX-02, FIX-04)

**Wave 9** *(blocked on Wave 8 completion)*
- [x] 01-11-PLAN.md — Rungs, L0 claim, profile skeleton, claim-check, claim-lint, check-names, README (PRF-02..04, FND-07)

**Wave 10** *(blocked on Wave 9 completion)*
- [x] 01-12-PLAN.md — Identity record, staleness validator, record determinism, --require-clean, claim summary (FND-04, PRF-02)

**Wave 11** *(blocked on Wave 10 completion)*
- [x] 01-13-PLAN.md — LANGUAGE-DECISION.md with pre-registered rule (Rust baseline, C17 triggers), C17 measured column, C17 libfuturo baseline in scratch clone (FND-08)

**Wave 12** *(blocked on Wave 11 completion)*
- [x] 01-14-PLAN.md — Rust toolchain acquisition (if G1 accepted), Rust core and facade replaying through the unchanged consumer (FND-08, COR-01)

**Wave 13** *(blocked on Wave 12 completion)*
- [x] 01-15-PLAN.md — C17-vs-Rust digest equivalence across the consumer test set, Rust purity with mutation controls (FND-08, COR-01)

**Wave 14** *(blocked on Wave 13 completion)*
- [x] 01-16-PLAN.md — Gate 2a Rust routes in scratch clone, Rust measured column, mechanical threshold verdict (FND-08)

**Wave 15** *(blocked on Wave 14 completion)*
- [x] 01-17-PLAN.md — Gate G2 owner decision (checkpoint), record confirmed or blocked, losing skeleton deleted per branch (FND-08)

### Phase 2: 65C816 CPU and Bus Contract
**Goal**: As a core developer, I want to execute the complete 65C816 instruction set with per-bus-access cost accounting checked against pinned external vectors and a fixed bus contract for driven-bit masks, seeded power-on state, scheduler synchronization and second-master stalls, so that I can build PPU and DMA behavior on a tested deterministic foundation.
**Mode:** mvp
**Depends on**: Phase 1 (and gate G2 resolved)
**Requirements**: CPU-01, CPU-02, CPU-03, COR-04, COR-06, COR-07, FIX-03
**Success Criteria** (what must be TRUE):
  1. A pinned, ledgered SingleStepTests 65816 sample passes in the fast required check, with per-bus-access cost accounted, and the full set runs in a scheduled lane. Its negative control (a corrupted expectation and a deliberately broken opcode) fails.
  2. The CPU claim record cites rung L1 and states that the vectors assume a flat 16 MB address space and prove instruction semantics only, not SNES bus timing or open bus. It also states the limits of the vectors' independence (the generator is not stated).
  3. Bus reads return a value and a driven-bit mask. The contract names separate CPU, PPU1 and PPU2 latch owners, and a test covers an unmapped read.
  4. Power-on RAM and phase state come from a seed recorded in every run record. Two runs with the same seed match, a pattern-sweep lane exercises different seeds, and no host entropy or wall-clock input reaches the core.
  5. A scheduler ADR is recorded before Phase 3 timeline work. It covers per-access cost, the enumerated catch-up points and a test-only stepping mode of the same core (not a second core). A test shows a second bus master stalling the CPU through the bus seam, with no coprocessor implemented.
**Gates**:
  - **G2** must be resolved before CPU code starts (carried from Phase 1).
  - **G3 Fixture approval: SingleStepTests 65816** — RESOLVED 2026-11-10; owner approved the pinned fixture in `docs/decisions/G3-ssts65816.md` before it entered the repo and fast gate.
**Research flags**: scheduler sync-point list; SNES bus speed classes (leads only, re-derive from primary sources); second-bus-master stall model.
**Plans**: 16/16 plans complete

Plans:
**Wave 1**
- [x] 02-01-PLAN.md — Unity core `sys.c` with the bus contract (value + driven mask, four latch owners, region table, hold seam, trace, flat mode), `xkq-core-tests`, `core-tests` row, lane budget (COR-06, CPU-03)

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 02-15-PLAN.md — `core-mutants` row with the bus mutants, ADR 0002 (COR-06, CPU-03)

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 02-02-PLAN.md — Seeded power-on `poweron-v1`, golden file, independent reference, `power-on-golden` (COR-04)

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 02-14-PLAN.md — Run record, identity keys and validation, purity plants for entropy/clock/seed (COR-04)

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 02-03-PLAN.md — Opcode and cycle-recipe tables from the datasheet, generator, `cpu-optable`, `cpu-tables-repro` (CPU-01)

**Wave 6** *(blocked on Wave 5 completion)*
- [x] 02-04-PLAN.md — CPU step skeleton, strict vector parser and runner, 24 original mini vectors, implemented-opcode ratchet (CPU-01, CPU-02)

**Wave 7** *(blocked on Wave 6 completion)*
- [x] 02-06-PLAN.md — G3 intake (hard stop on the recorded owner reply), pinned vector sample, manifest, ledger binding, scheduled rows (FIX-03, CPU-01, CPU-02)

**Wave 8** *(blocked on Wave 7 completion)*
- [x] 02-12-PLAN.md — Reset sequence and mode/flag instructions (CPU-01, CPU-02)

**Wave 9** *(blocked on Wave 8 completion)*
- [x] 02-13-PLAN.md — `cpu-vectors-controls`, CPU mutants, recipe-shape oracle (CPU-01, CPU-02)

**Wave 10** *(blocked on Wave 9 completion)*
- [x] 02-07-PLAN.md — Address resolvers, loads, stores, transfers (CPU-01)

**Wave 11** *(blocked on Wave 10 completion)*
- [x] 02-05-PLAN.md — Scheduler ADR 0003, stall seam, sync policies, probe device, time guard (COR-07, CPU-03)

**Wave 12** *(blocked on Wave 11 completion)*
- [x] 02-08-PLAN.md — ALU, shifts, read-modify-write, decimal ADC/SBC (CPU-01)

**Wave 13** *(blocked on Wave 12 completion)*
- [x] 02-09-PLAN.md — Branches, jumps, calls, returns, push/pull, PEA/PEI/PER, XBA (CPU-01)

**Wave 14** *(blocked on Wave 13 completion)*
- [x] 02-10-PLAN.md — BRK/COP/RTI, MVN/MVP, hardware interrupt entry, ratchet complete at 256 (CPU-01)

**Wave 15** *(blocked on Wave 14 completion)*
- [x] 02-16-PLAN.md — First local full-set run on the complete CPU, bounded CPU-only fix loop (CPU-01, CPU-02)

**Wave 16** *(blocked on Wave 15 completion)*
- [x] 02-11-PLAN.md — claim-check sweep fix, component-only profile and L1 CPU claim, L0 claims, seed sweep, scheduled evidence, clean gate (CPU-01, CPU-02, COR-04, COR-07)

### Phase 3: S0 Vertical Slice
**Goal**: As a core developer, I want to run an original, source-built LoROM diagnostic on the integrated machine and check its guest-visible verdict headlessly, so that I can validate deterministic machine progress, raw video and silent audio sample counts together. The machine here means bus, WRAM, master-clock timeline, NMI/vblank/IRQ, basic DMA, minimal PPU, and port-1 joypad.
**Mode:** mvp
**Depends on**: Phase 2
**Security prerequisite before facade expansion:** Plan 03-01 implemented the transferred `T-02-02` core/debug import ratchet and planted debug-reference control, tracked in `.planning/todos/pending/2026-11-11-reject-facade-debug-hook-imports.md`. Independent verifier review remains pending there and is required before Phase 3 facade integration. The Phase 2 facade still exposes no debug hook.
**Requirements**: MAC-01, MAC-02, MAC-03, MAC-04, MAC-05, MAC-06, COR-02, COR-03, COR-05, PRF-01, PRF-05
**Success Criteria** (what must be TRUE):
  1. An original LoROM diagnostic built from in-repo source reports PASS through WRAM-visible state and a deterministic raw framebuffer, with no SRAM. A deliberately failing variant reports FAIL.
  2. Valid LoROM content with header detection loads. Generated copier-header, non-power-of-two and ambiguous-region fixtures are each refused visibly by refusal tests.
  3. Every emitted frame describes itself (dimensions, field/region, master clocks consumed) and no fixed frame-length constant exists. The frame boundary is chosen with a diagnostic and recorded as a decision (C3). A joypad diagnostic records which input the auto-poll latch and a manual read each captured, from a timestamped recording expanded by the profile's input rule (C4).
  4. Audio output has the correct per-frame sample counts at the SMP/DSP ratio recorded in the profile. The APU port shortcut is labelled in the output and in the claim, and it backs no audio claim.
  5. Two fresh runs produce identical machine progress, raw video and raw audio, and a test shows two instances in one process sharing no mutable state. The profile record names hardware revision stance, region/timing, cartridge mapping, peripherals, IPL source, power-on RAM pattern and phase, and SMP/DSP ratio. Profile-scoped claims appear only after the owner confirms the profile (G4); until then, claims are diagnostic-only.
**Gates**:
  - **G4 First-profile confirmation** (blocking-human; owner). Needed: confirm or amend the recommended NTSC / LoROM / no coprocessor / no SRAM / standard pad on port 1 / original IPL, with sub-choices SRAM in or out (C6; recommended out), one or two pads (C6), and fixed 256x224 non-interlaced output (C7). When: before any profile-scoped claim and before Phase 3 exit.
  - Optional, not required: gilyon `cputest` (MIT) as extra evidence needs per-fixture approval and a `font.bin` provenance check. MAC-06 does not depend on it.
**Hypotheses decided in this phase by diagnostic** (autonomous, recorded as decisions): frame boundary (C3: V wrap vs vblank start), SMP/DSP ratio value for the profile, power-on phase, and the per-frame input expansion rule (C4).
**Research flags**: auto-poll start vs CPU power-on phase; frame boundary; SMP/DSP ratio evidence; manual vs auto-read diagnostic.
**Plans**: 15/15 plans complete (sequential waves; concrete G4 checkpoint last)

Plans:
**Wave 1**
- [x] 03-01-PLAN.md — Reject real defined debug-hook imports before facade expansion

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 03-02-PLAN.md — Ground timing candidates and checked pending first profile

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 03-03-PLAN.md — Generate original LoROM PASS/FAIL and refusal fixtures from source

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 03-04-PLAN.md — Execute real guest through canonical LoROM CPU/bus and WRAM

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 03-05-PLAN.md — Installed facade guest report and transactional content ownership

**Wave 6** *(blocked on Wave 5 completion)*
- [x] 03-06-PLAN.md — Headless original diagnostic tracer with strict recording and semantic verdict

**Wave 7** *(blocked on Wave 6 completion)*
- [x] 03-07-PLAN.md — Guest-independent frame timeline, actual metadata and C3

**Wave 8** *(blocked on Wave 7 completion)*
- [x] 03-08-PLAN.md — Guest vblank/NMI/IRQ and explicit event ordering

**Wave 9** *(blocked on Wave 8 completion)*
- [x] 03-09-PLAN.md — Guest-programmed raw PPU PASS/FAIL glyphs

**Wave 10** *(blocked on Wave 9 completion)*
- [x] 03-10-PLAN.md — Basic DMA through shared bus, CPU holds and frame delivery

**Wave 11** *(blocked on Wave 10 completion)*
- [x] 03-11-PLAN.md — Timed port-1 manual/auto pad captures and C4

**Wave 12** *(blocked on Wave 11 completion)*
- [x] 03-12-PLAN.md — Independent rational silent audio counts and labels

**Wave 13** *(blocked on Wave 12 completion)*
- [x] 03-13-PLAN.md — Fresh repeat, interleaved isolation, refusal and allocation twins

**Wave 14** *(blocked on Wave 13 completion)*
- [x] 03-14-PLAN.md — Complete identity/inventory/diagnostic claim and measured clean required gate

**Wave 15** *(blocked on Wave 14 completion)*
- [x] 03-15-PLAN.md — Concrete tested first-profile packet and blocking-human G4 decision

### Phase 4: Headless Runner and Installed-Artifact Proof

**Owner-approved carry-over (2026-11-11):** Required-check aggregate wall-time
qualification moves here from Phase3. Preserve the failed319.13s/loaded240s
result and unchanged150/240targets, all checks/controls and four jobs. Plan and
disposition `.planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md`
before Phase4 close; keep harness wall time distinct from PRF-10 throughput.
No additional full-run window, dependency or resource increase is granted.
**Update (2026-12-01):** the required-lane qualification passed at 98.17s in loaded mode (42/42 rows, 42 controls, ceiling 240s ok) on candidate 5278d4bd54dc; the idle 150s figure was not measured; three throughput samples also passed. See 04-RUNTIME.md. The runtime todo is closed. Hosted CI is not evidenced.

**Goal**: **As a** developer, **I want to** install a relocatable package and drive the machine from a content file and input recording through a headless runner, **so that** I receive an exit code and separate progress, raw video and raw audio with semantic assertions, and prove the installed artifact rather than only the source tree.
**Mode:** mvp
**Depends on**: Phase 3
**Requirements**: RUN-01, RUN-03, RUN-04, RUN-05, PKG-01, PKG-02, PKG-03, COR-08, FND-05, FND-06, PRF-10
**Success Criteria** (what must be TRUE):
  1. The headless runner, given the S0 diagnostic and its recording, returns an exit code and separately captured machine progress, raw video bytes and raw audio samples. Replay checks assert a semantic guest result alongside digests, and digest-only checks are labelled repeatability observations. Negative controls show that the audio checks catch silent, missing, truncated and stuck audio.
  2. A relocatable package is built, moved, and consumed by a consumer built from the moved copy, which passes under sanitizers. The package holds library, header, runner and a SHA-256 manifest, uses neutral identifiers and makes no ABI-stability promise. API ownership, failure behaviour and lifecycle order are tested, including small and null output buffers and a failed load that preserves the active session. API/ABI version, behaviour revision, content identity and profile remain distinct identifiers, each added only when the consumer needs it.
  3. Native and a second build target (for example wasm32-wasip1) replay the same recording to identical digests. The result is reported as a determinism control, with no browser claim.
  4. Hosted CI runs the same canonical command for the required path, and every additional job names its distinct recurring failure class. A recorded reading of a CI run's measured critical path lists any low-risk wait or cost improvements without removing a distinct check.
  5. A performance lane measures emulated throughput on identified equal workloads (same content, recording, profile and output) outside the PR gate. No optimization lands without a measured bottleneck.
**Gates**:
  - **G5 Repository hosting and visibility for CI** — owner approved private `szTheory/xkq`, source/history upload and recurring trigger-cost exposure on 2026-11-12. The connected GitHub tools lack repository creation and full-history push; obtain a connector with those capabilities before remote setup. Actions were kept disabled until the runtime-window approval; superseded 2026-12-03, Actions are enabled by the owner (G5 sixth amendment). FND-05/FND-06 remain open until hosted evidence exists. Public visibility, project licensing and release authority remain closed.
  - Browser claim (blocking-human) stays closed: RUN-05 is a determinism control only.
  - **G1 second-target tool acquisition** — RESOLVED 2026-11-12 for the exact local wasi-sdk 27 archive/path/disk ceiling. No SDK redistribution or mutable version change is authorized. Plan 04-06 passed one bounded executable determinism control; it does not renew full-lane, throughput or hosted-run authority.
**Plans**: 10/10 plans complete

Plans:
**Wave 1**
- [x] 04-01-PLAN.md — Installed headless runner and transactional raw observations

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 04-02-PLAN.md — Package and run manifests bind actual installed bytes

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 04-03-PLAN.md — Moved sanitized independent consumer and lifecycle proof

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 04-04-PLAN.md — Original audio observer controls and actual scope decision
- [x] 04-05-PLAN.md — Exact WASI tool proposal and acquisition authority

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 04-06-PLAN.md — Same-workload native and executable WASI determinism proof
- [x] 04-07-PLAN.md — Complete local canonical CI workflow and G5 decision (private proposal approved; remote setup awaiting connector capability)

**Wave 6** *(blocked on Wave 5 completion)*
- [x] 04-08-PLAN.md — Separate bound throughput and harness qualification proposals

**Wave 7** *(blocked on Wave 6 completion)*
- [x] 04-09-PLAN.md — Approved measurements and explicit carried runtime disposition (one required window consumed, failed at 555.93s on 26/42 rows; throughput passed)

**Wave 8** *(blocked on Wave 7 completion)*
- [x] 04-10-PLAN.md — Actual approved hosted CI evidence and installed-artifact handoff (hosted run 46794378889 passed the lane 42/42 in 61 s with complete evidence after three earlier consumed failures; handoff re-sealed to the 5278d4bd54dc package)

### Phase 5: libfuturo Adapter Proof and Milestone Close
**Goal**: A scratch-clone adapter shows, without qualifying anything, whether libfuturo's current contract can carry the S0 profile, and records each concrete gap. The phase also settles whether the playable scenario needs the APU handshake and closes the candidate first planning milestone cleanly.
**Mode:** mvp
**Depends on**: Phase 4
**Requirements**: LFU-01, LFU-02, LFU-03, LFU-04, PPU-03, REL-01, REL-02, REL-03
**Success Criteria** (what must be TRUE):
  1. In a scratch clone, the S0 diagnostic runs through libfuturo for one profile and one content and gives results byte-identical to the headless runner, labelled non-qualifying. The owner's checkout is untouched and nothing is committed upstream.
  2. Adapter refusal and negative controls pass, including a failed load that preserves the receiver and allocation-failure behaviour.
  3. A gap list classes each mismatch as "profile rule" or "contract change" and gives its trigger. The mismatches covered are input timing, stereo audio unit, fixed geometry, content/resource slots, observation, and build/fetch path. No speculative contract extension is proposed. Any sibling-repo commit or qualified route is put to the owner as a decision and is not made.
  4. Whether the candidate scenario (Castle Platformer) performs the SPC700 handshake is established by reading its source (not vendoring it). The answer is recorded with its consequence for the Phase 6/7 order and the timing of the IPL stance.
  5. A milestone-close record shows `main` green on the canonical command, open PRs triaged, the rolling roadmap and lessons updated, and the planning milestone label kept separate from any software version. Release either targets the exact tested artifact or names each blocking gate with its owner and next action. The expected blocking gates are license, visibility and trademark clearance.
**Gates**:
  - **G6 Sibling-repo authority** (blocking-human; owner). Needed: authority for any committed change to libfuturo or another sibling repo. When: before any such commit. The scratch proof does not need it.
  - **G7 Public vs private repository** (blocking-human; owner). Needed: a decision for the libfuturo qualified route, which needs a public pinned origin. When: before any qualified route. The non-qualifying proof does not need it.
  - **Release gates: G10 License, G7 visibility, G11 name/trademark clearance** (blocking-human; owner). When: before any public repo, binary, package name or release. The milestone can close without a release; REL-03 then names the gates.
**Milestone boundary (hypothesis)**: Phases 1-5 form the candidate first planning milestone. It ends with a working harness, CPU vectors, S0 diagnostics, an installed artifact and a libfuturo gap list, and it makes no playable or compatibility claim. The owner reviews this at the milestone discussion.
**Research flags**: libfuturo fit rows (input timing, audio, geometry, build/fetch) from spike results; allocator hooks against the chosen language's allocator.
**Plans**: 3/3 plans complete (05-01 adapter proof, 05-02 PPU-03, 05-03 milestone close)

### Phase 6: First Playable Scenario
**Goal**: A source-built, rights-cleared homebrew scenario replays from an input recording with semantic game-state assertions. PPU, HDMA and interrupt behaviour is sufficient for that scenario, and the result is claimed as a scenario, not as compatibility.
**Mode:** mvp
**Depends on**: Phase 5 (order relative to Phase 7 is a hypothesis; see below)
**Requirements**: PPU-01, PPU-02, FIX-05
**Success Criteria** (what must be TRUE):
  1. The scenario replays from an input recording with semantic game-state assertions and frame digests, and its claim is labelled a scenario (rung L4) with a "not tested" list. The candidate was changed by owner batch 2 (2026-12-02, owner-direct "follow ur recs") from a Castle Platformer rebuild to an original-asset scenario ("Frog Hop"), honestly not labelled as Castle Platformer.
  2. BG modes 0 and 1, OBJ, scrolling, CGRAM/VRAM access, HDMA and NMI/IRQ behave as the scenario requires. Mid-scanline register writes are timestamped and covered by original diagnostics with negative controls.
  3. Every observational hardware-register test cited as evidence carries an authored expected-result note, and the claim check rejects an L3 citation without one.
**Gates**:
  - **G8 Scenario fixture approval** (blocking-human; owner). Needed: per-fixture approval with ledger entry, pinned commit and asset audit (the OpenGameArt licence pages returned 403 to researchers; credits assets are to be excluded). When: before scenario sources or assets enter the repo or CI. Each observational test ROM (for example undisbeliever, zlib; the `bass` assembler licence is unknown) needs the same per-fixture approval.
  - If Phase 5 finds that the scenario needs the APU handshake, **G9 IPL stance** moves to before Phase 6. Phases 6 and 7 may then be reordered or run in parallel.
**Ordering hypothesis**: Phase 6 before Phase 7 is the default because the IPL stance is open. Parallel or swapped order is an option, decided at the next milestone discussion with the Phase 5 answer.
**Research flags**: PPU mid-scanline latches; HDMA revision behaviour; scenario build toolchain.
**Plans**: outline in `.planning/phases/06-first-playable-scenario/06-CONTEXT.md` (06-01 FIX-05, 06-02..06-04 PPU, 06-05 scenario build, 06-06 replay all executed locally 2026-12-02; verification in `06-VERIFICATION.md`; owner-local and required lane windows PASSED 2026-12-02 under the standing local approval)

### Phase 7: Audio Subsystem
**Goal**: The SPC700 and S-DSP produce native 32 kHz stereo output verified at sample level. The APU port shortcut is removed, and every audio claim states the IPL stance it rests on.
**Mode:** mvp
**Depends on**: Phase 5 (default order after Phase 6; see Phase 6 ordering hypothesis)
**Requirements**: APU-01, APU-02, APU-03, APU-04
**Success Criteria** (what must be TRUE):
  1. The SPC700 passes pinned independent vectors with a failing negative control. The claim states the vectors' independence (JSMoo-based) and their limits.
  2. Original or approved SPC/DSP programs assert voices, BRR, envelopes, echo/FIR, noise and pitch modulation as modelled DSP formulas, lane-verified with hand-derived oracles. The Phase 3 port shortcut is gone. Hardware-accurate quirks (gaussian table, 32-slot timing, key-on/counter-phase quirks) are a later phase and need a G3-class fixture decision first. (Amended by the owner 2026-12-02; original: "...pitch modulation and DSP quirks at sample level", see `docs/decisions/phase7-owner-batch-2026-12-02.md`.)
  3. The SPC700 boot ROM is provided per the owner's stance, and every audio claim carries the matching IPL-fidelity or non-claim line. No Nintendo IPL image is committed or used in public CI.
  4. The core emits raw native-rate stereo samples, and a check fails if resampling or drift correction is added inside the core.
**Gates**:
  - **G9 SPC700 IPL stance** (blocking-human; owner). Needed: choose (a) a clean-room routine with an "IPL fidelity" line, (b) an owner-supplied image loaded at runtime and never committed, or (c) upload-only HLE labelled as a non-claim. When: before Phase 7 starts, or before Phase 6 if Phase 5 requires it.
  - **G3-class fixture approvals** (blocking-human; owner). Needed: per-fixture approval for SingleStepTests spc700, `spctest` or other SPC programs, after assembler licence checks (spcasm, bass, asar). When: before each fixture enters the repo or CI.
**Research flags**: IPL behaviour beyond the upload protocol; S-SMP CONTROL reset value (C15b); DSP register delay list; assembler licences.
**Plans**: outline in `.planning/phases/07-audio-subsystem/07-CONTEXT.md` (07-01..07-07 executed locally 2026-12-02; verification in `07-VERIFICATION.md`; the owner amended SC2/APU-01 to the modelled scope and approved the S0 profile APU-label revision (`docs/decisions/phase7-owner-batch-2026-12-02.md`); APU mutants registered (W1); required lane PASS 48/48 and owner-local 2/2 on 7495725; hardware-accurate DSP quirks are a later phase needing a G3-class fixture decision)

### Phase 8: Hardening Slice
**Goal**: The Phase 6-7 audit gaps 3 and 6 are closed or stopped at an owner gate: the full 256,000-test spc700 set runs against the core in a scheduled row with a control, its passing log is retained, the lane budget table covers Phases 6-7, and the original scenario replay is compared native vs WASM.
**Mode:** mvp
**Depends on**: Phase 7
**Requirements**: HRD-01
**Success Criteria** (what must be TRUE):
  1. A scheduled row runs all 256,000 pinned spc700 tests against `c/apu/spc700.c` (ratchet, count equality, no waivers) and its control (a mutant the 2,048 sample misses) fails with a named reason.
  2. A passing scheduled-lane log is kept at a stable ignored path with a short recorded summary in docs (commit, wall time, load).
  3. `checks/lane-budget.tsv` has Phase 6-7 rows with measured times, within the 150 s idle / 240 s loaded targets.
  4. Native-vs-WASM scenario replay is either executed and compared, or stopped with the exact frozen candidate recorded for a one-line owner yes (runtime window).
**Gates**: WASM toolchain runtime window (blocking-human only if it exceeds the standing local approval). No G6, G7, G10, G11.
**Plans**: 4/4 items complete; no PLAN files, verification in `.planning/phases/08-hardening-slice/08-VERIFICATION.md` (spc700-vectors-full row, retained scheduled log, lane-budget rows 06-06/07-07/08-01, WASM window consumed on 3c063a6)

### Phase 9: PPU Coverage Expansion
**Goal**: A second original scenario, built from in-repo generators and the pinned cc65, exercises windows, colour math, mode 7 and line-boundary HDMA effects on the modelled PPU (sub-scanline timing not tested), with hand-derived expectations, negative controls, mutants and honest not-tested lines.
**Mode:** mvp
**Depends on**: Phase 6, Phase 8
**Requirements**: PPU-04
**Success Criteria** (what must be TRUE):
  1. Original assets only (no third-party assets, no commercial ROMs); every fixture has a ledger row and rights checks pass.
  2. Windows, colour math, mode 7 and line-boundary HDMA effects (sub-scanline timing not tested) have hand-derived expected results asserted semantically, each with a negative control.
  3. New PPU code has registered mutants, each killed by a case.
  4. Claims state profile, rung and not-tested lines; no hardware, accuracy or compatibility claim.
**Gates**: any new fixture, ROM or toolchain authority decision (G3/G8-class) stops the phase at that item with a recommendation.
**Plans:** 8 plans in `.planning/phases/09-ppu-coverage-expansion/`

Plans:
- [x] 09-01-PLAN.md — windows: state, compose refactor, 8 cases, 8 mutants, claim (wave 1)
- [x] 09-02-PLAN.md — colour math: fixed and subscreen operand, 16 cases, 10 mutants (wave 2, after 09-01)
- [x] 09-03-PLAN.md — mode 7 with its own latch: 14 cases, 8 mutants, final DEV2-M5 count (wave 3, after 09-02)
- [x] 09-04-PLAN.md — Prism Pad specification, asset generators and ledger rows (wave 1, parallel with 09-01)
- [x] 09-05-PLAN.md — Prism Pad model, state expectations and hand-derived pixel files (wave 2, after 09-04)
- [x] 09-06-PLAN.md — Prism Pad game source, pinned build and replays of four recordings (wave 4, after 09-03 and 09-05)
- [x] 09-07-PLAN.md — prism-expected, prism-build, prism-replay rows with controls, shared consumer build, owner-local claim (wave 5)
- [x] 09-08-PLAN.md — final required, owner-local and scheduled-row runs and verification inputs (wave 6)

### Phase 10: Evidence Hardening
**Goal**: The evidence already collected for Phases 1-9 becomes harder to fool: parsers are fuzzed in a scheduled lane, claims are listed by a generated report, Phase 8-9 core code has registered mutants, and a fresh-context verifier re-checks Phases 8 and 9.
**Mode:** mvp
**Depends on**: Phase 9
**Requirements**: HRD-02, HRD-03, HRD-04, HRD-05
**Success Criteria** (what must be TRUE):
  1. A scheduled fuzz row exercises the ROM header, replay and snapshot parsers (snapshot: met by the scheduled row `fuzz-snapshot-parser`, plan 11-05; native, seeded, S0 only, not coverage guided) with a control that detects a planted defect; no new third-party dependency or toolchain pin.
  2. A generated claims report reproduces from claim files and fails when it drifts.
  3. Mutants cover Phase 8-9 core code, including `sys-m7-floor-trunc`, each killed by exactly its declared cases; a DEV2-M6 ruling on the mutant cap is recorded.
  4. A fresh-context independent verifier has covered Phases 8 and 9 (INDEPENDENT-VERIFICATION file) and the decision index records that L4 means replay reproducibility only.
**Gates**: any new toolchain pin or third-party fixture stops the phase at that item.
**Plans:** 5/5 plans complete
- [x] 10-01-PLAN.md
- [x] 10-02-PLAN.md
- [x] 10-03-PLAN.md
- [x] 10-04-PLAN.md
- [x] 10-05-PLAN.md

### Phase 11: Save States and Trace Tooling
**Goal**: A deterministic, versioned snapshot and a trace/diff tool exist for the modelled machine, native and WASI.
**Mode:** mvp
**Depends on**: Phase 10
**Requirements**: STA-01, DBG-01
**Success Criteria** (what must be TRUE):
  1. A versioned snapshot format round-trips: snapshot + replay of the remainder equals straight-through replay, natively and under WASI (any WASM run needs its own owner window with the exact hash). Status: native done; WASI done for ONE recording in one window consumed on 37678e6 (owner yes 2026-12-03, PASS, 19.79 s; determinism control, not portability; the window is consumed).
  2. Trace and diff tooling reports the first divergence between two runs with a negative control.
  3. Claims state profile, rung and not_tested lines; no hardware claim.
**Plans:** 9/9 plans complete in `.planning/phases/11-save-states-and-trace-tooling/` (serial: shared bookkeeping files, one wave each)

Plans:
- [x] 11-01-PLAN.md — snapshot core tracer: registry rows first, snap.inc, staged restore, facade xkq_snapshot/xkq_restore, size and layout pins, capture-point cases (wave 1)
- [x] 11-02-PLAN.md — restore hardening: per-field range table, refusal ids, preflight differential, facade contract cases (wave 2)
- [x] 11-03-PLAN.md — runner --snapshot-at/--resume, sidecar, accumulator table, snapshot-roundtrip row at three capture points with controls (wave 3)
- [x] 11-04-PLAN.md — DEV2-M7 ruling first, twelve snapshot mutants with hand-derived sets (wave 4)
- [x] 11-05-PLAN.md — snapshot fuzz target, planted-defect control, promote fuzz-snapshot-parser to scheduled (wave 5)
- [x] 11-06-PLAN.md — trace producer: core trace-read entry, facade wrapper, xkq-trace-v0, trace-determinism row, two core mutants (wave 6)
- [x] 11-07-PLAN.md — xkq-trace-diff (non-installed), --bytes mapping, trace-diff row with tool-mutant sweep (wave 7)
- [x] 11-08-PLAN.md — claims state-snapshot-001 and debug-trace-001, WASI selftest mode (prepared, not run), window-ask printer, final lane, verifier brief (wave 8)
- [x] 11-09-PLAN.md — verifier triage and fixes (W1 resume cursor derived, W2-W7, W9), honest closure; the STOP item for the WASM window ask is for the orchestrator (WASI item: native done, WASI pending owner window) (wave 9, autonomous: false)

### Phase 12: Cartridge and Region Breadth
**Goal**: HiROM and battery SRAM work on original in-repo fixtures; PAL only if its timing constants have a primary source.
**Mode:** mvp
**Depends on**: Phase 11
**Requirements**: CRT-01, CRT-02 (both narrowed and promoted from v2, owner-approved 2026-12-02); REG-01 stopped at the source gate and stays v2
**Success Criteria** (what must be TRUE):
  1. HiROM (map modes `$21`/`$31`, ExHiROM refused and pinned by a test; core and facade profile `s0-ntsc-hirom`, no runner, package, snapshot or WASI support) mapping proven by an original generated fixture with hand-derived expectations, controls and mutants (the mutant tables are separate and scheduled, DEV2-M8).
  2. LoROM battery SRAM (core and facade profile `s0-ntsc-lorom-sram`; snapshots of SRAM carts refused) has an `xkq-sram-v1` save file, a power-cycle test with an original generated guest and wrong-size tests.
  3. PAL is implemented only with a cited primary source for timing constants; otherwise the reason is recorded and PAL stops. Status: SATISFIED by recording the reason (the Nintendo manual gives only the `$213F` PAL flag; 312 lines, 1364 clocks and 21.28137 MHz are community-sourced), `docs/decisions/phase12-pal-source-gate-2026-12-02.md` (reason verbatim from `.planning/phases/12-cartridge-and-region-breadth/12-CONTEXT.md` decision 9; first read by one reviewer, re-read against the same PDF hash in plan 12-08); REG-01 stays v2.
**Gates**: any third-party fixture or new toolchain pin stops the phase at that item.
**Plans:** 8/8 plans complete in `.planning/phases/12-cartridge-and-region-breadth/` (serial: shared bookkeeping files, one wave each; discuss complete: `12-CONTEXT.md`, adversarial corrections in `12-ADVERSARIAL.md`; required-lane budget at most +6 s median of three idle runs against the unchanged 150 s / 240 s ceilings, per-plan caps 0.5, 1.0, 0.5, 1.0, 2.0, 0, 0, 0 s)

Plans:
- [x] 12-01-PLAN.md — DEV2-M8 ruling first, registry rows, core-mutants.sh --table/--expect/--id/--exclude-prefix with controls, fuzz-parsers.sh --preflight, three-source cartridge-map record, three idle lane baselines B12m (wave 1)
- [x] 12-02-PLAN.md — HiROM core: frozen LoROM validate pin first, cart block and mapping tag, HiROM translation and validator, `s0-ntsc-hirom` in the facade, peek tables with stamped tags, snapshot gate, fuzz allowlist row (wave 2)
- [x] 12-03-PLAN.md — standalone `gen-cart` generator, original HiROM guest pass/fail twins, alias audit, ledger rows, `ensure_cart_fixtures`, core and facade guest cases (wave 3)
- [x] 12-04-PLAN.md — battery SRAM core: `s0-ntsc-lorom-sram`, window helper before the ROM helper, validator pairing, `xkq_sram_export`/`xkq_sram_import`, `xkq-sram-v1` format with staged import and gate, snapshot refusal, fuzz allowlist rows (wave 4)
- [x] 12-05-PLAN.md — original SRAM guest, power cycle through an exported and re-imported file, controls, eight s0-replay contract cases and the facade status table (wave 5)
- [x] 12-06-PLAN.md — two separate mutant tables (HiROM 8, SRAM 8) with hand-derived declared sets, standalone sweeps, two scheduled rows (wave 6)
- [x] 12-07-PLAN.md — claims `cart-hirom-001` and `cart-sram-001` (diagnostic-only L0), three idle final lane windows and cumulative accounting, standalone sweep and fuzz runs, exclusion clone and verifier brief (wave 7)
- [x] 12-08-PLAN.md — verifier triage and fixes, honest CRT-01/CRT-02 close, PAL stop record (REG-01 stays stopped), handoff with the two non-blocking owner items (wave 8)

## Future milestone (not started)

Nothing below is started, scheduled or approved. Each item is blocked on an owner or external decision, or is deliberately deferred; none is both "Pending" and in scope of m1-m3. Moving an item here resolves no gate (`docs/decisions/milestone-3-close-owner-batch-2026-12-03.md`). Owner batch D1-D7 was approved 2026-12-03 (`docs/decisions/owner-packet-batch-2026-12-03.md`): G10 Apache-2.0 (local, provisional), G11 internal-only, G7 private with checklist, G6 scratch-only; none of these authorises a public release. Remaining unblocking is the G11 owner searches, the G7 checklist plus a separate owner yes, then a G6 re-ask (dependency order G10, G11, G7, G6).

| Item | Status | Blocked by | Who decides | Next action |
|------|--------|------------|-------------|-------------|
| LFU-04 committed libfuturo/sibling change, qualified route | Deferred (was Pending) | G6 decided scratch-only (2026-12-03); G7 stays private pending checklist; libfuturo-side consent | Owner | Re-ask G6 after the G11 owner searches and the G7 checklist close |
| Release (REL targeting an exact tested artifact) | Not targeted | G10 decided (Apache-2.0, chosen by the owner; counsel review not obtained); G11 clearance not done; G7 private with checklist | Owner | Owner runs register searches (G11), G7 checklist, separate owner yes to flip visibility; counsel before any public or commercial release |
| REG-01 PAL profile | v2, stopped (owner D6, 2026-12-03: stays stopped) | Primary-source gate: only community sources for 312 lines, 1364 clocks, 21.28137 MHz (`docs/decisions/phase12-pal-source-gate-2026-12-02.md`) | Owner | Revisit only if a PAL consumer or hardware access appears, or a primary source is supplied |
| Hardware-accurate DSP/SPC700 (gaussian, 32-slot timing, key-on quirks) | v2; owner D5 decided 2026-12-03: local-fetch-only blargg SPC test ROMs behind a pinned ledger row, never vendored/CI/public; engineering NOT started | Preflight findings in `docs/decisions/D5-blargg-preflight-2026-12-03.md` (ROM licences unverified; pin needs a primary-source hash) | Owner (decided scope); agent for engineering | Next action (D5 engineering): only if the preflight allows, a quick task that pins the ROMs by primary-source hash in a ledger row, fetches into an ignored directory, boots them against the clean-room IPL and writes a claim with the IPL-fidelity line; report before any claim. spctest and hardware capture stay deferred |
| TIM-01 cycle-level DMA/HDMA, refresh, IRQ/NMI edges | v2 | Console-revision stance; no fixture | Owner picks direction | Re-ask after the D7 file-output tool |
| D7 PPM/WAV file-output tool (dependency-free, about 150 lines of C: `video.raw` to PPM, `audio.s16le` to WAV) | Approved 2026-12-03 (D7), NOT started | Nothing; one background quick task, no GUI | Autonomous (owner approved the direction) | Next action: quick task with format preflight from `streams.tsv`, copy-paste helpers with provenance, test vectors, a wrong-header negative control, one run on an existing recording; claim ceiling is rendered L0 diagnostic output; then re-ask the owner about a host |
| HST-01 native interactive host | v2; owner D7: no native host yet | No host promised | Owner | Re-ask after the D7 file-output tool; prefer a minimal dependency-free host over SDL3 if wanted |
| HST-02 browser target | v2, blocked-human | Browser claim gate; no browser target promised | Owner | Promise a target first; the one WASI window is consumed and is not a claim |
| COP-01 coprocessors | v2, blocked-human | Firmware rights | Owner | None until a chip and rights path are proposed |
| PER-01 extra peripherals | v2 | Not requested | Owner | None |
| PHY-01 physical hardware observation | v2, blocked-human | Physical check by the owner | Owner | None |
| Facade names `xkq_snapshot`, `xkq_restore`, `xkq_trace_read` | Experimental, review pending | Owner review of names; header says no cross-version promise (no ABI promise); no "pending review" marker existed before this record | Owner | Review the names when the first real consumer needs them |
| Idle required-lane reading 155.03 s vs the 150 s target | Reported, not a gate | One reading (load 4.7, Spotlight active, 37678e6); cause not isolated; 150/240 s are reported targets | Autonomous | Re-measure idle once after the next lane-affecting change; see `.planning/m3-MILESTONE-AUDIT.md` |
| CI efficiency cleanup (flagged 2026-12-03, owner: "flag that we can hit it during future milestones"; nothing changed now) | Flagged, NOT started | Any workflow change needs a G5 authority round (`workflow_sha256` binding); macOS runner cost for public repos unverified | Autonomous plan, owner approves each workflow change | (1) No `paths`/`paths-ignore` filter: a docs-only push starts a full ~10 macOS-minute run (seen: run 47195118809 on a docs commit, cancelled). (2) No `concurrency` group with cancel-in-progress: pushes in quick succession stack runs. (3) Critical path is `core-mutants` (321 s hosted of a ~9.6 min run; local ~60-90 s): shard its table across parallel jobs or speed the check, weighing extra macOS job cost. (4) The row timeouts (sum 5580 s) bear no relation to lane time; a hosted-vs-local factor (~3.5x) could be one stated constant instead of per-row hand edits. (5) `checks/ci-workflow.sh --authority-check` fails by design (consumed one-run window) and the runbook text still describes the old window: retire or rewrite once the owner wants a new hosted policy. (6) LLVM bottle install ~35 s per run (cache candidate, small). (7) Optional: a ruleset on `main` requiring "Canonical required lane". |
| Further WASM/throughput/hosted windows | None approved | Each needs a new owner ask and frozen candidate | Owner | Per-window ask |

## Deferred Scope (not sequenced)

Acknowledged and deferred to the v2 requirements list. Each item needs its own profile and evidence rung and is not part of this roadmap. They are listed so the rolling roadmap can pull them in at a milestone discussion: cycle-level DMA/HDMA, DRAM refresh and IRQ/NMI edges with a console-revision stance (TIM-01); ExHiROM, HiROM SRAM and runner support for the new cartridge profiles (the narrowed CRT-01 HiROM and CRT-02 LoROM SRAM are Phase 12); PAL profile (REG-01, stopped at the Phase 12 source gate, reason recorded); extra peripherals (PER-01); coprocessors one chip at a time, gated on firmware rights (COP-01); native interactive host (HST-01); browser target, only if promised (HST-02); rewind, a save-state UI and L0 snapshots (the narrowed STA-01 snapshot is Phase 11); an interactive debugger and breakpoints (the narrowed DBG-01 first-divergence trace and diff is Phase 11); physical hardware observation (PHY-01). The research's Phase 8 (timing fidelity and profile breadth) belongs here. Its performance-lane element is in v1 as PRF-10 (Phase 4).

## Gate Register

None of these is resolved by this roadmap. "When" is the latest point the gate is needed. Earlier resolution is always fine.

| Gate | Decision (blocking-human) | Owner | When needed | Phases | If unresolved |
|------|---------------------------|-------|-------------|--------|---------------|
| G1 | Accept installing a pinned toolchain not present locally (e.g. rustup) | Owner | Before the tracer installs anything | 1 (and 4 for second-target runtime) | Tracer uses local tools only; language record names untraced candidates |
| G2 | Implementation language and build system | Owner | Phase 1 exit, before CPU code | 1 -> 2 | Phase 2 does not start |
| G3 | Per-fixture approval (SingleStepTests 65816; later spc700, cputest, spctest). 65816 approved 2026-11-10. spc700 pinned vectors approved in principle 2026-12-02 (`docs/decisions/phase6-7-owner-batch-2026-12-02.md`); the exact pin, licence hash and sample need a per-fixture record and ledger row before vendoring. `spctest` deferred | Owner | Before each fixture enters repo or CI | 2, 3 (optional), 7 | Requirement stays open; no claim from that fixture |
| G4 | Confirmed 2026-11-11 for the exact bounded S0 NTSC/LoROM software-model candidate; see `docs/decisions/G4-first-profile.md` | Owner | Before any profile-scoped claim; Phase 3 exit | 3 onward | Claims remain diagnostic-only absent further validation |
| G5 | (Satisfied for FND-05/06 by hosted run 46794378889, 2026-12-02. **Update 2026-12-03 (sixth amendment, owner-direct): Actions are ENABLED on the public repository; the one-run window constraint is superseded; CI runs on push to main, pull requests and manual dispatch; `docs/decisions/github-settings-and-actions-2026-12-03.md`.**) Private `szTheory/xkq` (renamed `szTheory/superfriendo` by the owner 2026-12-03, same scope) scope and recurring trigger spend approved 2026-11-12; create/upload require a GitHub connector with repo creation and full-history push; hosted runs 46765782584 (LLVM install step) and 46772683523 (LLVM installed-size check) were consumed and failed before the lane ran; run 46786464626 passed the lane but its evidence collection failed (evidence incomplete); a further run needs a new owner approval and candidate | Owner | Before remote setup and hosted execution | 4 | FND-05/FND-06 stay open until complete hosted evidence exists; Actions are enabled (2026-12-03) |
| G6 | Committed change to libfuturo or other sibling repo. **Decided 2026-12-03 (`docs/decisions/owner-packet-batch-2026-12-03.md`, D4): scratch only, no libfuturo or sibling commit; the owner is asked again after G10, G11 and G7 close.** No write authorised | Owner (decided: scratch-only) | Before any such commit | 5 | Scratch proof only |
| G7 | Public vs private repository / release visibility. **Decided 2026-12-03 (D3): stay private until the checklist plus a separate owner yes; superseded in fact the same day when the owner made the repository PUBLIC themselves (owner act; accepted history exception: macOS username and one profane remark remain in old commits, not rewritten; `docs/decisions/public-state-2026-12-03.md`).** No release, tag or binary distribution is authorised; Actions are enabled since 2026-12-03 (G5 sixth amendment) | Owner (decided: public) | Before a qualified libfuturo route or any release | 5 | Proof stays non-qualifying; no release |
| G8 | Approved in principle 2026-12-02 (`docs/decisions/phase6-7-owner-batch-2026-12-02.md`, refined by `docs/decisions/phase6-7-owner-batch-2-2026-12-02.md`: original assets, scenario not labelled Castle Platformer): Castle Platformer NTSC rebuild at castle_platformer `79e2eb4e7470` (library `aeefd05495cb`), unclear-provenance OpenGameArt assets excluded and replaced by original assets; undisbeliever test ROMs deferred. Still required before any byte enters the repo: ledger row with exact pin and hashes, asset audit, rights checks | Owner (approved) | Before scenario sources/assets enter repo or CI | 6 | PPU-02 stays open until the ledger entry, audit and rights checks exist |
| G9 | SPC700 IPL stance. Decided 2026-12-02: option (a), clean-room IPL routine with an explicit "IPL fidelity" line in every audio claim (`docs/decisions/phase6-7-owner-batch-2026-12-02.md`) | Owner (decided) | Before Phase 7 (or Phase 6 if Phase 5 requires) | 6 or 7 | Resolved; the IPL-fidelity line is mandatory in every audio claim |
| G10 | License. **Decided 2026-12-03 (D1): Apache-2.0, chosen on its merits (not inherited from libfuturo); MIT is the fallback. Chosen by the owner 2026-12-03 (Apache-2.0), confirmed again owner-direct ("pick apache for license") the same day; counsel review not obtained** (`docs/decisions/owner-packet-batch-2026-12-03.md`, `docs/decisions/G10-licence.md`, `docs/decisions/github-settings-and-actions-2026-12-03.md`). No public release is authorised | Owner (decided; counsel not consulted) | Before any public repo, any release (third-party code copying is still governed by the rights policy) | 1 (avoided), 5 | No public release |
| G11 | Name and trademark clearance. **Amended 2026-12-03: the owner renamed the private GitHub repository to `szTheory/superfriendo` (owner-direct), overriding D2 internal-only for the repository name only; clearance is still NOT done (docs/decisions/public-readiness-batch-2026-12-03.md).** **Internal-only decided 2026-12-03 (D2): keep `xkq` identifiers and "Superfriendo" internal-only; clearance is still owner-owned and NOT done** (the owner runs USPTO/EUIPO/WIPO searches before any public step; first public text carries a not-affiliated-with-Nintendo notice). Provisional until the owner or counsel checks it | Owner (internal-only decided; clearance open) | Before any public repo, binary, domain or package name | 4 (neutral identifiers), 5 | Neutral identifiers only; no public name |
| -- | Browser/WASM claim | Owner | Before any browser claim | 4 | Determinism control only, no claim |
| -- | Firmware rights, physical hardware observation | Owner | Only if a later phase needs them | v2 | Out of this roadmap |

## Coverage

68/68 requirements mapped (58 v1 plus HRD-01, PPU-04, HRD-02..05, STA-01, DBG-01, CRT-01 and CRT-02, added under `docs/decisions/post-phase7-owner-batch-2026-12-02.md`, `docs/decisions/phase8-9-owner-batch-2026-12-02.md` and `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md`), each to exactly one phase. LFU-04 is mapped to Phase 5 but is NOT in scope of m1-m3: it is deferred to the future milestone (owner gates G6, G7). Status counts: 67 Complete (some narrowed), 1 Deferred (LFU-04). REG-01, TIM-01, PER-01, COP-01, HST-01, HST-02, PHY-01 are v2 and not in the 68.

| Phase | Requirements | Count |
|-------|--------------|-------|
| 1 | FND-01, FND-02, FND-03, FND-04, FND-07, FND-08, FIX-01, FIX-02, FIX-04, PRF-02, PRF-03, PRF-04, COR-01, RUN-02 | 14 |
| 2 | CPU-01, CPU-02, CPU-03, COR-04, COR-06, COR-07, FIX-03 | 7 |
| 3 | MAC-01, MAC-02, MAC-03, MAC-04, MAC-05, MAC-06, COR-02, COR-03, COR-05, PRF-01, PRF-05 | 11 |
| 4 | RUN-01, RUN-03, RUN-04, RUN-05, PKG-01, PKG-02, PKG-03, COR-08, FND-05, FND-06, PRF-10 | 11 |
| 5 | LFU-01, LFU-02, LFU-03, LFU-04, PPU-03, REL-01, REL-02, REL-03 | 8 |
| 6 | PPU-01, PPU-02, FIX-05 | 3 |
| 7 | APU-01, APU-02, APU-03, APU-04 | 4 |
| 8 | HRD-01 | 1 |
| 9 | PPU-04 | 1 |
| 10 | HRD-02, HRD-03, HRD-04, HRD-05 | 4 |
| 11 | STA-01 (complete; WASI for one recording), DBG-01 | 2 |
| 12 | CRT-01, CRT-02 (complete for the native part, narrowed; REG-01 stays v2) | 2 |

## Progress

**Execution Order:**
Phases execute in numeric order: 1 -> 2 -> ... -> 12 (Phase 6/7 order was a hypothesis; see Phase 6). No Phase 13 is planned.

| Phase | Plans Complete | Status | Completed |
|-------|----------------|--------|-----------|
| 1. Executable Foundations and Language Tracer | 17/17 | Complete    | 2026-11-09 |
| 2. 65C816 CPU and Bus Contract | 16/16 | Complete    | 2026-11-10 |
| 3. S0 Vertical Slice | 15/15 | Complete    | 2026-11-11 |
| 4. Headless Runner and Installed-Artifact Proof | 10/10 | Complete | 2026-12-02 |
| 5. libfuturo Adapter Proof and Milestone Close | 3/3 | Complete (LFU-04 gated, G6/G7) | 2026-12-02 |
| 6. First Playable Scenario | 6/6 | Complete (local lanes, model-level) | 2026-12-02 |
| 7. Audio Subsystem | 7/7 | Complete (local lanes, model-level, amended contract) | 2026-12-02 |
| 8. Hardening Slice | 4/4 | Complete (local, model-level; WASM window consumed on 3c063a6, determinism control only; 08-VERIFICATION.md) | 2026-12-02 |
| 9. PPU Coverage Expansion | 8/8 | Complete (model-level, PPU-04; two non-blocking warnings, see 09-VERIFICATION.md) | 2026-12-02 |
| 10. Evidence Hardening | 5/5 | Complete (local, model-level; 10-VERIFICATION.md passed with declared warnings) | 2026-12-02 |
| 11. Save States and Trace Tooling | 9/9 | Complete (local, model-level; WASI half done for one recording in one consumed window on 37678e6, determinism control; 11-VERIFICATION.md passed) | 2026-12-03 |
| 12. Cartridge and Region Breadth | 8/8 | Complete for the native part (local, model-level, L0 diagnostic-only; HiROM and LoROM battery SRAM narrowed, ExHiROM refused, PAL stopped at the source gate; verifier PASS WITH WARNINGS, all dispositioned in 12-VERIFIER-RESPONSE.md) | 2026-12-03 |

---
*Roadmap created: 2026-11-09. Phase order, milestone boundary, Phase 6/7 order and the C3 frame-boundary choice are hypotheses subject to owner review.*
