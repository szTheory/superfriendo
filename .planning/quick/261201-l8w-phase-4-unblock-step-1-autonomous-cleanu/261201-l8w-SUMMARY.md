---
phase: quick-261201-l8w
plan: 01
subsystem: phase4-unblock-step-1
tags: [hygiene, bookkeeping, notice-review, preflight, dag-simulation]
status: complete
requirements: [FND-05, FND-06, PRF-10]
requirements_completed: []
key-files:
  created:
    - scripts/tests/evidence-outside-check-wipe.sh
    - scripts/tests/dag-sim.py
    - scripts/tests/dag-sim.edges.tsv
    - docs/decisions/G5-notice-review.md
    - .planning/quick/261201-l8w-phase-4-unblock-step-1-autonomous-cleanu/261201-l8w-DAG-SCHEDULER-DESIGN.md
  modified:
    - .gitignore
    - checks/lane-budget.tsv
    - .planning/ROADMAP.md
commits: 2
plan_head_before: b523e0a02cc7087ff19d381c727d0d61f9c83b21
plan_head_after: 513b42cde80a0d0bcf765332b77e93b5b14fc862
actuals:
  tokens: 30000
  tasks: 3
  commits: 2
---

# Quick 261201-l8w: Phase 4 unblock Step 1 (autonomous cleanup)

Hygiene, bookkeeping, a bounded notice review, four preflights and a quantified DAG row-scheduler simulation; no authority taken and no hard stop crossed.

## Items

1. **.DS_Store ignore**: `.DS_Store` appended at the end of `.gitignore`; the first 15 non-comment lines (rights denylist) hash identically to HEAD. Tree-hash identity changes as expected from this edit; no handoff hash was re-sealed.
2. **Evidence preservation**: root cause confirmed (scripts/check.sh wipes `build/check`; the replay evidence default is already `build/evidence/phase04-wasi-replay` in checks/wasm-replay.sh). New `scripts/tests/evidence-outside-check-wipe.sh` passes and its `--control` fails as designed with `evidence.under-check-wipe`; no other writer defaults under build/check. The historical 04-06 `evidence.tsv` is absent and UNRECOVERABLE; not recreated, no replay rerun authorized.
3. **lane-budget**: rows 04-08, 04-09, 04-10 at 150/240 appended; no existing row changed; the 03-14 uniqueness row is still `150:240`.
4. **Bookkeeping**: ROADMAP Phase 4 plans 04-08 and 04-09 marked `[x]` with factual suffixes, 04-10 left `[ ]` and annotated, plans 9/10 and progress row 9/10, status In Progress. REQUIREMENTS.md had nothing stale about 04-08..04-10 and is unmodified; RUN-04, RUN-05, PRF-10, FND-05, FND-06 remain Pending. ROADMAP.md is edited but left uncommitted for the orchestrator's docs commit.
5. **Notice review**: `docs/decisions/G5-notice-review.md`; both artifacts `reviewed-with-open-items` (formula/asset hashes, licenses and upstream posture verified from public pages; bundled notice inventories of the bottle and archive not verifiable without downloading). G5-hosting.md and required.yml untouched.
6. **Preflights** (under `build/evidence/261201-l8w/`, git-ignored; `CHECK_OUT` pointed there): inventory-lint exit 0, bash32-compat exit 0, `phase4-runtime.sh --plan-check` exit 0 (`runtime-plan-check: 319.13s remains over 240s`, the documented historical overrun), `ci-workflow.sh --selftest` exit 0. Source was read first and `--plan-check` is read-only. No failures. One note: ci-workflow --selftest wrote its configuration report to `build/check/ci-workflow/` (ignored), not to CHECK_OUT.
7. **DAG simulator and design note**: see below.

## Simulated required-lane wall time (not measured)

Source log: `phase4-runtime-9038d34eca83/required.log` (397.66s run, 42 rows, 396s row sum, 1.66s overhead). Cap of 4 build-job units.

| Workers | Seconds |
|---------|---------|
| 1 | 396 (reproduces the logged sum) |
| 2 | 264 |
| 3 | 222 |
| 4 | 207 |

The 150s idle target is likely missed (best simulated 207s, 57s over). The 240s loaded target is met only in simulation at 3 or 4 workers with unvalidated timing assumptions. Without the cap the simulation gives 204/155/140s at 2/3/4 workers, so the cap is the dominant term; that is a sensitivity result only and the cap remains a hypothesis. No target change is recommended.

## Deviations from Plan

- **Log choice**: STATE/04-RUNTIME cite 26/42 rows for the 04-09 window; the plan-named log (9038d34eca83) is the earlier 397.66s run with 41 PASS plus one FAIL row, so the simulator used 42 rows (none excluded) rather than 26.
- **Edge unverified**: the owner-listed `s0-profile` reader edge could not be confirmed from source; kept as a conservative `unverified` edge. `claim-check` all-rows dependency is likewise treated conservatively. An extra confirmed edge poison-differential -> gen-l0-repro was added.
- ROADMAP.md and this SUMMARY are not committed (left for the orchestrator's docs commit).

## Could not verify

- LLVM bottle and Wasmtime archive notice inventories (not downloaded); bottle size.
- Simulated timings under real parallel contention; the cap value.
- The edge for s0-profile and the exact claim-check dependency set.

## Known Stubs

None.

## Threat Flags

None.

## Self-Check: PASSED

Created files exist; commits e7bd10a and 513b42c are in history; scripts/check.sh, required.yml and G5-hosting.md are identical to HEAD; scripts/check.sh and scripts/phase4-runtime.sh (other than `--plan-check`) were never run.
