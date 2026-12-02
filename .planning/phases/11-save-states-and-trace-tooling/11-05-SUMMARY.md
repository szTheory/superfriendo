---
phase: 11-save-states-and-trace-tooling
plan: "05"
subsystem: evidence
tags: [fuzz, snapshot, xkq_restore, asan, ubsan, planted-defects, scheduled-row]
requires:
  - phase: 11-04
    provides: snapshot mutants, running lane total 14 s idle of the +40 s phase budget
provides:
  - fourth fuzz driver target snap in tests/fuzz/xkq_fuzz.c (run-time seeds, layout-aware mutators, CRC fix-up, seven invariants)
  - checks/fuzz-parsers.sh --target snapshot and --control --target snapshot (three planted defects, allowlist drop, reach gap, clean run)
  - row fuzz-snapshot-parser promoted in place from planned to scheduled (timeout 128 s, dag weight 4 exclusive)
  - claims-report text, HRD-02 and ROADMAP Phase 10 criterion 1 wording updated
affects: [11-06, 11-08]
tech-stack:
  added: []
  patterns:
    - "persistent twin machines at a baseline snapshot: refusal is proven by byte compare of a re-snapshot, acceptance by canonical re-serialise plus equal advance"
    - "UBSAN_OPTIONS=abort_on_error=1 plus a SIGABRT handler gives UBSan aborts the same FUZZ-REPRO index line as ASan"
key-files:
  created: []
  modified:
    - tests/fuzz/xkq_fuzz.c
    - checks/fuzz-parsers.sh
    - checks/inventory.tsv
    - checks/dag.tsv
    - checks/lane-budget.tsv
    - checks/claims-report.sh
    - docs/claims-report.md
    - docs/checks.md
    - .planning/REQUIREMENTS.md
    - .planning/ROADMAP.md
decisions:
  - "Default budget 2000 inputs (about 10 ms each): the largest that keeps run plus control at 56 s while every id is reached and the slowest plant (index 246) is found"
  - "c/core/snap.inc and the plan's files_modified entry for it were left untouched: every plant text was unique, so no separate shape-changing commit was needed"
  - "Seeds: post-load plus three advances (30000, 370000, 1100000 units); the second seed is inside a DMA transfer; the baseline machine state is that seed"
  - "Table-driven CRC-32C in the driver (independent of the core's bitwise one), cross-checked on the published vector and a seed"
  - "Reason names added to the driver: fuzz.alloc-on-accept, fuzz.reset-failed, fuzz.offset-drift (wrapper preflight)"
metrics:
  completed: 2026-12-02
status: complete
plan_head_before: 7f88f13c9f71622812174944a1a2a7111260fffb
plan_head_after: 19657e561007391c8fb31a6f1ee0fe78f4a8100b
actuals:
  tokens: 21000
  tasks: 3
  commits: 3
---

# Phase 11 Plan 05: Snapshot parser fuzz target Summary

`xkq_restore` now has a seeded, layout-aware fuzz target in the existing in-tree driver, promoted to a scheduled row with a control that plants three real defects in a temp copy of `c/core/snap.inc` and requires the unmodified driver to catch each; the clean target ran 2000 default inputs plus 15000 exploratory ones without a failure, so no defect of the shipped restore was found.

## What was built

- **Driver target `snap` (a84f028):** T_NAME, the reach table, the usage text, dispatch and the allowlist (`SNAP_IDS`, the eleven `snapshot.*` literals) grew to four targets. Seeds are generated at run time from the S0 PASS image (post-load and three advances; the generator runs twice and the bytes must be equal; seed 2 of 4 is inside a DMA transfer). An 18-slot mutator switch: bit flips biased to header and scalar regions, special bytes, eleven header fields, 46 payload scalar rows (copied by hand from `SNAP_O_*`), a keyed voice with a hostile `v_counter`, a DMA transfer in flight, truncate, extend, splice, zero a `state_layout.h` section, the fault and pin words, a coherent input queue. The fix-up recomputes the trailer CRC-32C with probability 0.9 using a table-driven CRC that is independent of the core's bitwise one.
- **Invariants:** bounded time; closed allowlist; same refusal on a second machine; destination byte-identical to its baseline after a refusal (re-snapshot compare); no allocator calls on refusal or success and live bytes unchanged per input and zero after destroy; an accepted input re-serialises byte-identical; an accepted input advanced by one short chunk on two machines gives equal progress and equal snapshot bytes; both machines restored to the baseline afterwards.
- **Wrapper (a84f028):** `--target snapshot` run and `--control --target snapshot`; the default invocation is unchanged. The allowlist-drift preflight now includes the `snapshot.` prefix (closing the 10-05 limit I2), and a new preflight proves every `ZO_` offset macro of the driver equals the `SNAP_O_` macro of `snap.inc` (`fuzz.offset-drift`). `--check-corpus` for the snap target holds 44 hand expectations, all of which held on the first run.
- **Control:** (1) the DSP `v_counter` bound dropped: UBSan array-bounds stop at `c/apu/dsp.c:104`, input index 12; (2) the read-side fault refusal dropped: `fuzz.noncanonical` at index 246; (3) the commit moved ahead of the validate pass: `fuzz.refusal-mutates-state` at index 2; then the allowlist drop (`snapshot.crc`, `fuzz.unknown-refusal` at index 8), the 100-input reach gap (`snapshot.version` unreached) and the clean run (`FUZZ-OK snap seed=20261202 iters=2000 accepted=664 refused=1336 outcome_digest=70e13235ffda3525`), ending `FAIL-REASON: fuzz.planted-oob`. By hand, a scratch copy of the script with plant 1 reduced to a whitespace-only edit ended `fuzz.control-passed` (not committed).
- **Bookkeeping (89b6a56, 19657e5):** inventory row promoted in place (cmd, control, `fuzz.planted-oob`, timeout 128 s), dag row, `docs/checks.md` record ("Phase 11 snapshot fuzz": seeds, mutators, expectations, invariants, reach counts, plant indices, measured seconds, limits), `claims-report.sh` line and regenerated report (`--check` passes), HRD-02 and ROADMAP Phase 10 criterion 1 wording, lane-budget row `11-05 150 240` and the lane window record.

## Lane record

| Item | Value |
|------|-------|
| Standalone run (candidate a84f028, clean, load at start) | 24 s (3.30) |
| Standalone control | 32 s (3.69) |
| Pair | 56 s, under the 60 s target; timeout 128 s (four times 32 s, above the floor of 120 s) |
| Recording row, same candidate | run 18 s (3.57), control 20 s (3.24); digests rec 3edec295217dae22, header f6914e732c5a6ffa, facade c216661053780cc5 |
| Required lane, candidate 89b6a56 clean | PASS 50/50, 50 controls (run 20261202T231126Z-53288); `BUDGET plan=11-05 real=111.71 load1=2.91 ncpu=18 mode=idle ceiling=150 verdict=ok`; core-mutants 65, check-rights 26, core-tests 23 |
| RUNNING TOTAL after 11-05 | 14 s of 40 s idle measured, conservative upper bound 31 s: unchanged (the new row is scheduled; attributed delta 0 s) |
| Scheduled lane estimate | 410.72 s at d03540f plus 73 s (10-02 row) plus 56 s, about 540 s; stated, not run |

## Deviations from Plan

**1. [Plan shape] Tasks 1 and 2 were committed together (a84f028).** The tracer (snap target to a sanitizer abort) and the expansion (all seeds, mutators, invariants, three plants) were written and verified in one pass because the first build already passed the tracer's hand expectations; there is no intermediate commit where only the tracer exists.

**2. [Note, not a defect] The plan's verification digests for header and facade are stale.** The plan quotes header bfc58eb94df8815a and facade 43278b4880f8a9dc (the Phase 10 record). The driver of HEAD before this plan (compiled from `git show HEAD:tests/fuzz/xkq_fuzz.c` and linked against the same objects and corpus) prints header f6914e732c5a6ffa and facade c216661053780cc5, byte for byte what the new driver prints; rec (3edec295217dae22) matches the record. The S0 images of Phases 8 and 9 changed the corpus bytes. The default behavior is unchanged by this plan; the record in `docs/checks.md` now carries the current digests.

**3. [Rule 3] SIGABRT handler and `UBSAN_OPTIONS=abort_on_error=1`.** A UBSan report exits without calling `__asan_on_error`, so the control could not print the reaching index of plant 1. The driver gained a SIGABRT handler printing `FUZZ-REPRO`, and only the snapshot control sets the option. The Phase 10 control is untouched.

**4. [Plan extension] Two extra mutator cases (fault and pin words, a coherent input queue)** were added after the first control showed the dropped fault refusal was reached only at index 1429; it is now 246, which let the default budget fall from 3000 to 2000 and keep the pair at 56 s. `plan_head_before` is taken from the 11-04 head because the per-plan ledger file of protocol 0c was not created for this plan.

## Not tested (stated)

Coverage-guided discovery; the L0 restore path (covered by contract cases, not here); restoring a snapshot taken under one S0 image over another beyond the `snapshot.content` mutations; the runner's snapshot and sidecar file code (covered by `snapshot-roundtrip` and its controls); a WASI build of the fuzzer; the absence of defects. A clean run proves only that the stated number of seeded inputs survived. No hardware, accuracy or compatibility claim, and no claim cites the scheduled row.

## Known Stubs

None.

## Threat Flags

None. T-11-16 mitigated (v_counter and DMA fields in the mutators, plant 1 found under UBSan), T-11-17 mitigated (CRC fix-up, reach gate over all eleven ids, 100-input scenario fails), T-11-18 mitigated (invariant 4 and plant 3), T-11-19 mitigated (rows run individually; no scheduled lane, WASM, hosted, throughput or fetch run; the candidate hash is quoted beside each run in `docs/checks.md`).

## Notes for 11-06 and later

- Budget: 14 s idle used of 40 s (31 s conservative); 11-06 (two mutants, trace cases and rows), 11-07 and 11-08 share the remaining 9 to 26 s. Measure first; fallback is a row to scheduled.
- `EXPECT_MUTANTS` goes 89 to 91 in 11-06 together with its rows (DEV2-M7).
- A new `snapshot.*` refusal literal in `c/core/snap.inc` or `c/facade/facade.c` now fails the fuzz preflight (`fuzz.allowlist-drift`) until `SNAP_IDS` in the driver is updated; moving a `SNAP_O_` offset fails `fuzz.offset-drift` until the matching `ZO_` macro is updated.
- Exploration logs (local, ignored): `build/f5/`. Scratch script of the control-can-fail check is not committed.

## Self-Check: PASSED

Commits a84f028, 89b6a56, 19657e5 are ancestors of HEAD; `grep -c '^fuzz-snapshot-parser.*scheduled' checks/inventory.tsv` is 1 and the dag row count is 1; `grep -c 'T_NAME\[4\]' tests/fuzz/xkq_fuzz.c` is 1; `not fuzzed until Phase 11` occurs 0 times in `docs/claims-report.md` and `checks/claims-report.sh`; claim-lint, inventory-lint, bash32-compat, check-names, check-rights --history, claims-report --check and lane-accounting pass.
