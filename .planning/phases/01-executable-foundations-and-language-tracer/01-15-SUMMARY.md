---
phase: 01-executable-foundations-and-language-tracer
plan: 15
subsystem: rust-tracer
tags: [rust, equivalence, digests, purity, clippy, wasm32v1-none, mutation-controls, tracer, language-decision]

requires:
  - phase: 01-executable-foundations-and-language-tracer
    provides: Rust toolchain helper and Rust skeleton behind XKQ_CORE_IMPL (01-14), the unchanged relocated consumer and its six consumer-side checks (01-04 to 01-09), language record with pre-registered thresholds (01-13)
provides:
  - checks/tracer-rust-equivalence.sh, the same-consumer same-digests row for C17 versus Rust (lane tracer-rust)
  - checks/rust-purity.sh and checks/rust-purity-mutations.sh, the Rust purity bar with six planted-violation controls (lane tracer-rust)
  - rs/clippy.toml banning every core::sync::atomic type
  - Rust cells of LANGUAGE-DECISION.md criteria 1 and 3, the consumer-edits row and the non-prefixed symbol row, plus tracer findings in (d)
affects: [01-16, 01-17]

tech-stack:
  added: []
  patterns:
    - "Equivalence is checked by building both implementations into separate CHECK_OUT subdirectories and running the unchanged consumer-side scripts against each"
    - "Purity layers are compiler-backed (cargo metadata, wasm32v1-none build, clippy lints, forbid(unsafe_code)), not text greps, and each has a planted-violation control"
    - "Every cargo call echoes its absolute CARGO_TARGET_DIR under CHECK_OUT; nothing is ever built into rs/"

key-files:
  created:
    - checks/tracer-rust-equivalence.sh
    - checks/rust-purity.sh
    - checks/rust-purity-mutations.sh
    - rs/clippy.toml
  modified:
    - checks/inventory.tsv
    - .planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md

key-decisions:
  - "Sub-check order in the equivalence row reports digest mismatch before sub-check failure, one FAIL-REASON line per run"
  - "The core's integration-test target (rs/core/tests) is allowed by the dependency layer; custom-build, proc-macro and a second lib are not"
  - "rs/core/src/lib.rs needed no change: the real core was already clean under every lint"

patterns-established:
  - "Plan-owned cells only: criteria 1 and 3 Rust cells, consumer-edits and non-prefixed-symbol rows; criteria 2, 4, the timing rows and the verdict stay pending for plan 01-16; section (e) untouched"

requirements-completed: []

duration: ~45min
completed: 2026-11-09
status: complete
actuals:
  tokens: 40000
  tasks: 2
  commits: 2
commits: 2
plan_head_before: d2f9e394e546dcea826bdc389e6f75c0b40305eb
plan_head_after: 304a1ad40a3c6be0e8192fe6cc29ef5f3d7a1fb4
---

# Phase 1 Plan 15: Rust equivalence and purity Summary

**The Rust skeleton gives byte-identical progress, video and audio digests to the C17 skeleton through one unchanged relocated, sanitized consumer (consumer_edits=0), and the Rust core is held to a compiler-backed purity bar with six planted violations each caught by its own layer; no language is chosen (gate G2 is plan 01-17).**

## Accomplishments

### Task 1: tracer, C17 versus Rust through one consumer (commit 77f8047)

- `checks/tracer-rust-equivalence.sh` builds the C17 and the Rust variant (`XKQ_CORE_IMPL=c|rust`) into `CHECK_OUT/equivalence/c` and `.../rust`, each with `gen-l0-repro` and `build-relocate` (relocated prefix, ASan and UBSan consumer). The Rust directory then runs, unchanged, `l0-replay`, `l0-controls`, `consumer-ctest`, `refusal-twin`, `alloc-injection` and `seed-determinism`.
- Output on the measured tree: three `EQUIV digest.* same` lines (progress 325e4e00...bf50, video ed3d3fe9...22cfe, audio 14e1643b...19e8 on both builds), six `SUBCHECK ... pass` lines, `consumer_edits=0`.
- `consumer_edits` is `git diff --name-only THRESHOLDS_COMMIT -- consumer include` where the commit (59548e92...) is read from LANGUAGE-DECISION.md and predates all Rust work; the working tree counts too. Result 0: no consumer or header file differs, so Pitfall 14 gives no finding on the consumer side. The one Rust-only cost remains library-side (the `rust_eh_personality` stub from plan 01-14).
- `--control` compares the Rust digests with a C17 run whose recording has a different seed: `digest.progress` (the power-on derived digest) differs, video and audio stay equal, and it exits 1 with `FAIL-REASON: rust.digest-mismatch`. If a different seed ever gave equal digests the control would fail with `rust.control-no-difference`, never pass.
- Row `tracer-rust-equivalence` registered in lane `tracer-rust` (L0, timeout 900). LANGUAGE-DECISION.md: criteria 1 and 3 Rust cells now `pass` with evidence `tracer-rust-equivalence`, and the consumer-edits Rust cell holds `0`.
- Tracer gate: `<verify>` (normal run, control exit 1, language-record) re-run end to end after the commit and passed before the second task started.

### Task 2: Rust purity, mutation controls, wasm32v1-none (commit 304a1ad)

- `rs/clippy.toml`: `disallowed-types` for all twelve `core::sync::atomic::Atomic*` types.
- `checks/rust-purity.sh` (`--root`, `--target-tag`, `--core-only`, `--control`; cargo always under the absolute `CHECK_OUT/cargo-target/purity[-TAG]` after sourcing `scripts/lib/rust-env.sh`; every command is echoed with its target dir):
  - `rust.core-deps`: `cargo metadata --format-version 1 --locked --offline`; xkq-core has `"dependencies":[]`, exactly one `lib` target and no `custom-build` or `proc-macro` (its integration-test target is allowed); no workspace package has a registry or git source; a metadata failure also reports this token.
  - `rust.core-wasm`: `cargo build -p xkq-core --target wasm32v1-none` passes (the log line `wasm32v1-none build of xkq-core ok`).
  - `rust.clippy`: `-D warnings -D clippy::float_arithmetic -D clippy::disallowed_types` on xkq-core, plus `--workspace --all-targets -D warnings`; `rust.fmt` (`cargo fmt --all --check`); `rust.test`; `rust.unsafe` when any failing layer's output names the `unsafe_code` lint.
  - Facade staticlib: release build, `nm` counts recorded, never failed on.
- Measured on `libxkq_facade.a` (6,165,336 bytes): 161 global defined symbols, 153 of them not starting with the prefix (147 non-Rust-mangled runtime and `compiler_builtins` names such as `__udivti3` and `rust_eh_personality`, 6 Rust-mangled core or facade items); 204 undefined names no member defines (197 Rust-mangled, 7 libc or compiler-rt: `___assert_rtn ___stack_chk_fail ___stack_chk_guard ___udivti3 _abort _bzero _sysctlbyname`). Transcribed to the (c) non-prefixed-symbols Rust cell (C17 column: 0). Plan 01-14 quoted a rough 351 from an ad-hoc `nm`; the figure above uses a stated method and is the one in the record.
- `checks/rust-purity-mutations.sh` plants one violation in a temp copy of rs/ and runs the real purity script on it: `unsafe-block` (rust.unsafe), `float` (rust.clippy, message "floating-point arithmetic detected"), `atomic-static` (rust.clippy, message "use of a disallowed type `core::sync::atomic::AtomicU32`"), `std-import` (rust.core-wasm), `static-mut` (rust.unsafe), `dependency` (rust.core-deps). All six print `MUTATION NAME detected TOKEN`. `--control` plants a harmless const (`none`), reports it undetected and exits 1 with `FAIL-REASON: mutations.undetected`. `rust-purity --control` adds a path dependency to a temp copy and exits 1 with `FAIL-REASON: rust.core-deps`. A dependency with a matching updated lock file was also verified by hand to fail the empty-dependency check.
- Rows `rust-purity` and `rust-purity-mutations` registered in lane `tracer-rust` (L0, timeout 600 each).
- Wave gate: `scripts/check.sh --lane tracer-rust` passes 4/4 with 4 controls (rust-toolchain 1s, tracer-rust-equivalence 31s, rust-purity 5s, rust-purity-mutations 8s, load average 12 to 28 during the run). `scripts/check.sh --lane required` still passes 26/26 with 26 controls and prints `NOT RUN BY THIS COMMAND (lane=tracer-rust)` for the four Rust rows. `git status --porcelain --ignored -- rs/target` is empty and `rs/target` does not exist after the lane and after a standalone `rust-purity.sh`; language-record passes (thresholds unchanged).
- LANGUAGE-DECISION.md (d) gained the plan's Rust tracer findings; section (e) and the verdict (`recommended`, `confidence`, `status`) are untouched.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Two defects in my first draft of rust-purity.sh, fixed before the first commit.**
- A `case` inside `$(...)` inside an `echo` broke bash 3.2 parsing, and the external-undefined count first ignored local and hidden symbols (it listed the whole `compiler_builtins` set). Both fixed; the final method is in the script header. Also the metadata segment is now cut at `"manifest_path"` so a dependency entry's own `"features"` key cannot truncate the target check.

### Interpretation

**2. [Interpretation] The dependency layer allows the integration-test target.** `cargo metadata` lists `rs/core/tests/diag_l0.rs` as a `test` kind target, so "only a lib target" is applied as "exactly one lib, and no custom-build or proc-macro"; any other kind except `test` also fails.

**3. [Interpretation] Extra layers beyond the plan text:** a workspace-wide `cargo clippy --workspace --all-targets -D warnings` and a no-registry-source assertion in the dependency layer; the mutation harness passes `--core-only` (an option I added) so it skips the facade layers it does not need. New tokens: `rust.control-no-difference`, `rust.facade-build`.

**4. [Interpretation] Equivalence output lives under `CHECK_OUT/equivalence/`** (inside build/, git-ignored) instead of anonymous mktemp dirs, so a failure leaves inspectable logs (`sub-*.log`, `build.log`).

No architectural changes (Rule 4), no auth gates, no checkpoints. `rs/core/src/lib.rs` needed no edit (the real core passed every lint first time), although it is listed in the plan's files.

## Not proven / limits

- Equal digests on one 32-byte diagnostic recording show agreement of two skeletons on that recording only; they say nothing about SNES behaviour or hardware accuracy.
- Timings and loads were measured under load average 12 to 28 and are single samples; the formal Rust timing, size and sanitizer rows are plan 01-16's `measure-tracer --impl rust`. The 31 s equivalence time is not a build-time measurement.
- Criteria 2 (libfuturo gate 2a Rust route) and 4 (owner accepts the toolchain) Rust cells, the Rust LOC, wasm and timing cells, and the verdict stay `pending` for plan 01-16; criterion 5 stays deferred to Phase 4 (D-08).
- The wasm32v1-none build proves the core compiles without std for that target; it is not a native-versus-wasm digest comparison, and the undefined-name list of the wasm object was not recorded here.
- The Rust library is not sanitizer-instrumented and Miri over the facade is still a planned row; the purity layers cover the core, not the facade's unsafe code.
- The `static-mut`, `unsafe-block` and `dependency` controls prove each layer fires, not that no other violation class exists.
- No language is chosen or implied; G2 belongs to the owner at plan 01-17. STATE.md and ROADMAP.md are not modified by this executor; the orchestrator reconciles them (requirements FND-08 and COR-01 left unmarked for it).

## New names added (not registered; no registry row edited)

- Check ids (lane tracer-rust): `tracer-rust-equivalence`, `rust-purity`, `rust-purity-mutations`.
- Tokens: `rust.digest-mismatch`, `rust.subcheck`, `rust.control-no-difference`, `rust.core-deps`, `rust.core-wasm`, `rust.clippy`, `rust.fmt`, `rust.test`, `rust.unsafe`, `rust.facade-build`, `mutations.undetected` (existing).
- Files: `checks/tracer-rust-equivalence.sh`, `checks/rust-purity.sh`, `checks/rust-purity-mutations.sh`, `rs/clippy.toml`.
- Output lines: `EQUIV`, `SUBCHECK`, `consumer_edits=`, `SYMBOLS`, `FINDING`, `MUTATION`.
- Mutation names: `unsafe-block`, `float`, `atomic-static`, `std-import`, `static-mut`, `dependency`, control `none`.
- Options: `rust-purity.sh --root --target-tag --core-only --control`.

## Known Stubs

None. The pending cells in LANGUAGE-DECISION.md are intentional placeholders owned by plan 01-16.

## Threat Flags

None beyond the plan's threat model. T-01-35: empty dependency list asserted from cargo metadata with a mutation control (and a registry-source assertion). T-01-43: consumer_edits measured against the pre-Rust thresholds_commit and transcribed (0). T-01-SC: every cargo call uses `--locked --offline` (fmt excepted, it resolves nothing), zero crates fetched; the `dependency` control proves a dependency is rejected.

## Self-Check: PASSED

- FOUND: checks/tracer-rust-equivalence.sh, checks/rust-purity.sh, checks/rust-purity-mutations.sh, rs/clippy.toml
- FOUND commits: 77f8047, 304a1ad (ancestors of HEAD; `git rev-list --count` from `plan_head_before` = 2 before this SUMMARY)
- `scripts/check.sh --lane tracer-rust`: PASS 4/4 with 4 controls; `scripts/check.sh --lane required`: PASS 26/26 with 26 controls; language-record passes; no `rs/target`; no untracked generated output (build/ and .toolchain/ are git-ignored).
