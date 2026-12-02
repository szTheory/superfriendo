---
phase: 09-ppu-coverage-expansion
plan: "08"
subsystem: checks
tags: [lane-windows, verification-inputs, owner-local, claim]
requires: ["09-07"]
provides:
  - docs/checks.md "Phase 9 local lane windows" table
  - claims/owner-local/scenario-prism-pad-001.claim with the recorded run id
  - .planning/phases/09-ppu-coverage-expansion/09-VERIFICATION-INPUTS.md
affects: []
key-files:
  created:
    - .planning/phases/09-ppu-coverage-expansion/09-VERIFICATION-INPUTS.md
  modified:
    - docs/checks.md
    - claims/owner-local/scenario-prism-pad-001.claim
decisions:
  - "Numbers reported against the 150 s idle and 240 s loaded targets; no target, timeout or lane-budget edit."
metrics:
  tasks: 3
  files: 3
status: complete
actuals:
  tasks: 3
  commits: 3
commits: 3
plan_head_before: ae19a05
plan_head_after: 0de9c73
---

# Phase 9 Plan 08: Final local lanes and verification inputs Summary

Final required and owner-local lanes pass on clean commit ae19a05, the Prism Pad claim names its owner-local run, and the verifier has a complete inputs file.

## Lane results (candidate ae19a05, clean, `--require-clean`)

| lane | run id | result | wall s | load at start |
|------|--------|--------|--------|---------------|
| required | 20261202T072546Z-97357 | PASS 48/48, 48 controls | 98 | 4.78 (loaded; under 150 s and 240 s) |
| owner-local | 20261202T072813Z-3626 | PASS 4/4, 4 controls | 72 | 5.62 |
| scheduled Phase 9 rows (individual) | n/a | prism-build offline PASS; control exit 1 `prism.expected-stale`; scenario-build offline PASS; cc65-pin PASS | under 2 each | about 6.7 |

Standalone core-mutants: 65 mutants detected, 51 s. Critical path of the required lane: core-mutants 53 s, check-rights 27 s, core-tests 22 s. No target missed, so no bottleneck fix was needed.

Also passing: lane-accounting, claim-lint, inventory-lint, bash32-compat, check-rights --history, check-names, check-ledger (48 rows), claim-check on both owner-local claims.

## Commits

- 2d2da7f docs(09-08): Phase 9 required-lane window record
- e075a9f docs(09-08): owner-local run id in the Prism Pad claim and lane windows
- 0de9c73 docs(09-08): Phase 9 verification inputs

## Deviations from Plan

None - plan executed as written. Notes: the owner-local and scheduled rows ran on ae19a05 while the docs commits followed, so the docs table names ae19a05 as the candidate. No WASM, hosted, throughput or sibling-repository run; G6, G7, G10, G11 untouched; STATE.md, ROADMAP.md and REQUIREMENTS.md not edited (per the caller's instruction).

## Known Stubs

None.

## Self-Check: PASSED
