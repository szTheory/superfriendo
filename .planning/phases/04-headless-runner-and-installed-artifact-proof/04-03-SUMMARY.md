---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "03"
subsystem: testing
tags: [installed-package, asan, ubsan, s0, cmake, ctest]

# Dependency graph
requires:
  - phase: 04-headless-runner-and-installed-artifact-proof
    provides: moved package manifest, package-bound runner evidence, and generated S0 workload from plans 04-01/02
provides:
  - Moved sanitized runner and independent installed-package consumer proof over the same S0 recording
  - Installed-header S0 lifecycle, buffer, refusal, and allocation-failure coverage
  - Exact consumer CTest inventory with applied active-session and skip controls
affects: [04-04, package-install, installed-consumer, s0-api]

# Actuals (#2632), measured from 48,184 diff characters / 4.
actuals:
  tokens: 12046
  tasks: 2
  commits: 2
commits: 2
plan_head_before: 48ec25bce1eee21c31b87d261373e9483ef5c4d2
plan_head_after: e91e4be342b10064626031f8dea79c695d5093bf

# Tech tracking
tech-stack:
  added: []
  patterns:
    - Verify sanitizer compile instrumentation for each installed runner and consumer host translation unit.
    - Drive S0 ownership and buffer contracts only through the moved package's installed header.
    - Compare sorted CTest names without deduplication or auto-blessing; detect skip output explicitly.

key-files:
  created: [checks/installed-runner.sh]
  modified:
    - CMakeLists.txt
    - checks/build-relocate.sh
    - checks/consumer-ctest.sh
    - checks/tests.expected
    - consumer/CMakeLists.txt
    - consumer/tests/contract.c
    - docs/checks.md
    - docs/runner.md
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-SOURCE-AUDIT.md

key-decisions:
  - "Compile the existing ASan+UBSan flags into every installed runner host translation unit, and assert those flags in the compile database."
  - "Keep S0 contract checks in the installed consumer; do not add facade debug symbols or another machine implementation."
  - "Keep counted-silence S0 evidence scoped to the current model; it does not establish waveform or hardware accuracy."

patterns-established:
  - "A moved package proof requires the original prefix to be absent and the separately configured consumer to import from the moved prefix."
  - "Consumer inventory comparison retains duplicate names so missing or duplicate CTest registrations cannot be hidden by sorting."

requirements-completed: [PKG-01, PKG-02, PKG-03, COR-08]

coverage:
  - id: D1
    description: "The installed sanitized runner and a separate consumer replay the same S0 recording through the genuinely moved package and match semantic assertions, three replay digests, and four raw outputs."
    requirement: PKG-01
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-installed /bin/bash checks/installed-runner.sh --selftest"
        status: pass
    human_judgment: false
  - id: D2
    description: "The installed header's S0 lifecycle, null/small/exact copy-out, zero-sample audio, allocation failure, and refused reload behavior are checked against sentinels, allocator accounting, and peer observations."
    requirement: COR-08
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-installed /bin/bash checks/consumer-ctest.sh (52 exact cases)"
        status: pass
    human_judgment: false
  - id: D3
    description: "The CTest inventory rejects an absent expected case and detects a real active-session divergence and a CTest return-77 skip."
    requirement: PKG-03
    verification:
      - kind: integration
        ref: "checks/consumer-ctest.sh --control (expected ctest.inventory refusal); positive consumer-ctest control run"
        status: pass
    human_judgment: false

# Metrics
duration: 40min
completed: 2026-11-12
status: complete
---

# Phase 4 Plan 3: Moved Sanitized Consumer and API Contract Summary

**The genuinely moved sanitized runner and separate consumer now prove one S0 workload, with installed-header lifecycle coverage and exact CTest inventory controls.**

## Performance

- **Duration:** 40 minutes
- **Started:** 2026-11-12T08:28:59Z
- **Completed:** 2026-11-12T09:09:00Z
- **Tasks:** 2
- **Files modified:** 10

## Accomplishments

- The installed runner and independently configured consumer used the moved package and the same original S0 recording. Their semantic assertions, three replay digests, and raw progress, video, audio, and stream outputs matched. The existing copied-prefix, source-runner substitution, missing-runner, tampered-manifest, and corrupt-payload controls were rejected.
- The relocated build now compiles ASan+UBSan into the runner host translation units as well as the installed library. The checker inspects each runner and consumer compile command. The saved pre-fix flags and source/package identity show that the prior runner compilation had no sanitizer compile flags.
- The installed-header CTest inventory now covers S0 report and lifecycle cases, null progress output, video/audio size boundaries, zero-sample NULL audio, truncated reload preservation, and create/load allocation failures. A real active-session divergence and return-77 CTest skip are both detected.

## Task Commits

1. **Task 1: Prove one moved sanitized runner and independent consumer recording end to end** - `a6cafad` (`feat`)
2. **Task 2: Prove installed API ownership and transactional lifecycle failures** - `e91e4be` (`test`)

The summary and state metadata are committed after this file is verified.

## Files Created/Modified

- `checks/installed-runner.sh` - Proves the moved installed runner and separate consumer on the same recording, including current package evidence and refusal controls.
- `checks/build-relocate.sh`, `CMakeLists.txt` - Require and verify sanitizer compilation for each runner and consumer host translation unit.
- `consumer/tests/contract.c`, `consumer/CMakeLists.txt`, `checks/tests.expected` - Add installed-header S0 behavior and exact CTest registration.
- `checks/consumer-ctest.sh` - Runs the exact inventory, active-session divergence control, skip control, and refusal exit checks.
- `docs/checks.md`, `docs/runner.md` - Document the installed check and caller ownership behavior.
- `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-SOURCE-AUDIT.md` - Records new CMake fixture fields and test controls.

## Decisions Made

- Sanitizer evidence requires compile flags on the executable's host code, not only an instrumented library or sanitizer runtime at link time.
- S0 contract coverage stays in the existing installed consumer and tests the existing facade without adding public debug exports.
- The S0 audio bytes remain a counted-silence model. These checks make no waveform, hardware-accuracy, or release claim.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 2 - Missing Critical] Instrumented the installed runner host code with the existing sanitizers**
- **Found during:** Task 1 (moved sanitized runner proof)
- **Issue:** The root `xkq-run` target had sanitizer link flags but did not compile its host translation units with the existing ASan+UBSan flags.
- **Fix:** Applied the existing sanitizer compile flags to `xkq-run` and made the relocation checker verify the runner and independent consumer translation units individually. Preserved the pre-fix flags and source/package identity before rebuilding.
- **Files modified:** `CMakeLists.txt`, `checks/build-relocate.sh`
- **Verification:** The final moved-package selftest passed, and its compile-database assertions verified every runner and consumer host translation unit.
- **Committed in:** `a6cafad`

**Total deviations:** 1 auto-fixed (Rule 2)
**Impact on plan:** Required to make the claimed sanitizer proof real; no new tools, dependencies, or public APIs were added.

## TDD Gate Compliance

No behavioral RED result is claimed. Task 1 added an integration proof around behavior built in plans 04-01/02; the preserved pre-fix evidence records missing sanitizer compilation, not a failing behavioral test. Task 2 added coverage for existing S0 facade behavior and did not require a production behavior change, so no source defect was manufactured to create a RED. The project TDD mode is disabled; the task-level TDD annotations were not backed by RED commits, and this sequencing gap is recorded explicitly.

## Issues Encountered

The synthetic CTest skip control initially used CMake configure-file syntax in a raw CTest file, then a relative path. Both fixture issues were corrected. The final return-77 control was reported as skipped and detected by the wrapper; the product test suite passed all 52 cases.

## User Setup Required

None - no external service configuration is required.

## Next Phase Readiness

Plan 04-03 is complete and does not close Phase 4. Plan 04-04 still owns the pending audio interpretation decision; no waveform/APU scope or RUN-04 closure is claimed here. Missing WASI build tooling, G5 hosting authority, full required-lane runtime qualification, and throughput/hosted windows remain pending as already recorded.

---
*Phase: 04-headless-runner-and-installed-artifact-proof*
*Completed: 2026-11-12*

## Self-Check: PASSED

- Summary file exists at `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-03-SUMMARY.md`.
- Task commits `a6cafad` and `e91e4be` are ancestors of the current branch head.
