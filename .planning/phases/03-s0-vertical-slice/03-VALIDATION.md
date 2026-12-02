---
phase: "03"
slug: "s0-vertical-slice"
status: validated
nyquist_compliant: true
wave_0_complete: true
created: "2026-11-11"
---

# Phase 3 — Validation Strategy

## Test Infrastructure

Use the existing C17 core harness and shell inventory/control checks. Configuration:
`tests/core/CMakeLists.txt`, `checks/core-tests.expected`, `checks/inventory.tsv`.
No framework installation is required. Focused existing command:
`CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/core-tests.sh`.
Canonical integration command:
`CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash scripts/check.sh --lane required --require-clean`.
New loader/machine checks and controls must be authored and registered before use.
Retain the unchanged 150-second idle / 240-second loaded ceilings and four-job cap.
The pre-review candidate passed its loaded gate. The review-fixed clean candidate
passes all39requiredrows/controls but its319.13s wall time exceeds loaded240s. Historical Phase 2 allowances are not renewed.

## Sampling Rate

After each task, run focused checks for changed behavior and their relevant
negative controls. At integration points, run the required lane; a documentation-only
change does not require replaying unchanged expensive workloads. Before verification,
require clean-tree evidence for the completed implementation. Run scheduled CPU
regression if CPU behavior changes; reuse exact unchanged-workload evidence honestly.
All tests run in the background. Do not invent readiness heuristics or per-command
approval gates. The planner fills the exact per-task map and feedback expectations.

## Per-Task Verification Map

Plans 01–14 implementation evidence is recorded below; plan 15 is the owner gate. Each command has an immediate
fails_when sibling in its PLAN.md. Creator tasks author the named missing file before running it.
Every listed check must emit its nonempty exact case/control records; non-zero exit or missing/skipped
records fails. G4 is manual-only: its automated --ready check establishes readiness, never approval.

| Task | Wave | Requirement IDs | Threat refs | Secure/semantic behavior | Automated command (repository root) | File availability / creator | Status |
|---|---|---|---|---|---|---|---|
| 03-01.1 | 1 | COR-02, MAC-06 | T-03-01 | Positive facade imports pass; all old plants and the new defined-debug-symbol plant are caught for their intended token; old-miss/new-catch logs are retained. | `/bin/bash checks/facade-imports.sh && { /bin/bash checks/facade-imports.sh --control; test $? -eq 1; } && /bin/bash checks/bash32-compat.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-01.2 | 1 | COR-02, MAC-06 | T-03-01 | Documentation identifies the exact guard and evidence; no facade/header/core implementation has been expanded; existing inventory remains intact. | `/bin/bash checks/inventory-lint.sh && /bin/bash checks/claim-lint.sh && /bin/bash checks/facade-imports.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-02.1 | 2 | PRF-01, PRF-05, MAC-02, MAC-05 | T-03-02 | All required fields and unit conversions are explicit; cited facts and assumptions are distinct; missing-field and forged-confirmation controls fail; G4 stays pending. | `/bin/bash checks/s0-profile.sh && { /bin/bash checks/s0-profile.sh --control; test $? -eq 1; } && /bin/bash checks/claim-lint.sh` | s0-profile:03-02.1; own-task creation runs before verification | pass |
| 03-02.2 | 2 | PRF-01, PRF-05, MAC-02, MAC-05 | T-03-02 | New row/ID agree exactly; scheduler ADR lint passes; pending profile cannot back a scoped claim. | `/bin/bash checks/inventory-lint.sh && /bin/bash checks/scheduler-adr.sh && /bin/bash checks/bash32-compat.sh && /bin/bash checks/s0-profile.sh` | s0-profile:03-02.1; own-task creation runs before verification | pass |
| 03-03.1 | 3 | MAC-01, MAC-06 | T-03-03 | Good/fail images and refusal variants regenerate identically; ledger passes; byte drift is detected for s0.source; readable source explains guest report and no SRAM dependency. | `/bin/bash checks/s0-source.sh && { /bin/bash checks/s0-source.sh --control; test $? -eq 1; } && /bin/bash checks/check-ledger.sh && /bin/bash checks/check-rights.sh --history` | s0-source/gen-s0:03-03.1; own-task creation runs before verification | pass |
| 03-03.2 | 3 | MAC-01, MAC-06 | T-03-03 | Exact inventories accept s0-source, all generated files are accounted for, and existing identifiers/controls remain valid. | `/bin/bash checks/inventory-lint.sh && /bin/bash checks/check-names.sh && /bin/bash checks/bash32-compat.sh && /bin/bash checks/s0-source.sh` | s0-source/gen-s0:03-03.1; own-task creation runs before verification | pass |
| 03-04.1 | 4 | MAC-01, MAC-06, COR-02 | T-03-04, T-03-05 | Guest good/fail actually execute to different WRAM words; core tests and flat sample/mini vectors pass; ROM reads are bounded, immutable and share existing accounting. | `/bin/bash checks/s0-source.sh && /bin/bash checks/core-tests.sh && /bin/bash checks/cpu-vectors.sh --set sample && /bin/bash checks/cpu-vectors.sh --set mini && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | s0-source/gen-s0:03-03.1; own-task creation runs before verification | pass |
| 03-04.2 | 4 | MAC-01, MAC-06, COR-02 | T-03-04, T-03-05 | All malformed/edge ROM cases have exact expected refusals; serial state contains only canonical mutable fields; legacy/vector evidence is preserved. | `/bin/bash checks/core-tests.sh && /bin/bash checks/power-on-golden.sh && /bin/bash checks/scheduler-adr.sh && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-05.1 | 5 | MAC-01, MAC-06, COR-02 | T-03-06, T-03-07 | The installed consumer reads real guest good/fail reports; no debug imports or new allocation sites; L0 smoke and new S0 guest smoke pass. | `/bin/bash checks/s0-replay.sh && { /bin/bash checks/s0-replay.sh --control; test $? -eq 1; } && /bin/bash checks/facade-imports.sh && /bin/bash checks/core-purity.sh` | s0-replay:03-05.1; own-task creation runs before verification | pass |
| 03-05.2 | 5 | MAC-01, MAC-06, COR-02 | T-03-06, T-03-07 | All loader and allocation failure twins match their untouched sessions, report-buffer cases run explicitly, and s0-replay is a required inventoried check with impossible-verdict control. | `/bin/bash checks/s0-replay.sh && /bin/bash checks/inventory-lint.sh && /bin/bash checks/bash32-compat.sh && /bin/bash checks/refusal-twin.sh && /bin/bash checks/alloc-injection.sh` | s0-replay:03-05.1; own-task creation runs before verification | pass |
| 03-06.1 | 6 | MAC-06, COR-03, COR-05 | T-03-08, T-03-09 | Moved-prefix xkq-replay proves genuine guest PASS and FAIL; parser/expectation controls remain strict; separate stream domains and L0 checks pass. | `/bin/bash checks/s0-replay.sh && /bin/bash checks/l0-replay.sh && /bin/bash checks/l0-controls.sh && /bin/bash checks/consumer-ctest.sh` | s0-replay:03-05.1; own-task creation runs before verification | pass |
| 03-06.2 | 6 | MAC-06, COR-03, COR-05 | T-03-08, T-03-09 | Every control fires the intended parser/assertion token and default wrapper requires its case record; report success cannot be obtained from hashes alone. | `/bin/bash checks/s0-replay.sh && { /bin/bash checks/s0-replay.sh --control; test $? -eq 1; } && /bin/bash checks/claim-lint.sh && /bin/bash checks/check-ledger.sh && /bin/bash scripts/check.sh --lane required` | s0-replay:03-05.1; own-task creation runs before verification | pass |
| 03-07.1 | 7 | MAC-02, COR-05, PRF-01 | T-03-10, T-03-11 | Guest-independent frame events and forced-blank raw frames exist; first/variable durations and threshold/tie tests pass; CPU flat/vector contracts unchanged. | `/bin/bash checks/core-tests.sh && /bin/bash checks/cpu-vectors.sh --set mini && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-07.2 | 7 | MAC-02, COR-05, PRF-01 | T-03-10, T-03-11 | Runner observes every completed frame with exact metadata and no fixed frame-length assumption; L0 digests and descriptor behavior remain compatible. | `/bin/bash checks/s0-replay.sh && /bin/bash checks/l0-replay.sh && /bin/bash checks/facade-imports.sh && /bin/bash checks/s0-profile.sh` | s0-profile:03-02.1; own-task creation runs before verification | pass |
| 03-08.1 | 8 | MAC-02, MAC-06, PRF-01 | T-03-12 | Real guest handlers and status/peek tests pass; late-enable states stay distinct; event timing remains a stated model assumption with no facade debug hook. MAC-02's DMA portion remains open. | `/bin/bash checks/core-tests.sh && /bin/bash checks/cpu-vectors.sh --set sample && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-08.2 | 8 | MAC-02, MAC-06, PRF-01 | T-03-12 | Public guest PASS depends on real NMI/IRQ behavior; corrupted event expectation is rejected; source images and ledger match; ADR links tested events without implying hardware accuracy. MAC-02's DMA portion remains open. | `/bin/bash checks/s0-source.sh && /bin/bash checks/check-ledger.sh && /bin/bash checks/s0-replay.sh && /bin/bash checks/scheduler-adr.sh` | s0-source/gen-s0:03-03.1; own-task creation runs before verification | pass |
| 03-09.1 | 9 | MAC-04, MAC-06, COR-05 | T-03-13 | An original guest tile reaches copied raw video with independent pixel expectations; metadata/forced blank/wrap and purity/wasm checks pass. | `/bin/bash checks/core-tests.sh && /bin/bash checks/power-on-golden.sh && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-09.2 | 9 | MAC-04, MAC-06, COR-05 | T-03-13 | The good and failing programs produce distinguishable correct raw glyphs; semantic video controls fail independently of WRAM; source rights/identity remain complete. | `/bin/bash checks/s0-source.sh && /bin/bash checks/check-ledger.sh && /bin/bash checks/s0-replay.sh && /bin/bash checks/claim-lint.sh` | s0-source/gen-s0:03-03.1; own-task creation runs before verification | pass |
| 03-10.1 | 10 | MAC-02, MAC-04, MAC-06 | T-03-14, T-03-15 | Basic guest DMA transfers correct data, stalls CPU through the real seam, preserves frame delivery and rejects overflow without wrap; purity and legacy vectors pass. | `/bin/bash checks/core-tests.sh && /bin/bash checks/cpu-vectors.sh --set mini && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-10.2 | 10 | MAC-02, MAC-04, MAC-06 | T-03-14, T-03-15 | Public PASS and correct glyphs depend on actual DMA; corrupted count/event expectations fail; DMA/frame ordering and CPU holds are documented and tested. | `/bin/bash checks/s0-source.sh && /bin/bash checks/check-ledger.sh && /bin/bash checks/s0-replay.sh && /bin/bash checks/scheduler-adr.sh` | s0-source/gen-s0:03-03.1; own-task creation runs before verification | pass |
| 03-11.1 | 11 | MAC-03, MAC-06, COR-03, PRF-01 | T-03-16 | Manual/auto captures and boundary ties are independently tested; all queue failures preserve state and serialized pending events remain per-instance. | `/bin/bash checks/core-tests.sh && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-11.2 | 11 | MAC-03, MAC-06, COR-03, PRF-01 | T-03-16 | Installed runner input produces expected guest auto/manual captures; no-input/wrong/shifted cases fail for their intended semantic assertion sets; L0 controls remain valid. | `/bin/bash checks/s0-replay.sh && /bin/bash checks/s0-source.sh && /bin/bash checks/check-ledger.sh && /bin/bash checks/l0-controls.sh && /bin/bash checks/facade-imports.sh` | s0-source/gen-s0:03-03.1; own-task creation runs before verification | pass |
| 03-12.1 | 12 | MAC-05, COR-03, COR-05, PRF-01 | T-03-17, T-03-18 | Counts match independent rational arithmetic across real frame durations and chunkings; output size/bytes and overflow checks pass without any APU accuracy claim. | `/bin/bash checks/core-tests.sh && /bin/bash checks/power-on-golden.sh && /bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-12.2 | 12 | MAC-05, COR-03, COR-05, PRF-01 | T-03-17, T-03-18 | Public observations catch missing/truncated/wrong-count silence independently; per-frame/cumulative counts match; zero-sample chunks and labels pass while G4 remains open. | `/bin/bash checks/s0-replay.sh && { /bin/bash checks/s0-replay.sh --control; test $? -eq 1; } && /bin/bash checks/l0-replay.sh && /bin/bash checks/s0-profile.sh && /bin/bash checks/facade-imports.sh` | s0-profile:03-02.1; own-task creation runs before verification | pass |
| 03-13.1 | 13 | MAC-01, COR-02, COR-03, COR-05 | T-03-19, T-03-20 | All public twins and isolation/repeat subcases execute with nonempty independent comparisons; meaningful alias/state-change/injection-vacuity controls are caught. | `/bin/bash checks/s0-replay.sh && { /bin/bash checks/s0-replay.sh --control; test $? -eq 1; } && /bin/bash checks/refusal-twin.sh && /bin/bash checks/alloc-injection.sh` | s0-replay:03-05.1; own-task creation runs before verification | pass |
| 03-13.2 | 13 | MAC-01, COR-02, COR-03, COR-05 | T-03-19, T-03-20 | Complete mutable state matches across equivalent same-core runs; legacy/seed contracts remain green; mutation inventory has the same fourteen faults plus none. | `/bin/bash checks/core-tests.sh && /bin/bash checks/power-on-golden.sh && /bin/bash checks/core-purity-mutations.sh && /bin/bash checks/scheduler-adr.sh` | existing tracked harness; own-task creation runs before verification | pass |
| 03-14.1 | 14 | MAC-01, MAC-02, MAC-03, MAC-04, MAC-05, MAC-06, COR-02, COR-03, COR-05, PRF-01 | T-03-21, T-03-22 | Current-run identity includes complete nonempty S0 observations/semantics and every existing required row/control; stale/missing evidence is rejected. | `/bin/bash checks/s0-replay.sh && /bin/bash checks/inventory-lint.sh && /bin/bash checks/identity-determinism.sh && /bin/bash checks/identity-validate.sh && /bin/bash scripts/check.sh --lane required` | s0-replay:03-05.1; own-task creation runs before verification | pass — final clean run `20261111T201229Z-22199`: 39/39 rows, identity and sidecar bound to tree `1a015d952596bba6`; 95 assertions, 17 cases, 15 controls plus 8 control-row controls. The earlier dirty integration run `20261111T193538Z-60439` is debugging context only |
| 03-14.2 | 14 | MAC-01, MAC-02, MAC-03, MAC-04, MAC-05, MAC-06, COR-02, COR-03, COR-05, PRF-01 | T-03-21, T-03-22 | Profile record has all final tested fields/assumptions; diagnostic claim passes only with current-run evidence and retains silent/IPL/hardware limits; G4 remains visibly pending. | `/bin/bash checks/s0-profile.sh --ready && /bin/bash checks/claim-lint.sh && /bin/bash checks/claim-lint.sh --corpus` | s0-profile:03-02.1; own-task creation runs before verification | pass — readiness, claim lint, 35-negative/19-positive corpus lint, and current-run claim-check passed; claim is clean L0/diagnostic-only with 5 explicit not-tested limits; G4 remains pending |
| 03-14.3 | 14 | MAC-01, MAC-02, MAC-03, MAC-04, MAC-05, MAC-06, COR-02, COR-03, COR-05, PRF-01 | T-03-21, T-03-22 | The exact committed implementation has clean required-lane evidence and unchanged-budget verdict, with actual runtime/critical-path notes and no missing or accepted-away high threats; G4 package is concrete. | `mkdir -p build/lane-budget && /usr/bin/time -p /bin/bash scripts/check.sh --lane required --require-clean > build/lane-budget/03-14.log 2>&1 && /bin/bash scripts/lane-budget.sh --plan 03-14 --from-log build/lane-budget/03-14.log && /bin/bash checks/s0-profile.sh --ready` | s0-profile:03-02.1; own-task creation runs before verification | pass — clean commit bcc1ad9, run `20261111T201229Z-22199`, 39/39 rows and controls; same-log budget parse 228.03s loaded / 240s allowed, verdict ok; slowest core-mutants 38s, check-rights 29s, core-tests 19s, check-ledger 16s, core-purity-mutations 13s; G4 remains pending |
| 03-15.1 | 15 | PRF-01, PRF-05 | T-03-23 | The packet describes a concrete tested profile and recommendation, not speculative technical choices; readiness command passes while confirmation remains pending. | `/bin/bash checks/s0-profile.sh --ready && /bin/bash checks/claim-lint.sh` | s0-profile:03-02.1; own-task creation runs before verification | pass — candidate hash `5ce80d0b3e7835c00e04c2d25f119693997d77d63522029395cbeb2590ccfcdd` matches the archived run identity; `--ready` and claim-lint passed; G4 remains pending |
| 03-15.2 | 15 | PRF-01, PRF-05 | T-03-23 | The dated owner decision binds to the exact tested candidate; default, ready and confirmed validation pass; negative controls still reject invalid records/claims; no hardware accuracy claim is introduced. | `/bin/bash checks/s0-profile.sh && /bin/bash checks/s0-profile.sh --ready && /bin/bash checks/s0-profile.sh --confirmed && { /bin/bash checks/s0-profile.sh --control; test $? -eq 1; } && /bin/bash checks/claim-lint.sh` | s0-profile:03-02.1; owner reply recorded before verification | pass — owner confirmed on 2026-11-11; candidate SHA `5ce80d0b3e7835c00e04c2d25f119693997d77d63522029395cbeb2590ccfcdd`, final profile SHA `5271a745e58230037dfea980dfc0ea0dbaa31bebacc0d5b8d48aee969f359522`; default/ready/confirmed and claim-lint exited 0, control exited 1 as expected with invalid-record and pending-claim controls detected. Captured under `build/evidence/phase03-g4-confirmation/`. G4 is resolved; `profile_scoped_claims=none`, hardware remains unqualified, and parent goal verification is pending. |

## Feedback and resource expectations

Focused core/import/source/profile checks use the existing harness, not watch mode. Existing required-row
timeouts remain binding (core-tests 180s, facade-imports 30s, core-purity/wasm 60s); these are ceilings,
not measured expected runtimes. s0-profile starts with a 30s structural timeout, s0-source 60s and
s0-replay 180s matching its reused relocation path; measured workload timings are recorded below; they do not change the timeouts.
Capture measured configure/build/run/control time and nonempty case counts after the first run of each new
workload. Aim for focused feedback under a minute where the measured build permits it; never describe an
unmeasured or heavier integration command as a sub-minute check.

Measured 03-13 feedback: the complete `core-tests.sh` run passed all 139 inventoried cases in 11.31s
wall time; its S0 state workload completed eight policy/partition runs at clock 98,904 with
312,948-byte canonical snapshots and a nonzero 256x224 frame. `power-on-golden.sh` matched all 39
legacy rows; `core-mutants.sh` detected all 14 declared mutants and the `none` control survived as
expected. These timings are local observations, not new timeout ceilings.

Meaningful required-lane checkpoints: 03-06.2 (first real installed headless tracer), 03-14.1 (complete
identity/inventory integration), 03-14.3 (final clean committed implementation). The final timed clean
lane log is parsed with lane-budget --from-log to avoid a second measurement run. Retain 150s idle/240s
loaded lane ceilings and the four-job cap. Diagnose attributable duplicate setup/builds from the measured
critical path first. No persistent cache, dependency, extra concurrency or readiness/load approval heuristic
is authorized by this plan. Existing specifically bounded retry/resource stops remain in force; historical
Phase 2 allowances are consumed. Scheduled full CPU vectors are not a per-plan check; run the scheduled
lane if CPU semantics change under the existing limits, and retain unchanged-workload evidence honestly.

## Missing-file supply order

| Missing file/capability | Supplied by | First consumer |
|---|---|---|
| checks/s0-profile.sh, candidate profile/timing record | 03-02.1 | Same-task structural verification; --ready only after tested fields in 03-14 |
| tools/gen-s0.c, scripts/gen-s0.sh, original spec/ledger, checks/s0-source.sh | 03-03.1 | Same-task source verification, then real guest 03-04 |
| SNES envelope/production loader/report | 03-04 and 03-05.1 | Installed contract tracer 03-05.1 |
| checks/s0-replay.sh | 03-05.1 | Same-task installed guest check; runner stage expanded 03-06 |
| Core named cases | Each production behavior task | Same-task core-tests command; exact expected names updated together |
| 03-EVIDENCE.md, complete tested fields | 03-14 | 03-15 readiness and owner review |
| docs/decisions/G4-first-profile.md | Actual owner reply at 03-15.2 | --confirmed only after real reply |

No task claims a missing check passed. Existing L0 controls and fourteen core mutants plus none remain required.

## Wave 0 Requirements

- [x] Facade debug-import ratchet and real defined debug-symbol plant, before facade expansion.
- [x] Original readable diagnostic source and reproducible build-only generator/ledger.
- [x] LoROM success/refusal, bounds, allocation and failed-reload preservation cases.
- [x] Canonical mapping/timeline/interrupt/DMA/PPU/input/audio-count/frame metadata cases.
- [x] Integrated guest PASS/FAIL, independent output checks, repeatability and instance isolation.
- [x] Profile-record/claim checks and recorded C3/C4/ratio/phase diagnostic decisions.

Use the current exact-inventory protocol. Keep fourteen core mutants plus the none
control; use additional targeted semantic controls within that cap.

## Manual-Only Verifications

| Behavior | Requirement | Why Manual | Test Instructions |
|---|---|---|---|
| Confirm the concrete tested profile | PRF-05 | Owner G4 authority | Present completed profile fields, evidence, limits and recommendation before profile claims or phase exit. Initial target delegation does not close this gate. |

Other selected phase behaviors must have automated verification.

## Validation Sign-Off

- [x] Every actual task has automated verification or an explicit prerequisite.
- [x] No three consecutive tasks lack automated checks.
- [x] Missing references are supplied before their consumers.
- [x] No watch mode; four-job limit preserved.
- [x] Measured feedback expectations recorded for the completed workload.
- [x] Post-execution coverage audit and final gate reconciliation support nyquist_compliant from retained current evidence.

Approval: independently audited coverage and the review-fixed correctness run are current; its aggregate runtime remains over but the owner deferred that exit condition to Phase 4. G4 was confirmed for the exact bounded diagnostic model on 2026-11-11; no scoped accuracy claim is active. Parent goal verification is pending.

## Preapproval validation audit

See `03-VALIDATION-AUDIT.md`: 31 entries reviewed, 29 implemented tasks, ten automated
requirements covered, no behavioral coverage gap or implementation blocker.
The `bcc1ad9` clean result in rows 03-14.1/3 remains historical after the review fixes;
current candidate correctness is now PASS39/39 with39controls at eadd786, while
the same-log budget verdict is over (319.13s / loaded240s).
`nyquist_compliant` remains false pending the final post-execution audit; the owner
deferred the aggregate runtime exit gate to Phase 4 without changing its failed
measurement. G4 remains a separate manual owner decision.

## Validation Audit 2026-11-11

| Metric | Count |
|---|---|
| Gaps found | 0 |
| Resolved | 0 |
| Escalated | 0 |
| Pending gates | 0 G4 owner decisions; 1 deferred Phase 4 runtime follow-up; Phase 3 goal verification pending |

## Post-review clean candidate evidence

Run `20261111T215310Z-35116` on clean `eadd786f3d818d60313f6c79735c88340e9f269e`:
all39required rows and39controls PASS; regression exit0. Same log
`build/lane-budget/03-preapproval.log` measures319.13s, loaded ceiling240s,
verdict over; sampled load51.00 /18CPUs. This establishes current correctness
and exact identity, not budget compliance. The owner has deferred only the
aggregate timing gate's effect on Phase 3 exit; the `over` result and unchanged
targets remain. No additional full run is authorized. See
`03-PREAPPROVAL-RUNTIME.md` and the Phase 4 follow-up for bounded evidence. G4
remains the separate Phase 3 owner gate.

## Evidence retention after the final correctness run

The canonical runner pruned the earlier `build/check/wr01-control-fix` focused
folder. The audits above describe the files available at their audit time;
those older logs are no longer claimed retained. The later source-bound clean
run independently exercises the repaired observer and NULL control and passes
all required checks/controls. Its results, 78 row/control logs, identity,
sidecar, timed log and exact copied-file hashes are preserved outside normal
check cleanup in `build/evidence/phase03-reviewed-eadd786/`. The archive manifest
and 52-path source manifest bind the unchanged tested implementation. The
aggregate 319.13-second timing failure remains explicit; copies create no new
runtime evidence or permission.

## Actual owner runtime decision — 2026-11-11

Exact reply: "Defer timing gate to Phase 4 (Recommended)". The aggregate
required-check timing obligation is owner-deferred for Phase3 exit and carried
by `.planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md` into
Phase4. Its319.13s/loaded240s result remains a failure against the unchanged
target; this is an explicit exit-policy deferral, not a passing measurement.
All required checks/controls,4jobs,row timeouts,14mutants+none and no-full-retry
stop remain. No security implementation risk is accepted or new resource window
granted. See the approved runtime decision for exact scope. G4 was later
confirmed for the exact tested model profile on 2026-11-11; its record and
post-reply checks appear below. The profile remains `model-not-qualified` and
has no scoped claim.

## Post-reply G4 validation — 2026-11-11

The owner reply is recorded against the pre-confirmation candidate hash and the
final profile hash after administrative status fields changed. Post-reply
default, `--ready`, and `--confirmed` checks passed; `--control` exited 1 with
its expected negative-control detections; `claim-lint` passed. The focused logs
are retained in `build/evidence/phase03-g4-confirmation/`. This closes the G4
decision only; the measured 319.13s/240s runtime remains over and Phase 3 goal
verification remains with the parent executor.

## Final coverage reconciliation

The independent zero-gap coverage audit is reconciled in
`03-VALIDATION-AUDIT.md` against the preserved reviewed correctness run, the
explicit runtime exit-policy deferral, completed plan15 packet and actual owner
reply, plus source-bound post-reply checker results. All task rows now have
checks or their completed explicit prerequisite. Nyquist compliance is true for
coverage/feedback only; the runtime overrun and Phase4 follow-up remain, and
final goal verification is a separate parent step. No new runtime was launched.

> Note (2026-12-02): the S0 profile hash quoted in this record (`5271a745...`) is historical. The APU labels were revised by `docs/decisions/G4-profile-revision-apu-labels.md`; this record stays valid for what it was.
