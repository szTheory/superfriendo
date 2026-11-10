---
phase: 02-65c816-cpu-and-bus-contract
plan: 02
subsystem: core-power-on
tags: [c17, poweron-v1, splitmix64, golden-file, reference-implementation, mutants, d-26, d-27, d-29, cor-04]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-01 state block, core-tests row, lane budget; plan 02-15 core-mutants row
provides:
  - xkq_core_sys_power_on(s, seed) and policy poweron-v1 (c/core/power_on.inc)
  - CPU register fields c x y s d pc dbr pbr p e and phase0 in the state block
  - fixtures/seed/golden-v1.tsv (3 seeds, 13 fields each) with ledger row poweron-golden-v1
  - required row power-on-golden (poweron.stream-changed) and the power-dump test subcommand
  - tests/core/poweron_ref.[ch], independent reference anchored to published splitmix64 vectors
  - nine power.* cases, docs/power-on.md, docs/power-on.tsv, mutant poweron-skip-wram-byte
affects: [02-14, 02-03, 02-04, 02-06, 02-11, 02-12]

actuals:
  tokens: 9700
  tasks: 2
  commits: 2

tech-stack:
  added: []
  patterns:
    - "counter-mode power-on streams: region_key = mix(mix(seed) ^ mix(DOMAIN + tag)), word j = mix(key + (j+1)*GAMMA); tags append-only"
    - "golden values derived by a scratch python3 implementation of the doc text, never read from a core run; reference implementation in the lane cross-checks every byte"
    - "the identifier seed appears only in c/core/power_on.inc and on the power-on prototype line of sys.h"

key-files:
  created:
    - c/core/power_on.inc
    - checks/power-on-golden.sh
    - fixtures/seed/golden-v1.tsv
    - docs/power-on.md
    - docs/power-on.tsv
    - tests/core/poweron_ref.c
    - tests/core/poweron_ref.h
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - tests/core/core_tests.c
    - tests/core/CMakeLists.txt
    - checks/core-tests.expected
    - checks/mutants.tsv
    - checks/inventory.tsv
    - checks/inventory.ids
    - fixtures/LEDGER.tsv
    - docs/checks.md

key-decisions:
  - "docs/power-on.tsv puts the documented value of a K row in the id (NAME=VALUE, hex) and the element width in bits in the size column, because the plan fixes the six columns and has no value column"
  - "power.region-coupling also asserts that the four populated tags are four distinct streams and that a fake tag 99 is not a copy of tag 1 or 2, so a reference that ignored the tag would be refused"

requirements-completed: []

duration: 6min
completed: 2026-11-10
status: complete
plan_head_before: 23abafa7e908744cce49148494894c4a53265f78
plan_head_after: 54e8745596b21796d5a64b853470d120b857204c
commits: 2
---

# Phase 2 Plan 02: poweron-v1, golden file and reference implementation Summary

**Seeded power-on (`poweron-v1`) in the core: counter-mode splitmix64 per region tag derives WRAM, the undefined CPU bits, phase0 and three latches; three pinned seeds derived outside the core match on the first run and an independent reference cross-checks every WRAM byte.**

## Accomplishments

- Task 1 (tracer): `xkq_core_sys_power_on` in `c/core/power_on.inc` (own static finaliser, `region_key`, `word`, explicit WRAM loop, CPU registers from tag 2 plus the datasheet values, `phase0 = word mod 357368`, three latches from tag 4, fourth latch stays 0). State block gains `phase0` and the ten CPU register words (size stays a multiple of 16). `xkq-core-tests power-dump --seed HEX16` prints the 13 golden fields; the folds are computed in the test code from the state. `fixtures/seed/golden-v1.tsv` was derived with a scratch python3 script that implements the Formulas text (and asserts the published vectors first); the core's output matched all 39 rows on its first run, so no value was ever adjusted to the core. Required row `power-on-golden` follows `core-mutants`, its control flips the first hex digit of the first data value and must fail with `poweron.stream-changed`.
- Task 2: `tests/core/poweron_ref.[ch]` written from `docs/power-on.md` only (no core include; `coretest.core-recompiled` stays clean). Nine cases: `power.splitmix-published` (4 + 5 published outputs), `power.ref-crosscheck` (5 seeds, every WRAM byte, CPU registers, phase0, latches), `power.region-coupling`, `power.wram-not-zero-seed0`, `power.same-seed-equal`, `power.diff-seed-differ`, `power.poison-fill` (six fill bytes), `power.known-values`, `power.clock-zero`; `debug.hooks-off` is extended for the state after power-on. `docs/power-on.tsv` (29 K, 4 U, 11 O rows). Mutant `poweron-skip-wram-byte` (fill loop stops one byte early) is caught by exactly `power.ref-crosscheck`, the set derived by hand before the first run. No power case reads the bus, so the `core=` sets of the five bus mutants are unchanged (all five still match).

## Lane gate

`scripts/lane-budget.sh --plan 02-02` (exit 0): `CHECK RESULT: PASS (29/29 required, 29 controls, lane=required) run=20261110T063804Z-87550`; `BUDGET plan=02-02 real=98.00 load1=10.01 ncpu=18 mode=loaded ceiling=200 verdict=ok`. Slowest rows: checker-selftest 24 s, identity-determinism 14 s, core-purity-mutations 11 s, check-rights 8 s, consumer-ctest 5 s. `power-on-golden` took under 1 s in the lane, `core-mutants` 2 s. After each C change `core-purity`, `wasm-core-object` and `facade-imports` passed (the core-purity-mutations plants ran in the lane gate).

## Deviations from Plan

None - plan executed exactly as written.

Minor choices inside the plan's latitude, recorded for later plans: the `docs/power-on.tsv` K-row value encoding above; the golden file header carries one extra comment line (column and fold definitions); `power-on-golden.sh` also emits `poweron.dump`, `poweron.policy`, `poweron.golden-empty` and `poweron.control-unchanged` for malformed situations (only `poweron.stream-changed` is the control token).

## Authentication gates

None.

## Known Stubs

None. `pc` is written as 0 by power-on and is loaded by the reset sequence of plan 02-12; the 11 class O tags are reserved names with no value by design.

## Threat Flags

None. No new network, auth, file-access or trust-boundary surface; the seed is consumed only by `xkq_core_sys_power_on` and stored nowhere (T-02-05, T-02-07 mitigated as planned; the purity plants for entropy, clock and a stored seed are in plan 02-14).

## Next-plan notes

- Plan 02-14 adds the `source-seed` layer: keep the identifier `seed` out of `c/core` except `power_on.inc` and the `xkq_core_sys_power_on(` prototype line in `sys.h` (the sys.h comment above it says "a 64-bit value" deliberately). The golden file and `docs/power-on.tsv` enter the identity record there; `power-dump` is the only seed-taking subcommand so far (`record` comes in 02-14).
- `core-tests` cases that need a seeded machine use `new_powered(seed)` and `g_power_seeds`; `power.ref-crosscheck` compares every byte with `tests/core/poweron_ref.c`, which any later change of the stream must update from `docs/power-on.md` first (a changed byte needs a new policy id).
- State fields `c x y s d pc dbr pbr p e` are now in `xkq_core_sys` (init writes 0, power-on writes the policy values, `e` is 1 after power-on); the CPU plan owns them from here. `phase0` is stored only; the scheduler adds it to nothing.
- The lane is at 98 s loaded against the 200 s ceiling of 02-02; the next ceiling is that of 02-14.

## Self-Check: PASSED

Verified: `c/core/power_on.inc`, `checks/power-on-golden.sh`, `fixtures/seed/golden-v1.tsv`, `docs/power-on.md`, `docs/power-on.tsv`, `tests/core/poweron_ref.c`, `tests/core/poweron_ref.h` exist; commits 06e7c35 and 54e8745 are ancestors of HEAD; `grep -c '^## Formulas' docs/power-on.md` is 1; `grep -c '^poweron-golden-v1	fixtures/seed/golden-v1.tsv	' fixtures/LEDGER.tsv` is 1; `grep -c 'values were not read from a core or test run' fixtures/seed/golden-v1.tsv` is 1; `grep -c '^0123456789abcdef	' fixtures/seed/golden-v1.tsv` is 13; `awk -F'\t' 'NR>1 && $4=="K"' docs/power-on.tsv | wc -l` is 29; `core-mutants` prints `MUTANT poweron-skip-wram-byte detected`; `core-tests` runs 31 cases and does not print `coretest.core-recompiled`; the lane gate exited 0 with `verdict=ok`.
