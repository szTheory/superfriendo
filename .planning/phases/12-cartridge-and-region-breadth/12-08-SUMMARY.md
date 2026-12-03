---
phase: 12-cartridge-and-region-breadth
plan: "08"
subsystem: verification-close
tags: [verifier-triage, hirom, battery-sram, pal-stop, close]
requires: ["12-07"]
provides:
  - "12-VERIFIER-RESPONSE.md: every finding of the fresh-context verification dispositioned"
  - "CRT-01 and CRT-02 closed for the native part, narrowed, model-level"
  - "PAL stop record with the manual re-read against the recorded hash"
  - "12-HANDOFF.md with the two non-blocking owner items"
affects: [REQUIREMENTS, ROADMAP, PROJECT, STATE, m2-MILESTONE-AUDIT]
tech-stack:
  added: []
  patterns: ["verifier survivors become permanent test rows, scratch-table sweep as proof of kill"]
key-files:
  created:
    - .planning/phases/12-cartridge-and-region-breadth/12-VERIFIER-RESPONSE.md
    - .planning/phases/12-cartridge-and-region-breadth/12-HANDOFF.md
    - docs/decisions/phase12-pal-source-gate-2026-12-02.md
  modified:
    - tests/core/cart_cases.h
    - claims/cart-sram-001.claim
    - docs/claims-report.md
    - docs/checks.md
    - checks/lane-budget.tsv
    - .planning/REQUIREMENTS.md
    - .planning/ROADMAP.md
    - .planning/PROJECT.md
    - .planning/STATE.md
    - .planning/state.json
    - .planning/m2-MILESTONE-AUDIT.md
key-decisions:
  - "The three real verifier survivors (x-h-wram7f, x-h-7d-low, x-s-version) are killed by permanent test rows; not added to the 8-row scheduled tables (cap, DEV2-M8)"
  - "cart-sram-001 says the trace shows touched RAM cells; digests and snapshots do not carry the array"
  - "PAL manual negative re-read against the same PDF hash: the PAL stop stands, REG-01 stays v2"
requirements-completed: [CRT-01, CRT-02]
status: complete
commits: 8
plan_head_before: 6881093d57e7e89fbd64951dcb7716748796b454
plan_head_after: 9d92d9f92ffe91b8f957609a110496d271a80c5e
actuals:
  tokens: 30000
  tasks: 3
  commits: 8
metrics:
  duration: about 2h
  completed: 2026-12-03
---

# Phase 12 Plan 08: Verifier triage, PAL stop record and the native close

Every finding of the PASS WITH WARNINGS verification was dispositioned inside the allowed surface (tests, claims, docs); CRT-01 and CRT-02 closed for the native part only; PAL stays stopped with the manual's negative re-read against the recorded PDF hash.

## Outcome

- Verification file committed unedited first (`028f4d8`). `12-VERIFIER-RESPONSE.md` has a row for F-A1 to F-A10, F-B1, F-B2 and the verdict rows; "Stopped for core or consumer change" is empty (`git diff --name-only 915bcee..HEAD -- c consumer include` prints nothing).
- Tracer (F-A1): reproduced by planting the verifier's `x-h-wram7f` mutant in a scratch table, fixed by test rows, killed again by exactly the declared case.
- Tests (`0605b38`): `$7E:8000`, `$7F:8000`, `$7F:FFFF` WRAM reads, `$7D:0100` and `$FE:0100` ROM reads (hand-derived file offsets, alias audit), SRAM version-0 refusal. Scratch sweep: `core-mutants: 3 mutant(s) each detected by exactly its declared cases` (the three verifier survivors). core-tests 249 cases match; required sweep `91 mutant(s) ... excluded=24`; both Phase 12 tables `8 mutant(s) each detected by exactly its declared cases`.
- Wording (`2338fc5`): `cart-sram-001` and `docs/checks.md` (F-A3, F-A7, F-A8); claim-lint clean, claims report regenerated and `--check` passes.
- PAL (`11323c1`): PDF re-downloaded to scratch, sha256 equals the recorded value, pages 137, 60, 142 read; PAL appears only in the `$213F` figure; no 312, 313, 1364 or 21.28 in Book I. Decision record written with the reason verbatim and the limits of the re-read.
- Lane: the tree changed in tests and claims, so one run on clean `ff96ed9`: PASS 52/52, 52 controls, 132.97 s idle, load 5.54 at start; B12m 132.26 s (+0.71 s, inside +6.0 s), 150 s ceiling not raised. Single run: not a median; core-tests 27 s vs 25 (noise argued, worst case 5.7 s cumulative).
- Close (`c449405`): REQUIREMENTS rows carry the qualified text and pointers; ROADMAP Phase 12 `[x]` with the qualifier; PROJECT bullet, STATE and state.json (hand edit), audit addendum. Handoff (`9d92d9f`).

## Deviations from Plan

None in kind. Notes: the scratch survivor sweep used a throwaway table outside the repository (not a new registered mutant); the lane re-run was triggered by the changed test and claim files (plan rule), not by a ceiling concern. The gsd state handlers were not used; STATE.md and state.json were edited by hand (allowed).

## Known Stubs

None.

## Threat Flags

None.

## Self-Check: PASSED

Files present: 12-VERIFIER-RESPONSE.md, 12-HANDOFF.md, the PAL decision record, this summary. Commits present: 028f4d8, 0605b38, 2338fc5, 11323c1, ff96ed9, 8f388ee, c449405, 9d92d9f (`git merge-base --is-ancestor` against HEAD).
