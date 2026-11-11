---
phase: 03-s0-vertical-slice
plan: "13"
subsystem: testing
tags: [s0, deterministic-replay, c17, serialization, mutation-testing]

# Dependency graph
requires:
  - phase: 03-12
    provides: S0 silent-audio timing, timestamped input, PPU/DMA integration, and a source-built PASS diagnostic
provides:
  - Public S0 instance-isolation, fresh-repeat, refusal-twin, and allocation-failure evidence
  - Poisoned initialization and complete canonical-state comparison across sync policies and target partitions
affects: [03-14, 03-15, phase3-canonical-identity]

# Actuals: diff text measured at 40,396 characters / 4; task commits only
actuals:
  tokens: 10099
  tasks: 2
  commits: 2
commits: 2
plan_head_before: 97c07374fee8d00abf59caa1d72f5c76c31bb8a0
plan_head_after: c6963dbade03d0935397b3e889b345360c483a61

# Tech tracking
tech-stack:
  added: []
  patterns: [public failure twins, allocator poisoning, field-wise canonical-state audit]

key-files:
  created: []
  modified:
    - consumer/tests/contract.c
    - checks/s0-replay.sh
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - docs/adr/0003-scheduler-and-stall-seam.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md

key-decisions:
  - "Keep the 131,296-byte legacy state prefix unchanged and audit the 181,652-byte S0 extension as candidate mutable machine state."
  - "Treat trace observations, sync-policy selection, the flat-memory tail, and the borrowed ROM view as exclusions from serialized mutable state."
  - "Same-core equality and the candidate S0 profile remain consistency evidence; they do not qualify hardware accuracy or close G4."

patterns-established:
  - "Compare public sessions against isolated references after interleaved advances, separate output streams, and failed-load continuation."
  - "Compare full serialized state only at a common completed observation target; check trace history and output streams independently."

requirements-completed: [MAC-01, COR-02, COR-03, COR-05]

coverage:
  - id: D1
    description: Public S0 isolation and fresh-run checks compare independent progress, report, video, and audio observations.
    requirement: COR-02
    verification:
      - kind: integration
        ref: "/bin/bash checks/s0-replay.sh"
        status: pass
      - kind: integration
        ref: "/bin/bash checks/s0-replay.sh --control (expected exit 1 with exact rejection markers)"
        status: pass
    human_judgment: false
  - id: D2
    description: Generated unsupported content and each tested allocation failure preserve the active public session and exact refusal identity.
    requirement: MAC-01
    verification:
      - kind: integration
        ref: "/bin/bash checks/refusal-twin.sh && /bin/bash checks/alloc-injection.sh"
        status: pass
    human_judgment: false
  - id: D3
    description: Poisoned S0 initialization and complete mutable state match across both same-core sync policies and four legal target partitions.
    requirement: COR-03
    verification:
      - kind: unit
        ref: "checks/core-tests.sh#s0.seed-regions,s0.mode-isolation,s0.state-partitions"
        status: pass
      - kind: unit
        ref: "/bin/bash checks/power-on-golden.sh"
        status: pass
    human_judgment: false
  - id: D4
    description: Public frame descriptors and independent video/audio stream checks remain explicit in the installed contract.
    requirement: COR-05
    verification:
      - kind: integration
        ref: "/bin/bash checks/s0-replay.sh"
        status: pass
    human_judgment: false

# Measured before the separate plan-metadata commit
duration: 42min
started: "2026-11-11T12:59:00-05:00 (first saved plan check log)"
completed: "2026-11-11T13:41:05-05:00"
status: complete
---

# Phase 3 Plan 13: Public Isolation and Canonical S0 State Summary

**Public S0 isolation/refusal twins and a 312,948-byte canonical-state audit with poisoned initialization and same-core partition evidence**

## Performance

- **Duration:** 42 minutes from the first recorded plan check to the second task commit
- **Started:** 2026-11-11 12:59 -05:00 (first saved test log; executor start was not separately recorded)
- **Completed:** 2026-11-11 13:41 -05:00
- **Tasks:** 2
- **Files modified:** 6

## Accomplishments

- Added public two-instance interleaving and independent-reference comparisons, fresh repeat runs with multiple seeds/fills, and generated refusal/allocation twins. Default `s0-replay` runs every subcase; alias, changed-state, and skipped-injection controls reject their planted faults.
- Audited the canonical S0 serialization at 312,948 bytes: the unchanged 131,296-byte legacy prefix plus a 181,652-byte extension. Poisoned envelopes matched zeroed peers across all serialized bytes for five existing seeds, and bare, flat-tail, and SNES lifetimes remained separate.
- Compared all serialized state at one completed target across `LAZY`/`EAGER_ACCESS` and `{whole,1364,4093,8192}` partitions. All eight runs reached clock 98,904 with the same guest PASS report, progress, raw frame bytes, and 147 silent-audio samples.
- Corrected the stale ADR description of the former four-byte-only S0 extension and documented current byte counts, included state groups, and exclusions.

## Task Commits

1. **Task 1: Interleave public S0 isolation and refusal twins** - `2b28902` (`test`)
2. **Task 2: Audit canonical S0 state and partition consistency** - `c6963db` (`test`)

Plan metadata is committed separately after the required ROADMAP and STATE updates; its hash is reported in the executor completion.

## Files Created/Modified

- `consumer/tests/contract.c` - public isolation, fresh-repeat, refusal, allocation-failure, and targeted control cases
- `checks/s0-replay.sh` - default execution and counting of every new public subcase
- `tests/core/core_tests.c` - poisoned seed regions, state length, mode lifetime, and full partition/policy comparisons
- `checks/core-tests.expected` - exact inventory for the three new canonical-state cases
- `docs/adr/0003-scheduler-and-stall-seam.md` - current S0 serialization size, field groups, exclusions, and evidence limits
- `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md` - measured task status and core-suite runtime

## Verification

- Task 1: `/bin/bash checks/s0-replay.sh`, its expected-failure `--control` lane, `checks/refusal-twin.sh`, and `checks/alloc-injection.sh` passed. Logs: `/tmp/superfriendo-03-13-s0-replay.log`, `/tmp/superfriendo-03-13-s0-control.log`, `/tmp/superfriendo-03-13-refusal-twin.log`, and `/tmp/superfriendo-03-13-alloc-injection.log`.
- Task 2: `checks/core-tests.sh` passed all 139 inventoried cases in 11.31 seconds; `checks/power-on-golden.sh` matched all 39 legacy rows; `checks/scheduler-adr.sh` passed; and `checks/core-purity-mutations.sh` caught every declared planted violation.
- `checks/core-mutants.sh` detected all 14 existing semantic mutants with their unchanged exact case sets. Its `--control` lane returned the documented `mutants.survived` marker for the harmless `none` row.
- The benign `--control` lanes for the purity harnesses returned their documented expected failure markers, proving that harmless plants are not falsely detected.
- The new partition evidence prints the same S0 state and frame digest for all eight combinations; the nonzero frame hash is `236a0beee81016fff117933bb6c7edfde3d37a223efc339110b65e0cf6f8fbc5`.

## Decisions Made

- The serializer already covers the mutable S0 CPU, beam, input, frame, PPU, DMA, and audio state; no production correction was needed.
- Trace ring/count/mark/fold/overflow, debug sync policy, the external flat-memory tail, and the ROM view pointer/length/content are outside canonical serialized mutable state. Trace count/fold and public streams are checked separately.
- The frame-yield return is a normal early observation boundary. The partition test continues to the same requested target before comparing complete state.
- G4 remains open. Same-core consistency does not qualify the candidate profile or establish hardware accuracy.

## Deviations from Plan

None. No production defect was reproduced, and no production changes were required.

## Issues Encountered

The first state-partition attempt stopped at the normal completed-frame yield before reaching its target. The test driver was changed to resume that absolute target, after which all policies and partitions matched. Initial public harness iterations also required correcting fixture input and boundary setup; those were test setup corrections, not machine changes.

## User Setup Required

None.

## Next Phase Readiness

Plan 03-14 can consume the public and canonical-state evidence for current-run identity and required-lane integration. Plan 03-13 does not clear G4; the owner still decides the tested profile before Phase 3 exit or any profile-scoped claim.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
## Self-Check: PASSED

- SUMMARY file exists at the required phase path.
- Task commits `2b28902` and `c6963db` are ancestors of HEAD.
