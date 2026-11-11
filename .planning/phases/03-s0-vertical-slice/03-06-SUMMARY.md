---
phase: 03-s0-vertical-slice
plan: "06"
subsystem: headless-consumer
tags: [C17, CMake, S0, XKQR, headless-replay, guest-report]

requires:
  - phase: 03-05
    provides: Experimental public S0 facade, source-built guest PASS/FAIL reports, and moved-prefix consumer.
provides:
  - S0 master-clock recording and report assertions in the existing replay consumer, preserving L0 tick recordings.
  - Strict default S0 recording and guest-verdict controls with separate progress, video, and audio observations.
  - Explicit fresh-output fixture generation for standalone core checks and corrected exact mutant expectations.
affects: [03-07, 03-11, consumer, checks, S0-timing]

actuals:
  tokens: 18709
  tasks: 2
  commits: 3
  plan_head_before: d58bd597238c4dff93bf9f4233f87f29f9820b24
  plan_head_after: d2489e6145b97ac9ba10bf940953c726092383ef

tech-stack:
  added: []
  patterns: [profile-specific-recording-time, absolute-progress-tick-horizon, guest-semantics-before-digests, ledger-checked-fresh-fixture-generation]

key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/03-06-task1-red-evidence.json
    - scripts/lib/ensure-s0-fixtures.sh
  modified:
    - consumer/replay.c
    - consumer/recording.c
    - consumer/expect.c
    - checks/s0-replay.sh
    - checks/core-tests.sh
    - checks/core-mutants.sh
    - checks/inventory.tsv
    - checks/mutants.tsv
    - docs/checks.md
    - docs/decisions/phase3-timing.md
    - .planning/phases/03-s0-vertical-slice/03-11-PLAN.md
    - .planning/phases/03-s0-vertical-slice/03-PLAN-MAINTENANCE.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md

key-decisions:
  - "Keep L0's tick-based cadence unchanged; S0 uses bounded master-clock advances and the absolute returned progress.ticks as its next time origin."
  - "Assert the actual guest WRAM report before printing independent progress, video, and audio digests; a digest alone never proves guest success."
  - "Keep S0 input visibly unsupported until 03-11 proves public event delivery and capture timing through the installed runner."

patterns-established:
  - "Interpret progress.time_consumed as the duration consumed by one advance, not an absolute input timestamp."
  - "Generate original S0 guests from source and verify their fixture ledger identities before fresh-output core tests or mutant checks."

requirements-completed: [MAC-06, COR-03, COR-05]
coverage:
  - id: D1
    description: "The moved-prefix runner accepts a valid S0 master-clock recording, checks the actual guest PASS report before three independent observation digests, rejects a real guest FAIL, and preserves L0 replay behavior."
    requirement: MAC-06
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/plan03-06-task1 /bin/bash checks/s0-replay.sh; /bin/bash checks/l0-replay.sh; /bin/bash checks/l0-controls.sh; /bin/bash checks/consumer-ctest.sh"
        status: pass
    human_judgment: false
  - id: D2
    description: "Default S0 replay checks require exact recording refusals and guest-verdict failures, including visible refusal of currently unsupported S0 input events."
    requirement: COR-03
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/plan03-06-task2 /bin/bash checks/s0-replay.sh; scripts/check.sh --lane required --require-clean"
        status: pass
    human_judgment: false
  - id: D3
    description: "The required lane binds passing claims and identity evidence to the exact clean source tree tested."
    requirement: COR-05
    verification:
      - kind: other
        ref: "build/check/20261111T083735Z-73598/results.tsv; build/check/run-identity.txt; build/check/work/claim-summary.txt"
        status: pass
    human_judgment: false

duration: 63min
completed: 2026-11-11
status: complete
---

# Phase 3 Plan 6: S0 Headless Replay Summary

**S0 replay now validates the guest's WRAM verdict from a hash-bound master-clock recording before reporting separate progress, video, and audio observations.**

## Performance

- **Duration:** 63 minutes
- **Started:** 2026-11-11T07:47:33Z
- **Completed:** 2026-11-11T08:50:35Z
- **Tasks:** 2
- **Files modified:** 17 (including execution evidence and planning records; excludes this summary)
- **Required lane:** 131.51s against the existing 150s idle ceiling, with 18.49s remaining.

## Accomplishments

- Added profile-aware S0 recording support using master clocks, bounded advances, the absolute returned `progress.ticks` for the next horizon, and explicit requested-target versus actual-consumption reporting. L0's existing tick behavior remains intact.
- Added guest report assertions before success digests. A real PASS guest produces three separate observation digests; a real FAIL guest and an impossible PASS expectation fail before success digests.
- Added 12 default S0 controls for recording identity/order/end rules, expectation parsing and guest report assertions. An event at tick 1365 is rejected explicitly as `FAIL-REASON: facade.UNSUPPORTED set_input`; it is not silently ignored.
- Made original S0 fixture generation an explicit, ledger-checked prerequisite for standalone core tests and mutant checks from fresh `CHECK_OUT` directories. Corrected the exact mutant inventory for the independently observed `bus-driven-ff-unmapped` catch in `s0.view-state`; the cap remains fourteen mutants plus the `none` baseline.
- Clarified the unexecuted 03-11.2 acceptance criteria so they require actual installed-runner event delivery across target/lookahead/overshoot boundaries, guest-captured values and applied-event counts, and shifted or absent-event negative controls.

## Verification

- **Behavioral RED:** `CHECK_OUT=build/check/plan03-06-red /bin/bash checks/s0-replay.sh` ran the valid S0 guest expectation against the previous installed consumer. It exited 1 because the consumer refused the valid explicit master-clock recording as `recording.syntax` before observing the guest report. This was an actual missing behavior, not a setup failure or impossible expectation. The unchanged evidence record passes `gsd_run check tdd-red-evidence ... --raw` with `RED_EVIDENCE_OK`.
- **GREEN and controls:** `CHECK_OUT=build/check/plan03-06-task2 /bin/bash checks/s0-replay.sh` passed the guest PASS/FAIL cases and all 12 controls; `checks/s0-replay.sh --control` produced the expected failing-guest assertion result. Existing L0 replay/control and installed-consumer checks passed.
- **Fresh-output harness proof:** `CHECK_OUT=build/check/plan03-06-core-fresh /bin/bash checks/core-tests.sh` passed all 115 core cases after creating and ledger-validating the five generated S0 images. `CHECK_OUT=build/check/plan03-06-mutants-fresh /bin/bash checks/core-mutants.sh` caught all 14 declared mutants. Its `none` control reported `MUTANT none survived` with the expected `mutants.survived` reason across the full case inventory. Inventory, claim, and planted-control checks also passed.
- **Stable required lane:** `CMAKE_BUILD_PARALLEL_LEVEL=4 /usr/bin/time -p /bin/bash scripts/check.sh --lane required --require-clean` passed 39/39 required checks and all 39 controls, exit 0. Run ID: `20261111T083735Z-73598`; tested commit: `d2489e6145b97ac9ba10bf940953c726092383ef`; source tree SHA-256: `6cc0749236bfc7da5bdfa3f5bac6bcef6e8080ac61ab726dc2b549051db76147`. The host's observed load was 6.16 on 18 CPUs, so the existing automatic policy selected idle mode. `claim-check` and `identity-validate` passed; all five claim records bind to the same source tree and report a clean worktree. The claim summary keeps the hardware profile unconfirmed.
- **Measured critical path:** `core-mutants` 24s, `check-rights` 14s, `check-ledger` 12s, `core-tests` 10s, and `checker-selftest` 9s. `s0-replay` took 5s and repeats the L0 generator, S0 source generator, and relocated build already run by earlier required rows. That setup also keeps the advertised standalone command self-sufficient from a fresh output directory. No implicit reuse/cache path was added; the 5s is recorded for a future explicit prerequisite contract if it becomes material.

## TDD Gate Compliance

- **Task 1 RED:** Evidence is preserved in `03-06-task1-red-evidence.json`; the target TAP test failed on the intended `recording.syntax` semantic refusal. Machine validation returned `RED_EVIDENCE_OK`, and the recorded semantic assessment confirms the guest was not reached because the previous consumer lacked S0 recording support.
- **Task 1 GREEN:** Commit `fb490db` follows RED commit `d9b6bb2`; the valid recording then ran through the moved-prefix consumer and asserted the actual guest report before digests.
- **Task 2:** Coverage and documentation only. No additional RED was fabricated; the controls verify the behavior already implemented by Task 1.
- **REFACTOR:** No separate refactor was needed.

## Task Commits

1. **Task 1 RED:** `d9b6bb2` — add failing S0 replay guest expectation.
2. **Task 1 GREEN:** `fb490db` — replay S0 guest reports by master clock.
3. **Task 2:** `d2489e6` — enforce S0 replay recording controls and same-phase fresh-output harness fixes.

## Files Created/Modified

- `consumer/replay.c`, `consumer/recording.c`, `consumer/expect.c`, and `consumer/expect.h` — profile-specific recording time, real guest report checks, and assertion ordering.
- `checks/s0-replay.sh` — generated hash-bound S0 records, guest PASS/FAIL assertions, strict refusal controls, and unsupported-input refusal.
- `scripts/lib/ensure-s0-fixtures.sh`, `checks/core-tests.sh`, and `checks/core-mutants.sh` — fresh output setup verifies source-generated images against the fixture ledger.
- `checks/inventory.tsv` and `checks/mutants.tsv` — source generation precedes its consumers and exact S0 mutant coverage is recorded.
- `docs/checks.md` and `docs/decisions/phase3-timing.md` — check behavior and the distinction between requested timeline, returned absolute progress, per-advance consumed time, and instruction overshoot.
- `03-11-PLAN.md`, `03-PLAN-MAINTENANCE.md`, `03-VALIDATION.md`, and the RED evidence JSON — follow-up acceptance, measured status, and execution evidence.

## Decisions Made

- Use actual returned absolute ticks to determine the next S0 target and include bounded lookahead before advancing. `progress.time_consumed` is the delta consumed by an advance; it is not the absolute time origin.
- Keep hashes as repeatability observations only. Guest WRAM PASS/FAIL assertions decide semantic success before any success digest is emitted.
- Keep unsupported S0 event delivery explicit. The 03-11.2 integration must exercise the real public runner path before C4 delivery timing can be claimed.

## Deviations from Plan

### Same-phase integration fixes

**1. Fresh-output fixture prerequisite and exact mutant reconciliation**
- **Found during:** Required-lane diagnosis before the stable final run.
- **Issue:** The core test and mutant entrypoints relied on S0 images created by an earlier check, so their standalone advertised commands failed from a fresh output root. The correctly ledgered `bus-driven-ff-unmapped` mutant also needed the newly added final `s0.view-state` assertion included in its exact caught-case set.
- **Fix:** Moved the existing `s0-source` row before core consumers; added a shared generator prerequisite that validates the S0 ledger and regenerates stale/missing outputs; normalized the mutant check's relative output root; and updated only the exact mutant expectation. Preserved all prior controls, the fourteen-mutant-plus-none cap, and all tested cases.
- **Files modified:** `checks/inventory.tsv`, `scripts/lib/ensure-s0-fixtures.sh`, `checks/core-tests.sh`, `checks/core-mutants.sh`, `checks/mutants.tsv`.
- **Verification:** Fresh-output core tests passed 115 cases; all 14 mutants and the `none` baseline behaved as expected; required lane passed.
- **Committed in:** `d2489e6`.

**2. Explicit 03-11 installed-input acceptance**
- **Found during:** 03-06 verification of the current runner's supported behavior.
- **Issue:** S0 input delivery remains unsupported, so generic “installed runner input” wording could be satisfied by core-only tests without testing the real timestamp/lookahead/overshoot path.
- **Fix:** Clarified unexecuted 03-11.2 acceptance for real `xkq-replay`/`xkq_set_input` delivery, before/at/after one-event cases, actual overshoot/lookahead, guest-captured values and applied count, and shifted/absent-event negatives. Kept task count, scope, dependencies and limits unchanged. Recorded the maintenance in `03-PLAN-MAINTENANCE.md`.
- **Verification:** Reviewed the updated 03-11.2 action, acceptance and verification together; it explicitly distinguishes absolute `progress.ticks` from per-advance `progress.time_consumed`. No 03-11 behavior is claimed as tested.
- **Committed in:** `d2489e6` (plan acceptance) and the 03-06 closeout documentation.

**Total deviations:** 2 same-phase integration/plan-maintenance corrections. Both preserve the approved scope and checks; no Phase 4 or G4 feature was added.

## Issues Encountered

- The required lane confirmed a 5-second repeated setup inside standalone `s0-replay`. It remains self-contained for fresh output roots; no reuse switch was introduced without an explicit verified-prerequisite contract.
- Current installed S0 input delivery remains unimplemented by design in this plan. The runner visibly refuses the unsupported event; 03-11.2 owns the real delivery integration and negative controls.

## User Setup Required

None.

## Next Phase Readiness

Plan 03-06 is complete and the required lane is green on the exact committed implementation. Continue with 03-07. Before claiming S0 input delivery timing, 03-11.2 must exercise timestamped events through the installed runner and public facade, including lookahead and instruction overshoot with shifted/absent negative controls. No user action is needed now. Phase 3, G4, and hardware qualification remain open.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*

## Self-Check: PASSED

- Summary file exists at the required plan path.
- RED, GREEN, and Task 2 commits (`d9b6bb2`, `fb490db`, `d2489e6`) are ancestors of the current plan head.
