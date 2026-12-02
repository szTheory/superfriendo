---
phase: 10-evidence-hardening
plan: "05"
subsystem: evidence
tags: [verification, triage, claims, fuzz, hardening]
requires:
  - phase: 10-04
    provides: frozen candidate, verifier brief, independent verification output
provides:
  - 10-VERIFIER-RESPONSE.md with one disposition per finding (W1-W4, I1-I8) and the Part B comparison
  - claims wording and not_tested lines for the verifier's warnings
  - fuzz reach-gate control, pixel-wrong label, DAA wording
affects: [phase-10-close, claims, checks]
key-files:
  created:
    - .planning/phases/10-evidence-hardening/10-VERIFIER-RESPONSE.md
  modified:
    - claims/ppu-model-001.claim
    - claims/owner-local/scenario-prism-pad-001.claim
    - docs/claims-report.md
    - checks/prism-replay.sh
    - checks/fuzz-parsers.sh
    - checks/mutants.tsv
    - checks/lane-budget.tsv
    - docs/checks.md
decisions:
  - "W1 reworded, not fixed with new cases: the floor case distinguishes floor from truncation at fractions 0 and 0.5 only; DEV2-M6 stays at 77 of 80"
  - "W2, W3, W4 declared as not_tested lines; I1, I3, I7 declared as documented limits"
  - "I8: DAA 0x9A statement rests on a read-only scan of the pinned cache (no test with A=0x9A and C=0), full-set run not claimed"
metrics:
  completed: 2026-12-02
status: complete
plan_head_before: c3ed7f22604366d77929a4b290d2888c13eeb9a6
plan_head_after: 3b11938d6697d899c010cfc7c2e5535625155c31
actuals:
  tokens: 15000
  tasks: 3
  commits: 9
---

# Phase 10 Plan 05: Verifier response Summary

Every finding of the fresh-context independent verification is dispositioned in `10-VERIFIER-RESPONSE.md`; none is stopped, nothing under `c/` or `consumer/` changed, and the follow-up candidate 771c2c3 passes the required lane 49/49 in 102.82 s at load 5.21 (idle, ceiling 150 s).

## Dispositions

| Id | Disposition |
|----|-------------|
| W1 | fixed by claim rewording (floor vs truncation at fractions 0 and 0.5 only); no new case |
| W2, W3, W4 | declared (three new not_tested lines in `ppu-model-001`) |
| I1 | declared (header note, `docs/checks.md`) |
| I2 | fixed: reach-gate control (negative control gives `fuzz.control-passed`), id grep accepts digits; prefix limit declared |
| I3, I7 | declared in `docs/checks.md` |
| I4 | fixed: pixel assertion failure prints `prism.pixel-wrong` |
| I5 | fixed: half-colour not_tested line first (statement edit exceeded the 200-byte limit, see deviations) |
| I6 | fixed for the citation (stable decision doc); historical record line accepted |
| I8 | fixed: wording from a repo-reproducible scan |

Part B (done by the executor from the withheld 08-VERIFICATION, 09-VERIFICATION, 09-ADVERSARIAL): new findings W2, W3, W4, I1, I2, I4, I6, I7 and the rounding-variant part of W1; repeats W1 (truncation, fixed by 10-01), I5 (09 W2), I8 (08 note), I3 (known structure).

## Deviations

- [Rule 1 - Bug] My first claims commit widened `ppu-model-001` `statement=` past 200 bytes; `claim-check` failed the lane (`claim.malformed`). I had run claim-lint and claims-report only. Fixed in 771c2c3 by reverting the statement and moving the half-colour line first.
- A first lane attempt failed with `relocate.build` because I created an untracked file mid-run; repeated on a clean tree. Both failed attempts are recorded in the response file.
- Files outside the plan list, named in their commit messages: the two claims, `docs/claims-report.md`, `checks/prism-replay.sh`, `checks/fuzz-parsers.sh`, `checks/mutants.tsv` (comment only).

## Verification

Required lane PASS 49/49 on 771c2c3 (slowest core-mutants 61 s, check-rights 24 s, core-tests 20 s); claims-report --check, claim-lint, inventory-lint, bash32-compat, check-names, check-rights --history, core-mutants (77), prism-replay run and control all pass; fuzz run and control pass on 6f226a8.

## Known Stubs

None.

## Self-Check: PASSED

Response file, verifier file and this summary exist; commits 1759300, 6da5018, 3ce52be, 6f226a8, f0cede0, fc15c79, 36bba0c, 771c2c3, 3b11938 are ancestors of HEAD.
