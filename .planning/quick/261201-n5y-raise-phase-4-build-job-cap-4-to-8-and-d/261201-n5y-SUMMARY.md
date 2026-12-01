---
phase: quick-261201-n5y
plan: 01
status: complete
completed: 2026-12-01
commits: 2
plan_head_before: dee0244
plan_head_after: 4e994a0
actuals:
  tasks: 3
  commits: 2
---

# Quick 261201-n5y: Phase 4 build-job cap 4 to 8, default workers 3 to 4

CAP=8 and WORKERS=4 in `scripts/check.sh`, the matching pins in `scripts/phase4-runtime.sh`, a decision record that quotes the owner and grants no window, updated scheduler tests, simulator and docs.

## Commits
- 6e9911a feat: decision record, check.sh, dag.tsv comment, phase4-runtime pins, dag-scheduler tests, dag-sim default
- 4e994a0 docs: docs/checks.md and docs/performance.md (STATE.md pointer bullet left uncommitted for the orchestrator)

## Verification
- serial-golden compare: byte-identical (7 scenarios).
- dag-scheduler default cases pass; `--control` exits 1 as designed.
- bash32-compat, inventory-lint, claim-lint, dag-sim selftest, `phase4-runtime.sh --plan-check` pass.
- Sensitivity proof: CAP=4 makes `caps` fail ("two weight-4 rows did not overlap at cap 8"); WORKERS=3 makes `default` fail (peak 3, wanted 4). Both restored; `git diff` showed only the intended check.sh edits.
- Grep gates: WORKERS=4/CAP=8 line 1, `max_build_jobs)" = 8` 1, `maximum_build_jobs=8` 1; dag.tsv diff has only comment lines.
- Hard-stop audit: no change to `.github/workflows/required.yml` or `docs/decisions/G5-hosting.md`; no run mode, throughput or hosted run, no GitHub write.

## Measured (NON-QUALIFYING scratch, 27 real rows, not lane evidence)
161 s at `--workers 1`, 63 s at `--workers 4` (cap 8, host load average about 32 on 18 CPUs), results identical. The first attempt (146 s / 52 s) failed `s0.identity source tree changed during the current run` because I edited docs while it ran (my interference, not a scheduler fault); it was re-run once untouched and passed.

## Simulated (SIMULATION, not a measurement), cap 8, from phase4-runtime-9038d34eca83/required.log
396 s serial, 200 s at 2 workers, 173 s at 3, 158 s at 4, 149 s at 6. The owner-quoted estimate was about 160 s at 4 and about 183 s at 3; the simulator gives 158 and 173. Earlier cap-4 figures (superseded): 396 / 284 / 245 / 238.

## Deviations
- [Rule 1] `case_caps` computed its weights file path before `begin` set the scratch dir (writing `/w.txt`); moved after `begin`.
- The dag.tsv claim that unaudited weight-4 rows never mix into the required lane was verified (check.sh skips rows of other lanes at line 326) and written as such.

## Not validated / notes
- `scripts/phase4-runtime.sh` line 1523 (`CMAKE_BUILD_PARALLEL_LEVEL=4` on the window command) left untouched as planned.
- No lane run, throughput or hosted run; 150 s idle target still expected to be missed (158 s simulated at 4 workers); 240 s loaded target is the bar and is unmeasured.
- Older approval records with max_build_jobs=4 no longer match; candidate must be re-frozen.
- STATE.md pointer bullet added after the Q1 bullet, uncommitted. No Quick Tasks row added.

## Self-Check: PASSED
