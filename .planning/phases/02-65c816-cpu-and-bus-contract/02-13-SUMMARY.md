---
phase: 02-65c816-cpu-and-bus-contract
plan: 13
subsystem: cpu-core-controls
tags: [cpu-01, cpu-02, controls, mutants, recipe-shape, d-19, d-25, sc1]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-06 vendored G3 sample and ratchet; plan 02-12 reset and mode/flag instructions; plan 02-15 mutant runner
provides:
  - "required row cpu-vectors-controls: twin plus 11 data-level variants on the live mini and sample files plus 9 parser cases; control cpuctl.no-failure"
  - "core-tests case cpu.recipe-shape (D-19 (2)): trace record count and d/p/v/write/l bits against docs/cpu/recipes.tsv for every implemented opcode in 16 states"
  - "core-mutants suites mini and sample (ops:XX[,YY]); none row declares all three suites"
  - "three CPU mutants written and verified, held as comments in checks/mutants.tsv (row cap, see Blockers)"
affects: [02-07, 02-05, 02-08, 02-09, 02-10, 02-16, 02-11]

plan_head_before: 0b6154669f11b83725dc2b633a63d587873567b9
plan_head_after: cd3d8411d99c5841394e4545bd9bb93bf5a489c6

actuals:
  tokens: 16000   # chars/4 over the realized diff (64,361 chars outside .planning)
  tasks: 1.5      # task 1 complete; task 2 complete except the three CPU mutant rows (held, cap)
  commits: 2

tech-stack:
  added: []
  patterns:
    - "controls are built at run time from the live vector files with awk and must fail on exactly one named test and field"
    - "the twin's expected counts are derived from the pins and the ratchet file, so they move with the ratchet"
    - "mutant vector-suite expectations are derived from the live vector file and the declared opcodes, never from a run"

key-files:
  created:
    - checks/cpu-vectors-controls.sh
    - fixtures/cpu/controls.txt
    - fixtures/cpu/parser-cases.txt
  modified:
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/core-mutants.sh
    - checks/mutants.tsv
    - checks/inventory.tsv
    - checks/inventory.ids
    - fixtures/LEDGER.tsv
    - docs/checks.md

key-decisions:
  - "The three CPU mutant rows are NOT enabled: the table already holds 10 data rows (9 mutants plus none) and the cap is 12, so three more would make 13. They are kept as commented rows with their hand derivations, verified by a run, for the owner or planner to enable after deciding which row to retire (or whether none counts)."
  - "shrink deletes the first mini line (not the last): the last line is an unlisted opcode, so deleting it changes the ratchet count, reported as cpu.ratchet before cpu.vector-count."
  - "opcode-swap picks its token from checks/cpu-implemented.txt: op=00 unlisted gives cpu.ratchet with no FAIL line, listed gives cpu.vector-mismatch with one FAIL line."

requirements-completed: []

duration: about 75 min
completed: 2026-11-10
status: complete
---

# Phase 2 Plan 13: Vector controls, recipe-shape oracle and CPU mutant suites Summary

The vector comparator now has inventoried, live-data controls and an independent recipe oracle, and `core-mutants` can run the mini and sample vector suites; the three CPU mutant rows are written and verified but not enabled because adding them would exceed the 12-row cap.

## Accomplishments

- **Task 1 (tracer): `cpu-vectors-controls`.** `checks/cpu-vectors-controls.sh` runs, in order: the twin (each set's unmodified live file with the counts derived from `checks/cpu-vectors.pins` and `checks/cpu-implemented.txt`: mini `ran=24 pass=10 fail=0 ratchet=14`, sample `ran=3060 pass=144 fail=0 ratchet=2916`), 11 variants of `fixtures/cpu/controls.txt` built at run time from the live files (mini: `reg`, `ram`, `cyc-addr`, `cyc-value`, `cyc-dir`, `drop`, `opswap`, `trunc`, `shrink`; sample: `s-reg`, `s-cyc-value`), each required to exit 1 with its token and exactly one `FAIL name=` line naming the expected test and field, and 9 parser cases of `fixtures/cpu/parser-cases.txt`, each required to give `cpu.vector-format`. `--control` declares the unmodified mini file an expected failure and prints `FAIL-REASON: cpuctl.no-failure`, exit 1. Run takes about 4 s. I also confirmed by hand that a wrong declared field and a wrong declared test each produce `cpuctl.variant`. Ledger rows `cpu-controls` and `cpu-parser-cases`; the row sits directly after `cpu-mini-vectors`; id appended to `checks/inventory.ids`.
- **Task 2: recipe-shape and mutant suites.** `cpu.recipe-shape` reads `docs/cpu/recipes.tsv`, `docs/cpu/opcodes.tsv` and `checks/cpu-implemented.txt` through `--root`, evaluates `-`, `m16`, `x16`, `dl`, `e0`, `e1` itself (anything else fails with a message, so later plans extend `rs_cond` when `px` and `taken` arrive), and compares the trace record count and the d/p/v/write/l bits of each record for all 12 implemented opcodes in 16 LCG states. It does not call the core's tables. `checks/core-mutants.sh` builds `xkq-cpu-vectors` from the temp copy (unsanitized -O0) when a row names `mini` or `sample`, runs it with `--report-failing` on the live vector file with the live ratchet, pins and waivers, and requires the failing set to equal every test of that file whose opcode is declared. The vector runner is built only for rows that name a vector suite, so rows without them cost nothing extra. The `none` row now declares `core=-;mini=-;sample=-`; `--control` still reports `MUTANT none survived`.
- **Verified but held: the three CPU mutants.** With the rows temporarily enabled, `core-mutants` printed `MUTANT cpu-sec-flag-invert detected failing=cpu.hand-flag-ops mini=1 sample=12`, `MUTANT cpu-nop-extra-io detected failing=bus.trace-record,cpu.pins-snapshot,cpu.recipe-shape mini=2 sample=12` and `MUTANT cpu-rep-operand-addr detected failing=cpu.hand-pins-pre-instruction,cpu.hand-rep-emulation-mx-stay,cpu.hand-sep-x-clears-high mini=1 sample=12`, each equal to the set I derived by hand from the case text and the vector files before the run, with the 9 existing rows unchanged. The rows are committed as comments (`# cpu-...`) in `checks/mutants.tsv` below the header, with the derivations above it. Re-derivation of the existing 9 rows against `cpu.recipe-shape` (none change) is recorded in the same comment block.
- **Lane.** `scripts/lane-budget.sh --plan 02-13`: `CHECK RESULT: PASS (34/34 required, 34 controls, lane=required) run=20261110T082348Z-94395`, real 110.66 s at 1-minute load 9.52 on 18 cores (loaded mode, ceiling 235 s), `verdict=ok`. Slowest: checker-selftest 25 s, identity-determinism 18 s, check-rights 9 s, core-purity-mutations 8 s, rights-detectors 6 s. This is the lane without the three CPU rows; enabling them adds three mutant builds to `core-mutants` (measured standalone: all 12 mutants in about 2 s wall).

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] `shrink` token derivation in the plan was wrong for the last mini line**
- **Found during:** Task 1 (hand derivation)
- **Issue:** the plan defines `shrink` as deleting the last line with token `cpu.vector-count`, but the last mini line (`e9 n 9024`) is an unlisted opcode: deleting it makes the ratchet count 13 against the pinned 14, and the runner reports `cpu.ratchet` before `cpu.vector-count` (compare order fixed in plan 02-04).
- **Fix:** `shrink` deletes the first line (`ea e 9001`, a listed opcode): ran 23 = lines 23, ratchet still 14, pinned test count 24 differs, so `cpu.vector-count`. Recorded in the header of `controls.txt` and in `docs/checks.md`. The runner was not changed.
- **Files modified:** fixtures/cpu/controls.txt, checks/cpu-vectors-controls.sh, docs/checks.md
- **Commit:** 52d9efa, cd3d841

**2. [Rule 1 - Bug] `opcode-swap` cannot produce a FAIL line while op=00 is unimplemented**
- **Found during:** Task 1 (hand derivation)
- **Issue:** swapping the opcode byte to 0 (BRK) makes the test ratchet-expected: it faults closed, which the runner counts as a ratchet pass, so there is no `FAIL` line and the token is `cpu.ratchet`; the plan expected `cpu.vector-mismatch` with one FAIL line.
- **Fix:** the script chooses the expectation from `checks/cpu-implemented.txt`: `op=00` unlisted gives `cpu.ratchet` with no FAIL line; listed gives `cpu.vector-mismatch` with exactly one FAIL line for the test (field `*`). The variant therefore stays valid when BRK is implemented later.
- **Files modified:** fixtures/cpu/controls.txt, checks/cpu-vectors-controls.sh, docs/checks.md
- **Commit:** 52d9efa, cd3d841

**3. [Rule 4 trigger, not resolved] The mutant row cap**
- **Found during:** Task 2 (before adding rows)
- **Issue:** `checks/mutants.tsv` has 10 data rows (9 mutants plus `none`); the plan adds 3, giving 13, and its own acceptance criterion is at most 12. The orchestrator note forbids exceeding the cap and says to stop and report.
- **Action:** did not enable the three rows. Everything independent of the cap was completed (runner suites, recipe-shape, docs, lane), and the rows are held as comments, verified.
- **Consequence:** acceptance criteria `grep -c '^cpu-' checks/mutants.tsv` is 3 and the three `MUTANT cpu-... detected` lines are NOT met until a decision is made.

**Total deviations:** 2 auto-fixed (both Rule 1), 1 blocker reported and resolved by the orchestrator: the mutant cap counts mutants, not the `none` control (DEV2-M1), so the three CPU mutant rows were enabled after the executor returned (12 mutants plus `none`, each detected with exactly its declared set). Task 2 is complete.

## Blockers

- The cap: to enable the three rows, remove the leading `# ` of the three commented rows at the end of `checks/mutants.tsv` and either retire one existing row (candidates the planner can weigh: `bus-hold-changes-latch`, `poweron-skip-wram-byte`, `cpu-silent-unimplemented`) with a `#` note, or record that `none` (a control, not a mutant) does not count toward the cap of D-25 (the D-25 text says "initial mutants (about 12 cap)"; with that reading there would be 12 mutants plus `none`). I did not choose either.

## Notes for the next plans

- Plan 02-07 (CPU group 1) runs `cpu-vectors-controls` and extends `cpu.recipe-shape`: when it lists a new opcode in `checks/cpu-implemented.txt`, `cpu.recipe-shape` checks it automatically; for groups with conditions beyond `- m16 x16 dl e0 e1` (px, taken, taken-px-e1) it fails with "does not evaluate condition ... yet" until `rs_cond` in `tests/core/core_tests.c` is extended. For mixed read/write groups the recipe records direction `r` and the write happens at the data cycle (design.md `Pin conventions`): extend the case to flip bit 3 for class `W` opcodes there. The case uses `new_flat()` once and `xkq_core_debug_set_regs` per state (clears `pend`, so no reset runs).
- `cpu-vectors-controls` needs no edit when opcodes are implemented: the twin's pass and ratchet counts come from the pins and the ratchet file, and `opcode-swap` switches on `op=00`. If a later plan changes the first mini line or the sample's `ea e 1`, `42 e 1`, `ea e 9001`, `ea n 9002`, `42 n 9004`, `42 e 9003` tests, re-derive the variants that target them.
- Vector-suite mutant sets are computed from the live vector file; a mutant row that names an opcode not in `checks/cpu-implemented.txt` is `mutants.not-applied`.
- Ledger: 14 rows now (`cpu-controls` 5927 bytes, `cpu-parser-cases` 3977 bytes); inventory row count and `checks/inventory.ids` updated; the lane has 34 required rows.

## Known Stubs

None.

## Threat Flags

None. T-02-21 mitigated by `cpu-vectors-controls` (per-field variants from the live files with exact test-and-field equality, twin pass with derived counts, `cpuctl.unchanged`, `cpuctl.no-failure`). T-02-22 is mitigated by the mutant suite extension, but the three CPU mutants that exercise it are not enabled yet (see Blockers).

## Self-Check: PASSED

- Created files exist: checks/cpu-vectors-controls.sh, fixtures/cpu/controls.txt, fixtures/cpu/parser-cases.txt.
- Commits 52d9efa and cd3d841 are ancestors of HEAD; measured commit count since the plan head is 2.
- Self-check scope: originally reported partial on the cap blocker; resolved by orchestrator ruling DEV2-M1, rows enabled and `core-mutants` verified (12 mutants detected, `none` survives as designed).
