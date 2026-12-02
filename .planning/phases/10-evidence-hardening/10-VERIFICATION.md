---
phase: 10-evidence-hardening
verified: 2026-12-02T21:00:00Z
status: passed
score: 4/4 must-haves verified
covered_files:
  - ".planning/phases/10-evidence-hardening/10-01-PLAN.md"
  - ".planning/phases/10-evidence-hardening/10-01-SUMMARY.md"
  - ".planning/phases/10-evidence-hardening/10-02-PLAN.md"
  - ".planning/phases/10-evidence-hardening/10-02-SUMMARY.md"
  - ".planning/phases/10-evidence-hardening/10-03-PLAN.md"
  - ".planning/phases/10-evidence-hardening/10-03-SUMMARY.md"
  - ".planning/phases/10-evidence-hardening/10-04-PLAN.md"
  - ".planning/phases/10-evidence-hardening/10-04-SUMMARY.md"
  - ".planning/phases/10-evidence-hardening/10-05-PLAN.md"
  - ".planning/phases/10-evidence-hardening/10-05-SUMMARY.md"
  - "checks/claims-report.sh"
  - "checks/fuzz-parsers.sh"
  - "checks/inventory.tsv"
  - "checks/mutants.tsv"
  - "claims/RUNGS.md"
  - "docs/claims-report.md"
  - "tests/fuzz/xkq_fuzz.c"
covered_digest: "v4:sha256:c670e65fb1b41bc344922ad5a3d2a1662afd06fb2ae8a13116d006819e469dcf"
behavior_unverified: 0
overrides_applied: 0
---

# Phase 10: Evidence Hardening Verification Report

**Phase Goal:** The evidence already collected for Phases 1-9 becomes harder to fool: parsers are fuzzed in a scheduled lane, claims are listed by a generated report, Phase 8-9 core code has registered mutants, and a fresh-context verifier re-checks Phases 8 and 9.
**Verified:** 2026-12-02 (tree at 0ecd452, clean)
**Status:** passed (with warnings that are declared in claims, not hidden)
**Re-verification:** No, initial verification

## Observable Truths

| # | Truth (ROADMAP SC) | Status | Evidence |
|---|--------------------|--------|----------|
| 1 | Scheduled fuzz row covers ROM header, replay and snapshot parsers (snapshot not_tested until Phase 11) with a planted-defect control; no new dependency or toolchain pin | VERIFIED | `checks/inventory.tsv` line 70: `fuzz-recording-parser  scheduled  L0  checks/fuzz-parsers.sh  160  ... --control  fuzz.planted-oob`. Line 71: `fuzz-snapshot-parser  planned ... not_tested until Phase 11` (no snapshot symbol exists). Ran `checks/fuzz-parsers.sh` here: `FUZZ-OK` for rec (300000 iters, 11027 accepted / 288973 refused), header (60000), facade (8000), wall 19 s. Driver is `tests/fuzz/xkq_fuzz.c` only; no new dependency or pin. The independent verifier ran `--control` (exit 1, `fuzz.planted-oob`, rec plant died after 20 inputs, header plant after 9) and 10-05 added a reach-gate control. |
| 2 | A generated claims report reproduces from claim files and fails when it drifts | VERIFIED | `checks/inventory.tsv` line 61 required row `claims-report` with control `claims.report-drift`. Ran `checks/claims-report.sh --check` here: `13 claim sections match a fresh generation and cover every claim file`, exit 0. The verifier ran four drift probes (deleted not_tested line, flipped rung, deleted report line, altered line) and all were rejected with `claims.report-drift` or `claims.report-uncovered`. |
| 3 | Mutants cover Phase 8-9 core code including `sys-m7-floor-trunc`, each killed by exactly its declared cases; DEV2-M6 ruling on the mutant cap recorded | VERIFIED | `checks/mutants.tsv` has 80 non-comment lines = 77 mutants + `none` control (+ header); preflight run here: `77 mutants, 1 survival control; source edits and expected cases verified`. `sys-m7-floor-trunc` at line 320 declares `core=ppu.m7-floor-neg`. Full run `core-mutants: 77 mutant(s) each detected by exactly their declared cases` by the verifier (exit 0), in the 10-05 lane (49/49) and in my own full standalone run (exit 0, 77 mutants). DEV2-M6 ruling recorded in `docs/checks.md` (lines 956, 1063; cap 80, 77 used). |
| 4 | Fresh-context independent verifier covered Phases 8 and 9 (INDEPENDENT-VERIFICATION file) and the decision index records that L4 means replay reproducibility only | VERIFIED | `10-INDEPENDENT-VERIFICATION.md` exists (26.9 KB, committed unedited in 1759300, verdict "passed, with warnings", 32 own mutants, probes of scripts, claims, fuzz). `10-VERIFIER-RESPONSE.md` dispositions every finding (W1-W4, I1-I8). `.planning/PROJECT.md` line 167 Key Decisions row "L4 means replay reproducibility only" and `claims/RUNGS.md` line 30. |

**Score:** 4/4 truths verified (0 present, behavior-unverified).

## Required Artifacts / Key Links

| Artifact | Status | Details |
|----------|--------|---------|
| `tests/fuzz/xkq_fuzz.c`, `checks/fuzz-parsers.sh` | VERIFIED, wired | Row in inventory (scheduled, timeout 160), allowlist drift preflight fails closed (verifier probe S6) |
| `checks/claims-report.sh`, `docs/claims-report.md` | VERIFIED, wired | Required row; `--check` passes at HEAD |
| `checks/mutants.tsv` (77 mutants) | VERIFIED, wired | Read by `checks/core-mutants.sh`, a required row |
| `10-INDEPENDENT-VERIFICATION.md`, `10-VERIFIER-RESPONSE.md` | VERIFIED | Present, dispositioned |
| `claims/RUNGS.md` L4 note, PROJECT.md decision row | VERIFIED | Wording matches SC4 |

## Behavioral Spot-Checks

| Behavior | Command | Result | Status |
|----------|---------|--------|--------|
| Parser fuzz clean run | `checks/fuzz-parsers.sh` | 3 x FUZZ-OK, 19 s | PASS |
| Claims report reproduces | `checks/claims-report.sh --check` | exit 0, 13 sections | PASS |
| Claim lint / inventory lint | `checks/claim-lint.sh`, `checks/inventory-lint.sh` | exit 0 / ok | PASS |
| Mutant sweep | `checks/core-mutants.sh` | `77 mutant(s) each detected by exactly their declared cases`, rc 0 | PASS |
| Source untouched since the verifier's frozen candidate | `git diff --stat cfb58c4 HEAD -- c consumer include` | empty | PASS |
| Required lane (not re-run; read from 10-05 response) | `scripts/lane-budget.sh --plan 10-05` on 771c2c3 | PASS 49/49, 49 controls, 102.82 s, load 5.21 (idle ceiling 150 s) | READ, not reproduced here |

## Requirements Coverage

| Requirement | Status | Evidence |
|-------------|--------|----------|
| HRD-02 | SATISFIED | SC1; snapshot target declared planned/not_tested |
| HRD-03 | SATISFIED | SC2 |
| HRD-04 | SATISFIED | SC3 |
| HRD-05 | SATISFIED | SC4 |

No orphaned requirements (ROADMAP lists exactly HRD-02..05).

## Anti-Patterns

No TBD/FIXME/XXX debt markers introduced in the files reviewed (`claim-lint` and `inventory-lint` clean). The two failed lane attempts during 10-05 (tree changed under the run; over-long claim statement) were real defects, were fixed and are recorded in the response.

## Warnings (non-blocking, all declared)

1. The mutant set is narrower than its wording in places: other floor-rounding variants (`+128`, `+254`), `py > 1023`, the vertical centre sign, BG3 colour-math enable, mode-7 TM bit 1 and the mode-7 sub-screen TSW gate survive hand-written cases. They are declared as `not_tested` lines in `claims/ppu-model-001.claim`; the DEV2-M6 headroom (77 of 80) was deliberately left unspent. The claim for the floor rule now says it distinguishes floor from truncation at fractional parts 0 and one half only.
2. Fuzzing is seeded and not coverage guided: a clean run proves only that N seeded inputs survived. A rare equality-gated bug (verifier probe S5) is not found.
3. Independence is context freshness only: same model family, single-commit clone, so the history rights scan was not an independent review. Phase 8 items 1, 2 and 4 (WASM window, retained scheduled log, full 256,000 run) were read, not reproduced, by the verifier.
4. Lane-budget rows hold ceilings only; measured values sit beside them in `docs/checks.md`.
5. The claims-report enumerator is shared between the drift and coverage passes; a claim file outside the enumerated pattern is a review item.
6. This verification did not re-run the full required lane; it relies on the 771c2c3 lane record (49/49) and re-ran only the cheap rows listed above. `c/`, `consumer/` and `include/` are unchanged since the verifier's candidate.

## Human Verification Required

None. No new gate was hit: no toolchain pin, third-party fixture, push, tag, hosted run or WASM window was used.

## Gaps Summary

None. All four success criteria hold in the tree and the warnings above are recorded in claims or `docs/checks.md` rather than hidden.

---

_Verified: 2026-12-02_
_Verifier: Claude (gsd-verifier)_
