# Phase 3 pre-approval review order

This is orchestration guidance under the standing instruction to finish authorized
implementation, tests, reviews and fixes before asking the owner to approve a
concrete result. It changes no product scope, gate, resource limit or claim.

## Before the concrete G4 question

1. Complete the implementation and current-run evidence through plan 03-14.
   Preserve the exact tested source/build/profile/fixture identities and separate
   progress, raw video, raw audio and semantic guest assertions.
2. Run the required code review, security audit, validation audit and regression
   checks on that completed implementation before presenting the G4 question.
   Use the installed GSD skills/typed roles and active model plus effort mapping.
   Include all Phase 3 changes, especially earlier-plan integration fixes and the
   transferred facade debug-import guard. Do not wait until after owner approval
   to discover implementation defects that tools can find now.
3. Fix attributable findings within the approved phase and resource limits, then
   run focused checks and any required clean-tree gate for the final changed
   workload. No blind retries, removed controls, manufactured load or silent
   ceiling changes. Reuse unchanged evidence honestly; metadata-only updates do
   not justify repeating expensive runtime workloads.
4. Produce a goal preflight. G4/PRF-05 can remain the sole expected owner-dependent
   gap; never require owner_confirmed=yes as a prerequisite for preparing its
   question. Do not mark the phase complete or fabricate a passed final verifier.
   Any other missing implementation, blocking finding or unexamined evidence is
   resolved or plainly surfaced before requesting profile approval.
5. Present the tested candidate fields, source facts, model assumptions,
   limitations, audit results and recommendation in plain language with optional
   evidence links. The owner selects the concrete tested profile; initial-target
   delegation is not this confirmation. G9 IPL stance, future fixtures, hosting,
   visibility, license and release/name gates remain independent.
6. After an actual G4 reply, record it verbatim against the exact candidate,
   reconcile authority-dependent checks and final verification/bookkeeping.
   If the reply changes implementation, do the necessary fixes and verification
   before claiming completion. Owner approval is never a substitute for tests.

## Evidence honesty and efficiency lessons

- A shared requirement ID in plan frontmatter is not proof of its full scope.
  MAC-02 stays pending until timeline, interrupts and basic DMA all have evidence.
- Match TDD requirements to actual new behavior; do not manufacture a failure for
  a test-only task whose behavior was already implemented. Preserve process gaps.
- After changing a diagnostic fixture, pass the fresh unmutated suite before
  changing mutant expectations. Attribute every kill to an assertion, not missing
  files, stale identities or an outdated execution budget.
- The required lane passed on d2489e6 with all checks/controls in 131.51 seconds
  under the existing 150-second idle limit. Later implementation changes need
  their own final evidence; this earlier-workload result is not a current-head
  verification. Keep the four-job and fourteen-mutant-plus-none limits.

Next actor: the orchestrator follows this order at implementation closeout. No
owner action is needed while ordinary implementation and review remain.
