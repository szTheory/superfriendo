---
phase: 01-executable-foundations-and-language-tracer
plan: 14
subsystem: rust-tracer
tags: [rust, toolchain, rustup, cargo, cmake, no_std, c-abi, tracer, language-decision, g1]

requires:
  - phase: 01-executable-foundations-and-language-tracer
    provides: G1 record and bootstrap script (01-02), C17 skeleton, header and relocated consumer (01-04), poison differential (01-07), identity record (01-12), language record and measure-tracer (01-13)
provides:
  - Pinned Rust 1.99.1 toolchain in the git-ignored .toolchain/, acquired only through scripts/bootstrap-rust.sh, with measured download, unpacked size and install time
  - scripts/lib/rust-env.sh, the one sourced helper that resolves the pinned toolchain from any cwd
  - tracer-rust row rust-toolchain (checks/rust-toolchain.sh) and identity keys tool.rustc, tool.cargo, toolchain_manifest_sha256
  - Rust workspace rs/ (xkq-core, xkq-facade) behind the unchanged header, and CMake option XKQ_CORE_IMPL=c|rust
affects: [01-15, 01-16, 01-17]

tech-stack:
  added: ["rustc and cargo 1.99.1, clippy, rustfmt, target wasm32v1-none (repo-local, hash-pinned, G1)"]
  patterns:
    - "One sourced helper owns the toolchain environment; every Rust invocation sources it and sets an absolute CARGO_TARGET_DIR outside rs/"
    - "A hand-written xkqConfig.cmake for the Rust path, because CMake cannot export an externally built archive"
    - "All unsafe confined to the facade; the core is no_std, forbid(unsafe_code), no dependencies"

key-files:
  created:
    - scripts/lib/rust-env.sh
    - checks/rust-toolchain.sh
    - rs/Cargo.toml
    - rs/Cargo.lock
    - rs/core/Cargo.toml
    - rs/core/src/lib.rs
    - rs/core/tests/diag_l0.rs
    - rs/facade/Cargo.toml
    - rs/facade/src/lib.rs
  modified:
    - scripts/check.sh
    - scripts/lib/identity.sh
    - checks/inventory.tsv
    - checks/build-relocate.sh
    - CMakeLists.txt
    - docs/checks.md
    - .planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md

key-decisions:
  - "The rust_eh_personality stub is exported with export_name, not no_mangle, so the eight no_mangle exports stay exactly the header's entry points; it is gated cfg(not(test)) and recorded as a tracer finding"
  - "Core unit tests live in rs/core/tests/ (outside src/) so the pre-registered LOC method counts shipped code on both columns"
  - "STATE.md and ROADMAP.md were not modified by this executor; the orchestrator reconciles them (as for plan 01-13)"

patterns-established:
  - "Rust cells of LANGUAGE-DECISION.md (c) get measured facts only; criteria cells and the verdict stay pending for plans 01-15 and 01-16"

requirements-completed: []

duration: ~50min
completed: 2026-11-09
status: complete
actuals:
  tokens: 70000
  tasks: 2
  commits: 2
commits: 2
plan_head_before: 83e2e18123c36da45bd5fc87b3b6a45ab6da1944
plan_head_after: ec329d60d474d81c6eef78a0dd76efb754ee3bd0
---

# Phase 1 Plan 14: Rust toolchain and Rust skeleton Summary

**The pinned Rust 1.99.1 toolchain is acquired and measured through the hash-pinned bootstrap, and a no_std Rust core plus a C ABI facade pass the same relocated, sanitized consumer and all 20 hand-derived replay assertions with the header and consumer untouched; no language is chosen (gate G2 is plan 01-17).**

## Accomplishments

### Task 1: toolchain acquisition and gating (commit 18ebb8b)

- `scripts/bootstrap-rust.sh` ran once under the G1 acceptance (no Homebrew, no sudo, no PATH or profile change). Both pinned sha256 values verified (rustup-init, channel manifest). `rustc 1.99.1 (58cf8f9c3 2026-10-13)`, `cargo 1.99.1 (5f94df478 2026-08-27)`, clippy, rustfmt and `wasm32v1-none` are in `.toolchain/`.
- Measured facts (written into the Rust cells of the (c) toolchain rows):
  - Download: 120.0 MB decimal (114.4 MiB). Components, xz sizes from the pinned manifest URLs: rustc 50.73, cargo 8.95, rust-std host 30.71, rust-std wasm32v1-none 12.96, clippy 2.81, rustfmt 1.51 (sum 107.66 MB, matches the G1 record's planned 107.7 MB), plus rustup-init 11.41 and the manifest 0.94. Any rustup-internal re-fetch is not counted.
  - Unpacked: `du -sk .toolchain` = 558884 KiB = 545.8 MiB (rustup/ 535664, cargo/ 11152, dl/ 12068 KiB).
  - Install: 19.5 s wall for the whole bootstrap script, one sample, load average 14.1 at the start and 11.1 at the end (machine load 7 to 14 all session).
- `scripts/lib/rust-env.sh` (sourced, bash 3.2, silent on success): REPO from its own location, absolute `RUSTUP_HOME`/`CARGO_HOME` under `.toolchain/`, absolute `.toolchain/cargo/bin` first on PATH, `RUSTUP_TOOLCHAIN` read with awk from `rs/rust-toolchain.toml`, `RUSTUP_AUTO_INSTALL=0`, `CARGO_TARGET_DIR` defaulting to `build/cargo-target` and refused (exit 2, `rust-env: CARGO_TARGET_DIR must be absolute and outside rs/`) when relative or under `rs/`. Verified: `env -i HOME=$HOME PATH=/usr/bin:/bin /bin/bash -c 'cd /tmp && . scripts/lib/rust-env.sh && rustc --version'` prints `rustc 1.99.1`.
- `checks/rust-toolchain.sh` pins the absolute resolution path, `rustc 1.99.1` and `cargo 1.99.1`, clippy-driver, rustfmt and `wasm32v1-none`; absent toolchain exits 2 printing `run: /bin/bash scripts/bootstrap-rust.sh` (verified in a toolchain-less copy); `--control` expects `1.0.0` and exits 1 with `FAIL-REASON: rust.version`. Registered as row `rust-toolchain`, lane `tracer-rust`, never in the required lane. `scripts/check.sh --lane tracer-rust` passed 1/1 with its control.
- `scripts/check.sh` exports `RUSTUP_AUTO_INSTALL=0` and, when `.toolchain/` exists, sources the helper with `CARGO_TARGET_DIR=OUT/work/cargo-target` (4 lines added, file is 190 lines). `identity_write` adds `tool.rustc`, `tool.cargo` and `toolchain_manifest_sha256` (from the G1 record) only when `.toolchain/` exists; the run identity now shows `rustc 1.99.1`, `cargo 1.99.1` and `fb152be8...463`. `docs/checks.md` documents the three keys and the scope text for edge E-06.

### Task 2: Rust core, facade and CMake path (commit ec329d6)

- `rs/Cargo.toml`: workspace of `core` and `facade`, resolver 3, edition 2024, `panic = "abort"` and `overflow-checks = true` in dev and release, no dependencies, `rs/Cargo.lock` committed.
- `rs/core` (`xkq-core`): `#![cfg_attr(not(test), no_std)]`, `#![forbid(unsafe_code)]`, no alloc, no dependencies, no build.rs. `L0` is a `repr(C)` all-zero-valid state of fixed-width integers; `init(&mut self)` writes every field itself (the one `poison-probe-field` marker is on the `latch_xor` assignment); `wrapping_*`/`rotate_left` wherever the C core wraps; validation returns a `Refusal` enum whose `id()` gives the static ids; splitmix64 power-on, queue, advance, video and audio writes follow the C core step for step. An unloaded state's `advance` is a no-op (the C core would divide by zero).
- `rs/facade` (`xkq-facade`, `crate-type = ["staticlib"]`): `#![no_std]`, `#[panic_handler]` under `cfg(not(test))` that calls libc `abort`, the eight header entry points with `#[unsafe(no_mangle)]` and a `// SAFETY:` note each (unique within libxkq.a, matches the header), `repr(C)` mirrors of the header structs, allocation only through the caller's hooks (`ptr::write_bytes` zeroing skipped only under cargo feature `poison-probe`, then in-place `init`), content copy through a second hook call, swap after copy, a compile-time assert that the machine alignment is at most 16. Every unsafe block has a `// SAFETY:` comment.
- `CMakeLists.txt`: cache option `XKQ_CORE_IMPL` (`c` default, `rust`). The rust path fails configure with `FATAL_ERROR` unless `RUSTUP_HOME`, `CARGO_HOME` (absolute) and `RUSTUP_TOOLCHAIN` are in the environment, runs the absolute `$CARGO_HOME/bin/cargo build --locked --offline --release -p xkq-facade --target-dir BINDIR/cargo --manifest-path SRC/rs/Cargo.toml` (plus `--features poison-probe` when `XKQ_POISON_PROBE=ON`) under `cmake -E env`, copies the archive to `BINDIR/rust/libxkq.a`, and installs it with the unchanged header and a hand-written `xkqConfig.cmake`. **Rust path size for the gate 2a comparison: 29 lines between the BEGIN/END markers (25 non-blank non-comment), plus 6 lines for the option and its validation and the `else()`/`endif()` split of the C path.**
- `checks/build-relocate.sh` passes `-DXKQ_CORE_IMPL=${XKQ_CORE_IMPL:-c}` and on the rust path sets `CARGO_TARGET_DIR` to `CHECK_OUT/cargo-target` and sources the helper.
- Results with `XKQ_CORE_IMPL=rust` (CHECK_OUT=build/rust-work): relocated-prefix build and ASan+UBSan smoke pass; `l0-replay` prints 20 `ASSERT-OK` lines (one per assert line of `expect-good.txt`) and the three digest lines; `poison-differential` gives identical digest triples for fills 00, a5, 5a and its control (the Rust marker line planted out of a copy) fails with `poison.diverged`. Bonus runs against the same Rust build, not required by the plan: `consumer-ctest` (36 tests match the inventory, none skipped), `refusal-twin` (8 cases), `alloc-injection` (1 create and 1 load ordinal failed cleanly, live bytes back to baseline), `seed-determinism`, `l0-controls` (6 variants). The three digests were byte-identical to the C17 build's digests when compared by hand; the formal row is plan 01-15's.
- `scripts/check.sh --lane required` still ends `CHECK RESULT: PASS (26/26 required, 26 controls, lane=required)` after each task. `git status --porcelain --ignored -- rs/target` is empty and `rs/target` does not exist.

## Tracer findings (for the language record, plans 01-15 and 01-16)

- **Consumer and header edits needed: 0.** `git diff --stat HEAD~2 -- consumer include` is empty. The consumer built and passed unchanged (Pitfall 14: no finding).
- **Linking a no_std Rust staticlib into a C consumer needs one extra runtime symbol on stable.** The first link failed with `Undefined symbols: _rust_eh_personality` referenced from the precompiled `core` object that any panic path (the mandatory overflow and bounds checks) pulls in; `panic = "abort"` does not remove it because `core` itself is prebuilt with unwinding. Stable Rust has no `eh_personality` lang item, so the facade exports a do-nothing `rust_eh_personality`. This is a Rust-specific cost with no C17 equivalent.
- **Non-prefixed symbols:** the plain `libxkq.a` has 8 `_xkq_*` entry points plus the Rust runtime and `core`/`compiler_builtins` symbols (351 global defined symbols and many undefined `compiler_builtins` float references in the whole archive, from `nm -g --defined-only` / `nm -u` on the cargo archive). Plan 01-15 records the count; the C17 column is 0.
- **Staticlib size:** plain `libxkq.a` is 6,165,336 bytes against 7,864 for C17 (the Rust archive carries the precompiled `core` and `compiler_builtins`). Plan 01-16's measure row will record it formally.
- **The Rust library is not sanitizer-instrumented** (stable rustc; the ASan/UBSan runtime is still linked through the consumer and the consumer is instrumented). The `XKQ_SANITIZE=ON` Rust build is the same archive as the plain one.
- **CMake cannot export an externally built archive**, so the Rust path ships a hand-written `xkqConfig.cmake`; the C path keeps the generated one. A consumer sees the same `xkq::xkq` imported target either way.
- **Skeleton size:** `rs/core/src` 347 and `rs/facade/src` 367 non-blank non-comment lines = 714, against 447 for C17 (1.60x, below the T5 threshold of 2x; 141 further lines of unit tests live outside `src/`, see Deviations).
- No Rust check ran under any load-sensitive timeout; every cargo build took under 1 s of reported time on the incremental path. Timings are not measured here (plan 01-16).

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] `rust_eh_personality` stub, exported with `export_name`.**
- **Found during:** Task 2, first relocated consumer link.
- **Issue:** undefined `_rust_eh_personality` (see findings).
- **Fix:** `#[cfg(not(test))] #[unsafe(export_name = "rust_eh_personality")] pub extern "C" fn xkq_rust_eh_personality_stub() {}` with a `// SAFETY:` and a doc comment. It is deliberately not written with `unsafe(no_mangle)` so the acceptance count (`grep -c 'unsafe(no_mangle)'` equals the 8 header entry points) keeps its meaning; reviewers should know the facade therefore exports 9 symbols in total (8 header entry points plus this runtime stub). `cfg(not(test))` avoids a duplicate-symbol warning when the test harness links std.
- **Files modified:** rs/facade/src/lib.rs. **Commit:** ec329d6.

**2. [Rule 1 - Bug] clippy and rustfmt findings in the first draft.**
- `manual_is_multiple_of` in the core and `collapsible_if` in the facade (`-D warnings`), and rustfmt layout. Fixed inline; `cargo fmt --check` and `cargo clippy --locked --offline --all-targets -- -D warnings` are clean. Plan 01-15 adds them as rows.

### Interpretation

**3. [Interpretation] Core tests live in `rs/core/tests/diag_l0.rs`, an extra file not in `files_modified`.** The pre-registered LOC method counts `rs/core/src` and `rs/facade/src`; the C skeleton has no unit tests, so tests inside `src/` would add about 140 lines to the Rust column only (843 total, 1.89x, close to T5). Six tests (spec splitmix64 check value, refusal order, frame and audio counts, input timing and tall frames, queue full, unloaded advance) run with `cargo test --locked --offline`. Method unchanged; the move is disclosed here.

**4. [Interpretation] Documentation touched outside `files_modified`:** `docs/checks.md` (new identity keys, E-06 scope sentence) and the header comment of `scripts/lib/identity.sh`.

**5. [Interpretation] Criteria cells not filled.** Task 1 wrote only the three toolchain cells of (c). Criterion 4 and the other (b) Rust cells stay `pending` for plan 01-16, which transcribes them from G1 and the equivalence row. `bash` is required to source `rust-env.sh` (it uses `BASH_SOURCE`); the harness's interactive shell here is zsh, which resolved the wrong repo root once, so all scripted calls use `/bin/bash`.

No architectural changes (Rule 4) and no auth gates. No fix needed more than one attempt.

## Environment note

`rustup show` run without `RUSTUP_HOME` in this session listed `stable`, `nightly-2026-11-09` and `1.99.1` under `/Users/jon/.rustup`, so the owner already has a rustup in the home directory. This plan did not touch it; the repo-local `.toolchain/` is fully separate. STACK.md's "no Rust toolchain on this machine" is out of date.

## Not proven / limits

- No build or check timing for the Rust column exists yet (plan 01-16's `measure-tracer --impl rust`); the toolchain install time and download size are single samples under load.
- Rust purity (`cargo metadata` dependency check, `wasm32v1-none` build, clippy rows, the atomic ban, mutation harness) and the C17-versus-Rust digest equivalence row are plan 01-15's. The identical digests observed here were a manual comparison.
- The wasm32v1-none build of `xkq-core` was not run here.
- Gate 2a Rust routes against libfuturo are plan 01-16's; the Rust CMake block's size above is the input.
- No language is chosen or implied; G2 belongs to the owner at plan 01-17. During the dual-core period the C17 and Rust skeletons coexist behind `XKQ_CORE_IMPL` (time-boxed exception in LANGUAGE-DECISION.md (g)).

## New names added (not registered; no registry row edited)

- Check id: `rust-toolchain` (lane tracer-rust); token `rust.version`.
- Files: `scripts/lib/rust-env.sh`, `checks/rust-toolchain.sh`, `rs/Cargo.toml`, `rs/Cargo.lock`, `rs/core/`, `rs/facade/`, `rs/core/tests/diag_l0.rs`.
- Crates: `xkq-core`, `xkq-facade` (library `libxkq_facade.a`, installed as `libxkq.a`); cargo feature `poison-probe`.
- CMake: cache option `XKQ_CORE_IMPL` (`c`|`rust`); targets `xkq_rust`; files `BINDIR/rust/libxkq.a`, `BINDIR/rust/xkqConfig.cmake`.
- Env: `XKQ_CORE_IMPL`; set by the helper: `RUSTUP_HOME`, `CARGO_HOME`, `RUSTUP_TOOLCHAIN`, `RUSTUP_AUTO_INSTALL`, `CARGO_TARGET_DIR`.
- Identity keys: `tool.rustc`, `tool.cargo`, `toolchain_manifest_sha256`.
- Exported symbol (runtime stub): `rust_eh_personality`.

## Known Stubs

None. The Rust (b) criteria cells, `recommended=pending` and `confidence=pending` in the language record are intentional placeholders owned by plans 01-15 to 01-16.

## Threat Flags

None beyond the plan's threat model. T-01-33: acquisition only through the hash-pinned bootstrap, manifest hash in the identity record, `RUSTUP_AUTO_INSTALL=0` and `--locked --offline` in every cargo call, zero dependencies. T-01-34: unsafe confined to the facade with SAFETY comments, `panic = "abort"`, consumer under ASan and UBSan; the Rust library itself is not instrumented and Miri remains a planned row. T-01-SC: no crates.io package was resolved or fetched (`Cargo.lock` lists only the two path crates).

## Self-Check: PASSED

- FOUND: scripts/lib/rust-env.sh, checks/rust-toolchain.sh, rs/Cargo.toml, rs/Cargo.lock, rs/core/Cargo.toml, rs/core/src/lib.rs, rs/core/tests/diag_l0.rs, rs/facade/Cargo.toml, rs/facade/src/lib.rs
- FOUND commits: 18ebb8b, ec329d6 (ancestors of HEAD; `git rev-list --count` from `plan_head_before` = 2 before this SUMMARY)
- `scripts/check.sh --lane required`: PASS 26/26 with 26 controls after the final code commit; `build/` and `.toolchain/` are git-ignored; no untracked generated output; STATE.md and ROADMAP.md not modified.
