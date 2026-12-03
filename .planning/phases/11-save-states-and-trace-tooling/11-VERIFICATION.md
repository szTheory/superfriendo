---
phase: 11-save-states-and-trace-tooling
verified: 2026-12-03T02:00:00Z
status: passed
score: 3/3 must-haves verified (SC1 native, and under WASI for one recording only: determinism control, not portability)
covered_files:
  - ".planning/phases/11-save-states-and-trace-tooling/11-01-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-01-SUMMARY.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-02-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-02-SUMMARY.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-03-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-03-SUMMARY.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-04-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-04-SUMMARY.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-05-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-05-SUMMARY.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-06-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-06-SUMMARY.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-07-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-07-SUMMARY.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-08-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-08-SUMMARY.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-09-PLAN.md"
  - ".planning/phases/11-save-states-and-trace-tooling/11-09-SUMMARY.md"
  - "c/core/snap.inc"
  - "checks/mutants.tsv"
  - "checks/snapshot-roundtrip.sh"
  - "checks/trace-determinism.sh"
  - "checks/trace-diff-mutants.tsv"
  - "checks/trace-diff.sh"
  - "claims/debug-trace-001.claim"
  - "claims/state-snapshot-001.claim"
  - "consumer/replay.c"
  - "consumer/trace.h"
  - "consumer/trace_diff.c"
covered_digest: "v4:sha256:458105180209f7992126f5bcbed2398d7704a60c7a0eabd48d7920e2c1ddc77a"
behavior_unverified: 0
overrides_applied: 0
---

# Phase 11: Save States and Trace Tooling Verification Report

> Digest note 2026-12-03 (milestone 3 close): `covered_digest` was stale (stored `v4:sha256:c72d48a696`) because `claims/state-snapshot-001.claim` and `claims/debug-trace-001.claim`, both in `covered_files`, were edited in 181a425 to record the one WASI window, after the digest was written. Regenerated with `gsd-tools verification fingerprint` over the same declared files; no verdict, score or evidence in this report changed. Nothing in the repo's own checks reads this field; only the GSD tooling does....

**Phase Goal:** A deterministic, versioned snapshot and a trace/diff tool exist for the modelled machine, native and WASI.
**Verified:** 2026-12-03 (tree at 0a4562a, clean, `git status --short` empty)
**Status:** passed (updated 2026-12-03 after the owner WASM window; originally human_needed: native half delivered, WASI half stopped at the owner gate)
**Re-verification:** No, initial verification (the earlier fresh-context verification in `11-INDEPENDENT-VERIFICATION.md` is an input, not this report)

## Update 2026-12-03: WASI window consumed, status passed

The owner approved ("follow ur recs") and the window ran ONCE on `37678e6` (tree sha256 `88561b30...5a8d`): `checks/wasm-replay.sh --snapshot-selftest --expect-tree ...`, 19.79 s, exit 0, PASS. WASI chunk-60 and final snapshots equal the native bytes; the WASI resume from the native snapshot reproduces them; four control kinds were rejected as designed. Record: `docs/decisions/phase11-wasm-window-2026-12-03.md`; hashes and key lines: `docs/evidence/phase11-wasm-window-digest.md`. I read the run record in the main session summary and the committed digest; I did not re-run it (window consumed). Scope: a determinism control for ONE recording, not portability; a trace under WASM is not tested. The sections below are the original 2026-12-03 verification text, kept as written, with rows 1b and STA-01 superseded by this update.

## Verdict (original)

The native half of STA-01 and DBG-01 is delivered and I found no defect that falsifies it. The WASI half of the goal ("native and WASI") and of ROADMAP SC1 ("natively and under WASI") is NOT achieved and is not claimed: it is prepared and rehearsed natively only, and no WASM run exists. The ROADMAP text itself says "native done, WASI pending owner window", so the closure is honest, but the phase goal as worded is only half met until the owner window runs. No gap blocks closing the phase at the owner gate; the gap that blocks calling STA-01 plain Complete is the WASI window.

## Observable Truths

| # | Truth (ROADMAP SC) | Status | Evidence |
|---|--------------------|--------|----------|
| 1a | Versioned snapshot round-trips natively: snapshot + replay of the remainder equals straight-through replay | VERIFIED | Ran `checks/snapshot-roundtrip.sh` here: four points (dma20, mid60, queued1, after100) each `ok ... final snapshot equal, idempotent`, ending `SNAPSHOT-ROUNDTRIP ok points=4 ... streams=progress,video,audio final-snapshot idempotence`. Snapshot API is in `include/xkq/xkq.h` (`xkq_snapshot`, `xkq_restore`, format id `xkq-save-v1`, no cross-version promise); `snap.inc` is the core implementation; `inventory.tsv` has required rows `snapshot-roundtrip` and `consumer-ctest` plus facade cases `snapshot-*` / `restore-*` in the s0-replay case list. |
| 1b | Same, under WASI (needs its own owner window with the exact hash) | VERIFIED for one recording (superseded 2026-12-03: window consumed on 37678e6, PASS; originally NOT RUN) | `checks/wasm-replay.sh --snapshot-selftest` exists; its WASM path has never executed (no wasi-sdk or wasmtime run). Only `--plan-check` and `--native-rehearsal` ran, and the rehearsal says it is "not a WASM run and not portability evidence". Routed to human verification. This is a stop at an approval gate, not a defect. |
| 2 | Trace and diff tooling reports the first divergence between two runs with a negative control | VERIFIED | Ran `checks/trace-diff.sh` here: `scenarios=48`, 21 tool mutants each failing exactly their declared scenario set, `TRACE-DIFF ok scenarios=48 mutants=21`. `--control` ends `FAIL-REASON: trace.diff-misses` (planted first-column-only tool is caught by `digit-clock`). `trace-determinism` (required) covers the writer with planted writers; the `xkq_trace_read` entry is in the public header. Not run here: `trace-determinism.sh` itself (read from the 11-09 lane record). |
| 3 | Claims state profile, rung and not_tested lines; no hardware claim | VERIFIED | Read both claims: `state-snapshot-001` and `debug-trace-001` are `profile=diagnostic-only`, `rung=L0`, each with an explicit "not a statement about any hardware" line, a no-native-vs-WASM line, and caveat-first limits. `claim-lint` clean; `claims-report --check`: `15 claim sections match`. The WASI half is not cited as evidence anywhere. |

**Score:** 2/3 truths verified fully; SC1 is verified natively and not run under WASI (0 behavior-unverified).

## Required Artifacts / Key Links

| Artifact | Status | Details |
|----------|--------|---------|
| `c/core/snap.inc`, `c/facade/facade.c`, `include/xkq/xkq.h` | VERIFIED, wired | Snapshot/restore/trace entries declared in the header; used by consumer contract cases and the runner |
| `consumer/replay.c`, `consumer/trace.h` | VERIFIED, wired | Runner `--snapshot-at/--snapshot-out/--resume/--trace`; resume cursor now derived from the snapshot (`next_event == events_applied + queue count`), control `next-event-tampered` ran and ended as designed |
| `consumer/trace_diff.c` | VERIFIED, wired | Row `trace-diff` (required) with 48 scenarios and 21 mutants |
| `checks/mutants.tsv` | VERIFIED | Preflight run here: `91 mutants, 1 survival control; source edits and expected cases verified`, rc 0 (DEV2-M7 ceiling 91 reached; no room for another `c/**` mutant without a new ruling) |
| `claims/state-snapshot-001.claim`, `claims/debug-trace-001.claim` | VERIFIED | Present, linted, in the generated report |
| `scripts/wasm-window-ask.sh`, `checks/wasm-replay.sh --snapshot-selftest` | PRESENT, not exercised under WASM | `--expect-tree` binds the window to the tree hash; printer refuses a dirty tree |

## Behavioral Spot-Checks (run here, `/bin/bash`)

| Behavior | Command | Result | Status |
|----------|---------|--------|--------|
| Mutant table consistent | `checks/core-mutants.sh --preflight` | 91 mutants, rc 0 | PASS |
| Snapshot round trip | `checks/snapshot-roundtrip.sh` | `ok points=4` | PASS |
| Round trip controls | `checks/snapshot-roundtrip.sh --control` | `next-event-tampered` refused `resume.accumulator next_event`, ends `FAIL-REASON: snapshot.roundtrip-differs` (expected) | PASS |
| Diff tool + mutants | `checks/trace-diff.sh` / `--control` | `ok scenarios=48 mutants=21`; control `trace.diff-misses` | PASS |
| Claim lint / inventory lint | `checks/claim-lint.sh`, `checks/inventory-lint.sh` | clean / ok | PASS |
| Rights history scan | `checks/check-rights.sh --history` | `RIGHTS clean files=691 blobs=1727` | PASS |
| Claims report reproduces | `checks/claims-report.sh --check` | 15 sections match | PASS |
| Required lane (not re-run) | `scripts/lane-budget.sh --plan 11-09` per `11-VERIFIER-RESPONSE.md` | PASS 52/52, 52 controls, 140.10 s at load 6.56 idle (ceiling 150 s, wall delta +37.3 s of +40 s) | READ, not reproduced |
| Full mutant sweep, trace-determinism, core-tests, WASI | not run (cost / forbidden) | read from lane and response records | READ |

## Requirements Coverage

| Requirement | Status | Evidence |
|-------------|--------|----------|
| STA-01 | SATISFIED, narrowed (native; WASI for one recording, determinism control; originally NATIVE SATISFIED, WASI PENDING) | SC1a verified; SC1b stopped at owner window. Recommend keeping "Pending: native done, WASI pending owner window"; do not mark plain Complete. |
| DBG-01 | SATISFIED (native; narrowed scope) | SC2 and SC3 verified. The requirement text names no WASI half; the claim declares native-versus-WASM trace equality as not tested. Recommend marking native part done; whether to close DBG-01 outright is an orchestrator call because the phase goal says "native and WASI". |

No orphaned requirements: ROADMAP lists exactly STA-01 and DBG-01.

## Anti-Patterns

No debt markers (TBD/FIXME/XXX) found in the checks I ran; `claim-lint` and `inventory-lint` are clean. Debt in the mutant ceiling is declared, not hidden.

## Proven and not proven

Proven (reproduced here or by the independent verifier and still true at HEAD): native snapshot/resume equality at four capture points with five-plus controls; refusal of tampered resume cursor; diff tool first-divergence behaviour on 48 hand-written scenarios with 21 tool mutants; mutant table consistent (91); claims lint-clean, report in sync, rights history clean.

Not proven: any WASM/WASI behaviour (including fuel use, which is hand-argued, unmeasured); the lane PASS and timings at HEAD (read, not reproduced, one lane run on `ca67711`; later commits are docs only per git log, but I did not diff); the `trace-determinism`, `core-tests` and full mutant-sweep results at HEAD (read); anything about hardware save states.

## Residual limits (all declared in claims or docs, none hidden)

1. Independence of the earlier verifier was context freshness only (same model family, one-commit clone, so its history scan was not independent); the 10 warnings were dispositioned in `11-VERIFIER-RESPONSE.md`, the one behavioural defect (W1) was fixed with a control.
2. Surviving `consumer/` code (runner capture, resume, trace writer) is guarded by controls, not mutants (mutant table covers `c/**` only); DEV2-M7 ceiling of 91 is reached.
3. Several identity gates and a shifted-offset guard are exercised only under `--control`, not the default run (the lane row always runs the control).
4. Resumed runs are not traced and report tail digests only; a one-clock event shift may not diverge in any step column; trace steps are advance calls, not instructions; audio comparison proves counts of an all-zero stream; the CRC-32C is accidental-damage protection only; the validator admits `dsp_wr_flag` 1.
5. Fuzz is seeded, scheduled only and cited by no claim. `claim-lint` is a lexical tripwire.
6. The lane is within budget by a thin margin (2.7 s of the +40 s idle budget left; margin smaller than run-to-run spread). Phase 12 must measure first.

## Human Verification Required

COMPLETED 2026-12-03: the item below was approved and run once (see the update at the top). Kept as the original text.

### 1. Owner WASM window (snapshot half)

**Test:** On the clean final HEAD run `/bin/bash scripts/wasm-window-ask.sh`, read the ask, give a one-line yes quoting the hash, then run the printed `checks/wasm-replay.sh --snapshot-selftest --expect-tree <hash>` once (wasi-sdk-27.0, wasmtime 50.0.1, about 30 to 40 s, no retry).
**Expected:** Native and WASI snapshot-plus-resume digests agree; a failure is a recorded finding.
**Why human:** WASM runs require an owner-approved window with the exact hash; not approved, not run.

## Gaps Summary

No open item. The single former open item (the WASI half) was closed by the consumed window of 2026-12-03; SC1 and the phase goal are met natively and under WASI for one recording, as a determinism control only.

---

_Verified: 2026-12-03_
_Verifier: Claude (gsd-verifier)_
