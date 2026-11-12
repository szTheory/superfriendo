---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "09"
subsystem: runtime-qualification
tags: [c17, cmake, runtime-window, throughput, evidence]
requires:
  - phase: 04-headless-runner-and-installed-artifact-proof
    provides: candidate-bound required-lane and throughput windows
provides:
  - exact record of the consumed required-lane and throughput windows
  - focused corrections for failure causes exposed by the required lane
  - explicit pending disposition for the aggregate runtime gate
affects: [04-10]
actuals:
  tasks: 2
  commits: [b4923dd]
tech-stack:
  added: []
  patterns: [portable C17 with CMake, immutable-source scratch controls, separate runtime and throughput evidence]
key-files:
  created:
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md
  modified:
    - checks/build-relocate.sh
    - checks/check-ledger.sh
    - checks/check-names.sh
    - checks/ci-workflow.sh
    - checks/core-mutants.sh
    - checks/core-purity.sh
    - checks/core-tests.sh
    - checks/facade-imports.sh
    - checks/language-record.sh
    - checks/perf-throughput.sh
    - checks/poison-differential.sh
    - checks/s0-replay.sh
    - checks/wasm-core-object.sh
    - checks/wasm-replay.sh
    - scripts/phase4-runtime.sh
    - tests/checks/relocate-build-reuse.sh
    - docs/performance.md
    - docs/decisions/phase4-runtime-windows.md
    - docs/decisions/phase4-second-target.md
    - .planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md
key-decisions:
  - "The approved required-lane run failed and its one-run window is consumed; there is no retry."
  - "The three approved equal-workload throughput samples passed, but they do not clear aggregate required-lane timing."
  - "Keep the required runtime todo pending until a new exact run passes or the owner makes an explicit phase-exit disposition."
patterns-established:
  - "Make only disposable copies writable before planting controls; preserve immutable snapshots."
  - "Keep executable WASI evidence outside the canonical runner's disposable build/check output."
requirements-completed: []
coverage:
  - id: D1
    description: "Run the one approved required candidate and preserve its actual outcome."
    requirement: PRF-10
    verification:
      - kind: runtime
        ref: "build/evidence/phase4-runtime-e9b43808e85a/required.log"
        status: fail
    human_judgment: false
  - id: D2
    description: "Measure exactly three approved throughput samples on the same installed workload."
    requirement: PRF-10
    verification:
      - kind: runtime
        ref: "build/evidence/phase4-runtime-e9b43808e85a/throughput-metadata.txt"
        status: pass
    human_judgment: false
duration: not recorded
completed: 2026-11-12
status: complete
---

# Phase 4 Plan 09: Throughput passed; required-lane qualification remains open

The approved candidate was measured exactly once for the required lane and
exactly three times for throughput. The throughput set passed its identity and
semantic checks. The required lane failed row checks and exceeded the unchanged
loaded budget, so its consumed allowance was not retried and Phase 4 is not
qualified.

## Results

- Candidate commit: `e9b43808e85a71038c49abb638bf42eb7f78be65`.
- Candidate tree: `ef8fe586d6267e0e1b43b31930fc77908a6b2c2b01979d4b42529693e003fdd8`.
- Required command: `/bin/bash scripts/check.sh --lane required --require-clean`.
- Required result: exit 3 after 555.93 seconds, 26/42 required rows passed,
  26 controls passed, and the 240-second loaded target was exceeded by 315.93
  seconds. `check-rights` timed out at its existing 120-second row limit.
- Throughput: three fresh approved runs passed semantic assertions and identity
  checks. They advanced 100,004 master clocks, observed one frame, 149 audio
  samples and 74 audio chunks. Rates were 14,899,284, 15,931,814 and 16,589,913
  master clocks per host second. Digests and complete source/package/profile/
  workload identities are recorded in `04-RUNTIME.md` and ignored local logs.
- The runtime todo remains pending. Throughput is a separate measurement and
  does not qualify the required lane or establish hardware accuracy.

## Focused corrections after measurement

The failed run exposed immutable snapshot copies that controls tried to mutate,
cleanup collisions from read-only WASI output under `build/check`, package-path
expectations that omitted installed files, and two S0 negative checks that
expected redundant report lines instead of the actual assertion detail. The
working tree now makes only disposable control copies writable, keeps WASI
output under `build/evidence`, expands the exact package inventory, fixes the
two assertion checks, canonicalizes relocation paths, and verifies synthetic
relocation/build reuse rows. These focused positives and planted-fault controls
pass; they are not evidence that a full required lane passes.

The rights-history timeout remains unresolved. No timeout, aggregate target,
check set, control, mutant, concurrency level or throughput threshold changed.
There was no production optimization, full-lane retry, WASI replay rerun or
hosted run.

## Validation

Focused controls passed for the changed copy/permission, package, replay,
relocation, throughput-control, workflow-title and WASI-output behavior. The
relocated build helper now accepts only `XKQ_CORE_IMPL=c` and refuses a Rust
request before tool lookup; the poison differential considers only the C core.
Its synthetic relocation test proves the Rust request stops before CMake.
fourteen core semantic mutant sets plus the `none` case passed. Inventory,
claim, Bash 3.2 compatibility, runtime plan-check, CI policy selftest,
throughput arithmetic selftest, WASI static plan-check and rights-history scan
are recorded in the current execution log. Final checker-history and review
results are recorded before commit.

## Remaining gates

- PRF-10 remains pending because the required lane failed its row checks and
  unchanged aggregate budget. A new candidate requires diagnosis of the
  `check-rights` timeout, independent review and a new exact owner-approved
  one-run window.
- Hosted FND-05/FND-06 remain pending. No repository upload or hosted run
  occurred; the GitHub connector lacks repository creation and full-history
  push, and hosted execution requires a separate runtime-window decision.
- The 04-06 WASI replay passed historically, but canonical cleanup removed its
  detailed `evidence.tsv`. No replay rerun is authorized.
- The model remains `candidate-not-qualified`, `profile_scoped_claims=none`,
  `audio=silent-count-model`, `apu-port-shortcut=open-bus`, and
  `ipl=not-executed`.

## Next actor

Continue Plan 10's local evidence review and installed-consumer handoff. Stop
before repository creation/upload or hosted execution unless the required
connector capability and separate runtime authority are available. Do not
advance to Phase 5 while Phase 4's blocking evidence and owner gates remain
unresolved.

---
*Phase: 04-headless-runner-and-installed-artifact-proof*
*Updated: 2026-11-12*
