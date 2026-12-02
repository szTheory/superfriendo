# Phase 10 DISCUSS, lens A: parser fuzzing (HRD-02)

Status: recommendation for the discuss step; not a decision. Nothing else was edited.

## Local facts (read this session)
- Recording parser: `consumer/recording.c` (277 lines), `rec_parse(buf,len,out)` returns NULL or a static `recording.ID` string; ids seen: magic, version, crlf, key-unknown, key-duplicate, key-order, key-missing, hex-case, seed, time-order, after-end, content-hash, content-size, limit, trailing, syntax, port. Limits in `consumer/recording.h`: 4096 events, line <=128 B, file <=1 MiB. It lives in the consumer by design (COR-01), so the fuzz driver must be a consumer-side C file linking `recording.c` + `sha256.c`.
- ROM header parser: `xkq_core_snes_validate(rom, byte_count)` in `c/core/sys.c:~313-360`, returns NULL or `snes.*` id; reached via `xkq_load` (`c/facade/facade.c:106`), which validates BEFORE any allocation. Sizes are capped 32 KiB..4 MiB. A second validator `xkq_core_l0_validate` (`c/core/l0_core.c:22`, 32-byte-ish diag-l0 content) is also a content parser.
- Snapshot parser: none exists (no snapshot symbol in `include/xkq/xkq.h`). Phase 11 owns it.
- Inventory: `checks/inventory.tsv` already has a `planned` row `fuzz-recording-parser` (cmd `-`, no control). Scheduled rows may use `no-control:` but I recommend real controls here (the criterion demands one). Required lane stays untouched. `checks/inventory.ids` is append-only; a new id must be appended. `checks/inventory-lint.sh` requires a tombstone when an id disappears, so promote by adding NEW ids and turning the old row to `retired`, not by editing in place.
- `cc -fsanitize=fuzzer` FAILS locally (Apple clang 21: `libclang_rt.fuzzer_osx.a` not found). Fact only; libFuzzer is not an option here and the design must not depend on it.

## Recommended design
One driver `tests/fuzz/xkq_fuzz.c` (plain C17, no deps) with three targets selected by argv: `rec`, `header`, `facade`. Mutation engine is in-repo: splitmix64 (already written for l0_core; re-copy 8 lines with a test vector, no cross-include) seeded from `--seed N`; every iteration derives from (seed, index), so any failure prints `FUZZ-REPRO target seed index` and re-runs alone. Mutators: bit flip, byte set to {0,0xFF,0x7F,0x80,'\n','\r','='}, truncate, extend, splice two corpus entries, repeat a line, delete a line, integer-boundary digits (`at=18446744073709551616`).
Seed corpus (original only): `fixtures/l0/good.xkqr`, the single-mutation files `consumer/tests/bad-recordings.sh` already generates, the generated S0 PASS/FAIL images from `CHECK_OUT/fixtures`, the diag-l0 content. No third-party corpora, no new fixture files (corpus is built in memory from these), so no ledger row.
Built by the check script with `cc -std=c17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all`, same flag spirit as build-relocate; compiles `c/core/sys.c` directly for `header`, which is a core source in a test: `checks/core-tests.sh` has an E-rule (`coretest.core-recompiled`) that forbids tests/core compiling `c/core/*.c`. Put the driver under `tests/fuzz/` and confirm the rule does not scan it; otherwise reach the validator through the installed facade (`xkq_load` on a created machine) and skip direct sys.c linking. Recommend the facade route for `header` anyway: it exercises the real boundary and the allocator hooks.

## Invariants (beyond no crash)
1. Total: parser returns within a bounded step count (watchdog: `alarm(5)` per target, SIGALRM aborts with `fuzz.hang`).
2. Determinism: same bytes parsed twice give the identical refusal id (pointer-equal static string) and byte-identical `out`.
3. Closed id set: every returned id is in a hardcoded allowlist per target (`recording.*`, `snes.*`, `content.*`); any other string is `fuzz.unknown-refusal`.
4. State unchanged: after a refused `xkq_load` on a running session, a digest of video/audio/report/wram equals a twin that never saw the call (reuse the contract alloc-sweep twin idea); after a refused `rec_parse` nothing but `out` is written (guard bytes around `out`).
5. No leak/no allocation on refusal: counting allocator hooks (as in `consumer/tests/contract.c`); refused load must show zero allocations and live bytes at baseline; accepted load then destroy returns to baseline. Never LeakSanitizer (unsupported on macOS).
6. Accepted inputs re-serialize/re-validate: any accepted recording, when formatted canonically, re-parses to the same event list (round-trip oracle); an accepted ROM stays accepted after flipping bytes outside the header fields it reads (differential vs a 20-line independent reference validator in the driver, written from the header grammar, not copied).

## Negative control (needs to detect a planted defect)
Two layers, both in the same row's `--control`:
- Planted-defect build: compile the driver with `-DXKQ_FUZZ_PLANT=1`, which swaps in a copy of a parser stage with a known OOB read (for `rec`: a `memcpy` of 129 bytes into the 128-byte line buffer on a crafted line; for `header`: an unchecked `rom[offset+0x3C]` read when `byte_count==32768`). Expected report: sanitizer abort converted by the driver's handler to `FUZZ-FAIL fuzz.planted-oob`. Run with a fixed seed whose reaching index is pinned, and require the control to find it within the budget (cannot pass vacuously; `fuzz.control-passed` if clean).
- Known-bad corpus case: a hand-written input that must produce a named refusal; a corrupted allowlist (drop `recording.syntax`) must yield `fuzz.unknown-refusal`. This proves the invariant checker itself fires, independent of sanitizers.
The planted code lives only behind the macro in the driver, not in shipped sources (core-purity checks stay green).

## Rows and budget
New scheduled rows (append to `inventory.ids`; retire `fuzz-recording-parser` with a tombstone):
- `fuzz-recording-parser` stays the id? Cannot redefine a planned row silently: recommend ids `fuzz-parsers` (rec+header+facade, L0, timeout 300, control `fuzz.control-passed`... reason token `fuzz.planted-oob`) and keep `fuzz-recording-parser` as `retired` (superseded). Alternative: edit the planned row in place to scheduled; lint allows a lane change, so ask the planner which is cleaner.
- `fuzz-snapshot-parser`: lane `planned`, `not_tested`, cmd `-`, why "no snapshot parser until Phase 11"; Phase 11 flips it.
- Budget: default 200,000 iterations per target at ~microseconds each; expected ~20-60 s under ASan, timeout 300 s. `XKQ_FUZZ_N` and `XKQ_FUZZ_SEED` env overrides (like `XKQ_SWEEP_N`). Deterministic default seed so a scheduled run is reproducible; a wider `--wide` variant may use a rotating seed recorded in the log. `lane-budget.tsv` is required-lane only: no change, required lane must stay under 150 s idle (the new rows add nothing to it).
- `docs/checks.md` needs a "Phase 10 scheduled rows" table; `inventory-lint` ids and `scripts/check.sh --lane scheduled` count (currently PASS 12/12 baseline plus later rows) rise by the new rows.

## not_tested
- Snapshot parser (no code). Coverage-guided discovery (a seeded mutator is not libFuzzer; it finds shallow and structural defects, not deep path constraints). Recording semantics beyond parse (event application timing). Memory-safety of `replay.c` file I/O and CLI parsing. WASI build of the fuzzer. Absence of defects: a clean run proves only N seeded inputs survived.

## Open risks
- Mutator reach: byte-flipped ROMs rarely pass later header stages; mitigate with structure-aware mutators that fix checksum complement/size fields (the validator is a staged early-return chain).
- ASan on macOS arm64 may differ in leak/abort behaviour; the counting hooks are the leak oracle.
- `coretest.core-recompiled` rule (see above) could force the facade-only route.
- Planted defect must not slip into a shipped file; add the macro name to an existing purity/grep check or a lint so `XKQ_FUZZ_PLANT` outside `tests/fuzz/` fails.
- A scheduled row is not citable by `claim-check` (docs/checks.md:707), so this strengthens robustness, not any claim rung.

## Owner decisions
None blocking: no new dependency, toolchain, third-party corpus or fixture. Needs only the planner's pick on row naming (new id vs promote planned row) and confirmation that libFuzzer stays out of scope given the local link failure. If the owner later wants libFuzzer, that is a toolchain pin and stops the phase at that item per the ROADMAP gate.
