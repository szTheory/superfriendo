---
phase: 10-evidence-hardening
plan: "01"
subsystem: core-test-evidence
tags: [mutants, ppu, mode-7, hdma, claims, dev2-m6]
requires: [09-05]
provides:
  - DEV2-M6 ruling (77 mutants plus none, ceiling 80, measured sweep record, no automatic time gate)
  - ppu.m7-floor-neg and ppu.forceblank-bright cases (201 core cases)
  - 12 new sys-* mutant rows and 4 re-derived sys-m7-* rows, each killed by exactly its hand-derived set
  - claim wording: floor rule is model rule R-M6 pinned by a case and a mutant; kills prove single-line substitutions only
affects: [10-04, 10-05]
requirements-completed: [HRD-04]
key-files:
  created: []
  modified:
    - docs/decisions/phase2-deviations.md
    - tests/core/ppu_cases_m7.h
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/mutants.tsv
    - checks/core-mutants.sh
    - claims/ppu-model-001.claim
    - claims/owner-local/scenario-prism-pad-001.claim
    - checks/lane-budget.tsv
decisions:
  - "Row sys-hdma-zero-ends kept (no replacement): hand classification gives a definite four-case set, all confirmed by the sweep."
  - "No source change: the Phase 9 floor rule was already correct; the case and mutant only pin it."
metrics:
  tasks: 3
  commits: 4
  mutants: 77 plus none
status: complete
actuals:
  tokens: 45000
  tasks: 3
  commits: 4
plan_head_before: e848534365df329eb16c8aa409b3a4a694e5c198
plan_head_after: 20aee4ff9b6db95632a622e927f1a26a5a760a51
---

# Phase 10 Plan 01: Mutants for the Phase 8-9 core code (HRD-04) Summary

DEV2-M6 first, then the pending mode 7 floor-versus-truncation case and mutant, then eleven more rows, every declared kill set derived by hand and committed before the sweep that first included it; the sweeps matched on the first try with no set corrected.

## Commits (local, no push)

| Hash | Message |
|------|---------|
| 1ae59f9 | docs(10-01): DEV2-M6 ruling (written before any new mutant row) |
| 4ac5695 | test(10-01): ppu.m7-floor-neg and sys-m7-floor-trunc, four sys-m7 rows re-derived (sweep of 66: all exact) |
| 254dd36 | test(10-01): ppu.forceblank-bright and eleven sys-* rows, sets declared before the sweep |
| 20aee4f | docs(10-01): sweep record in DEV2-M6, claim lines, lane budget row 10-01 |

## What was built

- **DEV2-M6** in `docs/decisions/phase2-deviations.md`: exact `EXPECT_MUTANTS` 77 (78 rows with `none`), ceiling 80, measured-sweep record, no automatic time gate (wall time is load-dependent), and the precise Phase 8 statement (its code is checks/ shell, `consumer/replay.c` and `checks/wasm-replay.sh`, guarded by controls, not by mutants).
- **ppu.m7-floor-neg** (M7SEL 0x80, A = D = 0x0080, HOFS -1 / HOFS -3 / VOFS -1 and a zero control): px = floor(-128/256) = -1 is the backdrop, truncation would give 0 and show tile pixel (0,0). Passes on the unmutated core.
- **ppu.forceblank-bright** (INIDISP 0x8F and 0x87 black, controls 0x0F red and 0x00 black): required because every existing forced-blank write is 0x80 (brightness 0), which would have made the forced-blank mutant equivalent against the old cases.
- **12 new rows**: sys-m7-floor-trunc, s13-sign, clip-neg, fill-tile0, oob-low; sys-hdma-repeat-bit, init-start, indirect-step, mode3-length, zero-ends, refuse-pattern; sys-render-forceblank. **4 re-derived rows** (mask13, offset-clip, oob-mode3, latch-shared gain ppu.m7-floor-neg). Dropped by decision (D-04): brightness divisor /16 (huge kill set), brightness 0 (equivalent). The reasoning is the "Plan 10-01" header in `checks/mutants.tsv`.
- **Claims**: both negative-fraction not_tested lines now say model rule R-M6, pinned by the case and mutant, hardware rounding not tested; `claims/ppu-model-001.claim` gains the "mutant kills prove single-line substitutions only" line (25 not_tested lines). `claim-lint` clean.

## Evidence

- Baseline sweep, 65 mutants (e848534): **76 s wall**, 1-minute load 2.74 at start (9.45 at end, partly its own load).
- Sweep 1, 66 mutants (4ac5695): 95 s wall, load 13.34 at start (18.98 end); all 66 exact.
- Sweep 2, 77 mutants (254dd36): **90 s wall**, load 6.51 at start (8.11 end); **all 77 detected by exactly their declared sets**, no mismatch, no survivor. `--control`: `MUTANT none survived` and `FAIL-REASON: mutants.survived`.
- Preflight: `core-mutants: 77 mutants, 1 survival control`; awk over mutants.tsv shows no non-sys.c row lists a ppu case; 78 data rows; 12 new ids once each; `EXPECT_MUTANTS=77`, one DEV2-M6 line.
- Cases: `core-tests: 201 cases match checks/core-tests.expected` (203 lines with the two comment lines).
- `git diff e848534 -- c/core c/apu c/facade consumer include` is empty (no source change).
- `check-rights.sh --history`, `claim-lint`, `inventory-lint`, `bash32-compat` all clean before the checker commits.

### Hand derivations that needed care (all confirmed)

- sys-m7-s13-sign excludes ppu.m7-signext sub-case 1 (8191 mod 1024 = 1023 = -1 mod 1024 under wrap) and includes ppu.m7-wrap only through its M7SEL 0x80 control.
- sys-m7-oob-low is admitted only with a proven kill: px = -1 fetches vram[0xFFFE] = 0 (tile 0), pixel (7,0) = index 14; killed by ppu.m7-signext and ppu.m7-floor-neg.
- sys-hdma-zero-ends: classified case by case with the independent WRAM fill (poweron_ref.c): fails hdma-counter, hdma-guest, math-hdma-bands, hdma-indirect; survives patterns (run ends right after line 0), linecount (tables end exactly at line 223), channels, m7-hdma-lines.
- sys-hdma-refuse-pattern uses `> 3u` (not `> 5u`, which would index out of bounds).

## Lane budget (row 10-01, ceilings 150 s idle / 240 s loaded)

The shared machine was busy throughout (other projects' sweeps, a VM; load 7 to 13 on 18 cores), so a truly idle measurement was not obtainable.

| Run | Real s | Load1 at start | Mode (script) | Ceiling | Verdict | Slowest rows |
|-----|--------|----------------|---------------|---------|---------|--------------|
| 1 | 214.07 | 7.20 | idle (7.20 < 9) | 150 | over | core-mutants 111, check-rights 80, poison-differential 40, core-tests 35, identity-determinism 30 |
| 2 | 190.49 | 11.22 | loaded | 240 | ok | core-mutants 112, check-rights 52, core-tests 30, poison-differential 26, checker-selftest 23 |

Both runs: `CHECK RESULT: PASS (48/48 required, 48 controls)`. Run 1's load rose to about 12 during the run, so its "idle" label is the script's start-of-run reading; the user CPU of both runs is equal (497 s and 491 s) while wall differs by contention. The in-lane core-mutants row is 111-112 s, equal to the earlier comparable loaded in-lane figure (111 s at load 10.42, 93c53f1) even with 12 more rows. No ceiling was edited and no control removed. This is reported, not fixed: an idle re-measure is still owed (see below).

## Deviations from Plan

None in behaviour. Notes:

- **[Rule 3 - blocking] `build/check` moved aside** (twice, git-ignored, evidence kept as `build/check-aside-10-01` and `build/check-aside-10-01-run1`) because `scripts/lane-budget.sh` refuses to wipe a directory not created by `scripts/check.sh`.
- The plan's expected required lane of about 110 s idle was not reproduced because the machine was never idle; see the table. Possible low-risk speed-up for the owner/orchestrator to decide (not done, outside this plan's files): `core-mutants.sh` sets `REUSE_TEST_OBJECTS=0` for every `c/core/sys.c` row, rebuilding all test objects per mutant, though `sys.c` mutations cannot change the test units' headers.
- STATE.md and ROADMAP.md were not touched here (left to the orchestrator).

## Known Stubs

None.

## Threat Flags

None (no new network, auth, file-access or schema surface; mutants run on a disposable copy).

## Self-Check: PASSED

- 1ae59f9, 4ac5695, 254dd36, 20aee4f are ancestors of HEAD.
- `tests/core/ppu_cases_m7.h`, `checks/mutants.tsv`, `docs/decisions/phase2-deviations.md` and this file exist; the worktree was clean before the lane runs.
