# Phase 3 prospective plan maintenance

Date: 2026-11-11. Scope: unexecuted 03-06..03-15 task procedures and two task attributes only. Plans 03-01..03-05, their summaries, commits and observed evidence are unchanged. This note is a durable lesson for later phase planning and execution.

## Cause and policy

03-05-SUMMARY.md records a genuine Task 1 behavioral RED and a Task 2 test-only expansion. The old Task 2 tdd="true" marker incorrectly required a second RED against facade behavior Task 1 had already implemented. No Task 2 RED was observed or fabricated; this maintenance does not rewrite that history.

workflow.tdd_mode=false remains the project policy. TDD markers bind an actual new observable production, checker or guest behavior, not every edit to a C test file. The task classifier's marker/behavior-block/non-test-source-path heuristic is not semantic truth: a shell wrapper or inventory path can make a coverage-only task look like source work. Classify the action and its before/after behavior first.

For an actual behavior change, write and run an executable expectation against the current behavior, retain its real semantic failure before the production/guest/checker GREEN, and rerun the same expectation. A missing registration, unlisted case, build failure, newly invented defect, or arbitrary impossible expectation does not substitute for that RED. An expected negative-control failure proves detector sensitivity; it is not automatically pre-implementation TDD evidence.

For pure test/coverage, inventory, record, documentation or existing-gate work, run the meaningful positive and negative verification directly and report its actual result. Passing new coverage against already-correct behavior is legitimate. If it exposes a real defect requiring a production correction, preserve the failing reproduction before fixing that defect; do not manufacture one merely to satisfy a blanket marker.

## Exact prospective changes

All original read_first, behavior expectations, actions after the added procedure prefix, acceptance criteria, verify commands, fails_when and done fields are preserved.

| Task | Actual scope | Prospective change and rationale |
|---|---|---|
| 03-06.1 | New S0 runner/parser/report observation behavior | Retain tdd=true; require an executable S0 semantic refusal/wrong observation before runner/parser GREEN |
| 03-06.2 | Recording/control coverage and documentation of Task 1 behavior | Keep unmarked; explicitly test-only verification, distinguish negative-control evidence from TDD RED |
| 03-07.1 | New canonical beam/frame behavior | Retain tdd=true; capture real frame/boundary failure before implementation |
| 03-07.2 | Public frame/metadata integration plus edge coverage/docs | Keep existing attribute; clarify real installed-consumer frame/region/duration failure before integration GREEN; no separate RED for later edge/docs work |
| 03-08.1 | New interrupt/status/read-side-effect behavior | Retain tdd=true; capture actual guest/bus assertion failure before core GREEN |
| 03-08.2 | New guest handlers/report sequence and public event oracle, plus ledger/ADR | Keep existing attribute; require current guest's actual missing event-sequence failure before guest/checker change; bookkeeping has no separate RED |
| 03-09.1 | New raw PPU glyph behavior | Retain tdd=true; capture actual independently expected raw-pixel failure before renderer GREEN |
| 03-09.2 | New guest uploads/result-dependent graphics plus controls/provenance | Keep existing attribute; capture old guest's actual wrong/missing glyph before guest change; coverage/provenance need no second RED |
| 03-10.1 | New DMA transfer/stall/frame behavior | Retain tdd=true; capture real transfer/hold/progress failure before DMA GREEN |
| 03-10.2 | New guest DMA path/report plus comparisons/records | Keep existing attribute; require guest DMA completion/report RED before guest change, because identical CPU-written pixels alone do not prove DMA |
| 03-11.1 | New canonical input/capture behavior | Retain tdd=true; capture actual manual/auto/timestamp failure before core GREEN |
| 03-11.2 | Facade queue integration/new guest capture behavior plus controls/ledger | Keep existing attribute; capture actual public delivery/capture failure before integration GREEN, then run controls normally |
| 03-12.1 | New rational sample stream/phase behavior | Retain tdd=true; capture actual independent count/phase failure before core GREEN |
| 03-12.2 | Public audio integration/new independent count detector plus docs | Keep existing attribute; capture real public count/length failure and genuine missing/truncated-output detector evidence before corresponding GREEN |
| 03-13.1 | Public contract/isolation/repeat/refusal test and control expansion | Remove tdd=true; verify already-implemented behavior without unconditional product RED; capture a real reproduction only if tests uncover a corrective production change |
| 03-13.2 | Serialization/seed/mode audit, tests, inventories, ADR and same-mutant anchor maintenance | Remove unconditional tdd=true; passing audit coverage is valid; any actual serialization/initialization omission requires its concrete failing comparison before the targeted production correction |
| 03-14.1 | New current-run identity bindings/validator behavior plus inventory reconciliation | Retain tdd=true; require actual missing/wrong binding or improperly accepted stale/missing artifact RED before checker/identity GREEN |
| 03-14.2 | Evidence-backed claim/profile/timing/check documentation | Keep unmarked; ordinary readiness/lint verification; pending fields are not a claimed behavioral RED/GREEN cycle |
| 03-14.3 | Existing gate execution, budget/evidence configuration and bookkeeping | Keep unmarked; ordinary verification and measurement, no fabricated behavioral RED |
| 03-15.1 | Review-packet documentation and existing readiness checks | Keep unmarked; ordinary record/readiness verification |
| 03-15.2 | Actual blocking-human G4 authority checkpoint | Unchanged; TDD is inapplicable and automation still cannot confirm G4 |

Eight existing behavioral tdd=true markers remain in the future plans. Only 03-13.1 and 03-13.2 lose unconditional markers. Existing unmarked integration/guest expansion tasks now have explicit semantic RED-before-GREEN ordering without adding blanket markers to their bookkeeping.

## Preserved boundaries

No task is added, removed, reordered or reduced. Dependencies, file ownership, requirements, claims, estimates/budgets, controls, exact inventories, four-job/background policy and G4 are unchanged. No product, API, ROM, implementation language, fixture-rights, hardware-accuracy or release scope is changed. Completed work is not replanned, retroactively classified or given invented evidence.

## Verification

- All ten changed plans pass verify.plan-structure with no errors or warnings.
- verify-failure-directions for Phase 3 reports zero blockers/warnings; all changed tasks retain their immediate nonempty failing direction.
- Exact before/after comparison proves changes are limited to the declared task action prefixes and the two 03-13 tdd attributes; all other plan text is identical.
- git diff --check passes. No implementation/test files were edited, no emulator tests were run, and no commit was created.

Next actor: parent performs independent plan-maintenance review, then continues already-authorized execution. No owner response is needed for this procedure correction.

## Independent maintenance review

**Verdict:** VERIFICATION PASSED — no current blocker or warning.

The review confirmed the prospective diff is limited to task-action procedure prefixes in plans 03-06..03-15 and removal of the two unconditional `tdd="true"` attributes from audit/coverage-only tasks 03-13.1 and 03-13.2. Completed plans 03-01..03-05, their summaries and recorded evidence are untouched. Requirements, accepted behavior, controls, dependencies, scope, resource ceilings and the late owner-controlled G4 gate are unchanged.

All eight remaining `tdd="true"` markers are on tasks introducing behavior. Mixed integration/guest tasks without that marker explicitly require a genuine behavioral RED before their behavior change. Test, audit, records and documentation tasks do not require an invented RED; where an audit uncovers a real defect, the plan requires preserving its concrete failing reproduction before the corrective change. Build failure, missing registration, or deliberately impossible expectations are explicitly excluded as substitutes for semantic RED evidence.

The fresh failure-direction probe contains 31 task commands and reports zero blockers/warnings; every row has a nonempty failure direction. The verify-path probe contains 31 rows with `not_applicable` status and zero findings; that status is not treated as proof of command-path existence, and no verify command changed in this maintenance diff. `git diff --check` passes. No tests or source code were run or changed.

No plan revision is needed for this maintenance diff. The parent may continue the already-authorized execution of plan 03-06.

## Follow-up execution clarification

During 03-06 execution, the current installed S0 runner was verified to refuse an input event
visibly (`facade.UNSUPPORTED set_input`); it does not yet prove end-to-end C4 delivery timing.
Before the next plan, the acceptance criteria for unexecuted task 03-11.2 were tightened to
require real timestamped events through moved-prefix `xkq-replay` and public `xkq_set_input`,
including target/lookahead and instruction-overshoot cases, guest-captured values plus the
applied-event count, and shifted/absent negative controls. The criteria also make clear that
`progress.ticks` is the absolute time origin while `progress.time_consumed` is per-advance
consumption, and that same-time insertion order stays in core queue tests because XKQR events
must be strictly ordered. This is an acceptance clarification only: it adds no task or file
ownership, changes no dependency or resource limit, and records no execution evidence. C4
delivery remains unverified until 03-11.2 runs.

