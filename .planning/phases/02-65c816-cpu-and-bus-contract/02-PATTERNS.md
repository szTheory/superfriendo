# Phase 2: 65C816 CPU and Bus Contract - Pattern Map

**Mapped:** 2026-11-09
**Files analyzed:** about 60 new or modified files, grouped into 30 rows below
**Analogs found:** 26 of 30 groups have an exact or role-match analog, 4 partial, 1 core-logic group has none (all analog paths verified git-tracked with `git ls-files`)

Everything here is read from the repo at HEAD 2bcf698. Line numbers refer to the files as they are now. D-numbers are 02-CONTEXT.md decisions. All check scripts are `/bin/bash` 3.2 (stock macOS), awk (BSD awk: no gawk extensions), no network, no installs.

## File Classification

| New or modified file | Role | Data flow | Closest analog | Match |
|---|---|---|---|---|
| `c/core/sys.h`, `c/core/sys.c` + `bus/power_on/sched/cpu_*.inc` | core state + pure compute | transform / state machine | `c/core/l0_core.[ch]` | role-match |
| `c/core/cpu_tables.inc` (generated) | generated const tables | batch/generate | `scripts/gen-l0.sh` + `checks/gen-l0-repro.sh` | partial |
| `CMakeLists.txt` (edit), `tests/core/CMakeLists.txt` | build config | build | `CMakeLists.txt`, `consumer/CMakeLists.txt` | exact |
| `tests/core/core_tests.c` | white-box test harness | request-response (CLI cases) | `consumer/tests/contract.c` | exact |
| `tests/core/cpu_vectors.c`, `vecjson.[ch]` | test runner + strict parser | file I/O, parse | `consumer/replay.c`, `consumer/recording.[ch]` | role-match |
| `tests/core` SHA-256 use | digest helper | transform | `consumer/sha256.[ch]` + `fixtures/sha256.vectors` | exact (reuse) |
| `scripts/lib/coretests.sh` | sourced build helper | build | `checks/build-relocate.sh` + `scripts/lib/purity.sh` | role-match |
| `scripts/gen-cpu-tables.sh` | generator | batch (TSV to C) | `scripts/gen-l0.sh` | role-match |
| `scripts/ssts65816-select.sh` | selector | batch (filter) | `scripts/gen-l0.sh` | partial |
| `scripts/ssts65816-fetch.sh` | network bootstrap, not a row | file I/O | `scripts/libfuturo-spike.sh` | partial |
| `checks/cpu-optable.sh` | TSV self-consistency check | transform | `checks/inventory-lint.sh` (`lint()`) | role-match |
| `checks/cpu-tables-repro.sh` | repro check | batch | `checks/gen-l0-repro.sh` | exact |
| `checks/core-tests.sh` | named-case inventory runner | request-response | `checks/consumer-ctest.sh` | exact |
| `checks/core-mutants.sh`, `checks/mutants.tsv` | source-substitution mutants | batch | `checks/core-purity-mutations.sh` | exact |
| `checks/power-on-golden.sh`, `checks/seed-sweep.sh` (+wide) | determinism checks | request-response | `checks/seed-determinism.sh`, `poison-differential.sh`, `sha256-vectors.sh` | role-match |
| `checks/cpu-vectors.sh`, `cpu-vectors-controls.sh`, `ssts65816-upstream-pin.sh` | vector rows + controls | request-response | `checks/l0-controls.sh`, `l0-replay.sh` | role-match |
| `checks/scheduler-adr.sh` | doc-structure check | transform | `checks/language-record.sh` | role-match |
| `checks/inventory.tsv`, `inventory.ids` (edit) | config | n/a | same files | exact |
| `checks/cpu-implemented.txt`, `ssts65816-waivers.tsv`, `core-tests.expected` | check data | n/a | `checks/tests.expected`, `facade-imports.allow` | role-match |
| `fixtures/cpu/*`, `fixtures/seed/*`, `fixtures/third-party/ssts-65816/*`, `fixtures/licenses/MIT.txt` | fixtures + ledger rows | n/a | `fixtures/l0/*`, `fixtures/LEDGER.tsv` | exact |
| `tests/bus/unmapped.expect` | hand-derived expectation data | n/a | `fixtures/l0/expect-good.txt`, `tests/lint/*/cases.txt` | role-match |
| `docs/adr/0002-bus-contract.md`, `0003-scheduler-and-stall-seam.md` | ADR | doc | `docs/adr/0001-neutral-identifier-prefix.md` | exact |
| `docs/power-on.{md,tsv}`, `docs/cpu/{design.md,opcodes.tsv,recipes.tsv}` | docs + spec tables | doc | `docs/identifiers.tsv`, `docs/checks.md` | role-match |
| `docs/decisions/G3-ssts65816.md`, `phase2-deviations.md` | decision files | doc | `docs/decisions/G1-toolchain.md`, `phase1-deviations.md` | exact |
| `claims/core-*.claim`, `cpu-65816-001.claim`, `profiles/cpu-65816-flat.profile` | claim + profile | config | `claims/l0-harness-001.claim`, `profiles/diagnostic-only.profile` | exact |
| edits: `claim-check.sh`, `check-ledger.sh`, `rights-detectors.sh`, `identity.sh`, `identity-validate.sh`, `purity.sh`, `core-purity-mutations.sh`, `docs/rights-guard.md`, `claims/RUNGS.md`, `docs/identifiers.tsv` | modified checks | n/a | themselves | exact |

## Pattern Assignments

### 1. `c/core/sys.h`, `c/core/sys.c` and the `.inc` parts (core, state machine)

**Analog:** `c/core/l0_core.h` and `c/core/l0_core.c` (untouched by Phase 2).

**Header comment convention** (`l0_core.h` 1-13): a block comment titled with the file name, then `Rules this directory follows (D-xx; checked by plan ...)` as bullets: only `stdint.h`/`stddef.h`; no libc/heap/clock/host callbacks/floats/mutable globals; whole machine is one caller-provided fixed-size block, all-zero valid, init writes every field; codegen: no aggregate copies or initialisers, no address-taken locals, no function pointers, every fill/copy an explicit loop; fixed-width ints only; field-by-field little-endian serialisation. Copy this comment into `sys.h` and extend it (unity root, `.inc` parts, flat-mode caller promise).

**Guard, includes, constants, status macros** (`l0_core.h` 14-28):
```c
#ifndef XKQ_L0_CORE_H
#define XKQ_L0_CORE_H
#include <stddef.h>
#include <stdint.h>
#define XKQ_L0_CONTENT_SIZE 32u
#define XKQ_CORE_OK 0
#define XKQ_CORE_BAD_ARG 1
```
Use `XKQ_SYS_H`, `XKQ_BUS_NO_ADDR`, status codes DONE/CONTINUE/HALTED/FAULT in the same style (unsigned-suffixed literals).

**State struct + alignment assert** (`l0_core.h` 30-68): u64 fields first, then u32 fields, arrays sized by named constants, no pointers, no `size_t` in state; `_Static_assert(_Alignof(xkq_core_l0) <= 16, "... (D-07)")`. Add `_Static_assert(sizeof(xkq_core_sys) % 16 == 0, ...)` (D-04) and a size assert for `XKQ_CPU_STATE_BYTES`.

**Init writes every field with loops, never memset** (`l0_core.c` 60-94); power-on = init first, then set what content/seed define (`l0_core.c` 96-113, comment 97-99 explains one reset write per field). `xkq_core_sys_init` loops over 131072 WRAM bytes explicitly (wasm32 has no memset import: `wasm-core-object.sh` 108-117 demands `llvm-nm -u` prints nothing).

**Little-endian helpers and const tables** (`l0_core.c` 9-18): `static uint32_t rd16(const uint8_t *p, uint32_t off)` field by field; `static const uint8_t k_magic[8] = {...}`. All Phase 2 tables are `static const` (lands in `__TEXT,__const` / `.rodata`, both allowlisted).

**splitmix64** (`l0_core.c` 49-56): `sm_mix` and `SM_GAMMA` are `static`. `power_on.inc` must carry its OWN `static` copy (D-26 says reimplemented; any cross-file `xkq_*` call fails purity, see traps). Do not edit `l0_core.c`.

**Return codes, static refusal ids** (`l0_core.c` 22-45, 117-131): `const char *` ids with `(const char *)0` for success, or `int32_t` status macros. Keep scalar returns (packed `uint32_t`), no struct returns (wasm adds a `__stack_pointer` import).

**Facade-side state-block rules the struct must keep** (`c/facade/facade.c` 16-25, 27-35, 54-62): `_Alignof <= 16`, size fits `uint32_t`, 16-byte aligned allocation, all-zero valid, in-place `init` call (never build by value on a stack; 128 KiB WRAM). Phase 2 does not touch the facade.

**Traps (these decide pass or fail):**
- Each `c/core/*.c` is compiled ALONE by `purity_compile_macho` (`scripts/lib/purity.sh` 65-68): `clang -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem $rd/include -fno-stack-protector -mgeneral-regs-only -fwrapv -Wunsequenced -O2 -Wall -Wextra -Werror=unsequenced`. Only `.c` files are globbed, so `.inc` and `.h` must be reached by quoted `#include "x.inc"` from `sys.c` (works under `-nostdinc`: quote includes search the including file's directory). A second `.c` that calls an `xkq_core_*` defined elsewhere fails `purity.import` (Mach-O and ELF) and `wasm.import`.
- Section allowlist (`purity.sh` 27, 30): Mach-O `__TEXT,__text|__const|__cstring|__eh_frame`, `__DATA,__const`, `__LD,__compact_unwind`; ELF `.text* .rodata* ...`. Any non-const static, `_Thread_local`, tentative definition or common symbol is `purity.section`. A `switch` over many cases is fine (verified by reconciliation exp2 and re-checked here: jump table lands in `__TEXT,__const`). A const function-pointer table is `.data.rel.ro` on ELF: forbidden.
- Undefined symbols may only be `memcpy memset memmove memcmp` on Mach-O/ELF and NOTHING on wasm32 (`-mcpu=mvp`). Aggregate assignment, `= {0}` initialisers on big arrays, struct return and variable-length builtins create these imports. With `-fno-builtin` loops are not idiom-converted, so explicit loops are safe.
- `scripts/lib/purity.sh` 37: `PURITY_OPCODES` scans `mrs msr svc rdtsc rdtscp syscall sysenter`; D-34 adds `rdrand|rdseed` here.
- `check-names` runs `nm -g --defined-only` on plain `libxkq.a` (`checks/check-names.sh` 133-139): every defined global must start `xkq_`. Tables and helpers `static`.
- `poison-differential.sh` 38-55 counts `poison-probe-field` over `c/core/*.c` and requires exactly 1 (it is in `l0_core.c` 65). Its control (69-77) deletes every line containing that word from every `c/core/*.c` of a copy. NEVER write that phrase in `sys.c` comments or code.
- `core-purity.sh` 88 prints NOTE hints for words `fopen time( pthread asm __asm__` (purity.sh 230): not failures, but avoid them in comments to keep logs clean.
- CMake: line 41 `add_library(xkq_core OBJECT c/core/l0_core.c)` becomes `... c/core/l0_core.c c/core/sys.c)`; do NOT list `.inc` files. Flags at 33-44 apply unchanged (`-fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2 -ffile-prefix-map... -ffreestanding -fno-builtin -nostdinc -isystem ... -mgeneral-regs-only ${XKQ_SAN_FLAGS}`).
- Add `-Werror=date-time` to the purity compile lines (`purity.sh` 65-68 and 96-98) for the D-34 `date-time-macro` plant: tested here, `clang -c -Werror=date-time` on `return __DATE__;` fails with `-Wdate-time`, but plain `-Wall -Wextra` does NOT warn. The object-level layers cannot see `__DATE__` (it is a `__cstring`), so the expected finding is `purity.compile` (labels `macho-compile`, `elf-compile`).

### 2. `CMakeLists.txt` (edit) and `tests/core/CMakeLists.txt`

**Analog:** root `CMakeLists.txt` lines 10-13 (option with a comment naming its single user), 41-57; `consumer/CMakeLists.txt` 21-38.

```cmake
option(XKQ_POISON_PROBE "Poison-probe build: ..." OFF)          # root 10-13: option + comment style
add_executable(xkq-replay replay.c recording.c sha256.c expect.c) # consumer 29
target_include_directories(xkq-replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(xkq-replay PRIVATE xkq::xkq)
target_compile_options(xkq-replay PRIVATE -Wall -Wextra -fwrapv
  -ffile-prefix-map=${CMAKE_SOURCE_DIR}=. -ffile-prefix-map=${CMAKE_BINARY_DIR}=build)
configure_file(${CMAKE_SOURCE_DIR}/../fixtures/sha256.vectors ${CMAKE_BINARY_DIR}/sha256.vectors COPYONLY) # 38
```
For tests: `option(XKQ_BUILD_TESTS "..." OFF)` then `if(XKQ_BUILD_TESTS) add_subdirectory(tests/core) endif()`; tests link the in-tree `xkq` target PRIVATE (so `XKQ_SAN_FLAGS` link options propagate, root 55-57) and include `${CMAKE_SOURCE_DIR}/c/core` for `sys.h`. Reuse `consumer/sha256.c` by path and `configure_file(${CMAKE_SOURCE_DIR}/fixtures/sha256.vectors ...)` so the test binaries prove the helper at start as `xkq-replay` does (`replay.c` 389-390).

**Traps:** (a) `poison-differential.sh` 64-67 copies only `CMakeLists.txt include c consumer fixtures rs` to a temp source tree: `add_subdirectory(tests/core)` MUST stay inside the option (default OFF) or that control cannot configure. (b) `build-relocate.sh` configures lib-plain/lib-san with the default, so never add `-DXKQ_BUILD_TESTS=ON` there (D-05; the installed package must not change: `check-names` package rule 227-238 allows only `lib/libxkq.a`, `include/xkq/`, `lib/cmake/xkq/`). No `install()` for test targets. (c) Do not `add_test` in `tests/core` (`consumer-ctest.sh` 62-70 diffs only the consumer build, but a second CTest registry invites confusion; names come from `core-tests.expected`).

### 3. `tests/core/core_tests.c` (white-box case runner)

**Analog:** `consumer/tests/contract.c`.

- Header comment lists each subcommand and the exit contract (1-18): `Exit: 0 pass; 1 an assertion failed (prints FAIL-REASON: TOKEN detail); 2 usage ...`.
- Failure plumbing (36-49): `fail_exit(token, fmt, ...)` prints `FAIL-REASON: token ...` on STDOUT with `printf` and exits 1; `--expect-fail TOKEN` inverts to `EXPECTED-FAIL:` exit 0 for exactly that token.
- Case macros (617-628): `static _Noreturn void case_fail(const char *what, int line)` builds token `contract.<case>`; `#define CHECK(c) do { if (!(c)) case_fail(#c, __LINE__); } while (0)`. Use token namespace `coretest.<case>`.
- Case table (1011-1045): `typedef struct case_entry { const char *name; void (*fn)(...); } case_entry; static const case_entry g_cases[] = {...}; run_case` prints `CASE %s ok` and returns 2 for an unknown name. These names are the inventory that `checks/core-tests.expected` diffs (see section 5).
- `main` (1058-1103): subcommand + `--content`-style flags with `usage()` returning 2.
- Run record lines (`consumer/replay.c` 299-322): plain `key=value` lines printed AFTER success, before digests: `build_id=`, `seed=%016llx`, `seed_source=`, `power_on_policy=`, then fields. D-28 keys go here (`seed_source=fixed|cli`, `power_on_policy=poweron-v1`, `power_on_override=none|fill:HH`, `wram_fold_xor`, ...). `checks/seed-determinism.sh` 59-61 `field LABEL NAME` (`grep "^NAME=" | head -n 1 | cut -d= -f2- | cut -d' ' -f1`) is the reader; `identity.sh` 61-66 `_identity_log_value` reads the same lines, so print exactly `key=value` with no leading spaces and a first-token value.
- Fill override (`replay.c` 358-372): parse two hex digits into `g_alloc_fill`; core-tests applies the 00/FF/55/AA/a5/5a fill to the state block BEFORE `init`+`power_on` (poison coverage, H3).
- Large buffers static or heap, never stack (`replay.c` 99-101 "static to keep it off the stack"; `contract.c` 340 `static uint8_t g_rom[32768]`).

**Traps:** ASan does NOT flag a missing flat tail (reconciliation fact 2): assert the tail explicitly through `xkq_core_debug_set_flat`'s refusal. Run with `ASAN_OPTIONS=abort_on_error=1`, never `detect_leaks`. `core-tests` must not list any `c/core/*.c` source or include a core `.inc` (token `coretest.core-recompiled`, with a plant in the row's control).

### 4. `tests/core/vecjson.[ch]` and `cpu_vectors.c`

**Analog:** `consumer/recording.[ch]` (parser) and `consumer/replay.c` (driver).

- `recording.h` 1-19 header: grammar spelled out, limits listed, "Every refusal is a static string of the form `recording.ID`; success is NULL". `recording.h` 26-29 limit macros (`REC_MAX_LINE`, `REC_MAX_FILE`); 48-49 `const char *rec_parse(const uint8_t *buf, size_t len, rec_recording *out)` ("out is zeroed first").
- `recording.c` 12-30: ids as `#define R_MAGIC "recording.magic"` constants; cursor helpers `next_line`, `parse_dec` (64), `line_is` (101) are the pattern for a strict range-checked decimal parser. Use ids `cpu.vector-format` (with file:line:column), `cpu.vector-mismatch`, `cpu.vector-count`, `cpu.vector-runaway`, and keep the file-wide static buffers (`replay.c` 100: `static rec_recording g_rec;`).
- Driver: read whole file with a bounded `read_file` (`replay.c` 104-122), parse, loop; counts printed as one summary line `ran= pass= fail= wildcards= skipped=0`; refuse `ran=0` (the `sha256-vectors.sh` 63-67 pattern requires the reported count to equal the data-line count, a file with fewer than 8 vectors cannot pass). Wildcard counts are pinned, not tolerated.
- Parser mutation inputs: `consumer/tests/bad-recordings.sh` 22-25: `mut ID AWK-PROGRAM` writes the mutated copy and aborts exit 2 `mutation did not change the file`. `fixtures/cpu/parser-cases.txt` follows `tests/lint/bad/cases.txt` (one case per line, `#` comments). Keep it free of raw NUL or control bytes (write them as text escapes) so `is_binary` stays false.

### 5. `scripts/lib/coretests.sh` (sourced helper) and `scripts/gen-cpu-tables.sh`

**`coretests.sh` analog:** `checks/build-relocate.sh` (idempotent cmake build with stamped dir) and the sourced-helper header style of `scripts/lib/purity.sh` 1-17 / `ledger.sh` 1-16 (line 1 `#!/bin/bash`, comment "a helper, not a check", list of functions).
```bash
CHECK_OUT=${CHECK_OUT:-build/check/work}            # build-relocate 18
if [ -z "${CHECK_BUILD_ID:-}" ]; then               # 19-22: standalone default
  TH=$(/bin/bash scripts/tree-hash.sh) || exit 2
  CHECK_BUILD_ID=$(printf '%s' "${TH%% *}" | cut -c1-16)
fi
SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"      # 60
PMFLAGS="-ffile-prefix-map=$CHECK_OUT=check-out"; ZERO_AR_DATE=1  # 63-64
step() { local log="$W/$1.log" tok=$2; shift 2
  if ! "$@" > "$log" 2>&1; then tail -n 15 "$log" >&2; echo "FAIL-REASON: $tok $1 failed, log $log"; exit 1; fi; }   # 66-74
step san-configure relocate.build cmake -S "$SRC" -B "$W/lib-san" -DXKQ_SANITIZE=ON -DCMAKE_C_FLAGS="$PMFLAGS" ...
```
Build into `$CHECK_OUT/core-tests-build` with `-DXKQ_BUILD_TESTS=ON -DXKQ_SANITIZE=ON`; stamp file = `CHECK_TREE_SHA256` (the runner exports it; fall back to tree-hash as above). Every consuming row calls it, so each row also works standalone. Do NOT edit `build-relocate.sh` (its identity hashes and failure domain stay).

**`gen-cpu-tables.sh` analog:** `scripts/gen-l0.sh` (whole file, 16 lines): header says what it writes and where the readable source lives; `set -u; LC_ALL=C; export LC_ALL`; `[ $# -eq 1 ] || { echo "usage: scripts/gen-l0.sh OUTPUT-PATH" >&2; exit 2; }`; tool ids to stderr (`echo "tool: bash ${BASH_VERSION}" >&2`). It writes ONLY to `$1`; the committed `c/core/cpu_tables.inc` is produced by a human running `gen-cpu-tables.sh c/core/cpu_tables.inc`, and `cpu-tables-repro` compares. Awk idioms: `-F'\t'`, join with `-v OFS='\037'` so empty fields survive a bash `read` (`scripts/check.sh` 144-146; `check-ledger.sh` 102, 119). BSD awk has no `strtonum`: parse hex with a hand-written function.

**Traps for the generated `.inc`:** `checks/check-rights.sh` detector (d) 234-249 counts `0xNN` (exactly two hex digits followed by a non-hex char) plus `\xNN` per FILE and flags `rights.embedded-bytes` at 2048. A 256-row table with 8 two-digit hex columns hits it, and `cpu_tables.inc` has no original-ledger exemption (rule (f) applies only to ledgered files). Emit decimal or named enum constants, or keep the `0x` count well below 2048 and assert it in `cpu-tables-repro`. Hex-run lines (`^[0-9A-Fa-f ]+$`, 2 KiB) are not a risk for TSV with tabs.

### 6. Check scripts (`checks/*.sh`): skeleton and per-row analogs

**Skeleton to copy** (`checks/gen-l0-repro.sh` 1-34, `sha256-vectors.sh` 12-30):
```bash
#!/bin/bash
# checks/NAME.sh - purpose (D-xx, REQ-xx). Modes, tokens, exit codes, what it needs.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner
CONTROL=0
case "${1:-}" in "") ;; --control) CONTROL=1 ;; *) echo "usage: NAME.sh [--control]" >&2; exit 2 ;; esac
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/X.sh) first" >&2; exit 2; }
D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-NAME.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT
```
Conventions: `set -u` only (no `set -e`; handle `$?` by hand); never write outside `$CHECK_OUT` or a mktemp dir (a tree edit mid-run is `identity.stale`, `identity-validate.sh` 100-103); source helpers with `# shellcheck source=../scripts/lib/ledger.sh` then `. "$ROOT/scripts/lib/ledger.sh"` (`ledger_sha256`, `ledger_field`, `lcg_blob`).

**Exit and token contract** (`scripts/check.sh` 105, 114-140; `docs/checks.md` 104-122): exit 0 pass; exit 1 prints `FAIL-REASON: TOKEN detail`; exit 2 environment (`ENV: ... run <command>` on stderr, becomes `E_ENV`); exit 77 or a `SKIPPED` line is a failure. `fail_token` takes the FIRST `^FAIL-REASON: ` line of the log, so print exactly one. When a wrapper shows an inner run's log, prefix it (`sed 's/^/  | /'`, as `core-purity-mutations.sh` 110) or print the inner one first (`core-purity.sh` 54-58). The control must exit EXACTLY 1 with the row's `control_reason` token (`run_control`, check.sh 123-140); exit 0, 2 or 3 or a wrong token fails the row. Token regex (`inventory-lint.sh` 79): `^[a-z0-9][a-z0-9.-]*$`.

**Per-row analog map** (copy the named structure):

| Row(s) | Copy from | What to copy |
|---|---|---|
| `cpu-tables-repro` (`cpu-tables.nonrepro`) | `gen-l0-repro.sh` 28-62 | generate twice, `cmp -s`, `--control` flips byte 31 with `printf '\377' \| dd of=... bs=1 seek=31 conv=notrunc`; ALSO `cmp` against the committed `c/core/cpu_tables.inc` |
| `cpu-optable` (`optable.inconsistent`) | `inventory-lint.sh` 43-87 | awk `lint()`: exact header string compare, `NF` check, per-column regex, `bad(tok, detail)` printing `FAIL-REASON: ...`, 256-row and unique-opcode rules; control = mutate a temp copy and require the token |
| `core-tests` (`coretest.inventory`) | `consumer-ctest.sh` 22-31, 42-49, 62-70, 72-82 | `--expected PATH`, control appends one extra name via `{ cat "$EXPECTED"; echo name; } \| sort`, `diff` of sorted expected vs actual `CASE x ok` names, no auto-bless; fail on `Skipped\|Not Run\|Disabled` output |
| `core-mutants` (`mutants.survived`) | `core-purity-mutations.sh` 36-71 (plant), 74-84 (expect), 87-113 (`run_mutation`), 115-127 | per mutant: copy to `mktemp`, apply exact-once substitution, run, compare failing set, print `MUTATION NAME detected\|undetected`, `--control` runs mutant `none` that must be reported surviving. Exact-once substitution in bash 3.2 without `sed -i`: awk `index()/substr()` loop (`claim-lint.sh` 57-60 `remove_term`) writing `> file.new && mv`, plus an occurrence count; refuse `mutant-not-applied` and "changed nothing" via `cmp -s` (`l0-controls.sh` 101-106) |
| `core-mutants` build line | `purity.sh` 65-68 | core flags with `-O2` replaced by `-O0`, no sanitizer; hosted flags for `tests/core` objects; link directly with clang in the temp copy (no cmake) |
| `cpu-vectors-controls` (`cpuctl.no-failure`) | `l0-controls.sh` 47-130, 132-141, 143-171 | `variant/mutate/failed` grammar file (`fixtures/cpu/controls.txt`), variants built at run time from the LIVE file, exact failed-set equality, sorted-set helper, `--control` runs the correct data declared as an expected failure and requires `controls.no-failure`. Header must say "failed sets were derived by hand, never pasted from a run" (`fixtures/l0/controls.txt` 9-11) |
| `cpu-mini-vectors`, `cpu-vectors-sample` (`cpu.vector-mismatch`) | `l0-replay.sh` 54-72, 97-100; `sha256-vectors.sh` 32-43, 49-67 | one script with `--set mini\|sample\|full`; the runner prints its own FAIL-REASON, the script passes it through ("add one only if absent", 70); control corrupts one value in a temp copy; count line must equal file line count |
| `power-on-golden` (`poweron.stream-changed`) | `sha256-vectors.sh` 36-41 | control flips the first hex digit of the first data line with awk (`0` becomes `1`, else `0`) |
| `seed-sweep` (`sweep.seed-dependent`, `sweep.collision`) | `seed-determinism.sh` 42-46, 59-65, 106-133; `poison-differential.sh` 99-121 | changed-seed copy with a "substitution changed nothing" refusal, `field()` reader, `BAD_LEAK`/`BAD_NOEFFECT` accumulation, a `FILLS` loop comparing a triple |
| `seed-sweep-wide` (scheduled) | same | N from `XKQ_SWEEP_N`, print seed plus replay command on failure |
| `scheduler-adr` (`adr.section-missing`) | `language-record.sh` 1-60 and its `--control` | heading-order structure check (`record.structure`), planted mutations on temp copies, `CONTROL NAME detected\|undetected` lines |
| `ssts65816-upstream-pin`, `cpu-vectors-full` | `build-relocate.sh` 55-56 ENV style | missing cache dir is `ENV: ... run scripts/ssts65816-fetch.sh` exit 2, never skip; controls corrupt a TEMP copy |

**Inventory row syntax** (`checks/inventory.tsv` 3-4, 7; 8 TAB-separated columns, header at line 3, `#` comments):
```
id<TAB>lane<TAB>rung<TAB>cmd<TAB>timeout_s<TAB>control_cmd<TAB>control_reason<TAB>why
gen-l0-repro<TAB>required<TAB>L0<TAB>/bin/bash checks/gen-l0-repro.sh<TAB>30<TAB>/bin/bash checks/gen-l0-repro.sh --control<TAB>gen-l0.nonrepro<TAB>generated content stops being byte-reproducible
cpu-vectors-sample<TAB>required<TAB>L1<TAB>/bin/bash checks/cpu-vectors.sh --set sample<TAB>240<TAB>/bin/bash checks/cpu-vectors.sh --set sample --control<TAB>cpu.vector-mismatch<TAB>(one sentence naming the failure class)
```
Rules (`inventory-lint.sh` 63-81): id `^[a-z0-9][a-z0-9-]*$`; lane in `required scheduled measured owner-local planned tracer-rust retired`; rung `L0..L6`; `no-control:` only outside `required` (a scheduled row may also carry a real control); `why` non-empty. The runner picks the script name by the first token matching `checks/*.sh` (`check.sh` 106-113); a compound cmd such as `claim-lint.sh && claim-lint.sh --corpus` is allowed (row 28). Two rows may share one script with different args. Scheduled example without control (row 11): `no-control: advisory only, never required<TAB>-<TAB>why`.

**Ordering** (`check.sh` 146-178 runs rows in file order; `claim-check.sh` 149-153 sees only PASS records already written): insert the new required rows after `build-relocate` (line 16) and BEFORE `claim-lint`/`claim-check`/`identity-validate`; `identity-validate` stays last (`identity-validate.sh` 142-145 `identity.not-last`); `cpu-vectors-sample` only after the G3 decision file is committed; D-33 order and timeouts. Append EVERY new id to `checks/inventory.ids` in the same commit (`inventory-lint.sh` 68: `inventory.ids-unlisted`).

**Timeout trap:** `core-purity-mutations` (120 s) and `wasm-core-object` (60 s) recompile the whole unity TU per planted mutation (`core-purity-mutations.sh` 87-113 copies all of `c/core` each time; 13 plants after D-34). Re-measure and raise those `timeout_s` values in the same plan that grows `sys.c`; the row would otherwise end `E_TIMEOUT`.

### 7. Existing checks to edit

**`core-purity-mutations.sh`** (D-34): add a `case` to `plant()` (36-71), a layer:token line to `expect()` (74-84), and the name to the loop at 118. Plant file name is `purity_mutation_<name with non-alnum to _>.c` (94). Per-format expectations differ: `fn-table` only `elf-sections:purity.section` (Mach-O allows `__DATA,__const`); `rdrand` only `elf-opcodes:purity.opcode` (no such arm64 mnemonic); `cross-file-call` `macho-undefined:purity.import elf-undefined:purity.import`; `entropy-call`/`clock-call` are extern calls like `import` (40-42); `date-time-macro` needs the `-Werror=date-time` flag and expects `purity.compile`; `seed-stored` has no object signature (a stored seed is just state), so it needs a source-text rule like the `poison.marker` grep (`poison-differential.sh` 43-55), not an object layer. Update the header comment (1-18) table and the `--control` `none` plant stays.

**`check-ledger.sh`** (D-23): replace the constant (line 26) and the branch at 212-216. Today any failed condition prints `ledger.third-party-unapproved` only when the constant is 1, else every row prints `ledger.third-party-disabled`; after the change failed conditions always yield `ledger.third-party-unapproved d27-failed=...` and a valid row passes. Read the decision file from `$ROOT`, not `$SELF` (the `--control` copy at 41-62 runs the checker on a copied tree). Also update the header token list (18-19) and `docs/rights-guard.md` 126-135 ("disabled" wording).

**`rights-detectors.sh`** (D-23): `tp_setup` (204-212) writes `docs/decisions/ok.md` with the text `decision record`; it must now write machine lines (`gate=G3`, `decision=approved`, `date=`, `owner_reply=`, `fixture=tp1 source_rev=<40hex> sha256=<64hex>`). The three existing negatives (216-229) expect token `ledger.third-party-disabled` and the substring `'d27-failed=approval '` (trailing space avoids prefix hits): change the token to `ledger.third-party-unapproved`. `tp-disabled` (223-225) becomes positive via `expect_clean tp-approved ledger` (76-79, requires `^LEDGER clean`). `expect_neg` (61-75) demands exit 1, EXACTLY one finding line and the token in `FAIL-REASON:`; new negatives `tp-decision-missing`, `tp-decision-declined`, `tp-decision-sha-mismatch` follow the same shape using `ledger_row` (108-112, 10 positional args).

**`claim-check.sh`** (D-31 and component-only profile):
- Sweep base (272-275): replace the glob loop by `base=$CLAIMS_DIR/l0-harness-001.claim` with `[ -f "$base" ] || { echo "ENV: $CLAIMS_DIR/l0-harness-001.claim is missing" >&2; exit 2; }` (same message as the control, 226).
- Profile rule (132-138): add a branch beside `diagnostic-only` that reads the profile file with a `profile_confirmed`-style getline loop (75-83) for `status=component-only` and accepts rung L0 or L1 only. Sweep cases use `sweep_case NAME TOKEN AWKPROG` (291-311); the sweep world's `$S/profiles` dir is EMPTY (289), so component cases must first write a synthetic profile file there. A new case for "second claim file sorting earlier" needs extra claims in the case dir and evidence ids in the synthetic inventory (279-287).
- The summary tail counts only `^owner_confirmed=G4:` lines across `profiles/*.profile` (347): `profiles/cpu-65816-flat.profile` must carry `owner_confirmed=no` and never a `G4:` line, or "no hardware profile confirmed" turns false.

**`identity.sh` / `identity-validate.sh`** (H4, D-28): keys come only from a log: `echo "seed=$(_identity_log_value "$log" seed)"` (98-100) reads `logs/l0-replay.log`. Add `core.*` and `cpu_vectors.*` keys the same way from `$logdir/core-tests.log` and `$logdir/cpu-vectors-sample.log` (log name is the id with `[^A-Za-z0-9._-]` mapped to `_`, `check.sh` 152). A missing log writes `missing`, which is what the `identity-determinism` mini lane (rows `gen-l0-repro build-relocate l0-replay identity-validate` only, `identity-determinism.sh` 93-99) will produce, so the new validations must accept `missing` or that row breaks. New verdicts use `verdict NAME TOKEN ok|fail [DETAIL]` (identity-validate 90-98) before the final `NFAIL` test (174); the control (63-79) reports only the FIRST failing check, which must remain `identity.build-id`. No absolute path, `$HOME`, `$ROOT` or `/Users/` may enter the record or claim summary (134-137 `identity.path-leak`).

### 8. Fixtures, ledger rows, data files

**Analog:** `fixtures/LEDGER.tsv` (header at line 6; 16 columns `id path bytes sha256 kind origin storage source source_rev build_cmd toolchain license redistribution approval source_sha256 build_cmd_sha256`), `fixtures/l0/*`.

Original committed row (line 9):
```
l0-good<TAB>fixtures/l0/good.xkqr<TAB>261<TAB><sha256><TAB>fixture<TAB>original<TAB>committed<TAB>in-repo-original<TAB>-<TAB>-<TAB>-<TAB>unselected<TAB>repo-internal<TAB>n-a-original<TAB>-<TAB>-
```
Third-party row template (D-22; schema checks `check-ledger.sh` 119-135; D-27 rule 196-217):
```
ssts65816-sample<TAB>fixtures/third-party/ssts-65816/sample.jsonl<TAB>1697124<TAB>395f4fd1d06d30573bacd31546040de87cf21463ca873a695b9aea278282cc18<TAB>fixture<TAB>third-party<TAB>committed<TAB>https://github.com/SingleStepTests/65816<TAB>307c63f5673c8c6b861c52f71ddb89212a227480<TAB>scripts/ssts65816-select.sh<TAB>-<TAB>MIT<TAB>permitted<TAB>owner:docs/decisions/G3-ssts65816.md<TAB>-<TAB>-
```
`license=MIT` requires `fixtures/licenses/MIT.txt` in the enforcement set (line 204); `source_rev` must be 40 hex; `approval` file must exist in the set (200). `bytes` must be a decimal count and match.

Rules that bite:
- Every file under `fixtures/` except `LEDGER.tsv` and `fixtures/licenses/*` needs a row (`check-ledger.sh` 221-231): `fixtures/cpu/{mini-vectors.jsonl,controls.txt,parser-cases.txt}`, `fixtures/seed/{golden-v1.tsv,sweep-seeds.txt}`, sample, manifest. Files under `tests/` and `checks/` (e.g. `tests/bus/unmapped.expect`, `checks/mutants.tsv`) need none (precedent: `checks/tests.expected`, `tests/lint/*/cases.txt`).
- `rights-detectors` and `check-rights` treat only `origin=original` rows as exempt from detectors (c)/(d) (`check-rights.sh` 252-272). Raw upstream JSON measured clean; no path may end `.bin .sav .spc .zip .sfc` etc. (`.gitignore` 1-15 block, first 15 non-comment lines are asserted by `check-rights.sh` 85-91: do not edit).
- The fetch cache `build/third-party/ssts-65816` is under the ignored `build/` (`.gitignore` 17): never in the enforcement set or the tree hash (`scripts/tree-hash.sh` 23). Never extract into the tree: a nested directory or git repo makes `tree-hash.sh` exit 2 (28-39).
- Hand-derived data files carry the arithmetic in `#` comments, in the style of `fixtures/l0/expect-good.txt` 1-24 and the grammar header of `consumer/expect.h` 1-36; `fixtures/sha256.vectors` 1-3 shows the provenance-comment convention (`generated with system shasum, not with the helper under test`). Golden and sweep files should record how the values were produced and that they were not read from a run.
- `docs/cpu/opcodes.tsv`, `recipes.tsv`, `docs/power-on.tsv`: TAB files under `docs/`, so `claim-lint` reads every line (see traps); registry-style header row like `docs/identifiers.tsv` 1.

### 9. Docs, ADRs, decision files, claims, profile

**ADR 0002/0003 analog:** `docs/adr/0001-neutral-identifier-prefix.md`: `# ADR 0001: Title`, then `## Status` ("Accepted, DATE" plus decision provenance), `## Criterion`, `## Probe summary` (D-32 calls this Evidence summary; a table of options), `## Decision`, `## Derivation rule` (D-32: Rules), `## Deviations` (table `Id | Locked text | Handling | Resolution` with `ack=` resolution), `## Consequences` (reversibility, cost of change). ADRs 0002 and 0003 are autonomous defaults: say so in Status, no owner quote. `scheduler-adr` will parse ADR 0003's headings, so fix the section names before writing the check.

**Decision files:** `docs/decisions/G1-toolchain.md` 1-9: machine lines first (`gate=G1`, `decision=accepted`, `date=`, `owner_reply=follow ur recs`, pins), blank line, then `# G1: ...` and sections `Decision`, `How the reply was obtained (read this before relying on the wording)`, `Scope and limits`. `G3-ssts65816.md` uses `gate=G3`, `decision=approved`, `date=`, `owner_reply=approve` (verbatim, never agent-authored), plus `fixture=ID source_rev=40hex sha256=64hex` per ledger row (D-23 binding). Plan 02-06 task 1 halts unless it already exists committed.
`docs/decisions/phase1-deviations.md` 3-21: intro, owner reply quoted with `> owner: ...` lines (5-9), `## Acknowledgements` with one line each `DEV-01 ack=yes locked=D-28 summary=...` (13-17), `## Owner alternatives`. `phase2-deviations.md` uses the same grammar; the component-only line must say `ack=` plus "delegated, resolved to component-only" and quote "follow ur recs"; the D-23 line quotes "follow ur recs i approve ur recs".

**Claim files** (`claims/l0-harness-001.claim`, 1-19): keys `id status profile rung statement evidence* not_tested* reviewed`; any other key is `claim.malformed` (`claim-check.sh` 172-183). Hard limits: statement at most 200 bytes, ASCII, `id` equals the file name, `reviewed=YYYY-MM-DD`, at least one `evidence=` and one non-empty `not_tested=`; rung must equal the highest cited rung with at least one check at it; `diagnostic-only` allows L0 only. Statement lint (`claim-lint.sh` 85-106): needs one of `reports produces refuses rejects matches fails` and none of `works working accurate accuracy compatible supports correct(ly)`. The new L0 claims cite only L0 rows; `cpu-65816-001` (rung L1) cites `cpu-vectors-sample` (L1) plus `cpu-vectors-controls` and `core-mutants` (L0). A cited row must PASS earlier in the same run, so no scheduled row is citable.

**Profile** (`profiles/diagnostic-only.profile`): `key=value`, `#` comments, `id=`, `status=`, `owner_confirmed=no`, reserved fields `unset`. New `cpu-65816-flat.profile`: `status=component-only`, `owner_confirmed=no`, names no console, region or cartridge. Registry: one `component_profile_id` row in `docs/identifiers.tsv` (5 columns `kind id value used_by status`); the whole file is grepped for `super|snes|sfc|famicom|nintendo|friend` case-insensitively (`check-names.sh` 88-90), so `used_by` must avoid those substrings (including inside longer words).

**`docs/checks.md`**: it has no per-row table (rows are described in each script's header comment and the prose sections "Lanes" 66-77, "The inventory" 79-102). Add a "Phase 2 rows" section (row ids, rungs, timeouts, tokens), the env/option names `XKQ_BUILD_TESTS`, `XKQ_SSTS65816_DIR`, `XKQ_SWEEP_N`, and the recorded lane duration after each plan.

## Shared Patterns

**Token namespaces already taken** (do not collide): `gen-l0`, `purity`, `mutations`, `wasm`, `facade`, `relocate`, `ctest`, `ledger`, `rights`, `detectors`, `claim`, `claims`, `lint`, `identity`, `seed`, `poison`, `alloc`, `refusal`, `controls`, `l0`, `sha256`, `names`, `record`, `inventory`, `selftest`, `bash32`. Phase 2 tokens come from the CONTEXT decisions (`cpu.vector-*`, `cpuctl.no-failure`, `coretest.*`, `mutants.survived`, `poweron.stream-changed`, `sweep.*`, `adr.section-missing`, `ssts.*`, `optable.inconsistent`, `cpu-tables.nonrepro`, `identity.override-in-record`, `identity.seed-source`).

**Bash 3.2 and awk idioms already in use:** `[ ... ] || { echo "ENV: ..." >&2; exit 2; }`; `mktemp -d "${TMPDIR:-/tmp}/xkq-NAME.XXXXXX"` plus `trap 'rm -rf "$D"' EXIT`; here-strings and `< <(...)` are allowed (`check-rights.sh` 119, `seed-determinism.sh` 83); `while IFS=$'\037' read -r ...` over `awk -F'\t' -v OFS='\037'` output; `$'...'` quoting; no `declare -A`, `local -n`, `mapfile`, `readarray`, `coproc`, `&>>`, `|&`, `;;&`, `wait -n`, and no `${var,}` / `${var^}` (`bash32-compat.sh` 15-19 scans every `scripts/*.sh`, `scripts/lib/*.sh`, `checks/*.sh` for these, requires line 1 to be exactly `#!/bin/bash`, and runs `/bin/bash -n`). No `sed -i` (write `> f.new && mv`, `poison-differential.sh` 72-73). Byte edits: `dd bs=1 seek=N conv=notrunc`. Sha256: `ledger_sha256` (`ledger.sh` 19-25; picks `/sbin/sha256sum` or `shasum -a 256`).

**Network scripts** (`scripts/libfuturo-spike.sh` 1-12, 79-80, 111): header states "This is not a check row ... D-09 forbids network inside the canonical check"; SHA tool pick `if [ -x /sbin/sha256sum ]; then SHA=... elif command -v shasum ...`; `mktemp` work dir; `ENV:` exit 2 for missing tools. `ssts65816-fetch.sh` follows this and never appears in an inventory `cmd`.

## Scan scope matrix (what a new file can break)

| Scanner | Scope (verified) | Consequence for Phase 2 files |
|---|---|---|
| `reconcile.awk` 14-23, 54-58 | every `checks/*.sh` basename must appear in some row `cmd` or `control_cmd` (any lane) | helper scripts go in `scripts/lib/`, not `checks/`; a `checks/*.sh` with no row is `E_ORPHAN` (exit 3) |
| `bash32-compat.sh` | `scripts/*.sh`, `scripts/lib/*.sh`, `checks/*.sh` | bash 3.2 syntax and shebang for every new script, including scheduled-only ones |
| `inventory-lint.sh` | `checks/inventory.tsv` vs append-only `checks/inventory.ids` + HEAD | id appended in same commit; removal needs a `retired` tombstone |
| `core-purity.sh`, `core-purity-mutations.sh`, `wasm-core-object.sh`, `facade-imports.sh` | `c/core/*.c` only (each alone) | `.inc`/`.h` invisible to the glob; any extra `.c` must be self-contained |
| `poison-differential.sh` 43-55, 64-77 | `c/core/*.c` marker count; control copies `CMakeLists.txt include c consumer fixtures rs` | do not write the marker word; keep `tests/` out of the unconditional CMake path |
| `check-names.sh` | registry (18 kinds once each, 5 columns, banned tokens); `nm -g` of `libxkq.a`; `*.xkqr` magic; brand leak (the working name) in any tracked or untracked file outside `.planning/ .claude/ AGENTS.md docs/ README.md` | exported symbols `xkq_*`; no working name in `c/`, `tests/`, `scripts/`, `checks/`, `fixtures/`, `claims/`, `profiles/`; a new `.xkqr` file needs line 1 `XKQR 1` |
| `check-ledger.sh` | `git ls-files -c -o --exclude-standard` | every `fixtures/**` file (except licences) needs a ledger row; any binary anywhere needs one |
| `check-rights.sh` | same set, plus `--history` blobs | `0xNN` or `\xNN` count of 2048 in one text file; secret regexes; denylist extensions; unledgered binaries of 64/2048/8192/at least 32768 bytes |
| `claim-lint.sh` 199-214 | `claims/*.claim` (statement and not_tested lines only), `README.md`, EVERY file under `docs/` (all extensions) | banned phrases in prose, TSVs, ADRs, decision files: `cycle accurate` (hyphen form too), `hardware accurate`, `bit perfect`, `perfect(ly)`, `flawless`, `fully accurate/compatible/supported`, `N% compatible`, `100%`, `plays all/every/most`, `compatible with all/most/every`. Backtick and double-quoted spans are stripped, fenced code skipped, `owner_reply=` and `> owner: ` lines skipped |
| `claim-check.sh` | `claims/*.claim` glob order; `profiles/*.profile` | first `status=current` claim in glob order is the sweep base until D-31; `core-*`, `cpu-*` sort before `l0-*` |
| `tree-hash.sh` / `identity.stale` | tracked + untracked-not-ignored | nothing may write into the tree during a run; generated `.inc` is committed, only written by hand |

## No Analog Found

| File | Role | Data flow | Reason |
|---|---|---|---|
| `c/core` 65C816 executor, per-access bus boundary, scheduler/hold seam (`cpu_*.inc`, `bus.inc`, `sched.inc`) | core logic | cycle-stepped state machine | `l0_core.c` is a counting toy; only its style rules transfer. Use RESEARCH/area-B and area-C tables |
| `scripts/ssts65816-select.sh` selection rule and codeload tarball fetch with atomic move | batch / network | stream | no existing selector or downloader in a check path; use `area-A.md` 52-69 (stratum rule, acceptance sha256) and `libfuturo-spike.sh` only for the idiom |

## Metadata

**Analog search scope:** `c/`, `CMakeLists.txt`, `consumer/`, `checks/`, `scripts/` (incl. `lib/`), `fixtures/`, `docs/`, `claims/`, `profiles/`, `tests/lint/`, `include/xkq/xkq.h`, `.gitignore`, phase 2 `discuss-research/reconciliation.md` and `area-F.md`.
**Files scanned:** about 70 read in full or by range; 148 tracked files listed.
**Extra verification run:** one scratch compile (`-Werror=date-time`, switch/const table section sizes) in the session scratchpad; no repository file other than this one was modified.
**Pattern extraction date:** 2026-11-09
