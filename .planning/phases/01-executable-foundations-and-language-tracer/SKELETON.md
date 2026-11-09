# Walking Skeleton — Superfriendo

**Phase:** 1
**Generated:** 2026-11-09

Adapted for an emulator harness: there is no web route, database, UI or deployment. The skeleton layers are the canonical command, the generated original diagnostic, the host-free core, the C-callable facade, the installed and moved package, the relocated C consumer, and the run records.

## Capability Proven End-to-End

One command, `scripts/check.sh --lane required`, builds a generated original L0 diagnostic (`diag-l0`, a non-SNES toy machine), runs it through the host-free core and the C facade, installs and then MOVES the package, builds a sanitized C consumer from the moved copy, replays a timestamped input recording from a seeded fresh state, asserts hand-derived progress, video and audio results, proves its negative controls fail for the right reason, and writes an identity record that binds the results to the exact tree, build, fixtures and profile (plan 01-04 tracer: content, core, facade, moved prefix and consumer smoke; plan 01-05 adds the recording replay; completed by plans 01-06..01-12).

## Architectural Decisions

| Decision | Choice | Rationale |
|---|---|---|
| Canonical command | `scripts/check.sh` (bash 3.2, `#!/bin/bash`), lanes, `checks/inventory.tsv` as the single inventory; runner writes all records (D-09, D-10) | Survives a broken build, language-neutral, no extra tools on stock macOS |
| Negative controls | Inside each inventory row; pass only on exit 1 plus `FAIL-REASON: TOKEN` (D-11); runner self-test drives the real entry point (D-12) | A control that fails for the wrong reason proves nothing |
| Neutral identifier prefix | Owner-chosen at plan 01-01 (default `xkq`); every symbol, magic, extension and domain string derives from `docs/identifiers.tsv` (D-28) | Chosen before any identifier exists; never embeds the working name |
| Core | Host-free, no heap, fixed-size all-zero-valid state, in-place init; checked on plain objects (imports, sections, opcodes, two object formats, wasm32 MVP object with `llvm-nm -u` empty per D-08), init writes every field and a poison probe build proves it with mutation controls (D-07, D-30..D-33) | COR-01 enforced by inspection, not convention |
| Facade | Experimental C header, 8 entry points (D-34 surface with owner-acknowledged amendments AMD-01 profile id at create and AMD-02 seed at load, `docs/decisions/phase1-deviations.md`), required caller allocator hooks (size on free), copy-out outputs, static refusal ids, behavioural contract in comments; no ABI promise (D-34..D-37) | Smallest boundary a real consumer exercises; identifiers deferred per PKG-03 |
| Consumer / oracle | Relocated C consumer parses recordings (strict refusal), hashes three separate streams, runs semantic assertions first; the core never grades itself (D-18, D-19) | Cross-language oracle for the tracer |
| Input recording | ASCII `XKQR 1` grammar: fixed header keys including required seed, timestamped events in the profile's time unit; frames are a profile rule (D-18) | Phase 3 can declare `master_clock` with no format change |
| Fixtures and rights | Generated build-only content, `fixtures/LEDGER.tsv` bidirectional, rights tripwire with runtime controls, third-party rows disabled (D-17, D-25..D-27) | No binary without a ledger row and byte-reproducible regeneration |
| Claims | `claims/*.claim` key=value, rungs L0..L6 as evidence kinds, structural claim-check plus lexical lint, profile skeleton with G4 structural stop (D-38..D-42) | Every claim names profile, rung and not-tested list |
| Identity | `build/check/run-identity.txt`, sorted key=value, tree hash from working-tree bytes, build_id compiled into the consumer, byte-identical across runs (D-23, D-24) | Stale or foreign artifacts cannot satisfy a check |
| Build of record | CMake 3.25+ for library install/export and the consumer; C17 skeleton in `c/`, Rust skeleton in `rs/` (Cargo, after G1) behind `XKQ_CORE_IMPL` (every Rust invocation resolves the pinned toolchain through `scripts/lib/rust-env.sh` and writes cargo output only to an absolute target dir under build output, never `rs/target`); the dual-core period is a recorded, time-boxed exception that ends when the loser is deleted at G2 (plan 01-17) (D-01, D-02) | Language-neutral pieces kept regardless of the G2 outcome |
| Directory layout | `scripts/` (runner, generator, libs), `checks/` (one script per registered row), `include/xkq/`, `c/{core,facade}/`, `rs/{core,facade}/`, `consumer/`, `cmake/`, `fixtures/`, `claims/`, `profiles/`, `docs/{adr,decisions}/`, `tests/lint/`, `build/` ignored | Claude's discretion per CONTEXT |
| Platform | macOS arm64, Apple clang 21, CMake 4.4, Homebrew llvm@21 for ELF/wasm object checks; no network inside the check | Owner's machine; claims cover only what runs here |

## Stack Touched in Phase 1

- [ ] Project scaffold: canonical command, inventory, self-test, compat and inventory lint (plan 01-03)
- [ ] Original content generated from in-repo source and ledgered (plans 01-04, 01-10)
- [ ] Host-free core plus C facade built, installed and moved, relocated consumer smoke (plan 01-04)
- [ ] Relocated sanitized consumer replays a recording and asserts semantic results plus three digests (plans 01-05, 01-06)
- [ ] Negative controls, refusal atomicity, allocation-failure injection, lifecycle contract (plans 01-07, 01-08)
- [ ] Core purity enforcement with mutation controls (plan 01-09)
- [ ] Rights, ledger, claims, names, identity records (plans 01-10..01-12)
- [ ] Language tracer evidence and owner gate G2 (plans 01-02, 01-13..01-17)

## Out of Scope (Deferred to Later Slices)

- Any CPU, SNES memory map, LoROM parsing, PPU, APU or master-clock scheduler (Phases 2-3)
- Native-vs-wasm digest equality, packaging tarball and SHA-256 manifest, hosted CI (Phase 4; G5)
- libfuturo adapter behaviour (Phase 5; Phase 1 runs only the gate 2a build-hook spike in a scratch clone)
- API/ABI version, behaviour revision, content identity, profile query, state/save format (PKG-03, deferred by D-37)
- Fuzz and Miri lanes (planned rows only), runner self-mutation residual, SLSA/SBOM/REUSE tooling
- Porting `scripts/check.sh` into the chosen language

## Subsequent Slice Plan

- Phase 2: 65C816 instruction execution with per-access cost against pinned vectors, using the confirmed language, the same facade rules, recording format and seed policy slot
- Phase 3: real LoROM diagnostic on the whole-machine slice replaces `diag-l0` content; its loader refuses the `diag-l0` magic; frame descriptors and the control triplet carry over
- Phase 4: headless runner and relocatable package reuse the consumer, contract and install/relocate scaffolding
- Phase 5: scratch libfuturo adapter reuses the allocator-hook notes and gate 2a findings
