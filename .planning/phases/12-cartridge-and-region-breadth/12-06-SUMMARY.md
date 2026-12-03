---
phase: 12-cartridge-and-region-breadth
plan: "06"
subsystem: mutation-evidence
tags: [mutants, hirom, sram, scheduled, declared-sets, dev2-m8]
requires:
  - phase: 12-05
    provides: sram.* and cart.* cases, SRAM guest, B12m = 132.26 s, running attributed total about 3.7 s
provides:
  - checks/mutants-hirom.tsv (8 rows plus none) and checks/mutants-sram.tsv (8 rows plus none) with hand-derived declared sets
  - scheduled rows core-mutants-hirom and core-mutants-sram with controls, inventory ids and dag rows
  - docs/checks.md "Phase 12 mutant tables" (row list, equivalent-mutant note, standalone timings, scheduling arithmetic)
affects: [12-07, 12-08]
tech-stack:
  added: []
  patterns:
    - "declared set derived by hand and committed before the sweep that includes the row; observed equals declared on the first run"
    - "tables that sweep every case: shared-code mutants are also killed by older cases and the declared set says so"
key-files:
  created:
    - checks/mutants-hirom.tsv
    - checks/mutants-sram.tsv
  modified:
    - checks/inventory.tsv
    - checks/inventory.ids
    - checks/dag.tsv
    - docs/checks.md
decisions:
  - "The hirom-31-accept row mutates the validator line `if (mode != 0x21u && mode != 0x31u) {`, not the predicate snes_header_looks_hirom named in the plan: the predicate only feeds the ambiguity test and no case has a $31 decoy, so a mutant there would survive. Recorded as a not_tested line."
  - "Scheduled timeout 30 s per row (measured standalone 7 s, about four times)."
metrics:
  completed: 2026-12-03
status: complete
plan_head_before: 912ff01ccefa555b3d75c4f6b83107d2071c5858
plan_head_after: a1fe4e728ff1f10d2d2ce370647af20e099874e3
actuals:
  tokens: 40000
  tasks: 3
  commits: 3
---

# Phase 12 Plan 06: HiROM and SRAM mutant tables Summary

Sixteen single-line mutants of the HiROM and battery SRAM code, in two tables with hand-derived declared sets, each detected by exactly its declared cases on the first run, registered as scheduled rows that no claim cites.

(The summary commit follows the three commits counted in `commits:`.)

## Commits

| Hash | Message | What |
|------|---------|------|
| 364b39b | test(12-06): tracer rows hirom-bank-shift and sram-bank-bound with hand-derived sets, before any sweep | two tables, one row plus `none` each, derivation in the message and table headers |
| ab9df10 | test(12-06): remaining 7 rows of each mutant table, hand-derived sets committed before the full sweeps | 16 rows, all derivations |
| a1fe4e7 | chore(12-06): scheduled rows core-mutants-hirom and core-mutants-sram, ids, dag rows and the Phase 12 mutant tables record | inventory, ids, dag, docs |

## Sweep results (local, clean tree, `mode=idle`, load1 at start 2.9 to 3.6)

| Run | Candidate | Wall | Result |
|-----|-----------|-----:|--------|
| tracer HiROM, 1 row | 364b39b | 6 s | detected, set equals declared |
| tracer SRAM, 1 row | 364b39b | 6 s | detected, set equals declared |
| full HiROM, 8 rows | ab9df10 | 7 s | `8 mutant(s) each detected by exactly its declared cases` |
| full SRAM, 8 rows | ab9df10 | 7 s | `8 mutant(s) each detected by exactly its declared cases` |
| control HiROM / SRAM | ab9df10 | a few s each | `MUTANT none survived`, `FAIL-REASON: mutants.survived`, preflight control rejected the corrupted row |

Observed set differed from declared for no row. No set was corrected after a sweep. Declared sets: hirom-bank-shift and hirom-selector 7 cases each; hirom-bank-mask 1 (`cart.hirom-peek-table`); hirom-header-offset 12; hirom-31-accept, exhirom-accept, ambiguity-drop 1 each (`cart.hirom-validate-accept`); profile-mismatch-drop 2; sram-bank-bound 4; sram-index-mask 5; sram-write-dropped 7; sram-f0-alias 5; sram-size-shift 10; sram-type-mismatch 1; sram-import-size 1; sram-zero-fill 2 (`cart.power-on-cart-fields`, `sram.zero-fill-reload`).

The required table `checks/mutants.tsv` is byte-identical to `753297c` and `core-mutants.sh` is unchanged; no case, code or fixture changed, so the required 91-mutant sweep was not rerun (nothing it depends on moved). `git diff --name-only 912ff01..HEAD` lists only the six files of the plan frontmatter and the `inventory.tsv` diff adds exactly the two scheduled rows.

## Deviations from Plan

### Plan-text adjustments

- **hirom-31-accept moved to the validator line.** The plan named the predicate's mode set; that predicate is only used by the ambiguity test and no case builds a `$31` decoy, so the mutant would survive. The row mutates `if (mode != 0x21u && mode != 0x31u) {` in `snes_validate_hirom` (killed by `cart.hirom-validate-accept` only). The untested predicate `$31` is a `not_tested` line in docs/checks.md.
- **Case list.** The registered list has `cart.hirom-twin-diff` and no `cart.hirom-validate-refuse`; the derivations use the real list. The `hirom-header-offset` row therefore also names `cart.hirom-twin-diff`.
- Three rows use two non-overlapping substrings of one line (bank shift and bank mask on the HiROM index line; bank bound and `$F0` alias on the window line), each substring occurring once.

No auto-fix, no auth gate, no production or case file edited.

## Notes

- `ambiguity-drop` makes `cart.hirom-validate-accept` pass a NULL id to `strcmp`, so that case ends in a segmentation fault instead of a message: still a detection (counted as failing), but a case that dies without a message under a defect. A later case edit could guard it; not done here (no case edits in this plan, required lane unchanged).
- Source status: SRAM placement, mirror and mask rows (rows 14, 15, 17 of docs/cart-map-sources.md) are model convention; their mutants are declared anyway (standing ruling). The HiROM bank and offset formula follows rows 8 to 13.
- A kill proves only detection of one substitution, not coverage and not a hardware claim; neither scheduled row is cited by a claim.

## Notes for 12-07

- Claim and docs text: repeat that the two mutant sweeps are scheduled, standalone, not required and not cited (E2); the `not_tested` additions are the `$31` predicate (no decoy case), `sram.no-sram-regression` relying on fresh pages for zero-fill, and the NULL-`strcmp` behaviour of `cart.hirom-validate-accept` under the ambiguity mutant.
- Lane accounting: plan 12-06 adds 0 s to the required lane; the running total of attributed additions stays about 3.7 s of the +6.0 s target (B12m + 6.0 = 138.26 s, reserve about 2.3 s). The phase-close median belongs to 12-07; ceilings 150 s idle and 240 s loaded unchanged.
- Build output directories `build/mut12-*` are scratch (gitignored under `build/`).
- CRT-01 and CRT-02 stay Pending (`requirements.mark-complete` not run). No scheduled lane, WASM, hosted, throughput, push, tag or sibling action; G4 profile, G6, G7, G10, G11 untouched; no toolchain pin or dependency.

## Threat Flags

None. No new network, auth or file surface; the sweeps write only disposable temp copies under `build/`. T-12-22 (derivation committed first, corrections named), T-12-23 (array-size mask on every SRAM index, no OOB mutant) and T-12-24 (rows scheduled, not cited) hold as written.

## Known Stubs

None.

## Self-Check: PASSED

Files found: checks/mutants-hirom.tsv, checks/mutants-sram.tsv, checks/inventory.tsv rows `core-mutants-hirom` and `core-mutants-sram`, docs/checks.md section "Phase 12 mutant tables". Commits 364b39b, ab9df10, a1fe4e7 are ancestors of HEAD.
