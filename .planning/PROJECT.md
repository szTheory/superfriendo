# Superfriendo

## What This Is

Superfriendo is a new Super Nintendo Entertainment System / Super Famicom
emulator. It aims to be a dependable, high-quality emulator core whose behavior
can be understood, tested and integrated into useful hosts, built from the
strongest lessons of earlier emulator projects (including libfuturo) and backed
by automated evidence instead of repeated manual verification. The owner is the
first user. The original S0 diagnostic runs through the integrated headless
software model; broader hosts, platforms and any wider audience remain open.

"Superfriendo" is the owner's selected working name. Name selection is not
trademark clearance.

## Core Value

Every SNES/Super Famicom support claim is tied to a named hardware/region/
cartridge profile and to reproducible evidence, on top of a deterministic
machine core that stays independent of host concerns. If everything else
slips, claims must remain honest and the core must remain reproducible and
observable.

## Requirements

### Validated

Validated by Phase 1 (verified 2026-11-09, `01-VERIFICATION.md` status passed, evidence rung L0, profile `diagnostic-only`; nothing here is a hardware-accuracy claim):

- ✓ One canonical local validation command with an exact required-check inventory, negative controls, and a per-run identity record (`scripts/check.sh --lane required`; FND-01..04) — Phase 1
- ✓ Original, generated L0 diagnostic run through a host-free C17 core, a C facade and a relocated installed-prefix consumer, with timestamped input recordings and separate progress/video/audio outputs (FIX-02, COR-01, RUN-02) — Phase 1
- ✓ Fixture ledger and rights guard; no commercial ROMs, protected firmware or secrets in tree or history (FIX-01, FIX-04) — Phase 1 (open owner decision: WR-05, the `.gitignore` `id_*` pattern)
- ✓ Claims name a profile, an evidence rung and a "not tested" list; evidence rungs L0-L6 defined (PRF-02, PRF-03); unsupported content/profile is refused and leaves the session unchanged (PRF-04) — Phase 1
- ✓ Neutral internal identifier prefix `xkq` chosen before any ABI symbol (FND-07) — Phase 1 (name clearance, G11, still open; the identifier registry does not yet cover every name category)
- ✓ Implementation language and build system decided from tracer evidence and confirmed by the owner: C17 with CMake only (FND-08, gate G2) — Phase 1

Validated by Phase 2 (`02-VERIFICATION.md` passed, all five success criteria and seven requirements; component/model evidence only):

- ✓ Complete 65C816 opcode implementation with per-access bus accounting, a driven-mask/latch contract, deterministic seeded power-on, and a same-core scheduler/stall seam (CPU-01..03, COR-04/06/07) — Phase 2
- ✓ Exact pinned 65816 fixture approval, ledger and integrity checks; bounded component-only CPU L1 claim with explicit model/coverage limits (FIX-03) — Phase 2
- ✓ Full pinned vector set, required controls, wide seed sweep, original idle budget and final clean-tree validation passed — Phase 2

Validated by Phase 3 (`03-VERIFICATION.md` passed; bounded software-model evidence):

- ✓ Original source-built LoROM diagnostic on the canonical machine with WRAM verdict, timeline/interrupts/basic DMA, minimal PPU, timestamped port-1 input and independent silent sample counts (MAC-01..06, COR-02/03/05) — Phase 3
- ✓ Complete model profile and actual owner confirmation, bound to the presented and final profile identities (PRF-01/05); hardware revision remains unqualified and no scoped accuracy claim is active — Phase 3
- ✓ Required correctness checks, semantic negative controls, review fixes, coverage and security review; aggregate required-check timing remains over and is explicitly carried into Phase 4 — Phase 3

Validated by Phases 4-5 (`04-VERIFICATION.md` passed; `05-VERIFICATION.md` gaps resolved; see `.planning/m1-MILESTONE-AUDIT.md`; software-model evidence only):

- ✓ Headless runner, installed relocatable package proven through a moved consumer under sanitizers, native-vs-WASI determinism control, hosted CI critical path and performance lane (RUN-01/03/04/05, PKG-01..03, COR-08, FND-05/06, PRF-10) — Phase 4
- ✓ Scratch non-qualifying libfuturo adapter proof with classified gap list (LFU-01 accepted as scoped by the owner, LFU-02, LFU-03); APU-handshake question answered by source reading (PPU-03); milestone close record and release gates named (REL-01..03) — Phase 5
- Planning milestone 1 (Phases 1-5) closed 2026-12-02 WITHOUT a release: no tag, version or GitHub release. LFU-04 and gates G6-G11 remain open owner decisions.
- ✓ Phase 6 (2026-12-02): original-asset scenario Frog Hop replays with semantic WRAM and pixel assertions on the modelled PPU/HDMA/IRQ core (PPU-01, PPU-02, FIX-05); required lane 48/48 and owner-local lane 2/2 local; the L4 claim is a scenario claim only (not compatibility, not hardware).
- Phase 7 (2026-12-02) complete, model-level (the owner amended APU-01 to modelled formulas and approved the S0 profile APU-label revision; required lane 48/48 and owner-local 2/2 on 7495725). Original detail: clean-room IPL (G9 a), pinned spc700 vectors, DSP model at raw 32 kHz (APU-02..04); APU-01 for modelled formulas only (gaussian table, 32-slot timing, DSP quirks not modelled; a later phase needing a G3-class fixture decision). Phases 6-7 complete, no release (`.planning/m2-MILESTONE-AUDIT.md`).
- ✓ Phase 8 (2026-12-02) complete, local, model-level (HRD-01; `08-VERIFICATION.md`): scheduled row `spc700-vectors-full` runs all 256,000 pinned spc700 tests against the core (control caught); scheduled lane PASS 12/12 on d03540f with the log retained git-ignored (summary in `docs/checks.md`, digest under `docs/evidence/`); Phase 6-7 lane-budget rows; one native-vs-WASI Frog Hop `short.xkqr` window consumed on 3c063a6 (PASS, digests equal, 25.2 s). Limits: determinism control only, not a browser claim; further WASM parity needs a new window; the DAA 0x99->0x9A mutant survives even the full set.
- ✓ Phase 9 (2026-12-02) complete at model level (PPU-04; `09-VERIFICATION.md` passed with two non-blocking warnings): windows, colour math and mode 7 BG1 on the modelled PPU with 38 new hand-derived cases, 26 new mutants, and a second original scenario (Prism Pad, 68 hand-derived pixels); required lane 48/48 and owner-local 4/4 on ae19a05, local, single runs. Limits: line-boundary HDMA effects only (sub-scanline timing not tested); the half-colour rule MR-C1 is a labelled model choice that may differ from hardware (`docs/decisions/phase9-half-colour-rule-2026-12-02.md`); negative fractional mode 7 positions pinned only where noted in the claims; the pixel and state expectations match the repo's own hand-derived model, not an independent oracle; no hardware, accuracy or compatibility claim.
- ✓ Phase 10 (2026-12-02) complete, local, model-level (HRD-02..05; `.planning/phases/10-evidence-hardening/10-VERIFICATION.md` passed with declared warnings): scheduled seeded parser fuzz row (recording, ROM header, facade load; snapshot target planned and not_tested until Phase 11) with planted-defect and reach-gate controls; generated claims report that fails on drift; 77 registered mutants each killed by exactly their declared cases (DEV2-M6 cap ruling); fresh-context independent verification of Phases 8-9 with every finding dispositioned; L4 means replay reproducibility only. Required lane PASS 49/49 on 771c2c3. Nothing pushed or tagged; narrower-than-wording mutant gaps are declared not_tested lines.
- ✓ Phase 11 (2026-12-03) complete, local, model-level (DBG-01 complete for the native part; STA-01 Complete, narrowed: native round trip plus one WASI window on 37678e6 for one recording, determinism control only; `.planning/phases/11-save-states-and-trace-tooling/11-VERIFICATION.md` passed): versioned S0 snapshot with staged restore and round trip at four capture points, 91 registered core mutants, seeded snapshot fuzz row, xkq-trace-v0 trace producer and first-divergence diff tool with planted controls; required lane 52/52 on the 11-09 run (140.10 s idle). Limits: L0 diagnostic-only claims, no hardware claim, trace of a resumed run deferred (declared not_tested). The WASI half of STA-01 ran once (window consumed on 37678e6, PASS, one recording; not portability, trace under WASM not tested).
- ✓ Phase 12 (2026-12-03) complete for the native part, local, model-level, L0 diagnostic-only, narrowed (CRT-01, CRT-02; `.planning/phases/12-cartridge-and-region-breadth/12-VERIFIER-RESPONSE.md`, fresh-context `12-INDEPENDENT-VERIFICATION.md` PASS WITH WARNINGS, no blocker): core and facade profile `s0-ntsc-hirom` maps HiROM `$21`/`$31` per hand-derived public wiring with an original generated guest and refuses ExHiROM (pinned); core and facade profile `s0-ntsc-lorom-sram` models 2..32 KiB LoROM battery SRAM with an `xkq-sram-v1` file, a power-cycle guest and wrong-size tests, and refuses snapshots of SRAM carts; claims `cart-hirom-001` and `cart-sram-001`; two scheduled mutant tables (8 rows each, not cited by any claim); required lane PASS 52/52, 132.97 s idle on ff96ed9 (single run). Limits: neither profile is G4-confirmed; no hardware observation, no runner, package, snapshot or WASI support; HiROM SRAM, ExHiROM and coprocessors not covered. PAL (REG-01) stopped at the source gate and stays v2 (`docs/decisions/phase12-pal-source-gate-2026-12-02.md`).
- Planning milestone 2 (Phases 6-9) is a planning label with no release, tag or version; see `.planning/m2-MILESTONE-AUDIT.md`. Planning milestone 3 (Phases 10-12) is likewise a label only, closed locally 2026-12-03 without a release or tag (`.planning/m3-MILESTONE-AUDIT.md`, verdict tech_debt; owner batch `docs/decisions/milestone-3-close-owner-batch-2026-12-03.md`). Labels: m1 = 1-5, m2 = 6-9, m3 = 10-12 (defined once in ROADMAP). Blocked and deferred work (LFU-04, release, PAL, hardware-accurate DSP, TIM-01, HST, COP, PHY) is in ROADMAP "Future milestone (not started)"; the way to unblock it is `docs/decisions/owner-decision-packet-g6-g7-g10-g11.md`. DSP accuracy (gaussian table, 32-slot timing, key-on quirks) remains open and needs a G3-class fixture decision.

### Active

All items below are **hypotheses** drawn from the owner's seed
(`.planning/bootstrap/PROJECT-SEED.md`). None is accepted scope until
discussion or evidence promotes it. Detailed, ID'd hypotheses live in
`REQUIREMENTS.md`.

- [ ] A deterministic machine core, separate from host files, clocks, controller discovery/mapping, audio devices, windowing and presentation
- [ ] A headless runner (or equivalent consumer) and an install/package proof, built from a real consumer use case
- [ ] Machine progress, raw video, raw audio and logical input observed as separate outputs, with deterministic input recordings (explicit timing, fresh isolated state)
- [ ] Original or rights-cleared diagnostic fixtures with recorded source, build steps, exact identity and license/redistribution terms
- [ ] An evidence ladder for expanding hardware, cartridge-chip, peripheral, regional and game coverage, with per-profile claims
- [ ] A libfuturo fit assessment via a small adapter proof and a documented concrete gap (not a speculative API extension or a long-lived duplicate host contract)
- [ ] One canonical local validation command aligned with the fast required CI path; skipped or missing required checks fail visibly
- [ ] A measured performance lane on identified equal workloads; optimization only against measured bottlenecks
- [ ] Milestone close discipline: green `main`, triaged PRs, rolling roadmap and lessons updated, release of the exact tested artifact when rights/qualification/authority are ready

### Out of Scope

Boundaries that follow from `AGENTS.md`; each can be revisited only by an
explicit owner decision.

- Commercial game ROMs, private saves, credentials or protected firmware in source or public CI — rights; a matching hash proves identity, not permission
- Unqualified "works"/"fully accurate" compatibility or accuracy claims — claims must name the tested profile and evidence; a green suite, another emulator's output or a stable hash is not hardware proof
- Copying another emulator's timing facts, API/struct layout, benchmark thresholds, license, chip implementations or active blockers — they do not transfer (see `EMULATOR-DNA.md`)
- Implementation or phase planning during project initialization — GSD initialization stops at the roadmap; owner reviews first

## Context

- **Greenfield.** At initialization there is no project code and no commits
  other than planning bootstrap. Initialization created the Git repository
  (`main`).
- **Seed material.** `.planning/bootstrap/START-HERE.md`,
  `PROJECT-SEED.md` and `EMULATOR-DNA.md` are owner-approved evidence and
  working preferences. `AGENTS.md` carries standing engineering and release
  policy. `EMULATOR-DNA.md` is a synthesis of cross-project lessons, not SNES
  hardware fact.
- **SNES behavior surface** is larger than a CPU interpreter: PPU, audio
  (SPC700/DSP) subsystem, DMA/HDMA and timing, cartridge mapping, optional
  cartridge coprocessors and peripherals all affect compatibility. Facts must
  come from primary documentation and qualified tests, not from NES/Atari/
  Game Boy/PlayStation projects.
- **Public reference leads (dated 2026-11-09, unverified for licensing):**
  SNESdev emulator test index; bsnes accuracy-profile notes; snes-rust as
  prior art for source-built diagnostics and a browser/WASM smoke test.
- **libfuturo** is an integration candidate. Its current experimental C API
  has instance lifecycle, content loading, logical-button input, bounded
  execution, software video/audio buffers and capability/profile data, but no
  SNES profile. Input is sampled at advance start; logical buttons are a
  32-bit mask; content is one byte span; video is gray8/RGB24/index8; audio is
  interleaved S16. Fit with SNES needs is unconfirmed.
- **Process.** Milestone discussions refresh only the cross-project evidence
  that can change the decision; settled findings are reused. Planning
  milestone numbers and software versions are separate.

## Constraints

- **Rights**: No commercial ROMs, private saves, credentials or protected firmware in source or public CI — owner policy; fixtures need explicit source, exact identity and license
- **Dependencies**: Small, flat dependency tree; small helpers may be copied with provenance and ownership; add a dependency only when its value outweighs lifetime, platform, license and supply-chain cost
- **Architecture**: One canonical machine implementation with small adapters — avoids divergent duplicate cores
- **Verification**: Automated checks as early as they give trustworthy feedback; deterministic runs record input timing and machine profile; semantic guest assertions alongside hashes
- **CI**: One local command matching the fast required CI path; add a CI job only for a distinct recurring failure class; inspect each run's critical path
- **Authority**: Reversible implementation choices use autonomous defaults; material product/authority/risk choices and external or physical checks are `blocking-human`; never silently accept a new risk or lift an existing stop
- **Licensing**: Apache-2.0 (owner decision G10, 2026-12-03; chosen on its merits, not inherited from libfuturo; local files only, nothing published; provisional until the owner or counsel checks it before any public step); do not import libfuturo's or any sibling's license by default

## Open Decisions

Not selected. Each stays a hypothesis or open decision until resolved.
`blocking-human` means the owner must decide (material direction, authority,
risk, cost or irreversible action); `autonomous default` means a reversible
choice GSD may make with a recorded recommendation.

| Decision | Status | Class |
|----------|--------|-------|
| License | **Decided 2026-12-03 (G10): Apache-2.0**, chosen on its merits, local files only, nothing published; provisional until the owner or counsel checks it before any public step (`docs/decisions/G10-licence.md`) | blocking-human (answered) |
| Public vs. private repository / release visibility | **Decided 2026-12-03 (G7): the owner made the repository PUBLIC themselves on 2026-12-03** (after the named checklist; `docs/decisions/public-state-2026-12-03.md`); no release, tag or binary authorised. Name (G11): `szTheory/superfriendo` chosen by the owner, clearance still owner-owned and not done (`docs/decisions/owner-packet-batch-2026-12-03.md`) | blocking-human (answered; repository public; no release authorised) |
| Fixture and ROM rights (any third-party test ROM or game) | Per-fixture review | blocking-human |
| Physical-hardware observation, if ever needed | None planned | blocking-human |
| Initial hardware / region / cartridge-chip / controller profile | G4 confirmed 2026-11-11 for the exact bounded S0 NTSC/LoROM tested software model; hardware revision remains unqualified and no profile-scoped claim is active | blocking-human (answered for this bounded candidate only) |
| First consumer / platform (native, browser, other) | Not selected | recommend, confirm at discussion |
| Implementation language and build system | **Resolved 2026-11-09 (G2): C17 with CMake only**, owner reply `confirm-c17` | blocking-human (answered) |
| API/ABI and version policy | Not selected | autonomous default; tied to first real consumer |
| libfuturo integration details | Assess via adapter proof | autonomous default |
| State / replay / debugger feature scope | Not selected | autonomous default |
| Performance budget | Not selected | autonomous default after workload exists |
| Package format | Not selected | autonomous default after first consumer |
| Trademark clearance of the name | Not done | blocking-human before public release |

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| Working name "Superfriendo" | Owner selection; not trademark clearance | — Pending clearance |
| Domain is SNES/Super Famicom | Owner-accepted | ✓ Accepted |
| Reuse current cross-project lessons at startup and at milestone discussions | Owner-accepted; refresh only evidence that can change a decision | ✓ Accepted |
| Automate high-value verification; keep CI useful and efficient | Owner-accepted | ✓ Accepted |
| Milestones end cleanly and target frequent releases of the exact tested artifact | Owner-accepted; gated on rights/qualification/authority | ✓ Accepted |
| Quality goal stays ambitious; delivery sequence is explicit | A first profile is a sequence, not a permanent limit | — Pending |
| Early executable path before deep research milestones | Seed recommendation to evaluate; avoids indefinite research-only phases | ✓ Phase 1 delivered an executable L0 path |
| Implementation language: C17 + CMake (gate G2) | Owner selected C for portability. The two-candidate tracer's mechanical verdict was C17 at low confidence: the Rust build passed digest equivalence and gate 2a but its full required lane was 24/26 (1167 unprefixed runtime globals; an undiagnosed identity-determinism difference). The Rust skeleton was deleted; its toolchain stays on disk in git-ignored `.toolchain/` until the owner removes it | ✓ Confirmed 2026-11-09; rationale clarified 2026-11-12 |
| G4 first S0 model profile | Owner confirmed the exact tested NTSC/LoROM diagnostic software model; no hardware qualification, accuracy claim, or release authority is implied. Exact reply and hashes are in `docs/decisions/G4-first-profile.md` | ✓ Confirmed 2026-11-11 |
| Neutral identifier prefix `xkq`, magics derived from it | Collision-free on probed registries; departs from D-28 `zvk` and the `SF` magics by owner acknowledgement (DEV-01..03, AMD-01..02) | ✓ Confirmed 2026-11-09 (G11 name clearance still open) |
| Toolchain gate G1: accept pinned Rust toolchain | Owner reply "follow ur recs", resolved to `accept` through the stated recommendation | ✓ Used in Phase 1; superseded by G2 |
| Pinned 65816 fixture and component-only claim | Exact MIT fixture approval recorded at G3; component L1 profile resolved by delegation, with no hardware-profile claim | ✓ Phase 2; future fixture/profile gates remain separate |
| Bus, seeded power-on and scheduler foundation | All per-access observations, semantic assertions, mutants and seeded sweeps use one canonical C17 core | ✓ Phase 2 model contracts verified |
| Original check-runner budget retained | Idle required lane passed in 127.01s / 150s; loaded ceiling remains 240s. Late fallback approval was unused | ✓ No idle-performance deferral needed |
| Facade debug-reference guard | Real defined debug-symbol controls and independent source/security verification enforce the boundary | ✓ Implemented and verified in Phase 3; historical old-miss log unavailable |
| L4 means replay reproducibility only | A recording reproduces its recorded outputs on this build; hand-derived expectations inside the repo show model self-consistency only, never an independent oracle, compatibility or hardware meaning (`claims/RUNGS.md` line 30, the Note on L4; `docs/claims-report.md` lists every claim with rung, profile and not_tested lines) | Accepted 2026-12-02 (autonomous default; wording only; owner approval of HRD-05 in docs/decisions/approval-rule-and-phase10-12-2026-12-02.md) |


## Evolution

This document evolves at phase transitions and milestone boundaries.

**After each phase transition** (via `/gsd-transition`):
1. Requirements invalidated? → Move to Out of Scope with reason
2. Requirements validated? → Move to Validated with phase reference
3. New requirements emerged? → Add to Active
4. Decisions to log? → Add to Key Decisions
5. "What This Is" still accurate? → Update if drifted

**After each milestone** (via `/gsd-complete-milestone`):
1. Full review of all sections
2. Core Value check — still the right priority?
3. Audit Out of Scope — reasons still valid?
4. Update Context with current state

---
*Last updated: 2026-12-03 at planning milestone 3 close (Phases 1-12 complete, Phase 11 complete (WASI half run once on 37678e6, one recording), Phase 12 complete for the native part with PAL stopped; no release)*
