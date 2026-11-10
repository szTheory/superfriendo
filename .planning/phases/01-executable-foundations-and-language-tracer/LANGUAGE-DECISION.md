# Language decision record (gate G2)

One page for the owner. It presents measured tracer evidence for each candidate against thresholds fixed in git history before any measurement. It does not choose a language: the verdict box is advisory until the owner answers at gate G2 (plan 01-17). No weighted numeric score is used (D-03).

## (a) Verdict

recommended=pending
confidence=pending
status=proposed
owner_line=confirm Rust | confirm C17 | amend
g1=accepted
thresholds_commit=59548e923cdefc7447928ef8d3242711475c6786

Reading guide: `recommended` is computed mechanically from section (e) once the evidence is complete (plan 01-16); until then it stays `pending`. `status=proposed` means nothing here is confirmed. `g1=accepted` is copied from `docs/decisions/G1-toolchain.md` (the owner's delegated reply "follow ur recs", 2026-11-09); it authorises toolchain acquisition only, never a language.

## (b) Gate criteria

The five STACK gate criteria (`.planning/research/STACK.md`, "Gate: five criteria for the language tracer"). Each cell is `pass`, `fail`, `deferred` or `pending`; the value and evidence cells name the measured fact and the check id or file that holds it.

| criterion | C17 | Rust | value | evidence |
|-----------|-----|------|-------|----------|
| 1. A tiny original diagnostic runs core to C facade to relocated installed C consumer on macOS arm64 with the required result inventory passing | pass | pass | C17: required lane 26/26 with 26 controls on the measured tree, relocated-prefix smoke under ASan and UBSan, 20 hand-derived replay assertions; Rust: the Rust build (XKQ_CORE_IMPL=rust, core to C facade to the relocated installed consumer under ASan and UBSan) replays the good recording with the same 20 hand-derived assertions, 36 inventoried consumer tests, 8 refusal cases and the same three digests as C17, consumer_edits=0 | C17: check ids build-relocate, l0-replay, consumer-ctest and the full required lane (measure-c.tsv check_required_wall_s method column); Rust: check id tracer-rust-equivalence (EQUIV lines and six SUBCHECK lines, lane tracer-rust) |
| 2. libfuturo build hook in a scratch copy builds and passes libfuturo's relocated-consumer check with no extra network fetch beyond a pinned hash-checked source; labelled gate 2a build hook only (adapter behaviour is Phase 5, D-06) | pass | pass (imported) | C17: imported route in a scratch clone, 7 CMake lines added to libfuturo, 0 new network fetches, libfuturo's canonical command exit 0 (its ctest ran 42 of 42 tests including the two hook tests: a probe built and run against the relocated xkq prefix), no toolchain beyond Apple clang and CMake; Rust: both routes built and passed libfuturo's canonical command in a scratch clone (exit 0, ctest 42 of 42 including the two hook tests: a probe linked against the cargo-built staticlib created and destroyed a machine). Route imported (relied on): an add_custom_command runs cargo build --locked --offline --release on this repo's rs/ and an IMPORTED STATIC target wraps the staticlib and the header, 15 CMake lines added to libfuturo, 0 new network fetches, toolchain rust-1.99.1,cargo,rust-std-host, all accepted at G1 (toolchain_declined=no), staticlib sha256 5dcc1564bc8d...cbd65. Route corrosion: Corrosion 0.6.1 by FetchContent pinned to commit 1499b14e4906...261753d, 11 CMake lines, 1 new network fetch (hash-pinned by commit), same toolchain, exit 0; no failing route, so no finding and no veto | C17: build/spike/libfuturo-c-imported.txt written by scripts/libfuturo-spike.sh (owner_checkout_unchanged=yes, measured=yes, wall_s=281.3 under load, details in section (c)); Rust: build/spike/libfuturo-rust-imported.txt and build/spike/libfuturo-rust-corrosion.txt written by scripts/libfuturo-spike.sh (owner_checkout_unchanged=yes in both, measured=yes, route_built=yes, libfuturo_check_exit=0, wall_s 295.6 and 282.0 under load, details in section (c)) |
| 3. Allocation-failure injection through caller-supplied hooks works for create and load without aborting | pass | pass | C17: 1 create ordinal and 1 load ordinal failed cleanly, live bytes back at baseline each time, never-failing hook reported as no failure observed by the control; Rust: the same alloc-injection sweep run unchanged against the Rust build passed (SUBCHECK alloc-injection pass: 1 create ordinal and 1 load ordinal failed cleanly, live bytes back to baseline) | C17: check id alloc-injection and its control; Rust: check id tracer-rust-equivalence (SUBCHECK alloc-injection) |
| 4. Owner accepts adding a pinned rustup toolchain to local and CI setup | n/a (no new toolchain) | pending | C17: no new toolchain, Apple clang and CMake only; Rust: pending | C17: measure-c.tsv toolchain rows; Rust: pending (G1 is recorded in docs/decisions/G1-toolchain.md) |
| 5. Native and wasm32-wasip1 runner digests match for the same replay | deferred to Phase 4 per D-08 | deferred to Phase 4 per D-08 | deferred to Phase 4 per D-08 | C: wasm32 core object, llvm-nm -u empty (wasm-core-object row); Rust: wasm32v1-none core build, undefined names recorded in (c) (after G1) |

Criterion 5 is deferred, not met: no runner exists in Phase 1, so no native-versus-wasm digest comparison was made. The only wasm evidence in Phase 1 is the object-level fact in the evidence cell above.

## (c) Measured comparison

Both columns come from the same script (`checks/measure-tracer.sh --impl c|rust`) on the same machine, so one method serves both. A number is a transcribed fact tied to a tree hash, judged only against section (e). Timings are noisy on a loaded machine and carry their conditions.

| metric | C17 | Rust |
|--------|-----|------|
| skeleton LOC | 447 (c/core and c/facade, .c and .h, 3 files, 558 raw lines) | pending |
| clean build s | 0.49 (median of 3: 0.49 0.48 0.49) | pending |
| incremental build s | 0.07 (median of 3: 0.12 0.07 0.07) | pending |
| check.sh required wall s | 66.44 (one sample, 26/26 required, 26 controls) | pending |
| staticlib bytes | 7864 | pending |
| sanitizer coverage | ASan and UBSan on library (33 runtime references) and consumer (38); LSan and MSan unsupported on macOS | pending |
| toolchain download MB | 0 (preinstalled Apple clang, CMake; llvm@21 preinstalled for wasm) | 120.0 MB decimal (114.4 MiB): 107.66 MB of xz component archives (rustc 50.73, cargo 8.95, rust-std host 30.71, rust-std wasm32v1-none 12.96, clippy 2.81, rustfmt 1.51) plus rustup-init 11.41 plus the channel manifest 0.94; sizes from the pinned manifest URLs; rustup-internal re-fetches, if any, are not counted |
| toolchain unpacked MB | 0 (preinstalled Apple clang, CMake; llvm@21 preinstalled for wasm) | 545.8 MiB: du -sk .toolchain = 558884 KiB (rustup/ 535664, cargo/ 11152, dl/ 12068 KiB) |
| toolchain install s | 0 (preinstalled Apple clang, CMake; llvm@21 preinstalled for wasm) | 19.5 s wall for the whole scripts/bootstrap-rust.sh (hash-verified downloads plus install), one sample at load average 14.1 to 11.1 |
| steps to a wasm build | 2 (clang --target=wasm32 -mcpu=mvp -ffreestanding -c, then llvm-nm -u; no linker, no download) | pending |
| wasm32 core object undefined symbols | none (llvm-nm -u empty) | pending |
| libfuturo hook CMake lines | 7 (one comment, find_package, add_executable, target_link_libraries, two add_test, one set_tests_properties; plus a 17-line C probe) | 15 (route imported, the cleanest route: one comment, set, a 4-line add_custom_command running cargo, add_custom_target, add_library IMPORTED, set_target_properties, add_dependencies, add_executable, target_link_libraries, two add_test, one set_tests_properties; plus the same 17-line C probe; route corrosion for comparison: 11 lines and 1 new pinned fetch) |
| libfuturo new network fetches | 0 (route imported; libfuturo's own pinned fetches are pre-existing) | 0 (route imported; route corrosion for comparison: 1 new fetch, corrosion@1499b14e4906a2890f5cee1547c8848db261753d, a 40-hex commit pin) |
| hash-pin story | no new fetch: the hook consumes the relocated prefix's libxkq.a (sha256 e1a5d24811c8...e365554 in the spike file); libfuturo's own pinned nesturbator commit 2338608ab184f040620a30d17756f5e06a42d4e3 is unchanged | route imported: no new fetch; the hook runs cargo build --locked --offline on rs/ (zero crates, committed Cargo.lock) and links the produced staticlib, sha256 5dcc1564bc8d...cbd65 (6165336 bytes); route corrosion: GIT_TAG is the 40-hex commit of the v0.6.1 tag, no unpinned fetch; libfuturo's own pinned fetches are pre-existing and unchanged |
| non-prefixed global symbols in the staticlib | 0 | 153 (nm -g --defined-only over the release libxkq_facade.a, 6165336 bytes, by checks/rust-purity.sh: 161 global defined symbols in total, 8 of them the xkq_ entry points, 147 non-Rust-mangled runtime and compiler_builtins symbols such as __udivti3 and rust_eh_personality, 6 Rust-mangled core and facade items; the archive also names 204 undefined references no archive member defines, 197 Rust-mangled compiler_builtins or core items and 7 libc or compiler-rt names: ___assert_rtn ___stack_chk_fail ___stack_chk_guard ___udivti3 _abort _bzero _sysctlbyname; recorded, not judged) |
| consumer edits needed | 0 (baseline: the consumer and header were written against this skeleton) | 0 (consumer_edits=0 from checks/tracer-rust-equivalence.sh: no file under consumer/ or include/ differs from thresholds_commit 59548e92, which predates all Rust work; the Rust build links through the same header and the same consumer sources; the one Rust-only cost, an exported rust_eh_personality stub in the facade, is on the library side, see (d)) |

C17 column provenance (transcribed from `build/check/work/measure-c.tsv`, written by `checks/measure-tracer.sh --impl c` through `scripts/check.sh --lane measured` on commit `1b9b3dd934f67c475bb46f845ae8bfe5f2a2de9d`):

measure_c.source_tree_sha256=4772942dcf7cf909c88675e1456b43f16667beac5d90e962cb157a72c1b059a2
measure_c.worktree=clean
measure_c.core_impl=c
measure_c.conditions=macOS arm64, 18 CPUs, 1-minute load average 6.35 at the start and 7.30 at the end; timings are single-machine facts under that load, not performance claims. The wall time is one sample.

libfuturo rows (C17) come from `build/spike/libfuturo-c-imported.txt`, written by `scripts/libfuturo-spike.sh --impl c --route imported` in a scratch `git clone --local` of libfuturo that was deleted afterwards: `measured=yes`, `libfuturo_check_exit=0`, `route_built=yes`, `hook_probe_ctest_exit=0`, `wall_s=281.3` (machine load average 9.19 at the start and 11.66 at the end, one sample), `owner_head_before` equal to `owner_head_after` (`baab31d90b54c27572df16ff0fd2354978db5710`), `owner_checkout_unchanged=yes`. The hook registers its probe with a plain `add_test` because libfuturo's `add_required_consumer_test` would add it to the required-test manifest that libfuturo's check compares against its canonical list. An earlier run of the same script on the same inputs tripped the owner-checkout guard because someone else committed in the owner's libfuturo checkout while it ran (HEAD moved from f5635a0 to baab31d, the status fingerprint was equal); that run is not used, and the second run above is the evidence. Skeleton LOC counts the core header as well as the .c files because the header is part of the C skeleton; the same method applies to the Rust column (.rs files only).

libfuturo rows (Rust) come from `build/spike/libfuturo-rust-imported.txt` and `build/spike/libfuturo-rust-corrosion.txt`, written by `scripts/libfuturo-spike.sh --impl rust --route imported|corrosion` in scratch `git clone --local` clones of libfuturo that were deleted afterwards; both used the pinned repo-local toolchain through `scripts/lib/rust-env.sh` (rustc 1.99.1, cargo `--locked --offline`, absolute `--target-dir` outside `rs/`, no `rs/target`). Route imported: `measured=yes`, `route_built=yes`, `hook_probe_ctest_exit=0`, `libfuturo_check_exit=0`, `findings=none`, `wall_s=295.6` (load average 17.40 at the start and 12.36 at the end, one sample), `owner_head_before` equal to `owner_head_after` (`ad84ba5de9e6c3f8999559b73469abeb41cde3bc`), `owner_checkout_unchanged=yes`. Route corrosion: same keys, `wall_s=282.0` (load 10.67 to 12.79, one sample), `owner_checkout_unchanged=yes`, `network_fetches_new=corrosion@1499b14e4906a2890f5cee1547c8848db261753d`. The two wall times are not comparable with each other or with the C17 figure of 281.3 s: each is a single sample under a different load, and most of that time is libfuturo's own required check. The imported route took two runs: the first tripped the owner-checkout guard because somebody else made two commits in the owner's libfuturo checkout while it ran (HEAD moved from 2dc7be9 to ad84ba5 and the status fingerprint changed); that run is not used and the guard was not relaxed. The corrosion route passed on its first run. The imported route is the one the record relies on as the cleanest route: it adds no network fetch and no dependency on a third-party CMake module, at the price of 4 more CMake lines than route corrosion (15 against 11); both are far below the 60-line threshold and both fetches are pinned.

The last row follows Pitfall 14: any edit to the language-neutral consumer needed to accept the second skeleton is itself a finding.

## (d) Not proven

- Performance: no equal-workload measurement exists; the toy machine is not an SNES, so no speed conclusion follows from this record.
- Borrow-checker friction on a shared bus: the skeleton has one small state struct and no CPU, PPU or DMA, so the cost of a shared mutable bus in Rust is untested.
- Native versus wasm digest equality (STACK criterion 5): deferred to Phase 4 per D-08.
- libfuturo adapter behaviour: Phase 1 runs only the gate 2a build hook in a scratch clone (D-06); an adapter and its semantics belong to Phase 5.

Rust tracer findings from plan 01-15 (measured facts, no weight; judged only by section (e)):

- The C17 and Rust skeletons gave byte-identical digest.progress, digest.video and digest.audio through one unchanged relocated, sanitized consumer, and the Rust build passed the same six consumer-side checks (replay assertions, controls, consumer CTest inventory, refusal twin, allocation injection, seed determinism). consumer_edits=0. Evidence: check id tracer-rust-equivalence. This shows the two skeletons agree on one recording; it is not a hardware or accuracy claim.
- The Rust core's dependency list is empty, it has only a lib target (plus an integration-test target), it builds for wasm32v1-none, and it is clippy, rustfmt and test clean with float arithmetic and every core::sync::atomic type denied. Six planted violations (unsafe block, f64 multiply, static AtomicU32, extern crate std, static mut, path dependency) were each caught by their own layer. Evidence: check ids rust-purity and rust-purity-mutations.
- The two assumptions this plan carried from research (A2 and A3: the panic_handler arrangement does not break `cargo test`, and the clippy float and disallowed-type lints fire on the core) held with no workaround: `cargo test -p xkq-core` passes, and rs/clippy.toml was picked up from rs/ with messages naming the planted type and the float multiply.
- The std-import and unsafe layers rely on compiler behaviour (no std for wasm32v1-none; the unsafe_code lint named in compiler output), not on a text grep; the dependency layer needs the lock file to match, so a dependency added without updating Cargo.lock also fails `cargo metadata --locked` and is reported as rust.core-deps.
- The core must be linked into C with one extra runtime symbol on stable Rust: the facade exports a do-nothing rust_eh_personality (plan 01-14 finding). The non-prefixed symbol count in (c) is the measured size of that runtime surface; the C17 column is 0.
- The Rust library is not sanitizer-instrumented on stable; Miri over the facade remains a planned row.

## (e) Flip triggers (pre-registered)

Baseline: the recommendation starts as Rust (the D-04 research lean, advisory only).

Flip triggers (any one flips the recommendation to C17):

- T1: STACK criterion 1 fails for Rust.
- T2: STACK criterion 2 fails for Rust, defined for Phase 1 exactly as D-06's veto: "no Rust gate 2a route exists without a toolchain the owner declined", i.e. every Rust route's spike file records `toolchain_declined=yes` (the route requires a toolchain, component or target that the G1 record declined or never accepted). A route whose build fails, or that builds but fails libfuturo's relocated-consumer check, under a toolchain the owner accepted is a recorded `findings=` entry that caps confidence at medium, never a trigger (D-06: a failed 2a is not an automatic veto).
- T3: STACK criterion 3 (allocator hooks with allocation-failure injection) fails for Rust.
- T4: STACK criterion 4 fails for Rust.
- T5: the Rust skeleton (core plus facade, non-blank non-comment lines) exceeds 2x the C17 skeleton for identical digests.
- T6: the cleanest buildable gate 2a Rust route adds more than 60 CMake lines to libfuturo, or needs any network fetch that is not hash-pinned.
- T7: the Rust required-lane wall time exceeds 3x the C17 time AND exceeds 60 s absolute.
- T8: G1 was declined (Rust untraced).

No trigger fires: the recommendation stays Rust.

Not a trigger: STACK criterion 5 (deferred to Phase 4 per D-08) and toolchain acquisition cost (download size, unpacked size, time), which is recorded as a fact.

The evaluator (plan 01-16) applies exactly T1..T8 to the measured values; the recommendation is C17 if the triggered list is non-empty, else Rust. The owner may amend these numbers only at G2, and an amendment is recorded as such.

## (f) Reversal cost by phase

- At Phase 1 exit: about 0.3 KLOC is language-specific (D-01: the core and facade bodies; the header, consumer, install and relocate CMake, allocation-injection harness, check command, fixture generator, identity record and digest vectors are language-neutral and stay). Reversal means rewriting that slice and its purity checks; the measured skeleton LOC is in (c).
- Phase 2 (65C816 CPU and bus contract): the CPU core, per-access cost tables and bus contract are written in the chosen language. Reversal now means rewriting the CPU and its vectors, a cost that grows with every opcode.
- Phase 3 (S0 vertical slice): the timeline, DMA, minimal PPU and cartridge mapping join the core. Reversal means rewriting a working machine; after this point a language switch is a project decision, not a tracer correction.

## (g) Build-system consequence

Rust: Cargo workspace plus a thin CMake consumer layer (Cargo builds the staticlib, CMake builds and runs the C consumer from a relocated prefix). C17: CMake only. The plain library, header, consumer and check command are the same either way.

dual_core_exception=C17 and Rust skeletons coexist behind XKQ_CORE_IMPL from plan 01-14 until G2; time-boxed to Phase 1; ends when plan 01-17 deletes the losing skeleton; if G2 is blocked it stays open and is listed in STATE.md

This is an explicit, time-boxed exception to the PROJECT constraint of one canonical machine implementation.

## Judgement

Advisory, not a decision. Independent re-check of the research leans toward Rust at roughly 55/45 over C17 (D-04; research first said 60/40): Rust removes undefined behaviour from the deterministic core, pins its toolchain exactly and builds for wasm32 without extra tools. The strongest counter-case is that every sibling repository is C17 with CMake, so C17 fits libfuturo and the existing check machinery with no translation, adds no new toolchain, and rustc with LLVM would be the largest dependency in the tree. The pre-registered rule in (e) turns the measured evidence into a recommendation without a weighted score; whatever it yields, the owner confirms or amends at G2 and the question stays open until then.
