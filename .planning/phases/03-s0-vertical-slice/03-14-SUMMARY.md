---
phase: 03-s0-vertical-slice
plan: "14"
subsystem: testing
tags: [snes, s0, identity, claims, profile, lane-budget]

requires:
  - phase: 03-13
    provides: S0 replay and isolation checks whose evidence is bound to current-run identity
provides:
  - Fail-closed S0 current-run identity and complete inventory validation
  - Bounded L0 diagnostic claim and complete but unconfirmed model candidate profile
  - Clean required-lane evidence and same-log verdict within unchanged budgets
affects: [03-15, Phase 03 G4 review]

actuals:
  tokens: 25826
  tasks: 3
  commits: 8
commits: 8
plan_head_before: 473b3fd587fa73480feb904e298be623755fedfa
plan_head_after: 393d350addfd61c348daabbed54b6a3aa54c0db8

tech-stack:
  added: []
  patterns:
    - Same-run sidecar identity bound to source tree, inputs, outputs, and executed assertions
    - Partial S0 inventory rejected whenever any S0 row is present
key-files:
  created:
    - claims/s0-diagnostic-001.claim
    - .planning/phases/03-s0-vertical-slice/03-EVIDENCE.md
  modified:
    - scripts/lib/identity.sh
    - checks/identity-validate.sh
    - checks/s0-replay.sh
    - checks/s0-profile.sh
    - checks/check-rights.sh
    - checks/inventory.tsv
    - profiles/s0-ntsc-lorom.profile
    - profiles/diagnostic-only.profile
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md
    - docs/lessons.md
    - AGENTS.md
key-decisions:
  - "S0 evidence and claims describe deterministic behavior of the named software model; no hardware or game accuracy is implied."
  - "Keep owner_confirmed=no, profile_scoped_claims=none, and G4 open pending owner review."
  - "Retain the existing four-job configuration and 150-second idle / 240-second loaded budgets."
  - "Treat C4 one-per-modeled-field recurrence as a candidate assumption and withdraw the provisional 256-clock-multiple constraint."
patterns-established:
  - "Bind evidence to the current source tree, exact inventory, S0 sidecar, and executed semantic/control records."
  - "Dispose of immutable rights-detector false positives only by exact blob, path, line, and literal assignment match."
requirements-completed: [MAC-01, MAC-02, MAC-03, MAC-04, MAC-05, MAC-06, COR-02, COR-03, COR-05, PRF-01]

coverage:
  - id: D1
    description: "Complete S0 identity rejects missing or partial S0 evidence and binds the required run's observations and controls."
    verification:
      - kind: integration
        ref: "build/lane-budget/03-14.log, run 20261111T201229Z-22199, checks/s0-replay.sh"
        status: pass
    human_judgment: false
  - id: D2
    description: "The S0 candidate profile and L0 claim report tested model behavior and retain explicit hardware, audio, IPL, and scope limits."
    verification:
      - kind: other
        ref: "checks/s0-profile.sh --ready; checks/claim-lint.sh --corpus; current-run claim-check"
        status: pass
    human_judgment: false
  - id: D3
    description: "The clean-run evidence packet is prepared for G4 review without recording owner confirmation."
    verification:
      - kind: integration
        ref: ".planning/phases/03-s0-vertical-slice/03-EVIDENCE.md"
        status: pass
    human_judgment: true
    rationale: "Only the accountable owner can decide whether to accept the named software-model candidate and its assumptions; automation cannot clear G4."

duration: 89min
completed: 2026-11-11
status: complete
---

# Phase 03 Plan 14: S0 Evidence Binding Summary

**The clean required run now binds the original S0 diagnostic's guest, video, silent-sample, profile, identity, and control evidence to one source tree and passes the existing loaded budget.**

## Performance

- **Duration:** 89 minutes
- **Started:** 2026-11-11T18:58:41Z
- **Completed:** 2026-11-11T20:27:40Z
- **Tasks:** 3
- **Files modified or created:** 18 plan-scoped files, plus SUMMARY and planning-state metadata

## Accomplishments

- Added S0 fields and same-run sidecar evidence to the identity path. The validator binds source and generated-content identity, profile and timing assumptions, separate progress/video/audio digests, guest verdicts, exact cases/assertions/controls, inventory row logs, and the run id/tree. If any S0 row exists, the complete S0 row group and manifest are required; only a no-S0 inventory can take the mini path.
- Added the L0 `s0-diagnostic-001` claim and completed the `s0-ntsc-lorom` candidate record. The claim is limited to original diagnostic behavior and model observations. The profile retains `owner_confirmed=no`, `profile_scoped_claims=none`, and `model-not-qualified`; IPL execution and hardware accuracy remain out of scope.
- Recorded a clean required run for source commit `bcc1ad94162d842864edf9fabf2bb8a7b90deea3`, tree `1a015d952596bba6b4f4cc2024d117831fe9da858b73d1217a2302433f01a67d`, run `20261111T201229Z-22199`: 39/39 required rows and 39/39 controls passed. S0 evidence contains 95 assertions, 17 cases, 15 default controls, and an independent wrapper-control row with 17 assertions and 8 controls. The same log measured 228.03 seconds and parsed as loaded with `verdict=ok` against the unchanged 240-second ceiling; the idle ceiling remains 150 seconds.
- Kept four jobs and all row timeouts. The slowest final rows were core-mutants (38s), check-rights (29s), core-tests (19s), check-ledger (16s), and core-purity-mutations (13s). No attributable duplicate build or abandoned project process was found to remove. The first clean attempt exceeded the loaded budget at 270.89s; the existing bounded diagnosis was followed by one post-fix whole-lane run. Runtime variation remains unexplained, but the final measured run is within budget.

The final required run is recorded in `build/lane-budget/03-14.log`; the budget parser consumed that same log. Its S0 stream digests are recorded in `03-EVIDENCE.md` and are repeatability identifiers, not accuracy claims. The earlier clean attempt and its log remain preserved under `build/lane-budget/03-14-initial-run/` and `build/lane-budget/03-14-initial-red.log` for diagnosis.

## Task Commits

1. **Task 1: Bind the complete public diagnostic to current-run identity and exact execution inventory** — `2b28018` (TDD RED), `ac9892e` (identity implementation), `be36a54` (required controls and inventory coupling).
2. **Task 2: Write an honest diagnostic-only claim and complete tested profile fields** — `b86960b` (claim/profile), `b159005` (evidence anchors).
3. **Task 3: Measure the complete required path and prepare exact clean-head evidence for owner review** — `01985ab` (evidence preparation), `bcc1ad9` (post-failure rights/control/inventory fixes), `393d350` (final clean-run evidence).

## Files Created/Modified

- `scripts/lib/identity.sh`, `checks/identity-validate.sh`, and `checks/s0-replay.sh` bind and validate complete current-run S0 evidence.
- `checks/inventory.tsv` registers the exact S0 sequence and executes the claim check only after its cited rows have passed.
- `claims/s0-diagnostic-001.claim` and the two profile files describe the limited claim and unconfirmed candidate.
- `checks/s0-profile.sh`, `checks/check-rights.sh`, `docs/rights-guard.md`, and `docs/lessons.md` preserve meaningful controls and exact historical false-positive handling.
- `docs/checks.md`, `docs/decisions/phase3-timing.md`, `checks/lane-budget.tsv`, `AGENTS.md`, and the plan evidence/validation documents record the model limits, unchanged budget, and recurring rights-scan lesson.
- `.planning/phases/03-s0-vertical-slice/03-EVIDENCE.md` and `03-VALIDATION.md` contain the run identity, control inventory, evidence links, measured budget verdict, and per-task results.

## Decisions Made

- C4 repeats once per modeled field (357,368 clocks) in this candidate. This is an explicit software-model rule; the earlier provisional 256-clock-multiple constraint was withdrawn because the period is not divisible by 256 and no cited source established that constraint.
- C3, sample-rate and epoch, seeded beam phase, event priorities, and other timing details not established by the cited sources remain candidate-model assumptions. The silent-count output does not execute the SPC700, IPL, or DSP.
- The source's exact `token` assignment in the immutable `checks/s0-replay.sh` history was a rights-scan false positive. The live refusal reason variables were renamed `reason`; the historical disposition now checks the exact blob, path, line, and complete literal while preserving the locked denylist and unrelated-secret controls.
- No new resource allowance, threshold, concurrency, dependency, or cache was added. No unrelated process was stopped.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Updated the profile readiness negative control after profile evidence became tested.**
- **Found during:** Task 3, first clean required gate.
- **Issue:** The control still expected readiness to fail even after C3, C4, ratio, and phase fields were legitimately marked tested. The stale control went undetected.
- **Fix:** Exercise the live profile's positive readiness check and use a temporary candidate-status profile for the negative readiness control, so it fails for the intended pending status.
- **Files modified:** `checks/s0-profile.sh`.
- **Verification:** Focused profile control passed; final clean lane reported 39 controls passed.
- **Committed in:** `bcc1ad9`.

**2. [Rule 1 - Bug] Corrected evidence ordering and exact rights history matching.**
- **Found during:** Task 3, first clean required gate.
- **Issue:** The claim row ran before its cited S0 rows, creating missing-current-run-claim evidence. The rights detector also matched a historical refusal assignment whose variable name `token` looked secret-like even though live source was not a secret.
- **Fix:** Reordered the existing S0 profile/replay rows before claim validation without adding rows or IDs; renamed live refusal reason variables; and narrowed historical false-positive dispositions to exact blob/path/line/pattern plus the complete exact source literal. No whole-file suppression or history rewrite was added.
- **Files modified:** `checks/inventory.tsv`, `checks/s0-profile.sh`, `checks/s0-replay.sh`, `checks/check-rights.sh`, `checks/scheduler-adr.sh`, `docs/rights-guard.md`, `docs/lessons.md`, `AGENTS.md`.
- **Verification:** Rights history passed with 345 files and 803 blobs; all 35 rights-detector cases passed, including the same-path history control; focused inventory, profile, and replay controls passed; one bounded final clean lane passed.
- **Committed in:** `bcc1ad9`.

### Verification Diagnosis

The first clean lane at `01985ab` failed at 35/39 rows and took 270.89s under a loaded 240s ceiling. The root causes were the stale profile-readiness control, the exact immutable rights false positive, and claim evidence being checked before its source rows; identity/claim messages downstream of that ordering were cascades, not a separate stale-sidecar failure. Process inspection found no attributable duplicate or abandoned project workers. After the focused fixes and a clean committed tree, exactly one bounded whole-lane retest passed; no further lane retry was made.

The TDD RED used a current validator fixture with the required `cpu_vectors.full` prerequisite present and an S0 evidence field omitted. It failed with the semantic reason `identity.s0-identity-undetected missing S0 evidence`. An initial fixture attempt stopped earlier because that unrelated prerequisite was missing; it was corrected before capturing the required RED. The implementation then passed the same missing-evidence control and full integration lane.

**Total deviations:** 2 auto-fixed correctness issues, plus bounded integration diagnosis. **Impact:** Changes stayed within this plan's identity, claim, rights-control, and evidence boundaries.

## Issues Encountered

The first clean run's elapsed time was over the unchanged loaded budget. A filtered process inspection found no safe project-specific cleanup target or duplicate setup to eliminate. The post-fix run measured 228.03 seconds and passed the same-log budget parser. The cause of the runtime swing remains unknown; no host-idle requirement or budget relaxation was introduced.

## User Setup Required

None.

## Next Phase Readiness

Plan 03-14 is complete, and its exact clean-run packet is prepared. The S0 model candidate is still unconfirmed: G4 remains open because only the accountable owner can accept or reject its assumptions. No hardware accuracy, commercial content, audio compatibility, release authority, or Phase 03 completion is established here. Plan 03-15 remains responsible for the owner decision; no owner confirmation was recorded by this execution.

## Self-Check: PASSED

The summary, identity implementation, claim, profile, evidence packet, and validation map exist. All eight task/evidence commits are ancestors of the current plan head, and `git diff --check` passes.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
