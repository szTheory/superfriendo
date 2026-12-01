---
phase: quick-261201-oaa
plan: 01
subsystem: planning-evidence
tags: [phase-4, runtime, throughput, records]
requires: []
provides:
  - consumed 5278d4bd54dc required-lane and throughput windows recorded
affects: [04-RUNTIME.md, docs/performance.md, REQUIREMENTS.md, ROADMAP.md, 04-HANDOFF.md, STATE.md]
key-files:
  modified:
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md
    - docs/performance.md
    - .planning/REQUIREMENTS.md
    - .planning/ROADMAP.md
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md
    - .planning/STATE.md
  moved:
    - .planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md -> .planning/todos/done/
decisions:
  - PRF-10 and RUN-04 marked complete with stated bounds; FND-05/FND-06 left Pending
status: complete
metrics:
  completed: 2026-12-01
actuals:
  tokens: 30000
  tasks: 2
  commits: 1
plan_head_before: 5278d4bd54dc6c2a3c55052152196b1a9ba59c5a
plan_head_after: 967e45f
---

# Quick 261201-oaa: Record passing Phase 4 required lane and throughput windows

Docs-only record of the two consumed windows at candidate 5278d4bd54dc: required lane PASS 42/42 rows and 42 controls in 98.17 s (loaded mode, ceiling 240 s ok) and three installed-runner throughput samples. No lane, throughput or hosted run was executed.

## Figures (re-verified against build/evidence/phase4-runtime-5278d4bd54dc/)

All facts in the plan matched the evidence files (commit, tree, manifest and runner shas, approval scope, 98.17 s, load1 31.24 on 18 CPUs, BUDGET loaded/240/ok, SLOWEST rows, consumption rows). Throughput in log order: 25,420,437 / 31,066,790 / 29,613,266 master clocks per second (3,934,000 / 3,219,000 / 3,377,000 ns), loads before 17.61 / 17.32 / 16.65. One minor note: "workers 4" is from the c7e1097 default-workers decision, not in approval.tsv (which records max_build_jobs=8). Another: `checks/lane-budget.tsv` since 9038d34 gained three plan rows (04-08..04-10) at the same 150/240 values; no existing value changed, and this is stated in 04-RUNTIME.md.

## Status changes made, and why

- PRF-10 -> Complete. Throughput lane on one identified workload with profile and output mode held constant (two candidates), outside the PR gate; the loaded 240 s runtime condition is met. Judgment call: the "optimization needs a measured bottleneck" clause is read as satisfied by the measured per-row timings (9038d34 log, 04-RUNTIME sections, docs/checks.md scratch comparison) that preceded each optimization, not by measured savings; several savings are recorded as directional only. A stricter reader could keep PRF-10 Pending; the bound is written in the requirement row.
- RUN-04 -> Complete, observer-only per the 2026-11-12 owner interpretation. Re-ran read-only `checks/audio-observer.sh --scope-record-check` (pass) and `--selftest` (16 cases, pass, ~6 s). S0 machine audio is still counted silence; no waveform claim.
- RUN-05: already Complete; 04-HANDOFF.md made consistent (table row and stale "no rerun authorized" paragraph).
- Runtime todo closed and moved to todos/done with a Closure section; residue is that the idle 150 s was not measured.

## Refused / left open

- FND-05 and FND-06 stay Pending (gate G5): no hosted run exists, the local pass does not substitute, and 04-10 Task 1 needs the owner's G5 4-minute lane-step-cap amendment and a separate hosted-run window.
- 04-HANDOFF installed-package hashes (bound to e9b43808 / e576d86c) were not re-sealed; a follow-up sentence records the 5278d4bd54dc package (manifest 3573d80f...) and the final re-seal.
- Idle 150 s target is not claimed. No target, timeout, row, control or mutant changed. G5-hosting.md and required.yml untouched.

## Deviations

- The first `git add` in the commit step failed on an already-moved pending path, so the first commit contained only the staged rename; I amended it once (unpushed) so the single commit 967e45f carries all six files. No other deviations.
- STATE.md edits are left uncommitted and the Quick Tasks row was not added, per instructions.

## Verification

`checks/claim-lint.sh` exit 0; `checks/inventory-lint.sh` ok; commit carries the Co-Authored-By trailer; no `.github/` or G5 file in the diff.

## Self-Check: PASSED
