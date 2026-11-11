---
phase: 03-s0-vertical-slice
plan: "01"
subsystem: security/testing
tags: [C17, bash, facade, import-guard]

# Dependency graph
requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: "Canonical C17 core object and the real defined xkq_core_debug_set_flat hook"
provides:
  - "Reject xkq_core_debug_* imports before accepting defined production core symbols"
  - "Real-symbol debug import control and old-miss/new-catch evidence"
affects: [phase-03-facade-integration, facade-import-checks]

# Actuals measured from the task commits before the plan metadata closeout.
actuals:
  tokens: 3589
  tasks: 2
  commits: 3
commits: 3
plan_head_before: 7b0be945bcc3bf82407f85fa97d6eb68ff5fa278
plan_head_after: f7408603daf2efefcb790da61d4e49dc131858e1

# Tech tracking
tech-stack:
  added: []
  patterns:
    - "Reject debug-namespaced core imports before the generic defined-core-symbol check."

key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/deferred-items.md
  modified:
    - checks/facade-imports.sh
    - checks/facade-imports.allow
    - docs/checks.md
    - .planning/todos/pending/2026-11-11-reject-facade-debug-hook-imports.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md
    - .planning/ROADMAP.md
    - .planning/WINDOWS.md

key-decisions:
  - "Reject every xkq_core_debug_* facade import even when the plain core object defines it; retain the existing import and section controls."

patterns-established:
  - "A core-defined symbol is not automatically a permitted facade import; debug symbols require an explicit earlier rejection."

requirements-completed: [COR-02, MAC-06]

coverage:
  - id: D1
    description: "The facade import checker rejects a real defined debug hook while existing production imports and section checks pass."
    requirement: COR-02
    verification:
      - kind: integration
        ref: "/bin/bash checks/facade-imports.sh"
        status: pass
      - kind: integration
        ref: "checks/facade-imports.sh --control; wrapper accepts exit 1 only after all four plants are detected, including facade.debug-import"
        status: pass
      - kind: other
        ref: "/bin/bash checks/bash32-compat.sh"
        status: pass
    human_judgment: false
  - id: D2
    description: "The check documentation and transferred todo record the exact token, evidence paths, and pending independent verifier responsibility."
    requirement: MAC-06
    verification:
      - kind: other
        ref: "/bin/bash checks/inventory-lint.sh"
        status: pass
      - kind: other
        ref: "/bin/bash checks/claim-lint.sh"
        status: pass
    human_judgment: true
    rationale: "Automated lints do not judge whether the security handoff stays clear; the accountable Phase 3 verifier must review it before the transferred todo is resolved."

# Metrics
duration: 16min
completed: "2026-11-11"
status: complete
---

# Phase 03 Plan 01: Facade Debug Import Guard Summary

**Facade imports now reject every `xkq_core_debug_*` symbol with `facade.debug-import`, backed by a real-symbol control and retained old-miss/new-catch evidence.**

## Performance

- **Duration:** 16 min
- **Started:** 2026-11-11T03:56:08Z
- **Completed:** 2026-11-11T04:12:32Z
- **Tasks:** 2
- **Files modified:** 7 existing task/planning files; 1 deferred record created

## Accomplishments

- Added a `xkq_core_debug_*` rejection before the generic defined `xkq_core_*` acceptance branch; existing allowed core imports, host-import plants, and facade-section checks remain active.
- Added a `debug-reference` control that compiles a temporary facade import of the real `xkq_core_debug_set_flat`, verifies the symbol is defined by the plain core object, and requires `facade.debug-import`.
- Documented the unchanged required inventory row and control token, and kept the transferred todo pending until independent verifier review.

## Task Commits

1. **Task 1 RED: plant a defined core debug-hook facade import** - `ce65b8c` (`test`)
2. **Task 1 GREEN: reject defined core debug-hook imports** - `82f3db1` (`feat`)
3. **Task 2: record facade debug import evidence** - `f740860` (`docs`)

**Plan metadata:** Recorded in the final plan-completion commit.

## TDD Evidence for Task 1

- **RED:** Before adding the rejection, the real-symbol reference compiled, appeared in the plain core's defined-symbol set, and was accepted by the old checker. The new control reported `CONTROL debug-reference undetected (facade-imports exit 0)` and the expected overall `facade.plant-undetected` failure. This semantic RED was committed as `ce65b8c`.
- **GREEN:** The checker now reports `FINDING facade.debug-import xkq_core_debug_set_flat` and `FAIL-REASON: facade.debug-import`; the control reports `CONTROL debug-reference detected`. All four existing/new plants are detected. This was committed as `82f3db1`.
- No refactor was needed.

## Verification and Evidence

Final task verification passed in order:

- Task 1: `/bin/bash checks/facade-imports.sh` passed (0.84 s); `--control` returned its expected exit 1 after `allow-minus-memset`, `printf`, `clock-gettime`, and `debug-reference` each reported detected (3.42 s); `/bin/bash checks/bash32-compat.sh` passed (0.81 s).
- Task 2: `/bin/bash checks/inventory-lint.sh` passed (0.12 s); `/bin/bash checks/claim-lint.sh` passed (0.16 s); `/bin/bash checks/facade-imports.sh` passed (0.78 s).
- The plan ran with `CMAKE_BUILD_PARALLEL_LEVEL=4`. The import check compiled the facade and plain core (`c/core/l0_core.c`, `c/core/sys.c`) with Apple clang 21.0.1.1 on Darwin 25.6.0 arm64; this plan has no emulated workload.
- `git diff` confirmed `c/core/sys.c`, `c/facade/facade.c`, `include/xkq/xkq.h`, and `checks/inventory.tsv` were unchanged.
- The current direct-run logs are retained at `build/check/work/facade-imports-control-logs/debug-reference.old-miss.log` and `build/check/work/facade-imports-control-logs/debug-reference.new-catch.log`. The old log shows the defined hook accepted with exit 0; the new log shows the exact finding and failure token. The docs identify these as local `CHECK_OUT` evidence, not a cross-run artifact store.

## Files Created/Modified

- `checks/facade-imports.sh` - Rejects debug imports before generic defined-core acceptance and verifies the real-symbol negative control.
- `checks/facade-imports.allow` - Describes the debug-symbol exclusion while retaining the memory primitive allowlist.
- `docs/checks.md` - Documents the facade object boundary, exact reason token, retained control, and evidence output.
- `.planning/todos/pending/2026-11-11-reject-facade-debug-hook-imports.md` - Records the old/new evidence and keeps verifier ownership explicit.
- `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md` - Marks both plan task rows passed from measured execution.
- `.planning/ROADMAP.md` - Records the guard as implemented, verifier review as pending, and plan progress through canonical bookkeeping.
- `.planning/phases/03-s0-vertical-slice/deferred-items.md` - Created to record pre-existing phase-artifact naming, GSD configuration, and stale ledger findings left outside this plan.
- `.planning/WINDOWS.md` - Records the dispatch-only false stop as fixed; the unrelated pre-existing Phase 02 entry remains open.

## Decisions Made

- Reject every `xkq_core_debug_*` import, including a name the current core defines, before applying the generic core-defined symbol rule. This closes the transferred security gap without adding a new inventory row, CI job, or facade API.

## Deviations from Plan

### Dispatch-only false stop

- **Found during:** Executor startup, before Task 1.
- **Issue:** The initially supplied root-pin guard treated the actual project path as its unexpanded-placeholder marker, so it stopped even though the supplied pin and Git root matched.
- **Resolution:** The dispatcher corrected the placeholder marker. The corrected supplied guard passed before any repository edit or commit.
- **Files modified:** None; this was a prompt-only correction.
- **Verification:** `/bin/bash /tmp/superfriendo-phase03-root-pin.sh` reported `root-pin PASS`.
- **Ledger:** Broken-windows entry 2 was recorded and marked fixed; the unrelated prior Phase 02 open entry was left untouched.
- **Commit:** Included in the plan metadata closeout.

**Total deviations:** 1 dispatch-only false stop; no implementation deviations. **Impact:** No scope or repository change resulted from the corrected startup guard.

## Issues Encountered

The first combined verification wrapper stopped on the control's intentional exit 1 because it used `set -e`. I reran the sequence with explicit expected-status handling; all required task checks passed.

## Deferred Issues

The existing Phase 3 review/check artifact names, GSD model/config warnings, and stale Phase 02 broken-windows entry are recorded in `deferred-items.md`; they did not block this plan and were not changed here.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

Plan 03-02 is next. The guard is implemented and its automated criteria pass, while the transferred todo remains pending the accountable Phase 3 verifier review. G4 and hardware-accuracy claims remain open and were not changed by this plan.

## Self-Check: PASSED

Summary exists; all three task commits are ancestors of HEAD; evaluation-scope resolved three plan commits; coverage classified D1 as automated and D2 for verifier judgment; required verification commands passed; ROADMAP and STATE record one completed Phase 3 plan.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
