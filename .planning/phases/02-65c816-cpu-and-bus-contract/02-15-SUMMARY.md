---
phase: 02-65c816-cpu-and-bus-contract
plan: 15
subsystem: core-bus-tests
tags: [mutants, core-mutants, adr, bus-contract, lane-budget, d-25, d-32]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-01 bus contract (c/core/bus.inc), xkq-core-tests, core-tests row, lane budget gate
provides:
  - required row core-mutants (checks/core-mutants.sh) with a comment-only none control
  - checks/mutants.tsv with five bus mutants and hand-derived failing sets
  - docs/adr/0002-bus-contract.md (seven ADR 0001 headings, DEV-B1..DEV-B3)
affects: [02-02, 02-14, 02-03, 02-04, 02-05, 02-06, 02-07, 02-08, 02-09, 02-10, 02-11, 02-12, 02-13, 02-16]

actuals:
  tokens: 8900
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - "source-substitution mutants: exact-once awk index/substr on a temp copy, rebuilt unsanitized -O0, failing case set compared with a hand-derived declared set"
    - "bounded concurrent mutant builds (min(4, hw.ncpu)), results printed in table order"
    - "mutant build compiles every tests/core/*.c except cpu_vectors.c and vecjson.c, so new cases need no script edit"

key-files:
  created:
    - checks/core-mutants.sh
    - checks/mutants.tsv
    - docs/adr/0002-bus-contract.md
  modified:
    - checks/inventory.tsv
    - checks/inventory.ids
    - tests/core/core_tests.c
    - docs/checks.md

key-decisions:
  - "ADR 0002 records the bus contract as an autonomous default (not an owner decision), with DEV-B1..DEV-B3 each ack=autonomous-default and the exact wording from the 02-01 summary"
  - "core-mutants build failures of a mutated copy are reported as mutants.not-applied (a mutant that does not compile is not applied); no fourth token"
  - "the control and the normal run use the same pipeline; the normal run skips the none row, the control runs only it"

requirements-completed: [COR-06]

duration: 25min
completed: 2026-11-10
status: complete
plan_head_before: bfd97d155f17a439448f30567370b04f0b5e58e2
plan_head_after: 114cf25e636b05adfdbdbd89f678dd161a3c3007
commits: 2
---

# Phase 2 Plan 15: core-mutants and ADR 0002 Summary

**Required row `core-mutants` proves the bus contract tests bite: five source-substitution bus mutants are each caught by exactly their hand-derived case sets, a comment-only control survives, and ADR 0002 records the contract with its three deviations.**

## Accomplishments

- `checks/core-mutants.sh` (tracer, Task 1): for each `checks/mutants.tsv` row except `none`, copies the core, tests, sha256 helper and fixture vectors into a per-mutant `mktemp -d` root, requires the old text to occur exactly once (`mutants.not-applied`), refuses an unchanged copy, rebuilds the core object with the purity flags at -O0 and the hosted `xkq-core-tests` from every `tests/core/*.c` except the vector-runner files, runs every case on its own and compares the sorted failing set with the declared `core=` set (`detected` / `survived` / `mismatch`). Mutants run concurrently with at most min(4, ncpu) jobs and are printed in table order. `--control` runs only `none` and exits 1 with `mutants.survived`.
- The five bus mutants and their hand-derived sets (derived from the case definitions before the first run; all five matched on the first run):
  - `bus-double-charge` (read boundary adds the cost twice): `bus.flat-costs, bus.flat-nomem-read, bus.hold-basic, bus.hold-monotone, bus.idle-nomem, bus.trace-overflow-sticky, bus.trace-record, bus.unmapped-read, bus.unmapped-table`.
  - `bus-ignore-hold`: `bus.hold-basic, bus.hold-no-latch-effect`.
  - `bus-alias-ppu1-cpu`: `bus.merge`.
  - `bus-driven-ff-unmapped`: `bus.latch-owners, bus.memsel, bus.peek-no-effect, bus.unmapped-read, bus.unmapped-table` (the pack invariant still holds with nothing undriven, so `rd()` alone does not see it).
  - `bus-hold-changes-latch`: `bus.hold-no-latch-effect`.
- ADR 0002 (Task 2): seven `##` headings in the ADR 0001 order, the pack and invariant (`rd()` asserts it on every read), four latch owners and rules (idle unchanged recorded as an assumption, no decay), the 12-row region table with citations (Anomie memory map via wiki.superfamicom.org, fullsnes v1.6, snes.nesdev.org Timing, Open bus and MMIO pages), the `$4000-$41FF` 12-clock choice and the MEMSEL bit 0 versus "bit 1" disagreement, the NOMEM rule ("... and the cycle is not a write") with the emulation-mode RMW dummy-write example, flat mode, boundary, hold seam, trace ring, unity-TU rule and the mutants. DEV-B1..DEV-B3 carry the 02-01 wording with `ack=autonomous-default`.
- `docs/checks.md`: `core-mutants` row, grammar and options, the ADR note and the 02-15 lane duration row.

## Lane gate

`scripts/lane-budget.sh --plan 02-15` (exit 0): `CHECK RESULT: PASS (28/28 required, 28 controls, lane=required) run=20261110T062837Z-35187`; `BUDGET plan=02-15 real=117.04 load1=16.83 ncpu=18 mode=loaded ceiling=190 verdict=ok`. Slowest rows: identity-determinism 24 s, checker-selftest 22 s, core-purity-mutations 15 s, check-rights 9 s, consumer-ctest 5 s. `core-mutants` itself took 2 s in the lane (row plus control). The machine was loaded (1-minute load 16.8 of 18 cores), so the loaded ceiling applied; the idle ceiling (115 s) was not exercised.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 2 - Missing critical functionality] Two contract cases could not see their own mutants**
- **Found during:** Task 1, while deriving the declared failing sets by hand from the case definitions (before the first run).
- **Issue:** (a) `bus.merge` checked the PPU1 source only with a value where the PPU1 latch (`11`) and the CPU latch (`3C`) agree in the single undriven bit, so `bus-alias-ppu1-cpu` would have survived; no region of the Phase 2 table has source PPU1, so no read exercises it. (b) `bus.hold-no-latch-effect` ended with a fully driven WRAM read that overwrites the CPU latch, so `bus-hold-changes-latch` would have survived.
- **Fix:** `bus.merge` gains a merge of value 00, driven 00, source PPU1 that must return `11` (the CPU latch `3C` must not show). `run_sequence` of the hold case gains one unmapped read right after the second hold (so the latch the hold left behind is read through `rd()`), and the case now compares 5 trace records instead of 4. No case was added or renamed, so `checks/core-tests.expected` is unchanged; `core-tests` and its control pass (22 cases).
- **Files modified:** `tests/core/core_tests.c` (outside the plan's `files_modified`, which is why it is recorded here)
- **Commit:** 005a2c4

**2. [Rule 3 - Blocking] The mutant build also copies `tests/bus`**
- **Found during:** Task 1.
- **Issue:** `bus.unmapped-table` reads `tests/bus/unmapped.expect` from the `--root` directory; the plan's copy list (core, tests/core, sha256 helper, fixture vectors) does not include it.
- **Fix:** `tests/bus` is copied into each temp root too and the cases run with `--root <temp root>`, so a mutant never reads the repository tree.
- **Commit:** 005a2c4

**Total deviations:** 2 auto-fixed (1 Rule 2, 1 Rule 3). **Impact:** none on scope; both strengthen the proof the plan asks for.

## Authentication gates

None.

## Known Stubs

None.

## Threat Flags

None. All mutant copies and builds live in `mktemp -d` roots; nothing is written under the repository during a check run (T-02-39, T-02-40 mitigated as planned).

## Next-plan notes

- Later plans add mutants to `checks/mutants.tsv` with a `core=` set (and `mini=` / `sample=` suites once their runners exist: the script currently fails closed with `mutants.not-applied <id> unknown suite NAME`, so the plan that adds a suite must extend `run_mutant`). The `old` text must be a single line that occurs exactly once in the named file; `.inc` files under `c/core` are copied wholesale, so mutating a CPU part later needs no copy change.
- Any new `tests/core/*.c` source (except `cpu_vectors.c` and `vecjson.c`) is compiled into the mutant test binary automatically; new cases that read the bus must use `rd()`.
- A mutant whose effect an `rd()` pack invariant cannot see (a device that drives more bits than it should) needs a behavioural case; the invariant only proves the undriven bits.
- The `core-mutants` build is at -O0 hosted with the purity flags for the core object; if a later core part cannot be built with `-mgeneral-regs-only` under that script it will fail as `mutants.not-applied ... did not compile`.
- The lane is at 117 s loaded against the 190 s ceiling of 02-15; the next ceiling (02-02) is 200 s loaded.

## Self-Check: PASSED

Verified: `checks/core-mutants.sh`, `checks/mutants.tsv`, `docs/adr/0002-bus-contract.md` exist; commits 005a2c4 and 114cf25 are ancestors of HEAD; `core-mutants` is directly after `core-tests` in `checks/inventory.tsv` and listed once in `checks/inventory.ids`; `grep -c '^## ' docs/adr/0002-bus-contract.md` is 7; mutants.tsv has 6 data rows; the lane gate exited 0 with `verdict=ok`.
