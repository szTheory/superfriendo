---
phase: 11-save-states-and-trace-tooling
plan: "08"
subsystem: evidence
tags: [claims, wasi-prepared, window-ask, final-lane, lane-accounting, verifier-brief, exclusion-clone]
requires:
  - phase: 11-07
    provides: trace diff tool; running lane total 35 s by the attributed method, wall delta +29.8 s
provides:
  - claims state-snapshot-001 and debug-trace-001 (L0, diagnostic-only, required-lane evidence only), regenerated claims report, requirement evidence pointers
  - checks/wasm-replay.sh --snapshot-selftest (own limit, output directory and evidence key set), --native-rehearsal, and --snapshot-selftest --plan-check; nothing WASM was run
  - scripts/wasm-window-ask.sh, a read-only printer of the exact owner ask, with a self-test
  - final required lane at candidate ee6314c with cumulative accounting and the budget verdict
  - exclusion clone of candidate ea2504b outside the repository, 11-VERIFIER-BRIEF.md and 11-VERIFICATION-INPUTS.md
affects: [11-09]
tech-stack:
  added: []
  patterns:
    - "the resume keys of a resumed run manifest are checked first and stripped on a copy before the unchanged strict Phase 8 validator runs, so no key set is widened"
    - "a rehearsal guard refuses any command word naming a WASM tool, and the rehearsal is run with a PATH that lacks wasmtime"
key-files:
  created:
    - claims/state-snapshot-001.claim
    - claims/debug-trace-001.claim
    - scripts/wasm-window-ask.sh
    - .planning/phases/11-save-states-and-trace-tooling/11-VERIFIER-BRIEF.md
    - .planning/phases/11-save-states-and-trace-tooling/11-VERIFICATION-INPUTS.md
  modified:
    - checks/wasm-replay.sh
    - checks/lane-budget.tsv
    - docs/claims-report.md
    - docs/checks.md
    - .planning/REQUIREMENTS.md
decisions:
  - "Both claims cite only required-lane rows (core-tests, core-mutants, consumer-ctest, snapshot-roundtrip; core-tests, consumer-ctest, trace-determinism, trace-diff); every row of plans 11-03 and 11-06 stayed required, so no statement was weakened for that reason; the audio part of the snapshot statement says all-zero streams"
  - "The WASI workload is the S0 PASS guest with a printf-built recording (mid120, snapshot at chunk 60), not Frog Hop: the runner refuses snapshot options together with --workload-content-sha256"
  - "No lane row for the rehearsal or the printer self-test (the rehearsal builds a native package, 3.6 to 4.6 s); both were run in this plan and recorded"
  - "Budget measure: wall-clock delta against B0 at idle, per the orchestrator ruling (recorded in docs/checks.md); the attributed sum (48 s) is reported as the conservative figure"
metrics:
  completed: 2026-12-03
status: complete
plan_head_before: 9e40ca9d8f3838cdd63fa00dbdc42e333dab1c7a
plan_head_after: a91dad1100cd1542b3435020c4d5956e62b3e9bd
actuals:
  tokens: 70000
  tasks: 3
  commits: 5
---

# Phase 11 Plan 08: Claims, WASI half prepared, final lane and the verifier package Summary

STA-01 and DBG-01 now have honest L0 claims that cite only rows of the required lane, the WASI snapshot half is fully prepared and rehearsed natively but NOT run, the final required lane passes inside the budget by the ruled measure (135.42 s idle, +32.6 s wall delta against B0), and a fresh-context verifier has an exclusion clone and a complete brief.

## What was built

- **Claims (671a8fd).** `state-snapshot-001` (statement 177 bytes: "snapshot plus replay of the remainder produces the same progress, video and all-zero audio streams as straight-through replay for original S0 guests on the diagnostic-only model") and `debug-trace-001` (152 bytes). Evidence lines: `core-tests`, `core-mutants`, `consumer-ctest`, `snapshot-roundtrip`, and `core-tests`, `consumer-ctest`, `trace-determinism`, `trace-diff`. The long caveat is the first `not_tested` line in each; the D-07 and ADV-18 limits follow (versions, other profiles, no native-versus-WASM equality, fuzz limits, mutant limits of the runner and trace writer). `claim-lint`, `claim-check`, `claims-report --write` then `--check` pass; `claim-check` in the lane read 13 claims, both new ones with PASS evidence. REQUIREMENTS rows carry evidence pointers and stay Pending.
- **WASI snapshot half (e83c13f).** `checks/wasm-replay.sh --snapshot-selftest`: a native pre-run takes the straight-through run (capture at chunk 60 and at the end) and a native resume; the input tree (read-only) then holds the native and WASI packages, the common inputs and the NATIVE chunk-60 snapshot with its sidecar. Invocation A (WASI) must produce snapshot files byte-equal to the native ones; invocation B resumes from the NATIVE snapshot and must reproduce the native chunk-60 snapshot (restore idempotence), the native straight-through final snapshot, the native resumed streams and the progress tail. Own `ROW_LIMIT` 150, own output directory, own evidence key set `xkq-cross-target-snapshot-evidence-v1`; the old modes, manifests and the strict validators are untouched (resume keys are checked and stripped on a copy first). Native rehearsal `--native-rehearsal` ran twice and PASSED in 4.6 s and 3.6 s (the second with a PATH that lacks wasmtime), controls caught (stale chunk-59 snapshot twice, flipped byte refused `resume.snapshot-sha256` with no output directory, wrong resume chunk `wasm.resume-identity`, extra and missing evidence key `wasm.evidence-format`); a guard fails any command word naming a WASM tool (probed by hand). `--snapshot-selftest --plan-check` prints the two WASI command lines with symbolic paths. The plain `--plan-check` output is identical to its pre-edit record once its two nondeterministic lines (a mktemp name and a digest derived from it) are normalised (hash 41bdd7ef...).
- **Printer (e83c13f).** `scripts/wasm-window-ask.sh` refuses a dirty tree (`REFUSED: tree.dirty`, exit 2), prints HEAD, the `tree-hash.sh` value, the exact command, workload, pins (wasi-sdk-27.0, wasmtime 50.0.1), one run, no retry, about 30 to 40 s, and what a pass and a failure would and would not show. Not committed with a hash. Its `--selftest` (scratch repository) proves the clean print equals `tree-hash.sh`, the exact pins, and refusal for a tracked change and for an untracked file; a hand probe (dirty check removed) fails with `ask.dirty-not-refused`. A self-test defect found and fixed: a `local` variable used by the EXIT trap (unbound variable under `set -u`).
- **Final lane and accounting (ee6314c, ea2504b).** Lane-budget row `11-08 150 240` committed first (X). Required lane at X: `PASS 52/52 required, 52 controls`, `BUDGET plan=11-08 real=135.42 load1=5.11 ncpu=18 mode=idle ceiling=150 verdict=ok`. Standalone at X: core-mutants `91 mutant(s) each detected by exactly its declared cases` (69.9 s), claims-report check, snapshot fuzz (`seed=20261202 iters=2000 ... outcome_digest=70e13235ffda3525`, 24.6 s) and its control `fuzz.planted-oob` (34.3 s), recording fuzz (18.6 s) and its control (21.1 s), and the six lints/scans. Y = `ea2504b` differs from X by `docs/checks.md` only. The budget ruling and the cumulative table are recorded there.
- **Clone and brief (a91dad1).** The clone is built by `git archive` of Y outside the repository (`.../scratchpad/xkq-verify.ayO1OV/clone`, one commit `6c65b09`), the 96 withheld files sit in `.../xkq-verify.ayO1OV/withheld`; assertions recorded in the brief (excluded-present-count 0, kept paths present, residual mentions classified, `cc65-toolchain.sh --verify` exit 0). The wasi-sdk copy was removed from the clone on purpose. In the clone the cheap checks were exercised (`core-mutants --preflight`, the printer self-test, the plan-check, `snapshot-roundtrip` PASS in 7 s).

## Lane accounting and verdict

| Item | Value |
|------|-------|
| Required lane at X | 52/52, 135.42 s, load 5.11 (idle), run 20261203T003029Z-18736 |
| Wall delta against B0 (102.82 s) | +32.6 s of the +40 s idle budget (7.4 s remain) |
| Sum of attributed row deltas (conservative) | 48 s: core-tests +7, core-mutants +14, snapshot-roundtrip 8, trace-determinism 11, trace-diff 8 |
| Ceilings | 150 s idle and 240 s loaded not raised; inside both |
| Slowest rows | core-mutants 75, check-rights 31, core-tests 27 |

Verdict: inside the +40 s budget by the orchestrator's wall-clock measure and inside both ceilings; no fallback to the scheduled lane was needed. By the conservative sum it would be 48 s; the ruling is recorded in `docs/checks.md` for the owner to see.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Printer self-test unbound variable under `set -u`.** Found during Task 2: `tmp` was `local` in the function whose EXIT trap used it, so the trap printed `tmp: unbound variable` after the self-test passed. Fixed (the variable is global); the self-test and a dirty-check-removed probe were re-run. Files: `scripts/wasm-window-ask.sh`. Commit e83c13f.

### Choices against the plan text

- **Workload:** the plan's ask names a Frog Hop recording; the runner refuses `--snapshot-at` and `--resume` together with `--workload-content-sha256` (and refuses a non-fixture image in a package-bound run), so the WASI mode uses the S0 PASS guest and a printf-built recording; the ask text says so. Using Frog Hop would have meant changing the runner.
- **No lane row** for the rehearsal or the printer self-test (the rehearsal builds a native package, 3.6 to 4.6 s, over the plan's 4 s preference); both were run in this plan and recorded in `docs/checks.md`. The printer and rehearsal are guarded by those runs and by the verifier's mandated probes.
- **Plan-check shape:** `--snapshot-selftest --plan-check` is a separate printout so that the plain `--plan-check` output stays byte-identical in everything deterministic.
- **Rehearsal strength:** it compares the native runner with itself through the same staging and comparison code; it proves the harness logic, refusals and evidence shape, not cross-target equality (stated in the docs).
- **Idle measure:** the load after the lane (9.86) is the lane's own parallelism; the start load (5.11) is the figure the ruling uses.

### Authentication gates

None.

## Not tested (stated)

Any WASM or WASI run, including the real path of `--snapshot-selftest` (wasi-sdk build, wasmtime invocation, fuel use of the two invocations: unmeasured); hardware, accuracy or compatibility; the fuzz rows are scheduled and not cited; `consumer/replay.c` and `consumer/trace.h` are guarded by controls, not mutants; the verifier has NOT been run (the orchestrator spawns it); STA-01 and DBG-01 stay Pending until plan 11-09.

## Known Stubs

None.

## Threat Flags

None. The only new executable surface is the read-only printer and the unexecuted WASM branch of the harness; the printer refuses a dirty tree and computes the hash at run time (T-11-29), the rehearsal guard and the PATH-without-wasmtime run mitigate T-11-28, claims cite required rows only (T-11-27), and the clone assertions are recorded (T-11-30).

## Notes for 11-09 and the orchestrator

- Verifier invocation inputs: the brief `.planning/phases/11-save-states-and-trace-tooling/11-VERIFIER-BRIEF.md` (the only briefing; the verifier gets no other `.planning/phases/*` file), clone `/private/tmp/claude-501/-Users-USER-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify.ayO1OV/clone`, withheld bundle `.../xkq-verify.ayO1OV/withheld` (open only after Part A), output `.planning/phases/11-save-states-and-trace-tooling/11-INDEPENDENT-VERIFICATION.md`.
- After the final commit of the phase, run `/bin/bash scripts/wasm-window-ask.sh` on the clean HEAD and put its output in front of the owner for a one-line yes quoting that hash; the window is NOT approved.
- Wall budget left for the phase: 7.4 s idle.

## Self-Check: PASSED

`claims/state-snapshot-001.claim`, `claims/debug-trace-001.claim`, `scripts/wasm-window-ask.sh`, `11-VERIFIER-BRIEF.md` and `11-VERIFICATION-INPUTS.md` exist; commits 671a8fd, e83c13f, ee6314c, ea2504b and a91dad1 are ancestors of HEAD; claim-lint, claims-report --check, inventory-lint, bash32-compat, check-names, check-rights --history and facade-imports pass; the lane passed 52/52 at X.
