# Phase 1: Executable Foundations and Language Tracer - Research

**Researched:** 2026-11-09
**Domain:** Deterministic-emulator harness engineering (bash 3.2 check runner, C ABI facade, relocated-prefix consumer, fixture/rights/claim records) plus a language-decision tracer (C17 first, Rust after gate G1)
**Confidence:** HIGH for the harness, C17 path and local-toolchain recipes (all probed on this machine this session); MEDIUM for the Rust path (no `rustc` here; manifest and sizes verified, behaviour not run)

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions

### A. Language tracer and decision record (SC5, FND-08)

- **D-01 (tracer shape):** The tracer is a thin real vertical slice, not a throwaway spike: neutral-prefix experimental C header -> facade -> host-free core skeleton -> relocated-prefix C consumer under ASan/UBSan, driven by `scripts/check.sh` with identity record and negative controls. Language-neutral and kept regardless of the outcome: header, consumer, install/relocate CMake, allocation-injection harness, `check.sh`, fixture generator, identity record, digest vectors. Only the core and facade bodies are language-specific. — **Reversibility:** reversible — about 0.3 KLOC is language-specific at Phase 1 exit.
- **D-02 (dual tracer, asymmetric, time-boxed):** Build the **C17 skeleton first** (about 150-250 lines; needs only Apple clang + CMake, so it runs before G1). After G1 is accepted, build the **Rust skeleton** against the same header, consumer and digests. Both are measured on one sheet. Pass/flip thresholds are written **before** measuring. The losing skeleton is deleted at G2. If G1 is declined, the record carries a real C17 result plus "Rust untraced" (matches the Gate Register fallback). Rejected: Rust-only with an untraced C17 "fallback" (self-confirming), and full dual stacks beyond Phase 1.
- **D-03 (decision record):** One page at `.planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md`, in this order: (a) verdict box (recommended language, confidence, status proposed/confirmed/blocked, owner line: confirm Rust / confirm C17 / amend); (b) the five STACK gate criteria with pass/fail, value and evidence link; (c) side-by-side measured table (skeleton LOC, clean and incremental build time, `check.sh` wall time, staticlib size, toolchain download size/time/disk, sanitizer coverage, steps to a wasm build, libfuturo hook delta in CMake lines / new network fetches / hash-pin story); (d) not proven (performance, borrow-checker friction on a shared bus); (e) pre-registered flip triggers; (f) reversal cost by phase; (g) build-system consequence (Cargo + thin CMake, or CMake only). Include one honest "judgement" paragraph. No weighted numeric score.
- **D-04 (research lean):** Independent re-check puts Rust at roughly **55/45** over C17 (research said 60/40). C wins clearly on libfuturo fit; Rust wins modestly on determinism (no UB), reproducible toolchain pinning and WASM (Apple clang has no wasm32 target either, so C needs wasi-sdk/lld, which is also a G1-class acquisition). Strongest counter-case: all sibling repos are C17/CMake, and rustc/LLVM is the largest dependency in the tree. This is advisory; the measured sheet and the owner decide. **G2 stays open.**
- **D-05 (G1 sequencing):** Ask G1 once, up front, as a cheap yes/no with a low-stakes shape: official `rustup-init`, `--profile minimal`, `--no-modify-path`, `RUSTUP_HOME`/`CARGO_HOME` under a git-ignored repo-local directory, `rust-toolchain.toml` channel `1.99.1`, target `wasm32v1-none` (and `wasm32-unknown-unknown` if the owner wants it), removal is `rm -rf`. Never use Homebrew `rust`. Record the toolchain manifest SHA-256 in the identity record. **Before G1** (Apple clang, CMake, Node only): prefix ADR, header, consumer, `check.sh`, identity record, negative controls, ledger, claim records, C17 skeleton, C-side allocation-failure injection, C17 baseline for the build-hook comparison. **After G1**: Rust skeleton, wasm check, gate 2a, measured sheet. A candidate tracer that needs an unaccepted toolchain lives in its own inventory lane (`tracer-rust`), never in `required` with a skip.
- **D-06 (gate 2a, libfuturo build hook):** Scratch clone only (`git clone --local` into the scratchpad); the owner's libfuturo checkout is never edited and nothing is committed upstream. Test two routes against libfuturo's relocated-consumer check: (i) hash-pinned prebuilt staticlib + header as an IMPORTED target with a ~30-line `add_custom_command` calling cargo (primary); (ii) Corrosion 0.6.1 via FetchContent (extra network fetch, needs a pin). Record CMake-line delta, fetches and time. A failed 2a is **not** an automatic veto (libfuturo is a candidate consumer; Phase 5 tests adapter behaviour). Veto only if no route exists without a toolchain the owner declines.
- **D-07 (allocator story, either language):** The core has no heap and no `alloc`. Machine state is fixed size and **all-zero is a valid state**; the facade allocates a zeroed block through the caller hook and calls an in-place `init`. ROM is copied through a second hook call at load. Never construct a large `Machine` by value (a ~270 KiB state overflows debug stacks and wasm). Compile-time assert `align <= 16`. The tracer demonstrates allocation-failure injection at every ordinal inside create and load: each failure returns resource-exhausted, hook counts balance (no leak), and the receiver is preserved. A never-failing hook must make the harness report "no failure observed" (negative control). Rejected: a `#[global_allocator]` bridge, any `Vec` growth in the core.
- **D-08 (panic and wasm):** `panic = "abort"` in facade and runner profiles. The Rust core and facade are `no_std`; the facade defines `#[panic_handler]` under `cfg(not(test))`. Core wasm compile check: `wasm32v1-none` (Rust) or Homebrew `llvm@21` `clang --target=wasm32 -ffreestanding -c` (C, no `wasm-ld` needed). Verify an import-free module (empty imports via Node `WebAssembly.Module.imports`, or `llvm-nm -u` on an object). Native-vs-wasm digest comparison is Phase 4 (RUN-05).

### B. Canonical check command, inventory and negative controls (SC1, FND-01/02/03)

- **D-09 (the command):** `scripts/check.sh`, **bash 3.2 compatible** (macOS `/bin/bash`): no associative arrays, no `mapfile`; use awk/sort/comm. Target about 250 lines; **port to the chosen language at about 300 lines** (libfuturo's is 731). Only flag: `--lane NAME` (default `required`); no per-check filter. Exit codes: 0 pass; 1 check or control failed; 2 environment/precondition (message names the install command, never installs anything); 3 inventory/reconciliation violation; 130/143 cancelled. Stdout: one `PASS|FAIL id Ns` line per row, then `CHECK RESULT: PASS|FAIL (N/N required, M controls, lane=required) run=<id>`. No network inside the check; toolchain acquisition is a separate bootstrap step (G1). Rejected: cargo xtask (language-coupled, dies when the build breaks), just, make, CMake/CTest as runner.
- **D-10 (inventory):** `checks/inventory.tsv`, columns `id, lane, rung, cmd, timeout_s, control_cmd, control_reason, why` (`why` is a failure-class sentence; **[reconciled]** `rung` column added so claims can cite check rungs per D-38). The **runner** writes records, not the checks: one line per row in `build/check/<run_id>/results.tsv` (id, outcome, exit, reason, start_s, dur_s, control_outcome), directory wiped at start, sentinel `RUN-COMPLETE required=N passed=N` written last, EXIT/INT/TERM/HUP trap prints `INCOMPLETE` and forces non-zero if the sentinel is missing. Reason codes from awk reconciliation: `E_MISSING`, `E_SKIPPED` (exit 77 or "skipped" counts as failure in the required lane), `E_CANCELLED`, `E_TIMEOUT`, `E_DUPLICATE`, `E_UNLISTED`, `E_STALE`, `E_ORPHAN` (a `checks/*.sh` or framework-listed test not registered). Wrapper rows around a test framework carry a checked-in `tests.expected` diffed against `cargo test -- --list` + `--list --ignored` or `ctest --show-only=json-v1` (with `--no-tests=error`); no auto-bless. A lint compares the inventory with `git show HEAD:` and fails on any removed id without a `retired` tombstone. Single source of truth: the inventory is not duplicated elsewhere.
- **D-11 (negative controls live in the row):** After the real check passes, the runner runs `control_cmd`, which mutates the live good input (flip a byte, empty the input, impossible expectation) through the same code path. A control passes only if the exit is exactly 1 (defect-detected class) **and** stdout carries `FAIL-REASON: <control_reason>` (a stable token, the right-reason check). Exit 2 (usage/refusal) or 3 (crash) is never a pass. A required row with no control needs `no-control: <reason>` (e.g. fmt); blank is a lint error. Wrapped external tools use a documented output substring instead of a token.
- **D-12 (who checks the checker):** First required row is `checker-selftest`. The runner takes `--inventory/--checks-dir/--out` (a test seam that never touches the real inventory), and the self-test drives the **real runner entry point** against synthetic inventories: all-pass exits 0 (positive control), removed script, unregistered script, skip via exit 77, SIGTERM mid-run, timeout, duplicate id, stale record, extra record, control that exits 0, control that exits 2, wrong reason token. Each case asserts exit code and reason token. Named residual, deferred: mutating a copy of the runner to prove the self-test fails.
- **D-13 (timing and lanes):** Per-row `start_s`/`dur_s` from `$SECONDS` plus a slowest-5 line; build steps are their own rows; no DAG or parallelism in Phase 1. The `lane` column takes `required | scheduled | measured | owner-local | planned`; `check.sh` runs and reconciles one whole lane; rows in other lanes print `NOT RUN BY THIS COMMAND (lane=..): id [failure class]`. Phase 1 lists only fuzz, Miri, perf and wasm-digest as planned rows, each with a failure class. Missing toolchain on a required row is exit 2, never a skip. Rejected: `SKIP_IF_TOOL_MISSING`, commented-out rows.
- **D-14 (CI forward-compat, G5 stays open):** When CI arrives, the one required job has **no path filter and no `if:`** (path-filtered workflows leave required checks Pending; `if:`-skipped jobs report success). Add CODEOWNERS/required-check config when G5 resolves.

### C. The L0 diagnostic, recording format and outputs (SC2, RUN-02, FIX-02)

- **D-15 (what L0 is) [reconciled]:** An original, clearly non-SNES **`diag-l0` toy machine** (table-driven, not a bytecode VM, no fake CPU), content about 32 bytes: magic `SFL0`, version, a few parameters. Per tick it latches input and updates a progress record (`ticks`, `events_applied`, `latch_xor` via `acc=rotl(acc,1)^latch`, a seed-filled 16-byte power-on scratch). Video: raw 15-bit pixel buffer (32x16, or 32x32 when button bit 7 is set), one cell lit per button bit. Audio: raw S16 stereo square wave whose pitch follows the button, silent when idle, with a varying samples-per-frame accumulator (133/134 pattern) so no fixed frame length is baked in (P2). Ticks group 4 per toy frame so mid-frame input changes are observable (anticipates C4). The loader for real SNES content (Phase 3) must refuse `SFL0`, and the toy must refuse ROMs, giving PRF-04 a free refusal test. **Reconciliation:** the language-tracer report proposed LoROM header validation in the skeleton; that is MAC-01 (Phase 3) and would claim SNES behaviour, so it is **out**. The toy is the skeleton's workload.
- **D-16 (expected values):** Hand-derived in a committed expectation file with the arithmetic shown. Never captured from a first run. Expectations and controls must not share a derivation source.
- **D-17 (generation):** The `SFL0` bytes are **not committed**. `scripts/gen-l0.sh` (bash `printf` with octal escapes, `LC_ALL=C`) writes them into `build/` at check time; the annotated field-table text file plus the generator are the "source". The check regenerates and compares to the ledger hash. No assembler in Phase 1 (ca65 vs WLA-DX vs in-repo 65816 generator is a Phase 3 decision; WLA-DX licence is unread). Ledger records generator+spec sha256, tool ids (bash/printf versions), command line, output sha256/size, a two-build identity check, license `original, pending G10`, redistribution `no third-party bytes`. If shell byte-emitting hurts, port the generator at Phase 3 keeping the hash identical.
- **D-18 (input recording format):** ASCII text, LF only. Line 1 `SFREC 1`. Header keys in fixed order: `profile`, `time_unit`, `content_sha256`, `content_size`, `seed` (u64 hex, **required, no default**), `end` (u64). Then `---`, then one event per line `at=<u64> port=<n> state=<4 lowercase hex>`. A state is effective from `at` (inclusive) until the next event. Time is a u64 in the profile's declared `time_unit` (`tick` for `diag-l0`; Phase 3 can declare `master_clock` with the same format). "Frames" are a derived expansion rule owned by the profile, never the format (C4, P14). Strict refusal (exit 2, no run started) on: unknown keys/versions, duplicates, missing keys, CRLF, uppercase hex, non-monotonic times, `at > end`, profile mismatch with the selected profile, content hash mismatch, over-limit counts, trailing garbage. No wall-clock timestamp, author or rerecord count in canonical bytes. **The parser lives in the harness, never in the core** (COR-01); the core only receives `(port, state, time)`. Each replay is create -> load -> power-on from seed -> run -> destroy with no carried state. — **Reversibility:** costly — every later recording and the Phase 3 loader depend on the grammar.
- **D-19 (three outputs and digests):** The core emits three streams and hashes none of them. Progress: fixed-layout record of named u64 fields. Video: per frame, descriptor `{w,h,fmt,stride,field=0,time_consumed}` + raw bytes. Audio: per chunk, `{rate,channels,fmt,samples,time_consumed}` + raw bytes. Each stream has its **own** SHA-256 over little-endian descriptor bytes followed by payload, with a domain-separation prefix (e.g. `sf-video-v0\0`); no combined digest. Digests are computed in the harness and the C consumer, never in the core, so the core cannot grade itself **[reconciled: the language report's "digest inside the core" is dropped; the cross-language oracle is the consumer's digest over the three streams]**. Semantic assertions come first (`progress.ticks==N`, `latch_xor==…`, pixel(x,y,frame)==c, audio total samples, nonzero-sample count in a range, >=2 distinct values, silence while idle); digests are labelled "repeatability observations".
- **D-20 (SHA-256 helper):** A copy-paste single file written independently from FIPS 180-4 (not copied from libfuturo's `src/sha256.c`, per C13). Vectors: empty, "abc", the 448-bit two-block message, lengths 55/56/63/64/65. The harness self-tests them at startup and fails the run on mismatch. A second implementation later (Rust runner) cross-checks against the same vectors.
- **D-21 (three negative controls)** run in an expect-fail wrapper that passes only on exit 1 with the exact failed-assertion-id set (parse error, refusal or crash never pass; the wrapper is itself checked with a correct-expectation control that must fail the wrapper): **No-input** (same header/`end`, zero events vs good expectation E: `latch_xor`, `events_applied`, lit-pixel, tone and non-silence assertions must fail). **Wrong-input** (same event count, times and hold duration, different button: which-button assertions fail; plus a one-tick-shift variant that catches rounding to frames). **Impossible-expectation** (correct input against E-bad with exactly one assertion corrupted per variant: progress+1, one pixel colour bit, audio sample count+1; exactly that assertion fails).
- **D-22 (seed stub):** Seed is a required u64 in the recording header. Run record lists `seed`, `seed_source=recording`, `power_on_policy=l0-splitmix64-v0`. Progress separates power-on-derived from input-derived fields. Same seed -> equal results; different seed -> scratch and progress digest change while input-derived assertions hold. Phase 2 swaps the policy id and fills real RAM with no format change. No host entropy, no default seed.

### D. Identity record, fixture ledger and rights guard (SC3, FND-04, FIX-01/02/04)

- **D-23 (identity record):** `build/check/run-identity.txt`, ephemeral, git-ignored, never committed. `key=value`, `LC_ALL=C`-sorted, first line `format=<prefix>-run-identity-v1`. Binds: `source_commit`, `worktree=clean|dirty`, `source_tree_sha256`, toolchain version strings (compiler, cmake, shell, `uname -sm`), `profile_id`, `seed`, `check_inventory_sha256` + executed-check results, `fixture_ledger_sha256`, per-fixture id and sha256, recording sha256, sha256 of every consumed artifact (lib, header, consumer, runner), and the three output digests, plus the per-claim lines of D-39. `source_tree_sha256` = sha256 of sorted `mode path content-sha256` lines from `git ls-files -z -c -o --exclude-standard`, read from **working-tree bytes**, excluding only ignored files and keeping no other exclusion list. No timestamps (if ever needed, `source_date_epoch=$(git log -1 --pretty=%ct)`), no run_id, no absolute paths (the record is self-grepped for `$PWD` and `/Users/`). Timing lives in a separate `timing.txt`; run_id lives in `results.tsv`. Pick `shasum -a 256` or `sha256sum` once and fail if neither exists. Rejected: commit-only identity, committed record, SLSA/in-toto attestations (no publisher or adversary yet; borrow SLSA's `resolvedDependencies` shape later), JSON.
- **D-24 (staleness check):** The build embeds `build_id` (first 16 hex of the tree hash) as a build input; the facade or consumer prints it. The final validator recomputes the tree hash and requires record tree hash == current tree hash, consumer-printed `build_id` == that hash, and on-disk artifact sha256 == record. The required path wipes `build/check` at start (no incremental reuse). Dirty trees run locally and are recorded precisely; `--require-clean` is for CI and milestone evidence, and any claim record must cite a clean `source_tree_sha256`. No chicken-and-egg: the record never hashes itself and claims cite the tree hash. A record-determinism test (two runs, byte-identical records) is a required row.
- **D-25 (ledger):** `fixtures/LEDGER.tsv`, header row, TAB-separated, awk-parsed, `#` comments allowed. Columns: `id, path, bytes, sha256, kind (fixture|asset|embedded-bytes), origin (original|third-party), storage (generated-build-only|committed|fetched-pinned), source, source_rev (40-hex for third-party), build_cmd (script path, no free text), toolchain (key into the identity record), license (SPDX id, or unselected for original content under G10), redistribution (repo-internal|permitted|denied|unknown), approval (n/a-original | owner:<decision-file> | pending)`. Default: fixtures are build-only and regenerated from in-repo source (zero committed binaries is the goal). Enforcement set is `git ls-files -c -o --exclude-standard`; "binary" = NUL in the first 8000 bytes, or a binary extension, or over 4 KiB of non-text. Every binary needs a row and every row's file must hash to the row (bidirectional). Non-fixture binaries are `kind=asset` rows (no separate allowlist). The runner and checks load content **only by ledger id**. The rights guard also scans history blobs (`git rev-list --objects --all`). Rejected: TOML/JSON, per-file REUSE sidecars (revisit at G10; keep SPDX ids REUSE-compatible), git-lfs.
- **D-26 (rights guard):** One script `check-rights` with a `--root` option so negative controls run on temp repos. Detectors: (a) `.gitignore` first line `*.sfc *.smc *.swc *.fig *.sfrom *.srm *.sav *.spc *.zip *.7z *.rar .env *.pem *.p12 id_*` (accident prevention only; `git add -f` bypasses it; ignored local files are never read); (b) case-insensitive extension/filename denylist over tracked and untracked paths; (c) header heuristic on every unledgered binary (strip a 512-byte copier header when size%1024==512; probe 0x7FC0, 0xFFC0, 0x40FFC0; require checksum + complement == 0xFFFF at +0x1C/+0x1E per the SNESdev ROM-header page; confirmed tier also checks the byte sum), zip/7z/gz/rar magic, and a flag on unledgered binaries of 64 B, 2/8/32 KiB or >=32 KiB; (d) hex/base64 runs decoding to >=2 KiB unless ledgered `embedded-bytes`; (e) about ten in-script secret regexes (PEM private key, `AKIA…`, `ghp_`/`github_pat_`, `xox…`, `sk-ant-`, `AIza…`, generic `password|secret|token = "12+ chars"`) plus a filename denylist (`.env`, `id_rsa`, `.netrc`, `*.keystore`); gitleaks (already installed) as an **advisory** row only, never required, absence printed; (f) ledgered original files are exempt from (c)-(d) by hash. **Rejected: a known-hash denylist** (needs a huge DAT of unclear terms, misses hacks/headered/zipped variants, gives false assurance). Negative controls generate temp repos at runtime: LCG-filled blob with a valid LoROM pair at 0x7FDC; same with copier header; HiROM 128 KiB; same renamed `.dat`; empty `.sfc`; zip magic; 16 B unledgered binary; hex-array blob; secrets built by string concatenation so the test source does not trip the guard. Positive controls: a clean tree and a ledgered generated ROM. Honest limits (written into the docs): cannot catch encrypted/XORed/split/bad-checksum ROMs, IPS/BPS patches, or savestates embedding ROM. It is a tripwire; the real control is "no binary without a ledger row + byte-reproducible regeneration". It is not legal clearance.
- **D-27 (third-party rows stay disabled):** Third-party rows exist in the schema for G3 but a constant disables them in Phase 1. A row passes only with `approval=owner:<existing committed decision file>`, `redistribution=permitted`, a real SPDX licence plus a licence-text copy, a 40-hex `source_rev`, and a matching sha256. Controls: all fields except `approval=pending` must fail, and a hash-match alone must fail ("hash is not permission"). Known limit: an agent can forge an approval cell; real protection needs review/signing and depends on G5.
- **D-28 (neutral prefix, FND-07) [reconciled]:** Criterion: a coined 3-4 letter ASCII token with no dictionary meaning, containing none of the working name's roots nor "super", "snes", "sfc", "famicom", "nintendo" or "friend"; collision-free (crates.io, npm, Homebrew, GitHub code search); never shown to end users. Collision-free is not cleared; it only needs to survive any G11 outcome. **Provisional pick: `zvk`** (`zvk_*` functions, `ZVK_*` macros, header `include/zvk/zvk.h`, package/binary `zvk`, `zvk-run`, recording extension `.zvkr`, save extension `.zvks`, save magic `ZVKS` + version byte), pending a one-minute collision check, which the first plan must do before writing the ADR. The core agent's `px_` was a placeholder only. The ADR `docs/adr/0001-neutral-identifier-prefix.md` is written **before the first exported symbol**. Check (language-neutral): `nm -g --defined-only` on the lib and public-header identifiers match the prefix; package file names carry it; an `identifiers.tsv` registry is validated; a test asserts written recordings/saves start with the registry magic; grep tracked files for `superfriend` outside `.planning/`, `AGENTS.md`, `.claude/` and docs; fail if any exported symbol exists and the ADR is missing. Autonomous default, reversible until the first consumer; the owner may amend. Name clearance (G11) is separate and stays open.
- **D-29 (machinery table):** Four pieces, each with a named failure class: `check-identity` (stale or foreign artifact satisfies a check), the record-determinism test (host path/time leakage), `check-ledger-rights` (unprovenanced binary, ROM, firmware or secret), `check-names` (brand leak into the ABI). Cut: SBOM, SLSA, in-toto, Sigstore, git-lfs, hash DAT, REUSE tooling, separate allowlist. To keep `check.sh` under ~300 lines, these live as separate registered `checks/*.sh` rows, not inside the runner.

### E. Core boundary, facade and refusal (SC4 first half, COR-01, PRF-04)

- **D-30 (separation):** Core and facade are separate directories/crates. The core has an empty dependency list, no `build.rs`, no proc-macros, no build-dependencies (asserted from `cargo metadata` or CMake target link properties). The core is built for a second non-host target in the same gate. Every layer below has a **mutation negative control**: copy the core to a temp dir, plant one violation (an import, a mutable global, a float, an `unsafe`, a clock read), run the real check script on the copy, require non-zero exit plus the expected message.
- **D-31 (Rust-variant enforcement):** `#![no_std]` + `#![forbid(unsafe_code)]`, no `alloc`. `forbid(unsafe_code)` also blocks `no_mangle`, `export_name`, `link_section`. `no_std` alone is not a guarantee (`extern crate std;` compiles), so also compile the core for `wasm32v1-none` (Tier 2, stable, no `std`). Close remaining holes with `clippy::disallowed_types` for `core::sync::atomic::*` and `clippy::float_arithmetic` under `-D warnings`.
- **D-32 (C17-variant enforcement, tested on Mach-O with Apple clang 21):** Compile with `-std=c17 -ffreestanding -nostdinc -isystem $(clang -print-resource-dir)/include -fno-stack-protector -mgeneral-regs-only`. `nm -u` on the object must be a subset of {memcpy, memset, memmove, memcmp} (Mach-O underscores handled). Mutable globals are detected by section size: fail if `__DATA,__data`, `__DATA,__bss`, `__common` or any thread-local section is non-zero (ELF: `.data/.bss/.tdata/.tbss/COMMON`); const tables in `__TEXT,__const`/`__DATA,__const` are allowed. Floats become soft-float libcalls caught by the `nm -u` allowlist. Also scan for `asm`, `__asm__`, `__builtin_readcyclecounter`. Budget a small script per object format if G2 picks C; the allowlist is the thing to review. A banned-token grep (`fopen`, `time(`, `pthread`) is kept **only** as a readable first message, never as the control (it is theatre: defeated by macros and extern redeclaration).
- **D-33 (facade ratchet):** The facade is not held to core strictness; instead its `nm -u` imports are diffed against a checked-in allowlist so any new import needs a deliberate edit. The section-size no-mutable-statics check applies to **both** core and facade (this also makes COR-02 two-instance independence structural from Phase 1; only const tables allowed, no lazy-initialised tables, allocator context per instance, status/refusal text static const strings only).
- **D-34 (facade surface) [reconciled]:** Seven functions, plain parameters, no `struct_size` extension scheme (experimental header, no ABI promise): `zvk_create(const zvk_allocator*, zvk_machine **out)`, `zvk_destroy(zvk_machine **owned)`, `zvk_load(m, bytes, size, const char **refusal_id)`, `zvk_set_input(m, port, state, at)`, `zvk_advance(m, units, zvk_progress*)`, `zvk_read_video`/`zvk_read_audio`, `zvk_status_name`. **Reconciliation:** the facade report's `set_input(port, buttons)` omitted a timestamp, but D-18 makes input a timestamped event, so input carries `at` in the profile's time unit and `advance` takes `units` in that same unit (a generic `run_until`, not "ticks", so the facade is not shaped around the toy). Allocator: **required in Phase 1, no default path, no libc import**; `alloc(ctx, bytes)` returns >=16-byte-aligned memory; `free(ctx, ptr, bytes)` takes the size (as Lua's `lua_Alloc` does, so arenas work); no realloc; the core allocates only in create and load (a test asserts hook counters unchanged across advance). A required allocator makes the wasm/Node host slightly clumsier; add an optional default later when that host needs it. Note for Phase 5 gap list: libfuturo's hooks carry no size on free and promise malloc alignment only.
- **D-35 (status, lifecycle, outputs):** Status codes: OK, INVALID_ARGUMENT, UNSUPPORTED, BUFFER_TOO_SMALL, RESOURCE_EXHAUSTED, BAD_STATE. Refusals also return a static-const `refusal_id` string (e.g. `"content.size"`) that tests assert on (never owned, never freed). Lifecycle: `destroy(&NULL)` is an OK no-op; `destroy(NULL)` is INVALID_ARGUMENT; destroy clears the pointer; `advance` before `load` is BAD_STATE; host serializes calls on one instance; the only host callbacks are the allocator hooks and they must not re-enter the machine. Outputs are **pull and copy-out**, describe the last successful advance, and are idempotent to read: NULL buffer with capacity 0 is a size query (OK, writes `*needed`); NULL with capacity>0 is INVALID_ARGUMENT; capacity too small is BUFFER_TOO_SMALL, writes `*needed`, leaves destination bytes and machine untouched. On every failure out-params are untouched except the documented `*needed`. Zero the whole output struct before filling (no padding leaks into hashes). Rejected: callbacks for video/audio, returning pointers into machine state, hidden audio dequeue, a last-error global, a default `malloc`.
- **D-36 (refusal contract, testable in Phase 1):** Twin-machine test: machines A and B both load good content and advance k units; A then gets a refused load; both advance further; all progress/video/audio must be byte-identical. Refusal causes covered: truncated, oversized, bad magic, unsupported content kind (e.g. a ROM-shaped blob), and unknown profile id at create (`out == NULL`). A refused load on an unloaded instance leaves it unloaded (`advance` still BAD_STATE). Sweep allocation failure at every ordinal inside load: session unchanged and counting hooks show live bytes equal to baseline. Load order: validate on borrowed bytes -> allocate -> copy -> swap pointer -> free old (nothing observable before the swap; peak memory briefly doubles, accepted).
- **D-37 (Phase 4 contract: decide now vs defer):** Write the one-page **behavioural** contract now in the header comments (status semantics, ownership, lifecycle state machine, output idempotence, null/small buffer rules, allocate-only-at-create/load, refusal atomicity); the null/small-buffer and failed-load tests are free once the Phase 1 C consumer exists, making COR-08 documentation plus packaging in Phase 4. **Defer every identifier and extension mechanism** (API/ABI version, behaviour revision, content-identity hash, profile query, state/save format, `struct_size`, capability queries, snapshot, media) per PKG-03. The identity record already binds results to the build, so no `zvk_api_version()` yet. Header text stays marked "experimental, no ABI promise".
- **D-37b (determinism hazards, each tied to a check):** No `HashMap` (absent in `no_std`); no floats (see D-31/D-32); fixed-width integers only in machine state (no `usize`/`size_t`, so wasm32 and native agree); never cast byte pointers to wider types; serialize hashed data field by field little-endian; never hash a struct or pointer. Rust: `overflow-checks = true` in every profile until a measured bottleneck, explicit `wrapping_*`. C: `-fwrapv`, UBSan in tests, `-Wunsequenced`, no side-effecting reads in argument lists. Uninitialised memory (MSan is unsupported on macOS): an allocator-poison differential test, hook fills 0x00, 0xA5, 0x5A and digests must be identical; init the whole state block in create. wasm32 compile doubles as an LP64-assumption lint.

### F. Claims, rungs and profile skeleton (SC4 second half, PRF-02/03/04)

- **D-38 (rungs):** Keep all seven as **evidence kinds, not a strength ranking** (L2 and L3 are unordered; say so plainly): L0 `diagnostic`, L1 `vectors`, L2 `suite`, L3 `register-rom`, L4 `replay`, L5 `owner-local`, L6 `hardware`. Defined in `claims/RUNGS.md` as admissible evidence + forbidden over-claim, two lines each (L0: may claim "harness detects its own failures; same input and profile give the same outputs", may not claim anything about hardware, CPU or PPU; L1: agreement with the vector authors' model on stated cases, not timing/bus/hardware; L2: program-visible results only; L3: only the quirk named in an authored note, a ROM with no mechanical criterion is an observation; L4: "this build, this recording, N frames", not compatibility; L5: informational, never cited by tracked docs or CI; L6: blocked until the owner decides). Citation rule: a claim has `rung=Lk`; each inventory check declares its own `rung` (D-10); the claim's rung must equal the highest rung among its cited checks and at least one cited check must sit at that rung (mechanical rung-inflation stop, P10).
- **D-39 (claim records):** One file per claim at `claims/<slug>.claim` in the same `key=value` format as the identity record (repeated keys make lists; no YAML/JSON). Fields: `id`, `status=current|withdrawn`, `profile`, `rung`, `statement` (one line, <=200 chars), `evidence=` (repeatable; each must be an inventory check id that **passed this run**), `not_tested=` (repeatable, >=1, each specific to the claim), `reviewed=YYYY-MM-DD`. No commit hash in the file (circular); binding is at run time: the identity record gets `claim=<id> rung=Lk/<name> profile=<id> not_tested=<n> claim_sha256=<hash>` beside `source_commit`. The claim checker lives as a registered `checks/*.sh` (awk/grep). The `.claim` extension is internal and brand-free (owner may prefer `.txt`). The Phase 1 L0 claim reads: `id=l0-harness-001`, `profile=diagnostic-only`, `rung=L0`, evidence = the L0 diagnostic and negative-control checks, `not_tested` = any hardware behaviour; any CPU/bus/PPU/APU correctness; any commercial or third-party content; other hosts, platforms, toolchains.
- **D-40 (claim lint):** Scope: `claims/*.claim` (`statement` and `not_tested` lines), `README.md`, `docs/**`, and the claim summary lines the check prints. Excluded: `.planning/` (research record that discusses the banned words), commit/PR text. Matching is case-insensitive and word-bounded, after stripping backtick spans and double-quoted spans. Always banned: `cycle[- ]accurate`, `hardware[- ]accurate`, `bit[- ]perfect`, `perfect(ly)?`, `flawless`, `fully (accurate|compatible|supported)`, `\d+ ?% (compatible|accurate|playable|working)`, `plays? (all|every|most)`, `compatible with (all|most|every)`, `100%`. Additionally banned on `statement=` lines: `works?`, `working`, `accurate`, `accuracy`, `compatible`, `supports?`, `correct(ly)?`. Every `statement` must contain an observable verb (reports, produces, refuses, rejects, matches, fails). Escape hatch: `claim-lint-allow: <term> -- <reason>` on the same line, counted in output. Negative control: `tests/lint/bad/*.txt` (one banned phrase each) must all fail and `good/*.txt` must all pass, plus bad claim fixtures for missing `rung`, empty `not_tested`, unknown evidence id, rung above cited checks, and an unconfirmed profile. Limits (stated in `RUNGS.md`): lexical, English-only, misses synonyms, images and commit text; quoting is a deliberate bypass, so the positive structure (profile, rung, not-tested, cited checks) does the real work and the lint is a tripwire. Rejected: vale, NLP negation parsing.
- **D-41 (profile skeleton):** `profiles/diagnostic-only.profile` (`id=diagnostic-only`, `status=diagnostic-only`, `profile_scoped_claims=none`, `owner_confirmed=no`) plus the PRF-01 field names (`hardware_revision`, `region_timing`, `cartridge_mapping`, `peripherals`, `ipl_source`, `power_on_ram`, `power_on_phase`, `smp_dsp_ratio`) all set to `unset` and marked "reserved: names may change in Phase 3". The `diag-l0` machine profile id is a distinct, clearly non-SNES id under this status. The machine accepts exactly the profile ids it implements; any other returns an `unsupported-profile` refusal naming the requested and supported ids with the session unchanged (snapshot progress counter and output digests before/after the refused call; the same test covers unsupported content). G4 is enforced structurally: a claim whose `profile` is anything but `diagnostic-only` requires a profile file with `owner_confirmed=G4:<date>`; none can exist in Phase 1. Do **not** invent a provisional NTSC profile (that would pre-empt G4). Error codes are descriptive text until the prefix ADR exists.
- **D-42 (surfacing and wording):** End-of-run output prints each claim's rung and its `not_tested` list, then `claims: 1 (L0 x1); no hardware profile confirmed`; never "PASS: works". Wording rule (not a legal decision, G11 stays open): use "Super Nintendo Entertainment System / Super Famicom" only descriptively as the target platform in plain text; no logos, console imagery, or "official/licensed/for Nintendo"; one line "This project is not affiliated with or endorsed by Nintendo."; describe "Superfriendo" as a working name with no clearance implied; claim records and identifiers must not embed the project name (use the neutral prefix after the ADR).

### Claude's Discretion

- Exact file/directory layout beyond the paths named above, the checks' internal script structure, and test naming.
- Whether the C17 skeleton and Rust skeleton share a directory scheme (`core-c/`, `core-rs/`) or use a tracer-only subtree, provided the loser is deletable at G2.
- Whether the history-blob rights scan is a separate row or a flag of `check-rights`.
- The concrete pass/flip thresholds in the language record (they must be fixed before measuring, and the owner may amend them).
- Exact toy `diag-l0` parameter values and the hand-derived expectation numbers (planner/executor derive them and show the arithmetic).

### Deferred Ideas (OUT OF SCOPE)

- Fuzz lane for the recording parser, Miri for the facade (scheduled lane; planned row only).
- CODEOWNERS / required-check configuration and signed approvals for ledger `approval` cells (after G5).
- Mutating a copy of the runner to prove the checker self-test (named residual).
- Porting `check.sh` into the chosen language at ~300 lines.
- Native-vs-wasm digest equality (Phase 4, RUN-05); optional default allocator for the wasm/Node host (when that host exists).
- Choosing the Phase 3 diagnostic assembler (ca65 vs WLA-DX vs in-repo 65816 byte generator); WLA-DX licence unread.
- SLSA/in-toto provenance, SBOM, REUSE tooling (revisit at release/G10).
- Unverified items to confirm during planning: CTest `SKIP_RETURN_CODE` semantics; LSMV (lsnes) RTC-seed handling; rustup component-hash verification and download sizes (measure); the agent-fetched `channel-rust-1.99.1.toml.sha256` value; C `nm`/section recipe on ELF.
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| FND-01 | One canonical local command runs the fast required checks, non-zero on failure | `scripts/check.sh` under `/bin/bash` 3.2 (verified 3.2.57); background-plus-`wait` signal handling and marker-file timeout (Pitfalls 1-3); no `timeout` binary on stock macOS (Pitfall 2) |
| FND-02 | Exact inventory; missing/skipped/cancelled required check fails visibly | `checks/inventory.tsv` + awk/sort/comm reconciliation (D-10); CTest returns 0 when a test is skipped, so wrapped CTest rows need explicit parsing (Pitfall 4); `--no-tests=error` verified rc=8 |
| FND-03 | Negative control per important check (no-input, wrong-input, impossible-expectation) | Control-in-row design (D-11), `checker-selftest` driving the real runner via `--inventory/--checks-dir/--out` (D-12), closed-form hand derivation of expectations (Code Example 5) |
| FND-04 | Per-run identity record binds results to source/build/fixture | D-23/D-24 recipe; `git ls-files -z -c -o --exclude-standard` read loop verified in bash 3.2; sanitizer objects carry extra data sections so identity/purity checks need plain objects (Pitfall 6) |
| FND-07 | Neutral internal prefix chosen before first ABI symbol | **Collision probe run: `zvk` is NOT clean** (see Open Question 1); probe commands and a cleaner candidate supplied |
| FND-08 | Language/build decision recorded with tracer evidence, owner-confirmed | `LANGUAGE-DECISION.md` structure (D-03); measured items with exact download sizes for Rust 1.99.1; pre-registered threshold proposals (A4); STACK criterion 5 deviation noted (Open Question 3) |
| FIX-01 | Every fixture has a ledger entry; hash is not permission | `fixtures/LEDGER.tsv` + bidirectional check (D-25); third-party rows disabled (D-27) |
| FIX-02 | Early diagnostics original, generated from in-repo source, toolchain recorded | `scripts/gen-l0.sh` via bash `printf` octal/hex escapes (verified byte-exact in 3.2); two-build identity check |
| FIX-04 | No commercial ROMs/saves/credentials/firmware in source or CI | `check-rights` tripwire (D-26): BSD grep `-E` with `\b` verified; gitleaks 8.30.1 present as advisory row |
| PRF-02 | Claims name profile, rung, not-tested; no unqualified "works" | `.claim` records + lint (D-39/D-40); BSD `grep -Ei` word-bounded recipe verified |
| PRF-03 | Evidence rungs defined; claim cites its rung | `claims/RUNGS.md` + rung/inventory cross-check (D-38) |
| PRF-04 | Refuse unsupported content/profile, session unchanged | Twin-machine test + allocation-failure sweep inside load (D-36); status/refusal contract (D-35) |
| COR-01 | Core does no file/clock/device/thread/global access | C17: freestanding compile + `nm -u` allowlist + section **allowlist** (verified); Rust: `no_std` + `forbid(unsafe_code)` + `wasm32v1-none` compile (documented); mutation controls (D-30) |
| RUN-02 | Timestamped-event input recording from fresh isolated state | `SFREC`-style ASCII grammar (D-18), strict-refusal parser in the consumer/harness (never the core); see Open Question 2 on magic naming |
</phase_requirements>

## Summary

Phase 1 is a harness-and-evidence phase with almost no emulation: the "machine" is the non-SNES `diag-l0` toy. The hard parts are not the toy; they are (1) a bash 3.2 check runner whose own failure modes (skips, cancellation, timeouts, stale records) are tested, (2) a facade/consumer boundary whose negative controls detect the right failure for the right reason, (3) records (identity, ledger, claims, profile) that cannot be satisfied by stale or unprovenanced inputs, and (4) a language tracer that measures instead of asserting. CONTEXT.md fixes almost every design choice. This research therefore concentrates on what the planner cannot get from CONTEXT: **empirical verification of the recipes on this exact machine, corrections where a locked decision's stated mechanism differs from reality, and sequencing around gate G1.**

Everything on the C17 path was probed locally and works: Apple clang 21.0.0 freestanding compile, `nm -u` allowlist, Mach-O and ELF section inspection, a relocated-prefix CMake consumer under ASan+UBSan, CTest skip/empty-suite semantics, and wasm32 object checks via Homebrew `llvm@21`. The Rust path cannot be run (no `rustc`, G1 open), but the 1.99.1 channel manifest was downloaded and hashed, component sizes were measured (about 108 MB compressed for host + `wasm32v1-none` + clippy + rustfmt), and a G1-relevant trap was found: rustup's `minimal` profile does **not** include clippy or rustfmt, which D-31 depends on.

Several locked decisions need a small correction or a flag, none of which changes their intent (full list in "Verified Corrections and Flags"): the provisional prefix `zvk` collides (RISC-V "Zvk" extension macros in simulators, 18 GitHub repos including Vulkan wrappers, npm scope `@zvk` taken); the recording magic `SFREC`, toy magic `SFL0` and digest domain `sf-video-v0` embed `sf`, which sits awkwardly with D-28's neutrality criterion; the no-mutable-statics section check must run on un-instrumented objects because ASan/UBSan objects legitimately contain `__DATA,__data`; the per-row `timeout_s` cannot use `timeout` (absent on stock macOS); LeakSanitizer is unsupported on macOS so the counting allocator hooks are the only leak oracle; and CTest's exit code is 0 for a skipped test.

**Primary recommendation:** Plan this as a walking skeleton in dependency order: (a) neutral-prefix ADR and repo skeleton, (b) `check.sh` runner + inventory + `checker-selftest`, (c) toy spec, SHA-256, recording parser, generator and hand-derived expectations, (d) header + C17 core + facade + relocated consumer with the three controls, allocation-failure sweep and refusal twin test, (e) ledger/rights/claims/profile/identity machinery, (f) language-decision scaffold with pre-registered thresholds, then (g) a G1-blocked lane for the Rust skeleton, wasm check, gate 2a and the measured sheet, ending at an owner decision checkpoint for G2. Everything in (a)-(f) needs only tools already installed.

## Project Constraints (from CLAUDE.md / AGENTS.md)

Treated with the authority of locked decisions. `./.claude/CLAUDE.md` says "Read `AGENTS.md` first" and that its Technology Stack section is a research hypothesis, not a decision.

- No commercial ROMs, private saves, credentials or protected firmware in source or public CI; fixtures need explicit source, exact identity and license; a matching hash proves identity, not permission (AGENTS.md).
- Deterministic core is separate from host files, clocks, controller handling, audio devices, windowing (AGENTS.md).
- Small, flat dependency tree; copy small helpers with provenance and ownership; no third-party code copied while the licence is unselected (AGENTS.md; ROADMAP "handled by avoidance").
- Describe accuracy only by profile and evidence; a green unit suite, another emulator's output or a repeatable hash alone does not prove accuracy (AGENTS.md).
- One canonical local command aligned with the fast required CI path; negative controls on important checks; skipped or missing evidence visible (AGENTS.md).
- Record input timing and machine profile; observe progress, raw video and raw audio separately; semantic assertions alongside hashes (AGENTS.md).
- Reversible choices are autonomous defaults; `blocking-human` choices (G1 toolchain, G2 language, G10 licence, G11 name) are never silently accepted (AGENTS.md; CLAUDE.md).
- Do not copy another emulator's tables/API/licence; no licence is selected, so do not import libfuturo's (CLAUDE.md "Licensing").
- Do not edit the owner's libfuturo checkout; scratch clone only (CONTEXT D-06).
- GSD workflow: file-changing work goes through a GSD command (CLAUDE.md "GSD Workflow Enforcement").
- No project skills exist (`.claude/skills/` and `.agents/skills/` absent).

## Architectural Responsibility Map

The usual browser/SSR/API tiers do not apply. Tiers here are the layers the tracer is meant to separate.

| Capability | Primary Tier | Secondary Tier | Rationale |
|------------|-------------|----------------|-----------|
| Run/reconcile checks, write results/identity/timing records | Harness (bash runner) | Records | Must survive a broken build and stay language-neutral (D-09); the runner, not the checks, writes records (D-10) |
| Toy machine state, per-tick update, video/audio/progress production | Core (host-free) | - | COR-01: no file/clock/device/thread/global access; all-zero valid state (D-07) |
| Allocator hooks, create/load/destroy, copy-out outputs, status/refusal ids | Facade (C ABI) | Core | Only layer allowed host imports; ratcheted by `nm -u` allowlist (D-33) |
| Recording parse + strict refusal, input expansion, SHA-256 digests, semantic assertions, allocation-failure injection | Consumer/harness (C) | - | Core must not grade itself and must not parse files (D-18, D-19) |
| Fixture bytes (`SFL0`) | Generator script | Ledger | Generated into `build/` only; ledger records generator+spec hash (D-17) |
| Rights tripwire, ledger bidirectional check | Harness check script | Records | Failure class: unprovenanced binary/ROM/secret (D-29) |
| Identity record, staleness validation | Harness check script | Build (embeds `build_id`) | Failure class: stale/foreign artifact (D-24) |
| Claims, rungs, profile skeleton, claim lint | Records (text) | Harness lint | Claims are data; lint is a tripwire, structure does the work (D-40) |
| Prefix ADR, `identifiers.tsv`, `check-names` | Records | Harness | Brand-leak failure class (D-28/D-29) |
| Language decision record, measured sheet | Records | Harness (measured lane) | Owner-facing evidence (D-03) |

## Standard Stack

No third-party libraries or crates. Phase 1 uses only tools already on the machine, plus (after G1) the official Rust toolchain.

### Core (locally verified 2026-11-09)

| Tool | Version | Purpose | Notes |
|------|---------|---------|-------|
| `/bin/bash` | 3.2.57 | `check.sh` and `checks/*.sh` | `#!/bin/bash` (NOT `#!/usr/bin/env bash`: Homebrew bash is first on PATH and would mask 3.2 incompatibilities). `declare -A` and `mapfile` fail; `set -u` + empty array expansion fails (`a[@]: unbound variable`) [VERIFIED: local run] |
| Apple clang | 21.0.0 (clang-2100.1.1.101), target arm64-apple-darwin25.6.0 | C17 core/facade/consumer; ASan+UBSan | `-fsanitize=address,undefined` works; LSan does not (Pitfall 5) [VERIFIED: local run] |
| CMake / CTest | 4.4.3 | Install/relocate/consumer scaffolding, consumer test runner | `cmake_minimum_required(VERSION 3.25)` floor matches libfuturo [VERIFIED: libfuturo/CMakeLists.txt:1] |
| Ninja | present (`/opt/homebrew/bin/ninja`) | Generator | Used in prototype |
| git | 2.41.0 | `ls-files`, tree hash, history scan, scratch clone | |
| awk | BWK "awk version 20200816" | Reconciliation, record parsing | No u64 math: `printf "%d", 18446744073709551615` prints 9223372036854775807; doubles lose integers past 2^53 [VERIFIED: local run]. `length(array)` works |
| `shasum -a 256` / `/sbin/sha256sum` | both present, identical output | Hash pick (D-23: pick once) | `/sbin/sha256sum` ("sha256sum (Darwin) 1.0") is native and avoids Perl start-up per call; either is acceptable [VERIFIED: local run] |
| BSD grep | 2.6.0-FreeBSD | Claim lint, rights guard | `grep -Ei '\bperfect(ly)?\b'` works and does not match "imperfect"; no `-P` [VERIFIED: local run] |
| Node | v26.10.0 | Wasm module import check | `WebAssembly.Module` loads a relocatable `.o` (Pitfall 9) |
| Homebrew `llvm@21` | clang, `llvm-nm`, `llvm-objdump`, `llvm-size`, `llvm-readobj`, `llvm-objcopy`; **no `wasm-ld`** | ELF/wasm object inspection and wasm32 object compile | [VERIFIED: local run] |
| gitleaks | 8.30.1 | Advisory secret-scan row only | Never required; absence printed (D-26) |
| perl | `/usr/bin/perl` | Optional sub-second timing in the measured lane | `/bin/date +%s%N` also works on this Darwin 25.6.0 (microsecond-resolved) but is not portable to older macOS [VERIFIED: local run; portability ASSUMED] |

Avoid depending on: `timeout`/`gtimeout` (Homebrew coreutils, absent on stock macOS), `jq` (present as `/usr/bin/jq` here but not a project-guaranteed tool), GNU `date`/`sed`, `shellcheck` (not checked).

### Rust toolchain (post-G1 only; not installed)

| Item | Value | Provenance |
|------|-------|------------|
| rustup-init (aarch64-apple-darwin) | rustup 1.29.3, 11,408,656 bytes, published sha256 `63752a1919a3a4793173ec70f8f212621a7ce38ba6a246095984482f4de20f9f` | [VERIFIED: static.rust-lang.org `release-stable.toml`, HEAD, `.sha256`] |
| Channel manifest `channel-rust-1.99.1.toml` | date 2026-10-15; sha256 `fb152be80975c194aa5fc684b2aec3a6e14e2b855efe2faa4e5f8ae6e590f463` (I downloaded the file and hashed it; equals the published `.sha256`, same host so integrity-only) | [VERIFIED: local download] |
| Compressed download, host | rustc 50.7 MB + cargo 9.0 MB + rust-std 30.7 MB = 90.4 MB (xz) | [VERIFIED: HEAD content-length on manifest `xz_url`s] |
| Additional | `wasm32v1-none` rust-std 13.0 MB; `clippy-preview` 2.8 MB; `rustfmt-preview` 1.5 MB (`wasm32-unknown-unknown` 23.2 MB and `wasm32-wasip1` 24.5 MB if wanted) | [VERIFIED: same] |
| Total for the D-05 shape + clippy + rustfmt | about 107.7 MB xz; unpacked disk size not measured (measure after G1) | derived |
| Versions inside 1.99.1 | rustc 1.99.1 (58cf8f9c3 2026-10-13), cargo 0.100.0, clippy 0.1.99, rustfmt 1.10.0 | [VERIFIED: manifest] |
| `minimal` profile contents | `["rustc", "cargo", "rust-std", "rust-mingw"]` -- **no clippy, no rustfmt** | [VERIFIED: manifest `[profiles]`] |
| `wasm32v1-none` | Tier 2, W3C Core 1.0 only (+ mutable-globals), `target-cpu=mvp`, no `std`, only `core`/`alloc` | [CITED: doc.rust-lang.org/rustc/platform-support/wasm32v1-none.html] |
| `RUSTUP_AUTO_INSTALL` | default `1`; `0` disables auto-install of a missing active toolchain | [CITED: rust-lang.github.io/rustup/environment-variables.html] |
| `rust-toolchain.toml` | `[toolchain]` keys `channel`, `path`, `profile`, `components`, `targets`; `channel` accepts `1.99.1`; `components`/`targets` add to the profile | [CITED: rust-lang.github.io/rustup/overrides.html] |

**Installation (post-G1, owner-approved only):** follow D-05; additionally request `--component clippy --component rustfmt` (or `components = ["clippy", "rustfmt"]` in `rust-toolchain.toml`). Whether `rustup-init` accepts `--profile minimal --no-modify-path` is `[ASSUMED]` (A1): the rustup book page I fetched documents only `--default-toolchain none -y`. Confirm with `rustup-init --help` after G1 before writing the bootstrap script.

### Alternatives Considered

| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| `timeout`/`gtimeout` | bash background job + watchdog + marker file (Code Example 3) | Needed because `timeout` is absent on stock macOS |
| `perl -e 'alarm'` | watchdog | `alarm`+`exec` kills only the exec'd process, not a process group; acceptable fallback |
| `ctest --show-only=json-v1` + jq/node | `ctest -N` + awk | Text listing is enough for a `tests.expected` diff and adds no parser dependency |
| CTest `SKIP_RETURN_CODE` | do not use it | Skipped tests exit 0 overall (Pitfall 4) |
| cargo xtask / just / make / CTest as runner | bash `check.sh` | Locked by D-09 |

## Package Legitimacy Audit

No packages are installed from npm, PyPI or crates.io in this phase (zero third-party crates/libs, D-30/D-31; helpers copied or independently written). The `package-legitimacy` gate therefore has nothing to check.

| Package | Registry | Age | Downloads | Source Repo | Verdict | Disposition |
|---------|----------|-----|-----------|-------------|---------|-------------|
| (none) | - | - | - | - | n/a | - |

**Packages removed due to [SLOP] verdict:** none
**Packages flagged as suspicious [SUS]:** none

The only external acquisition is the Rust toolchain from `static.rust-lang.org` (official host) after G1. The channel manifest hash above is the thing to pin in `rust-toolchain.toml`'s bootstrap script and record in the identity record (D-05). Do not use Homebrew `rust`.

## Architecture Patterns

### System Architecture Diagram

```
                       scripts/check.sh --lane required   (bash 3.2, no network)
                                     |
                       wipe build/check ; compute source_tree_sha256 (git ls-files -z -c -o)
                                     |
                         read checks/inventory.tsv (single source of truth)
                                     |
          +--------------------------+---------------------------------------------+
          | for each row in lane (sequential, timed, timeout via watchdog)          |
          |   run cmd -> exit/reason -> results.tsv ; then run control_cmd          |
          |   control must exit exactly 1 AND print "FAIL-REASON: <token>"          |
          +--------------------------+---------------------------------------------+
                                     |
   +-------------+-------------+-----+------+------------------+----------------------+
   |             |             |            |                  |                      |
 checker-    gen-l0.sh      cmake build   check-rights     check-ledger          claims / profile
 selftest    (SFL0 bytes   (plain objs   (denylist,        (every binary has     lint + rung/
 (drives     -> build/,     for purity;   header heuristic, row; hash matches;  cited-check cross
 real runner hash vs        sanitized     secrets; temp-   third-party rows      check (reads
 on synthetic ledger)       objs for      repo controls)   disabled)             results.tsv)
 inventories)               tests)
                 |
                 v
   core (host-free, no heap)  <--  facade (7 functions, allocator hooks, copy-out)
                                        |
                       cmake --install -> prefix -> MOVE prefix (old path gone)
                                        |
        relocated C consumer (ASan+UBSan):  parse recording (strict) -> create -> load ->
        set_input(at) / advance(units) -> read progress/video/audio -> per-stream SHA-256
        -> semantic assertions (E) ; controls: no-input / wrong-input / impossible-expectation
        -> twin-machine refusal test ; allocation-failure sweep ; poison differential
                                        |
        final validator: recompute tree hash == record == consumer-printed build_id;
        artifact sha256 == record; claims cite checks that PASSED this run
                                        |
        build/check/{results.tsv, run-identity.txt, timing.txt} ; "CHECK RESULT: PASS|FAIL ..."
```

### Recommended Project Structure

Names beyond those in CONTEXT are Claude's-discretion suggestions.

```
scripts/
  check.sh                 # runner (~250 lines, bash 3.2)
  gen-l0.sh                # SFL0 generator (printf escapes, LC_ALL=C)
checks/
  inventory.tsv            # id lane rung cmd timeout_s control_cmd control_reason why
  *.sh                     # one script per registered check; each registered (E_ORPHAN otherwise)
  tests.expected           # for wrapper rows around ctest
fixtures/
  LEDGER.tsv
  l0/                      # annotated field-table spec text + hand-derived expectations
core-c/                    # tracer candidate A (deletable at G2)
core-rs/                   # tracer candidate B, lane tracer-rust, post-G1 (deletable at G2)
include/<prefix>/<prefix>.h
consumer/                  # C consumer + recording parser + sha256.c + assertions + alloc harness
cmake/                     # install/relocate scaffolding
claims/  RUNGS.md  *.claim
profiles/diagnostic-only.profile
docs/adr/0001-neutral-identifier-prefix.md
docs/identifiers.tsv       # registry: prefix, magics, extensions, domain strings
tests/lint/{good,bad}/
.planning/phases/01-.../LANGUAGE-DECISION.md
build/                     # git-ignored
```

### Pattern 1: Runner owns the records; checks only exit and print a token
**What:** The runner measures, writes `results.tsv`, reconciles against the inventory with `awk`/`sort`/`comm` under `LC_ALL=C`, and writes the sentinel last; checks never write their own pass records (D-10).
**When to use:** every row.
**Rule of thumb for bash 3.2:** run each child as `cmd & pid=$!; wait $pid` so a trapped SIGTERM interrupts promptly; use a marker file written by the watchdog to distinguish timeout from child failure (Code Example 3).

### Pattern 2: Control inside the row, right-reason token
**What:** `control_cmd` mutates the live good input through the same code path; passes only on exit 1 plus `FAIL-REASON: <token>` (D-11). Exit 2/3 never pass.
**Why:** a control that fails for any reason proves nothing; this is the failure class "oracle that never fails / fails for the wrong reason".

### Pattern 3: Consumer-as-oracle, core grades nothing
**What:** The C consumer hashes the three streams and runs semantic assertions; both candidate cores must yield identical digests for the same content, recording and seed (D-19; CONTEXT Integration Points). This is the cross-language equivalence test that makes the language tracer meaningful.
**Implication:** serialize hashed data field-by-field little-endian, zero the whole output struct before filling, fixed-width integers only (D-37b).

### Pattern 4: Allocation-failure injection by ordinal
**What:** Counting allocator hook with a `fail_at` ordinal. Sweep `n = 1..N_observed` over create and load; for each: expect `RESOURCE_EXHAUSTED`, hook live-bytes back to baseline, receiver unchanged. Then run with `fail_at = never` and assert the harness reports "no failure observed" (negative control for the harness) (D-07, D-36).
**Leak oracle:** the hook counters only (Pitfall 5).

### Pattern 5: Relocated-prefix proof
**What:** build+install to prefix A, **move** A to B (so A no longer exists), configure/build/run the consumer against B with `find_package(... CONFIG NO_DEFAULT_PATH PATHS B)`. Assert (in the consumer's CMake or script) that the imported library path is under B (Pitfall 7). [VERIFIED: local prototype, 0.64 s lib configure+build+install, 0.59 s consumer configure+build+ctest under ASan+UBSan.]

### Anti-Patterns to Avoid
- **Running the section/purity check on sanitizer objects:** they contain `__DATA,__data` by design (Pitfall 6).
- **Banned-token grep as the control:** D-32 already calls it theatre; keep only as a readable first message.
- **Hash of the working tree computed after the build writes into tracked paths:** `build/` must be git-ignored and nothing in the build may write into tracked/untracked-non-ignored directories.
- **Using `usize`/`size_t` or `HashMap`/floats in machine state:** D-37b.
- **Letting the loser skeleton leak into shared code:** keep header, consumer, CMake install/relocate and digests language-neutral (D-01).

## Don't Hand-Roll

"Hand-roll" is inverted in this project (owner prefers small copied/independently-written helpers over dependencies). This table lists what NOT to build, what to reuse from the platform, and what to write once.

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Timeout for a check row | A new supervisor program | bash background + `wait` + marker-file watchdog (Code Example 3) | `timeout` absent on stock macOS; foreground children block traps |
| Test inventory for wrapped suites | A JSON parser, auto-bless | `ctest -N` listing diffed against checked-in `tests.expected` (awk) | Listing is stable text; auto-bless defeats the inventory |
| Tree identity | A custom file walker | `git ls-files -z -c -o --exclude-standard` + `shasum`/`sha256sum` over sorted `mode path sha` lines | Honors `.gitignore` exactly once; NUL-safe (read loop verified in 3.2) |
| Machine-code purity check | Source grep as primary control | Object-level `nm -u` allowlist + section allowlist (Code Example 1-2) | Defeated-by-macro grep is theatre (D-32) |
| Known-ROM hash denylist | DAT-file matching | Ledger-or-fail + header/magic heuristics (D-26) | Rejected in CONTEXT; false assurance |
| SBOM / SLSA / in-toto / Sigstore / git-lfs / REUSE tooling / vale | Any of them | Nothing in Phase 1 | Cut by D-29/D-40 |
| u64 arithmetic or hex parsing | awk | C in the consumer; `printf`/`xxd` for byte emission only | awk doubles; `%d` saturates at 2^63-1 (verified) |
| SHA-256 | A dependency or libfuturo's `src/sha256.c` | One independently written FIPS 180-4 file (D-20) | Licence unselected; vectors below are tool-independent oracles |
| Leak detection | LSan | Counting hooks (Pitfall 5) | LSan unsupported on macOS |

**Key insight:** every piece of machinery must name a failure class (D-29). If a planned task cannot name one, cut it.

## Verified Corrections and Flags (CONTEXT vs reality)

All rows were probed this session unless marked. None reverses a decision; each tells the planner what to write into plans or what to put to the owner.

| # | CONTEXT item | Finding | Action |
|---|--------------|---------|--------|
| 1 | D-28 provisional prefix `zvk`, "collision-free" criterion | crates.io, PyPI, Homebrew formula/cask: free. npm unscoped `zvk`: free, **but scope `@zvk` is in use** (`@zvk/mcp-kit`). GitHub: 18 repos whose names match `zvk`, including Vulkan wrappers (`lwjglgamedev/zvk` Zig, `LiuZhichang/ZVK`). Code search: `ZVK_`/`zvk_` macros exist in RISC-V simulator sources (RISC-V "Zvk" vector-crypto extension). A Vulkan renderer named `zvk` in the same process as an emulator host is a plausible symbol collision. | Open Question 1: re-run probe on 3-5 candidates in the first plan; clean candidate found: `xkq` (crates/npm/PyPI/Homebrew free; the 6-8 GitHub repos named `xkq` are personal/profile repos; code-search hits are Fortran substrings like `ikq`). `vqz`: PyPI taken. Choose by the D-28 criterion and record probe output in the ADR |
| 2 | D-18 `SFREC 1`, D-15 `SFL0`, D-19 `sf-video-v0\0` vs D-28 (prefix must not contain "sfc"/"super"/working-name roots; recordings use extension `.zvkr`; "a test asserts written recordings/saves start with the registry magic") | `SF` evokes Super Famicom and is the first two letters of the working-name roots; the recording magic also contradicts the registry-magic test as written | Open Question 2: derive recording magic, toy content magic and digest domain strings from the final prefix and list them in `docs/identifiers.tsv`; do this before the first magic byte is written (FND-07's "before any is produced") |
| 3 | D-32: "Floats become soft-float libcalls caught by the `nm -u` allowlist" | On arm64 Mach-O with `-mgeneral-regs-only`, a `double` function is a **hard compile error** ("requires 'double' type support, but ABI 'darwinpcs' does not support it"). On x86_64 (Mach-O and ELF) it compiles and emits an undefined `___muldf3`/`__muldf3` | Both are caught; the control for "a float" should accept either failure mode (compile error or non-allowlisted undefined symbol) |
| 4 | D-32/D-33: section-size check for mutable statics | Objects built with `-fsanitize=address,undefined` contain `__DATA,__data` (672 bytes for a trivial core), `__DATA,__asan_globals`, `__mod_init_func`. Plain objects: `__TEXT,__text`, `__TEXT,__const`, `__TEXT,__cstring`, `__DATA,__const` (static const pointer tables land here), `__LD,__compact_unwind`, `__DWARF,*` at `-g` | Run purity/section checks on a **dedicated plain compile** (same flags as in D-32, no sanitizers). Use an **allowlist** of permitted sections and fail on anything else, rather than a denylist |
| 5 | D-32 `asm`/`__asm__` scan | Inline `__asm__ volatile("mrs ...")` compiles under the freestanding flags and is invisible to `nm -u` and section checks (disassembly shows `mrs x0, CNTVCT_EL0`) | Keep the token scan as a readable message and add an `llvm-objdump -d` scan for system-register/syscall opcodes (`mrs`, `msr`, `svc` on arm64; `rdtsc`, `syscall` on x86) as a second layer; name the residual hole |
| 6 | D-09/D-10 `timeout_s` per row | `timeout`/`gtimeout` exist here only via Homebrew coreutils (`/opt/homebrew/bin`); `setsid` absent | Implement the watchdog in bash (Code Example 3) |
| 7 | D-10 `E_SKIPPED` for exit 77, wrapped CTest | `ctest` exits **0** when a test with `SKIP_RETURN_CODE 77` skips (output: "The following tests did not run: ... (Skipped)"). Empty suite: rc 0 without flag, rc **8** with `--no-tests=error` | Do not use `SKIP_RETURN_CODE`; wrapper must fail on any "Skipped"/"Not Run" line and diff `ctest -N` against `tests.expected`; always pass `--no-tests=error` |
| 8 | D-07 "hook counts balance (no leak)" | LeakSanitizer is not supported: with `ASAN_OPTIONS=detect_leaks=1` the process aborts (rc 134, "detect_leaks is not supported on this platform") | Never set `detect_leaks=1`; counting hooks are the leak oracle; document it in the harness |
| 9 | D-08 "Node `WebAssembly.Module.imports` on an object" | Node compiles a relocatable wasm `.o`; for a freestanding core it reports one import: `env.__linear_memory` (memory kind), an artefact of being unlinked. Apple/Homebrew clang 21 wasm32 defaults to bulk-memory, so `memcpy` becomes `memory.copy`, not an import. With `-mcpu=mvp` (matches Rust `wasm32v1-none`) `llvm-nm -u` shows `U memcpy` | Compile the C wasm check with `-mcpu=mvp`; define "import-free" as undefined symbols subset of the same {memcpy, memset, memmove, memcmp} allowlist (via `llvm-nm -u`) and, if Node is used, imports subset of {`env.__linear_memory`} |
| 10 | D-31 Rust: `--profile minimal` | `minimal` has no clippy/rustfmt; D-31's `clippy::disallowed_types`/`float_arithmetic` and a fmt row need them | Add components; budget +4.3 MB; pin in `rust-toolchain.toml` |
| 11 | D-05/D-09 "No network inside the check" with `rust-toolchain.toml` | rustup auto-installs a missing pinned toolchain by default (`RUSTUP_AUTO_INSTALL` default 1) | `check.sh` exports `RUSTUP_AUTO_INSTALL=0` for any `tracer-rust` row and verifies `rustc --version` equals the pin, exit 2 otherwise |
| 12 | STACK gate criterion 5 (native vs `wasm32-wasip1` runner digests match) | CONTEXT D-08 defers digest equality to Phase 4 (RUN-05); Phase 1 evidence is a core wasm compile/import check only | `LANGUAGE-DECISION.md` criteria table must mark criterion 5 "deferred to Phase 4 by D-08; Phase 1 evidence: import-free wasm object" -- do not report it as passed |
| 13 | D-06 gate 2a scratch libfuturo spike | libfuturo's `cmake/NesturbatorProbe.cmake` pins `_nesturbator_commit "2338608ab184f040620a30d17756f5e06a42d4e3"` from `"https://github.com/szTheory/nesturbator.git"`, forbids `FETCHCONTENT_SOURCE_DIR_NESTURBATOR` ("not allowed; use the pinned public source"), and `docs/development.md` says the first configure needs network access to the public `szTheory/nesturbator` repository. A scratch clone therefore needs GitHub access (or the pinned source already in its build tree) | Plan 2a with network permitted for the scratch clone only, and record "fetches: nesturbator (pre-existing), Corrosion (new)" in the sheet; libfuturo requires Darwin/arm64 ("The canonical command rejects other OS and architecture combinations") which this machine is |
| 14 | D-17 bash `printf` generation | `printf` octal (`\123`) and hex (`\x53`) escapes both emit exact bytes in `/bin/bash` 3.2 builtin, including `\000` and `\377` | Safe to use; keep `LC_ALL=C` |
| 15 | D-13 `$SECONDS` timing | 1-second resolution: too coarse to compare C vs Rust build times (C prototype builds in about 0.6 s) | Runner keeps `$SECONDS`; the measured-lane sheet uses `/bin/date +%s%N` or `perl -MTime::HiRes` |

## Common Pitfalls

### Pitfall 1: Trapped signals are deferred while a foreground child runs
**What goes wrong:** D-10's "SIGTERM mid-run -> INCOMPLETE and non-zero" fires late or never.
**Why:** bash defers trap execution until the foreground command finishes. Measured: `sleep 4` in the foreground, TERM sent at 1 s, trap fired at 4 s; with `sleep 4 & wait $pid`, the trap fired at 1 s [VERIFIED: local run, /bin/bash 3.2].
**How to avoid:** always `cmd & pid=$!; wait $pid`; the trap kills `$pid` then exits 143. Cover it in the `checker-selftest` SIGTERM case.
**Warning signs:** self-test SIGTERM case passes only when the child is short.

### Pitfall 2: Timeout detection by "is the watchdog still alive" returns the child's signal status
**What goes wrong:** a naive `kill -0 $watchdog` test reported rc 143 instead of 124 because the watchdog subshell was still in its post-TERM `sleep 1` [VERIFIED: local run].
**How to avoid:** the watchdog creates a marker file before it sends TERM; the runner checks the marker, maps to `E_TIMEOUT`, and removes it. Reap the watchdog with `kill` + `wait`. Do not rely on `timeout(1)`.

### Pitfall 3: `set -u` and empty arrays in bash 3.2
**What goes wrong:** `"${arr[@]}"` on an empty array aborts with "unbound variable" [VERIFIED: local run].
**How to avoid:** avoid arrays where possible (the runner is awk/TSV driven); if used, guard with `${arr[@]+"${arr[@]}"}`. Add a row that runs the runner and every `checks/*.sh` under `/bin/bash` explicitly (a `bash -n` row alone does not catch runtime 4.x-isms).

### Pitfall 4: CTest reports success for skipped tests and for an empty suite
**What goes wrong:** a wrapper row stays green after a test silently stops running (D-10 `E_SKIPPED`/`E_MISSING`).
**Evidence:** rc 0 with a skipped test; rc 0 for "No tests were found!!!"; rc 8 with `--no-tests=error` [VERIFIED: local run, CMake 4.4.3].
**How to avoid:** never set `SKIP_RETURN_CODE`; wrapper fails on "Skipped"/"Not Run"; diff `ctest -N` names against `tests.expected`; negative control: delete one `add_test` and confirm `E_MISSING`.

### Pitfall 5: LSan is unavailable on macOS, so "no leak" must be proven another way
**What goes wrong:** copying `ASAN_OPTIONS=detect_leaks=1` from Linux recipes aborts every consumer run (rc 134) [VERIFIED: local run].
**How to avoid:** counting allocator hooks (alloc count, free count, live bytes) asserted at destroy and after each injected failure; negative control with a hook that never frees.

### Pitfall 6: Sanitizer-instrumented objects fail "no mutable statics" legitimately
See Corrections #4. Build two object sets: **plain** (purity/section/`nm -u` checks, identity artifact hashes) and **sanitized** (tests). A mutation control plants `static int counter;` in a core copy and requires the plain-object check to fail with the section named.

### Pitfall 7: A "relocated" consumer that still reads the original prefix
**What goes wrong:** `find_package` can fall back to default search paths or the original install path; the proof passes without proving relocation.
**How to avoid:** move (not copy) the prefix; `find_package(... CONFIG NO_DEFAULT_PATH PATHS <new>)`; assert the imported library path is under the new prefix (note: `IMPORTED_LOCATION_NOCONFIG` was empty in my Debug prototype because CMake names the property by configuration; use `$<TARGET_FILE:...>` in a test or `IMPORTED_LOCATION_<CONFIG>`). Also build the library with the same sanitizer flags as the consumer for the sanitized test lane, but hash the plain library as the identity artifact.

### Pitfall 8: Identity/claim circularity and doc-churn
**What goes wrong:** (a) tree hash includes `.planning/` and `claims/` by D-23 ("keeping no other exclusion list"), so every doc commit changes `source_tree_sha256`; (b) the record must never hash itself.
**How to avoid:** accepted consequence: milestone evidence is a re-run at the final clean commit (`--require-clean`). Keep `build/` ignored so the record and build outputs are outside the hash. `git ls-files -c` also lists tracked-but-deleted files: skip or fail with a clear reason (a deleted tracked file is a dirty tree, record `worktree=dirty`). Use NUL-delimited reads (`read -r -d ''`, verified in 3.2) so odd filenames cannot inject lines.

### Pitfall 9: Wasm object checks and feature defaults
See Corrections #9. A wasm32 check run with default clang 21 flags checks a different instruction set than Rust's `wasm32v1-none`; set `-mcpu=mvp` for parity.

### Pitfall 10: The expectation file shares derivation with the implementation
**What goes wrong:** expectations "hand-derived" by running the toy once; controls then agree with the bug (D-16).
**How to avoid:** derive expectations from the closed form in Code Example 5 and state the arithmetic in the file; the impossible-expectation control corrupts exactly one assertion (progress+1, one pixel colour bit, audio count+1) and the wrapper requires the exact failed-assertion-id set.

### Pitfall 11: Control passes for the wrong reason
**What goes wrong:** a parse error or refusal (exit 2) or crash (exit 3) is mistaken for a detected defect.
**How to avoid:** D-11/D-21: exit exactly 1 **and** `FAIL-REASON:` token; also a "correct-expectation control that must fail the wrapper" proves the wrapper is not vacuous.

### Pitfall 12: Staleness check satisfied by the wrong artifact
**What goes wrong:** the validator reads `build/` artifacts from a previous run.
**How to avoid:** wipe `build/check` at start (D-24); the consumer prints `build_id`; final validator requires record tree hash == recomputed hash == printed `build_id` and artifact sha256 == record. Negative control: touch one tracked source after the build and expect the validator to fail with a staleness reason; swap in an artifact from another tree hash.

### Pitfall 13: Rights guard scans ignored/local files or itself trips
**What goes wrong:** the guard reads ignored local ROMs (never allowed, D-26a), or its own negative-control fixtures trip it.
**How to avoid:** `--root` option, temp repos built at runtime, secrets built by string concatenation, positive control on a clean tree and on a ledgered generated ROM. Enforcement set is `git ls-files -c -o --exclude-standard` only.

### Pitfall 14: Language-neutral pieces leak language assumptions
**What goes wrong:** header/consumer encode choices that favour the first skeleton (for example `size_t`, struct layout without fixed-width fields), so the second skeleton needs consumer changes and the comparison is biased.
**How to avoid:** header uses fixed-width types only; the Rust skeleton must be built "against the same header, consumer and digests" (D-02) without consumer edits; any needed consumer edit is itself recorded as a tracer finding.

## Code Examples

All examples below were run on this machine on 2026-11-09 unless noted. They are recipes to adapt, not final files.

### 1. Freestanding C17 compile and import allowlist (Mach-O)
```bash
# [VERIFIED: local run, Apple clang 21.0.0] -- run under /bin/bash
RD=$(clang -print-resource-dir)
clang -std=c17 -ffreestanding -nostdinc -isystem "$RD/include" \
      -fno-stack-protector -mgeneral-regs-only -fwrapv -O2 -Wall -Wextra \
      -c core.c -o core.o
nm -u core.o        # Mach-O prints "_memcpy"; strip one leading underscore, then require subset of {memcpy,memset,memmove,memcmp}
```
ELF (cross-compile test on this Mac, for the deferred ELF recipe):
```bash
L=/opt/homebrew/opt/llvm@21/bin
$L/clang --target=x86_64-linux-gnu <same flags> -c core.c -o core-elf.o
$L/llvm-nm -u core-elf.o       # "U memcpy"
$L/llvm-size -A core-elf.o     # .text .rodata.* .comment .note.GNU-stack .llvm_addrsig
```
wasm32 (MVP parity with Rust `wasm32v1-none`):
```bash
$L/clang --target=wasm32 -mcpu=mvp -std=c17 -ffreestanding -nostdinc -isystem "$($L/clang -print-resource-dir)/include" -O2 -c core.c -o core.wasm.o
$L/llvm-nm -u core.wasm.o      # "U memcpy"
```

### 2. Section allowlist (plain objects only)
```bash
# [VERIFIED sections observed: __TEXT,__text __TEXT,__const __TEXT,__cstring __DATA,__const __LD,__compact_unwind __TEXT,__eh_frame __DWARF,*]
size -m core.o | awk -F'[(),: ]+' '/Section \(/ { seg=$3; sect=$4; key=seg","sect;
  if (key !~ /^(__TEXT,__(text|const|cstring|eh_frame)|__DATA,__const|__LD,__compact_unwind|__DWARF,.*)$/) { print "E_SECTION " key; bad=1 } }
  END { exit bad }'
```
(Field splitting on `size -m` output must be checked against the exact line format `Section (__DATA, __bss): 4 (zerofill)` when writing the real script; test it with the planted-static mutation control.)

### 3. Child runner with signal handling and marker-file timeout (bash 3.2)
```bash
# [VERIFIED pattern: trap fires promptly with background+wait; marker file needed for timeout detection]
run_row() {  # $1=timeout_s ; rest = command
  local t=$1; shift
  rm -f "$TMO_MARK"
  "$@" >"$OUT" 2>&1 & CHILD=$!
  ( sleep "$t"; : >"$TMO_MARK"; kill -TERM "$CHILD" 2>/dev/null; sleep 1; kill -KILL "$CHILD" 2>/dev/null ) & WD=$!
  wait "$CHILD"; RC=$?
  kill "$WD" 2>/dev/null; wait "$WD" 2>/dev/null
  if [ -e "$TMO_MARK" ]; then RC=124; REASON=E_TIMEOUT; fi
}
trap 'kill "$CHILD" 2>/dev/null; print_incomplete; exit 143' TERM
```

### 4. Relocated installed-consumer (CMake)
```cmake
# [VERIFIED: local prototype] library side
install(TARGETS zvk EXPORT zvkTargets ARCHIVE DESTINATION lib)
install(FILES include/zvk/zvk.h DESTINATION include/zvk)
install(EXPORT zvkTargets NAMESPACE zvk:: FILE zvkTargets.cmake DESTINATION lib/cmake/zvk)
install(FILES cmake/zvkConfig.cmake DESTINATION lib/cmake/zvk)   # content: include("${CMAKE_CURRENT_LIST_DIR}/zvkTargets.cmake")
# consumer side
find_package(zvk CONFIG REQUIRED NO_DEFAULT_PATH PATHS ${ZVK_PREFIX})
```
Driver: `cmake --install build/lib --prefix P1 && mv P1 P2 && cmake -S consumer -B build/cons -DZVK_PREFIX=P2 -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all" && cmake --build build/cons && ctest --test-dir build/cons --no-tests=error`. (`zvk` here is the prototype's placeholder name, not a recommendation.)

### 5. Hand-derivable expectation for `latch_xor` (D-15)
For `acc_{t+1} = rotl64(acc_t, 1) XOR L_t` with `acc_0 = 0`, rotl is linear over XOR, so
`acc_n = XOR over t = 0..n-1 of rotl64(L_t, n-1-t)`.
Check: `acc_1 = L_0`; `acc_2 = rotl64(L_0,1) XOR L_1`. A button held constant at value L for n ticks gives `XOR_{i=0..n-1} rotl64(L, i)` (period 64 in i). Write this derivation, with the arithmetic for each recorded event segment, into the committed expectations file. It is a different derivation than the implementation's loop (D-16), and each control variant changes exactly one input to the formula. The audio samples-per-frame 133/134 pattern is a Bresenham accumulator: total samples after F toy frames = `floor(F * num / den)` for the chosen `num/den`; derive counts the same way.

### 6. Independent SHA-256 oracle values (D-20)
Computed with the system `shasum -a 256` (an implementation independent of the new helper) [VERIFIED: local run]:
```
""                    e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
"abc"                 ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"   (448-bit, two blocks)
                      248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1
"a" x 55              9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318
"a" x 56              b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a
"a" x 63              7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34
"a" x 64              ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb
"a" x 65              635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0
```
The planner should store these in a `sha256.vectors` file whose provenance line says "generated with system shasum, not with the helper under test".

### 7. Tree identity (D-23) read loop
```bash
# [VERIFIED: NUL-delimited read loop works in /bin/bash 3.2; git 2.41.0]
LC_ALL=C; export LC_ALL
git ls-files -z -c -o --exclude-standard |
while IFS= read -r -d '' f; do
  [ -e "$f" ] || { echo "E_DELETED $f" >&2; continue; }      # tracked-but-deleted
  printf '%s %s %s\n' "$(mode_of "$f")" "$f" "$(/sbin/sha256sum < "$f" | cut -d' ' -f1)"
done | sort | /sbin/sha256sum
```
(`mode_of`: map to 100644/100755/120000; for a batch-hash speedup use `xargs -0`.)

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Rust `wasm32-unknown-unknown` with stub `std` | `wasm32v1-none`, Tier 2, no `std`, MVP only | documented in current rustc book | Hard guarantee the core cannot link `std`; matches D-31 |
| rustup auto-installs pinned toolchain silently | `RUSTUP_AUTO_INSTALL` controls it (default 1) | rustup 1.28+ line (current stable 1.29.3) | Must set `0` to keep the check network-free |
| clang wasm32 default MVP | clang 21 default generic CPU includes bulk memory | observed on Homebrew llvm@21 | Use `-mcpu=mvp` for parity |

**Deprecated/outdated:** none relevant. STACK.md's "Rust 1.99.1 (2026-10-15)" is consistent with the manifest date I verified.

## Suggested Plan Decomposition (for the planner; not binding)

G1 sequencing (D-05) forces a split: everything through step 6 runs on installed tools; steps 7-8 wait for the owner.

| Wave | Plan | Delivers | Requirements | Notes |
|------|------|----------|--------------|-------|
| 0 | 01 Prefix ADR, repo skeleton, `.gitignore` (`build/`, denylist first line per D-26a), `identifiers.tsv` | Prefix chosen, collision output recorded, ADR before first exported symbol | FND-07 | Open Questions 1-2 resolved here. Ask G1 once here as a decision checkpoint (cheap yes/no) |
| 0 | 02 `check.sh` runner + `inventory.tsv` + records + `checker-selftest` + inventory lint | FND-01/02 core; self-test of E_* reasons | FND-01, FND-02, FND-03 | Walking skeleton: first rows can be the selftest and a trivial passing check with control |
| 1 | 03 Toy spec, hand-derived expectations, `gen-l0.sh`, SHA-256 helper + vectors, recording format + strict parser (consumer-side C) | Inputs and oracles | RUN-02, FIX-02 | Parser refusal list is the D-18 list; each refusal has a test |
| 1 | 04 Rights guard, ledger check, `.gitignore`, rights controls | `check-rights`, `check-ledger` | FIX-01, FIX-04 | Third-party rows disabled (D-27) |
| 2 | 05 Header (behavioural contract comments), C17 core + facade, install/relocate, relocated consumer, three controls, twin-machine refusal, allocation sweep, poison differential, purity/`nm`/section checks with mutation controls | The tracer slice | COR-01, PRF-04, FND-03 | Largest plan; consider splitting 05a core/facade/purity, 05b consumer/controls |
| 2 | 06 Claims, `RUNGS.md`, profile skeleton, claim lint + bad/good corpus, names check | PRF-02/03 machinery | PRF-02, PRF-03, PRF-04 | Claim cites checks that passed this run; G4 structural enforcement |
| 3 | 07 Identity record, staleness validator, determinism row, end-of-run claim summary, `--require-clean` | FND-04 | FND-04 | Depends on 05 and 06 outputs |
| 3 | 08 `LANGUAGE-DECISION.md` scaffold, pre-registered thresholds, measured sheet for C17, libfuturo C baseline (scratch clone, network allowed) | FND-08 (part) | FND-08 | Thresholds fixed before any Rust measurement |
| blocked on G1 | 09 Rust skeleton against same header/consumer/digests, `wasm32v1-none` check, gate 2a (both routes), Rust column of the sheet | Rest of FND-08 evidence | FND-08 | Lane `tracer-rust`, never `required` with a skip |
| owner | 10 Owner decision checkpoint (G2) | Confirm Rust / confirm C17 / amend; if unconfirmed, record blocked and do not start Phase 2 | FND-08 | ROADMAP SC5 |

Suggested pre-registered thresholds (A4, all `[ASSUMED]` proposals for the owner to amend, to be fixed in the record before measuring): flip to C17 if STACK criterion 1, 2 or 4 fails; or the Rust skeleton needs more than about 2x the lines of the C17 skeleton for identical behaviour; or the cleanest gate-2a route adds more than about 60 CMake lines or any network fetch that is not hash-pinned; or the Rust `check.sh` wall time exceeds the C17 time by more than 3x and 60 s absolute. Record the toolchain-acquisition cost (about 108 MB compressed, measured unpacked size, time) as a fact, not a threshold.

## Assumptions Log

| # | Claim | Section | Risk if Wrong |
|---|-------|---------|---------------|
| A1 | `rustup-init` accepts `--profile minimal --no-modify-path` (from CONTEXT D-05; docs page fetched only confirms `--default-toolchain none -y`) | Standard Stack | Bootstrap script flags need adjusting; low |
| A2 | A `no_std` Rust staticlib with `panic = "abort"` and `#[panic_handler]` under `cfg(not(test))` builds for aarch64-apple-darwin and `wasm32v1-none`, and `cargo test` still works on the same crates (not testable without rustc) | Plan 09 | Skeleton needs a different panic/test arrangement; medium |
| A3 | `clippy::disallowed_types` for atomics and `clippy::float_arithmetic` behave as D-31 states under `-D warnings` | Plan 09 | Rust purity enforcement has a gap; medium |
| A4 | Proposed flip-threshold numbers (2x LOC, 60 CMake lines, 3x/60 s) | Plan Decomposition | Owner may prefer other numbers; they only need to be fixed before measuring |
| A5 | `xkq` is an acceptable replacement/alternative prefix (registry-clean; GitHub repos named `xkq` are personal repos; not reviewed beyond names and descriptions) | Corrections #1 | Collision later discovered; low (prefix is reversible until first consumer) |
| A6 | `/bin/date +%s%N` is available on other macOS versions | Standard Stack | Measured-lane timing breaks on older macOS; low (perl fallback) |
| A7 | GitHub required-check behaviours in D-14 (path filters leave checks Pending; `if:`-skipped jobs report success) were taken from CONTEXT's cited page, not re-read | none in Phase 1 | Only affects Phase 4 CI design |
| A8 | Unpacked disk size of the Rust toolchain is unknown (compressed sizes verified) | Standard Stack | Measure after G1 |

## Open Questions (RESOLVED)

Each question below is resolved by a named plan; the resolution line follows the question.

1. **Is `zvk` acceptable, or should the first plan switch the prefix?**
   - What we know: free on crates.io, PyPI, Homebrew, unscoped npm; taken as an npm scope; 18 GitHub repos named like it incl. Vulkan wrappers; `ZVK_` macros in RISC-V simulator code; `xkq` probes clean on the same registries.
   - What's unclear: whether the owner minds a collision that only matters in a link space shared with a Vulkan renderer named `zvk`, or an eventual npm scope.
   - Recommendation: first plan re-runs the probe (curl crates/npm/PyPI/Homebrew + `gh search repos/code`) on `zvk`, `xkq`, `vqz`, and records outputs in the ADR; default to the first clean candidate (`xkq` today) unless the owner prefers `zvk`. Autonomous default, reversible until the first consumer.
   - RESOLVED: plan 01-01 re-runs the probe (Task 1) and the owner selects the prefix at its blocking-human checkpoint (Task 2); the choice is recorded in `docs/adr/0001-neutral-identifier-prefix.md` and `docs/identifiers.tsv` before any symbol exists.
2. **Should recording magic, toy content magic and digest domain strings use the neutral prefix?**
   - What we know: D-15/D-18/D-19 specify `SFL0`, `SFREC`, `sf-video-v0`; D-28 requires a neutral prefix and a test that written recordings start with the registry magic.
   - What's unclear: whether `SF` is intended as a deliberately neutral mnemonic.
   - Recommendation: treat them as registry entries derived from the final prefix, all listed in `docs/identifiers.tsv`; this is a naming change only, grammar unchanged. Decide before any file is written.
   - RESOLVED: plan 01-01 checkpoint (deviation DEV-02): all magics and domain strings derive from the chosen prefix and are registry entries; the owner's acknowledgement is recorded in `docs/decisions/phase1-deviations.md`.
3. **How is STACK gate criterion 5 reported?** Recommendation: "deferred to Phase 4 per D-08"; evidence in Phase 1 is the import-free wasm object (and the Rust `wasm32v1-none` build after G1).
   - RESOLVED: plan 01-13 writes criterion 5 as `deferred to Phase 4 per D-08` and its `language-record` row fails if criterion 5 is ever reported as passed; plan 01-17 repeats the deferral at the top of the G2 checkpoint.
4. **When is G1 asked?** CONTEXT says once, up front. Recommendation: a `checkpoint:decision` in plan 01 so the Rust lane is unblocked early; the C17 lane proceeds regardless.
   - RESOLVED: plan 01-02 asks G1 once in wave 1 as a blocking-human `checkpoint:decision`, never auto-selected; the C17 lane (plans 01-03..01-13) does not depend on it.
5. **Phase 1 completion semantics.** ROADMAP SC5: Phase 1 closes only when the owner confirms the language; if unconfirmed, record blocked and Phase 2 does not start. The final plan should end at an owner checkpoint with `LANGUAGE-DECISION.md` status `proposed`, not auto-advance (config has `auto_advance: true`; the planner should mark the G2 step as non-skippable human verification).
   - RESOLVED: plan 01-17 ends Phase 1 at the G2 blocking-human checkpoint (never auto-approved); without an explicit confirmation the record is set to `status=blocked`, STATE.md lists G2 as the blocker and Phase 2 does not start.
6. **`check.sh` size budget.** D-09 targets about 250-300 lines with records, selftest hooks, traps, lanes and reconciliation. If it overruns, move reconciliation or validators into registered `checks/*.sh` rather than relaxing the target (D-29).
   - RESOLVED: plan 01-03 sets a hard 300-line ceiling on `scripts/check.sh` (acceptance `wc -l` at most 300), keeps reconciliation in `scripts/lib/reconcile.awk` and validators in registered `checks/*.sh`; plans 01-12 and 01-14 re-assert the ceiling when they touch the runner.

## Environment Availability

| Dependency | Required By | Available | Version | Fallback |
|------------|------------|-----------|---------|----------|
| `/bin/bash` | runner, checks | yes | 3.2.57 | - |
| Apple clang | C17 core/facade/consumer | yes | 21.0.0 | - |
| CMake + CTest | install/relocate/consumer | yes | 4.4.3 | - |
| Ninja | generator (optional) | yes | present | Unix Makefiles |
| git | tree hash, history scan, scratch clone | yes | 2.41.0 | - |
| awk / sort / comm / grep / xxd / od | records, lint | yes | BWK awk 20200816, BSD grep 2.6.0 | - |
| `shasum` / `/sbin/sha256sum` | hashing | yes | both | pick one, fail if neither |
| Node | wasm import check (optional) | yes | v26.10.0 | `llvm-nm -u` on the object |
| Homebrew `llvm@21` (nm/objdump/size, wasm32 target) | ELF and wasm object checks | yes | 21 (also llvm@18) | skip ELF recipe (deferred item) |
| gitleaks | advisory row | yes | 8.30.1 | absence printed, never required |
| `timeout`/`gtimeout` | not needed | Homebrew only | - | bash watchdog |
| `rustc`, `cargo`, `rustup` | Rust skeleton, wasm32v1-none | **no** | - | blocked on G1; lane `tracer-rust`; record "Rust untraced" if declined |
| wasmtime, wasi-sdk, emcc, wasm-ld | not needed in Phase 1 | no | - | Phase 4 / G1-class |
| Network | Rust bootstrap (G1), libfuturo scratch fetch (gate 2a), prefix collision probe | yes (probed) | - | never inside `check.sh` |

**Missing dependencies with no fallback:** none for plans 01-08.
**Missing dependencies with fallback:** Rust toolchain (gated by G1).

## Validation Architecture

> `workflow.nyquist_validation` is `true` in `.planning/config.json`.

### Test Framework
| Property | Value |
|----------|-------|
| Framework | The project's own runner `scripts/check.sh` (bash 3.2, awk reconciliation) is the framework; CTest 4.4.3 runs the C consumer cases inside wrapper rows; no external test library |
| Config file | `checks/inventory.tsv` (all rows), `checks/tests.expected` (wrapped CTest names). None exist yet: Wave 0 creates them |
| Quick run command | `bash checks/<id>.sh` for one check (each check script is directly runnable), or `scripts/check.sh --lane required` for the whole lane (target seconds, not minutes, on the C17 path: the prototype build+install+consumer was about 1.2 s) |
| Full suite command | `scripts/check.sh --lane required` (planned/scheduled/measured/owner-local lanes list `NOT RUN BY THIS COMMAND` rows) |

### Phase Requirements -> Test Map
Proposed check ids (Claude's discretion); every row needs a `control_cmd` or `no-control: <reason>`.

| Req ID | Behavior | Test Type | Automated Command | File Exists? |
|--------|----------|-----------|-------------------|-------------|
| FND-01 | Runner exits 0 on all-pass, non-zero on any failure | integration | `checks/checker-selftest.sh` (drives real runner on synthetic inventories) | Wave 0 |
| FND-02 | Removed/unregistered/skipped(77)/cancelled/timeout/duplicate/stale/extra-record each produce the right `E_*` and exit | integration | `checks/checker-selftest.sh` cases; `checks/inventory-lint.sh` (retired-tombstone vs `git show HEAD:`) | Wave 0 |
| FND-03 | Control passes only on exit 1 + `FAIL-REASON`; exit 0/2/3 and wrong token rejected | integration | `checker-selftest` control cases; `l0-controls` row (no-input, wrong-input, impossible-expectation variants) | Wave 0 |
| FND-04 | Record deterministic across two runs; stale or foreign artifact rejected; no `$PWD`/`/Users/` leak | integration | `checks/identity-determinism.sh`, `checks/check-identity.sh` | Wave 0 |
| FND-07 | Exported symbols/header ids/package names carry prefix; magics match registry; no `superfriend` outside allowed paths; ADR exists once a symbol exists | static | `checks/check-names.sh` (`nm -g --defined-only`) | Wave 0 |
| FND-08 | `LANGUAGE-DECISION.md` has required sections and thresholds fixed before measurements; status field present | static | `checks/language-record.sh` | Wave 0 |
| FIX-01 | Every binary has a ledger row; every row's file hashes to the row (bidirectional); third-party rows rejected without approval; hash-match alone fails | static+control | `checks/check-ledger.sh` | Wave 0 |
| FIX-02 | `gen-l0.sh` output hash equals ledger; two builds identical; tool ids recorded | integration | `checks/gen-l0-repro.sh` | Wave 0 |
| FIX-04 | Tripwire fires on LoROM-header blob, copier-header blob, HiROM 128 KiB, renamed `.dat`, empty `.sfc`, zip magic, 16 B binary, hex-array blob, secret patterns; passes clean tree and ledgered generated ROM | static+control | `checks/check-rights.sh --root <tmp>` controls | Wave 0 |
| PRF-02 | Claim lint rejects banned phrases/structure; accepts the L0 claim | static+control | `checks/claim-lint.sh` over `tests/lint/{bad,good}` and claim fixtures | Wave 0 |
| PRF-03 | Claim rung equals highest cited check rung and at least one cited check at that rung; cited checks passed this run; non-`diagnostic-only` profile requires `owner_confirmed=G4:<date>` | static | `checks/claim-check.sh` (reads `results.tsv`) | Wave 0 |
| PRF-04 | Refused load/unsupported profile/unsupported content leave twin machines byte-identical; refused load on unloaded stays unloaded; alloc failure at every load ordinal leaves state unchanged | integration (consumer, ASan+UBSan) | `ctest` wrapper row `consumer-refusal` | Wave 0 |
| COR-01 | Plain core object: undefined symbols subset of allowlist; sections within allowlist; no float; planted import/static/float/asm/clock mutations each fail with expected message | static+mutation control | `checks/core-purity.sh` (+ `--root` mutation copies); facade ratchet `checks/facade-imports.sh` | Wave 0 |
| RUN-02 | Parser accepts the good recording; refuses (exit 2, no run) every D-18 violation; replay from fresh state; same seed same results, different seed changes scratch/progress digest only | unit+integration | `ctest` wrapper rows `recording-parse`, `l0-replay`; semantic assertions first, digests second | Wave 0 |

Additional rows not tied to a single ID: `sha256-vectors` (startup self-test), `alloc-injection` (all ordinals; "no failure observed" control), `poison-differential` (hook fills 0x00/0xA5/0x5A, digests equal), `consumer-relocated` (prefix moved, imported path asserted), `wasm-core-object` (import allowlist), `bash32-compat` (runner and checks executed under `/bin/bash`), plus planned-lane rows (fuzz, Miri, perf, wasm-digest) printed as `NOT RUN BY THIS COMMAND`.

### Sampling Rate
- **Per task commit:** the single affected check script, then `scripts/check.sh --lane required` before the commit that closes a plan.
- **Per wave merge:** `scripts/check.sh --lane required` plus `--require-clean` once the tree is clean.
- **Phase gate:** full required lane green on a clean tree, identity record and claim lines present, `LANGUAGE-DECISION.md` complete, G2 checkpoint presented, before `/gsd-verify-work`.

### Wave 0 Gaps
- [ ] `scripts/check.sh`, `checks/inventory.tsv`, `checks/checker-selftest.sh` -- runner and its self-test (FND-01..03)
- [ ] `checks/tests.expected`, wrapper script for `ctest -N` diff
- [ ] `consumer/` harness skeleton (assertions, alloc hook, SHA-256, recording parser) -- no framework exists
- [ ] `fixtures/LEDGER.tsv`, `checks/check-ledger.sh`, `checks/check-rights.sh`
- [ ] `claims/RUNGS.md`, `claims/l0-harness-001.claim`, `profiles/diagnostic-only.profile`, `tests/lint/{good,bad}/`
- [ ] Framework install: none needed on the C17 path; Rust toolchain only after G1

## Security Domain

> `security_enforcement` is enabled (absent/true) with `security_asvs_level: 1`.

### Applicable ASVS Categories

| ASVS Category | Applies | Standard Control |
|---------------|---------|-----------------|
| V2 Authentication | no | No users or services |
| V3 Session Management | no | No sessions |
| V4 Access Control | partial | Ledger `approval` cell is the only authorization artifact; known limit that an agent can forge it (D-27) -- real control is review/signing after G5 |
| V5 Input Validation | yes | Strict-refusal recording parser and content loader in C (bounds, u64 range, duplicates, CRLF/uppercase hex, trailing garbage); refusal returns static ids; scheduled-lane fuzz row planned (deferred) |
| V6 Cryptography | partial | SHA-256 is used for integrity/identity/repeatability, not secrecy. Written independently from FIPS 180-4 with tool-independent vectors (Code Example 6); document that it is not a security control |
| V10 Malicious Code / V14 Config | yes | Rights guard + secret regexes + gitleaks advisory; `.gitignore` denylist (accident prevention only); hash-pinned toolchain bootstrap (G1); no network in `check.sh` |

### Known Threat Patterns for this stack

| Pattern | STRIDE | Standard Mitigation |
|---------|--------|---------------------|
| Shell/command injection through `inventory.tsv` `cmd`, ledger `build_cmd`, or filenames | Tampering | Repo-controlled TSV only; ledger `build_cmd` is a script path (no free text); NUL-delimited `git ls-files -z` loops; quote every expansion; never `eval` untrusted fields |
| Path traversal via fixture/recording references | Tampering | Content loaded only by ledger id (D-25); recording `content_sha256`/`size` checked before run |
| Integer overflow / OOB read in loader or parser from untrusted sizes | Tampering / DoS | Fixed-width integers, explicit bounds, over-limit count refusal, UBSan `-fno-sanitize-recover=all`, buffer-size query protocol (D-35) |
| Stale or foreign artifact satisfying a check | Spoofing | Tree-hash + `build_id` + artifact sha256 binding (D-24) |
| Forged ledger approval or claim record | Spoofing / Repudiation | Documented residual limit; structural G4 and G10 stops; no mitigation claimed beyond that |
| Commercial ROM/firmware/secret committed or in history | Information disclosure | `check-rights` over tracked+untracked and history blobs; honest-limits text (cannot catch encrypted/patched/split ROMs) |
| Supply-chain: toolchain download tampering | Tampering | Official host only, pin manifest sha256 (verified `fb152be8...f463`), record in identity; no Homebrew `rust` |

## Sources

### Primary (HIGH confidence)
- Local probes on this machine, 2026-11-09 (Apple clang 21.0.0, CMake 4.4.3, /bin/bash 3.2.57, BWK awk 20200816, Node v26.10.0, Homebrew llvm@21): freestanding compile, `nm -u`, `size -m`, ELF/wasm cross-compile, ASan/UBSan relocated consumer, CTest skip/empty semantics, LSan refusal, signal/timeout patterns, `printf` byte emission, `git ls-files -z` loop, BSD grep word boundaries, SHA-256 oracle values.
- `https://static.rust-lang.org/dist/channel-rust-1.99.1.toml` (downloaded, hashed, parsed with `tomllib`) and `https://static.rust-lang.org/dist/channel-rust-1.99.1.toml.sha256`; HEAD requests on component `xz_url`s; `https://static.rust-lang.org/rustup/release-stable.toml`; `https://static.rust-lang.org/rustup/dist/aarch64-apple-darwin/rustup-init(.sha256)`.
- `/Users/jon/projects/libfuturo/CMakeLists.txt` (line 1), `cmake/NesturbatorProbe.cmake` (lines 1-12), `docs/development.md` (required profile and network statements), `cmake/ExpectOracleFailure.cmake` (pattern only) -- read this session.
- `.planning/phases/01-.../01-CONTEXT.md`, `.planning/REQUIREMENTS.md`, `.planning/ROADMAP.md`, `.planning/STATE.md`, `AGENTS.md`, `.claude/CLAUDE.md`, `.planning/research/STACK.md` (gate criteria lines 97-105).

### Secondary (MEDIUM confidence)
- https://rust-lang.github.io/rustup/environment-variables.html (`RUSTUP_AUTO_INSTALL`, `RUSTUP_HOME`, `RUSTUP_TOOLCHAIN`) -- via fetch summary
- https://rust-lang.github.io/rustup/overrides.html (`rust-toolchain.toml` keys; auto-install behaviour not covered on that page)
- https://rust-lang.github.io/rustup/installation/index.html (`--default-toolchain none -y`; other flags not documented there)
- https://doc.rust-lang.org/rustc/platform-support/wasm32v1-none.html (tier, features, no `std`; fetch summary says the page does not state the introducing release)
- Registry/GitHub probes for prefix candidates: crates.io API, registry.npmjs.org (including search), pypi.org JSON, formulae.brew.sh, `gh search repos/code` (GitHub returned HTTP 502 once; retried successfully; counts are name-pattern matches, not curated).

### Tertiary (LOW confidence)
- npm `scope:` search query returned 0 for `zvk` even though `@zvk/mcp-kit` exists; treat npm-scope absence results as unreliable (the positive result for `@zvk` came from plain text search).

## Metadata

**Confidence breakdown:**
- Standard stack / local recipes: HIGH -- every command was run here.
- Rust path: MEDIUM -- manifest, hashes and sizes verified; compile/behaviour untested (A2, A3).
- Architecture: HIGH -- follows locked decisions; deviations flagged.
- Pitfalls: HIGH for those with local evidence (1-9), MEDIUM for 10-14 (design reasoning).
- Prefix collision findings: MEDIUM -- name-based probes, not legal or exhaustive.

**Research date:** 2026-11-09
**Valid until:** 2026-12-09 for tool/version facts (Rust 1.99.x, rustup 1.29.x); local recipes remain valid until Xcode/CMake updates.
