---
phase: 10-evidence-hardening
plan: "04"
subsystem: evidence
tags: [final-lane, exclusion-clone, verifier-brief, verification-inputs]
requires: ["10-01", "10-02", "10-03"]
provides: [phase10-lane-windows, frozen-exclusion-clone, verifier-brief, verification-inputs]
affects: [docs/checks.md, checks/lane-budget.tsv]
key-files:
  created:
    - .planning/phases/10-evidence-hardening/10-VERIFIER-BRIEF.md
    - .planning/phases/10-evidence-hardening/10-VERIFICATION-INPUTS.md
  modified: [docs/checks.md, checks/lane-budget.tsv]
requirements: [HRD-02, HRD-03, HRD-04, HRD-05]
status: complete
commits: 4
plan_head_before: fd3ee42
plan_head_after: 0ed0306bbb134aeaa21436171d8c2f07d945dcc0
actuals:
  tokens: 30000
  tasks: 3
  commits: 4
---

# Phase 10 Plan 04: Final lane evidence, exclusion clone and verifier brief Summary

The finished Phase 10 candidate passed the required lane (49/49, 49 controls, 131.64 s at load 11.37, loaded ceiling 240 s met), the standalone sweep (77 of 77 exact), the claims report check and the standalone fuzz row with its control; a single-commit exclusion clone of the frozen docs commit and the verifier brief are ready, and the independent verifier has NOT been run.

## Commits (local, no push)

| Hash | Message |
|------|---------|
| 7c9ba92 | docs(10-04): lane budget row 10-04 (candidate X) |
| cfb58c4 | docs(10-04): Phase 10 local lane windows, fix stale row counts (frozen Y) |
| 38b2c69 | docs(10-04): verifier brief with frozen exclusion clone recipe |
| 0ed0306 | docs(10-04): verification inputs for the phase verifier |

`git diff --name-only 7c9ba92 cfb58c4` lists only `docs/checks.md`.

## Results (candidate X = 7c9ba92, clean tree; approval: docs/decisions/approval-rule-and-phase10-12-2026-12-02.md items 2 and 3)

| Run | Result | Real s | Load (1-min) at start |
|-----|--------|--------|-----------------------|
| required lane (`scripts/lane-budget.sh --plan 10-04`) | `CHECK RESULT: PASS (49/49 required, 49 controls)`, run 20261202T192617Z-61169; `BUDGET plan=10-04 real=131.64 load1=11.37 ncpu=18 mode=loaded ceiling=240 verdict=ok` | 131.64 | 11.37 (loaded) |
| core-mutants standalone | 77 mutants each detected by exactly their declared cases (78 rows with `none`) | 61.65 | 15.53 |
| claims-report `--check` | 13 claim sections match and are covered | 0.55 | 11.63 |
| fuzz-recording-parser run | `FUZZ-OK` x3 at seed 20261202, digests identical to plan 10-02 | 18.24 | 11.63 |
| fuzz `--control` | exit 1, `FAIL-REASON: fuzz.planted-oob` | 19.82 | 9.95 |
| claim-lint, inventory-lint, bash32-compat, check-names, check-rights `--history` | all PASS (`RIGHTS clean files=643 blobs=1521`) | 0.1 to 24 | 8 to 9.5 |

Slowest required rows: core-mutants 79, check-rights 30, core-tests 24, checker-selftest 15, poison-differential 13. Critical path: core-mutants under weight 4, then check-rights. No target missed: the lane ran in loaded mode (load above 9 of 18), so the 240 s ceiling applies and is met; the 150 s idle target is not claimed. Scheduled lane estimate about 430 s, stated and not run.

## Exclusion clone

- Path: `/private/tmp/claude-501/-Users-jon-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify.OgFZrG/clone` (one commit `b3d6d0f`); withheld bundle (67 files) at `.../xkq-verify.OgFZrG/withheld`.
- Frozen hash Y = `cfb58c44faf24ff8b671c60590c91dca97b1e862`. Brief: `/Users/jon/projects/superfriendo/.planning/phases/10-evidence-hardening/10-VERIFIER-BRIEF.md`.
- Assertions (recorded in the brief): no excluded path present, kept paths present, clone log has 1 line, `scripts/cc65-toolchain.sh --verify` exit 0 in the clone (owner-local rows reproducible with the existing pin).
- Residual leaks, classified in the brief and not scrubbed: ROADMAP, REQUIREMENTS (PPU-04 row names W1 and W2) and PROJECT mention the withheld reports; `tests/core/ppu_cases_m7.h` line 529 names W1. The verifier is told.

## Decisions

- Final tree differs from Y by planning files only (`docs/checks.md` unchanged after Y); stated in 10-VERIFICATION-INPUTS.md. The stale "42 rows" sentence (docs/checks.md about line 514) and the stale "65 mutants, 66 rows" sentence (about line 956) were corrected before Y.
- No source or checker change was needed; no gap-closure plan raised.

## Deviations from Plan

Plan-checker note resolved as above. One addition beyond the plan: the stale "65 mutants, 66 rows" sentence in docs/checks.md was fixed together with the "42 rows" one (Rule 1, documentation drift). Otherwise executed as written.

## Not run

Whole scheduled lane, WASM/WASI, hosted, throughput, fetch, sibling repositories; G6, G7, G10, G11 untouched. The independent verifier has not run; its output `10-INDEPENDENT-VERIFICATION.md` is pending and plan 10-05 triages it.

## Known Stubs

None.

## Self-Check: PASSED

Commits 7c9ba92, cfb58c4, 38b2c69, 0ed0306 exist on main; the brief, inputs and clone were found.
