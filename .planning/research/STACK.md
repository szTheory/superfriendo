# Stack Research

**Domain:** Deterministic SNES/Super Famicom emulator core, with a headless runner, installed-artifact tests, a libfuturo integration candidate and a possible browser target
**Researched:** 2026-11-09
**Scope:** Targeted. Only the open decisions that current evidence can change: implementation language, build system, first consumer/platform, package format, test tooling. The owner's bootstrap material is not re-surveyed. No license is chosen or implied.
**Overall confidence:** MEDIUM. Versions are well verified. The language recommendation is a judgement between two credible options and is labelled as such.

## How to read the labels

| Tag | Meaning |
|-----|---------|
| `[LOCAL]` | Observed on the owner's machine or read from the sibling repos during this research. HIGH. |
| `[VERIFIED]` | Version or fact cross-checked against two independent primary sources (official page plus release API/registry). HIGH to MEDIUM. |
| `[VERIFIED-1]` | One primary source only. MEDIUM. |
| `[HYPOTHESIS]` | Recommendation or inference that is not yet proven for Superfriendo. Treat as unaccepted until a tracer proves it. |

The confidence seam rates single-source web fetches as LOW. I only mark `[VERIFIED]` where I could cross-check a second primary source (GitHub/crates.io API, local tool output). No LOW-confidence item is presented as authoritative below.

## Headline recommendation

**Recommend, MEDIUM confidence (about 60/40 over C17): a Rust workspace for the machine core, with the C ABI as the only boundary other languages and libfuturo see.** Core crate is `no_std`, `#![forbid(unsafe_code)]`, zero third-party crates. A thin facade crate is the only place `unsafe` and `extern "C"` live. Build of record is Cargo; CMake appears only on the consumer side (installed-artifact test and any libfuturo adapter). One canonical command, `scripts/check.sh`, mirrors the fast CI path.

**Runner-up, and the right answer under conditions listed below: C17 + CMake + CTest**, exactly the shape of libfuturo, nesturbator and muhtari.

This is the least reversible choice in the stack (it is a rewrite to undo), it adds a toolchain the owner's machine does not have today, and it touches a sibling repo's build. It is therefore **`blocking-human`: owner confirms**, ideally after a tracer proves the five gate criteria in "Language decision" below. Everything else in this file is a reversible autonomous default.

## Recommended Stack

### Core Technologies

| Technology | Version | Purpose | Why Recommended | Tag |
|------------|---------|---------|-----------------|-----|
| Rust (stable, pinned) | 1.99.1 (2026-10-15), edition 2024 | Machine core, runner, C-ABI facade | Safe Rust with `forbid(unsafe_code)` removes undefined behaviour from the deterministic core, which is the main way a C core can silently stop being deterministic across compilers/targets. Exact toolchain pin via `rust-toolchain.toml` gives a stronger reproducibility story than "whatever Clang is installed". Tier 1 on aarch64-apple-darwin, x86_64 Linux and Windows MSVC. Tier 2 `wasm32-unknown-unknown` with no extra toolchain. | `[VERIFIED]` (Rust blog + platform-support page; nightly copy of the page, so tier table is `[VERIFIED-1]`) |
| Cargo workspace | bundled with Rust | Build of record for core, facade, runner | `cargo test`, `fmt`, `clippy`, `--locked` are built in and need no extra install. snes-rust uses the same shape with zero external crates. | `[VERIFIED]` |
| C ABI header (hand-written) | n/a | The one public boundary | The header owns the contract text (ownership, serialization, postconditions) the way `libfuturo.h` does. Layout is checked by a C test that compiles the header and compares `sizeof`/`offsetof` against Rust `size_of`/`offset_of!`. Avoids letting a generator define the contract. | `[HYPOTHESIS]` |
| CMake + CTest (consumer side only) | 4.4.5 current; 3.25 floor to match libfuturo | Installed-consumer test from a relocated prefix; libfuturo seam | libfuturo's required check already is CMake/CTest with relocated-prefix consumers. The installed-artifact test has to be a C consumer anyway to prove the C ABI. | `[VERIFIED]` (cmake.org + GitHub release 2026-10-27; local 4.4.3 `[LOCAL]`) |
| `scripts/check.sh` (bash) | n/a | Canonical local command = fast required CI path | Same pattern as libfuturo `scripts/check.sh` (identity record, required-result inventory). Cargo-only `xtask` is the alternative if Windows becomes a required host. | `[LOCAL]` pattern, `[HYPOTHESIS]` for this repo |

### Browser / portability target (design for it, do not promise it)

| Technology | Version | Purpose | Why Recommended | Tag |
|------------|---------|---------|-----------------|-----|
| `wasm32-unknown-unknown` | Rust Tier 2 | Browser-shaped build of the same core | Import-free `no_std` module plus a few exported functions and hand-written JS glue is enough. snes-rust does exactly this: dependency-free WASM adapter, no wasm-bindgen mentioned. | `[VERIFIED-1]` |
| `wasm32-wasip1` (runner build) | Rust Tier 2 | Run the headless runner under a WASM runtime | Lets CI compare native vs WASM replay digests. Cheap portability and determinism control. A WASM build is not browser qualification. | `[VERIFIED-1]` |
| Node (existing) or wasmtime | Node 26.10.0 `[LOCAL]`; wasmtime 50.0.1 (2026-10-29) | Run the WASM module headless | Node is already installed; wasmtime is the standalone alternative. | `[VERIFIED]` |
| Playwright | 1.65.0 (2026-11-05) | Real-browser smoke test | **Defer** until the owner promises a browser target. snes-rust runs Playwright/Chromium against a built page. | `[VERIFIED]` |

### Supporting Libraries (shipped code)

| Library | Version | Purpose | When to Use |
|---------|---------|---------|-------------|
| none (zero crates) | n/a | Core, facade, runner | Default. SHA-256, CRC, replay parsing, PRNG are small; copy with provenance and a test vector (libfuturo ships `src/sha256.c` as a pattern) rather than adding a crate. `[HYPOTHESIS]` |

### Development Tools

| Tool | Version | Purpose | Notes |
|------|---------|---------|-------|
| rustfmt, clippy (`-D warnings`) | with 1.99.1 | Format and lint | Required in fast path. `[VERIFIED]` pattern in snes-rust. |
| libtest `cargo test -- --list` | built in | Exact test inventory | Compare against a checked-in required list; fail on missing, `#[ignore]`d or renamed required tests. Zero extra dependency. `[HYPOTHESIS]` |
| cargo-nextest | 0.9.151 (2026-11-03) | Per-test isolation, JUnit, machine-readable lists | Optional. Add only if libtest inventory/skip detection proves insufficient. I could not verify its feature page this session. `[VERIFIED]` version only |
| cargo-fuzz | 0.13.2 (2026-06-09) | libFuzzer for ROM header, replay, snapshot parsers | Needs nightly; Unix only (macOS arm64 is Aarch64 Unix). Scheduled/release lane only. `[VERIFIED]` |
| Miri | nightly | UB check of the facade's `unsafe` | Scheduled lane; only the facade has `unsafe`. `[HYPOTHESIS]` |
| Apple Clang ASan/UBSan | Apple clang 21.0.0 `[LOCAL]` | Sanitize the C consumer and facade boundary | Libfuturo already does this for its consumers. |
| WLA-DX | 10.7 (2026-06-28) | Assemble original 65C816 and SPC700 diagnostics | Active (last push 2026-11-06). Build-time fixture tool only; pin version and hash; record fixture provenance. Alternatives: asar 1.91 (2024-03), ca65 V2.19 (2020 release, repo active, zlib). Tiny diagnostics can instead come from an in-repo byte generator, as nesturbator does. `[VERIFIED]` versions, `[HYPOTHESIS]` choice |
| cbindgen | 0.29.4 (2026-06-10) | Optional drift check of the hand-written header | Not the source of truth. `[VERIFIED]` |
| cargo-c | 0.10.26 (2026-10-11) | Optional `.a` + `.h` + `.pc` install layout | Docs found do not mention CMake config generation; a small hand-written `superfriendoConfig.cmake` (copy libfuturo's template with provenance) is likely still needed. `[VERIFIED]` version |
| lld or wasi-sdk | wasi-sdk 34 (2026-08-25); Homebrew `llvm@21` has the wasm32 target but no `wasm-ld` `[LOCAL]` | Only if a C core is chosen and targets WASM | Apple clang has no wasm32 target `[LOCAL]`. Emscripten 7.0.0 (2026-11-06) is the heavier alternative. `[VERIFIED]` |

## Language decision

### Options assessed

| Option | Credible? | Verdict |
|--------|-----------|---------|
| **Rust (stable)** | Yes | **Recommended (MEDIUM).** |
| **C17 + CMake** | Yes | **Runner-up; choose it if the gate criteria below fail.** Matches nesturbator/muhtari/libfuturo (all C + CMake, C17, `[LOCAL]`). |
| **C++20 + CMake** | Yes, but not recommended first | Highest-accuracy SNES emulators are C++ (bsnes C++17, ares C++20 with CMake >= 3.28, snes9x, Mesen2 C++ with C# UI). Brings larger UB surface, C++ ABI caution at the boundary, and requires enabling CXX in libfuturo (`LANGUAGES C` today). The strongest SNES-specific reason to pick it is a design that copies the bsnes/ares libco cooperative-thread scheduler, which I recommend against (see What NOT to Use). |
| **Zig** | Not now | Latest stable 0.17.1 (2026-11-02), dev 0.18.0-dev. Still pre-1.0 with no stated 1.0 date. The 0.17 notes list breaking language, std and build-system changes, removal of `@cImport` (deprecated in 0.16), and a ZLS break. A long-lived core would carry migration cost every release. Revisit after 1.0. |
| Go, Nim, D, Swift, others | No | GC or runtime in a deterministic core, weak C-ABI/WASM ergonomics, or no ecosystem advantage over the above. Not researched further. |

### Why Rust over C17 (and where that argument is weak)

1. **Determinism without UB.** "Deterministic portable core" is the headline requirement. In safe Rust the core cannot read uninitialised memory, alias illegally or hit signed-overflow UB. Hardware wraparound must be written as explicit `wrapping_*`/`overflowing_*`, and `overflow-checks = true` in the test profile turns accidental overflow into a failing test. In C the same guarantees come from discipline plus UBSan on every path. `[HYPOTHESIS]`
2. **`no_std` as an architecture fence.** A `#![no_std]` core cannot touch files, clocks, threads or std `HashMap` randomness, so the core/host separation in `AGENTS.md` is compiler-enforced rather than a review rule. `[HYPOTHESIS]`
3. **Prior art for the exact test strategy.** snes-rust (Rust, MIT, active 2026-11-02, 1.03 MB Rust) already combines a headless `snes-run` with frame digests and expectations, CSV replays, hash-pinned fixtures, a `wasm32-unknown-unknown` adapter with zero external crates, and a Playwright smoke test. It is early and experimental (no enhancement chips, no save states), so it proves feasibility of the strategy, not SNES completeness. `[VERIFIED-1]`
4. **WASM and cross-target digest checks are nearly free.** `rustup target add wasm32-unknown-unknown` is the only setup. A C core needs wasi-sdk/Emscripten/lld that this machine lacks. `[LOCAL]`
5. **Reproducible compiler.** One pinned compiler for every contributor and CI runner.

Weak points, stated plainly:

- **libfuturo friction (real, measurable).** libfuturo is `LANGUAGES C`, builds cores as static CMake targets fetched at a pinned commit (`nesturbator::nesturbator`) and wraps each in a C adapter, and its required check is Darwin/arm64 with Apple Clang and CMake only. `[LOCAL]` A Rust core means libfuturo's build must invoke Cargo (Corrosion 0.6.1, CMake >= 3.22, is the standard route; or consume a prebuilt staticlib + header). That is work in a sibling repo and needs separate authorization per `AGENTS.md`.
- **Allocator contract mismatch.** `lf_create_options` takes per-instance allocate/deallocate hooks, and libfuturo's tests inject allocation failure at every observed ordinal (`nesturbator_load_allocations`). `[LOCAL]` Rust's global allocator is process-wide and `Vec` growth aborts on OOM. Workable shapes: heap-free core state of known size, with ROM storage handed in by the facade via the hooks; or fallible allocation (`try_reserve`) only. Design this up front. `[HYPOTHESIS]`
- **Borrow checker versus a shared bus.** CPU, PPU, DMA and cartridge all mutate shared machine state. Use one `Machine` struct and pass `&mut` slices of it; avoid `Rc<RefCell<_>>` in hot paths. snes-rust shows it is feasible. `[HYPOTHESIS]`
- **No Rust toolchain is installed on this machine** (`rustc`/`cargo` absent, Homebrew LLVM 21 and Apple Clang present). rustup install is small, but note snes-rust's README documents a mixed Homebrew/rustup compiler mismatch on macOS; install via rustup only. `[LOCAL]` `[VERIFIED-1]`
- **Rust panics at the boundary.** A panic in a non-unwind `extern "C"` function aborts the process; unwinding into C is not allowed. Set `panic = "abort"` for the facade profile and document that a core bug is process-fatal. libfuturo already states cores are trusted in-process code without crash isolation. `[VERIFIED]` (Rustonomicon FFI)

### Gate: five criteria for the language tracer

Run these in the first executable-path phase before the language is treated as settled. If any of 1, 2 or 4 fail, switch to C17.

1. A tiny original diagnostic runs through core -> C facade -> relocated installed C consumer on macOS arm64 with the required result inventory passing.
2. A libfuturo adapter proof (new adapter + build hook in a scratch copy, not a committed change) builds and passes libfuturo's relocated-consumer check with Cargo in the required path, with no extra network fetch beyond a pinned, hash-checked source.
3. Allocation-failure injection through caller-supplied hooks works for create and load without aborting.
4. Owner accepts adding a pinned rustup toolchain to local and CI setup.
5. Native and `wasm32-wasip1` runner digests match for the same replay (a determinism control, not an accuracy claim).

### Choose C17 instead when

- The owner weights zero new toolchain and zero libfuturo build change above UB-free determinism.
- The libfuturo adapter proof shows the Cargo hook is not acceptable in its required check.
- The team wants to reuse sibling CMake/CTest machinery verbatim (`ExpectOracleFailure.cmake`, `ValidateRequiredResults.cmake` and similar) with no translation. Cost: heavier sanitizer/fuzz discipline, and a WASM toolchain (wasi-sdk 34 or lld) added later.

### What would change this recommendation

| Evidence | Effect |
|----------|--------|
| Gate criterion 1, 2 or 4 fails | Switch to C17. |
| Prototype shows measurable performance gap on an identified equal workload that bounds-check removal and layout work cannot close | Reconsider C/C++ for the hot loops only, behind the same C ABI. |
| Owner decides libfuturo adoption is the primary goal and wants the core inside libfuturo's source tree | C17. |
| Zig reaches 1.0 with a stable C-interop story | Reopen as a candidate. Not before. |
| Required Windows MSVC or Linux-only host constraints appear | No change for Rust (Tier 1); re-check cargo-fuzz (Unix only). |

## Build system and canonical command

| Item | Recommendation | Tag |
|------|----------------|-----|
| Build of record | Cargo workspace (`--locked`, committed `Cargo.lock`, `rust-toolchain.toml` pinned to an exact stable). | `[HYPOTHESIS]` |
| Consumer-side build | CMake >= 3.25 + CTest, building a C consumer against an installed prefix. Do not use Corrosion in Superfriendo's own build; only the libfuturo adapter proof may need it, and that is libfuturo's decision. | `[HYPOTHESIS]` |
| Canonical command | `scripts/check.sh`: fmt check, clippy `-D warnings`, `cargo test --workspace --locked`, build staticlib + header, install to a temp prefix, relocate it, build and run the C consumer with sanitizers, run the required-test inventory check, native-vs-WASM digest compare. Writes an identity record (source commit, toolchain versions, fixture and artifact hashes) like libfuturo's `build/check/verification-identity.txt`. | `[HYPOTHESIS]` modelled on `[LOCAL]` |
| CI | One job runs the same script. Add more jobs only for distinct failure classes (scheduled fuzz/Miri; later a browser job if promised). libfuturo's CI is manual-only behind a repo variable with a cost policy; the owner decides Superfriendo's. | `[LOCAL]` evidence, decision open |

## First consumer and platform

| Decision | Recommendation | Why | Class |
|----------|----------------|-----|-------|
| First consumer | Native headless runner (`superfriendo-run`) plus an installed C consumer. | Smallest real host that exercises load, logical input, bounded advance, raw video/audio and replay. Matches AGENTS.md and the DNA notes. | autonomous default, `[HYPOTHESIS]` |
| First platform | macOS arm64 (the owner's machine, libfuturo's evidence profile). Keep Linux x86_64 and Windows MSVC compile-clean via Tier 1 Rust targets, but claim only what CI runs. | Honest, matches existing evidence profile. | autonomous default |
| Browser | `no_std`/import-free core builds for `wasm32-unknown-unknown` in the fast path as a compile check, and a Node/wasmtime digest check. No Playwright or "browser support" claim until promised. | Cheap now, expensive to retrofit. AGENTS.md: browser CI only if promised. | owner confirms before any claim |
| Native GUI host | Out of scope for the stack decision. libfuturo has an AppKit consumer; SDL3 is only a later candidate (not researched here). | Host concerns stay outside the core. | defer |

## Package format

| Item | Recommendation | Tag |
|------|----------------|-----|
| First package | A relocatable install prefix tarball: `lib/libsuperfriendo.a`, `include/superfriendo/superfriendo.h`, `lib/cmake/superfriendo/superfriendoConfig.cmake`, the runner binary, NOTICE/provenance files, and a SHA-256 manifest. The installed-consumer test runs from a moved copy of this exact tarball. | `[HYPOTHESIS]` |
| Rust crate on crates.io | Do not publish initially. | `[HYPOTHESIS]` |
| `.pc` file | Optional (cargo-c can produce it). | `[HYPOTHESIS]` |
| WASM | `.wasm` plus a small JS loader, built from the same commit; not part of the first package unless a browser target is promised. | `[HYPOTHESIS]` |
| ABI promise | None initially, matching libfuturo's "experimental, no stable binary ABI". API/ABI version policy is an autonomous default tied to the first real consumer. | `[LOCAL]` precedent |

## Test tooling map

| Failure class | Tool | Lane | Tag |
|---------------|------|------|-----|
| Semantic unit and hardware-vector tests | `cargo test` (libtest), original/rights-cleared fixtures | fast required | `[VERIFIED]` pattern |
| Missing/skipped/renamed required tests | `cargo test -- --list` vs checked-in inventory; fail on `#[ignore]` in required set; negative control proving the check fails | fast required | `[HYPOTHESIS]` |
| Oracle that never fails | Deliberately wrong expected byte/pixel/sample controls (libfuturo and nesturbator both do this) | fast required | `[LOCAL]` pattern |
| C ABI layout, ownership, refusal, bounds, lifecycle | C consumer from relocated install prefix, ASan + UBSan | fast required | `[LOCAL]` pattern |
| Replay determinism and cross-target equality | Runner digests: native vs `wasm32-wasip1` under Node/wasmtime | fast or scheduled, measure first | `[HYPOTHESIS]` |
| Hash is repeatability only | Semantic guest assertions (register/memory result, diagnostic report) beside hashes | fast required | AGENTS.md |
| Parser robustness (ROM header, replay, snapshot) | cargo-fuzz (nightly), Miri for facade | scheduled | `[VERIFIED]` tools |
| Coverage gaps | `cargo llvm-cov` optional; do not use coverage as a quality proxy | optional | `[HYPOTHESIS]` |
| Performance | Runner `--bench` on identified equal workloads plus deterministic work counters; no criterion/divan at first (criterion 0.8.2; divan 0.1.21 last released 2025-04) | measured lane | `[VERIFIED]` versions |
| Real-browser behaviour | Playwright 1.65.0 | only if browser promised | `[VERIFIED]` version |

Fixture rule (all lanes): original or rights-cleared only. Generated bytes or WLA-DX-assembled source in repo, with source, tool version/hash, exact identity and license recorded. Commercial ROMs, saves and firmware stay out of source and public CI. The SNESdev emulator-tests index is a candidate list, not a redistribution grant.

## Installation

```bash
# Toolchain (rustup only; do not mix with Homebrew rust). Not yet installed locally.
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh
# repo pins the exact compiler through rust-toolchain.toml (channel = "1.99.1")
rustup target add wasm32-unknown-unknown wasm32-wasip1

# Already present locally: CMake 4.4.3, Ninja, Apple Clang 21, Node 26.10.0, Python 3.

# Optional dev tools, scheduled lanes only
cargo install cargo-fuzz        # needs nightly + C++ compiler
rustup toolchain install nightly --component miri
cargo install cargo-nextest --locked   # only if libtest inventory is insufficient

# Fixture assembler (pin by hash; build from source or release)
# WLA-DX v10.7 https://github.com/vhelin/wla-dx/releases/tag/v10.7
```

## Alternatives Considered

| Recommended | Alternative | When to Use Alternative |
|-------------|-------------|-------------------------|
| Rust core | C17 core | Gate criteria 1/2/4 fail, or libfuturo in-tree zero-toolchain integration outranks UB-free determinism. |
| Rust core | C++20 core | A team already fluent in bsnes/ares-style C++ and willing to carry ABI/UB discipline; hot loops that need template dispatch. Keep the C boundary. |
| Hand-written C header | cbindgen as source of truth | The header becomes large and drifts; then keep hand-written as canonical and use cbindgen only as a diff check. |
| Cargo workspace + thin CMake consumer | Corrosion inside Superfriendo's CMake | The project must build as a single CMake superbuild for an external consumer. Only then take on Corrosion 0.6.1. |
| libtest inventory | cargo-nextest | You need JUnit output, process-per-test isolation or flaky-test reports that libtest cannot give. |
| `wasm32-unknown-unknown` + hand-written glue | wasm-bindgen / Emscripten | A browser host needs rich JS bindings. Emscripten 7.0.0 is the route if a C core is chosen. |
| WLA-DX 10.7 | asar 1.91, ca65 V2.19, bass | A fixture's source already exists in that assembler and its license permits reuse. |

## What NOT to Use

| Avoid | Why | Use Instead |
|-------|-----|-------------|
| A bsnes/ares-style stackful cooperative-thread scheduler (libco) as the core scheduler | libco has context-switch ports for AArch64, POSIX setjmp and Windows fibers; I found no WebAssembly port, and WASM has no standard stackful coroutines (Asyncify/JSPI/future stack switching needed). It also makes whole-machine state capture and replay depend on switched stacks. This is `[VERIFIED-1]` for libco's port list and WASM limits, `[HYPOTHESIS]` for the design impact. | An explicit, serializable scheduler (timestamp catch-up or state-machine steps) whose full state is plain data. Architecture research should confirm. |
| Zig for the core (0.17.x) | Pre-1.0, breaking changes each release, `@cImport` removed in 0.17, ZLS broken on the new build system. | Revisit after 1.0. |
| Third-party crates in the shipped core, runner or facade by default | AGENTS.md prefers a flat tree; every crate adds supply-chain, MSRV and license review. `proptest` 1.12.0 pulls a sizeable tree. | Small copied helpers with provenance; deterministic in-tree seeded generators for vectors. |
| Rust `std` `HashMap` or system time/RNG in the machine | Randomised hashing and wall clock break determinism. | `no_std` core; `BTreeMap` or arrays. |
| Global allocator reliance in the core | Conflicts with per-instance allocator hooks and allocation-failure tests. | Caller-supplied storage or fallible allocation through the facade. |
| `panic = "unwind"` across `extern "C"` | Unwinding through a non-unwind C ABI is not allowed; foreign exceptions into Rust are UB. | `panic = "abort"`; document core bugs as process-fatal; validate at the boundary. |
| Homebrew `rust` mixed with rustup | Compiler mismatch is a documented macOS hazard in snes-rust. | rustup only, pinned by `rust-toolchain.toml`. |
| Corrosion/cargo-c as a build requirement of the first slice | Extra tools before a real consumer needs them. | Plain `cargo build` plus a hand-written CMake config; add when a consumer needs it. |
| Wall-clock benchmarks as a PR gate | Noisy. | Deterministic work counters on equal workloads; timing in the measured lane. |
| Copying code, tables or license terms from bsnes, ares, snes9x, Mesen2/MesenCE or snes-rust | Out of scope per PROJECT.md. Mesen2 is GPL-3.0 and archived (2026-06-04; successor MesenCE at nesdev-org); bsnes/ares/snes9x licenses were not established here (API reported none). | Read for facts and test ideas only; derive from primary documentation and original tests. |
| Mesen2-style managed-language UI coupled to the core | Mesen2 is C++ core + C# UI via an interop DLL. A host concern, not a core one. | Keep UI out of the core stack decision. |

## Stack Patterns by Variant

**If the owner confirms Rust:**
- Crates (names are placeholders): `superfriendo-core` (`no_std`, `forbid(unsafe_code)`), `superfriendo-capi` (staticlib + rlib, only `unsafe`), `superfriendo-run` (std, headless runner: replay, digests, `--bench`).
- Profile: `panic = "abort"` for facade and runner, `overflow-checks = true` for test.
- CI/fast path invokes only `scripts/check.sh`.

**If the owner chooses C17:**
- Mirror libfuturo: C17, CMake >= 3.25, CTest, `ExpectOracleFailure`-style negative controls, relocated-prefix consumer; core as a static CMake target so a libfuturo adapter is a copy of `nesturbator_adapter.c` shape.
- Add UBSan/ASan to every test target, libFuzzer in the scheduled lane, and plan wasi-sdk 34 or lld for the WASM check.

**If libfuturo integration is attempted early:**
- Build a small adapter proof against `lf_*` and record concrete gaps; do not extend the contract speculatively. Known first-glance mismatches to test (not conclusions): a 32-bit button mask holds two standard pads (12 buttons each) but not other peripherals; video is a fixed `video_width/height` per profile, which may conflict with SNES hi-res/interlace modes; the contract has `LF_TIME_FRAME` granularity and input sampled at advance start, which may be coarser than needed for mid-frame input timing; one content byte span. All `[LOCAL]` facts about libfuturo; the SNES implications are `[HYPOTHESIS]`.

**If a browser target is later promised:**
- Add Playwright 1.65.0 against a built page, exercise the real event loop and storage (a WASM build alone proves none of that), and keep the machine step bounded so the host can yield.

## Version Compatibility

| Package A | Compatible With | Notes |
|-----------|-----------------|-------|
| Rust 1.99.1 edition 2024 | cargo-c 0.10.26 (built against cargo 0.100.0), cbindgen 0.29.4, cargo-fuzz 0.13.2 | Dev tools track a recent stable; pin the toolchain, install tools with `--locked`. Re-check on each Rust bump. `[VERIFIED-1]` |
| Edition 2024 | MSRV-aware resolver (resolver 3 implied) | Cargo prefers dependency versions compatible with `rust-version`; moot with zero crates. Secondary sources only. `[VERIFIED-1]` |
| CMake 4.4.5 | libfuturo `cmake_minimum_required 3.25`, ares 3.28...4.1, Corrosion 0.6 needs >= 3.22 | Local 4.4.3 is fine. |
| Emscripten 7.0.0 / wasi-sdk 34 | LLVM 23.x line (wasi-sdk 34 pre-release notes say LLVM 23; final not confirmed) | Only needed on a C-core path. `[VERIFIED-1]` |
| Apple Clang 21.0.0 | no wasm32 target | Use wasi-sdk/lld/Emscripten for C-to-WASM. `[LOCAL]` |

## Existing public SNES emulators: only what informs the choice

| Project | Language / build | Takeaway |
|---------|------------------|----------|
| bsnes (bsnes-emu) | C++17 (C11 for some), GNUmakefile; bundles `nall`, `libco`, `hiro`, `ruby`. Active (push 2026-10-07). | Mature accuracy lineage is C++ with a custom stdlib and cooperative threads. Informs the scheduler warning above, not a reason to copy. `[VERIFIED]` |
| ares | C++20, C17, CMake >= 3.28...4.1, `deps.json`, `thirdparty`. Active (push 2026-11-09). | CMake presets and a `tests` directory exist; I did not verify its test approach. `[VERIFIED]` |
| snes9x | C/C++, many build systems (CMake, Meson, autotools, MSVC, GNUmakefile) and libretro incl. Emscripten. | Multi-build-system sprawl is a maintenance cost to avoid. `[VERIFIED-1]` |
| Mesen2 | C++ core + C# UI (`InteropDLL`), makefile/.NET builds; repo archived 2026-06-04, MesenCE continues. | Core-plus-managed-UI split; archived upstream is a supply risk for anyone depending on it. `[VERIFIED]` |
| snes-rust | Rust workspace, zero external crates, `wasm32-unknown-unknown`, Playwright, Python fixture tools needing make/C compilers and cc65/ca65, spcasm needs Rust 1.99+. MIT. Early/experimental. | Best evidence that the recommended test strategy and language work together. Not a qualification of Superfriendo. `[VERIFIED-1]` |

## Open decisions and their class

| Decision | Recommendation here | Class | Reversibility |
|----------|--------------------|-------|---------------|
| Implementation language | Rust (MEDIUM), C17 runner-up | **blocking-human** (cost, toolchain, sibling-repo build) | Low: rewrite to undo. Confirm after tracer. |
| Build of record | Cargo + thin CMake consumer | autonomous default once language confirmed | Medium |
| Canonical local command | `scripts/check.sh` | autonomous default | High |
| First consumer/platform | Native headless runner on macOS arm64; WASM compile + digest check only | recommend, confirm at discussion | High |
| Browser claim | None yet | **blocking-human** before any public claim | High |
| Package format | Relocatable prefix tarball | autonomous default after first consumer | High |
| API/ABI policy | Experimental, no ABI promise | autonomous default | High |
| libfuturo build hook for a Rust core | Prove in scratch; commit only with authorization | **blocking-human** (sibling repo authority) | Medium |
| Fixture assembler | WLA-DX 10.7 pinned, or in-repo byte generator | autonomous default; per-fixture rights remain blocking-human | High |
| License, repo visibility, trademark | Not addressed; no recommendation | **blocking-human** | n/a |

## Gaps to Address

- No measurement yet: Rust vs C performance on an SNES workload is unknown; do not decide on speed. Measure on identified equal workloads after correctness exists.
- libfuturo allocator-hook compatibility with a Rust core is reasoned, not proven (gate criterion 3).
- nextest feature details, Rust edition/MSRV defaults, wasi-sdk 34's bundled LLVM, and the exact ares/bsnes/snes9x licenses were not verified.
- Fixture-tool licensing (WLA-DX, asar, ca65 output and tool terms) needs a per-tool check before any is relied on in public CI.
- Architecture research should settle the scheduler design (catch-up vs stepped) since it interacts with snapshot/replay and WASM.

## Sources

- Rust release list, https://blog.rust-lang.org/releases/ : 1.99.1 (2026-10-15), 1.99.0, 1.98.x; Edition 2024 shipped in 1.85. `[VERIFIED-1]`
- Rust platform support (nightly copy), https://doc.rust-lang.org/nightly/rustc/platform-support.html : tiers for aarch64-apple-darwin, wasm32 targets, `wasm32v1-none`. `[VERIFIED-1]`
- Rustonomicon FFI, https://doc.rust-lang.org/nomicon/ffi.html : panic across `extern "C"` aborts; `C-unwind`; `repr(C)`; opaque types. `[VERIFIED]`
- Zig downloads, https://ziglang.org/download/ and 0.17.0 release notes, https://ziglang.org/download/0.17.0/release-notes.html : stable 0.17.1 (2026-11-02), 0.18.0-dev, breaking changes, `@cImport` removed, 1.0 "still on the roadmap". `[VERIFIED]` (last ~8 KB of the notes unread)
- CMake, https://cmake.org/download/ and GitHub API: 4.4.5 (2026-10-27). `[VERIFIED]`
- Emscripten 7.0.0 via emsdk `emscripten-releases-tags.json` and GitHub release (2026-11-06); wasi-sdk 34 (2026-08-25); LLVM 23.1.5 (2026-11-03). `[VERIFIED]`
- GitHub/crates.io API, 2026-11-09: wasmtime 50.0.1, cargo-nextest 0.9.151, cargo-c 0.10.26, cbindgen 0.29.4, cargo-fuzz 0.13.2, Corrosion 0.6.1, Playwright 1.65.0, proptest 1.12.0, criterion 0.8.2, divan 0.1.21, WLA-DX 10.7, asar 1.91, cc65 V2.19, Ninja 1.13.2. `[VERIFIED]`
- cargo-fuzz README (nightly, Unix x86-64/Aarch64 only); cargo-c README; Corrosion README. `[VERIFIED-1]`
- GitHub repo metadata and language stats (2026-11-09) for bsnes-emu/bsnes, ares-emulator/ares, snes9xgit/snes9x, SourMesen/Mesen2, nesdev-org/MesenCE, takahirox/snes-rust; raw ares `CMakeLists.txt` and bsnes `GNUmakefile` (C++20 / C++17 flags). `[VERIFIED]`
- snes-rust README, https://github.com/takahirox/snes-rust : workspace, `snes-run`, replays, Playwright, fixture policy. `[VERIFIED-1]`
- libco design reference, https://github.com/higan-emu/libco and web search on WASM stack switching (no WASM port found; inference flagged). `[VERIFIED-1]`/`[HYPOTHESIS]`
- Local files read: `/Users/jon/projects/libfuturo/{README.md,CMakeLists.txt,include/libfuturo/libfuturo.h,docs/contract.md,docs/development.md,docs/nesturbator-seams.md,src/libfuturo_internal.h,scripts/check.sh,docs/research/upstream-2026-10-31/02-contract-and-runtime.md}`; sibling repos `nesturbator` and `muhtari` (C + CMake, C17). `[LOCAL]`
- Local tool survey (2026-11-09): CMake 4.4.3, Ninja, Apple clang 21.0.0, Homebrew LLVM 21.1.8 (wasm32 target, no wasm-ld), Node 26.10.0; `rustc`, `cargo`, `zig`, `emcc`, `wasmtime` absent. `[LOCAL]`

---
*Stack research for: deterministic SNES/Super Famicom emulator core (Superfriendo)*
*Researched: 2026-11-09*
