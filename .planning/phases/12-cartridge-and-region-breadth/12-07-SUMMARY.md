---
phase: 12-cartridge-and-region-breadth
plan: "07"
subsystem: claims-lane-verifier-brief
tags: [claims, lane-budget, fuzz, exclusion-clone, verifier-brief, crt-01, crt-02]
requires:
  - phase: 12-06
    provides: mutant tables and scheduled rows, B12m = 132.26 s, attributed additions about 3.7 s
provides:
  - claims cart-hirom-001 and cart-sram-001 (diagnostic-only, L0, 188 and 189 byte statements, evidence core-tests, s0-replay, check-ledger only)
  - three idle final lane windows of 0b59018 (median 126.76 s, -5.50 s against B12m, target B12m + 6.0 s met)
  - standalone required sweep (91, excluded=24) and the four fuzz runs, with a fix of the default fuzz control
  - exclusion clone of 915bcee, 12-VERIFIER-BRIEF.md and 12-VERIFICATION-INPUTS.md
affects: [12-08]
tech-stack:
  added: []
  patterns:
    - "claims cite required rows only; scheduled mutant and fuzz rows are named in not_tested as not cited"
    - "lane windows driven by a script that waits for load <= 6 and pauses at least 150 s between runs"
key-files:
  created:
    - claims/cart-hirom-001.claim
    - claims/cart-sram-001.claim
    - .planning/phases/12-cartridge-and-region-breadth/12-VERIFIER-BRIEF.md
    - .planning/phases/12-cartridge-and-region-breadth/12-VERIFICATION-INPUTS.md
  modified:
    - docs/claims-report.md
    - checks/lane-budget.tsv
    - checks/fuzz-parsers.sh
    - docs/checks.md
decisions:
  - "The fuzz default control is repaired in the check script (plant_after anchored on snes_validate_lorom), not by editing c/core/sys.c, so no mutant text, case or required row moved."
  - "The claims name the three-source rows with fewer than three agreeing sources in the long first not_tested line; no mutant, fuzz or other scheduled row is cited."
metrics:
  completed: 2026-12-03
status: complete
plan_head_before: d97132761eaefdeed0f1b259e954773bd9ba0516
plan_head_after: 9ba3734da85bb72587665d07b44459dd157320af
actuals:
  tokens: 25000
  tasks: 3
  commits: 6
---

# Phase 12 Plan 07: Claims, final lane, standalone gates and verifier brief Summary

Two diagnostic-only L0 claims (HiROM and battery SRAM) that cite only required rows, a final tree measured at a median of 126.76 s over three idle windows (the +6.0 s phase target is met with 11.5 s to spare), the standalone sweep and fuzz runs (one real defect in the default fuzz control found and fixed) and an exclusion clone with a brief that makes a fresh-context verifier derive both formats blind.

(The summary commit follows the six commits counted in `commits:`.)

## Commits

| Hash | Message | What |
|------|---------|------|
| 5f173c9 | docs(12-07): claims cart-hirom-001 and cart-sram-001 | two claims, regenerated report (17 claim sections; 15 files in `claims/`) |
| 0b59018 | chore(12-07): lane-budget row 12-07 at 150 240 | candidate X, measured three times |
| b49c094 | fix(12-07): fuzz control header plant selects the LoROM validator | `checks/fuzz-parsers.sh` only |
| de0bb8a | docs(12-07): Phase 12 final lane, cumulative accounting and budget verdict | `docs/checks.md` section |
| 915bcee | docs(12-07): correct the idle-ceiling margin to 21.85 s | frozen candidate Y of the exclusion clone |
| 9ba3734 | docs(12-07): Phase 12 verifier brief and verification inputs | the two files for the verifier and the phase verifier |

## Claims

Both statements are ASCII, one observable verb each (`reports`, `refuses`), carry the words model and candidate profile, and pass `claim-lint` (188 and 189 bytes, `awk length`). Evidence is `core-tests`, `s0-replay`, `check-ledger` for both; each run's `claim-summary.txt` lists both as claim-checked PASS in the same run. The first `not_tested` line is the long caveat (hand-derived from public wiring, no hardware observation, and the three-source rows with fewer than three agreeing sources named with their own wording: the `$40-$7D` mirror, the bank-bit mask, size mirroring, size codes below `09H`; for SRAM rows 14 to 16 and blank-is-zero), followed by one line per limit class of D-12 (not G4-confirmed profiles, ExHiROM and over 4 MiB refused, no HiROM RAM, no runner/package/snapshot/WASI, SRAM outside `write_state`, snapshots refused, CRC-32C accidental-damage only, reset not modelled, scheduled mutant and fuzz rows not cited, the `$31` predicate with no decoy case, `sram.no-sram-regression` relying on fresh pages). The wording of the guest-sum limit says the guest also compares every cell.

## Lane windows (candidate 0b59018, tree clean, one at a time, at least 150 s apart, every start at 1-minute load below 6)

| Run | Real s | Mode | Load1 at start | Result |
|-----|-------:|------|---------------:|--------|
| 1 | 126.76 | idle | 3.53 | PASS 52/52, 52 controls |
| 2 | 128.15 | idle | 3.70 | PASS 52/52, 52 controls |
| 3 | 126.36 | idle | 3.06 | PASS 52/52, 52 controls |

Median 126.76 s against B12m 132.26 s: **-5.50 s**, target B12m + 6.0 s = 138.26 s met; slowest run 128.15 s against the 150 s ceiling. Row medians against B12m: core-tests 25 (26), core-mutants 72 (76), s0-replay 11 (10), check-ledger 7 (7), s0-source 4 (5), consumer-ctest 7 (8). No run discarded; the miss rule was not triggered; no ceiling, timeout or required row edited. The median below the baseline is inside the 36 s single-candidate spread and is not an improvement; the attributed additions of the phase total about 3.7 s (plans 12-02 to 12-05) and are the better estimate of cost. Loaded behaviour was not measured.

## Standalone results (loaded start, load 7.8)

Required sweep 61 s: `91 mutant(s) each detected by exactly its declared cases excluded=24`. Fuzz: default 18 s `FUZZ-OK`, snapshot 23 s `FUZZ-OK`, snapshot control 33 s `FAIL-REASON: fuzz.planted-oob`, default control 21 s after the fix (below). The three declared-unreached ids (`snes.mapping-profile-mismatch`, `snes.sram-type-mismatch`, `snapshot.sram-unsupported`) have REACH 0 in every run, as declared. The two Phase 12 sweeps were not rerun because `git diff --name-only 912ff01..HEAD -- c tests/core checks/core-mutants.sh checks/mutants-hirom.tsv checks/mutants-sram.tsv` is empty. core-tests: 249 cases (225 + 24).

## Exclusion clone and brief

Clone of Y `915bceecf4e84efc45be01f8aee41c1c68b769cd` at `/private/tmp/claude-501/-Users-USER-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify12.dRGxCZ/clone` (one commit `729ee44`); withheld bundle `.../xkq-verify12.dRGxCZ/withheld` (122 files); brief `.planning/phases/12-cartridge-and-region-breadth/12-VERIFIER-BRIEF.md`; inputs `.planning/phases/12-cartridge-and-region-breadth/12-VERIFICATION-INPUTS.md`. Assertions recorded in the brief: excluded paths absent (count 0), kept paths present, one commit, `cc65-toolchain.sh --verify` exit 0, and eleven probe commands passing in the clone before handover (core-tests 249 cases, s0-replay, check-ledger and the cheap gates). The verifier was NOT run.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] The default fuzz control exited 2 since plan 12-02**
- **Found during:** Task 2 (standalone fuzz runs).
- **Issue:** `fuzz-parsers.sh --control` printed `ENV: plant text found 2 times in c/core/sys.c`: `snes_validate_hirom` (plan 12-02) repeats the minimum-size guard line that the header plant edits, and `plant` requires exactly one occurrence. The row is scheduled and the preflight does not read plant texts, so no required run saw it.
- **Fix:** `plant_after` anchors the first header plant on the definition of `snes_validate_lorom` (the validator the fuzz driver reaches). The control now ends `FAIL-REASON: fuzz.planted-oob` with both plants aborting under AddressSanitizer; `bash32-compat`, `check-rights --history` clean.
- **Files modified:** checks/fuzz-parsers.sh
- **Commit:** b49c094

### Plan-text adjustments

- Task 2 says Y differs from X by `docs/checks.md` only; with the fuzz fix between them Y differs by `checks/fuzz-parsers.sh` and `docs/checks.md` (recorded in the docs section and the brief). The fuzz script is run by no required row, so the three windows stand for Y's required behaviour.
- The plan says "five existing ledger rows"; the ledger holds six s0 rows (the spec row and five images). The brief names all six.
- The two plan-named sweeps were not rerun (nothing they read changed); the plan permits this with a recorded statement.

No auth gate. CRT-01 and CRT-02 stay Pending (`requirements.mark-complete` not run).

## Notes for 12-08

- Owner items for the close: (a) optional PAL slice from two community sources (default stays stopped), (b) the Phase 11 WASM ask regenerated on a post-Phase-12 frozen hash (any old yes lapses). The standing local-lane approval lapses at the close of Phase 12.
- Possible follow-up: a preflight of the fuzz plant texts, so source drift fails before a full build (not added).
- The verifier output file is `.planning/phases/12-cartridge-and-region-breadth/12-INDEPENDENT-VERIFICATION.md` (Part A before the withheld bundle, Part B after). Any `c/`, `consumer/` or `include/` finding is a STOP item for the orchestrator.

## Threat Flags

None. No new network, auth or file surface; only claims, a check-script anchor and documents.

## Known Stubs

None.

## Self-Check: PASSED

Files found: claims/cart-hirom-001.claim, claims/cart-sram-001.claim, 12-VERIFIER-BRIEF.md, 12-VERIFICATION-INPUTS.md. Commits 5f173c9, 0b59018, b49c094, de0bb8a, 915bcee, 9ba3734 are ancestors of HEAD.
