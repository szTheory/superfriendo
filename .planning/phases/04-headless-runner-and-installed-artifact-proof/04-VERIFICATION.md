---
phase: 04-headless-runner-and-installed-artifact-proof
verified: 2026-12-02
status: passed
score: 5/5 success criteria verified, 11/11 requirements complete
---

# Phase 4 Verification

Goal-backward check of the five ROADMAP success criteria against retained repo
evidence. No required lane, throughput, hosted or WASI run was started for this
verification; only read-only and cheap checks ran. No code or workflow changed.

## Checks run in this verification (HEAD 27022c3 plus docs)

| Check | Result |
|---|---|
| `checks/inventory-lint.sh` | ok |
| `checks/claim-lint.sh` | pass (allow-escapes=0) |
| `checks/bash32-compat.sh` | pass |
| `checks/ci-workflow.sh --selftest` | pass (config-only) |
| `checks/ci-workflow.sh --authority-check` | refuses with `ci.authority.runtime-window-consumed`: expected, no window remains granted |
| `checks/check-rights.sh --history` | clean (460 files, 1197 blobs) |
| `scripts/tests/lane-accounting.sh` | all 4 cases ok |
| `checks/ci-workflow.sh --evidence-check` on hosted artifact 46794378889 | pass ("42 rows, all controls passed") when run from a detached checkout of `b614af9`; at later HEAD it correctly refuses `evidence.local-commit-mismatch` (by design, R9b) |

## Success criteria

| # | Criterion | Verdict | Evidence |
|---|---|---|---|
| 1 | Headless runner returns exit code and separate progress, raw video, raw audio; semantic replay assertions beside digests; digest-only labelled repeatability; audio controls catch silent, missing, truncated, stuck | PASS (observer-only scope) | 04-01/04-04 summaries; 04-HANDOFF (guest verdict `600d`, assertions, separate stream digests labelled repeatability); `docs/decisions/phase4-audio-scope.md`; `checks/audio-observer.sh --selftest` (16 cases) re-confirmed 2026-12-01. S0 audio is counted silence; no waveform claim (Phase 7). |
| 2 | Relocatable package built, moved, consumed by moved consumer under sanitizers; library, header, runner, SHA-256 manifest; neutral identifiers; no ABI promise; ownership, failure, lifecycle, small/null buffers, failed load preserves session; distinct identifiers | PASS | 04-02/04-03 summaries, 04-VALIDATION; retained moved package manifest `3573d80f...` matching its run manifest; header experimental, no ABI promise; installed-runner, package-manifest and consumer rows in the 42/42 lane passes. |
| 3 | Native and a second target replay the same recording to identical digests; determinism control, no browser claim | PASS | 04-RUNTIME.md "RUN-05 WASI replay re-run" (2026-12-01, Q4 grant): four equal digest pairs, both exit 0, `determinism_control_only`. Original 04-06 evidence file had been cleaned; the re-run replaced it. |
| 4 | Hosted CI runs the same canonical command; each extra job names a distinct failure class; recorded critical-path reading with low-risk savings | PASS | Run 46794378889 (window 4, `b614af9b71dd`): `scripts/check.sh --lane required --require-clean`, 42/42 and 42 controls, lane 61 s, job 1m26s; retained artifact passes `--evidence-check`. Critical path and savings candidates (push trigger duplicate, 15 s LLVM install) in 04-CI-REVIEW.md "Hosted run result 4", none applied. Three earlier hosted failures recorded as history. |
| 5 | Performance lane on identified equal workloads outside the PR gate; no optimization without measured bottleneck | PASS | 04-RUNTIME.md: three throughput samples on 2026-11-12 and three on 2026-12-01 (25.4M, 31.1M, 29.6M master clocks per host second) on one workload; required lane carry-over qualified at 98.17 s loaded vs 240 s ceiling (42/42 rows and controls). |

## Requirements

RUN-01, RUN-03, RUN-04, RUN-05, PKG-01, PKG-02, PKG-03, COR-08, FND-05, FND-06 and
PRF-10 are marked Complete in REQUIREMENTS.md; each matches the evidence above.

## Honest limits (not failures)

- The hosted run executed tree `b614af9b71dd`, not the locally qualified `5278d4bd54dc` tree. Delta since then is workflow, checker and docs only; no source, header, library, runner or profile input changed.
- The installed package identity in 04-HANDOFF is bound to `5278d4bd54dc` (manifest `3573d80f...`); no package was rebuilt at the hosted commit because that needs a run mode.
- Idle 150 s lane target never measured (loaded 98.17 s locally; 61 s hosted, single sample, reported not enforced).
- RUN-04 is observer-only; RUN-05 is a determinism control only; no browser, hardware-accuracy, ABI, release or public-visibility claim. The profile stays `model-not-qualified`.
- 04-VALIDATION.md still carries `status: draft`, `nyquist_compliant: false`; this is bookkeeping and is not claimed as Nyquist coverage.
- Gates G6-G11 are untouched; extra push-triggered hosted run 46794379679 occurred when Actions was enabled (about $0.65 of the $5 cap used).
