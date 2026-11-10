---
phase: 02-65c816-cpu-and-bus-contract
plan: 09
subsystem: cpu
tags: [65c816, control-flow, stack, vectors]
requires: [02-08]
provides: [group-3-opcodes, branch-recipe-conditions, hand-derived-control-flow-cases]
affects: [c/core, tests/core, checks, docs/cpu]
tech-stack:
  added: []
  patterns: [boundary-bus-accesses, recipe-shape-oracle]
key-files:
  created:
    - .planning/phases/02-65c816-cpu-and-bus-contract/02-09-tdd-red.json
  modified:
    - c/core/cpu_exec.inc
    - c/core/cpu_special.inc
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/cpu-implemented.txt
    - checks/mutants.tsv
    - docs/checks.md
    - docs/cpu/mini-vectors.md
    - docs/cpu/recipes.tsv
decisions:
  - JSL pushes PC+3 from WDC Table 5-7 group 4c and both pinned vector sets; RTL increments it to PC+4.
  - The pinned 7c/fc sample reads target bytes with VDA, so recipe groups 2a/2b record vector-backed VDA overrides for their VPA transcription.
metrics:
  duration: 38m
  completed: 2026-11-10
status: complete
commits: 6
plan_head_before: 130b9c46d41500e79f61fac1ef704e4f86896eed
plan_head_after: d8f3131898027a7a90452c71f6ad3fec9ccc0c27
actuals:
  tokens: 7372
  tasks: 3
  commits: 6
---

# Phase 02 Plan 09: Control Flow and Stack Summary

All 37 group-3 opcodes now pass the pinned mini and sample vectors, and nine hand-derived cases cover stack wrap, branch timing, pointer banks, program-counter wrap, PLP, and XBA.

## What Changed

Added branch, jump, call, return, push/pull, PEA, PEI, PER, and XBA execution through the core bus boundary. The implemented-opcode ratchet is now 251; the recipe-shape oracle evaluates branch conditions `taken` and `taken-px-e1` across its 16 deterministic states.

Added nine independent CPU cases for old-style page-1 stack wrap, new-style PEA/PHD below-page writes, emulation-mode JSL, taken/not-taken branch timing, JMP pointer-bank behavior, program-counter wrap, PLP index-high clearing, and XBA N/Z results. The mini-vector fixture and ledger remain unchanged because the existing vectors agree with the hand derivations.

## Verification

- Sample vectors: 3,012 pass, 0 fail, 48 ratchet-expected.
- Mini vectors: 22 pass, 0 fail, 2 ratchet-expected.
- Core tests: all 94 inventoried cases pass; the recipe-shape case also passes in TAP mode.
- All 14 declared mutants match their hand-derived failure sets; no mutant row was added.
- Core purity, purity mutations, facade imports, wasm object, CPU table reproduction, and ledger checks pass.
- Required lane: 35/35 required checks pass in 179.39 seconds, below the 240-second loaded ceiling. Slowest checks: checker-selftest 29s, core-mutants 28s, core-purity-mutations 28s, identity-determinism 18s, core-tests 14s.
- The standalone mutant sweep took 26.82s and repeated in-lane at 28s; this duplicate evidence cost is recorded in `docs/checks.md` without removing checks or controls.
- Claim lint passes.

## TDD Evidence

RED evidence for `cpu.recipe-shape` is preserved in `02-09-tdd-red.json` and classified `RED_EVIDENCE_OK`: the target executed and failed on the missing `taken` condition. GREEN passed after adding the branch predicates and page-cross calculation. No refactor commit was needed.

## Deviations from Plan

1. **[Rule 1 - Bug] Corrected stack-write pins and JSL's internal-cycle address.** Mini vectors showed missing VDA/WR on stack writes and the JSL internal cycle at the wrong address. The bus writes now carry the write pins, and JSL's internal cycle uses the stack address. Sample and mini vectors pass.
2. **Resolved the JSL return-address wording against source evidence.** The plan's `PC+3-1` shorthand conflicts with WDC Table 5-7 group 4c and the mini/sample vectors, which require pushing PC+3. The mini-vector documentation records the reconciliation; RTL then adds one to resume at PC+4.
3. **Recorded the indexed-jump pin override.** Table 5-7 groups 2a/2b transcribe VPA for target-byte reads, while the pinned 7c/fc sample cases require VDA. Following the project CPU source policy, the executor stays aligned with the vectors and the recipe rows carry explicit vector-backed notes.

CPU-01 remains pending the shared phase-level requirement gate.

## Self-Check: PASSED
