---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "10"
subsystem: hosted-ci-and-consumer-handoff
tags: [ci, c17, cmake, handoff, evidence]
requires:
  - phase: 04-headless-runner-and-installed-artifact-proof
    provides: candidate-bound runtime evidence and approved G5 private-hosting scope
provides:
  - truthful hosted-CI status and explicit external capability/authority blockers
  - exact installed C consumer comparator handoff for Phase 5
affects: [05-libfuturo-adapter-proof-and-milestone-close]
actuals:
  tasks: 2
  commits: [b4923dd]
tech-stack:
  added: []
  patterns: [read-only evidence reconciliation, exact installed-artifact handoff]
key-files:
  created:
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md
  modified:
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-VALIDATION.md
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-SUMMARY.md
    - .planning/STATE.md
    - .planning/state.json
    - docs/decisions/phase4-second-target.md
key-decisions:
  - "Do not claim a hosted run or critical-path review when the repository and run are unavailable."
  - "Keep Phase 4 open while hosted CI and the failed aggregate runtime gate remain unresolved."
  - "Phase 5 receives a C installed-consumer comparator contract, not an adapter implementation or qualified route."
requirements-completed: []
coverage:
  - id: D1
    description: "Reconcile hosted evidence and hand off the exact installed C consumer boundary."
    verification:
      - kind: other
        ref: ".planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md"
        status: blocked
    human_judgment: true
    rationale: "The exact handoff is documented, but the external hosted-run gate and separate runtime authority are unavailable."
duration: not recorded
completed: 2026-11-12
status: blocked
---

# Phase 4 Plan 10: Consumer handoff ready; hosted evidence blocked

The installed C consumer contract and remaining requirement evidence are
documented. No hosted run occurred, so the hosted CI task and Phase 4 closure
remain blocked.

## Completed local work

- Recorded the exact native package, runner, library, header, profile and
  workload identities, manifest schema, expected semantic assertions, output
  layouts, ownership/failure rules and Phase 5 comparator boundary in
  `04-HANDOFF.md`.
- Recorded that local CI policy selftests do not constitute hosted evidence.
  G5 source binding remains pending; the GitHub endpoint returned 404 and the
  connector lacks repository creation and full-history push. No external
  write, Actions enablement or hosted job occurred.
- Reconciled requirement status: PKG-02/03 complete; RUN-04, RUN-05, PRF-10,
  FND-05 and FND-06 remain pending. The WASI replay's detailed evidence file
  was lost during cleanup and no replay rerun is authorized.
- Corrected a stale second-target paragraph that said local throughput never
  ran. It now distinguishes the historical WASI proof from the later local
  runtime windows.
- Updated GSD state to Plan 10 blocked, with the project owner as the next
  actor for the external connector capability and any new exact runtime-window
  decision.

## Verification and limits

The CI selftest validates local workflow and evidence policy only. The
authority check fails closed because `source_commit=pending`, and the retained
evidence check refuses the absent hosted result directory. Neither command
starts CI. Inventory and claim lint validate records and wording, not hosted
behavior. See `04-CI-REVIEW.md` for the no-run disposition and exact next
evidence.

The exact one-run hosted authority was not granted. The local required-run
window is consumed and failed; any new full run requires a new exact owner
approval after the candidate and unresolved `check-rights` timeout are reviewed.
Phase 5 must not begin from this handoff while Phase 4 remains incomplete.

## Next actor

The project owner acts next to provide a GitHub route with repository creation
and full-history push, and separately decide whether to authorize another
candidate-bound local required-lane run and one hosted run. Until then, no
agent should enable Actions, upload source, launch hosted CI, retry the full
lane, or advance to Phase 5.

---
*Phase: 04-headless-runner-and-installed-artifact-proof*
*Updated: 2026-11-12*
