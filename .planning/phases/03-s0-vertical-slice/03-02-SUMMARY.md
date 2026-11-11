---
phase: 03-s0-vertical-slice
plan: "02"
subsystem: machine-timing
tags: [snes, timing-profile, shell-validation, deterministic-scheduler]

# Dependency graph
requires:
  - phase: 03-01
    provides: deterministic harness conventions, claim checks, and scheduler ADR baseline
provides:
  - Provisional, sourced timing candidate and explicit model assumptions for S0
  - Pending NTSC LoROM profile with fail-closed readiness and owner-confirmation gates
  - Inventory and scheduler ADR registration for profile validation
affects: [03-03, 03-04, machine-timing, profile-qualification]

# Actuals (#2632); chars/4 over realized plan diff, measured before summary/state closeout.
actuals:
  tokens: 9472
  tasks: 2
  commits: 2
commits: 2
plan_head_before: f5a8d9fdb9503a4b4134bcc8ed74ce26ed468166
plan_head_after: 9bb59c57693179d0f78a9a979a317545d1809cfb

# Tech tracking
tech-stack:
  added: []
  patterns: [fail-closed-profile-validation, explicit-fact-versus-assumption-record]

key-files:
  created:
    - docs/decisions/phase3-timing.md
    - profiles/s0-ntsc-lorom.profile
    - checks/s0-profile.sh
  modified:
    - checks/inventory.tsv
    - checks/inventory.ids
    - docs/checks.md
    - docs/adr/0003-scheduler-and-stall-seam.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md

key-decisions:
  - "Keep the profile pending with owner_confirmed=no and no profile-scoped claims until G4 has a dated owner record and matching tested evidence."
  - "Use profile-owned C3/C4 rules and independent beam/audio phase mappings while leaving poweron-v1 unchanged."
  - "Treat unresolved S0 timing values as named deterministic model assumptions with falsifiable diagnostics, not measured hardware behavior."

patterns-established:
  - "A pending candidate may pass structural validation while --ready and --confirmed enforce separate evidence and owner-record gates."
  - "Timing records distinguish cited source facts, derivations, assumptions, and required diagnostics."

requirements-completed: [PRF-01, PRF-05, MAC-02, MAC-05]

coverage:
  - id: D1
    description: "Timing decision record distinguishes cited facts, derived units, unresolved behavior, and deterministic model assumptions for C3/C4, access effects, auto-poll, and SMP/DSP ratio."
    requirement: PRF-01
    verification:
      - kind: other
        ref: "manual source/assumption review recorded in docs/decisions/phase3-timing.md"
        status: pass
    human_judgment: true
    rationale: "Automation cannot establish whether source interpretation and chosen diagnostics adequately represent unresolved hardware behavior; no hardware qualification is claimed."
  - id: D2
    description: "Complete pending S0 profile passes structural validation, while missing fields, forged confirmation, premature readiness, and claims before G4 are rejected."
    requirement: PRF-05
    verification:
      - kind: unit
        ref: "/bin/bash checks/s0-profile.sh; /bin/bash checks/s0-profile.sh --control; /bin/bash checks/claim-lint.sh"
        status: pass
    human_judgment: false
  - id: D3
    description: "The candidate profile checker is registered with exact inventory identifiers and provisional scheduler ADR rules, preserving prior sync cases and Phase 2 links."
    requirement: MAC-02
    verification:
      - kind: integration
        ref: "/bin/bash checks/inventory-lint.sh; /bin/bash checks/scheduler-adr.sh; /bin/bash checks/bash32-compat.sh"
        status: pass
    human_judgment: false
  - id: D4
    description: "The profile remains unqualified and cannot authorize profile-scoped claims without late G4 confirmation."
    requirement: MAC-05
    verification:
      - kind: unit
        ref: "/bin/bash checks/s0-profile.sh --control; /bin/bash checks/claim-lint.sh"
        status: pass
    human_judgment: true
    rationale: "G4 requires an explicit owner decision and real implementation evidence; automated checks only verify that the record and gates are fail-closed."

# Metrics
duration: 27min
completed: 2026-11-11
status: complete
---

# Phase 03 Plan 02: S0 Timing Candidate Summary

**A sourced, explicitly provisional S0 timing candidate is now represented by a complete profile and fail-closed validation gates, with hardware qualification still pending.**

## Performance

- **Duration:** 27 min
- **Started:** 2026-11-11T04:27:37Z
- **Completed:** 2026-11-11T04:55:00Z
- **Tasks:** 2
- **Files modified:** 8

## Accomplishments

- Recorded cited source facts separately from model assumptions, including candidate NTSC line/event geometry, C3 frame closure, C4 timestamp and input ordering, bus-effect timing, auto-poll interval, and rational SMP/DSP sample accounting.
- Added a complete pending `s0-ntsc-lorom` profile and Bash 3.2 checker. The candidate retains `owner_confirmed=no`, `profile_scoped_claims=none`, `hardware_revision=model-not-qualified`, and the IPL later gate.
- Registered the profile check and provisional scheduler rules while preserving existing ADR headings, all eighteen sync identifiers, and Phase 2 case links.

## Task Commits

1. **Task 1: Trace sourced timing candidates into a checked pending profile** - `7dbf69f` (`feat`)
2. **Task 2: Register the candidate-profile gate and preserve exact inventory** - `9bb59c5` (`feat`)

**Plan metadata:** Recorded with final planning-state closeout.

## Files Created/Modified

- `docs/decisions/phase3-timing.md` - sources, candidate constants, assumptions, and falsifiable diagnostics.
- `profiles/s0-ntsc-lorom.profile` - complete pending S0 profile; SHA256 `838694b3cca4123a45d20eced8f776076b62a826bcb4967f8f2c7457c2ea160f`.
- `checks/s0-profile.sh` - pending, ready, confirmed, and control modes.
- `checks/inventory.tsv`, `checks/inventory.ids` - exact checker registration.
- `docs/checks.md` - required profile-check behavior and gate semantics.
- `docs/adr/0003-scheduler-and-stall-seam.md` - provisional Phase 3 rules.
- `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md` - task rows 03-02.1 and 03-02.2 updated to `pass` from execution evidence.

## Decisions Made

- The candidate uses profile-owned C3/C4 rules, with beam and audio phase mappings independent and `poweron-v1` unchanged.
- The existing S12 256-master-clock repeat-start rule remains pending C4 diagnostic resolution; it is not presented as a Nintendo fact.
- The plan's assumption delta is **no-change**: the canonical machine uses explicit profile rules; L0 remains a named toy adapter, and the detector's optional CPU ROM remains unused.
- G4 remains open. The profile's structural check does not claim tested hardware accuracy or owner approval.

## Deviations from Plan

None - plan executed as written. No packages or toolchains were installed.

## Issues Encountered

- The first draft's wording triggered the existing claim scanner's prohibited-claim token. The text was changed to describe the intended hardware timing assertions, and `checks/claim-lint.sh` passed afterward; no check was weakened.
- The profile-only timestamp and input ordering remain candidate model choices where sources do not resolve hardware behavior. These are documented with diagnostics and do not close G4.

## Verification Evidence

- Task 1 tracer gate re-ran end-to-end after its commit in automatic mode and passed: `/bin/bash checks/s0-profile.sh`, the expected-failure `--control` run (exit 1 with all four negative controls detected), and `/bin/bash checks/claim-lint.sh`.
- Task 2 verification passed: `/bin/bash checks/inventory-lint.sh`, `/bin/bash checks/scheduler-adr.sh`, `/bin/bash checks/bash32-compat.sh`, and `/bin/bash checks/s0-profile.sh`.
- Task command groups took 1.98 s and 1.72 s respectively. `CMAKE_BUILD_PARALLEL_LEVEL=4` was set. No emulator or build workload was required by this plan.
- The four controls exercised missing field, forged G4 confirmation, premature `--ready`, and profile claim before G4; all were rejected with their expected `s0.profile` diagnostics.
- The existing claim lint passed. No hardware run was performed or represented as completed.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

The next implementation slice can consume the pending profile's deterministic candidate values and its labeled assumptions. G4 and profile-scoped claims remain blocked until tested C3/C4/ratio/phase evidence and a dated owner confirmation record exist. The candidate profile remains unqualified.

## Self-Check: PASSED

- Required output files exist and both task commits are ancestors of the summary base commit.
- The plan evaluation scope check resolved with no missing-on-disk files, outside-union paths, or unreachable commits; both task commits were found.
- Requirements readiness query returned all four IDs as blocked, so no requirement was marked complete in `REQUIREMENTS.md`.
- Profile SHA256 is recorded above. G4 and hardware accuracy remain pending.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
