---
phase: 02-65c816-cpu-and-bus-contract
plan: 11
subsystem: cpu-bus-testing
tags: [65816, deterministic-seed-sweep, claim-profiles, scheduled-vectors, lane-budget]

# Dependency graph
requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: CPU/bus foundation and preceding plan evidence, including Plan 02-16
provides:
  - Component-only flat-space 65C816 claim with bounded independence and timing language
  - Deterministic power-on seed sweep and three L0 model-contract claims
  - Pinned full-vector and wide-seed scheduled evidence
  - Passing idle and final clean-tree required-lane evidence under the original ceilings
affects: [phase-02-verification, phase-03-planning]

# Actuals (#2632)
actuals:
  tokens: 40814.5
  tasks: 3
  commits: 21
commits: 21
plan_head_before: b63d08a2b6182abb3c0dc856c9f0f227b93d3cdc
plan_head_after: e30ed5921b5e423b143e37cfaac202ac008abff6

# Tech tracking
tech-stack:
  added: []
  patterns: [component-only evidence profiles, deterministic seeded sweeps, preflight refusal before machine-state changes, exact symlink-target hashing]

key-files:
  created:
    - checks/seed-sweep.sh
    - fixtures/seed/sweep-seeds.txt
    - profiles/cpu-65816-flat.profile
    - claims/cpu-65816-001.claim
    - claims/core-bus-001.claim
    - claims/core-power-on-001.claim
    - claims/core-scheduler-001.claim
    - .planning/phases/02-65c816-cpu-and-bus-contract/02-SCHEDULED-EVIDENCE.md
  modified:
    - checks/claim-check.sh
    - tests/core/core_tests.c
    - scripts/lib/identity.sh
    - docs/checks.md
    - claims/RUNGS.md

key-decisions:
  - "The flat 65C816 profile is component-only and does not claim hardware qualification."
  - "Keep the original automatic 150-second idle and 240-second loaded budgets; the final idle run passed, so no relaxation was adopted."
  - "Refuse timing requests that cannot be represented before mutating machine state, and hash symlink targets byte-for-byte."

patterns-established:
  - "Seed-sweep evidence varies both power-on seeds and explicit fill patterns, with an uninitialized-read negative control."
  - "Claim evidence remains tied to the tested component and explicitly lists untested hardware behavior."

requirements-completed: [CPU-01, CPU-02, COR-04, COR-07]
coverage:
  - id: D1
    description: "A component-only flat-space 65C816 claim passes claim validation while retaining vector independence and hardware-timing limits."
    requirement: CPU-02
    verification:
      - kind: integration
        ref: "scripts/check.sh --lane required --require-clean, run 20261111T005608Z-80249"
        status: pass
    human_judgment: false
  - id: D2
    description: "Seeded power-on sweep and the bus, power-on, and scheduler model-contract claims pass the required lane and controls."
    requirement: COR-04
    verification:
      - kind: integration
        ref: "scripts/check.sh --lane required --require-clean, run 20261111T005608Z-80249"
        status: pass
    human_judgment: false
  - id: D3
    description: "The full pinned CPU vector set and 4,096-seed wide sweep pass in the single scheduled refresh."
    requirement: CPU-01
    verification:
      - kind: integration
        ref: "scripts/check.sh --lane scheduled, run 20261110T233603Z-44472; cpu-vectors-full ran=5080400; seed-sweep-wide sweep_runs=4097"
        status: pass
    human_judgment: false
  - id: D4
    description: "The scheduler decision record and final required lane pass while the original idle budget is met."
    requirement: COR-07
    verification:
      - kind: integration
        ref: "lane-budget.sh --plan 02-11, run 20261111T004905Z-49187; scripts/check.sh --lane required --require-clean, run 20261111T005608Z-80249"
        status: pass
    human_judgment: false

# Metrics
duration: 246min
completed: 2026-11-10
status: complete
---

# Phase 2 Plan 11: CPU claims, deterministic seed sweep, and budget evidence

**The flat CPU claim, seeded power-on sweep, and required validation now pass with bounded evidence and the original timing ceilings.**

## Performance

- **Duration:** 246 minutes from the first task commit through the final required gate.
- **Started:** 2026-11-10T15:52:28-05:00
- **Completed:** 2026-11-10T19:58:10-05:00
- **Tasks:** 3
- **Files modified:** 44 across the measured plan diff.
- **Plan commits:** 21, measured from `b63d08a2b6182abb3c0dc856c9f0f227b93d3cdc` through `e30ed5921b5e423b143e37cfaac202ac008abff6` before this metadata commit.

## Accomplishments

- Made the CPU claim sweep independent of claim filename ordering and added a delegated component-only flat-space profile. The claim does not establish SNES hardware timing or a confirmed hardware profile.
- Added deterministic power-on variation across 16 seeds and four fill patterns, plus a planted uninitialized-read control. Added bus, power-on, and scheduler model-contract claims with explicit limits.
- Fixed the four authorized review findings: overflow-safe clock advancement, explicit refusal for stalls the trace format cannot represent, exact symlink target hashing including trailing newlines, and stale claim-scope wording.
- Refreshed scheduled evidence once. Run `20261110T233603Z-44472` passed all 4 scheduled rows and 3 controls; `cpu-vectors-full` ran 5,080,400 vectors at the pinned manifest, `seed-sweep-wide` checked 4,096 generated seeds plus the canonical seed, and scheduled wall time was 664.90 seconds. Details and prior history are in [02-SCHEDULED-EVIDENCE.md](02-SCHEDULED-EVIDENCE.md).
- The single authorized idle budget run passed all 36 required rows and 36 controls in 127.01 seconds, automatically classified idle at load1 8.37 on 18 CPUs under the 150-second ceiling.
- The final required clean-tree gate passed on clean commit `e30ed59` as run `20261111T005608Z-80249`:

  ```text
  CHECK RESULT: PASS (36/36 required, 36 controls, lane=required) run=20261111T005608Z-80249
  ```

## Task Commits

1. **Task 1: Component-only profile and stable claim-sweep base** — `141aee0`, `02ec84a`.
2. **Task 2: Seed sweep and L0 model-contract claims** — `a05b98d`, `373a168`.
3. **Task 3: Scheduled evidence and budget gates** — `f52555b`, `20cdfbf`, `a362ccf`, `e30ed59`.

The separately authorized review fixes are in `31447eb`, `c4ab399`, and `c60caf9`. The remaining plan commits preserve validation stops, approvals, and readiness history; the full measured commit set is available from the plan ledger.

## Files Created/Modified

- `checks/claim-check.sh`, `profiles/cpu-65816-flat.profile`, and `claims/cpu-65816-001.claim` — stable component-only CPU evidence.
- `checks/seed-sweep.sh`, `tests/core/core_tests.c`, and `fixtures/seed/sweep-seeds.txt` — seeded power-on behavior and negative control.
- `claims/core-bus-001.claim`, `claims/core-power-on-001.claim`, `claims/core-scheduler-001.claim`, and `claims/RUNGS.md` — scoped model-contract claims.
- `scripts/lib/identity.sh` and `docs/checks.md` — exact identity evidence and measured lane data.
- `.planning/phases/02-65c816-cpu-and-bus-contract/02-SCHEDULED-EVIDENCE.md` and `02-11-CHECKPOINT.md` — scheduled, idle, and final gate evidence.

## Decisions Made

- The delegated CPU profile remains component-only and does not claim a hardware profile.
- The optional relaxed runtime-gate proposal was not adopted or needed: the original idle measurement passed, and the loaded proof remains under 240 seconds.
- Formal idle readiness uses only the established load1-below-half-CPU classification. CPU snapshots and process listings are contextual evidence; no unrelated processes were stopped and no artificial load was used.

## Deviations from Plan

### Owner-authorized review remediation

The bounded continuation fixed all four findings from `02-REVIEW.md` before refreshing scheduled evidence and using the remaining gates. Timing regressions and hash newline fixtures passed; the hash-only retry initially exposed an oracle mismatch with macOS `readlink` newline formatting, which was corrected with `readlink -n` and passed in the authorized retry. The original review remains as history, with remediation evidence in [02-REVIEW-FIX.md](02-REVIEW-FIX.md).

### Readiness rule clarification

An earlier advisory load1<4.5 and CPU-idle percentage suggestion was not part of the budget contract. Readiness was corrected to the formal load1<9 rule on 18 CPUs, three successive observations 15 seconds apart. The actual lane also classified idle; no ceiling or control changed.

### Existing G3 approval reconciliation

The requirements traceability row for CPU-01 still said `Pending (gate G3)` even though `docs/decisions/G3-ssts65816.md` records the owner's approval for this exact pinned fixture. The scheduled evidence used the same approved pin and `ssts65816-upstream-pin` passed in run `20261110T233603Z-44472`. After confirming that match, the stale traceability status was reconciled to Complete. Future per-fixture G3 approvals and G4/G7/G10/G11 remain unchanged.

## Issues Encountered

- Two earlier idle-classified measurements exceeded 150 seconds (175.81 and 234.72 seconds); their history is retained in `docs/checks.md`. The one authorized post-fix idle run passed at 127.01 seconds.
- The first post-fix hash oracle omitted the platform's LF suffix. The exact-byte correction passed the authorized hash-only retry. No extra core, hash, or scheduled run was performed after that retry.

## User Setup Required

None — no external configuration is required.

## Next Phase Readiness

Plan 02-11 execution and its gates are complete. Parent-owned Phase 02 verification, security, and validation audits remain; this plan did not advance to Phase 3. Hardware-profile and rights gates remain separate project decisions, and no hardware accuracy is claimed.

## Self-Check: PASSED

- Summary file exists at the expected Phase 02 plan path.
- Task, remediation, and evidence commits are ancestors of the current plan head.
- Idle and final required console logs are present, and the documented final PASS line matches the captured output.
- CPU-01, CPU-02, COR-04, and COR-07 checkboxes and traceability rows are complete; the exact approved G3 fixture pin matches scheduled evidence, while future fixture and hardware-profile gates remain unchanged.
- The source, claim, and profile stub scan found no TODO, FIXME, placeholder, or coming-soon markers.
- The roadmap records all 16 plans with summaries and keeps Phase 02 In Progress for the parent-owned verification and audits.

---
*Phase: 02-65c816-cpu-and-bus-contract*
*Completed: 2026-11-10*
