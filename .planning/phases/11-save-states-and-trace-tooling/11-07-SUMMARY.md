---
phase: 11-save-states-and-trace-tooling
plan: "07"
subsystem: evidence
tags: [trace, diff-tool, first-divergence, snapshot-bytes, mutants, required-row]
requires:
  - phase: 11-06
    provides: xkq-trace-v0 format and runner --trace, running lane total 28 s idle of the +40 s phase budget (recorded)
provides:
  - xkq-trace-diff (consumer/trace_diff.c): first differing step, clock and field of two traces, eof, footer.KEY, identity NOTE, refusals, --bytes through the section table
  - row trace-diff (required, L0, dag weight 2) with 33 hand-derived scenarios, a control and an 8-mutant tool sweep
  - checks/trace-diff-mutants.tsv (declared before the first sweep)
affects: [11-08]
tech-stack:
  added: []
  patterns:
    - "the tool is a build-tree target without install(): names.package and the installed file list are unchanged"
    - "tool mutants live in their own table and sweep inside the row, not in checks/mutants.tsv (c/** only, DEV2-M7 ceiling stays 91)"
key-files:
  created:
    - consumer/trace_diff.c
    - checks/trace-diff.sh
    - checks/trace-diff-mutants.tsv
  modified:
    - consumer/CMakeLists.txt
    - docs/runner.md
    - docs/checks.md
    - checks/inventory.tsv
    - checks/inventory.ids
    - checks/dag.tsv
    - checks/lane-budget.tsv
decisions:
  - "Field name for a record difference is rec[I].SUB (the column is rec), not records[I].SUB: the records column is the count and keeps its own name; SUB is t_start, addr, pin, value, has_value, w1_other, driven, latch, cost, stall"
  - "A trace without a footer is a cut trace (eof), not a syntax error; eof reports a=present|footer|eof and b=... for what each file has at that step"
  - "--bytes checks length first (field=length), then the first differing byte; the section table is contiguity- and sum-checked at run time (bytes.layout), not at compile time, because a static const array is not a C17 constant expression"
  - "Syntax is validated line by line up to the first divergence; a malformed line after it is not reached (documented)"
metrics:
  completed: 2026-12-02
status: complete
commits: 6
plan_head_before: 7566eb1b89b7852f073bb11334bde8ff836c37a9
plan_head_after: c92ede1aa29ddbd91bd8b9d2dbaa5a6be30c7222
actuals:
  tokens: 60000
  tasks: 3
  commits: 6
---

# Phase 11 Plan 07: Trace diff tool Summary

`xkq-trace-diff` now says where two traces of an original guest part ways: `SAME lines=N`, or `DIVERGE step=S clock=C field=F a=X b=Y` at the first differing step and column (records down to `rec[I].SUB`), with eof, footer and refusal results, and a `--bytes` mode that names the section of the first differing snapshot byte. The tool is built in the consumer project and is not installed.

## What was built

- **Tracer (1c35cc2):** `consumer/trace_diff.c` with `add_executable` and no `install()`; on two real traces of the PASS guest (recording of 400 clocks, 16 steps) it printed `SAME lines=16`, and with step 10's clock 240 changed to 241 `DIVERGE step=10 clock=240 field=clock a=240 b=241`. Both numbers were derived from the guest source before the run and matched.
- **Complete tool and scenarios (aeb835c):** bounded byte-by-byte line reader (8192-byte limit, NUL and missing LF refused), per-field charset and width checks, 32-record limit, `--bytes` with a 1 MiB cap. `checks/trace-diff.sh` has 33 scenarios with hand-written expected text. The shifted-recording derivation held both ways: an event at 128 (the end clock of step 5, whose last access ends there) against one at 129 diverges at `step=5 clock=112 field=events a=1 b=0`; events at 130 and 131 are applied at the same access and give `SAME lines=16`.
- **Declared table (51b542f):** the eight tool mutants and their failing scenario sets were committed before any sweep existed.
- **Sweep, control, bookkeeping (69330b3):** the sweep matched all eight declared sets on the first run; control ends `FAIL-REASON: trace.diff-misses`; inventory row, id, dag row, lane-budget row `11-07 150 240`, `docs/checks.md` record.
- **Cheaper row (05521f4):** the control builds only what it needs and the sweep variants compile in parallel (row 12 s to 7 to 8 s in the lane; dag weight 2).
- **Lane record (c92ede1).**

## Lane record

| Item | Value |
|------|-------|
| Run 1, candidate 69330b3 | PASS 52/52, `BUDGET plan=11-07 real=147.02 load1=5.92 mode=idle verdict=ok`; trace-diff 12 s |
| Run 2, candidate 05521f4 | PASS 52/52, `real=152.97 load1=6.54 verdict=over`; the machine load rose to 10.75 during the run (check-rights 37, poison-differential 25, identity-determinism 19); NOT claimed as idle |
| Run 3, same candidate, the one re-measure | PASS 52/52 (run 20261203T001547Z-51325), `BUDGET plan=11-07 real=132.60 load1=8.11 mode=idle ceiling=150 verdict=ok`; trace-diff 7, trace-determinism 11, core-tests 25, core-mutants 75; slowest: core-mutants 75, check-rights 29, core-tests 25, checker-selftest 14, poison-differential 14 |
| Standalone (prerequisites reused) | run 5.6 s including the 8-mutant sweep, control 0.65 s |
| Attributed delta of this plan | new row 7 s (no core case or mutant added; core-tests 25 against 26 and core-mutants 75 against 73 in 11-06 are noise) |
| RUNNING TOTAL after 11-07 | 35 s of 40 s by the method of the earlier records (28 + 7); 5 s remain for 11-08. Wall delta of the lane against B0 at run 3: +29.8 s (132.60 against 102.82) |

Accounting caveat (reported, not resolved): the 11-06 record's 28 s (core-tests +6, core-mutants +12, new row 10) does not include the 7 s of `snapshot-roundtrip` that the 11-05 total did. Summing every row added since B0 at run 3 gives core-tests +5, core-mutants +14, snapshot-roundtrip 7, trace-determinism 11, trace-diff 7 = 44 s, while the wall delta is +29.8 s because rows run in parallel. The orchestrator or owner should say which measure the +40 s budget means before 11-08. Ceilings and row timeouts were not edited and no fallback to the scheduled lane was taken.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] A line after the footer was not refused**
- **Found during:** Task 2 (scenario `refuse-after-footer`)
- **Issue:** the loop returned at the footer without reading further, so trailing content was never validated.
- **Fix:** after two footers the tool reads once more on each side; a refusal outranks a footer difference.
- **Files modified:** consumer/trace_diff.c
- **Commit:** aeb835c

**2. [Rule 3 - Blocking] Preflight section count**
- **Issue:** the section table has 42 sections, not the 41 I first wrote in the preflight anchor.
- **Fix:** anchor corrected to 42 and checked against the table.
- **Commit:** aeb835c

### Choices beyond or against the plan text

- `rec[I].SUB` instead of `records[I].SUB` (the `records` column is the count). `rec.count` for unequal lists, `footer.KEY` for footer differences.
- The section-table sum check is a run-time check at every `--bytes` run (`bytes.layout`) plus script-level anchors, not a compile-time check (a static const array is not a C17 constant expression). A compile-time `_Static_assert` covers 64 + 528408 + 4 = 528476.
- `consumer/state_layout.h` was not modified (no field-level names added); its section table is read by the tool and anchored by the script preflight (ppu_registers end, vram start 246420, audio_ring end 528408, 42 sections).
- Eight tool mutants instead of "about five" (cheap, plain builds); each failed exactly its declared set on the first sweep.
- A standalone-only knob `TRACE_DIFF_REUSE_BUILD=1` lets development runs reuse an existing build when the tool is newer than its source; it is never used in the lane (it requires `CHECK_RUN_ID` unset) and says so on its first output line.
- The control was shortened (commit 05521f4) to the two scenarios it needs; the default run still covers all 33 scenarios against the clean tool.

### Authentication gates

None.

## Findings

- A one-clock shift that does not cross a step end is invisible in every step column but not in the chunk-end state hash (the machine state holds the event time): `shift-same` asserts SAME only with the hash off, `shift-hashed` asserts the divergence at step 15 `state_sha256` by shape. The tool does not claim a shifted event is harmless.
- Wrong-expectation probes were run by hand on six scenarios (digit, SAME count, event value, refusal id, byte offset, NOTE text): each failed exactly that scenario. A scratch copy with the control plant changed to a harmless edit ended `trace.control-passed`. An ad hoc fuzz of 1800 tool runs over randomly mutated traces under ASan+UBSan gave no crash (not committed, not required evidence).

## Not tested (stated)

The tool compares text and bytes and does not explain a difference; a step is one `xkq_advance(1)` call. The trace writer (`consumer/replay.c`, `consumer/trace.h`) is guarded by controls in `trace-determinism`, not by mutants (the c/** table excludes consumer files; the 91-mutant ceiling is unchanged). The overlong-line scenario cannot distinguish the line limit from other syntax refusals. Field-level names inside snapshot sections are not provided. No hardware, accuracy or compatibility claim. STA-01 and DBG-01 stay Pending until Phase 11 closes.

## Known Stubs

None.

## Threat Flags

None. The tool reads two files, writes only to stdout and stderr, and is not installed (T-11-26 holds: `check-names` passes unchanged).

## Notes for 11-08

- Binary: `$CHECK_OUT/consumer-build/xkq-trace-diff`; registry row `trace_diff_binary` names it. Exit codes 0 SAME, 1 DIVERGE, 2 REFUSED.
- Running lane total is 35 s of 40 s by the earlier method (see the accounting caveat; 44 s by a sum of all added rows, +29.8 s wall at idle). Measure first.
- Run 2 of this plan shows the lane is sensitive to desktop load: the same candidate gave 132.60 s and 152.97 s; re-measure when the 1-minute load climbs past about 8.

## Self-Check: PASSED

`consumer/trace_diff.c`, `checks/trace-diff.sh` and `checks/trace-diff-mutants.tsv` exist, and the six task commits (1c35cc2, aeb835c, 51b542f, 69330b3, 05521f4, c92ede1) are ancestors of HEAD.
