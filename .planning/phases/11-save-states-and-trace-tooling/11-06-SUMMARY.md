---
phase: 11-save-states-and-trace-tooling
plan: "06"
subsystem: evidence
tags: [trace, runner, facade, determinism, mutants, planted-defects, required-row]
requires:
  - phase: 11-05
    provides: snapshot fuzz, running lane total 14 s idle of the +40 s phase budget
provides:
  - xkq-trace-v0 text format and the runner mode --trace FILE (consumer/trace.h), with --trace-cap and --trace-hash-every
  - core read-only trace entries (read by ordinal, counters), facade xkq_trace_count and xkq_trace_read, public xkq_trace_record
  - row trace-determinism (required, L0) with four planted trace writers
  - five core cases and two contract cases; two core mutants (91 total)
  - registry rows trace_format and trace_diff_binary (the diff tool is plan 11-07)
affects: [11-07, 11-08]
tech-stack:
  added: []
  patterns:
    - "trace step is one xkq_advance(1) call, the chunk grid of the normal run is kept, state is compared only at chunk ends"
    - "state_sha256 at a chunk end equals the payload hash of a --snapshot-at file, so the trace is tied to the snapshot format"
key-files:
  created:
    - consumer/trace.h
    - checks/trace-determinism.sh
  modified:
    - c/core/sys.c
    - c/core/sys.h
    - include/xkq/xkq.h
    - c/facade/facade.c
    - consumer/replay.c
    - consumer/tests/contract.c
    - tests/core/snap_cases.h
    - tests/core/core_tests.c
    - checks/mutants.tsv
    - checks/core-mutants.sh
    - checks/inventory.tsv
    - checks/dag.tsv
    - checks/lane-budget.tsv
    - docs/runner.md
    - docs/checks.md
    - docs/identifiers.tsv
decisions:
  - "A step is one advance(1) call (not an instruction); the kind rule is idle r=0, cpu d=0, dma r=2d, mixed otherwise, so the DMA start call (r=6) is mixed"
  - "Default --trace-hash-every is 1 (33 ms per hashed chunk under ASan+UBSan); the row uses 20"
  - "Test-only --test-trace-step-units N exists to exercise the ovf marker end to end; the shipped step is always one unit"
  - "Facade exposes two calls, xkq_trace_count and xkq_trace_read; the names are open for the owner's later review"
metrics:
  completed: 2026-12-02
status: complete
commits: 12
plan_head_before: df100197b3459efb51c3f09ceb67790d2455dab2
plan_head_after: 36fcdd412fcca959a4f3f7b1b99f0115647e80b9
actuals:
  tokens: 90000
  tasks: 3
  commits: 12
---

# Phase 11 Plan 06: Trace tooling Summary

The runner can now write a deterministic, bounded text trace of an S0 run (`--trace FILE`, format `xkq-trace-v0`): one line per `advance(1)` step with clock, kind, ticks, events, frames, bus records (the last 32 listed, an `ovf` marker above that) and a state hash at scheduled chunk ends. That hash equals the payload hash of a `--snapshot-at` file at the same chunk, and stepping one unit at a time was proven to reach the same state as the normal run.

## What was built

- **Registry and format first (9d13978, e762bf1):** `trace_format` and `trace_diff_binary` rows, then `docs/runner.md` "Trace mode" (step definition, grid, columns, kind rule, cap, refusals, limits) before any code wrote the format.
- **Core, facade, cases (c583f08, b5f35cd):** `xkq_core_snes_trace_read` (ordinal window = last 32 records) and `xkq_core_snes_trace_counters`; facade `xkq_trace_count` and `xkq_trace_read` with `_Static_assert` layout checks and contract text; five core cases (`trace.read-first-instruction`, `trace.read-window`, `trace.overflow-burst`, `trace.step-equivalence`, `trace.kind-relation`) and two installed-consumer cases. The facade imports no `xkq_core_debug_*` name; `checks/facade-imports.allow` is unchanged.
- **Runner (42bd858):** `consumer/trace.h` included by `replay.c` (no new translation unit). Refusals `trace.cap`, `trace.resume`, `trace.destination`, `trace.profile`; output staged as `FILE.stage` and renamed.
- **Row `trace-determinism` (98d127c):** nine checks (determinism, format, hand-derived anchor of steps 0 to 8, progress at all 82 chunk ends, state-hash against the snapshot payload, kinds, ovf, cap, resume) and a control with four planted trace writers, each caught by its own check.
- **Mutants (99eb215, e324e5b, b29306a):** `trace-read-window-lower-bound` and `trace-read-slot-mask`, EXPECT_MUTANTS 91 (the DEV2-M7 ceiling).
- **Docs and budget (03d49fc, 4936a0c, 36fcdd4):** trace tooling record in `docs/checks.md`, lane-budget row `11-06 150 240`, lane window record.

## Lane record

| Item | Value |
|------|-------|
| Required lane, candidate 4936a0c clean, run B (idle) | PASS 51/51 required, 51 controls (run 20261202T234518Z-44297); `BUDGET plan=11-06 real=129.39 load1=6.29 ncpu=18 mode=idle ceiling=150 verdict=ok` |
| Run A (same candidate, loaded) | 147.74 s at load 9.70, `mode=loaded ceiling=240`, PASS 51/51 (not claimed as idle) |
| Rows | core-mutants 73 (B0 61), core-tests 26 (B0 20), trace-determinism 10, check-rights 31, poison-differential 16 |
| Standalone trace-determinism (prerequisites reused) | run 1.1 s, control 7.3 s |
| Mutant sweep | third sweep: 91 mutants each detected by exactly their declared cases (69 s, load 10.97 at start) |
| Attributed delta against B0 | core-tests +6, core-mutants +12, new row +10 = 28 s |
| RUNNING TOTAL after 11-06 | 28 s of 40 s idle measured; 12 s remain for 11-07 and 11-08 |

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Kind rule differs from the plan's draft**
- **Found during:** Task 2 (core case on the first DMA call)
- **Issue:** The call that starts the DMA by the $420B store is mixed (6 records for 1 byte), not dma.
- **Fix:** The rule is idle, cpu, dma (r = 2d), mixed; documented in `docs/runner.md`, shown by `trace.kind-relation`.
- **Files modified:** docs/runner.md, tests/core/snap_cases.h

**2. [Rule 1 - Bug] Two old mutant sets were incomplete after the new cases**
- **Found during:** Task 3 sweeps
- **Issue:** `bus-double-charge` and `bus-drop-emx` are also detected by `trace.read-first-instruction`; `bus-double-charge` also by `trace.read-window` (contiguity check). The last addition was declared after the observation and the file says so.
- **Fix:** Sets extended with their derivation next to the rows; the new two rows matched their hand-derived sets on the first sweep.
- **Commits:** e324e5b, b29306a

**3. [Rule 2 - Additions] Extras beyond the plan text**
- A test-only `--test-trace-step-units` option (to reach `ovf=1` end to end), a `chunk` column, a footer line `end steps= chunks= ovf_steps= ticks=`, and the extra core case `trace.kind-relation`. Trace mode needs no `--expect`.

### Authentication gates

None.

## Not tested (stated)

The diff tool (plan 11-07), a resumed trace (refused), other guests and profiles, the WASI target (no window is approved), mid-instruction state, L0, a faulted machine, any DMA kind on guests other than the PASS guest and the hand-assembled DMA guest. The trace is a model artifact: no hardware, accuracy or compatibility claim. STA-01 and DBG-01 stay Pending.

## Known Stubs

None.

## Threat Flags

None. The only new write path is the trace output file: refused when it exists, staged and renamed, capped (default 100000 steps, hard cap 1000000).

## Notes for 11-07

- The trace format is `xkq-trace-v0` with columns `step clock kind ticks events frames records ovf chunk state_sha256 rec`; records are `t_start:w0:w1:cost:stall` (hex). The diff tool name is the registry row `trace_diff_binary` (`xkq-trace-diff`).
- Running lane total is 28 s of 40 s; measure first and use the written fallback (row to scheduled) if 11-07 would pass 40 s.
- The call names `xkq_trace_count` and `xkq_trace_read` are an autonomous default.

## Self-Check: PASSED

Created files exist (`consumer/trace.h`, `checks/trace-determinism.sh`), and all twelve commits are ancestors of HEAD.
