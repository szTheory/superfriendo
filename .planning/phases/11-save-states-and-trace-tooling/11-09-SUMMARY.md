---
phase: 11-save-states-and-trace-tooling
plan: "09"
subsystem: evidence
tags: [verifier-response, resume-cursor, validator-cases, trace-bounds, expect-tree, claim-lint, lane-accounting]
requires:
  - phase: 11-08
    provides: claims, WASI half prepared, final lane, verifier brief and exclusion clone
provides:
  - 11-VERIFIER-RESPONSE.md, one row per finding of the independent verification (W1-W10, I1, I2, Part A notes, Part B items)
  - runner cross-check of the resume cursor against the snapshot queue count, with a negative control
  - six core validator cases that kill the verifier's six survivors (no new mutant), 15 trace_diff scenarios and 13 tool mutants, two trace-writer boundary checks and three plants
  - --expect-tree on the WASI snapshot mode, byte-stable --plan-check, three more claim-lint phrasings
  - lane record for the follow-up tree (140.10 s idle, +37.3 s wall delta)
affects: [phase 11 close (orchestrator), WASM window ask]
tech-stack:
  added: []
  patterns:
    - "a stored sidecar value is derived from the artifact it describes wherever the artifact holds the information (next_event = events_applied + queue count)"
    - "capture-point offsets are read by name from the single source (c/core/snap.inc), never typed as numbers"
key-files:
  created:
    - .planning/phases/11-save-states-and-trace-tooling/11-VERIFIER-RESPONSE.md
  modified:
    - consumer/replay.c
    - checks/snapshot-roundtrip.sh
    - checks/trace-determinism.sh
    - checks/trace-diff.sh
    - checks/trace-diff-mutants.tsv
    - checks/wasm-replay.sh
    - checks/claim-lint.sh
    - checks/lane-budget.tsv
    - scripts/wasm-window-ask.sh
    - tests/core/snap_cases.h
    - tests/lint/bad/cases.txt
    - tests/lint/good/cases.txt
    - claims/state-snapshot-001.claim
    - claims/debug-trace-001.claim
    - docs/runner.md
    - docs/checks.md
    - docs/claims-report.md
    - .planning/REQUIREMENTS.md
    - .planning/ROADMAP.md
    - .planning/STATE.md
decisions:
  - "W1 was fixed in consumer/replay.c under the orchestrator's authorization (the plan's fix limit does not cover consumer source): the resume cursor must equal events_applied plus the serialized queue count"
  - "W2 added cases only: the 91 registered mutants and the ceiling are unchanged; the six verifier mutants were re-run in a scratch copy and none survives"
  - "The 8193-byte trace_diff line was not a tool bug: the clean tool refuses it; the overflow existed only in the verifier's mutant, now a registered tool mutant with a scenario"
  - "W4 and the shifted-offset part of W6 are guarded by the --control of the same row, not the default run; declared, not moved"
  - "STA-01 and DBG-01 stay Pending with the text native done, WASI pending owner window; the orchestrator closes the phase"
metrics:
  completed: 2026-12-03
status: complete
plan_head_before: 056c8e2
plan_head_after: d291ebf9dce0aea03d04564e763ea19e1e946b93
actuals:
  tokens: 90000
  tasks: 2
  commits: 10
---

# Phase 11 Plan 09: Verifier response and triage Summary

Every finding of the fresh-context verification has a recorded disposition; the one behavioural defect (a lowered sidecar `next_event` silently changed the resumed tail) is fixed and controlled, the verifier's test-gap survivors are closed by cases and scenarios without raising the mutant ceiling, and the closure text stays "native done, WASI pending owner window".

`commits: 10` is measured at the writing of this file (`git rev-list --count 056c8e2..HEAD` at `d291ebf`); this summary and the state commit follow it.

## What was done

- **Verification committed unedited** (d57c595), then triaged in `11-VERIFIER-RESPONSE.md` (one row per id, the verifier's mutant survivors and their dispositions, argued equivalents, an empty "stopped" section, the lane record).
- **W1 (2b89695).** `consumer/replay.c` refuses a resume unless `next_event == events_applied + snes_input_count` (the count read from the snapshot file at 64 + `SNAP_O_snes_input_count`, the constant pinned by the roundtrip preflight). New control `next-event-tampered`: baseline resume exits 0, cursor 1 to 0 gives `REFUSED: resume.accumulator next_event` (exit 2, no output directory); against the old code with only the constant added the control ended `snapshot.control-passed next-event-tampered`. `docs/runner.md` says the sidecar is not integrity protected beyond three SHA-256 equalities.
- **W6 (same commit).** Capture-point offsets are read by name from `c/core/snap.inc`; the queued property requires a count of exactly 1. The verifier's shifted read still passes the default run and is caught by `--control` (shown by planting it).
- **W2 (67effe7).** Magic bytes 1 to 3 and `header_len` (`snap.refusal-leaves-state`), `advanced = 2` at clock 0 (`snap.facade-fields`), an isolated `count = 17` and an isolated queue order `[5000, 9000, 7000]` (the two scenario rows), a forced `dsp_wr_flag = 1` (`snap.read-write-identity`). The six verifier mutants were run through the author's `core-mutants.sh` in a scratch copy: all killed by their own cases. The 91 registered mutants each still detected by exactly their declared cases.
- **W3 (97513df).** `ovf-boundary` (exactly 32 records, `ovf=0`, footer unchanged) and `cap-exact` (cap N passes, cap N-1 refused) with plants `ovf-col-ge`, `ovf-count-ge`, `cap-gt`.
- **W5 (1f8549a).** 15 scenarios and 13 tool mutants (21 in all) for the diff tool's bounds and record sub-fields; the clean tool was already correct for the 8193-byte line.
- **W7 and I2 (67799fa).** `--expect-tree HASH` makes the window command refuse another tree (`wasm.source-mismatch`) before any build; the printer prints it and its self-test runs the refusal; plain `--plan-check` is byte-stable. A native rehearsal with the current tree hash passed.
- **W9 (f5d7e57).** Three more banned phrasings; still a lexical tripwire (said so).
- **Docs, claims, closure wording (1643801).** Claim `not_tested` lines for the sidecar, validator and comparison limits, regenerated report; REQUIREMENTS, ROADMAP and the STATE narrative carry "native done, WASI pending owner window"; the stale Frog Hop wording in CONTEXT D9 and the plan is corrected (the implemented ask uses the S0 PASS guest `mid120` recording).
- **Cost fix (ca67711).** After lane run 2 missed the idle ceiling by 2.55 s, the older trace plants skip the two new boundary checks and the tool-mutant scenarios run in parallel.

## Lane

| run | candidate | result | real s | load at start | mode |
|-----|-----------|--------|--------|---------------|------|
| 1 | 1643801 | PASS 52/52, 52 controls | 180.49 | 11.29 | loaded (ceiling 240), not idle evidence |
| 2 | 1643801 | PASS 52/52, `verdict=over` | 152.55 | 7.91 (rose) | idle ceiling missed by 2.55 s |
| 3 | ca67711 | PASS 52/52, 52 controls, `BUDGET plan=11-09 real=140.10 load1=6.56 mode=idle ceiling=150 verdict=ok` | 140.10 | 6.56 | idle |

Wall delta against B0 (102.82 s): +37.3 s of the +40 s idle budget (2.7 s left). Ceilings (150 s idle, 240 s loaded) not raised, no timeout or row edited. Slowest rows of run 3: core-mutants 79, check-rights 31, core-tests 27, trace-determinism 21, poison-differential 16. Mutant count: 91 registered (unchanged) plus `none`; trace-diff tool mutants 21 (was 8). Final-tree checks (claim-lint, inventory-lint, bash32-compat, check-names, facade-imports, claims-report check and control, lane-accounting, `check-rights --history` clean) pass.

## Deviations from Plan

### Authorized by the orchestrator

**1. [Rule 1 - Bug] W1 needed `consumer/replay.c`.** The plan's fix limit stops at consumer source; the orchestrator ruled the defect real and authorized the change and its control inside this plan. Commit 2b89695. `c/`, `include/` and the facade are unchanged.

**2. [Rule 3 - Blocking] Idle ceiling miss on lane run 2.** Fixed within the written rule (no ceiling, timeout or row edit): the cost came from this plan's own rows; commit ca67711; run 3 is idle and inside.

### Choices against the plan text

- The plan's Task 2 closes the REQUIREMENTS rows; the orchestrator ruled that it does the Phase 11 close, so the rows keep `Pending` with the qualified text and evidence pointers and no `requirements mark-complete` was run.
- The plan's Task 3 (WASM window ask) is the orchestrator's: this plan did not print or run it; nothing WASM ran (the native rehearsal with `--expect-tree` ran the native runner only).
- `W5` asked to "fix the real bug"; there is none in the clean tool (stated with the evidence in the response).

### Authentication gates

None.

## Not tested (stated)

Any WASM or WASI run (including the real path of `--snapshot-selftest` and its `--expect-tree` on the WASI target beyond the refusal); hardware, accuracy or compatibility; the scheduled lane; the sidecar's `chunk_index` and `audio_boundary_clock` beyond range checks; the default roundtrip run does not exercise the identity gates (the lane runs the control too); the claim-lint is lexical.

## Known Stubs

None.

## Threat Flags

None. The only new executable surface is a read-only tree-hash gate on a refused path and a tighter cross-check in the runner's resume path.

## Notes for the orchestrator

- The WASM window ask is yours to print with `/bin/bash scripts/wasm-window-ask.sh` on the clean final HEAD after the last commit (it carries `--expect-tree <tree>`); this plan did not run it. Any later commit invalidates the printed hash.
- STA-01 and DBG-01 rows read "native done, WASI pending owner window" with evidence pointers; flip the native part at the Phase 11 close.
- Wall budget left for later plans: 2.7 s idle; measure first, fallback is the scheduled lane.

## Self-Check: PASSED

Created files exist (`11-VERIFIER-RESPONSE.md`, this summary); commits d57c595, 2b89695, 67effe7, 97513df, 1f8549a, 67799fa, f5d7e57, 1643801, ca67711 and d291ebf are ancestors of HEAD; the final lane passed 52/52 at ca67711.
