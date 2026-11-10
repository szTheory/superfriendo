---
phase: 02-65c816-cpu-and-bus-contract
plan: 01
subsystem: core-bus
tags: [c17, unity-build, bus-contract, open-bus, latch-owners, region-cost-table, hold, trace-ring, white-box-tests, lane-budget]

requires:
  - phase: 01-foundation
    provides: purity rows, canonical check runner, inventory contract, l0 core style rules
provides:
  - c/core/sys.[ch] and bus.inc: packed read (byte, driven mask, latch source, NOMEM), four latch owners, 12-row const region cost table, hold seam, 32-record trace ring, flat test mode, debug hooks
  - xkq-core-tests (sanitized white-box runner) with the pack-invariant checking read helper rd()
  - required row core-tests with structural rules and controls
  - two purity plants (fn-table, cross-file-call)
  - per-plan lane budget file and gate script
affects: [02-15, 02-02, 02-14, 02-03, 02-04, 02-05, 02-06, 02-07, 02-08, 02-09, 02-10, 02-11, 02-12, 02-13, 02-16]

actuals:
  tokens: 19800
  tasks: 3
  commits: 3

tech-stack:
  added: []
  patterns:
    - "unity translation unit: sys.c plus .inc parts, every c/core/*.c self-contained"
    - "every bus read in tests/core goes through rd(), which asserts the D-07 pack invariant against pre-read latches"
    - "tests link the shipped libxkq.a through the in-tree xkq target; XKQ_BUILD_TESTS (default OFF) gates tests/core"
    - "per-plan lane wall-time ceilings enforced by scripts/lane-budget.sh, failing closed on unparsed values"

key-files:
  created:
    - c/core/sys.h
    - c/core/sys.c
    - c/core/bus.inc
    - tests/core/CMakeLists.txt
    - tests/core/core_tests.c
    - tests/bus/unmapped.expect
    - scripts/lib/coretests.sh
    - checks/core-tests.sh
    - checks/core-tests.expected
    - checks/lane-budget.tsv
    - scripts/lane-budget.sh
  modified:
    - CMakeLists.txt
    - checks/inventory.tsv
    - checks/inventory.ids
    - checks/core-purity-mutations.sh
    - docs/checks.md

key-decisions:
  - "NOMEM iff none of VDA, VPA, VPB is set and the cycle is not a write; applies in flat and SNES-map modes (02-RESEARCH Decision challenge 1); a WR|MLB-only write stores and costs 8 in flat mode"
  - "xkq_core_bus_hold ignores a hold not later than the current clock or the current hold, so hold_until and hold_owner change only when the hold grows"
  - "Trace record of a write stores driven 0xFF and src CPU; a NOMEM or idle record stores value 0 with has_value 0"
  - "xkq_core_debug_set_latch owner ids 0..3 are cpu, ppu1, ppu2, cpuint (latch owners, not the src ids of the pack)"
  - "No exported name outside xkq_core_*; the status codes XKQ_STEP_DONE/CONTINUE/HALTED/FAULT are defined now (0..3) for the CPU step of a later plan"

requirements-completed: [COR-06]

duration: 70min
completed: 2026-11-10
status: complete
plan_head_before: 443860c83b36d24e6bc827501f62785e028dbba5
plan_head_after: 0daf034b59137a46e6779037beec266e89cbf316
commits: 3
---

# Phase 2 Plan 01: Bus contract, core-tests row and lane budget Summary

**Unity core root `c/core/sys.c` with a value-plus-driven-mask bus read, four separate latch owners and a 12-row const region cost table, pinned by 22 sanitized white-box cases through a checking read helper, plus a per-plan lane budget gate.**

## Accomplishments

- Bus contract (COR-06, ROADMAP SC3): `xkq_core_bus_read` returns one packed `uint32_t` (byte 7:0, driven mask 15:8, latch source 18:16, NOMEM bit 19). Latches `latch_cpu`, `latch_ppu1`, `latch_ppu2`, `latch_cpuint` are separate; a CPU write sets only `latch_cpu`; an unmapped read returns driven 0 with the CPU latch as source. Verified by `bus.latch-owners`, `bus.merge`, `bus.unmapped-read` and the 14 hand-derived rows of `tests/bus/unmapped.expect`.
- Cost seam (CPU-01) and hold primitive (CPU-03 primitive only): time advances only in the boundary (`start = max(clock, hold_until)`, stall, clock, accesses); `bus.speed-oracle` compares `xkq_core_bus_cost` with an independent if/else predicate over 262,144 address points x MEMSEL x kinds of cycle; hold cases cover basic, monotone and "no latch effect".
- Trace ring (D-12), flat test mode with refusal below 16 MiB and after the first access, MEMSEL `$420D` write, WRAM mirror and banks `$7E-$7F`.
- `core-tests` required row (after `build-relocate`): sanitized build via `scripts/lib/coretests.sh` (tree-hash stamp), exact-name inventory diff, structural rules `coretest.core-recompiled` and `coretest.unchecked-read`, control plants both rules then requires `coretest.inventory`. A mutation of one cost column was shown to fail `bus.unmapped-table` (checked by hand, reverted).
- `core-purity-mutations` gains `fn-table` (ELF section layer only) and `cross-file-call` (Mach-O and ELF undefined import).
- `checks/lane-budget.tsv` (16 plans, ending `02-11 150 240`) and `scripts/lane-budget.sh`; all self-test criteria shown: `--ceiling-s 1` exits 1 with `verdict=over`, unparsed `real` or load exits 2 with `BUDGET-ERROR:` and no `verdict=`, unknown plan exits 2.

## Lane gate

`scripts/lane-budget.sh --plan 02-01`: `CHECK RESULT: PASS (27/27 required, 27 controls, lane=required) run=20261110T061704Z-68567`; `BUDGET plan=02-01 real=162.88 load1=14.53 ncpu=18 mode=loaded ceiling=170 verdict=ok`. The margin to the loaded ceiling is small (7 s) on a machine at load 14-19; the idle ceiling (100 s) was not exercised because the machine was never idle. Slowest rows: checker-selftest 52 s, identity-determinism 22 s, core-purity-mutations 20 s. `core-tests` itself takes about 4 s. Purity rows are far below half their `timeout_s` (core-purity-mutations 20 of 120, wasm-core-object 2 of 60), so no timeout was raised.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Task split of the implementation**
- **Found during:** Task 1
- **Issue:** the plan's Task 1 asks only for the read path and Task 2 for write, idle, peek, hold, flat mode, trace. The complete bus was written once in Task 1 (it is one coherent file), so the Task 2 commit adds only the remaining 21 cases, `tests/bus/unmapped.expect` and the inventory lines; no core code changed in Task 2.
- **Commit:** 4cb26b8 (Task 1), 0563620 (Task 2)

**2. [Rule 1 - Bug] Control logic of core-tests**
- **Found during:** Task 1 verification
- **Issue:** the first control version negated the structural rule's exit status (the rule returns 1 on detection), reporting both plants undetected.
- **Fix:** test the status explicitly (`rule; [ $? -eq 0 ]` means undetected). Control now exits 1 with `coretest.inventory` only.
- **Files modified:** checks/core-tests.sh

### Notes recorded for plan 02-15 Task 2 (exact wording for ADR 0002 Deviations)

- **DEV-B1** (D-04 clarification): "NOMEM for no-pin cycles" applies only to cycles that are not writes: NOMEM (bit 19, cost 6, no device access, latch unchanged) iff none of VDA, VPA, VPB is set and WR is not set. A write with only WR|MLB (the emulation-mode read-modify-write dummy write, datasheet note 17) performs the store and costs 8 in flat mode. The rule is implemented in both flat and SNES-map modes. Source: 02-RESEARCH.md Decision challenge 1.
- **DEV-B2** (additions to the D-03/D-06 name list): `xkq_core_debug_trace_mark` (required by D-12's sticky overflow, the harness drains after every step), `xkq_core_bus_cost` (pure cost function used by the oracle and the boundary) and `xkq_core_bus_merge` (pure merge, exported per the plan).
- **DEV-B3** (area C unmapped table correction): area C D6 lists the read of `$80:8000` after the `$420D` write as `$5A`; under D-08 a write sets the CPU latch to the written byte, so that read returns `$01` with driven `$00` and cost 6. Recorded in the header of `tests/bus/unmapped.expect`.
- Smaller choices (also worth an ADR line): a hold not later than the clock is a no-op that leaves `hold_until` and `hold_owner` unchanged; the trace record of a write stores driven `0xFF`, src CPU; `XKQ_BUS_BYTE` of a NOMEM read is the CPU latch with driven 0 and src CPU; reserved sources 6 and 7 read as 0 in the core and are reported as a violation by the test helper.

## Authentication gates

None.

## Known Stubs

None. Rows 3, 5 and 6 of the region table carry a `phase3` marker (cost asserted, driven mask a placeholder open bus) by design (D-09); they are listed under what the Phase 3 devices must replace.

## Threat Flags

None. The debug API is declared only in `c/core/sys.h` and referenced by no facade code (`facade-imports` passes).

## Next-plan notes

- `core-tests` cases are inventoried in `checks/core-tests.expected`; add each new case there in the same commit. `debug.hooks-off` must be extended for every hook a later plan adds (D-03).
- `bus.inc` computes the trace E/M/X bits as 0 (`bus_pins8`); the CPU plan appends the per-instruction E/M/X snapshot there.
- `scripts/lib/coretests.sh` currently builds only `xkq-core-tests`; the vector runner target must be added to `coretests_build` and `tests/core/CMakeLists.txt` by the plan that creates it.
- Run `checks/core-purity.sh`, `checks/core-purity-mutations.sh`, `checks/wasm-core-object.sh` and `checks/facade-imports.sh` after each C change; the unity file passed all of them unchanged.
- The loaded ceiling for 02-01 was met with 7 s to spare; if later plans' ceilings grow slowly, watch `checker-selftest` (52 s under load) and `identity-determinism` (22 s) which are not Phase 2 rows.

## Self-Check: PASSED

Verified: `c/core/sys.h`, `c/core/sys.c`, `c/core/bus.inc`, `tests/core/core_tests.c`, `tests/bus/unmapped.expect`, `checks/core-tests.sh`, `scripts/lib/coretests.sh`, `checks/lane-budget.tsv` and `scripts/lane-budget.sh` exist; commits 4cb26b8, 0563620 and 0daf034 are ancestors of HEAD; `git ls-files c/core` lists exactly `bus.inc l0_core.c l0_core.h sys.c sys.h`; `core-tests` row is directly after `build-relocate`; the lane gate passed.
