---
phase: 03-s0-vertical-slice
plan: "05"
subsystem: machine-core
tags: [C17, experimental-facade, SNES, LoROM, installed-consumer, transactional-load]

requires:
  - phase: 03-01
    provides: facade import guard and planted debug-symbol control
  - phase: 03-03
    provides: source-owned S0 PASS/FAIL images and named refusal variants
  - phase: 03-04
    provides: canonical SNES wrappers that execute the generated LoROM guest
provides:
  - experimental public S0 facade and report copy-out over the canonical SNES core, retaining the L0 adapter
  - relocated installed-consumer evidence for actual guest WRAM verdicts, report buffers and transactional reload behavior
  - required inventoried s0-replay check with an impossible-verdict control
affects: [03-06, facade, consumer-contract, loader, checks]

actuals:
  tokens: 13504
  tasks: 2
  commits: 3
commits: 3
plan_head_before: 3b4e302319008702a0b0242b982a2beaa2fe06b1
plan_head_after: 1532ebae6d060c345eecdc793dd2a6bf2a4e9d20

tech-stack:
  added: []
  patterns: [explicit-profile-adapters, guest-owned-fixed-report-copy-out, installed-consumer-contracts, exact-free-size-accounting]

key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/03-05-task1-red-evidence.json
    - checks/s0-replay.sh
  modified:
    - include/xkq/xkq.h
    - c/facade/facade.c
    - consumer/tests/contract.c
    - checks/facade-imports.allow
    - checks/facade-imports.sh
    - checks/refusal-twin.sh
    - checks/inventory.tsv
    - checks/inventory.ids
    - docs/checks.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md

key-decisions:
  - "Read the fixed S0 diagnostic report from canonical WRAM through the experimental facade; do not expose a debug endpoint."
  - "Keep the L0 toy behavior behind explicit profile dispatch and use only canonical production SNES wrappers for S0."
  - "Keep the S0 candidate unconfirmed; automated guest evidence does not establish hardware accuracy or G4 approval."

patterns-established:
  - "Installed consumer checks use only the installed public header/library after relocation."
  - "Refused or allocation-failed reloads are compared against an untouched twin using actual WRAM reports and every progress field."
  - "Allocator hooks retain pointer-to-size ownership records so destroy and replacement loads verify exact free byte counts."

requirements-completed: [MAC-01, MAC-06, COR-02]
coverage:
  - id: D1
    description: "The installed relocated consumer executes the source-built S0 guests and reads their actual PASS/FAIL report bytes from WRAM while retaining L0 smoke behavior."
    requirement: MAC-01
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/plan03-05-task2 /bin/bash checks/s0-replay.sh"
        status: pass
    human_judgment: false
  - id: D2
    description: "The public boundary preserves active sessions across refusal and injected allocation failure, checks exact allocator frees, and enforces report buffer rules."
    requirement: MAC-06
    verification:
      - kind: integration
        ref: "checks/s0-replay.sh; checks/refusal-twin.sh; checks/alloc-injection.sh"
        status: pass
    human_judgment: false
  - id: D3
    description: "The required inventory row runs the S0 consumer contract and its impossible-verdict negative control."
    requirement: COR-02
    verification:
      - kind: other
        ref: "checks/inventory-lint.sh; checks/bash32-compat.sh; checks/s0-replay.sh --control"
        status: pass
    human_judgment: false

duration: 39min
completed: 2026-11-11
status: complete
---

# Phase 3 Plan 5: Experimental S0 Facade Summary

**The installed facade now runs the source-built LoROM guest through the canonical SNES core and exposes its guest-written WRAM report, with transactional reload and buffer failures checked by the relocated consumer.**

## Performance

- **Duration:** 39 min
- **Started:** 2026-11-11T06:52:14Z
- **Completed:** 2026-11-11T07:31:36Z
- **Tasks:** 2
- **Files modified:** 12, including the task 1 RED evidence and per-task validation record

## Accomplishments

- Added explicit `diag-l0` and `s0-ntsc-lorom` facade dispatch, preserving L0 units and behavior while S0 advances with bounded master-clock requests through canonical non-debug wrappers.
- Added `xkq_read_report` for the fixed 16-byte guest-owned WRAM block. The installed consumer reads real `0x600d/0000` PASS and `0xdead/0001` FAIL reports; the host does not synthesize a verdict.
- Preserved the moved-prefix consumer boundary and its L0 smoke. S0 report query, null-capacity, undersized, idempotence and before-load output rules now run as named cases.
- Added exact refusal twins for copier-prefix, non-power-of-two and ambiguous-region images, plus injected create/load failure twins. Tests compare actual WRAM reports, all progress fields and empty-audio observations after equal work.
- Added caller-buffer mutation and successful replacement checks. The consumer allocator records each pointer and allocation size, verifies exact-size frees and ends with no owned bytes.
- Registered `s0-replay` as a required L0 check with an impossible-verdict control. The latest complete replay took 4 seconds, regenerated its diagnostic prerequisites, and ran one relocation build; no duplicate build occurred within that invocation.

## Task Commits

1. **Task 1 RED: Add failing S0 profile contract** - `2f90f43` (test)
2. **Task 1 GREEN: Expose S0 guest report through installed facade** - `09b9a75` (feat)
3. **Task 2: Prove S0 public contract failures** - `1532eba` (test)

**Plan metadata:** committed with the execution bookkeeping.

## Files Created/Modified

- `include/xkq/xkq.h`, `c/facade/facade.c` - experimental S0 profile, fixed guest report and canonical-core adapter beside L0.
- `consumer/tests/contract.c` - relocated consumer guest assertions, S0 refusal/allocation twins, report buffer cases and exact free-size tracking.
- `checks/s0-replay.sh`, `checks/inventory.tsv`, `checks/inventory.ids`, `docs/checks.md` - focused end-to-end check and required check documentation.
- `checks/refusal-twin.sh` - retained existing L0 control after the supported-profile list added S0.
- `checks/facade-imports.allow`, `checks/facade-imports.sh` - bounded content-copy primitive allowance and the matching real-symbol debug plant signature.
- `.planning/phases/03-s0-vertical-slice/03-05-task1-red-evidence.json`, `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md` - classified Task 1 RED evidence and measured pass rows.

## Test Evidence

Task 1 passed the installed-consumer tracer chain, including its impossible-verdict control, facade import guard and Mach-O/ELF core purity checks. The RED test reached the profile creation assertion and failed because the facade still returned `profile.unsupported`; `gsd_run check tdd-red-evidence` accepted the recorded TAP evidence before the GREEN commit.

Task 2 passed the plan command:

```text
CHECK_OUT=build/check/plan03-05-task2 CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/s0-replay.sh
CHECK_OUT=build/check/plan03-05-task2 /bin/bash checks/inventory-lint.sh
CHECK_OUT=build/check/plan03-05-task2 /bin/bash checks/bash32-compat.sh
CHECK_OUT=build/check/plan03-05-task2 /bin/bash checks/refusal-twin.sh
CHECK_OUT=build/check/plan03-05-task2 /bin/bash checks/alloc-injection.sh
```

The relocated consumer reported generated guest PASS `verdict=600d failure_bits=0000 master_clocks=10010` and FAIL `verdict=dead failure_bits=0001 master_clocks=10006`; every named S0 contract case passed. The L0 refusal twins passed all eight existing cases, and allocation injection failed the sole create and load allocation ordinals cleanly. The facade import guard and its planted controls passed, and core purity passed for Mach-O and ELF. The S0 impossible-verdict control failed with `s0.assertions` as required.

## Decisions Made

- Keep the report a fixed guest-owned copy-out from `$7E:1F00`; do not widen the experimental facade into a debugger or promise a stable ABI.
- Preserve the existing L0 adapter and validate the S0 behavior only through the canonical production wrappers and an installed consumer.
- Treat this run as evidence for the named diagnostic profile only. G4 remains pending and no hardware-accuracy or profile-qualified compatibility claim is made.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Allow compiler-emitted bounded `memcpy` in the facade import audit**
- **Found during:** Task 1
- **Issue:** Variable-size S0 image ownership caused the compiler to emit `memcpy`, which the import guard correctly rejected while it was absent from the allowlist.
- **Fix:** Allowlisted only `memcpy` with the validated 4 MiB content cap and exact-size free behavior documented beside the guard.
- **Files modified:** `checks/facade-imports.allow`
- **Verification:** `checks/facade-imports.sh`, including planted import controls.
- **Committed in:** `09b9a75`

**2. [Rule 3 - Blocking] Keep the planted debug-reference control compatible with the real declaration**
- **Found during:** Task 1
- **Issue:** Including the canonical system header made the old planted function prototype conflict with the declared production type.
- **Fix:** Updated the planted reference to the exact declared signature while retaining the exact-symbol rejection check.
- **Files modified:** `checks/facade-imports.sh`
- **Verification:** `checks/facade-imports.sh --control` caught the planted debug reference.
- **Committed in:** `09b9a75`

**3. [Rule 3 - Blocking] Refresh the existing L0 supported-profile assertion**
- **Found during:** Task 2 verification
- **Issue:** `checks/refusal-twin.sh` still expected only `diag-l0` after the public profile registry added S0.
- **Fix:** Updated the expected supported-profile string to `diag-l0,s0-ntsc-lorom`.
- **Files modified:** `checks/refusal-twin.sh`
- **Verification:** All eight refusal-twin cases passed.
- **Committed in:** `1532eba`

**4. [Rule 1 - Test oracle] Compare audio time to actual consumed master clocks**
- **Found during:** Task 2
- **Issue:** The first twin assertion expected the audio descriptor's consumed time to equal the requested advance, but instruction completion may overshoot that request.
- **Fix:** Compare audio observation time to the S0 progress record's actual `time_consumed` and compare every progress field across twins.
- **Files modified:** `consumer/tests/contract.c`
- **Verification:** `checks/s0-replay.sh` passed both refusal and allocation-failure twins.
- **Committed in:** `1532eba`

### Task-level TDD applicability

The exact Task 2 fragment retains `tdd="true"`; `gsd_run query task.is-behavior-adding` returned `true` with `tdd_true`, `has_behavior_block` and `has_source_files` all true. Task 2 added consumer assertions, shell check cases and check registration for facade behavior already implemented in Task 1. No new product behavior was available to produce a genuine Task 2 behavioral RED, and no Task 2 RED evidence was observed or fabricated. The task-level TDD marker therefore conflicts with the test-only scope; the genuine Task 1 RED remains recorded and classified.

**Total deviations:** 4 auto-fixed issues and 1 task-level TDD applicability conflict. **Impact:** Planned public-boundary coverage and inventory were completed; no product scope or hardware claim was added.

## Issues Encountered

- The first S0 twin run caught an incorrect assertion about instruction overshoot; the test oracle was corrected to compare actual consumed clocks. The existing L0 refusal check also required the updated supported-profile list. Both issues were resolved and the plan checks passed.

## User Setup Required

None - no external service or toolchain configuration required.

## Next Phase Readiness

The installed consumer and required `s0-replay` row are ready for Phase 3 Plan 03-06. S0 video remains unavailable until a frame is published and audio reports zero-sample silence at this stage. The candidate remains unconfirmed; G4 and hardware-profile qualification are unchanged.

## Self-Check: PASSED

- Summary file, task 1 RED evidence and required check files exist.
- Task commits `2f90f43`, `09b9a75` and `1532eba` are ancestors of the plan head recorded above.
- No commit in this plan deleted a tracked file.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
