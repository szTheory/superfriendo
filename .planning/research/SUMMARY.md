# Project Research Summary

**Project:** Superfriendo (working name; name selection is not trademark clearance)
**Domain:** Deterministic SNES / Super Famicom emulator core with a headless consumer, an installed-artifact proof and a libfuturo integration candidate
**Researched:** 2026-11-09
**Confidence:** MEDIUM (overall)
**Inputs:** `STACK.md`, `FEATURES.md`, `ARCHITECTURE.md`, `PITFALLS.md` in `.planning/research/`

**Status of this file.** This is a synthesis. Source tags are kept as written. Anything the sources mark as hypothesis, recommendation or lead stays that way. The seven blocking-human decisions below are open, and this file does not resolve them. The phase order is a hypothesis for the roadmapper.

*(Persisted by the orchestrator: the synthesizer's Write of this basename was refused by the runtime, so it returned the document inline — see #222 self-heal.)*

## How to Read the Tags

| Source | Tag | Meaning in the source |
|---|---|---|
| STACK | `[LOCAL]` | Observed on the owner's machine or in sibling repos (HIGH) |
| STACK | `[VERIFIED]` / `[VERIFIED-1]` | Cross-checked against two primary sources / one primary source (MEDIUM) |
| STACK | `[HYPOTHESIS]` | Recommendation not yet proven for Superfriendo |
| ARCHITECTURE | `[V]` | Verified by reading a local file or a page that states it |
| ARCHITECTURE | `[L]` | Lead: one public source, or partly retrievable. Re-check before relying on it |
| ARCHITECTURE | `[H]` | Hypothesis or recommendation. Needs owner or evidence acceptance |
| ARCHITECTURE | `[C]` | Computed from cited inputs |
| PITFALLS | Primary / Secondary / Unverified | Evidence grade. Primary = closest available source; Secondary = summaries and game lists; Unverified = not re-confirmed |
| FEATURES | Verified / Unverified (licences) | Verified = LICENSE text or author statement read. Unverified = no grant found, so all rights are reserved by default. Hardware statements are "leads" |
| FEATURES | L0 to L6 | Evidence rungs. Not the same as ARCHITECTURE's `[L]` tag |

## Executive Summary

Superfriendo is a SNES/Super Famicom emulator core whose defining requirement is evidence discipline. Each support claim names a hardware, region, cartridge or peripheral profile and reproducible evidence, and the core stays free of host files, clocks, devices and presentation. The production-proven shape for this kind of core is a CPU-driven timeline with other components catching up to it (ares, `[L]`). The research recommends the same shape with explicit state machines rather than cooperative threads (`[H]`), so that state is plain data for snapshots, hashing and a WASM build. The hard parts are scheduling granularity, open bus, DMA/HDMA revision edges, variable frame timing, power-on state and the rights to test material. The 65C816 instruction set itself is the easy part.

The recommended approach is a Rust workspace with a `no_std` core, zero third-party crates and a thin C ABI facade. This is MEDIUM confidence, about 60/40 over C17 with CMake, and it is a blocking-human decision. The choice is the least reversible one in the stack, and libfuturo's C17/CMake build with public pinned sources is the strongest counter-evidence. The proposed first profile, for owner confirmation, is NTSC, LoROM, no coprocessor, no battery SRAM at first, a standard pad on port 1 and an original (not Nintendo) IPL. The proposed phase order starts with a runnable path: foundations and language tracer, then the 65C816 in isolation, then an S0 vertical slice, then a headless runner with an installed-artifact proof, then a scratch libfuturo adapter proof, then PPU and HDMA for a playable homebrew scenario, then APU and IPL. No phase is research-only.

The main risks are these. First, the language choice's real cost falls in libfuturo's required path (a Cargo or rustup toolchain, and pinned public-origin fetching), and only a scratch spike can measure it. Second, rights: only a few fixtures have verified open licences, the SPC700 IPL boot ROM is a rights question that gates audio and `spctest`, and the name is not cleared. Third, false confidence: a green unit suite, a title screen, a hash, or agreement with another emulator is not hardware evidence. The mitigations are original in-repo diagnostics with negative controls, a fixture ledger, semantic guest assertions beside hashes, per-profile claims with "not tested" lists, and neutral internal identifiers.

## Key Findings

### Recommended Stack (`STACK.md`, overall MEDIUM)

- **Language (blocking-human):** Rust stable, pinned exactly through `rust-toolchain.toml` (1.99.1, edition 2024) `[VERIFIED]`. The core is `no_std` with `#![forbid(unsafe_code)]`. A facade crate holds all `unsafe` and `extern "C"`, with `panic = "abort"`. Runner-up: C17 + CMake + CTest, the shape used by libfuturo, nesturbator and muhtari. Zig is rejected for now (pre-1.0; `@cImport` removed in 0.17) `[VERIFIED]`. C++20 is not recommended first.
- **Build of record (`[HYPOTHESIS]`):** Cargo workspace, `--locked`, committed `Cargo.lock`. CMake >= 3.25 and CTest only on the consumer side, for an installed-prefix C consumer. Corrosion is not used in Superfriendo's own build.
- **Canonical command (`[HYPOTHESIS]`, modelled on libfuturo's `scripts/check.sh` `[LOCAL]`):** `scripts/check.sh` runs fmt, clippy with `-D warnings`, tests, the staticlib and header build, a relocated-prefix consumer with sanitizers, the required-test inventory and an identity record. CI runs the same script.
- **Dependencies (`[HYPOTHESIS]`):** zero third-party crates in the core, runner and facade. Small helpers are copied with provenance. See C13 for which source is suggested.
- **Browser:** a `wasm32-unknown-unknown` compile check and a Node or wasmtime digest check, designed in now. No browser claim and no Playwright until promised. Playwright 1.65.0 `[VERIFIED]` is deferred.
- **Test tooling:** libtest inventory checked against a required list `[HYPOTHESIS]`. cargo-fuzz 0.13.2 and Miri run in a scheduled lane only `[VERIFIED]`. No criterion or divan at first. Wall-clock benchmarks are not a PR gate.
- **Ruled out:** a libco-style stackful scheduler (no WASM port found `[VERIFIED-1]`; design impact `[HYPOTHESIS]`); Homebrew rust mixed with rustup; `panic = "unwind"` across the C ABI; `std` HashMap, system time or RNG inside the machine; reliance on the global allocator.
- **Performance:** no Rust-vs-C measurement exists, so do not decide on speed. Measure on identified equal workloads once correctness exists.

### Expected Features (`FEATURES.md`, MEDIUM-HIGH by its own grading)

- **Headline:** a legally clean first executable path exists without an APU. gilyon/snes-tests `cputest` is MIT, builds with ca65/ld65 and is LoROM. Per the file's reading of `main.asm`, it touches no `$2140-$2143` ports, no HDMA and no NMI/IRQ delivery. Its pass/fail appears as on-screen text and zero-page variables, so a headless runner can assert it semantically. Its `font.bin` has no stated provenance.
- **Headline:** the SPC700 IPL ROM gates audio, playable game boot and `spctest`. The options are a clean-room replacement with an "IPL fidelity" line in the claim (the file's default recommendation), an owner-supplied image loaded at runtime and never committed, or HLE upload only, labelled as a non-claim.
- **Headline:** most public test material is not redistributable. Verified open licences: gilyon (MIT), SingleStepTests 65816 and spc700 (MIT), undisbeliever `snes-test-roms` (zlib, per file), absindx (BSL-1.0, mostly SA-1). No licence found: PeterLemon/SNES, SNES_stuff (except dizworld, CC BY 4.0), blargg, the byuu DMA tests and the higan aggregate. Nintendo's own programs are excluded.
- **Headline:** many of the best hardware tests are observational. undisbeliever's ROMs display results for a person to compare. Only the CPU and SPC ROMs and the JSON vectors have mechanical verdicts.
- **Candidate profiles (hardware columns are leads, not verified):** A0 = NTSC LoROM, no chip, no SRAM, no audio, CPU plus minimal video. It is the best first slice but too narrow to be a final profile. A1 adds BG modes 0-1, OBJ, scroll, HDMA and NMI/IRQ. A2 adds the SPC700, DSP, BRR, echo, 32 kHz output and IPL, and is required for any "playable" claim. Later: B HiROM (no clean fixture found), C PAL, D battery SRAM, E peripherals, F coprocessors (anti-first, because of firmware rights).
- **Recommendation for owner confirmation:** "NTSC / LoROM / no coprocessor / no SRAM / standard pad on port 1 / original IPL", that is A1+A2, reached through A0 first. Every claim must list what it does not cover.
- **Playable scenario candidates:** Castle Platformer (MIT code, CC0 art per its README, NTSC, silent) is the best replay candidate. The snes-rust audit lessons apply: exclude credits assets with unclear font provenance and pin commits. Memory Game (MIT; upstream PAL flag, silent) is a second scenario and needs an NTSC rebuild. Both share one author's runtime library, so they are not independent evidence.
- **Evidence ladder (proposed, to confirm):** L0 original diagnostics with negative controls (determinism only); L1 per-instruction vectors (semantic, not hardware proof); L2 self-checking ROM suites; L3 hardware-register ROMs, usable only with authored expected-result notes; L4 source-built homebrew replays with semantic assertions (a scenario, not compatibility); L5 owner-local lanes (never in source or CI); L6 physical hardware (none planned; blocking-human).
- **Project table stakes:** named profile and claim records; a host-free deterministic core; a headless runner with separate progress, video and audio outputs; a deterministic movie with explicit timing and fresh state; semantic assertions beside hashes; a fixture intake pipeline; negative controls; a canonical command equal to the fast CI path; refusal of unsupported content with state preserved; an installed-artifact proof.
- **Anti-features:** "plays X%" or "cycle-accurate" claims; bundled commercial ROMs, Nintendo programs or firmware; copying another emulator's tables, structure or hacks; vendoring third-party ROM binaries; save states, rewind, netplay or frontends in milestone 1; HLE presented as hardware; matching another emulator's output as proof.

### Architecture Approach (`ARCHITECTURE.md`, overall MEDIUM)

- **Components** inside one deterministic core with no files, clocks, devices, threads or globals: machine/profile config; timeline (one signed 64-bit master-clock axis with per-component offsets); S-CPU (65C816, DMA/HDMA, timers, multiply and divide, auto-joypad); bus and memory map (WRAM, open bus, per-access speed); cartridge (header, LoROM/HiROM/ExHiROM, ROM, SRAM; coprocessors later); PPU (one component for PPU1+PPU2); S-SMP (SPC700, ARAM, four ports, 64-byte IPL); S-DSP; controller ports; output sinks and explicit state; the core C API. Adapters and the headless runner sit outside the core.
- **Scheduler, `[H]` Model B:** CPU-driven catch-up with explicit clocks, implemented as explicit state machines. Every bus access carries its own cost (6, 8 or 12 master clocks `[L]`). The mandatory catch-up points are enumerated: PPU registers including counter latches, APU ports, $4200-$421F, IRQ/NMI compares, DMA/HDMA triggers, scanline start and frame end. One PPU implementation with internal accuracy knobs behind a fixed interface. The profile fixes RAM fill and initial phase. Single-threaded per instance. Rejected: cooperative threads (serialisation and WASM cost) and lockstep as the product. Lockstep is kept only if it earns its place as an oracle `[H]`.
- **Output:** the core emits raw 15-bit pixel words with frame metadata and S16 stereo at the native 32 kHz. Resampling and RGB conversion belong to the adapter or host.
- **libfuturo fit (HIGH; read at commit `3af87f8`):**
  - FIT: instance lifecycle and injected allocator; single content span; frame-granular bounded execution; one SRAM span; region chosen by configuration id; refusal semantics; concurrency.
  - FIT* (needs a profile rule): input sampled at advance start; a two-pad layout in the 32-bit mask, proposed `[H]` as port 0 in bits 0-11 and port 1 in bits 16-27; RGB24 with 15-to-24-bit expansion as a profile claim; frame cadence declared only after measurement; reset by reload.
  - PARTIAL: geometry is fixed per profile; stereo S16 is undefined, and no existing profile is stereo.
  - GAP-now (structural): libfuturo has no registration mechanism, so a SNES profile is a patch to its repo. Its FetchContent needs a public origin at an exact commit and rejects source-directory overrides.
  - GAP-later: multitap, mouse or pointer input; sub-frame input; firmware slots; finer time units; extra media; snapshots.
  - Not provided: deep observation of registers, memory or trace. The runner uses the core API for deep assertions.
  - Open rights: the IPL ROM.
- **Build order `[H]`:** 0 foundations; 1 CPU in isolation; 2 S0 vertical slice; 3 headless runner and install proof; 4 libfuturo adapter proof; 5 PPU coverage; 6 APU; 7 timing fidelity; 8 cartridge breadth; 9 hosts and extras.

### Critical Pitfalls (`PITFALLS.md`, overall MEDIUM)

1. **Scheduler granularity (P1, Primary, cross-checked).** Instruction-granular loops cannot express a DMA that starts after the opcode fetch, DRAM refresh (40 master clocks mid-line), HDMA pausing DMA, or the SPC cycle sensitivity that some games depend on (Mesen-S game list, Secondary). *Prevent:* record the scheduler as an ADR before any PPU or DMA work; per-access cost; DMA, HDMA, refresh and IRQ/NMI as timeline events. *Warning sign:* a per-opcode cycle table.
2. **Variable frame (P2, Primary).** Short line 1360, normal 1364 and long line 1368 master clocks; 262 or 312 lines; visible height 224 or 239. Interlace and hires change the output size (Unverified). *Prevent:* self-describing per-frame output (size, field, region, master clocks consumed); no `FRAME_CYCLES` constant; tests can advance by clocks or to a scanline.
3. **Open bus and DMA/HDMA revision edges (P3, P4).** Unmapped reads return the last bus value; PPU1 and PPU2 have separate latches; a DMA count of 0 means 65536; some 5A22 revisions crash on DMA/HDMA overlap. *Prevent:* reads return (value, driven_mask) with the bus owning the latch; the CPU revision and unmodelled behaviours are profile fields; DMA power-on defaults are documented.
4. **Rights, provenance and naming (P11, P12, P13).** A hash is identity, not permission. Most public test ROMs have no licence. Coprocessor firmware is protected. A "SUPER FRIENDS" trademark record appeared in search snippets only (unverified; the record page returned 403), and "Superfriendo" is a near neighbour. *Prevent:* a fixture ledger; own-built diagnostics; per-fixture approval; neutral internal identifiers; professional clearance before any public name.
5. **False confidence (P10, Primary).** Title screens, hashes and agreement with another emulator prove little. SingleStepTests assumes a flat 16 MB map and does not state its generator. *Prevent:* each claim states its evidence tier; every diagnostic has a negative control that must fail; each profile carries a "not tested" list.

Also material: P6 (zeroed or random power-on state breaks named games; seed the pattern in the profile), P14 (input as timestamped events; see C4), P5 (mid-scanline latches; keep register writes timestamped), P9 (DSP key-on/off timing, echo wrap, EDL), P15 (multiply and divide busy states, NMI enable edge), P16 (region as a timing profile; PAL refused until diagnosed), P17 (integer-only deterministic paths; cross-target digests), P18 (no copying from other emulators).

## Conflicts Between the Research Files

C1 to C6 matter most. Each needs a resolution or a conscious decision to carry it.

| # | Conflict | Sources | How it is carried |
|---|---|---|---|
| C1 | **Rust core vs libfuturo's required path.** libfuturo is C17 with CMake. Its required check is Darwin/arm64 with Apple Clang and CMake only. Its FetchContent needs a public origin at an exact commit and rejects source overrides. A Rust core needs Cargo (Corrosion 0.6.1) or a prebuilt, hash-pinned staticlib, plus a rustup toolchain. Both are network acquisitions. STACK gate 2 requires no fetch beyond pinned, hash-checked source, and the toolchain alone strains that. | STACK (language, gate 2); ARCHITECTURE rows 3-4 | Blocking-human. Settle with the scratch build-hook spike (Early experiment 1). |
| C2 | **Gate timing.** STACK places all five language criteria in the first executable-path phase. ARCHITECTURE requires the adapter proof after S0 ("do not build against a stub"). | STACK; ARCHITECTURE build order | Split gate 2. Gate 2a is the build hook with a trivial staticlib in a scratch copy, run early. Gate 2b is adapter behaviour, run after S0. Hypothesis. |
| C3 | **Frame boundary.** ARCHITECTURE: a frame ends when V wraps to 0, guest-independent `[H]`. PITFALLS P2: advance until vblank start. Vblank start moves with overscan (225 or 240), so the frame boundary would become guest-controlled. That is the reason ARCHITECTURE rejects it. | ARCHITECTURE timing item 9; PITFALLS P2 | Open. Decide with the auto-poll diagnostic in Phase 3. It blocks the `LF_TIME_FRAME` mapping (row 5). |
| C4 | **Input model.** ARCHITECTURE and FEATURES: input is constant for the frame, and auto-poll and manual reads see the same value. PITFALLS P14: input must be a timestamped event list, because mid-frame manual reads change what a game sees. | ARCHITECTURE data flow; FEATURES; PITFALLS P14 | Compatible if the movie format stores timestamped events from Phase 1 and the first profile expands per-frame masks as a profile rule. Phase 3 tests manual against auto-read. |
| C5 | **Does the playable A1 scenario need the APU?** FEATURES places the Castle replay at A1 with the APU stubbed, and says A2 is required for any "playable" claim. ARCHITECTURE says a real game stalls at boot without the APU handshake, so the APU gates playable homebrew. Neither file traced Castle's boot path. | FEATURES A1/A2; ARCHITECTURE step 6 | Verify before Phase 6 (Early experiment 3). If the handshake is needed, the IPL stance moves forward. |
| C6 | **First-profile contents.** FEATURES: no SRAM, standard pad on port 1, SRAM is profile D after A2. ARCHITECTURE: S0 includes LoROM and SRAM, and the adapter proof uses two pads (mask `0x0FFF0FFF`) and an SRAM span through `lf_copy_media` to report diagnostics. | FEATURES first profile; ARCHITECTURE S0 and proof | Recommended: report diagnostics through WRAM, video and audio, so the save path stays out of the first claim. The SRAM route then becomes a profile D increment. Owner confirms. |
| C7 | **Output geometry.** PITFALLS wants per-frame size and interlace reported. libfuturo fixes width and height per profile (row 13). | PITFALLS P2; ARCHITECTURE row 13 | Both hold. The core emits self-describing frames, the first profile pins 256x224 non-interlaced, and hires and interlace are out of profile. |
| C8 | **Fixture assembler.** STACK: WLA-DX 10.7, licence NOASSERTION, unchecked. FEATURES: ca65/ld65, zlib verified, used by gilyon and both homebrew builds. ARCHITECTURE: an owned minimal assembler or a declared dev tool, open. | STACK; FEATURES; ARCHITECTURE | Autonomous default: ca65/ld65 pending intake, because it is the only verified licence. Revisit WLA-DX only after its licence is read. |
| C9 | **SingleStepTests licence.** FEATURES and PITFALLS: MIT (LICENCE read). ARCHITECTURE open question 8: not verified (search listing only). | FEATURES; PITFALLS; ARCHITECTURE | Treat MIT as read. ARCHITECTURE's gap is stale. Confirm at intake at a pinned commit. |
| C10 | **Slow reference path.** PITFALLS P1: a slow reference must exist before any catch-up optimisation. ARCHITECTURE and AGENTS.md: one canonical machine. | PITFALLS P1; ARCHITECTURE; AGENTS.md | Compatible if the reference is a test-only stepping mode of the same core and not a second core. Settle in the scheduler ADR. |
| C11 | **PPU reference.** PITFALLS P5: keep a pixel-accurate reference mode for comparison. ARCHITECTURE: one PPU, with accuracy levels as internal knobs. | PITFALLS P5; ARCHITECTURE | Same resolution as C10. |
| C12 | **Name in identifiers.** STACK uses `superfriendo.h`, `libsuperfriendo.a`, `superfriendoConfig.cmake` and crate names containing "superfriendo". PITFALLS P13 asks for neutral internal identifiers for ABI symbols, package IDs, file extensions and save magic. | STACK package format and crates; PITFALLS P13 | Autonomous default: choose a neutral prefix before the first ABI symbol or package is produced. Name clearance remains a separate, blocking decision. |
| C13 | **Copying helpers from libfuturo.** STACK suggests copying libfuturo's `src/sha256.c` "with provenance" as a pattern. PROJECT.md says not to import libfuturo's Apache-2.0 licence by default, and no licence is selected. | STACK; PROJECT.md | Do not copy from libfuturo by default. Write an independent helper with its own test vector, or wait for the licence decision. |
| C14 | **Profile classification.** PROJECT.md classes the first profile as "recommend, confirm at discussion" (not blocking). This synthesis follows the instruction to treat it as blocking-human. | PROJECT.md; synthesis instruction | Do not name profile-scoped claims until the owner confirms. Diagnostic-only claims may proceed. |
| C15 | **Minor fact conflicts, none decided.** (a) NTSC cadence: 60.0985 Hz `[C]` (idealised, ARCHITECTURE) vs about 60.0988 (libretro, observational, FEATURES). Hard-code neither. (b) S-SMP CONTROL reset value: $B0 (SNESdev) vs $80 (fullsnes). (c) ares licence: "not established" (STACK) vs "ISC badge" (PITFALLS). (d) PITFALLS' emulator release dates are LOW. STACK records Mesen2 as archived 2026-06-04 `[VERIFIED]`, while PITFALLS lists a July release. | various | Carry as written. Do not cite the LOW dates. |

## Open Owner Decisions (blocking-human)

These seven stay open. The roadmapper must not resolve them. The evidence column is the research's input, not a decision.

| Decision | Evidence and recommendation (not decided) | Needed by |
|---|---|---|
| **Implementation language** | Rust, MEDIUM, about 60/40 over C17 + CMake. Switch to C17 if gate criteria 1, 2 or 4 fail. Reversal cost rises with every later phase. Criterion 4 (owner accepts a pinned rustup toolchain, which is not yet installed) is needed before the tracer installs anything. | The tracer may begin before the decision. The language is committed at Phase 1 exit, before Phase 2 writes CPU code. |
| **License** | Not selected. ARCHITECTURE: not required for foundations. It constrains any copying (C13) and any use of libfuturo's Apache-2.0 code. | Before any third-party code is copied, before any public repo, and before any release. |
| **Public vs private repository; release visibility** | Not selected. It gates the libfuturo qualified route, which needs a public pinned origin (ARCHITECTURE row 3). Scratch spikes do not need it. | Before the libfuturo qualified route (Phase 5, gate 2b) and before any public release. |
| **Fixture and ROM rights (per fixture)** | Candidates: gilyon cputest and spctest (MIT; `font.bin` provenance unresolved); SingleStepTests (MIT); undisbeliever (zlib; `bass` licence unknown); Castle and Memory Game (MIT code, CC0 art; asset audit pending). Recommended: reference-link and run locally where unclear, and vendor only after a ledger entry. | Per fixture: SingleStepTests (Phase 2), cputest (Phase 3), Castle (Phase 6), spc700 and spctest (Phase 7). Phases 1-2 use original diagnostics only. |
| **SPC700 IPL boot ROM stance** | (a) A clean-room original boot routine from the documented protocol, with an "IPL fidelity" line in every audio claim (the file's default recommendation); (b) an owner-supplied image loaded at runtime and never committed; (c) HLE upload only, named as a non-claim. S0's port stub is labelled and backs no claim. | Before Phase 7, or earlier if C5 shows that Castle needs the handshake. |
| **Name and trademark clearance** | Not done. The SUPER FRIENDS record was seen only in search snippets; its owner, classes and status are unconfirmed. Recommended: a professional search covering software, games and entertainment before public use. | Before any public repo, binary, domain or package name. |
| **First-profile confirmation** | Recommended: NTSC / LoROM / no coprocessor / no SRAM / standard pad on port 1 / original IPL (A1+A2), reached via A0. Sub-choices still open: SRAM in or out (C6); one or two pads (C6); fixed 256x224 (C7); whether Castle needs the APU (C5). | Before any profile-scoped claim and before Phase 3 exit. Phases 1-2 use a diagnostic-only profile `[HYPOTHESIS]`. |

Other owner-level items, tracked from the sources and outside the constraint list:
- **Browser or WASM claim:** none. Blocking before any browser claim. The compile check and digest check are autonomous.
- **First consumer and platform:** recommended as the headless runner on macOS arm64, libfuturo's evidence profile. Confirm at discussion (PROJECT.md: "recommend, confirm").
- **Committing any change to libfuturo or another sibling repo:** blocking-human (sibling-repo authority). Scratch spikes are autonomous. The owner's checkout is never edited.
- **Coprocessor firmware, per chip:** blocking-human, and out of the first profile.
- **Use of Nintendo test programs, even privately:** blocking-human. Never in source or public CI.
- **Physical hardware observation:** none planned; blocking-human.
- **Release:** trademark, license and visibility gate the first public release. If a gate blocks release, name its owner and next action (AGENTS.md).

Autonomous defaults, reversible, with a recorded recommendation: API/ABI policy (experimental, no promise); package format (relocatable prefix tarball); canonical command (`scripts/check.sh`); fixture assembler (ca65/ld65 pending intake); neutral internal identifiers; seeded power-on pattern recorded in every run; save-file format once SRAM is in scope; performance budget once a workload exists.

## Implications for Roadmap

The phase order below is a hypothesis, built from ARCHITECTURE's build order and FEATURES' slices. It starts with a runnable path and has no research-only phase. Names are placeholders for the roadmapper.

| Phase | Purpose | Exit evidence | Gates |
|---|---|---|---|
| 1 | Executable foundations and language tracer | Canonical check runs; an L0 diagnostic runs through the core, facade and a relocated C consumer; negative controls fail as required | Rustup acceptance; language decision at exit |
| 2 | 65C816 in isolation with cost accounting | SingleStepTests 65816 sample passes; its negative control fails; bus API and scheduler ADR recorded | SingleStepTests approval |
| 3 | S0 vertical slice | Diagnostic reports through WRAM and pixels; silent audio at correct sample counts; frame dump | cputest approval and font check (optional); frame boundary and SMP/DSP ratio decided |
| 4 | Headless runner and installed-artifact proof | Movie replay; separate outputs; relocated install passes; native and wasm32-wasip1 digests match | None beyond earlier gates |
| 5 | libfuturo adapter proof (scratch) | Byte-identical results through `lf_*` and the runner; refusal controls pass; gap list written | Public/private decision for the qualified route; any committed change is blocking |
| 6 | First playable scenario (A1 scope) | Castle replay with semantic game-state assertions and frame digests | Castle approval and asset audit; C5 resolved |
| 7 | APU: SPC700 and S-DSP (A2 scope) | SPC700 sample passes; DSP quirk programs pass; sample and signal assertions | IPL stance; spcasm and bass licence checks |
| 8 | Timing fidelity, profile breadth, measurement | Cycle-level DMA/HDMA and refresh tests; HiROM and SRAM profiles; equal-workload performance lane | CPU revision stance; save format; HiROM fixture |

### Phase details (hypothesis)

**Phase 1: Executable foundations and language tracer.** Rationale: the harness comes first, and the language gate needs evidence that only a runnable tracer produces.
- Delivers: the canonical `check` command, equal to the fast CI path; an original L0 diagnostic generated from source, with negative controls (no input, wrong input, impossible expectation); a run record and movie format with timestamped events; separate progress, video and audio outputs; a fixture ledger; a profile skeleton with a refusal path; the neutral-identifier decision.
- Tracer: gate 1 (the diagnostic runs through the core, the facade and a relocated C consumer on macOS arm64); gate 3 (allocation-failure injection through caller hooks on the create path); gate 4 (owner acceptance); gate 2a (the libfuturo Cargo build hook, scratch, trivial staticlib).
- Avoids: P10 (negative controls), P11 (no third-party fixtures), P6 (seed in the run record), P14 (timestamped events), P18 (provenance).

**Phase 2: 65C816 in isolation.** Rationale: the largest well-specified unit, with independent vectors. The bus API shape has to be fixed before PPU and DMA.
- Delivers: the 65C816 with per-access cost hooks; a flat test bus; a bus read API that returns (value, driven_mask); a seeded power-on pattern and a pattern-sweep lane; the scheduler ADR (Model B, with C10 resolved); a pinned deterministic SingleStepTests 65816 sample in the fast gate, and the full set in a scheduled lane.
- Evidence tier: L1. The vectors assume a flat 16 MB map, so they do not test SNES bus speeds or open bus.
- Avoids: P1 (ADR before PPU and DMA), P3 (open-bus API shape), P6.

**Phase 3: S0 vertical slice.** Rationale: the first end-to-end machine. ARCHITECTURE warns that an adapter built on a stub hides audio-count and geometry problems, so S0 has to be real before Phase 5.
- Delivers: LoROM, WRAM, bus decode, the H/V timeline with NMI and vblank, basic DMA, a minimal PPU (forced blank off, backdrop, one BG), two-pad ports with auto-poll, an SMP port stub that completes the IPL handshake (a labelled shortcut), silent stereo audio at the correct per-frame counts, and a raw frame dump with hash. A semantic PASS from gilyon cputest through a headless assertion, if its font and approval clear.
- Decisions landed here: the frame boundary (C3), via an auto-poll latch diagnostic; the SMP/DSP ratio, recorded in the profile. The ratio is needed now for audio counts even though the APU comes later (ARCHITECTURE open question 2). The input model (C4) and the power-on phase.
- Avoids: P2 (self-describing output), P14, P16 (PAL refused), P10.

**Phase 4: Headless runner and installed-artifact proof.** Rationale: this is the first real consumer and the boundary the owner will ship.
- Delivers: the headless runner (ROM read, movie playback, capture and hashing, assertions, exit code; placeholder name); a relocatable prefix tarball with a SHA-256 manifest; a C consumer built from a moved copy, with sanitizers; a required-test inventory with visible skips; a wasm32 compile check of the core inside `check` (not a new CI job); gate 5, native versus wasm32-wasip1 replay digests as a determinism control, not an accuracy claim.
- Verify packages and consumers only where they are in the claimed scope (AGENTS.md). The browser stays unclaimed.
- Avoids: P17 (cross-target digests), P10.

**Phase 5: libfuturo adapter proof (scratch, non-qualifying).** Rationale: ARCHITECTURE places this after S0, so contract gaps surface while changes are still cheap.
- Delivers: a scratch-clone profile (placeholder `superfriendo-snes-s0`) with one NTSC configuration; `LF_TIME_FRAME` at max 1 per call; `core_ticks_valid=0`; frame rate `0/0`; RGB24 at 256x224; S16 two-channel at 32000/1 with a per-call cap; one content span; SRAM only if C6 says so. Byte-identical results through `lf_*` and the runner; refusal controls; a gap list in which each item is marked "profile rule" or "contract change" and carries its trigger. This is gate 2b.
- Scope: a pass qualifies only this profile and ROM. It does not qualify a SNES route or any accuracy (EMULATOR-DNA, via ARCHITECTURE).
- Research flag: yes.

*Candidate first milestone: Phases 1-5.* It closes with a working harness, CPU sample vectors, S0 diagnostics, an installed artifact and a libfuturo gap list. It makes no playable or compatibility claim.

**Phase 6: First playable scenario (A1 scope).** Rationale: semantic game-state evidence needs PPU and interrupt correctness that S0 does not yet have.
- Delivers: BG modes 0-1, OBJ, scroll, CGRAM and VRAM, HDMA, NMI/IRQ, multiply and divide, auto-joypad. A Castle replay (NTSC rebuild; credits assets excluded and replaced, per the snes-rust audit), with semantic game-state assertions and frame digests.
- Entry conditions: Castle approval and asset audit; C5 resolved; the scheduler ADR in place; register writes timestamped (P5).
- Avoids: P4 (DMA/HDMA flags and revisions recorded in the profile), P5, P15, P10 ("it boots" is not enough).
- Research flag: yes.

**Phase 7: APU (A2 scope).** Rationale: the APU gates audio and any "playable" claim. The IPL decision is a rights gate, not an engineering one.
- Delivers: the SPC700 with cycle-visible execution; S-DSP voices, ADSR and GAIN, BRR, echo and FIR, noise, pitch modulation; an IPL per the owner's stance; the SingleStepTests spc700 sample; spctest (after an assembler licence check) or original SPC programs; DSP quirk programs with sample-level assertions; removal of the port stub.
- Avoids: P9 (key-on/off timing, echo wrap, EDL, ENDX, KOF initialisation), P6, P1.
- Research flag: yes.
- Parallel option: Phases 6 and 7 may run in parallel (ARCHITECTURE steps 5-6). Sequential is the default, because the IPL decision is open.

**Phase 8: Timing fidelity, profile breadth and measurement.** Rationale: each claim expands by named profile, and timing claims need the cycle-level behaviour deferred earlier.
- Delivers: cycle-level DMA/HDMA, DRAM refresh and IRQ/NMI edges; HiROM with an original fixture (no clean HiROM test was found); battery SRAM with a save format, power-cycle and wrong-size tests; authored expected-result notes for chosen undisbeliever tests (L3); the CPU revision stance written into the profile; a measured performance lane on identified equal workloads.
- Avoids: P4, P7 (copier headers, non-power-of-two sizes, ambiguous region), P8, P17.
- Research flag: yes.

**Later (not sequenced; each needs its own profile and evidence):** a native interactive host (pacing, device audio, resampling outside the core); a browser target only if promised, with Playwright; save states and rewind as a separate versioned artifact; a PAL profile with its own diagnostics; peripherals (mouse, multitap, Super Scope) with per-peripheral fixtures; coprocessors one chip at a time, with firmware rights and a demonstrated second-bus-master seam (P12); physical observation (blocking-human); the release gate.

### Phase ordering rationale

- Runnable from the start: Phase 1 produces an artifact, so no phase is research-only. The language gate runs inside Phase 1 rather than as a separate study.
- CPU before the machine: the CPU has the largest specified surface and the cheapest oracles. The bus API shape (cost and open bus) is still fixed in Phase 2, before anything depends on it.
- S0 before libfuturo: the adapter should not be built against a stub (ARCHITECTURE).
- libfuturo before PPU and APU: contract gaps are cheap now and expensive once more content depends on them.
- Rights, not code, gate Phases 6 and 7: the owner and fixture decisions are the critical path.
- Coprocessors last: each needs firmware rights and a second-bus-master seam. PITFALLS asks for that seam to be shown early (P12), so Phase 2 or 3 should check it.

### Research flags

Needs deeper research at planning time:
- **Phase 2:** the scheduler sync-point list; SNES bus speed classes (6/8/12 master clocks `[L]`); a second-bus-master stall model, which ARCHITECTURE does not cover (P12).
- **Phase 3:** auto-poll start versus CPU power-on phase (ares `[L]`); the frame boundary; the SMP/DSP ratio; the manual-versus-auto read diagnostic.
- **Phase 5:** libfuturo fit rows 2, 3, 5, 6, 13 and 14, from spike results; allocator hooks against the Rust global allocator (STACK gate 3).
- **Phase 6:** PPU mid-scanline latches (partly unknown, per Near 2020); HDMA revision behaviour; the Castle build toolchain (pcx2snes, ucon64, Tiled, ImageMagick); whether Castle needs the APU handshake.
- **Phase 7:** IPL fidelity and rights; the S-SMP CONTROL reset value; the DSP register delay list; spcasm, bass and asar licences.
- **Phase 8:** DMA/HDMA revision errata; DRAM refresh; PAL, if in scope; the HiROM fixture (none found).
- **Any coprocessor phase:** per-chip firmware, HLE or LLE, and second-bus-master timing.

Standard patterns (planning can skip research):
- Phase 1 harness, canonical command, negative controls and fixture ledger: libfuturo precedent `[LOCAL]`.
- Phase 4 relocatable prefix and consumer test: libfuturo precedent `[LOCAL]`; STACK `[HYPOTHESIS]`.
- ROM header detection and refusal (P7): standard, though the refusal tests must be designed up front.
- SRAM mechanics: standard once the save-format page is re-read (LOW to MEDIUM confidence).

### Early experiments that could change decisions (cheapest first)

1. **libfuturo Cargo build-hook spike** (scratch clone, trivial staticlib, relocated consumer, Darwin arm64). It is the most likely to flip the language to C17 (gate 2a). Autonomous; nothing is committed.
2. **Owner decision on rustup acceptance** (gate 4). Cheap to answer, and required before the tracer installs a toolchain.
3. **Castle Platformer boot trace:** does it perform the SPC700 handshake? This resolves C5 and decides whether the IPL moves forward.
4. **Auto-poll and frame-boundary diagnostic** in Phase 3: records which input the auto-poll latch captured. This resolves C3 and C4.
5. **Fixture intake checks:** gilyon `font.bin` provenance; spcasm, bass, asar and WLA-DX licences; OpenGameArt asset licences for Castle and NovaSquirrel (both returned 403 to the researchers). This resolves C8 and the cputest question.
6. **SMP/DSP ratio evidence:** needed for S0 sample counts. None has been found yet (ARCHITECTURE open question 2).

## Confidence Assessment

| Area | Confidence | Notes |
|---|---|---|
| Stack | MEDIUM | Versions VERIFIED or LOCAL. The language is a judgement (about 60/40), not a measurement. No Rust-vs-C performance data. Allocator-hook compatibility is reasoned, not proven (gate 3). |
| Features | MEDIUM-HIGH (as graded by FEATURES) | Licences HIGH where the LICENSE text was read. Several were not read: bass, spcasm, asar, WLA-DX and OpenGameArt art. Hardware statements are leads (MEDIUM at best). |
| Architecture | MEDIUM | libfuturo fit HIGH (read at `3af87f8`). SNES timing is `[L]` (single-source wiki and ares excerpts). The scheduler is `[H]`. Frame cadence and the SMP/DSP ratio are open. |
| Pitfalls | MEDIUM | Hardware behaviour is Primary (SNESdev), cross-checked for DMA and errata. Game lists are Secondary. Open bus rests on a single page. Naming and legal items are Secondary or Unverified. |
| **Overall** | **MEDIUM** | Not HIGH. No hardware-verified oracle exists, the language is a judgement, and several licences and the name are unverified. |

### Gaps to address

Gaps already covered by a conflict or an experiment are referenced rather than repeated.
- **Language gate evidence:** not yet produced; gate 3 is reasoned only. Handling: the Phase 1 tracer, and the owner decision at exit.
- **IPL behaviour beyond the upload protocol** (RAM state after boot, $F1 bits, $FFC0 readback) is not verified. The $F1 reset discrepancy is C15(b). Handling: primary-source and test-derived research before Phase 7.
- **Frame cadence and input timing** (C3, C4; ARCHITECTURE open questions 1 and 4): the exact NTSC cadence is unknown, because the short-line pattern may alternate. Do not declare `frame_rate` until it is measured. Handling: Phase 3.
- **SMP/DSP ratio:** the resonator was measured at 32000-32160 Hz `[L]`. Handling: choose and record one value per profile in Phase 3.
- **Power-on state:** no source read fixes the RAM pattern or the CPU/PPU/SMP phase on real hardware. ares ties joypad start to the CPU phase `[L]`. Handling: a seeded pattern and phase, recorded in every run.
- **Console revision stance** (P4, P16): which 5A22 and PPU revision behaviours the first claim includes. Handling: a profile field, decided by Phase 8.
- **Second-bus-master stall model** (P12): required by PITFALLS, absent from ARCHITECTURE. Handling: add it to the Phase 2 ADR.
- **Fixture rights:** gilyon `font.bin` (provenance unstated; it is a build input); spcasm (unverified; a third-party page suggests BSD-2-Clause, not confirmed at source); bass and bass-untech (no licence); WLA-DX and asar (NOASSERTION); OpenGameArt art (403 on fetch). Handling: intake checks, and reference-link where a licence is unclear.
- **SingleStepTests independence:** the 65816 generator is not stated, and spc700 is JSMoo-based. The vectors are semantic evidence, not hardware proof. Handling: say so in every claim that uses them.
- **Nintendo marks in project text:** no source describes Nintendo's position on "Super Nintendo" or "Super Famicom" in project descriptions. Handling: factual description only, with no logos or trade dress (P13), and counsel input.
- **HiROM fixture:** none found. Handling: an original diagnostic in Phase 8.
- **Stale reference:** the bsnes accuracy link in EMULATOR-DNA.md returns 404 (FEATURES headline 7). Not edited here. Handling: fix it the next time that file is touched.
- **Hardware claims in general:** every SNES hardware statement in these files is a lead or a community-wiki claim. Each must be re-derived from primary documentation and tests before a claim cites it.

## Sources

Aggregated from the four files. Accessed 2026-11-09 unless noted.

- **Local, HIGH where stated:** the libfuturo checkout at `/Users/jon/projects/libfuturo`, commit `3af87f8`, read-only (`include/libfuturo/libfuturo.h`, `docs/contract.md`, `docs/development.md`, the profile docs, `src/*.c`, `cmake/*Probe.cmake`, `CMakeLists.txt`). Project docs: `AGENTS.md`, `.planning/PROJECT.md`, `.planning/bootstrap/PROJECT-SEED.md`, `.planning/bootstrap/EMULATOR-DNA.md`. Local tools: CMake 4.4.3, Ninja, Apple clang 21.0.0, Homebrew LLVM 21.1.8, Node 26.10.0. Absent: `rustc`, `cargo`, `zig`, `emcc`, `wasmtime`.
- **Hardware leads (MEDIUM at best):** SNESdev wiki pages (Timing, Memory_map, ROM_header, DMA_registers, HDMA, Errata, Open_bus, S-SMP, S-DSP_registers, Booting_the_SPC700, Controller_reading, Tricky-to-emulate_games, Emulator_tests); fullsnes (partly read); Near (byuu), "Edge of Emulation" (2020-01-21); the byuu coprocessor post (2012-03-06); ares `sfc/cpu/timing.cpp` excerpts; libretro bsnes docs.
- **Fixture and tool licences (read per FEATURES):** gilyon/snes-tests (MIT); SingleStepTests/65816 and /spc700 (MIT); undisbeliever/snes-test-roms (zlib); absindx/SNES-TestRoms (BSL-1.0 general rule); undisbeliever castle_platformer, memory-game and 1gam-common (MIT); NovaSquirrel/snes-platformer-example; takahirox/snes-rust (MIT for its original diagnostics; its demos are all rights reserved); cc65 (zlib). Not verified: WLA-DX, asar, spcasm, bass.
- **No licence found:** PeterLemon/SNES; bbbradsmith/SNES_stuff (except dizworld, CC BY 4.0); the blargg and byuu test pages (snescentral mirror notice); the higan/snes-test-roms aggregate; the TASVideos accuracy page (results only, not an oracle).
- **Toolchain and versions (STACK):** Rust 1.99.1 and its platform-support page (nightly copy, VERIFIED-1); the Rustonomicon FFI chapter; CMake 4.4.5; Zig 0.17.1; Emscripten 7.0.0; wasi-sdk 34; cargo-nextest 0.9.151; cargo-fuzz 0.13.2; cargo-c 0.10.26; cbindgen 0.29.4; Corrosion 0.6.1; Playwright 1.65.0; WLA-DX 10.7; asar 1.91; criterion 0.8.2; divan 0.1.21.
- **Legal and naming (Secondary or Unverified):** Nintendo v. Tropic Haze settlement coverage (2024-03-04); SUPER FRIENDS search snippets (the Justia record returned 403); the Super ZSNES announcement (Notebookcheck, 2026-04-27; not an accuracy reference).

Not used as authority: any other emulator's timing numbers, API layout, thresholds, licence or active blocker (AGENTS.md).

---
*Research completed: 2026-11-09*
*Ready for roadmap: yes. Carry the seven blocking-human decisions as open. The phase order is a hypothesis.*
