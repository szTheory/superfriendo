---
phase: 02-65c816-cpu-and-bus-contract
plan: 12
subsystem: cpu-core
tags: [cpu-01, cpu-02, reset, mode-switch, flag-ops, xce, rep-sep, ratchet, mutant-upkeep, d-20, d-25]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-04 CPU step skeleton and ratchet; plan 02-06 pinned vectors and the SH forcing; plan 02-15 mutant runner; plan 02-03 generated opcode tables
provides:
  - "reset sequence: xkq_core_sys_power_on sets pend bit 0; the first xkq_core_cpu_step runs 7 cycles (two internal reads, three stack reads, vector bytes at $00FFFC/$00FFFD with VPB), writes nothing, loads PC, S = $0100 | ((SL - 3) & $FF), D = DBR = PBR = 0, E = M = X = I = 1, D flag 0, clears halt and its own request bit"
  - "CLC SEC CLI SEI CLV CLD SED REP SEP XCE with the E/M/X mode rules; ratchet at 12 opcodes, pinned.mini.unimplemented=14, pinned.sample.unimplemented=2916"
  - "nine cpu.hand-* core-tests cases; debug.hooks-off amended"
  - "mutant expectations hand re-derived against the new cases (comment block in checks/mutants.tsv)"
affects: [02-13, 02-07, 02-05, 02-08, 02-09, 02-10, 02-16, 02-11]

plan_head_before: e798006d4dbcb6f31f198741b33f46cd79487465
plan_head_after: 7234f3663cb16eb51193697cc1e23ceaed0ca75a

actuals:
  tokens: 7725   # chars/4 over the realized diff (30,898 chars)
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - "the reset request is pend bit 0, set by power-on and cleared by the register setter, so vectors never run a reset"
    - "the mode rules are applied at commit by one helper (cpu_apply_mode) after P or E changes; SH is forced by cpu_force_sh at the end of the step"
    - "forward static declarations in cpu_exec.inc for the functions of cpu_special.inc (included after it)"

key-files:
  created:
    - c/core/cpu_special.inc
  modified:
    - c/core/cpu_exec.inc
    - c/core/power_on.inc
    - c/core/sys.c
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/cpu-implemented.txt
    - checks/mutants.tsv
    - docs/checks.md

key-decisions:
  - "No vector disagreed with docs/cpu/opcodes.tsv or recipes.tsv for the 10 opcodes, so no TSV, mini-vector or ledger change was needed"
  - "RES forces the register state before the first cycle, so the pin byte of every reset cycle shows E = M = X = 1"
  - "The reset stack reads are at 0:S, S-1, S-2 of page 1 (the PBR slot is skipped in emulation mode); there is no independent oracle for this, it is datasheet-derived like the rest of the interrupt entry shape"

patterns-established:
  - "a case that must fail a mutant asserts the value the mutant changes (open-bus vector bytes, driven mask, pin nibble); the set is derived from the case text, and re-derived when a case is strengthened"

requirements-completed: []

duration: about 50 min
completed: 2026-11-10
status: complete
---

# Phase 2 Plan 12: Reset sequence and mode/flag instructions Summary

The first CPU step after power-on is a 7-cycle reset that only reads and loads PC from the reset vector, and CLC SEC CLI SEI CLV CLD SED REP SEP XCE pass every mini and sample vector (and every one of the 240,000 full-set vectors of their files) with the E/M/X mode rules applied at commit.

## Accomplishments

- **Reset (Task 1, tracer).** `cpu_reset_sequence` in the new `c/core/cpu_special.inc`: RES forces D, DBR, PBR to 0, E to 1, M = X = I = 1, the D flag 0, the index high bytes 0 and SH to 1, then runs cycle 1 (VDA+VPA read at PBR:PC), cycle 2 (internal read), three stack cycles as VDA reads at 0:S, S-1, S-2 (no write record, WRAM folds unchanged), then the vector bytes at `$00FFFC`/`$00FFFD` with VDA+VPB. S ends at `$0100 | ((SL - 3) & $FF)`, WAI/STP are cleared and only bit 0 of `pend` is cleared. `xkq_core_sys_power_on` sets `pend = XKQ_PEND_RESET` last.
- **Flag and mode instructions.** `cpu_op_flags` (group 19a: fetch, internal read at PC+1, P committed after the last cycle), `cpu_op_repsep` (group 18s: fetch, immediate read with VPA, internal read), XCE (carry and E exchange; to E = 1 forces M = X = 1, XH = YH = 0 and SH = 1), and `cpu_apply_mode` (E = 1 forces M = X = 1; X = 1 zeroes XH/YH and a later REP does not restore them).
- **Vectors.** `cpu-vectors --set mini`: `ran=24 pass=10 fail=0 ratchet=14`. `--set sample`: `ran=3060 pass=144 fail=0 ratchet=2916`. The full set (`--set full`, run while implementing): `ran=5080400 pass=240000 fail=0 ratchet=4840400`, i.e. all 10,000 tests of each of the 24 files of the 12 listed opcodes pass.
- **Cases.** `cpu.hand-reset-reads-not-writes`, `cpu.hand-reset-vector`, `cpu.hand-reset-registers`, `cpu.hand-flag-ops`, `cpu.hand-xce-to-emulation`, `cpu.hand-xce-to-native`, `cpu.hand-sep-x-clears-high`, `cpu.hand-rep-emulation-mx-stay`, `cpu.hand-pins-pre-instruction` (all in `checks/core-tests.expected`, 47 cases now). `debug.hooks-off` is amended exactly as planned (pend 0 after init, 1 after power_on with everything else off, 0 after `xkq_core_debug_set_regs`); the core was not bent.
- **Mutant upkeep (Task 2).** Every existing row re-derived by hand from the case text before `core-mutants` ran (comment block above the header of `checks/mutants.tsv`). Changed sets: `bus-driven-ff-unmapped` gains `cpu.hand-reset-reads-not-writes` and `cpu.hand-reset-registers`; `bus-drop-emx` gains `cpu.hand-reset-reads-not-writes`, `cpu.hand-reset-vector`, `cpu.hand-xce-to-emulation`, `cpu.hand-xce-to-native`, `cpu.hand-pins-pre-instruction`; `cpu-emx-leak` gains `cpu.hand-reset-registers`. The other rows are unchanged, with the reason per row recorded. `core-mutants`: 9 mutants each detected by exactly its declared cases; `--control` reports `mutants.survived`.

## Verification

- `scripts/lane-budget.sh --plan 02-12`: `CHECK RESULT: PASS (33/33 required, 33 controls, lane=required) run=20261110T080701Z-5697`, real 123.19 s at 1-minute load 9.51 on 18 cores (loaded mode, ceiling 220 s), `verdict=ok`. Slowest: checker-selftest 28 s, identity-determinism 17 s, check-rights 12 s, core-purity-mutations 11 s, check-ledger 7 s. Logged as the 02-12 row of `docs/checks.md`.
- Standalone: `core-tests` 47 cases match the inventory, `core-purity`, `core-purity-mutations` (every planted class caught), `wasm-core-object` (no imports), the mini and sample vector sets with the counts above.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] The x86_64 ELF purity compile rejected the first mode helper as scalar floating point**
- **Found during:** Task 1 (first `core-purity` run)
- **Issue:** `s->x &= 0xFFu; s->y &= 0xFFu;` on adjacent fields was vectorised into an SSE `movsd` pair load, which the `purity.float` rule rejects (the instruction is used as a 64-bit move, not as floating point).
- **Fix:** two separate conditional stores in `cpu_apply_mode` (`if (s->x > 0xFFu) ...`), with a comment saying why; recorded in `docs/checks.md`.
- **Files modified:** c/core/cpu_special.inc, docs/checks.md
- **Commit:** 8bdf31d (code), 7234f36 (doc)

**2. [Rule 2 - Missing critical] Three assertions added so the new cases actually bite the mutants the plan told me to evaluate**
- **Found during:** Task 2 (hand derivation)
- **Issue:** with only the Task 1 assertions, `bus-driven-ff-unmapped` and (for `cpu.hand-xce-to-emulation`) `bus-drop-emx` would not have been seen by the reset and XCE cases (an all-zero pin nibble, no look at the open-bus vector bytes).
- **Fix:** `cpu.hand-reset-registers` asserts PC equals the open-bus byte (the last stack byte read) in both halves; `cpu.hand-reset-reads-not-writes` asserts the vector cycles' full `w0` and a zero driven mask; `cpu.hand-xce-to-emulation` asserts the `$6` pin nibble of its second run. The declared sets were re-derived after the strengthening; the first `core-mutants` run reported one mismatch (I had listed `cpu.hand-reset-vector` but missed that `cpu.hand-reset-reads-not-writes` also asserts the E/M/X-carrying `w0`); the set was corrected from the case text, not pasted.
- **Files modified:** tests/core/core_tests.c, checks/mutants.tsv
- **Commit:** 7234f36

**Total deviations:** 2 auto-fixed (1 bug, 1 missing critical). **Impact:** none on scope; no gate, owner decision or interface touched.

## Notes for the next plans

- Plan 02-13 (controls row, CPU mutants on the `mini`/`sample` suites, recipe-shape oracle): the step now has a reset branch (`pend & XKQ_PEND_RESET`) before the opcode fetch; any case that powers a machine on and steps it gets a reset first (use `xkq_core_debug_set_regs` to start at an instruction). The reset hook for later interrupt work: `pend` bits 1 and 2 are untouched.
- `cpu_apply_mode(s)` is the single place for the M/X/E rules; later instructions that write P (PLP, RTI) must call it. `cpu_force_sh` still runs at the start and end of every step.
- The reset stack reads at S, S-1, S-2 and the cycle-2 internal read have no independent oracle (the vectors contain no reset); they are datasheet and note 10 derived, in the same class as the interrupt entry shape in `docs/cpu/design.md`.
- A code change that introduces adjacent same-shape stores to 64-bit-aligned register pairs (x/y, c/x, s/d) can be vectorised by the ELF compile; if `core-purity` reports `purity.float movsd`, find the function with `llvm-objdump -d` on `build/check/work/purity/elf/sys.o` and split the stores.
- Ratchet now: 12 opcodes (`18 38 42 58 78 B8 C2 D8 E2 EA F8 FB`), `pinned.mini.unimplemented=14`, `pinned.sample.unimplemented=2916`; `core-tests.expected` has 47 cases.

## Known Stubs

None.

## Threat Flags

None. T-02-42 (stale mutant expectations) mitigated by the recorded hand re-derivation and `mutants.mismatch`; T-02-23 (reset writing WRAM) mitigated by `cpu.hand-reset-reads-not-writes`.

## Self-Check: PASSED

- Created file exists: c/core/cpu_special.inc.
- Commits 8bdf31d and 7234f36 are ancestors of HEAD; measured commit count since the plan head is 2.
