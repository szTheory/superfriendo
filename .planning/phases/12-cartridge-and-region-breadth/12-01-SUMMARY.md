---
phase: 12-cartridge-and-region-breadth
plan: "01"
subsystem: evidence-harness
tags: [governance, mutant-harness, registry, three-source-record, lane-baseline]
requires:
  - phase: 11-09
    provides: B12 = 140.10 s (one idle run of the Phase 11 close), 91 mutants plus none, claim and inventory tooling
provides:
  - docs/decisions/phase2-deviations.md DEV2-M8 (committed alone and first, text of 12-CONTEXT decision 11)
  - docs/identifiers.tsv five rows (s0_hirom_machine_profile_id, s0_sram_machine_profile_id, sram_magic, sram_ext, sram_format), committed alone before any use
  - checks/core-mutants.sh --table, --expect, --id, --exclude-prefix, --param-control; mutants.count, mutants.control-missing, mutants.id-unknown, mutants.excluded-declared refusals
  - required core-mutants inventory row and its control pass --exclude-prefix cart.,sram.
  - checks/fuzz-parsers.sh --preflight and --preflight-control
  - docs/cart-map-sources.md three-source row-by-row record (17 rows, no DISAGREE)
  - lane-budget row 12-01 and the Phase 12 baseline B12m = 132.26 s
affects: [12-02, 12-03, 12-04, 12-05, 12-06, 12-07, 12-08]
tech-stack:
  added: []
  patterns:
    - "mutant tables are swept by --table T --expect N --id ROW; a table's exact count, none row and control are checked by preflight before any build"
    - "the required sweep excludes cart.* and sram.* cases so its 91 declared sets are unchanged by construction"
key-files:
  created:
    - docs/cart-map-sources.md
  modified:
    - docs/decisions/phase2-deviations.md
    - docs/identifiers.tsv
    - checks/core-mutants.sh
    - checks/fuzz-parsers.sh
    - checks/inventory.tsv
    - checks/lane-budget.tsv
    - docs/checks.md
decisions:
  - "DEV2-M8: required table stays 91 plus none; two separate tables of at most 8 rows (hirom, sram) with own counts and none controls"
  - "Row 2 of the source record (HiROM $40-$7D mirror) is two-source, not DISAGREE: the manual's Mode 21 figure is silent on it, which is read as silence, not contradiction (flagged for the orchestrator)"
  - "B12m = 132.26 s from three idle runs (168.75, 132.26, 132.12); the first idle run exceeded the idle ceiling for a contention reason and stays in the median"
metrics:
  completed: 2026-12-02
status: complete
plan_head_before: 8edb75a1a5bd6a11679fb585844e3b2ebe100c86
plan_head_after: 5924e6c41c30cb624255ef9e5d2f354bbd08a15e
actuals:
  tokens: 110000
  tasks: 3
  commits: 7
---

# Phase 12 Plan 01: Governance, mutant harness, three-source record and lane baseline Summary

DEV2-M8 and the five registry rows were committed first and alone, `checks/core-mutants.sh` can now sweep separate mutant tables under an exact count with a prefix exclusion that keeps the required 91-mutant sweep unchanged by construction, `docs/cart-map-sources.md` records the manual, fullsnes and SNESdev wiki agreement row by row, and three idle required-lane runs give the baseline B12m = 132.26 s.

(The summary commit and the planning-state commit follow the seven task commits counted in `commits:`.)

## Commits

| Hash | Message | What |
|------|---------|------|
| 50b6f89 | docs(12-01): DEV2-M8 ruling precedes every Phase 12 table row and sweep | ruling alone, first |
| 4f7ebc7 | docs(12-01): registry rows for the HiROM and SRAM profiles and the battery file format | five rows alone; check-names passes |
| da64709 | feat(12-01): core-mutants.sh --table, --expect and --id with a forwarded preflight control | tracer |
| 794d432 | feat(12-01): --exclude-prefix, --param-control, fuzz-parsers --preflight with controls | harness completion, inventory row, docs/checks.md subsection |
| cf126f7 | docs(12-01): three-source cartridge map record (manual, fullsnes, SNESdev) | docs/cart-map-sources.md alone |
| 476e529 | chore(12-01): lane-budget row 12-01 at 150 240 (Phase 12 comment line) | candidate X of the baseline |
| 5924e6c | docs(12-01): Phase 12 local lane windows, B12m = 132.26 s (three idle runs) | lane table and B12m |

## What was verified

- Order: `git log -S'DEV2-M8'` oldest of the phase is 50b6f89, then 4f7ebc7 for the registry rows, then the harness commits.
- Tracer (da64709): temp table `none` plus `bus-alias-ppu1-cpu` copied verbatim; declared set re-derived by hand from `case_merge` (ppu1 latch 0x11, cpu latch 0x3C; the mutant returns the cpu
  latch for a PPU1 source so the third merge check expecting 0x11 fails, the first still passes because 0x3C & 0x10 = 0x10): `MUTANT bus-alias-ppu1-cpu detected failing=bus.merge`, 6 s. `--expect 2`
  printed `FAIL-REASON: mutants.count` and built nothing; `--id nosuch` printed `mutants.id-unknown` (exit 2); `--control` on the one-row table printed the forwarded control line and then
  `MUTANT none survived` / `mutants.survived`.
- `--param-control` (0.4 s, no build): count-mismatch, none-missing, exclude-count (`excluded=5`, equal to `grep -c '^apu\.' checks/core-tests.expected`), exclude-zero, excluded-declared,
  control-forward (real `--id` passes), id-unknown. A negative check of the control itself: a copy of the script without the `--expect` forwarding makes `--param-control` end `mutants.param-control control-forward`.
- `--control --exclude-prefix cart.,sram.`: exit 1, `MUTANT none survived`, `mutants.survived`, `excluded=0`, 9 s (loaded). Unmodified default sweep: `91 mutant(s) each detected by exactly its declared cases`, 84 s (loaded).
- `fuzz-parsers.sh --preflight` exit 0; `--preflight-control` drops every driver row of `snes.header-ambiguous` from a temp copy and gets `fuzz.allowlist-drift`.
- check-rights --history clean (`RIGHTS clean files=705 blobs=1752`), inventory-lint, bash32-compat, check-names, claim-lint, claims-report --check, lane-accounting all pass.

## Lane record (candidate 476e529, clean tree)

| Run | Real s | Load1 at start | Label | Note |
|-----|-------:|---------------:|-------|------|
| attempt 1 | 223.14 | 11.19 | loaded, discarded | back to back start; PASS |
| attempt 2 | 246.01 | 17.69 | loaded, discarded | PASS, over the loaded ceiling by 6.01 s |
| attempt 3 | 240.57 | 16.09 | loaded, discarded | PASS, over the loaded ceiling by 0.57 s |
| idle 1 | 168.75 | 5.90 | idle | PASS; over the idle ceiling by 18.75 s |
| idle 2 | 132.26 | 5.47 | idle | PASS |
| idle 3 | 132.12 | 5.71 | idle | PASS |

B12m = 132.26 s (median of the idle runs); row medians core-tests 26, core-mutants 76, s0-replay 10, check-ledger 7, s0-source 5, consumer-ctest 8. Phase target B12m + 6.0 s = 138.26 s.
The owner's machine was in use (a game, indexing) throughout; idle 1 saw the load rise from 5.9 to 10.9 and every slow row slower, user seconds 732 against 570 and 557, so the cause read from row timings is
contention. This plan adds no lane cost (`excluded=0`). No ceiling, timeout or row was edited. Running total of required additions: 0.0 s of the +6 s phase target (cap of this plan 0.5 s).

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Survival control died on a table without vector mutants**
- **Found during:** Task 1 (control on the one-row table)
- **Issue:** `HAS_VECTOR_MUTANT` was set only when a row declared real `mini`/`sample` opcodes, so for a table whose rows declare only `core=` sets the shared vector objects were never built and the `none` control (which declares `mini=-;sample=-`) died `mutants.not-applied ... linked vector runner did not build`. The default table never showed it because other rows set the flag. Plans 12-06's two tables would have hit it.
- **Fix:** the preflight sets the flag when the control runs the `none` row (`[ "$id" != none ] || [ "$CONTROL" != 1 ] || HAS_VECTOR_MUTANT=1`). Default behaviour is unchanged.
- **Files modified:** checks/core-mutants.sh
- **Commit:** da64709

**2. [Rule 1 - Plan text] The fuzz preflight control drops every driver row of the id, not one**
- **Issue:** `snes.header-ambiguous` has a row in both HDR_IDS and FAC_IDS of `tests/fuzz/xkq_fuzz.c`; dropping one row leaves the id in the sorted-unique allowlist and no drift appears.
- **Fix:** the control removes both rows (the driver then lacks the id) and requires `fuzz.allowlist-drift`.
- **Files modified:** checks/fuzz-parsers.sh
- **Commit:** 794d432

**3. [Plan scope] Task 1 also carries `mutants.count` and `mutants.control-missing`**
- **Reason:** the tracer's `--expect 2` refusal needs the `mutants.count` message; the two refusals were split out of the old single message in the same commit. The old message remains for malformed tables, so every message the default table could produce is unchanged.

### Judgement calls to review

- **Source record row 2 (HiROM `$40-$7D` mirror of `$C0-$FD`)** is recorded `two-source`, not `DISAGREE`. The manual's Mode 21 figure draws program ROM only in `$C0-$FF` and says nothing about `$40-$7D`; fullsnes and the wiki (which cites fullsnes) state the mirror. The executor read this as silence, not contradiction, and continued. If the orchestrator reads the figure as "`$40-$7D` is empty", row 2 becomes a stop (options in the file: drop the `$40-$7D` rows from the guest and claims, or keep them as a convention labelled community-sourced).
- **Row 11b/11c nuance:** the manual's ROM-size table starts at `09H` and its RAM-size table has no entries for `02`/`04`; the 128 KiB fixtures use `$FFD7 = 7`, so those codes carry `not_tested` wording (record rows 11b and 11c).

## Notes for the next plan (12-02)

- Source-record verdicts that 12-02/12-03 must respect: header, map byte (`$21`/`$31`), `$C0-$FF` linear view, `$00-$3F`/`$80-$BF:$8000-$FFFF` upper half, WRAM and system area agree across all sources; `$40-$7D` mirror and bank-bit masking are weaker (rows 2, 7a, 7b).
- The mutant tables of plan 12-06 can reuse `--table/--expect/--id`; their `none` row must be `core=-;mini=-;sample=-` and no declared set may name a `cart.*`/`sram.*` case when swept with the required exclusion (the two new tables sweep every case).
- Preflight for any later plan that adds refusal literals: `checks/fuzz-parsers.sh --preflight` and `--preflight-control`, no fuzz build.
- Baseline to judge additions against: B12m 132.26 s with row medians above; the same candidate has varied by 36 s, so measure standalone first and compare per-row medians.
- No scheduled lane, WASM, hosted, throughput, push or sibling-repository action was taken; G6, G7, G10, G11 untouched.

## Threat Flags

None.

## Known Stubs

None.

## Self-Check: PASSED

- docs/cart-map-sources.md, docs/checks.md "Phase 12 mutant harness" and "Phase 12 local lane windows", and the 12-01 row of checks/lane-budget.tsv exist.
- Commits 50b6f89, 4f7ebc7, da64709, 794d432, cf126f7, 476e529, 5924e6c are ancestors of HEAD.
