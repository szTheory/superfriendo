---
phase: 02-65c816-cpu-and-bus-contract
plan: 03
subsystem: cpu-tables
tags: [c17, opcode-table, cycle-recipes, generator, datasheet, polarity, d-18, cpu-01]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-01 core-tests row, lane budget; plan 02-02 state registers; plan 02-14 purity layers and run record
provides:
  - "docs/cpu/opcodes.tsv: 256 opcodes, 92 mnemonics from the WDC W65C816S datasheet (March 13, 2024), with group, bytes, cycles, width, class, flags, page, note"
  - "docs/cpu/recipes.tsv: 324 Table 5-7 cycle rows in 49 groups with VPB/MLB/RWB converted to active-letter pins and conditions"
  - "scripts/gen-cpu-tables.sh and the generated c/core/cpu_tables.inc (decimal, static const, two-dimensional char name tables)"
  - "xkq_core_cpu_opinfo, xkq_core_cpu_mnemonic_name, xkq_core_cpu_mode_name"
  - "required rows cpu-optable (optable.inconsistent) and cpu-tables-repro (cpu-tables.nonrepro); core-tests case cpu.opinfo-matches-tsv"
  - "docs/cpu/design.md (11 sections)"
affects: [02-04, 02-06, 02-12, 02-13, 02-07, 02-08, 02-11]

actuals:
  tokens: 16000
  tasks: 3
  commits: 4

tech-stack:
  added: []
  patterns:
    - "recipe rows typed exactly as printed (electrical levels) and converted by a scratch script, so the polarity conversion is mechanical and not committed"
    - "rows sharing a seq are alternatives (present when at least one row's cond holds): e0/e1 for the modify cycle, px and x16 for the read-form indexing cycle"
    - "base-count rule held literally by splitting printed groups whose opcodes differ in base count (6aw, 7w, 13w, 22b8, 22b16, 22c8, 22c16, 18s)"

key-files:
  created:
    - docs/cpu/opcodes.tsv
    - docs/cpu/recipes.tsv
    - docs/cpu/design.md
    - scripts/gen-cpu-tables.sh
    - c/core/cpu_tables.inc
    - checks/cpu-tables-repro.sh
    - checks/cpu-optable.sh
  modified:
    - c/core/sys.c
    - c/core/sys.h
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/core-mutants.sh
    - checks/inventory.tsv
    - checks/inventory.ids
    - docs/checks.md

key-decisions:
  - "page in opcodes.tsv is the printed page of the opcode's Table 5-7 group (36-42), since the matrix page is 31 for every row"
  - "mode tokens use Table 5-6 symbols (I not i, 24 symbols); JML [a] stays (a) as printed and group 3a distinguishes it from JMP (a) group 3b"
  - "a read-form indexing internal cycle is two alternative rows (cond px and cond x16); the write forms live in separate groups with cond -"
  - "an RWB printed 1/0 is recorded as r with note rwb=1/0 in groups that mix reads and writes; the executor writes when the opcode class is W"
  - "opcode 87 (STA [d]) cycles overridden from the printed 2,2 to 6 using the datasheet's own Table 5-7 group 15, recorded as a typo note, vector confirmation pending"

requirements-completed: []

duration: 100min
completed: 2026-11-10
status: complete
plan_head_before: e2a5e9ed71577311808d8a7a9570f60ef694dba1
plan_head_after: f44317e5e683e33dd2c64750e2a766d0bf12576a
commits: 4
---

# Phase 2 Plan 03: CPU opcode table, cycle recipes and generated core tables Summary

**The 65C816 opcode matrix and Table 5-7 cycle recipes are transcribed once from the WDC datasheet (hash verified), machine-checked for internal consistency, and fed through a reproducible generator into the core object, where core-tests compares all 256 rows with the document.**

## Accomplishments

- Task 1 (tracer): the datasheet was downloaded into a scratch directory (sha256 `b9177e1b...447e`, equal to the expected value; PDF dated March 13, 2024; not committed). `docs/cpu/opcodes.tsv` was built from Tables 5-1, 5-4, 5-5, 5-6 by a scratch parser over the extracted text, with the two garbled matrix rows (C and F) set by hand and the printed typos recorded; the matrix was cross-read against the page image and against the Table 5-5 opcode lists. `scripts/gen-cpu-tables.sh` (bash 3.2 plus BSD awk, writes only its argument) emits `c/core/cpu_tables.inc` with 92 `XKQ_MN_` ids, 24 `XKQ_MODE_` ids, class and width constants, six `uint8_t[256]` tables and two 2-D `char` name tables, all decimal (0 hex literals). `sys.c` includes it and exports the three accessors; case `cpu.opinfo-matches-tsv` (core-tests, 32 cases) compares mnemonic and mode names, bytes, cycles, class and width of all 256 rows. `cpu-tables-repro` compares two generations and the committed file.
- Task 2: `docs/cpu/recipes.tsv` (324 rows) was typed exactly as printed and converted mechanically (VDA 1 d, VPA 1 p, VPB 0 v, RWB 1 r / 0 w, MLB 0 l). Polarity-sensitive pages (36, 41, 42: RMW, interrupt, BRK/COP, RTI, RTL) were checked against page images. The RMW modify cycle carries both alternatives (`---rl` cond e0, `---wl` cond e1); the interrupt group has an opcode-fetch-shaped cycle 1 and `d-vr-` vector cycles. `cpu-optable` runs ten rules and its control plants four inconsistencies, each required to be caught by its own rule.
- Task 3: `docs/cpu/design.md` (Source, Mode symbols, Mnemonics, Conditions, Pin conventions, Dispatch, Access classes and IO-cycle rules, Wrap rules, Emulation-mode read-modify-write, Interrupt entry shape, Oracles and their limits), `docs/checks.md` rows and bullets, and the lane gate.

## Lane gate

`/bin/bash scripts/lane-budget.sh --plan 02-03` (exit 0): `CHECK RESULT: PASS (31/31 required, 31 controls, lane=required) run=20261110T071616Z-9268`; `BUDGET plan=02-03 real=104.25 load1=11.49 ncpu=18 mode=loaded ceiling=205 verdict=ok`. Slowest rows: checker-selftest 23 s, identity-determinism 17 s, core-purity-mutations 10 s, check-rights 9 s, consumer-ctest 5 s. After the C change `core-purity`, `core-purity-mutations`, `wasm-core-object`, `facade-imports`, `check-names` and `check-rights` passed standalone. The first gate run (load 18) failed 30/31 on `core-mutants` (see deviation 1); that run's wall time was 107.32 s.

## Deviations from Plan

**1. [Rule 3 - Blocking] core-mutants mutant roots lacked docs/cpu/opcodes.tsv**
- **Found during:** Task 3 gate run
- **Issue:** each mutant root is a temp copy of c/core, tests/core, tests/bus and two fixtures; the new case reads `<root>/docs/cpu/opcodes.tsv`, failed in all six mutants and broke every declared failing set (`mutants.mismatch`).
- **Fix:** `checks/core-mutants.sh` also creates `docs/cpu` in each root and copies `opcodes.tsv`; docs/checks.md notes it. The script was not in the plan's file list.
- **Files modified:** checks/core-mutants.sh, docs/checks.md
- **Commit:** 49ce449

**2. [Rule 1 - Data layout] printed Table 5-7 groups split so the plan's base-count rule holds literally**
- **Found during:** Task 2
- **Issue:** several printed groups mix opcodes with different base counts (STA a,x has the indexing cycle that LDA a,x has only on a page cross; PLD and PHD are always 16 bit while PLB and PHB are 8 bit; REP and SEP are fixed three cycles). A single group cannot satisfy "cycles equals the distinct seq count with cond - or e0" for all of them.
- **Fix:** extra group ids `6aw`, `7w`, `13w`, `22b8`, `22b16`, `22c8`, `22c16`, `18s` (documented in design.md Source); rows sharing a seq are alternatives, so the read-form indexing cycle is two rows (px, x16). The rule in cpu-optable is the plan's, unchanged.
- **Files modified:** docs/cpu/opcodes.tsv, docs/cpu/recipes.tsv, checks/cpu-optable.sh (group id pattern), docs/cpu/design.md
- **Commit:** 6406939, bdf3a69

**3. [Rule 1 - Datasheet typo] opcode 87 (STA [d]) prints cycles 2,2**
- **Found during:** Task 2 (the cycles rule flagged it before the override)
- **Fix:** cycles set to 6 from the datasheet's own Table 5-7 group 15 (and the sibling opcodes), note `typo: printed 2,2; Table 5-7 group 15 gives 6`. The rule "overridden only by a vector with a recorded note" is not yet satisfied for this row: the vector confirmation belongs to the vector plans (87.e and 87.n).
- **Files modified:** docs/cpu/opcodes.tsv
- **Commit:** 6406939

**Total deviations:** 3 (1 blocking, 2 data handling). **Impact:** none on scope; no control removed.

## Authentication gates

None.

## Known Stubs

None. Documented gaps, not stubs: WDM (opcode 42) has no Table 5-7 row and is assigned group `19a` with a note; STP and WAI wake-up rows and the repeated MVN/MVP iterations are not copied (design.md Source). `x16` and `px` are both used only on read-form indexing rows; `x16` has no other user.

## Threat Flags

None. T-02-09 (hash recorded and equal, PDF kept in a scratch directory and not committed), T-02-10 (cpu-tables-repro with a flipped-byte control), T-02-11 (decimal output, 0 hex literals, hex-heavy assertion, facts-only sentence in design.md) and T-02-12 (cpu-optable control with four planted inconsistencies) are mitigated as planned.

## Next-plan notes

- Recipe consumers (plan 02-13 recipe-shape cases, the executor plans): read `docs/cpu/design.md` Conditions and Pin conventions first. Rows with the same seq are alternatives (present when at least one row's cond holds); `m16` follows the opcode's `width` column; `rwb=1/0` rows write when the opcode class is `W`; the seq numbers have gaps for optional cycles (PHA is 1, 2, 4).
- Group `22a` has no opcode; its PBR push is cond `e0` and the note records that the datasheet prints note 7 beside cycle 2. The interrupt entry shape is hand-derived (no vector has a hardware interrupt).
- Vector plans must confirm or override, with a recorded note: opcode 87 cycles (6), TXS flags (none), WDM recipe (19a assumed), the one-byte push address (0,S), and the REP/SEP third cycle (derived from notes 1 and 8, not printed as a row).
- Anything that adds a test case reading a repository file must also make `checks/core-mutants.sh` copy that file into the mutant roots.
- The generated include must be regenerated (`scripts/gen-cpu-tables.sh c/core/cpu_tables.inc`) whenever opcodes.tsv changes; `cpu-tables-repro` fails with `cpu-tables.stale` otherwise. New TSV columns used by the generator: only columns 1 to 8.
- Lane at 104.25 s loaded against the 205 s ceiling of 02-03; the next ceiling is that of 02-04 in `checks/lane-budget.tsv`.

## Self-Check: PASSED

Verified: `docs/cpu/opcodes.tsv`, `docs/cpu/recipes.tsv`, `docs/cpu/design.md`, `scripts/gen-cpu-tables.sh`, `c/core/cpu_tables.inc`, `checks/cpu-tables-repro.sh`, `checks/cpu-optable.sh` exist; commits 6406939, bdf3a69, 49ce449 and f44317e are ancestors of HEAD; 256 opcode rows, 256 distinct opcodes, 92 distinct mnemonics; `core-tests` prints `CASE cpu.opinfo-matches-tsv ok`; `cpu-tables-repro --control` exits 1 with `cpu-tables.nonrepro`; `cpu-optable --control` prints four `CONTROL ... detected` lines then `optable.inconsistent`; `git ls-files -- '*.pdf'` prints nothing; `grep -c '^## ' docs/cpu/design.md` is 11; `grep -c '^| 02-03 |' docs/checks.md` is 1; the lane gate exited 0 with `verdict=ok`.
