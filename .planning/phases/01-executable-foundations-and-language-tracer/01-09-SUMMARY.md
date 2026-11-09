---
phase: 01-executable-foundations-and-language-tracer
plan: 09
subsystem: core-purity-enforcement
tags: [cor-01, object-inspection, nm, size, objdump, mach-o, elf, wasm32, mutation-controls, facade-ratchet]
requires: ["01-04", "01-08"]
provides:
  - "scripts/lib/purity.sh: plain Mach-O and ELF compiles, nm undefined allowlist, section allowlists, opcode and float scans, token notes"
  - "required rows core-purity, core-purity-mutations, facade-imports and wasm-core-object, each with a passing negative control"
  - "checks/facade-imports.allow: facade import ratchet (bzero only)"
affects: [01-12, 01-13]
requirements-completed: [COR-01]
tech-stack:
  added: []
  patterns: ["purity judged on dedicated plain objects, never sanitizer objects", "mutation harness runs the REAL check script on a temp copy via --root", "FINDING lines per layer, FAIL-REASON from the first finding, layer-qualified expectations in the mutation harness"]
key-files:
  created:
    - scripts/lib/purity.sh
    - checks/core-purity.sh
    - checks/core-purity-mutations.sh
    - checks/facade-imports.sh
    - checks/facade-imports.allow
    - checks/wasm-core-object.sh
  modified:
    - checks/inventory.tsv
key-decisions:
  - "The mutation harness requires a finding from a named layer and object format (for example macho-compile:purity.float-compile AND elf-float:purity.float), not just a non-zero exit, so a compile error or a different layer cannot pass for the planted class"
  - "core-purity prints every finding and takes FAIL-REASON from the first one; a thread-local plant yields purity.import (__tlv_bootstrap) before purity.section on Mach-O, which is why the harness matches layer:token pairs instead of the first token"
  - "Facade allowlist is a subset check (unlisted import fails); a stale allowlist entry is a NOTE, not a failure"
  - "Mach-O common symbols (tentative definitions) are reported as purity.section __common: they own no section in size -m"
metrics:
  duration: "about 45 min"
  completed: 2026-11-09
status: complete
actuals:
  tokens: 10200
  tasks: 3
  commits: 3
plan_head_before: 2a3a29d543b9e9871405ef2fd885e019b38c23b9
plan_head_after: 928b61d97823b3360346cce4946427a5f83c9f2c
---

# Phase 1 Plan 09: Core and facade purity at the object level Summary

COR-01 is now enforced by machine-code inspection: the plain core object (Mach-O arm64 and an x86_64 ELF cross-compile) has no non-allowlisted import, section, privileged opcode or float, the facade can only gain imports by editing an allowlist, the core also builds import-free for wasm32 MVP, and every layer has a planted-violation control. `scripts/check.sh --lane required` ends `CHECK RESULT: PASS (17/17 required, 17 controls, lane=required)`.

## What was built

- **Task 1 (tracer, f020f1d): core-purity.** `scripts/lib/purity.sh` and `checks/core-purity.sh [--root DIR] [--control]`. Plain compile (`-std=c17 -ffreestanding -fno-builtin -nostdinc -isystem RESOURCE_DIR/include -fno-stack-protector -mgeneral-regs-only -fwrapv -Wunsequenced -O2 -Wall -Wextra -Werror=unsequenced`, no `-fsanitize`, compile line echoed in the log). Layers per format: `nm -u` against {memcpy, memset, memmove, memcmp}, section allowlist, mnemonic scan. `--control` plants `static int purity_control_counter` with a reader/writer function in a temp copy: exit 1, `FAIL-REASON: purity.section` (`__DATA,__bss`). The real core reports only `__TEXT,__text` 1964 and `__TEXT,__cstring` 87 on Mach-O.
- **Task 2 (3 files, ff60467): mutations and facade ratchet.** `checks/core-purity-mutations.sh` plants import, mutable-global, thread-local, float, inline-asm, cycle-counter, each detected by the layer and format it targets; control `none` (harmless const table) is reported undetected: exit 1 `mutations.undetected`. `checks/facade-imports.sh` accepts only `xkq_core_*` names the plain core object defines (11 of them, all reported as resolving inside libxkq.a) plus the allowlist; controls `allow-minus-memset`, `printf`, `clock-gettime` all detected.
- **Task 3 (928b61d): wasm32 MVP.** `checks/wasm-core-object.sh`: `llvm-nm -u` prints nothing on the real core object (no allowlist; no `__stack_pointer`, no table); Node (v26) lists only `env.__linear_memory` (NOTE, unlinked-object placeholder). Controls: run-time `__builtin_memset` caught as `wasm.import memset`, an extern host function as `wasm.import wasm_plant_host_open`. The ELF layer was built in Task 1's library, so Task 3 only had to make the float mutation require both formats (done in Task 2's harness, verified here).
- Wave gate: `scripts/check.sh --lane required` 17/17 with 17 controls. Tracer gate (re-running `check.sh` after Task 1, 14/14) passed before expansion.

## Verification that the checks can fail

| Plant | Result |
|---|---|
| `fopen` extern call | `purity.import` on Mach-O and ELF |
| external-linkage `int` written by a function | `purity.section` (Mach-O `__common` via nm, ELF `.bss`) |
| `_Thread_local` counter | `purity.section` on both (`__thread_vars`/`__thread_bss`, `.tbss`) |
| double multiply | `purity.float-compile` (arm64 hard compile error) and `purity.float` (x86_64 `mulsd`) |
| inline `mrs`/`rdtsc` asm, `__builtin_readcyclecounter` | `purity.opcode` on both (`mrs x0, CNTVCT_EL0`, `rdtsc`) |
| `printf`, `clock_gettime` in facade.c copy | `facade.import-unlisted` |
| variable-length `__builtin_memset`, extern host call (wasm32) | `wasm.import memset`, `wasm.import wasm_plant_host_open` |

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Mach-O common symbols were invisible to the section check**
- **Found during:** Task 2 (mutable-global mutation undetected on Mach-O).
- **Issue:** an external-linkage `int g;` becomes a common symbol that owns no section, so `size -m` never lists it and the section allowlist passed it.
- **Fix:** `purity_sections_macho` also runs `nm` and reports type `C` symbols as `purity.section __common NAME` (the plan's truth lists `__common` as a failure).
- **Files:** `scripts/lib/purity.sh`. **Commit:** ff60467

**2. [Rule 3 - Blocking] Facade object carries `__TEXT,__literal8`**
- **Issue:** the plan applies the same section allowlist to the facade, but the real facade object has an 8-byte `__TEXT,__literal8` constant pool, which the locked core allowlist rejects.
- **Fix:** `purity_sections_macho OBJ [EXTRA_REGEX]`; only `checks/facade-imports.sh` passes `^__TEXT,__literal(4|8|16)$` (read-only constant pools in `__TEXT`). The core allowlist is unchanged.
- **Commit:** ff60467

### Plan interpretations (not deviations from intent)

- **Facade allowlist content:** the plan expected `memcpy` and `memset` (plus `bzero` only if Apple clang lowers to it). Measured: Apple clang lowers every zero-value `memset` in the facade to `bzero` and inlines the 32-byte `memcpy`, so the real object imports only `bzero` and the allowlist holds exactly `bzero`, with the justification above it. The plan-named control `allow-minus-memset` therefore removes the memset-family entry (`memset` or `bzero`) from an allowlist copy; the label is kept for the acceptance text.
- **Facade allowlist semantics:** an import not listed fails; a listed-but-unused entry only prints a NOTE (a toolchain that inlines the call must not break the gate).
- **Mutation expectation granularity:** layer-qualified (see key decisions) instead of "first FAIL-REASON equals the token", because `thread-local` legitimately also reports `purity.import __tlv_bootstrap` first on Mach-O.
- **ELF built in Task 1:** `purity_compile_elf`, `purity_sections_elf` and the float rule live in the Task 1 commit (the library was written once); Task 3 added no ELF code.
- **`-fno-builtin` added** to the plain core compile (the plan's flag list gives `-ffreestanding`, which implies it) so the purity object matches the CMake core target flags exactly.
- `inline-asm` plant is guarded with `#if defined(__aarch64__)` / `#elif defined(__x86_64__)` so each format sees an instruction it can assemble.

## Names added (for plan 01-12's registry check; registry rows were NOT edited)

- Check ids: `core-purity`, `core-purity-mutations`, `facade-imports`, `wasm-core-object` (inventory rows after `gen-l0-repro`, before `build-relocate`).
- Tokens: `purity.import`, `purity.section`, `purity.opcode`, `purity.float`, `purity.float-compile`, `purity.compile`, `mutations.undetected`, `facade.import-unlisted`, `facade.plant-undetected`, `wasm.import`, `wasm.plant-undetected` (all from the plan), plus new: `facade.compile`, `facade.section`, `wasm.compile`.
- Markers and lines: `FINDING TOKEN DETAIL`, `NOTE banned-token FILE:LINE TOKEN`, `NOTE residual: ...`, `MUTATION NAME detected|undetected`, `CONTROL NAME detected|undetected`.
- Flags: `--root DIR` (core-purity, wasm-core-object), `--src FILE` and `--allow FILE` (facade-imports), `--control` on every script.
- Env vars: `PURITY_LLVM` (default `/opt/homebrew/opt/llvm@21/bin`), `PURITY_OBJDUMP` (default `/usr/bin/objdump`).
- Bash functions: `purity_need_llvm`, `purity_compile_macho`, `purity_compile_elf`, `purity_undefined`, `purity_sections_macho`, `purity_sections_elf`, `purity_mnemonics`, `purity_opcodes`, `purity_float_elf`, `purity_tokens`, `purity_residual`.
- Files: `checks/facade-imports.allow`. Output directory `CHECK_OUT/purity/{macho,elf,wasm,facade-core}`.

## Named residual (also printed in every core-purity log)

Object inspection cannot see behaviour hidden behind const function-pointer tables that point at allowlisted imports, or instructions that are not in the mnemonic list (mrs, msr, svc, rdtsc, rdtscp, syscall, sysenter). Edge E-23 (two instances share no mutable state) is resolved structurally by the section allowlist on core and facade objects; the two-instance runtime test is COR-02 (Phase 3).

## Authentication gates

None. No package manager was run; Homebrew llvm@21 and Node were already installed (missing llvm@21 exits 2 with `brew install llvm@21`).

## Known Stubs

None.

## Threat Flags

None beyond the plan's threat model. T-01-18 (import, section, opcode layers on two object formats plus wasm32, each with a mutation control; facade ratchet with printf/clock_gettime plants) and T-01-19 (mnemonic scan with the residual named) are implemented as planned.

## Self-Check: PASSED

- Created files present: `scripts/lib/purity.sh`, `checks/core-purity.sh`, `checks/core-purity-mutations.sh`, `checks/facade-imports.sh`, `checks/facade-imports.allow`, `checks/wasm-core-object.sh`; `checks/inventory.tsv` lists the four rows between `gen-l0-repro` and `build-relocate`.
- Commits f020f1d, ff60467 and 928b61d are ancestors of HEAD; `git rev-list --count` from the plan base is 3.
- `build/` is git-ignored and removed before return; STATE.md and ROADMAP.md untouched; `c/core` and `c/facade` unchanged.
