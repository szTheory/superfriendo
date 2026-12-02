---
phase: 11-save-states-and-trace-tooling
plan: "04"
subsystem: evidence
tags: [mutants, snapshot, core-mutants, DEV2-M7, declared-sets]
requires:
  - phase: 11-03
    provides: snapshot cases of 11-01/11-02 (the killers), running lane total 8 s idle
provides:
  - DEV2-M7 in docs/decisions/phase2-deviations.md (named ceiling 91, exact counts 89 then 91), committed alone before any row
  - twelve snapshot mutant rows in checks/mutants.tsv, each detected by exactly its hand-derived set on the first sweep
  - EXPECT_MUTANTS 89 (checks/core-mutants.sh), 89 mutants plus none (90 rows)
  - docs/checks.md "Phase 11 snapshot mutants" record, lane window record, lane-budget row 11-04
affects: [11-06, 11-08]
tech-stack:
  added: []
  patterns:
    - "ruling first, tracer row second (count 78), remaining rows with declared sets committed before the sweep (count 89)"
    - "operand facts that cannot be read off the case source come from a scratch probe printing machine fields and an independent python replay of the xorshift stream, never from a mutant run"
key-files:
  created: []
  modified:
    - docs/decisions/phase2-deviations.md
    - checks/mutants.tsv
    - checks/core-mutants.sh
    - checks/lane-budget.tsv
    - docs/checks.md
decisions:
  - "Twelve rows, one per class: version, trailer CRC, payload length, profile, content CRC, input count commit, pending-frame commit, INIDISP commit, v_counter bound, writer value (dma_bytes_total), trace_count reset, write-side fault refusal"
  - "The writer row mutates c/core/sys.c (the S0 extension writer); it is killed by a pre-existing case, s0.dma-stall, in addition to two snap cases"
  - "No new case was needed: every class had a killing case, so no gap was found and tests/ is untouched"
  - "The lane's first 11-04 run (139.24 s, contended) is recorded but not used for attribution; the re-measure at load 5.67 is the record"
metrics:
  completed: 2026-12-02
status: complete
plan_head_before: ca62e05d99ca0c4fe11825c268d9756b086d7360
plan_head_after: 96dfec40c8ea185b231b9e681fc8cf3a7831684c
actuals:
  tokens: 7500
  tasks: 3
  commits: 5
---

# Phase 11 Plan 04: Snapshot mutants under DEV2-M7 Summary

The snapshot code is now covered by twelve single-line mutants, each detected by exactly the case set derived by hand before the sweep (all twelve matched on the first sweep, no correction, no equivalent row), under a ruling committed first; the sweep reports 89 mutants plus `none`, the `--control` run reports survival, and the required lane passes 50/50 in 113.87 s idle.

## What was built

- **DEV2-M7 first (e3082d7, alone):** one line after DEV2-M6 (DEV2-M6 untouched): named ceiling 91 (77 plus K = 14), exact count 89 after this plan and 91 after 11-06, named ceiling and `EXPECT_MUTANTS` change together, no automatic time gate (lane-budget row is the time control), the measured baseline (77 mutants on `ca62e05`: 48 s at load 2.30 at start), and the statement that diff-tool and runner trace-writer mutants are outside `c/**`.
- **Tracer (5f35198):** `snap-version-ignored` (class 1), declared `snap.refusal-leaves-state`, `EXPECT_MUTANTS` 78; sweep 61 s at load 5.29, observed set equal.
- **Eleven rows (1f2e0f1, committed before their sweep):** `snap-crc-skipped` {header-canonical, refusal-leaves-state, roundtrip-tracer}; `snap-payload-len-larger` {refusal-leaves-state}; `snap-profile-first-byte` {header-canonical}; `snap-content-crc-removed` {refusal-leaves-state}; `snap-restore-input-count-zero` {capture-queued-audible}; `snap-restore-pending-frame-zero` {write-read-write}; `snap-restore-inidisp-zero` {capture-midframe, header-canonical, read-write-identity, write-read-write}; `snap-dsp-vcounter-bound` {field-ranges}; `snap-write-dma-bytes-total-zero` (c/core/sys.c) {s0.dma-stall, layout-sum, read-write-identity}; `snap-reset-trace-count-skipped` {restore-used-machine, used-machine-poison}; `snap-write-fault-refusal-removed` {fault-refused}. The table header carries class, mechanism, set and non-equivalence argument per row.
- **Sweep and control:** 89 mutants, 66 s at load 6.40 at start; `--control` prints `MUTANT none survived` and `FAIL-REASON: mutants.survived` (exit 1, 8 s).
- **Record (6ac8279, 96dfec4):** `docs/checks.md` "Phase 11 snapshot mutants" (table of rows, sweep records, what kills prove and do not), the lane window record and the running total; `checks/lane-budget.tsv` row `11-04 150 240`.

## Derivation notes (the part that was not obvious)

- **Operand facts by probe, not by sweep.** The machine state at each capture point (INIDISP 15 / 15 / 128 at the three pass-guest points, pending_frame 1 only after the frame-boundary loop in `snap.write-read-write`, input_count 3 only in `snap.capture-queued-audible`, DSP counter non-zero wherever samples exist) came from a scratch case in a disposable copy (`build/m4/probe`, not committed) that prints fields. The random payload of `snap.read-write-identity` was replayed independently in python (xorshift64, 528408 draws, then one draw per range element): `snes_pending_frame` = 0 and `snes_ppu_inidisp` = 143. That 0 is why the pending-frame row is killed by `snap.write-read-write` alone, and the 143 is why the INIDISP row also fails the identity case.
- **A pre-existing case kills the writer row.** `s0.dma-stall` reads the serialized u64 before the audio block (the DMA byte total, 4 after the transfer); a writer that emits 0 fails it. Found by grepping the old cases for serialized-offset reads before declaring the set; the first thought (two snap cases) would have been a mismatch.
- **The 77 earlier rows needed no re-derivation.** No case was added in this plan and the baseline sweep with all snap cases of 11-01..11-03 had every old row detected by exactly its declared set; only snap cases call read_state or snapshot_restore, so a snap.inc row cannot change an old row's set.

## Lane record

| Item | Value |
|------|-------|
| Standalone sweeps (load at start) | 77 mutants 48 s (2.30) at ca62e05; 78 mutants 61 s (5.29) at 5f35198; 89 mutants 66 s (6.40) at 1f2e0f1 |
| First lane run, candidate 6ac8279 clean (contended) | `BUDGET plan=11-04 real=139.24 load1=7.65 ncpu=18 mode=idle ceiling=150 verdict=ok`; core-mutants 76, check-rights 32, core-tests 26, poison-differential 26, identity-determinism 17, snapshot-roundtrip 13 (unchanged rows doubled; load rose to 12.1 during the run); recorded, not attributed |
| Re-measure (same candidate, `build/check-aside-11-04-run1`) | PASS 50/50 required, 50 controls, run 20261202T224744Z-47043; `BUDGET plan=11-04 real=113.87 load1=5.67 ncpu=18 mode=idle ceiling=150 verdict=ok`; core-mutants 65, check-rights 27, core-tests 23, checker-selftest 14, poison-differential 14, snapshot-roundtrip 7 |
| Against B0 (102.82 s idle; core-mutants 61, core-tests 20) | core-mutants +4, core-tests +3, snapshot-roundtrip +7 (11-03) |
| Plan 11-04 alone | about +7 s on core-mutants (58 to 65) and -1 on core-tests against the 11-03 figures; no new row |
| RUNNING TOTAL after 11-04 | 14 s of 40 s idle measured; conservative upper bound 31 s (loaded 11-02 core-tests +9, contended 11-04 core-mutants +15, snapshot-roundtrip +7) |

No ceiling, timeout or job bound was edited; the 75 s line for the in-lane sweep was exceeded only in the contended run (76 s): three slowest rows core-mutants, check-rights, core-tests; the critical path is the sweep (89 mutants at 8 jobs, per-mutant rebuild because the `c/core/sys.c` rows keep `REUSE_TEST_OBJECTS=0`). The fix, if the idle figure ever crosses the line, would be a separate gap-closure plan (in-process batch runner or a job-cap decision, owner-level, DEV2-M6).

## Deviations from Plan

None - plan executed as written. Notes: the plan's preferred example of a class 8 row was an APU field (DSP counter); a PPU register (INIDISP) was chosen because its kill set is crisp and stream relevant, and the APU-side commit rows are stated as not tested rather than registered (K is spent on the writer, bound and refusal classes). The content SIZE compare is not mutated because no case restores into a machine with a different image size (a mutant would have been equivalent; no case was added since the plan only requires one row per class).

## Not tested (stated)

Content SIZE compare, header length compare, restore-side `fault` and `pins_emx` refusals, the `pad0` accepted set, any APU-side restore commit, deleted validation rules other than the one range bound, the runner capture/resume code (outside `c/**`; guarded by the controls of `snapshot-roundtrip`). A mutant kill proves that the cases detect that single-line substitution only: not coverage, not hardware, accuracy or compatibility.

## Known Stubs

None.

## Threat Flags

None. T-11-13 (declared sets copied from observed output) mitigated: sets committed before the sweep (1f2e0f1 precedes the sweep record), derivations in the table header; T-11-14 (wrong-reason kill) mitigated: value and guard substitutions only, each row names the asserted value that differs; T-11-15 mitigated: DEV2-M7 first with the exact counts, preflight enforces `EXPECT_MUTANTS`.

## Notes for 11-05 and later

- **11-06 (trace):** DEV2-M7 already names the final exact count 91 (two trace-read rows); change `EXPECT_MUTANTS` to 91 together with the rows and do not exceed the named ceiling. The rows go in the same file; new trace-read cases will run under all 89 mutants (about 0.7 s of sweep wall per case at 8 jobs), so any new core case should be counted against the budget.
- **Budget:** 14 s idle used of 40 s (31 s conservative); 11-05, 11-06, 11-07, 11-08 share the remaining 9 to 26 s. Measure first, and use the fallback (row to scheduled) before the conservative total passes 40 s. Idle lane time is load sensitive: the same candidate measured 139 s at load 7.65 and 114 s at load 5.67, so re-measure under load 6 or below.
- **For 11-08:** the sweep claims only single-line substitution kills; cite the table in `docs/checks.md`, not coverage.
- Scratch probe: `build/m4/probe` (ignored) prints machine fields at the capture points; `snap_cases.h` in the repository is untouched.

## Self-Check: PASSED

Commits e3082d7, 5f35198, 1f2e0f1, 6ac8279, 96dfec4 are ancestors of HEAD; DEV2-M7 (e3082d7) precedes the first row (5f35198); `grep -c '^DEV2-M7' docs/decisions/phase2-deviations.md` is 1 and the DEV2-M6 line is unchanged; `EXPECT_MUTANTS=89` once; `checks/core-mutants.sh --preflight` passes; the sweep printed 89 `detected failing=` lines and no `survived` or `mismatch`; claim-lint, inventory-lint, bash32-compat, check-names, claims-report --check and lane-accounting pass.
