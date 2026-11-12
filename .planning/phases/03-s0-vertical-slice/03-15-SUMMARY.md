---
phase: 03-s0-vertical-slice
plan: "15"
subsystem: profile-evidence
tags: [snes, s0, g4, profile, validation]

requires:
  - phase: 03-14
    provides: Clean tested S0 candidate and complete G4 evidence packet
provides:
  - Dated owner confirmation bound to the exact S0 software-model profile and tested implementation
  - Existing profile readiness checks that accept a valid confirmed profile and reject invalid records
affects: [Phase 03 goal verification, Phase 04 runtime follow-up]

actuals:
  tokens: 17240.25
  tasks: 2
  commits: 7
commits: 7
plan_head_before: 82ff431a3e126b946f50d1f7a0d19c83e2458841
plan_head_after: 4bb6c24dab6ee55bc0c45f2aa0d69c6ae3320aa0

tech-stack:
  added: []
  patterns:
    - Exact owner reply and final profile hash recorded separately from the pre-confirmation candidate hash
    - Profile readiness remains automated while G4 authority remains owner-only

key-files:
  created:
    - docs/decisions/G4-first-profile.md
  modified:
    - profiles/s0-ntsc-lorom.profile
    - checks/s0-profile.sh
    - .planning/phases/03-s0-vertical-slice/03-EVIDENCE.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md
    - .planning/phases/03-s0-vertical-slice/03-15-VALIDATOR-FIX.md
    - docs/decisions/phase3-timing.md

key-decisions:
  - "Record the owner's reply as confirmation of the exact bounded NTSC/LoROM tested software model, without a hardware-accuracy claim or publication authority."
  - "Keep profile_scoped_claims=none and hardware_revision=model-not-qualified."
  - "Preserve the 319.13s/240s overrun and the separate Phase 4 timing deferral; do not run another full lane."

patterns-established:
  - "Bind confirmation to both the presented candidate hash and the final profile hash after administrative status changes."
  - "Keep negative controls meaningful after confirmation by using explicit pending fixtures for pre-G4 cases."

requirements-completed: [PRF-01, PRF-05]

coverage:
  - id: D1
    description: "Owner confirmed the exact bounded tested S0 model profile; the record preserves the reply, date, candidate and final hashes, evidence, and authority limits."
    requirement: PRF-05
    verification:
      - kind: other
        ref: "docs/decisions/G4-first-profile.md"
        status: pass
    human_judgment: true
    rationale: "G4 is owner authority; automated checks bind and validate the record but cannot provide approval."
  - id: D2
    description: "Default, ready and confirmed profile checks accept the bound record while negative controls and claim lint retain their refusal behavior."
    requirement: PRF-01
    verification:
      - kind: integration
        ref: "build/evidence/phase03-g4-confirmation/manifest.txt"
        status: pass
    human_judgment: false

duration: 25min
completed: 2026-11-11
status: complete
---

# Phase 3 Plan 15: G4 profile confirmation and post-reply validation

**Recorded the owner's confirmation of the exact tested NTSC/LoROM software model, bound its final profile hash, and kept hardware claims out of scope.**

## Performance

- **Duration:** 25 minutes for the resumed execution window; Task 1 packet work was committed before this continuation.
- **Started:** 2026-11-12T03:43:00Z
- **Completed:** 2026-11-12T04:08:43Z
- **Tasks:** 2
- **Files modified:** 15 plan and planning metadata files.

## Accomplishments

- Recorded the exact owner reply, local decision date, presented candidate SHA-256, final profile SHA-256, tested implementation, checker identity, and authority limits in `docs/decisions/G4-first-profile.md`.
- Changed only profile administration fields: status is confirmed, `owner_confirmed=G4:2026-11-11`, and profile evidence status records G4 confirmation. Numeric model values, `profile_scoped_claims=none`, and `hardware_revision=model-not-qualified` remain unchanged.
- Revalidated the live default, `--ready`, and `--confirmed` profile paths; all passed. The control command exited 1 as expected after detecting its invalid-record and pending-claim controls. Claim lint passed. Captured output is bound in `build/evidence/phase03-g4-confirmation/manifest.txt`.
- Updated the plan validation row and current evidence/decision records. The 319.13-second required-lane result remains over the 240-second ceiling, with only the Phase 3 exit effect deferred to Phase 4; no full run or timing retry occurred.

## Task Commits

The seven commits measured between `plan_head_before` and `plan_head_after` are:

1. **Task 1: Prepare the exact G4 packet and readiness evidence** — `592121b`.
2. **Task 2 prerequisite: Fix confirmed-profile readiness compatibility** — `47b710f`.
3. **Checker documentation** — `11be948`.
4. **Security delta evidence** — `00ed22e`.
5. **Fresh G4 preflight and evidence limits** — `a3a22f4`.
6. **Owner decision checkpoint state** — `b5a5a04`.
7. **Task 2: Record actual confirmation and post-reply evidence** — `4bb6c24`.

## Files Created/Modified

- `docs/decisions/G4-first-profile.md` — dated owner-only confirmation bound to the exact candidate and final profile.
- `profiles/s0-ntsc-lorom.profile` — administrative confirmation status only; all model values and claim limits retained.
- `checks/s0-profile.sh` — minimal compatibility fix so default and ready modes validate a properly bound confirmed profile while controls remain strict.
- `.planning/phases/03-s0-vertical-slice/03-EVIDENCE.md` and `03-VALIDATION.md` — actual decision, authority boundaries, focused results, and task status.
- `.planning/phases/03-s0-vertical-slice/03-15-VALIDATOR-FIX.md` — synthetic reproduction, minimal fix, and source-bound focused validation evidence.
- `docs/decisions/phase3-timing.md` — current profile status and continuing model-only limits.

## Decisions Made

- The owner's reply, `hows it going whats next yes u can do that`, was accepted in the pending G4 context as confirmation of the exact presented bounded profile. Its record distinguishes the pre-confirmation candidate hash from the final profile hash after administrative changes.
- Confirmation does not qualify hardware behavior or create a profile-scoped accuracy claim. The profile remains `model-not-qualified`, `profile_scoped_claims=none`; no release, license, hosting, publication, or protected IPL authority was granted.
- The runtime deferral remains separate: 319.13s is still over 240s, and no full retry or expanded timing window was authorized.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking issue] Allow valid confirmed profiles through existing readiness modes**

- **Found during:** Task 2 prerequisite validation.
- **Issue:** The `--confirmed` checker accepted a valid bound record, but default and `--ready` rejected the same confirmed profile, which would break existing checks after G4.
- **Fix:** Reproduced the mismatch with a synthetic fixture; made default and ready apply the same readiness and record-binding checks as confirmed mode; retained explicit pending fixtures and invalid-record/claim controls.
- **Files modified:** `checks/s0-profile.sh`, `.planning/phases/03-s0-vertical-slice/03-15-VALIDATOR-FIX.md`, `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md`, `docs/checks.md`.
- **Verification:** Synthetic positive fixture passed in all three modes after the fix; post-reply live default/ready/confirmed passed, controls detected the expected invalid states, and claim lint passed.
- **Committed in:** `47b710f` and supporting checker documentation commit `11be948`.

**Total deviations:** 1 auto-fixed blocking issue.
**Impact on plan:** Required to keep the existing profile validator usable after the owner decision. The fix changed no machine model values or claim authority.

## Issues Encountered

The confirmed-profile readiness mismatch was resolved with the focused compatibility change above. No remaining implementation or validation blocker exists for Plan 03-15.

## User Setup Required

None.

## Next Phase Readiness

G4 is resolved for this exact bounded diagnostic model. The Phase 3 parent executor still owns fresh goal verification and phase closure; this summary does not claim either passed. The runtime follow-up remains assigned to Phase 4, and no owner action or full run is needed now. The parent acts next.

## Self-Check: PASSED

The summary, owner record, profile, evidence, and validation files exist. All
seven measured plan commits are present in the current history.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
