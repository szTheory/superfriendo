---
phase: 02-65c816-cpu-and-bus-contract
plan: 14
subsystem: run-record-and-purity
tags: [run-record, identity, record-lint, purity, source-seed, rdrand, date-time, d-27, d-28, d-34, cor-04]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-02 poweron-v1, power-dump, golden file and docs/power-on.tsv; plan 02-01 lane budget
provides:
  - "xkq-core-tests record [--seed HEX16] [--fill HH]: the white-box run record, printed once by core-tests after every case passed"
  - "identity keys core.seed, core.seed_source, core.power_on_policy, core.power_on_override, core.wram_fold_xor, core.power_on_table_sha256, core.power_on_golden_sha256"
  - "identity-validate record_lint with verdicts power-on-override (identity.override-in-record) and seed-source (identity.seed-source) and planted-record controls (identity.plant-undetected)"
  - "purity layer source-seed (purity.seed-stored), rdrand/rdseed opcode scan, -Werror=date-time on both compile lines"
  - "purity plants entropy-call, clock-call, rdrand, date-time-macro, seed-stored"
affects: [02-05, 02-11, 02-03, 02-04]

actuals:
  tokens: 7500
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - "record_lint FILE: every verdict accepts `missing`, so the identity-determinism mini lane (no core-tests row) keeps passing; later plans add verdicts to the same function"
    - "core-purity-mutations runs plants concurrently (min(4, hw.ncpu) per batch) and prints reports in table order"

key-files:
  created: []
  modified:
    - tests/core/core_tests.c
    - checks/core-tests.sh
    - scripts/lib/identity.sh
    - checks/identity-validate.sh
    - scripts/lib/purity.sh
    - checks/core-purity.sh
    - checks/core-purity-mutations.sh
    - docs/checks.md

key-decisions:
  - "the rdrand/rdseed pattern takes an AT&T size suffix (`(rdrand|rdseed)[wlq]?`) because llvm-objdump prints `rdrandq`; the first plant run showed an exact mnemonic would never match"
  - "the source-seed layer also exempts l0_core.c and l0_core.h (the Phase 1 L0 core owns its own seed argument), as the plan listed"
  - "core-purity-mutations plants run concurrently to hold the lane under the 02-14 ceiling instead of removing a control"

requirements-completed: []

duration: 25min
completed: 2026-11-10
status: complete
plan_head_before: f7a43e7d3e0af25b89dfd2c453dccfa803635e4c
plan_head_after: 7a9da03997ab66e2deafda6fdd281383090d9ff4
commits: 2
---

# Phase 2 Plan 14: Run record, identity keys and the remaining purity plants Summary

**Every required run now records the power-on seed and policy in run-identity.txt as core.* keys, the validator refuses a test fill override or host entropy in that record, and core-purity catches entropy calls, clocks, rdrand, build timestamps and a stored seed.**

## Accomplishments

- Task 1 (tracer): `xkq-core-tests record` powers on with the canonical seed `0123456789abcdef` (`seed_source=fixed`) or `--seed` (`cli`); the test-only `--fill HH` is applied to WRAM by the harness after power-on (`power_on_override=fill:hh`), never by the core. It prints seed, seed_source, power_on_policy, power_on_override, `power_on.phase_v|phase_h|cpu_a|cpu_x|cpu_y|cpu_s|cpu_p`, `wram_fold_xor`, `wram_fold_sum` as unprefixed `key=value` lines; `core-tests.sh` runs it once after all 31 cases pass (a comment at the printer says the D-15 `sync_policy=` line joins in plan 02-05). `identity.sh` adds the seven `core.*` keys (five from the core-tests log with `_identity_log_value`, two file hashes); the lane record carries `core.seed=0123456789abcdef`, `core.seed_source=fixed`, `core.power_on_policy=poweron-v1`, `core.power_on_override=none`. `identity-validate` gains `record_lint` with verdicts `power-on-override` and `seed-source` placed after `claim-worktree`; `--control` first checks two planted records and then still fails with `identity.build-id` as first token. identity-determinism stays identical (43 keys).
- Task 2: `purity_source_seed` (layer `source-seed`, token `purity.seed-stored`) and the `rdrand|rdseed` opcode plus `-Werror=date-time` on both compile lines; five new plants are detected (`entropy-call` and `clock-call` as `purity.import` on both formats, `rdrand` as `purity.opcode` on ELF, `date-time-macro` as `purity.compile` on both, `seed-stored` as `purity.seed-stored`). The real tree is clean under the new layer. `docs/checks.md` documents the record, the identity keys, record_lint, the layer, the plants and the 02-14 duration row.

## Lane gate

`/bin/bash scripts/lane-budget.sh --plan 02-14` (exit 0): `CHECK RESULT: PASS (29/29 required, 29 controls, lane=required) run=20261110T065619Z-30110`; `BUDGET plan=02-14 real=109.65 load1=20.76 ncpu=18 mode=loaded ceiling=200 verdict=ok`. Slowest rows: checker-selftest 28 s, identity-determinism 18 s, core-purity-mutations 9 s, check-rights 8 s, consumer-ctest 6 s. After the C test change and the purity edits `core-purity`, `core-purity-mutations`, `bash32-compat` passed standalone (core-purity itself takes 1.5 s with the new layer).

## Deviations from Plan

**1. [Rule 1 - Bug] rdrand opcode pattern matched no mnemonic**
- **Found during:** Task 2
- **Issue:** the first plant run reported `rdrand` undetected: llvm-objdump prints the size-suffixed mnemonic `rdrandq`, so `^(...|rdrand|...)$` never matched.
- **Fix:** `PURITY_OPCODES` uses `(rdrand|rdseed)[wlq]?`; the literal `rdrand|rdseed` is still present.
- **Files modified:** scripts/lib/purity.sh
- **Commit:** 7a9da03

**2. [Lane budget rule] core-purity-mutations made the lane exceed its ceiling once**
- **Found during:** Task 2
- **Issue:** the first gate run read `real=210.67 load1=27.50 ceiling=200 verdict=over`; `core-purity-mutations` had grown from 11 s to 40 s under that load (checker-selftest also doubled from noise). The machine could not be brought to idle, so the single re-measure was done after the fix below.
- **Fix:** the plants run concurrently with a bounded job count (`min(4, hw.ncpu)`, batches, reports printed in table order); no control was removed. Row time fell from 34 s to 9 s at equal load; the re-measured gate is the 109.65 s run above.
- **Files modified:** checks/core-purity-mutations.sh, docs/checks.md
- **Commit:** 7a9da03

**Total deviations:** 2 (1 bug, 1 budget handling). **Impact:** none on scope; no control removed.

## Authentication gates

None.

## Known Stubs

None. `power_on.cpu_x` and `cpu_y` print four hex digits (the registers are 16 bit words, the high byte is 0 after power-on).

## Threat Flags

None. T-02-06 (override leaking into evidence), T-02-08 (new keys hold hex or fixed words, the existing path-leak verdict covers them) and T-02-41 (entropy, clock, rdrand, build timestamp, stored seed) are mitigated as planned.

## Next-plan notes

- Plan 02-05 Task 2 adds the `sync_policy=` line to the `record` printer in `tests/core/core_tests.c` (marked by a comment) and may add record_lint verdicts under the same accept-`missing` rule.
- `scripts/lib/identity.sh` reads core.* keys from `$logdir/core-tests.log`; any new record line must be unprefixed `key=value` with a first-token value.
- The `source-seed` layer forbids the identifier `seed` in `c/core` outside `power_on.inc`, `l0_core.[ch]` and lines naming `xkq_core_sys_power_on(` (comment lines are ignored, so a multi-line comment must start each line with `*`).
- Lane at 109.65 s loaded against the 200 s ceiling of 02-14; the next plan's ceiling is in `checks/lane-budget.tsv`.
- Requirement COR-04 is not marked complete: the plan covers only the record half and the no-entropy half of SC4; the pattern-sweep lane lands in plan 02-11.

## Self-Check: PASSED

Verified: all eight files in `key-files.modified` exist; commits 3f95b0d and 7a9da03 are ancestors of HEAD; `grep -c 'record_lint' checks/identity-validate.sh` is at least 2; `grep -c 'rdrand|rdseed' scripts/lib/purity.sh` is 1 and `grep -c 'date-time' scripts/lib/purity.sh` is 4; `grep -c '^| 02-14 |' docs/checks.md` is 1; core-tests printed `seed=0123456789abcdef` and `power_on_override=none`; the identity-validate control exits 1 with first token `identity.build-id` and no `identity.plant-undetected`; `core-purity-mutations` prints `MUTATION <name> detected` for entropy-call, clock-call, rdrand, date-time-macro and seed-stored; the lane gate exited 0 with `verdict=ok`.
