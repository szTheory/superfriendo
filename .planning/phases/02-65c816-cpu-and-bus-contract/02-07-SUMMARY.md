---
phase: 02-65c816-cpu-and-bus-contract
plan: 07
subsystem: cpu-core-group1
tags: [cpu-01, addressing-modes, loads, stores, transfers, hand-cases, open-bus, d-19, d-25]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-13 vector controls, recipe-shape oracle and mutant suites; plan 02-12 mode rules; plan 02-06 sample vectors and ratchet
provides:
  - "c/core/cpu_modes.inc: one resolver per addressing-mode family returning ea | wrap << 24, with the IO-cycle rules (notes 2 and 4) and the emulation direct-page rules (7.2)"
  - "67 opcodes: LDA LDX LDY STA STX STY STZ in every mode, 12 register transfers, INX INY DEX DEY, INC A, DEC A; ratchet now 79 opcodes"
  - "13 hand-derived core-tests cases (12 cpu.hand-* and bus.cpu-open-bus-lda); cpu.recipe-shape extended with px and the write flip of rwb=1/0 groups"
  - "re-derived declared sets of three existing mutants; the mutant cpu-abs-operand-order is written and verified but NOT enabled (cap, see Blockers)"
affects: [02-05, 02-08, 02-09, 02-10, 02-16, 02-11]

plan_head_before: 72e98b0eabed37181b1e551a0379d6f89f2e0295
plan_head_after: 3b3afe59682e21e05bdf7c2a2c5873496f5601bc

actuals:
  tokens: 33000   # chars/4 over the realized diff outside .planning (about 132,000 chars)
  tasks: 2.9      # tasks 1 and 2 complete; task 3 complete except the cpu-abs-operand-order row (held, cap)
  commits: 4

tech-stack:
  added: []
  patterns:
    - "resolver contract: cpu_resolve(s, mode, cls) emits the operand fetch, pointer and indexing cycles and returns ea | wrap << 24; data access through cpu_data_read/cpu_data_write follow the wrap kind"
    - "unimplemented forms fault through cpu_fault_unimplemented so each mutant's old text stays unique"
    - "hand cases use G1C(s, k, addr, pins): the top byte of the trace word, with the arithmetic in the comment"

key-files:
  created:
    - c/core/cpu_modes.inc
  modified:
    - c/core/cpu_exec.inc
    - c/core/sys.c
    - checks/cpu-implemented.txt
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/mutants.tsv
    - docs/cpu/mini-vectors.md
    - docs/checks.md

key-decisions:
  - "cpu-abs-operand-order is not added to checks/mutants.tsv: it would be the 13th mutant and the cap ruling DEV2-M1 (12 mutants plus none) stands; the verified row is recorded below for the orchestrator"
  - "No datasheet value was overridden: the full 5,080,400-test set passes for all 79 listed opcodes (pass=1580000), so docs/cpu/opcodes.tsv and cpu_tables.inc are unchanged"
  - "px in the recipe-shape oracle is derived from the mode and the operand bytes the harness places, with bank 0 zeroed so every direct pointer reads as 0"

requirements-completed: []

duration: about 95 min
completed: 2026-11-10
status: complete
---

# Phase 2 Plan 07: Addressing resolvers and CPU group 1 Summary

Address resolvers for 16 data addressing modes and 67 load, store, transfer and register-increment opcodes that pass every mini, sample and full-set vector of their opcodes, plus 13 hand-derived edge and open-bus cases. One plan item is held: the `cpu-abs-operand-order` mutant (cap).

**Resolution (orchestrator):** the held mutant `cpu-abs-operand-order` was enabled after ruling DEV2-M2 (the mutant ceiling is the 14 mutants the Phase 2 plans list); `core-mutants` reports 13 mutants each detected by exactly its declared cases. Plan 02-07 is complete.

## Accomplishments

- **Resolvers** (`c/core/cpu_modes.inc`, 198 lines; CPU logic changed by the plan is about 330 lines, under the 600 line bound): absolute family (a, a,x, a,y, al, al,x), direct family (d, d,x, d,y), direct indirect family ((d), (d,x), (d),y, [d], [d],y) and stack family (d,s, (d,s),y). Each emits its own VPA fetches, VDA pointer reads and the internal cycles of recipe conditions `dl` and `px`/`x16` (the indexing cycle sits at the uncorrected address), and returns `ea | wrap << 24`. Emulation-mode direct-page wrap (E = 1, DL = 0) applies to d,x d,y (d) (d,x) (d),y and not to [d] [d],y.
- **Executors** (`cpu_exec.inc`): `cpu_op_load`, `cpu_op_store`, `cpu_op_implied` (12 transfers, INX/INY/DEX/DEY, INC A, DEC A). INC/DEC memory forms still fault closed.
- **Vector results**: sample `ran=3060 pass=948 fail=0 ratchet=2112`; mini `ran=24 pass=15 fail=0 ratchet=9`; full set `ran=5080400 pass=1580000 fail=0 ratchet=3500400` (one manual run, about 1 minute). The first implementation passed everything without a datasheet override.
- **Hand cases** (comment arithmetic derived from the datasheet and flat-mode costs, not from a run): `cpu.hand-dp-wrap-ind`, `-ind-y`, `-x-ind`, `cpu.hand-dp-nowrap-long`, `-long-y`, `cpu.hand-dp-x-page-wrap`, `cpu.hand-abs-x-bank-carry`, `cpu.hand-index-io-cycle`, `cpu.hand-dl-extra-cycle`, `cpu.hand-txs-emulation`, `cpu.hand-tcd-16bit`, `cpu.hand-x1-transfer-zero-high`, and `bus.cpu-open-bus-lda` (SNES map, program in WRAM: `LDA $3000` gives A low $30 in 30 clocks, `LDA $4100` gives $41 in 36). 61 cases total; `grep -c '^cpu.hand-' checks/core-tests.expected` went from 9 to 21.
- **Mini vectors 9011 to 9015** reconciled (re-derived, compared with sample and full set): nothing wrong on either side; a reconciliation paragraph was added to `docs/cpu/mini-vectors.md`; the vector file and its ledger row are unchanged.
- **Mutant sets re-derived by hand before `core-mutants` ran** (checker W3): `bus-double-charge` gained `bus.cpu-open-bus-lda` and nine `cpu.hand-*` cases that assert `s->clock`; `bus-driven-ff-unmapped` gained `bus.cpu-open-bus-lda`; `bus-drop-emx` gained nine `cpu.hand-*` cases whose `G1C` checks compare the full pin byte; the other nine rows are unchanged (no new case runs REP, NOP or SEC). `core-mutants`: `12 mutant(s) each detected by exactly its declared cases`, no `mismatch`.
- **Lane**: `scripts/lane-budget.sh --plan 02-07` exited 0: `CHECK RESULT: PASS (34/34 required, 34 controls, lane=required) run=20261110T084228Z-67838`, `real 196.70` s at load1 17.45 (ncpu 18, mode loaded), ceiling 235, `verdict=ok`; slowest rows checker-selftest 39s, identity-determinism 34s, core-purity-mutations 17s, check-rights 15s, core-tests 10s. Row logged in `docs/checks.md`.
- After each C change: `core-purity`, `wasm-core-object` and (at the end) `core-purity-mutations` pass; no float finding appeared.

## Task Commits

1. Task 1 (tracer): `6adb60b` feat(02-07): resolvers and group 1 opcodes (also extends the `cpu.recipe-shape` oracle with `px` and the write flip, because that case fails on class W opcodes otherwise)
2. Task 2: `16795d1` test(02-07): hand-derived cases, CPU-level open bus, mini-vector reconciliation
3. Task 3 (partial): `e990265` test(02-07): mutant set re-derivation, operand-order checks, docs
4. `3b3afe5` docs(02-07): lane duration log row

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] recipe-shape oracle extension moved into Task 1.** Found during Task 1: `cpu.recipe-shape` fails on the first class W opcode (`coretest.cpu.recipe-shape opcode 64 ... pin bits 09, the recipe says 01`) and on any `px` condition, so the required lane would have been red at the Task 1 commit. The plan (Task 2 behavior) already names the `px` extension; the write flip for `rwb=1/0` rows was announced in the prior-plan notes. Both are in `tests/core/core_tests.c` (`rs_cond(..., px, ...)`, `rwb10` column, bank-0 zeroing per state). Commit `6adb60b`.

**2. [Rule 1 - Bug] INC/DEC memory-form fault duplicated the mutated line.** Found during Task 3 re-derivation: a second `s->fault = XKQ_FAULT_UNIMPLEMENTED;` in `cpu_exec.inc` would make the `cpu-silent-unimplemented` old text occur twice (`mutants.not-applied`). Fixed with `cpu_fault_unimplemented()` in `cpu_modes.inc`. Commit `e990265`.

**3. [Rule 2 - Missing coverage] `cpu.hand-index-io-cycle` also asserts the operand fetch order** (cycles 2 and 3 at PC+1 and PC+2), needed for the held mutant to be detected by that case as the plan says. Commit `e990265`.

### Plan item not done (Blockers)

**Mutant `cpu-abs-operand-order` was not added** (Task 3 asks for it). The orchestrator note forbids a further mutant row beyond the DEV2-M1 cap (12 mutants plus `none`, now reached), so the plan stopped there. The row was verified in a temporary working-tree experiment (not committed, file restored) and ran as `MUTANT cpu-abs-operand-order detected failing=bus.cpu-open-bus-lda,cpu.hand-abs-x-bank-carry,cpu.hand-index-io-cycle sample=216` and `core-mutants: 13 mutant(s) each detected by exactly its declared cases`. The exact row (TAB separated; the replacement is a single line because the runner substitutes one line, and `if (0u)` turns the original next-line fetch into a dead statement):

```
cpu-abs-operand-order	c/core/cpu_modes.inc	  lo = cpu_fetch_byte(s, 1u);	  hi = cpu_fetch_byte(s, 2u); lo = cpu_fetch_byte(s, 1u); if (0u)	core=bus.cpu-open-bus-lda,cpu.hand-abs-x-bank-carry,cpu.hand-index-io-cycle;sample=ops:8C,8D,8E,8F,99,9C,9D,9E,9F,AC,AD,AE,AF,B9,BC,BD,BE,BF
```

Derivation: the mutated fetch (PC+2 before PC+1) is shared by modes a, a,x, a,y, al and al,x (the long bank byte is fetched after), so the sample set lists every listed opcode of those modes (18 opcodes, 216 tests = 18 x 12, all fail on the cycle order). The mini file contains none of them, so no `mini=` suite is declared. A `mini=-` suite in a non-`none` row is reported as `survived` by the runner (found while verifying), so the suite must be omitted. Core: `bus.cpu-open-bus-lda` (the last bus value is the low byte, so A low is $00 not $30 or $41), `cpu.hand-abs-x-bank-carry` and `cpu.hand-index-io-cycle` (both assert the fetch cycle addresses in order); `cpu.recipe-shape` cannot see it (same pins). Enabling it needs an orchestrator ruling on the cap; no other file changes (the three existing sets, `docs/checks.md` and the ratchet are already final).

**Total deviations:** 3 auto-fixed, 1 plan item held. **Impact:** none on correctness; the lane is green at 34/34 with 12 mutants.

## Issues Encountered

None blocking. The machine was loaded (load1 17.45); the lane took 196.70 s against a ceiling of 235 s, inside the budget but with less margin than earlier plans (plan 02-13: 110.66 s at load 9.52); the wall time tracks load (user 71.84 s).

## Known Stubs

None. INC/DEC memory forms and every other unlisted opcode fault closed by design (ratchet), which is not a stub.

## Threat Flags

None. The effective-address arithmetic (T-02-24) is masked to 24 bits at every use (`& 0xFFFFFF` / `& 0xFFFF`) and checked by the wrap hand cases; the DP-wrap and bank-carry edges absent from the random vectors (T-02-25) are pinned by hand cases and still belong in the CPU claim's `not_tested` list (plan 02-11).

## Notes for the next plan

- The ratchet lists 79 opcodes; pinned counts are `mini 9` and `sample 2112`. Later plans lower them by 12 per sample opcode and 1 per mini vector of an opcode.
- `cpu_resolve(s, mode, cls)` is the shared resolver (cls 0 read, 1 write; read-modify-write forms will need the write cls for the indexing cycle and a data read-then-write; the `wrap` kind is bits 24 and up of the return; wrap 2 is reserved for program-bank modes). `cpu_data_read` / `cpu_data_write` take the packed value. `cpu_fault_unimplemented(s)` is the one place that sets the fault for an unimplemented form.
- `cpu.recipe-shape` now evaluates `-`, `m16`, `x16`, `dl`, `px`, `e0`, `e1`; `taken` and `taken-px-e1` still fail loudly. Mixed rwb=1/0 rows flip to write for class W opcodes only.
- The data read of a mode with an index crossing computes `px` from the 16-bit sum; 16-bit index registers (X = 0) always take the indexing cycle; the sample and full set confirm the uncorrected address `(base & 0xFFFF00) | ((base + idx) & 0xFF)` for both X = 0 and X = 1.
- `fixtures/LEDGER.tsv` was not touched (the mini vector file is unchanged).

## Self-Check: PASSED

- `c/core/cpu_modes.inc` exists; commits 6adb60b, 16795d1, e990265, 3b3afe5 are ancestors of HEAD.
- Acceptance: sample `ran=3060 pass=948 fail=0 ratchet=2112`; mini `ran=24 pass=15 fail=0 ratchet=9`; `grep -c '^op=' checks/cpu-implemented.txt` is 79; `CASE bus.cpu-open-bus-lda ok` and `CASE cpu.hand-dp-wrap-ind ok`; `core-mutants` prints no `mismatch`; `bus-double-charge` and `bus-driven-ff-unmapped` list `bus.cpu-open-bus-lda`; `lane-budget --plan 02-07` exit 0 with `verdict=ok`, `grep -c '^| 02-07 |' docs/checks.md` is 1. Not met: `MUTANT cpu-abs-operand-order detected` (held, see Blockers).
