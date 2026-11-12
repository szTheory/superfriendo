---
phase: "04"
slug: "headless-runner-and-installed-artifact-proof"
status: draft
nyquist_compliant: false
wave_0_complete: false
created: "2026-11-12"
---

# Phase 4 — Validation Strategy

## Test Infrastructure

Use the existing Bash inventory/control runner, C17 semantic tests and CMake/CTest
installed consumer. No new framework is selected. Canonical required command:
`/bin/bash scripts/check.sh --lane required --require-clean`.

Focused commands must be assigned to actual new/extended inventory rows by the
planner; no measured sub-30-second aggregate latency is promised. Read the
research requirement map and reuse installed consumer checks. New commands must
exist before their plan consumers run; missing tools/evidence fail visibly.

## Sampling Rate and Resource Stops

- The original `$gsd-autonomous --from 2` request and resumed Phase 4 go-ahead
  authorize routine local implementation, required focused builds/tests, reviews,
  fixes and bounded retests without per-command approval. Read-only plan-authoring
  limits do not impose a new stop on this local execution. Pending audio scope,
  exact missing-tool acquisition, G5 external writes/hosted resources and consumed
  full-run/performance windows retain their separate actual-owner gates.
- After a behavior change: its focused positive and meaningful negative controls,
  under the existing approved scope; background execution, at most four jobs.
- After documentation/planning changes: static structure/reference/diff checks.
- Do not automatically repeat the full lane after every wave or metadata edit.
- The existing full-run retry stop is retained. A new required-lane, second-target
  execution or throughput window must be concretely scoped and authorized when
  it crosses an existing stop or missing-tool authority gate. Runtime length
  alone is not a permission gate for otherwise authorized focused checks.
- Preserve 150s idle / 240s loaded numeric targets, row timeouts, all existing
  checks/controls and fourteen core mutants plus none. The historical 319.13s
  result stays over; Phase 3 exit deferral is not Phase 4 runtime qualification.
- Measure emulated throughput on equal content/recording/profile/output separately
  from harness wall time. No unmeasured performance threshold or optimization.

## Per-Task Verification Map

Ten executable plans contain 23 actual tasks. Each verify includes a fails_when
sibling immediately after automated, naming the attributable negative/control seam. All rows below are plans,
not evidence. Preparation checks in 05/07/08 are explicitly non-qualifying for
runtime, hosted CI or performance.

| Task | Wave | Requirements | Threat ref | Secure behavior / capability | Exact automated command | Prerequisite / producer | Status |
|---|---|---|---|---|---|---|---|
| 04-01-01 | 1 | RUN-01, RUN-03 | T-04-01, T-04-02 | Run one original S0 recording through the installed runner into separate files | `/bin/bash checks/runner-output.sh --happy-path` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-01-02 | 1 | RUN-01, RUN-03 | T-04-01, T-04-02 | Make output publication, failures and competing invocations observable | `/bin/bash checks/runner-output.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-01-03 | 1 | RUN-01, RUN-03 | T-04-01, T-04-02 | Make the runner path a required, documented check | `/bin/bash checks/inventory-lint.sh && /bin/bash checks/runner-output.sh --selftest && /bin/bash checks/claim-lint.sh && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-02-01 | 2 | PKG-01, PKG-03, RUN-03 | T-04-03, T-04-04 | Install one complete hash-manifest package and validate its moved bytes | `/bin/bash checks/package-manifest.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-02-02 | 2 | PKG-01, PKG-03, RUN-03 | T-04-03, T-04-04 | Bind completed run evidence and identity validation to package and workload bytes | `/bin/bash checks/package-manifest.sh --selftest && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-03-01 | 3 | PKG-01, PKG-02, PKG-03, COR-08 | T-04-05, T-04-06 | Prove one moved sanitized runner and independent consumer recording end to end | `/bin/bash checks/installed-runner.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-03-02 | 3 | PKG-01, PKG-02, PKG-03, COR-08 | T-04-05, T-04-06 | Prove installed API ownership and transactional lifecycle failures | `CHECK_OUT=build/check/phase04-installed /bin/bash checks/installed-runner.sh --selftest && CHECK_OUT=build/check/phase04-installed /bin/bash checks/consumer-ctest.sh && /bin/bash checks/inventory-lint.sh && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-04-01 | 4 | RUN-04, RUN-03 | T-04-07, T-04-08 | Exercise one real nonzero synthetic stereo signal through the production observer | `/bin/bash checks/audio-observer.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-04-02 | 4 | RUN-04, RUN-03 | T-04-07, T-04-08 | Add malformed signal controls and accountable inventory | `/bin/bash checks/audio-observer.sh --selftest && /bin/bash checks/inventory-lint.sh && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-04-03 | 4 | RUN-04, RUN-03 | T-04-07, T-04-08 | Record the actual bounded RUN-04 interpretation before closing audio coverage | `/bin/bash checks/audio-observer.sh --scope-record-check` | Actual owner reply; validator produced earlier in this plan | owner-gated, pending |
| 04-05-01 | 4 | RUN-05 | T-04-09, T-04-10 | Produce an executable-target recipe and fail-closed tool preflight | `/bin/bash checks/wasm-replay.sh --plan-check` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-05-02 | 4 | RUN-05 | T-04-09, T-04-10 | Decide the exact project-local WASI toolchain acquisition | `/bin/bash scripts/wasm-toolchain.sh --approval-check` | Actual owner reply; validator produced earlier in this plan | owner-gated, pending |
| 04-05-03 | 4 | RUN-05 | T-04-09, T-04-10 | Acquire and inspect only the approved isolated tool archive | `/bin/bash scripts/wasm-toolchain.sh --selftest-plan && /bin/bash scripts/wasm-toolchain.sh --install-approved && /bin/bash scripts/wasm-toolchain.sh --preflight` | The preceding G1 decision approves this exact archive/path/disk ceiling; network/tool acquisition is allowed only within that recorded scope. | pending, not run |
| 04-06-01 | 5 | RUN-05, RUN-01, RUN-03 | T-04-11, T-04-12 | Run one original S0 recording with the same installed C runner on both targets | `/bin/bash checks/wasm-replay.sh --selftest` | 04-05's exact G1 approval, SDK installation and tool preflight pass; execution is limited to this focused proof, with no new full lane or throughput window. | pending, not run |
| 04-06-02 | 5 | RUN-05, RUN-01, RUN-03 | T-04-11, T-04-12 | Prove mismatched, missing and interrupted target evidence cannot qualify | `/bin/bash checks/wasm-replay.sh --selftest && /bin/bash checks/inventory-lint.sh && /bin/bash checks/claim-lint.sh && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-07-01 | 5 | FND-05, FND-06 | T-04-13, T-04-14 | Prepare one complete canonical hosted path and its local policy controls | `/bin/bash checks/ci-workflow.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-07-02 | 5 | FND-05, FND-06 | T-04-13, T-04-14 | Approve exact private hosting, upload and bounded hosted resource scope | `/bin/bash checks/ci-workflow.sh --authority-check` | Actual owner reply; validator produced earlier in this plan | owner-gated, pending |
| 04-08-01 | 6 | PRF-10, FND-06 | T-04-15, T-04-16 | Prepare one identity-bound throughput path and concrete runtime proposal without running it | `/bin/bash checks/perf-throughput.sh --selftest-math && /bin/bash scripts/phase4-runtime.sh --plan-check` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-08-02 | 6 | PRF-10, FND-06 | T-04-15, T-04-16 | Authorize exact independent runtime windows while preserving failure stops | `/bin/bash scripts/phase4-runtime.sh --approval-check` | Actual owner reply; validator produced earlier in this plan | owner-gated, pending |
| 04-09-01 | 7 | PRF-10, FND-06 | T-04-17, T-04-18 | Run the single approved required candidate and inspect its measured path | `/bin/bash scripts/phase4-runtime.sh --run-required` | 04-08 records an unconsumed owner-approved local full-run window bound to the exact clean candidate/artifacts; all final scoped fixes and reviews are already in that candidate. | pending, not run |
| 04-09-02 | 7 | PRF-10, FND-06 | T-04-17, T-04-18 | Measure approved equal-workload throughput and explicitly disposition runtime debt | `/bin/bash checks/perf-throughput.sh --run-approved && /bin/bash checks/inventory-lint.sh` | A distinct unconsumed three-sample throughput allowance binds the exact candidate/output/workload; any preceding failure stop permits this independent measurement explicitly, otherwise halt. | pending, not run |
| 04-10-01 | 8 | FND-05, FND-06, PKG-02, PKG-03 | T-04-19, T-04-20 | Run the exact approved private CI candidate once and retain its evidence | `/bin/bash checks/check-rights.sh --history && /bin/bash checks/ci-workflow.sh --execute-approved` | Actual G5 authority approves exact private repo/payload/tooling/actions and one hosted run; the hosted runtime allowance is unconsumed and binds the exact final reviewed candidate. Both records must be rechecked immediately before external writes. | pending, not run |
| 04-10-02 | 8 | FND-05, FND-06, PKG-02, PKG-03 | T-04-19, T-04-20 | Seal evidence limits and provide the next consumer's concrete handoff | `/bin/bash checks/ci-workflow.sh --evidence-check && /bin/bash checks/inventory-lint.sh && /bin/bash checks/claim-lint.sh` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |

Read [04-SOURCE-AUDIT.md](04-SOURCE-AUDIT.md) for the exact interface/command
producer map, 15 edge dispositions (nine explicit, six flagged unresolved), seven
descriptor-less flagged-unverified prohibitions and all source/decision coverage.
No missing evidence or material gate is silently treated as passed. Every new
command/mode has a same-task or prior-task producer; no fake tests/core path or
standalone stale newest-lane identity result is used.

## Wave 0 Requirements

- [ ] New or extended runner/raw-stream positive and negative-control rows registered.
- [ ] Original synthetic audio oracle fixtures and signal controls, subject to actual scope decision.
- [ ] Package/manifest identity and relocation controls built on the existing moved-prefix path.
- [ ] Second-target executable build/runtime and exact prerequisite/tool acquisition decision.
- [ ] Hosted CI authority plus canonical workflow/control checks before actual hosted run.
- [ ] Separate throughput and harness wall-time commands/workload identity and scoped run proposal.

This draft grants no new framework/dependency/tool acquisition, external-write
authority or consumed full-run/performance allowance. Routine Phase4 local
implementation and focused verification/review/fixes already have the original
autonomous and current Phase4 authorization; actual material prerequisites remain
explicitly blocked until their owner decisions.

## Manual-Only Verifications

| Decision | Why owner-only | Boundary |
|---|---|---|
| RUN-04 interpretation | S0 is intentionally silent; observer proof differs from waveform production | resolve before requirement closure |
| G1 precise missing tools | Acquisition changes machine/dependency scope | concrete proposal before installation |
| G5 hosting/visibility/actions | Repository upload/hosted resources require authority | completed local workflow before external write |
| Explicit new run window | Existing full-run stop remains | concrete workload, bounds and no-blind-retry proposal |

Routine implementation, focused verification, reviews/fixes and bookkeeping
within an approved scope do not create additional manual gates.

## Validation Sign-Off

- [ ] Every actual task has automated verification or its explicit authority prerequisite.
- [ ] No three consecutive tasks lack feedback.
- [ ] Every missing command/file has an earlier Wave-0 producer.
- [ ] No watch mode or foreground app activation by default.
- [ ] Measured latency is recorded honestly rather than promised.
- [ ] Coverage audit sets nyquist_compliant only from actual final evidence.

Approval: draft; no tests, builds or runtime experiments run during planning.
