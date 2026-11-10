# Phase 2: 65C816 CPU and Bus Contract - Research

**Researched:** 2026-11-09
**Domain:** host-free C17 65C816 core, bus/scheduler contract, pinned third-party instruction vectors, check-lane evidence
**Confidence:** HIGH for pins, vector-data facts and purity behaviour (measured this session); MEDIUM for interrupt-timing details (no independent oracle); the decision set D-01..D-35 is adopted and not re-opened.

<user_constraints>
## User Constraints (from 02-CONTEXT.md)

Size note: `02-CONTEXT.md` `<decisions>` (D-01..D-35 plus the "Adjustments made by the orchestrator") is about 3,000 words and is **locked in full**; the planner MUST read it directly. It is not duplicated here to stay inside this report's size budget. The load-bearing locked items, verbatim in substance:

### Locked Decisions
- Language C17 + CMake (G2 resolved), prefix `xkq`; one unity translation unit `c/core/sys.c` + `.inc` parts (D-01); every `c/core/*.c` self-contained; `l0_core.[ch]` untouched, `poison-probe-field` stays exactly once.
- Bus contract D-06..D-12 (pack: bits 7:0 byte, 15:8 driven, 18:16 src, 19 NOMEM), flat mode with caller-allocated 16 MiB tail (D-04), boundary algorithm D-10, hold seam D-11, trace ring 32 x 24 bytes D-12.
- Time/scheduler D-13..D-17 (u64 `clock`, instruction-atomic `xkq_core_cpu_step`, LAZY/EAGER_ACCESS, ADR 0003).
- CPU D-18..D-21 (two-level data-driven dispatch, datasheet-only tables, mini vectors, recipe-shape, ratchet `checks/cpu-implemented.txt`, own strict JSON parser).
- Vectors D-22..D-25: pin `307c63f5673c8c6b861c52f71ddb89212a227480`, 3,060-test verbatim sample, per-row gate binding, scheduled full-set lane, controls and mutants.
- Power-on D-26..D-29 (`poweron-v1`), claims/docs/inventory D-30..D-35 (check ids and order in D-33).
- Owner replies (2026-11-10): **G3 `approve`** (all three permissions: vendored sample, local fetch, scheduled/CI fetch; decision file `docs/decisions/G3-ssts65816.md` must quote the reply verbatim and is written by plan 02-06 only); **L1 profile "follow ur recs"** resolved to a `component-only` class; **D-23 "follow ur recs i approve ur recs"** = ack.
- Still blocking-human, NOT resolved: G4, G10, G7, G11 and later gates.

### Claude's Discretion
None stated beyond plan splitting (planner may split plans further, keeping dependency order and the G3 precondition).

### Deferred Ideas (OUT OF SCOPE)
`names.unregistered`; EAGER_TICK and a resumable micro-step CPU; closure-check purity upgrade (Phase 3 decision point); DRAM refresh, DMA/HDMA timing, MEMSEL effect timing, real interrupt sources (S13), PPU latch rules, open-bus decay, ABORT; games-compat power-on policy, real power-on distributions, G4 profile, hosted CI for the scheduled lane, G7/G10/G11.
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| CPU-01 | 65C816 executes the instruction set with per-bus-access cost accounting, verified against pinned vectors | Sections "Verified vector facts", "Pitfalls" 1-9, recipe/opcode table pitfalls; flat cost 6/8 clock-delta check validated against vector data |
| CPU-02 | Vector check has a negative control; claim states flat-space limits | Controls design (D-25) validated by caps/shape facts; claim `not_tested` additions (coverage holes measured) |
| CPU-03 | Second-bus-master stall seam demonstrated, no coprocessor | Stall arithmetic re-derived (42/142/92 clocks); injector and trace-drain pitfalls |
| COR-04 | Seeded power-on, no host entropy | Purity probe on a realistic unity TU (u64 `%`, 128 KiB fill loops) clean on 3 targets |
| COR-06 | Value + driven mask, separate latch owners, unmapped-read test | Pack verified implementable import-free; NOMEM/E-mode RMW write rule (Decision challenge 1) |
| COR-07 | Scheduler ADR + test-only stepping of the same core | Equivalence-test pitfalls (final catch-up, per-step trace drain) |
| FIX-03 | Third-party vectors vendored only after ledger entry + owner approval, pinned | Pin, licence, sample hash, aggregate anchor, codeload URL all re-verified; prototype selector |
</phase_requirements>

## Summary

The discussion produced a complete decision set and this research found it sound. Everything the planner leans on numerically was re-measured: the pin is still upstream HEAD, the LICENCE and tree hashes match, the 3,060-line sample reproduces sha256 `395f4fd1...cc18` from an **awk/bash-3.2 selector I wrote and ran** (prototype below; Python was used only for ad-hoc analysis scans, never in a proposed check), the 512-file aggregate anchor `e413c8f5...e1ce` reproduces, and a realistic unity translation unit (u64 clocks, `% 357368`, 128 KiB seeded fill loops, 256-case `switch`, caller-tail flat access, trace ring, packed returns) passes `core-purity.sh` (Mach-O + ELF) and `wasm-core-object.sh` unchanged.

The highest-value new findings are about 65816 semantics the datasheet and vectors expose and that the recipe table must carry: emulation-mode read-modify-write emits a **write of the old value with no VDA** (datasheet Table 5-7 note 17; 112 such cycles in the sample), Table 5-7 lists **electrical levels** (VPB/MLB active low), decimal-mode ADC/SBC including invalid BCD digits is reproduced by a simple per-digit rule that I verified against 19,970 decimal-mode vector tests, and several emulation-mode direct-page/stack wrap edges that are statistically absent from the random vectors and therefore need hand-derived tests.

One decision needs a clarification (not a reversal): D-04's "NOMEM for no-pin cycles" must not apply to cycles with WR set (see Decision challenges).

**Primary recommendation:** Build exactly D-01..D-35 in the planned 11-plan order; add the clarified NOMEM rule to plan 02-01, use the prototype selector with `nextfile`, take the verified decimal rule and the E-mode RMW/electrical-polarity pitfalls into plans 02-03/02-08, and make "drain the trace per step and catch up to a common timestamp before comparing" part of the 02-05 equivalence tests.

## Architectural Responsibility Map

| Capability | Primary tier | Secondary | Rationale |
|------------|--------------|-----------|-----------|
| Instruction semantics, E/M/X state, per-instruction pin snapshot | CPU (`cpu_*.inc`) | - | Pure function of CPU regs + bus results; no clock reads inside an instruction |
| Cost, hold/stall, latch, trace, catch-up | Bus boundary (`bus.inc`) | Scheduler (`sched.inc`) | Single source of timing (D-10); CPU never sees time |
| Address decode, region cost, devices (WRAM, `$420D`) | Bus region table | Device handlers | Const parallel arrays; devices return `value|driven<<8` |
| Quantum, `run(target)`, sync policy, interrupt poll | Scheduler (`sched.inc`) | CPU step | Instruction-atomic step; EAGER_ACCESS is a bus-boundary hook |
| Power-on streams | `power_on.inc` | Test harness (fill override) | Seed never stored; harness applies fill overrides after power-on |
| Vector parse/run/compare, mutants, controls | `tests/core` (host C, links `libxkq.a`) | `scripts/`, `checks/` | Host-only; never in the core object |
| Vector intake, fetch, selector | `scripts/` (bash 3.2/awk) | `fixtures/`, ledger, decision file | No network inside a required check |
| Evidence/claims | `checks/` rows + `claims/` | `docs/` | One local command = required CI path |

## Standard Stack

All values below were observed this session on the owner's machine.

### Core
| Item | Pin / version | Purpose | Source |
|------|---------------|---------|--------|
| C17 core, Apple clang | 21.0.0 (clang-2100.1.1.101) | Core, tests, Mach-O purity | [VERIFIED: `clang --version`] |
| Homebrew llvm@21 | clang 21.1.8 at `/opt/homebrew/opt/llvm@21/bin` | ELF and wasm32 purity objects, `llvm-nm`, `llvm-objdump` | [VERIFIED: `llvm@21/bin/clang --version`] |
| CMake | 4.4.3 (project floor `cmake_minimum_required(VERSION 3.25)`) | `xkq_core` OBJECT lib + `XKQ_BUILD_TESTS` option | [VERIFIED: `cmake --version`; CMakeLists.txt:3] |
| bash | 3.2.57 (`/bin/bash`) | All scripts; first line exactly `#!/bin/bash` | [VERIFIED: `/bin/bash --version`; checks/bash32-compat.sh scan loop] |
| awk | BWK awk 20200816 (no gensub/asort/strtonum; `delete arr` and `nextfile` DO work) | Table generator, selector | [VERIFIED: `awk --version`; ran both constructs] |
| Node | v26.10.0 | `WebAssembly.Module.imports` supplementary pass | [VERIFIED: `node --version`] |
| shasum | 6.02 | `shasum -a 256` for manifests | [VERIFIED] |
| git / curl / bsdtar | 2.41.0 / 8.7.1 / 3.5.3 | fetch script | [VERIFIED] |

Core compile flags (do not change; sys.c inherits them via the existing OBJECT target):
- Mach-O purity (purity.sh:65): `clang -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem $rd/include -fno-stack-protector -mgeneral-regs-only -fwrapv -Wunsequenced -O2 -Wall -Wextra -Werror=unsequenced`
- wasm32 (wasm-core-object.sh:4): `--target=wasm32 -mcpu=mvp -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem RESOURCE_DIR/include -fwrapv -O2 -c`
- Undefined-symbol allowlist (purity.sh:23): `PURITY_MEM_ALLOW='memcpy memset memmove memcmp'` on Mach-O/ELF; wasm has **no** allowlist. Opcode scan list today (purity.sh:37): `PURITY_OPCODES='^(mrs|msr|svc|rdtsc|rdtscp|syscall|sysenter)$'` (D-34 adds `rdrand|rdseed`).
- CMake target to extend (CMakeLists.txt:41): `add_library(xkq_core OBJECT c/core/l0_core.c)` -> add `c/core/sys.c`.

### Third-party data pins (not packages)
| Item | Value | Verified how |
|------|-------|--------------|
| Repo / commit | `github.com/SingleStepTests/65816` @ `307c63f5673c8c6b861c52f71ddb89212a227480`, 2026-10-16T15:09:21Z, still `main` HEAD | GitHub API `commits/main` today |
| Tree | `01f5dea9254640c9ff9c23131ad8d46fccd26ca8` | `git rev-parse HEAD^{tree}` in clone |
| LICENCE sha256 | `3f7d091c160096758dced3f5ac0b7d3fb14ce805ddabf63a45bc85f0103afcfe`, first line `Copyright (c) Thomas Harte, et al` | `shasum -a 256 LICENCE` |
| Files / tests | 512 files, 5,080,400 tests (508 x 10,000 + 4 MVN/MVP files x 100 = 5,080,000 + 400) | ls + arithmetic; line counts of 54.n/69.n |
| Aggregate anchor | sha256 of the output of `shasum -a 256 v1/*.json` (LC_ALL=C glob order, 11 s) = `e413c8f5eba430ec85f4dae2c85f94d9bc2de94711b8c244f25ce0a780dae1ce` | re-run this session |
| Sample | 3,060 lines, 1,697,124 bytes, sha256 `395f4fd1d06d30573bacd31546040de87cf21463ca873a695b9aea278282cc18` | re-run, both existing artifact and my awk selector |
| Fetch URL | `https://codeload.github.com/SingleStepTests/65816/tar.gz/307c63f5...` returns HTTP/2 200, `application/x-gzip`, filename `65816-<sha>.tar.gz` | `curl -sIL` today (tarball hash is not stable; verify per-file sha256, never the tarball) |
| Datasheet | WDC W65C816S, "March 13, 2024" edition, PDF sha256 `b9177e1b045d2c8a801d1b23619abb4e5b29b88868fa491df7296dbc0b13447e` | local copy used by the discussion; record this hash in `docs/cpu/design.md` |

The codeload tarball content vs the git clone I hashed is assumed byte-identical (no `.gitattributes`/eol conversion); the planner's fetch script verifies the 512 per-file hashes, which settles it at first run [ASSUMED: tarball equals clone bytes].

## Package Legitimacy Audit

No external packages are installed in this phase (C17, zero dependencies; no npm/pip/cargo). The vector set is third-party **data**, governed by the G3 decision file and ledger rows, not by package tooling. `gsd-tools package-legitimacy` was therefore not applicable.

**Packages removed ([SLOP]):** none. **Flagged ([SUS]):** none.

## Architecture Patterns

### System architecture (data flow)

```
 vectors.jsonl / mini-vectors ──> vecjson parser ──> cpu_vectors runner ──┐
 (host, tests/core)                                                       │ init regs+RAM(flat tail)
                                                                          v
 xkq_core_sys_run(s,target) ──loop──> xkq_core_cpu_step(s) ──one instr / MVN iter / int entry / WAI idle──>
        │                                   │ per cycle: (addr, pins, [data])
        │ clock<target?                      v
        │                       bus boundary: start=max(clock,hold_until); stall; access|idle;
        │                       clock=start+cost; accesses++; latch; trace record
        │                                   │            │ EAGER_ACCESS: catch_up(components, clock)
        │                                   v            v
        │                      region table -> device   probe device (own clock/LFSR)
        │                      (WRAM, $420D, flat mode)
        v
 test harness drains trace per step, compares regs/RAM(touched list)/cycles, then SHA-256s state
```

### Recommended structure (from D-01/D-05; names fixed by CONTEXT)
```
c/core/{sys.c,sys.h,bus.inc,power_on.inc,sched.inc,cpu_tables.inc(generated),cpu_modes.inc,cpu_exec.inc,cpu_special.inc}
tests/core/{vecjson.[ch],cpu_vectors.c,core_tests.c,...}      # XKQ_BUILD_TESTS, never installed
scripts/{gen-cpu-tables.sh,ssts65816-select.sh,ssts65816-fetch.sh}   scripts/lib/coretests.sh
docs/cpu/{design.md,opcodes.tsv,recipes.tsv}  docs/adr/{0002,0003}-*.md  docs/power-on.{md,tsv}
fixtures/{cpu/mini-vectors.jsonl,seed/*,third-party/ssts-65816/*,licenses/MIT.txt}
checks/{cpu-implemented.txt,mutants.tsv,...}
```

### Pattern 1: unity TU judged as one object
All three purity scripts judge each `*.c` alone; a cross-file `xkq_*` call fails `purity.import` (Mach-O, ELF) and `wasm.import` (nm and Node passes) [VERIFIED: reconciler exp1 findings file, re-read this session]. My probe (sys.c including bus/power_on/cpu_exec `.inc`) is clean on all three. Probe shape that passed: 128 KiB `uint8_t wram[]` in the struct, u64 fields, `mix(z) % 357368u`, nested fill loops (`for i<131072`), 256-way `switch` generated by macros, `((const uint8_t *)(s + 1))[addr & 0xFFFFFFu]`, `static const uint8_t` parallel tables, `_Static_assert(sizeof(...) % 16 == 0)`.

### Pattern 2: boundary algorithm (D-10) is the only place time advances
CPU recipes call `bus_read/write/idle` with pins; recipes never read `clock`. Per-instruction `pins_emx` snapshot supplies E/M/X letters (verified to be pre-instruction values: REP #$DA from P=$FF shows `m`,`x` in every cycle though X ends 0; XCE with E 1->0 still shows `e`; RTI native shows old M/X).

### Anti-patterns
- Gating a bus write on VDA (E-mode RMW modify cycle is a write without VDA).
- Reading time inside an instruction, or comparing end-of-run trace rings (see pitfalls).
- Function-pointer opcode tables (ELF `.data.rel.ro`, wasm table import), struct returns (wasm `__stack_pointer` import), `memset` for the 128 KiB WRAM (loop instead; `-fno-builtin` keeps it a loop).

## Don't Hand-Roll / Do Hand-Roll

| Problem | Decision | Why |
|---------|----------|-----|
| JSON parsing for vectors | Hand-roll the ~200-line strict subset parser (D-21) | Policy: no dependency; input is regular generated JSON; line max in the full set is 232,914 bytes (cap 1 MiB), `ram` max 1,959 entries (cap 4096), cycles max 7,000 (cap 16384) [VERIFIED: scan of 44/54 .e/.n files, the only large ones; other files max line 494 bytes in 69.n] |
| SHA-256 in tests | Reuse `consumer/sha256.[ch]` (already proven by row `sha256-vectors`); compile it into `xkq-core-tests` instead of writing another | Existing, vector-verified |
| Decimal ADC/SBC | Per-digit rule below, not a table | Verified against vectors |
| Opcode table | Generated from datasheet TSV (D-18); never copy another emulator's table | Rights policy |
| Fetch integrity | Per-file sha256 vs `MANIFEST.tsv`, not tarball hash | Tarball compression is not stable |

## Verified vector facts (measured this session at the pin)

1. **E-mode RMW modify cycle is a write.** `06.e` test 1 (ASL dp): cycles `[14075150,6,'dp-remx-']`, `[14075151,12,'-p-remx-']`, `[14075151,null,'---remx-']`, `[8651,116,'d--remxl']`, then `[8651,116,'---wemxl']` (re-write of the old value, VDA low, MLB active), then `[8651,232,'d--wemxl']`. Native `06.n` has `[23806,null,'---r-m-l']` instead (read, null). Datasheet note 17: "In the emulation mode, during a R-M-W instruction the RWB is low during both write and modify cycles." In the 3,060 sample: 112 cycles `---wemxl` across 28 RMW opcodes (4 each). [VERIFIED: vectors + WDC datasheet Table 5-7 notes]
2. **Cycle classification**: across all 16,796 sample cycles, `value==null` exactly equals "VDA, VPA, VPB inactive and RWB read" except 24 cycles, which are the WAI/STP 4th cycle `[null,null,'--------']` (rw `-`, no address). 46 distinct flag strings. [VERIFIED: script over SAMPLE.jsonl]
3. **Pins are pre-instruction E/M/X** (REP, XCE, RTI) as above. [VERIFIED]
4. **JSL in E=1**: `22.e` test 1 initial S=$0B59 pushes at $0159,$0158,$0157 (S high forced to 1 from the first push) final S=$0156 [VERIFIED]. **PEA/JSL with SL<2** go below page 1: `f4.e` S=$FD00(SL=0): pushes at $0100 and $00FF, final S=$01FE; S=$B701... second case pushes $0101,$0100, final $01FF; `48.e` (PHA, SL=0) pushes at $0100 and final S=$01FF (old-style op wraps within page 1). [VERIFIED]
5. **Direct-page rules, E=1, DL=0**: `B5.e` dp,X: $C700 + ((dp+X)&FF) = $C79C (page wrap); with DL!=0 the full 16-bit sum and an **extra IO cycle** (two IO cycles). PEI continues across the page: pointer bytes at $0CFF then $0D00 (datasheet 7.2 says the same for [d], [d],Y, PEI). `(d,x)` pointer high byte **wraps** inside the page: `e1.e` test 8669 reads `00f4ff` then `00f400`. [VERIFIED]
6. **Coverage holes (counted)**: for each of five modes (`(d)`, `(d),y`, `[d]`, `[d],y`, `(d,x)`) I scanned the eight opcodes' `.e` files (80,000 tests per mode) for DL=0 with the pointer's low byte at $FF. Hits: `(d)` 0, `(d),y` 0, `[d]` 0, `[d],y` 1, `(d,x)` 1. So the page-wrap edge of the pointer fetch is **absent from the sample and nearly absent from the full set**; hand-derived tests must cover it, and the claim's `not_tested` must say so. [VERIFIED: script]
7. **MVN**: test `54 n 1` is 850 iterations x 7 cycles = 5,950 cycles; each iteration re-fetches the three opcode bytes, reads source, writes destination, then two null-value IO reads at the destination address; with X=1 index registers wrap at 8 bits (X 76+850 -> 158, Y 39+850 -> 121) while the full 16-bit C counts (849 -> $FFFF); DBR ends = destination bank operand ($0E). Shortest tests per file: 54.e 28 cycles, 44.e 49, 44.n 63, 54.n 189; longest 7,000. [VERIFIED]
8. **WAI/STP**: 3 real cycles (fetch, IO PC+1, IO PC+1) plus the null placeholder; final PC = PC+1; vectors say nothing about halt or wake. [VERIFIED]
9. **BRK**: native: fetch, signature, push PBR, PCH, PCL, P, vector `d-v` pins at $FFE6/$FFE7, final PBR 0, 8 cycles; emulation: 7 cycles, no PBR push, vector $FFFE/F, pushed P keeps bit 4. [VERIFIED]
10. **Decimal mode (verified rule)**: for ADC/SBC immediate with D=1, 19,970 tests (69.e 4,962; 69.n 4,981 [2,433 8-bit + 2,548 16-bit]; e9.e 5,015; e9.n 5,012 [2,538 + 2,474]) all match (result, C, V, N, Z) with: per 4-bit digit from the low end, ADC `s=x+y+carry; if s>=10 {s=(s+6)&15; carry=1} else carry=0`; V from the sum with the **unadjusted top digit** (`~(a^b)&(a^pre)&sign`, `pre` = adjusted low digits plus low 4 bits of the unadjusted top sum); SBC `s=x-y-borrow; if s<0 {s=(s-6)&15; borrow=1} else borrow=0`, C and V from the **binary** subtraction `a-b-(1-C)`; N and Z from the final decimal result at the active width. Includes invalid BCD digits. The algorithm statement is the standard decimal-mode description (6502.org decimal-mode tutorial) [ASSUMED: source citation from memory]; its correctness at the pin is [VERIFIED: vectors]. Other addressing modes share the ALU, but only immediate was run here.
11. **Table 5-7 polarity**: group 22a lists the hardware interrupt as cycle 1 `VPB=1 MLB=1 VDA=1 VPA=1 PBR,PC "IO"`, cycle 2 VDA=VPA=0, pushes with RWB 0, and the vector cycles with **VPB=0**. Table columns are electrical levels (VPB, MLB active low; RWB 1 = read); the vectors print a letter when active. The recipes TSV needs an explicit polarity conversion. [VERIFIED: datasheet text lines ~2386-2395]
12. **RESET**: D=0, DBR=0, PBR=0, SH=01, XH=YH=0, E=1, M=X=1, D flag 0, I=1; A, XL, YL, SL not initialised; RWB stays high during the stack cycles; STP/WAI cleared (datasheet 2.25 and note 10). [VERIFIED: datasheet text]

## Common Pitfalls (planner: turn each into a verification step)

1. **E-mode RMW dummy write (fact 1).** Recipes for the 28 RMW opcodes must emit a *write of the unmodified value* (pins WR|MLB, no VDA) in E=1 and an IO read in E=0. Wrong shape fails every RMW vector in `.e`. Warning sign: cycle-count right, flags string wrong at one index.
2. **NOMEM must not swallow writes** (Decision challenge 1): a `---w` cycle costs 8 in flat mode and performs the store.
3. **Electrical-level transcription (fact 11).** Convert VPB/MLB (active low) and RWB when writing `recipes.tsv`; add a `cpu-optable` self-check that every recipe's first cycle is `VDA=VPA=1`.
4. **Indexing IO cycle rules** (datasheet note 4): added for page crossing, for writes, or when X=0; address is the uncorrected one; in E=1 / X=1 it carries an invalid address. Reads with X=1 and no crossing have no extra cycle. DL!=0 adds one IO cycle to every direct mode (note 2); REP/SEP are always 3 cycles (note 1).
5. **Emulation stack and DP wraps (facts 4-5).** Old-style stack ops wrap in page 1; JSL, JSR (a,x), PEA, PEI, PER, PHD, PLD, RTL step outside it (datasheet 7.1) then SH is forced to 1; `(d,x)`/`(d)`/`(d),y` pointer fetches wrap in page with DL=0, `[d]`, `[d],y`, PEI do not. The vectors barely test the DP-wrap edge (fact 6): write ~6 hand-derived cases.
6. **MVN/MVP (fact 7).** Count is the full C regardless of M; index width follows X; DBR := destination bank; PC stays on the opcode between iterations; the harness concatenates per-step trace drains and compares to the single vector cycle list.
7. **P/E commit timing.** Commit after the last cycle; snapshot `pins_emx` before the first. Mode changes force XH=YH=0, SH=1 (datasheet 7.10); MX pin is documented invalid in the cycle after REP/SEP/PLP (7.7) but the vectors show the pre-instruction values.
8. **WAI/STP placeholder.** Exclude the 4th all-null cycle from the clock-delta check and from the cycle compare (24 in the sample); the CPU emits 3 cycles then halts. Native `cb.n` pins show `--x-`, so the E/M/X letters follow P at instruction start.
9. **Trace ring is 32 records**: "identical trace" in D-15 must mean identical *drained logs* (drain after every step into a host buffer), not identical ring contents; chunked runs {1,7,1364} will overflow the ring otherwise (sticky overflow must be asserted false).
10. **Equivalence tests need a common end point**: LAZY lags by design, so call a final `catch_up(clock)` (or the documented end-of-run sync) before serialising/hashing, or LAZY vs EAGER_ACCESS will differ for the wrong reason. The skip-pre-write-sync mutant must make LAZY diverge in a case where the probe device is read or written mid-run (a CPU access to its window), otherwise the final catch-up hides it.
11. **`sizeof(xkq_core_sys) % 16`**: a probe with remainder 8 failed `_Static_assert` on ELF and wasm32 compiles (u64 alignment 8, same layout), so add explicit padding words and keep the assert; the 16-byte multiple also keeps `(uint8_t *)(s + 1)` 16-aligned. ASan does not catch a forgotten flat tail (reconciler exp2), so `set_flat` must range-check `tail_bytes` and tests must `calloc(1, sizeof + 16 MiB)`.
12. **Facade path** (unchanged in Phase 2): `xkq_create` allocates through a `uint32_t bytes` hook, counts a misaligned pointer as allocation failure and statically requires `_Alignof(struct xkq_machine) <= 16` (facade.c:22-23, 28-35); header contract: "`alloc` returns memory aligned to at least 16 bytes or NULL" (xkq.h:39-40). A 128 KiB + <2 KiB state fits; it must never be built on a stack and must be all-zero valid. Phase 3 wires it; do not touch it now.
13. **Existing rows that Phase 2 can break**: `check-names` `names.symbol` (every exported name must start `xkq_`; make helpers `static`), `names.brand-leak` (the string made of "super"+"friend" must not appear in any tracked file outside `.planning/ .claude/ AGENTS.md docs/ README.md`, so not in `tests/`, `scripts/`, `checks/`, `fixtures/`, comments included; check-names.sh:259-266), `poison-differential` (`poison-probe-field` exactly once over `c/core/*.c`, poison-differential.sh:45-48), `bash32-compat` (every `scripts/*.sh`, `scripts/lib/*.sh`, `checks/*.sh` line 1 exactly `#!/bin/bash`; no `declare -A`, `mapfile`, `${v,,}`, `&>>`), `facade-imports` (compiles every `c/core/*.c` standalone; no cross-file calls), and `artifact.lib_plain.sha256` changes (expected).
14. **Clock-delta check classification** (D-04/D-21): classify by the vector (`value==null` internal, else access) *after* excluding the WAI/STP placeholder. Internal 6, access 8; `clock_end - clock_start == 6*n_int + 8*n_acc` per test is then an independent check (it also protects against a double-charge mutant).
15. **Selector speed**: without `nextfile` the awk selector reads all 2.7 GB (56 s at load 20); with `nextfile` it is 11 s and byte-identical output.
16. **Interrupt-entry shape** (hand-derived only; vectors have none): per Table 5-7 22a, cycle 1 is an opcode-fetch-shaped read (VDA=VPA=1) at PBR:PC with the data discarded and PC not advanced, cycle 2 an IO, then pushes (PBR only if E=0; P with B=0 for IRQ/NMI in E=1), then the vector read with VPB; native 8 cycles, emulation 7.
17. **`I` visibility at the poll** (D-16) is a model rule with no independent oracle here; record it in ADR 0003 as an assumption and keep tests labelled "hand-derived".

## Prototype selector (verified: output sha256 `395f4fd1...cc18`, 11 s, `/bin/bash` 3.2 + BWK awk)

```awk
# LC_ALL=C awk -f select.awk v1/*.json   (glob order = ascending file name)
function strip(s) { sub(/^\[/, "", s); sub(/,$/, "", s); sub(/\]$/, "", s); return s }
function flush(   i, k, best, bi, c, kept) {
  if (fname == "") return
  if (op == "44" || op == "54") {                 # 3 fewest cycle entries, ties lower index, file order
    for (i = 0; i < nl; i++) used[i] = 0
    for (c = 0; c < 3; c++) { best = 1e9; bi = -1
      for (i = 0; i < nl; i++) if (!used[i] && cy[i] < best) { best = cy[i]; bi = i }
      used[bi] = 1 }
    for (i = 0; i < nl; i++) if (used[i]) print line[i]
  } else if (mode == "e") { for (i = 0; i < 4 && i < nl; i++) print line[i] }
  else { delete cnt; kept = 0                     # 2 per (M,X) stratum of initial p
    for (i = 0; i < nl; i++) { k = st[i]; if (cnt[k] < 2) { cnt[k]++; print line[i]; kept++ } }
    if (kept != 8) { print "ssts.select short stratum " fname > "/dev/stderr"; bad = 1 } }
}
FNR == 1 { flush(); fname = FILENAME; n = split(FILENAME, parts, "/"); b = parts[n]
           op = substr(b, 1, 2); mode = substr(b, 4, 1); nl = 0 }
{ if (nl >= 100) nextfile
  s = strip($0); line[nl] = s
  i = index(s, "\"p\": "); p = substr(s, i + 5) + 0
  st[nl] = int(p / 32) % 2 "" int(p / 16) % 2     # bit5 M, bit4 X of initial p
  j = index(s, "\"cycles\":"); t = substr(s, j); cy[nl] = gsub(/"/, "\"", t) / 2
  nl++ }
END { flush(); if (bad) exit 1 }
```
It reads only `initial.p` and cycle counts, never results ("by position, not by outcome", write that sentence in the selector header and the G3 file). The first `"p": ` match is `initial.p` because `"pc": ` does not contain it. The selector is an acceptance-tested script, not a required row (it needs the full set); it belongs to `ssts65816-upstream-pin`.

## Decision challenges

1. **D-04 "NOMEM for no-pin cycles" is under-specified and, read literally, wrong for E-mode RMW.** Evidence: 112 sample cycles `---wemxl` (WR, MLB, no VDA/VPA/VPB) carry a value and are real writes (datasheet note 17; 06.e test 1). Required rule: NOMEM (bit 19, cost 6, no device access) iff none of VDA/VPA/VPB **and not WR**; a WR cycle without VDA performs the write and costs 8 in flat mode. Also state in D-21 that the WAI/STP 4th cycle is excluded from the clock-delta check. Fix is a one-line clarification in plan 02-01 and 02-04; no reversal.
2. **No other factual error found.** Spot-verified and consistent: pin/tree/licence/sample/aggregate hashes; 5,080,400 count; harness caps (1 MiB line, 4096 ram, 16384 cycles all exceed observed maxima of 232,914 / 1,959 / 7,000); stall arithmetic (3 NOPs in the `$0000-$1FFF` system mirror cost 8, internal 6: 14 each = 42; hold 100 -> end 142 stall 100; hold 64 at clock 14 -> instruction 2 starts 64, stall 50, ends 78, instruction 3 ends 92; hold 10 no-op); pre-instruction pin letters; cross-file purity failure.
3. Efficiency note (not a challenge): use `nextfile` in the selector (fact 15).

## Environment Availability

| Dependency | Required by | Available | Version | Fallback |
|------------|-------------|-----------|---------|----------|
| Apple clang + CMake | build, Mach-O purity | yes | 21.0.0 / 4.4.3 | none needed |
| Homebrew llvm@21 | ELF/wasm purity, `llvm-nm` | yes | 21.1.8 | exit 2 naming `brew install llvm@21` (existing) |
| Node | wasm imports pass | yes | 26.10.0 | pass is supplementary |
| /bin/bash 3.2, awk, shasum | scripts | yes | 3.2.57 / 20200816 / 6.02 | none |
| Network (github, codeload) | `ssts65816-fetch.sh` only | yes (HTTP 200 today) | - | `XKQ_SSTS65816_DIR` pointing at an owner-provided copy |
| Disk for full set | scheduled lane | yes (410 GiB free) | ~3.5 GB needed | - |
| Python 3.14 | not used by any check | present | - | do not introduce into checks |

Machine load during research was 20 (1-minute); lane timing claims must be measured under both idle and loaded conditions (H8 budget 150 s idle / 240 s loaded).

## Validation Architecture

### Test Framework
| Property | Value |
|----------|-------|
| Framework | Project check runner `scripts/check.sh` (inventory rows, each with a negative control) + host C test executables `xkq-core-tests`, `xkq-cpu-vectors` built by `scripts/lib/coretests.sh` (CMake `XKQ_BUILD_TESTS=ON`, sanitized, never installed) |
| Config | `checks/inventory.tsv` (columns: id, lane, rung, command, timeout, control command, control token, failure caught) and append-only `checks/inventory.ids` |
| Quick run | `/bin/bash checks/<row-id>.sh` (the row owned by the task) plus `/bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` after any C change |
| Full suite | `scripts/check.sh` (required lane); `scripts/check.sh --lane scheduled` for the three scheduled rows; milestone evidence `scripts/check.sh --require-clean` on a clean tree |

### Phase Requirements -> Test Map
| Req | Behavior | Check id(s) (D-33) | Type | Command | Exists |
|-----|----------|--------------------|------|---------|--------|
| CPU-01 | opcode/mode tables self-consistent and reproducible | `cpu-optable`, `cpu-tables-repro` | static + control | `bash checks/cpu-optable.sh`, `bash checks/cpu-tables-repro.sh` | Wave 0 |
| CPU-01 | per-access cost accounting (6/8 clock-delta per vector; access shape equals recipes) | `core-tests` (`cpu.recipe-shape`, `bus.cost-*`), `cpu-vectors-sample` | unit + vectors | `bash checks/core-tests.sh` | Wave 0 |
| CPU-01 | semantics vs original oracles, hand-derived (RESET, NMI/IRQ/BRK/COP entry, WAI wake, STP, XCE/REP/SEP, MVN edge, decimal, DP/stack wrap) | `cpu-mini-vectors`, `core-tests` (`cpu.hand-*`) | unit | `bash checks/cpu-mini-vectors.sh` | Wave 0 |
| CPU-01/02 | pinned sample passes; ratchet: listed opcodes pass, unlisted fail `fault=1`, final = all 256 | `cpu-vectors-sample` (L1) | vectors | `bash checks/cpu-vectors-sample.sh` | Wave 0 (after G3) |
| CPU-02 | negative controls fire exactly once on the right field; no-op mutant surviving is reported | `cpu-vectors-controls`, `core-mutants` | control | `bash checks/cpu-vectors-controls.sh`, `bash checks/core-mutants.sh` | Wave 0 |
| CPU-01/02 | full set `ran=5080400`, pin intact | `cpu-vectors-full`, `ssts65816-upstream-pin` (scheduled, L1) | scheduled | `scripts/check.sh --lane scheduled` | Wave 0 |
| CPU-03 | hold cases A/B/C, injector between two accesses of one instruction, hold changes no latch/value | `core-tests` (`bus.hold-A/B/C`, `sched.inject`), `core-mutants` (`ignore-hold`, `hold-changes-latch`) | unit + mutant | `bash checks/core-tests.sh` | Wave 0 |
| COR-04 | golden streams, region coupling, sweep, no stored seed, no entropy/clock/rdrand | `power-on-golden`, `seed-sweep`, `core-purity-mutations` (`seed-stored`, `entropy-call`, `clock-call`, `rdrand`, `date-time-macro`), `core-tests` (`power.poison-fill`), scheduled `seed-sweep-wide` | golden + control | `bash checks/power-on-golden.sh`, `bash checks/seed-sweep.sh` | Wave 0 |
| COR-04 | run record carries seed/policy; override rejected in required record | `identity-validate` (extended) | record | `bash checks/identity-validate.sh` | exists, extend |
| COR-06 | pack invariant on every read, unmapped read, latch owners, driven mask fail-closed, speed oracle | `core-tests` (`bus.pack`, `bus.unmapped`, `bus.latch-owners`, `bus.speed-oracle`, `bus.debug-hooks-off`), `core-mutants` | unit + mutant | `bash checks/core-tests.sh` | Wave 0 |
| COR-07 | ADR 0003 sections present; P1-P3 x LAZY/EAGER_ACCESS x chunks {whole,1,7,1364} equal; time guard 2^62; skip-pre-write-sync mutant diverges | `scheduler-adr`, `core-tests` (`sched.equiv-*`, `sched.time-guard`), `core-mutants` | doc + unit | `bash checks/scheduler-adr.sh` | Wave 0 |
| FIX-03 | ledger rows + bound decision file; tp-approved/missing/declined/sha-mismatch | `check-ledger`, `check-rights`, `rights-detectors` (extended), `ssts65816-upstream-pin` | static | `bash checks/rights-detectors.sh` | exists, extend |

### Sampling Rate
- **Per task commit:** the owning row's quick command, `core-purity`, `wasm-core-object`, and (when `checks/`, `scripts/` change) `bash32-compat`, `inventory-lint`.
- **Per wave merge:** `scripts/check.sh`, duration recorded (target at most 150 s idle, 240 s loaded).
- **Phase gate:** `scripts/check.sh --require-clean` green; one scheduled full-set run (`ran=5080400`, pin, duration) recorded in `02-VERIFICATION.md`; `/gsd-verify-work`.

### Wave 0 Gaps
- [ ] `tests/core/` scaffold, `scripts/lib/coretests.sh` (idempotent, stamp = tree hash), `XKQ_BUILD_TESTS` option.
- [ ] **A required-case inventory for `core-tests`**, for example `checks/core-tests.expected` compared exactly with the binary's printed case ids (fail on missing/renamed/skipped), mirroring `checks/tests.expected` for the consumer. D-17/D-33 name case ids but no expected-list file; add it so "tests silently stop running" is covered (project rule).
- [ ] ADR 0002 has no parsing row (only 0003 has `scheduler-adr`); either extend that row to both ADRs or accept that 0002 is review-only and say so in `docs/checks.md`.
- [ ] `checks/mutants.tsv` with the `none` mutant; `checks/cpu-implemented.txt`; `fixtures/cpu/mini-vectors.jsonl`; golden/sweep fixtures with ledger rows; inventory.ids appends; control scripts per row.
- [ ] Hand-derived DP-wrap edge cases (fact 6) and E-mode RMW cases in the mini set so they exist before the sample arrives.

## Security Domain

`security_enforcement` is enabled (ASVS level 1, block on high).

| ASVS category | Applies | Standard control |
|---------------|---------|------------------|
| V2/V3/V4 Authn/session/access | no | no accounts or services |
| V5 Input validation | yes | strict JSON subset parser with fixed key order, range-checked decimals, static buffers and caps (1 MiB line, 4096 ram, 16384 cycles); malformed-file parser cases are required controls (`cpu-vectors-controls`); `ran` must equal file line count |
| V6 Cryptography | no new use | SHA-256 only as integrity/identity; reuse `consumer/sha256` |
| V10/V14 Supply chain, config | yes | pin by commit + per-file sha256 manifest; HTTPS only; no execution of fetched content; no network inside any required row |

| Threat | STRIDE | Mitigation |
|--------|--------|------------|
| Tarball path traversal / absolute paths on extract | Tampering | extract into a fresh temp dir with bsdtar, reject entries outside the single top directory, then verify 512 hashes before the atomic `mv` |
| Upstream force-push or silent corruption | Tampering | manifest hashes; mismatch = `ssts.pin-drift`; missing dir = exit 2, never a skip |
| Parser overflow/DoS on a hostile vector file | DoS | caps above, per-test cycle cap `cpu.vector-runaway`, line cap |
| Rights: ROM-like blobs entering the tree | Info disclosure/legal | verbatim JSON passes `check-rights` (reconciler: `RIGHTS clean`), licence file vendored, G3 decision file bound per row |
| Host entropy in the core | Tampering (determinism) | purity plants (D-34), `seed-stored` plant, identity-validate keys |

## Assumptions Log

| # | Claim | Section | Risk if wrong |
|---|-------|---------|---------------|
| A1 | codeload tarball bytes equal the git-clone bytes I hashed | Standard Stack | fetch script fails the 512-hash check at first run (caught immediately; fall back to `git fetch --depth 1`) |
| A2 | The decimal-mode rule's literature source (6502.org decimal-mode tutorial) is cited correctly | Verified facts 10 | citation only; correctness is vector-verified for immediate mode (other modes untested here) |
| A3 | `I` flag visibility at the interrupt poll for CLI/SEI/PLP/REP/SEP follows D-16 | Pitfall 17 | Phase 3 timing (S13) may need adjustment; no Phase 2 vector can catch it |
| A4 | Hardware-interrupt entry cycle 1 is an opcode-fetch-shaped discarded read (from datasheet Table 5-7 22a as extracted from PDF text) | Pitfall 16 | hand-derived entry tests wrong in pin letters; PDF text extraction could mis-order columns, re-check against the PDF page 41 image during 02-03 |
| A5 | New wrap edges listed in Pitfall 5 for `(d)`/`(d),y` follow datasheet 7.2 by omission (only [d], [d],y, PEI are listed as exceptions); vectors have 0 hits to confirm `(d)` | Pitfall 5 | CPU wraps wrongly in a rare case the sample cannot see; the scheduled full lane has about 1 expected hit per opcode family |

## Open Questions (RESOLVED)

1. **Interrupt poll timing and delays (D-16 constants).** Resolved-by-decision for Phase 2 (ADR parameter, 0 delay, hand-derived tests); the hardware question is deferred to Phase 3 (S13) and recorded as not tested. RESOLVED for Phase 2.
2. **Idle-cycle latch behaviour (D-08).** Resolved-by-decision (unchanged, recorded assumption, in `not_tested`).
3. **`ABORT`.** Resolved-by-decision (reserved, not implemented).
4. **Real `(d)`/`(d),y` wrap at dp=$FF, DL=0, E=1.** RESOLVED by plan: hand-derived datasheet cases in plan 02-07 Task 2, a first full-set run while the CPU plans still own the code (revision 1 adds it at plan 02-10), and recording in 02-11 Task 3; the claim's `not_tested` names the gap.
5. **Whether `core-mutants` mutant builds fit the 300 s row budget** with the unity TU (-O0 rebuild per mutant, about 12). RESOLVED by plan: measured in plan 02-15 (Task 1 creates the `core-mutants` row, split out of 02-01; Task 2 times the lane with `scripts/lane-budget.sh --plan 02-15`) with the re-measure rule (plan-wide rule 7 of 02-01), and re-measured whenever sys.c grows (H8).
6. **Datasheet Table 5-7 transcription vs PDF layout** (typos such as "6.2", "7.3", "PBR-PC+1" noted by the discussion). Resolved-by-decision (vectors override with a recorded TSV note); an independent re-read of the PDF image for polarity-sensitive rows is advisable.

## Sources

### Primary (HIGH)
- Local measurements this session: vector files at pin (clone in scratchpad), `SAMPLE.jsonl`, my awk selector, Python scans for facts 1-10 (decimal, DP wrap, MVN, caps, cycle classification), probe unity TU run through `checks/core-purity.sh` and `checks/wasm-core-object.sh`.
- WDC W65C816S datasheet, March 13, 2024 (Tables 5-7 notes 1-17, 2.25 Reset, 7.1-7.21).
- Repo files read: `CMakeLists.txt`, `scripts/lib/purity.sh`, `checks/{core-purity,wasm-core-object,core-purity-mutations,facade-imports,check-names,bash32-compat,poison-differential}.sh`, `c/facade/facade.c`, `c/core/l0_core.h`, `include/xkq/xkq.h`, `checks/inventory.tsv`, `claims/RUNGS.md`, `docs/checks.md`.
- GitHub API (`commits/main`) and codeload HTTP HEAD, 2026-11-09.
- Discussion reports `reconciliation.md`, `area-A.md`, `area-B.md` (for E-mode behaviour already measured there; re-verified where cited above).

### Secondary / Tertiary
- 6502.org decimal-mode tutorial as the algorithm's literature source [ASSUMED]; area C/E tables for bus and scheduler numbers (stall cases re-derived, region table not re-verified against Anomie/fullsnes in this pass).

## Metadata

**Confidence breakdown:**
- Standard stack and pins: HIGH (all re-run).
- Architecture/purity: HIGH (probe passed on three targets; realistic CPU code size may change compile timings, not verdicts).
- Pitfalls: HIGH for facts 1-10 (data-verified), MEDIUM for 16-17 (no oracle).
- Validation architecture: MEDIUM-HIGH (command file names follow the `checks/<id>.sh` convention but are the planner's to create).

**Research date:** 2026-11-09. **Valid until:** the pin changes upstream (re-check `commits/main`) or the owner re-pins; otherwise 30 days.
