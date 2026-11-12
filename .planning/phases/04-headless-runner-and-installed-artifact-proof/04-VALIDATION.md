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

Planner must replace this requirement seed with one accountable row per actual
task, including plan/wave, threat reference, secure behavior, exact automated
command, existence/Wave-0 prerequisite and pending status.

| Requirement | Behavior and intended evidence | Initial status |
|---|---|---|
| RUN-01 | Installed runner reads bounded content/recording, returns proper exit and separate raw streams/progress | pending |
| RUN-03 | Guest semantic result precedes repeatability digests; wrong expectations visibly fail | pending |
| RUN-04 | Scope decision pending: synthetic observer signal/shape controls versus machine waveform production | owner clarification pending |
| RUN-05 | Same workload executes natively and on second target; digests match; object compile alone insufficient | missing linker/sysroot gate |
| PKG-01 | Library/header/runner/SHA-256 manifest installed and genuinely relocated | pending |
| PKG-02 | Separate moved-prefix consumer under sanitizers; runner and manifest use moved installed bytes | pending |
| PKG-03 | Concrete consumer-needed identity/version fields remain distinct | pending |
| COR-08 | Installed API lifecycle, ownership, null/small buffers and failed-load preservation | pending |
| FND-05 | Hosted required job invokes canonical command; each additional job has distinct failure class | G5 pending |
| FND-06 | Actual CI run critical-path review preserves distinct checks/evidence | G5/run evidence pending |
| PRF-10 | Identified equal-workload throughput report; bottleneck evidence before optimization | bounded window pending |
| Runtime carry-over | Explicit Phase 4 disposition of required-lane timing under unchanged targets and controls | bounded window pending |

## Wave 0 Requirements

- [ ] New or extended runner/raw-stream positive and negative-control rows registered.
- [ ] Original synthetic audio oracle fixtures and signal controls, subject to actual scope decision.
- [ ] Package/manifest identity and relocation controls built on the existing moved-prefix path.
- [ ] Second-target executable build/runtime and exact prerequisite/tool acquisition decision.
- [ ] Hosted CI authority plus canonical workflow/control checks before actual hosted run.
- [ ] Separate throughput and harness wall-time commands/workload identity and scoped run proposal.

No new test framework, dependency, tool installation or runtime experiment is
authorized by this draft. Planning can proceed with explicit blocked prerequisites.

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
