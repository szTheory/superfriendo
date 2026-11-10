---
phase: 02-65c816-cpu-and-bus-contract
plan: 04
subsystem: cpu-core
tags: [c17, cpu-step, vector-harness, ratchet, mini-vectors, pin-snapshot, d-19, d-20, d-21, cpu-01, cpu-02]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-01 bus boundary, flat mode, trace ring and core-tests; plan 02-02 register fields; plan 02-15 mutant runner; plan 02-14 purity layers; plan 02-03 generated opcode tables and recipes
provides:
  - "xkq_core_cpu_step: E/M/X snapshot, opcode fetch, NOP (EA) and WDM (42) from recipe group 19a, every other opcode performs its fetch then returns FAULT with fault = 1"
  - "xkq_core_cpu_invariants, xkq_core_cpu_write_state / xkq_core_cpu_read_state (XKQ_CPU_STATE_BYTES = 80), xkq_core_debug_set_regs"
  - "bus boundary ORs the per-instruction pins_emx snapshot into trace pin-byte bits 4-6; 0 outside a CPU step"
  - "tests/core/vecjson.[ch]: strict JSON-subset vector parser with static caps and vec.* refusal ids"
  - "tests/core/cpu_vectors.c: xkq-cpu-vectors runner (per-cycle compare, clock delta, implemented-opcode ratchet, pinned counts)"
  - "required row cpu-mini-vectors with a working negative control (cpu.vector-mismatch); 24 original hand-derived vectors with docs/cpu/mini-vectors.md derivations"
affects: [02-06, 02-12, 02-13, 02-07, 02-05, 02-08, 02-09, 02-10, 02-16, 02-11]

plan_head_before: 05ca03a1d3a0500f3c835b89068ea362e7eb4c9c
plan_head_after: 2667313e07c2238a2fab0011296f68b2820dbc27

actuals:
  tokens: 24000
  tasks: 3
  commits: 3

tech-stack:
  added: []
  patterns:
    - "the runner never reads the core's tables: the opcode comes from the vector's initial RAM, every expectation from the file"
    - "ratchet: a listed opcode must pass, an unlisted one must fault after its fetch; the faulting count is pinned, so an opcode can never be silently skipped"
    - "flat memory restored from a touched-address list, never a 16 MiB clear per test"
    - "pin byte layout of a trace record: bit0 d, bit1 p, bit2 v, bit3 write, bit4 e, bit5 m, bit6 x, bit7 l; the vector string is d p v r/w e m x l"

key-files:
  created:
    - c/core/cpu_exec.inc
    - tests/core/vecjson.h
    - tests/core/vecjson.c
    - tests/core/cpu_vectors.c
    - checks/cpu-vectors.sh
    - checks/cpu-implemented.txt
    - checks/cpu-vectors.pins
    - fixtures/cpu/mini-vectors.jsonl
    - docs/cpu/mini-vectors.md
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - c/core/bus.inc
    - tests/core/CMakeLists.txt
    - tests/core/core_tests.c
    - scripts/lib/coretests.sh
    - checks/core-tests.expected
    - checks/mutants.tsv
    - checks/inventory.tsv
    - checks/inventory.ids
    - fixtures/LEDGER.tsv
    - docs/checks.md

key-decisions:
  - "State block: 3 u64 (poll_clock, nmi_edge_at, irq_assert_at, all ones from init) and 4 u32 (halt, pend, pins_emx, fault) added; the pad words grew to five so sizeof stays a multiple of 16"
  - "Ratchet count in the summary line is the number of unlisted tests that faulted correctly; an unlisted test that does not fault is a separate cpu.ratchet finding, not a mismatch"
  - "Wildcards = cycles with a null value and a real r/w letter; placeholders = cycles whose r/w position is '-' (excluded from compare and clock delta)"
  - "The step does not yet implement the HALTED path (WAI/STP are unimplemented opcodes and fault); a later plan adds it"

patterns-established:
  - "new cases that read the bus use rd(); the vector runner and parser are excluded from the hosted mutant build by name (already in core-mutants.sh)"

requirements-completed: []

duration: about 55 min
completed: 2026-11-10
status: complete
---

# Phase 2 Plan 04: CPU step skeleton, vector harness and original mini vectors Summary

The core now has a CPU step that executes NOP and WDM through the bus boundary (with the E/M/X pin snapshot) and fails closed on every other opcode, and a strict vector parser plus a runner with a fail-closed implemented-opcode ratchet, driven by 24 original hand-derived vectors as the required row `cpu-mini-vectors`.

## Accomplishments

- **CPU skeleton (CPU-01 first half).** `xkq_core_cpu_step` snapshots E/M/X before the first cycle, fetches the opcode with VDA|VPA, executes NOP/WDM per recipe group 19a (fetch + one NOMEM internal cycle, PC wraps inside the program bank), and for any other opcode sets `fault = 1` and returns FAULT. A non-zero fault is sticky and costs no bus cycle. `poll_clock` records the t_start of the last cycle. Invariants, serialization (80 bytes, little endian, refusal without change) and `xkq_core_debug_set_regs` are in `c/core/cpu_exec.inc`.
- **Pin snapshot in the boundary.** `c/core/bus.inc` ORs `pins_emx & 0x70` into the trace pin byte; outside a step the bits are 0. The extended `bus.trace-record` pins the whole layout ($01 for d, $88 for write+l, $00 idle, $73/$70 for a NOP step in emulation mode, $43/$40 for native M=0 X=1) and that a direct read after a step records bits 4-6 as 0.
- **Harness (CPU-02 harness half).** `vecjson` implements the D-21 grammar and caps (1 MiB line, 4096 RAM entries, 16384 cycles); `xkq-cpu-vectors` compares in the fixed order `fault, cycles.count, cycle[i].addr|value|pins, final registers, final.ram, clock.delta, invariants`, enforces the ratchet and the pinned counts, and prints `FAIL name=... field=...` plus the summary and a labelled `trace_sha256` repeatability line. `checks/cpu-vectors.sh --set mini [--control]` wraps it; the control adds 1 mod 65536 to the first vector's final `a` and must exit 1 with `cpu.vector-mismatch`.
- **24 original vectors** (`ea e 9001` .. `e9 n 9024`) covering PC bank wrap, REP/SEP/XCE mode changes, emulation-mode DP page wrap for `(d)`, `(d),y` (with a page-cross indexing cycle), `(d,x)`, long pointers that continue into the next page, PEI across the page, emulation RMW modify-cycle writes (`---wemxl`), JSL/PEA stack pushes below page 1, MVN over two bytes, BRK, and decimal ADC/SBC (including an invalid BCD digit). Each is derived in `docs/cpu/mini-vectors.md`. Run result: `ran=24 pass=4 fail=0 ratchet=20 wildcards=17 placeholders=0 skipped=0`; the 20 non-NOP/WDM vectors are ratchet-expected until their opcodes are implemented.
- **Core-tests cases** `cpu.unimplemented-fault`, `cpu.pins-snapshot`, `cpu.set-regs-range`, `cpu.invariants`, `cpu.state-roundtrip`, plus extended `bus.trace-record` and `debug.hooks-off` (37 cases, none skipped).
- **Mutants** `bus-drop-emx`, `cpu-emx-leak`, `cpu-silent-unimplemented` with failing sets derived by hand before the run; all 9 mutants detected by exactly their declared cases; the six existing rows needed no change.

## Verification

- `scripts/lane-budget.sh --plan 02-04`: `CHECK RESULT: PASS (32/32 required, 32 controls, lane=required) run=20261110T073328Z-32994`, real 86.43 s at load 5.71 (idle mode, ceiling 130 s), `verdict=ok`.
- `checks/cpu-vectors.sh --set mini` passes; `--control` exits 1 with `FAIL-REASON: cpu.vector-mismatch`; `core-tests`, `core-mutants`, `core-purity`, `core-purity-mutations`, `wasm-core-object`, `facade-imports`, `check-ledger`, `claim-lint`, `inventory-lint` all pass.
- Task acceptance: `grep -c '^op=' checks/cpu-implemented.txt` = 2, ledger row count 1, 24 vector lines and 24 `## ` sections, 2 lines with `"---wemxl"`, `grep -c 'pins_emx' c/core/bus.inc` >= 1, `grep -c '^| 02-04 |' docs/checks.md` = 1.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 2 - Missing critical functionality] Three mutants for the new pin snapshot and fault rules**
- **Found during:** Task 3 (mutant upkeep)
- **Issue:** The plan asks to re-derive mutant sets, but nothing mutated the new snapshot OR, its clearing at the end of the step, or the fault value, so those assertions could have been vacuous.
- **Fix:** Added rows `bus-drop-emx`, `cpu-emx-leak`, `cpu-silent-unimplemented` to `checks/mutants.tsv`, failing sets derived by hand.
- **Files modified:** checks/mutants.tsv
- **Commit:** 2667313

**2. [Rule 3 - Blocking issue] The state block needed padding words to stay 16-byte multiple**
- **Found during:** Task 1
- **Issue:** The new fields (3 u64, 4 u32) would have broken `sizeof(xkq_core_sys) % 16 == 0` (flat tail alignment, D-04).
- **Fix:** `pad3` and `pad4` added; init writes every pad word (the `sys.init-writes-every-byte` case still passes).
- **Files modified:** c/core/sys.h, c/core/sys.c
- **Commit:** c1a66b8

**Total deviations:** 2 auto-fixed (1 missing critical, 1 blocking). **Impact:** none on scope or interfaces.

## Notes for the next plans

- `xkq_core_cpu_read_state` also refuses a `pend` above 15, a `pins_emx` with bits outside 4-6 and `halt` above 2.
- The summary field `ratchet=R` counts unlisted tests that correctly faulted; `pinned.SET.unimplemented` must equal it. Plans that implement opcodes must add `op=XX` lines and lower the pinned count in the same commit (mini now 20).
- Datasheet-derived uncertainties that the mini vectors encode and the sample must confirm (recorded in `docs/cpu/mini-vectors.md`): WDM shape (group 19a), the JSL internal-cycle address (printed `0,S`, taken as the S at instruction start), the 8-bit RMW modify-cycle address (data address, not +1), the `(d),y` uncorrected indexing-cycle address, and the BRK/SBC decimal invalid-digit results. When an implementation disagrees, re-derive the vector against the sample and note the fix in its section.
- `checks/core-mutants.sh` already excludes `cpu_vectors.c` and `vecjson.c` from the hosted mutant build; no change was needed. A mutant suite that runs vectors (`mini`) still needs `run_mutant` extended (plan 02-13).
- `tests/core` files must not name a core `.c` source or include a `.inc` (the `core-recompiled` rule); the runner includes `sys.h` and `../../consumer/sha256.h` only.

## Known Stubs

None. (The 20 ratchet-expected vectors are intentionally unimplemented opcodes, fail-closed by design.)

## Threat Flags

None. The only new input surface is the vector-file parser (T-02-13 .. T-02-15 of the plan's threat model: static caps, range checks, runaway cap, pinned counts, control all in place).

## Self-Check: PASSED

- Created files exist: c/core/cpu_exec.inc, tests/core/vecjson.h, tests/core/vecjson.c, tests/core/cpu_vectors.c, checks/cpu-vectors.sh, checks/cpu-implemented.txt, checks/cpu-vectors.pins, fixtures/cpu/mini-vectors.jsonl, docs/cpu/mini-vectors.md.
- Commits c1a66b8, 4afc913, 2667313 are ancestors of HEAD; measured commit count since the plan head is 3.
