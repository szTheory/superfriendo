---
phase: quick-261201-oaa
plan: 01
type: execute
wave: 1
depends_on: []
files_modified:
  - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md
  - docs/performance.md
  - .planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md
  - .planning/todos/done/2026-11-11-qualify-required-lane-runtime.md
  - .planning/REQUIREMENTS.md
  - .planning/ROADMAP.md
  - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md
  - .planning/STATE.md
autonomous: true
requirements: [PRF-10, RUN-04, RUN-05, FND-05, FND-06]
estimate:
  tokens: 70000
  raw_tokens: 35000
  tasks: 2
  confidence: low
must_haves:
  truths:
    - "04-RUNTIME.md records the consumed 5278d4bd54dc required-lane window (98.17s, 42/42 rows, 42 controls, loaded mode, verdict ok) and the consumed 3-sample throughput window, each labelled local, one machine, under load"
    - "The idle 150s target is stated as not measured/not claimed; no target, timeout, row, control or mutant changed"
    - "docs/performance.md lists the three new installed-runner samples in log order (25,420,437 / 31,066,790 / 29,613,266 master clocks per host second) tied to commit 5278d4bd54dc and runner sha 059dcf4d..., with no accuracy or benchmark claim"
    - "The runtime todo is closed (moved to .planning/todos/done/) only if its own exit criteria are met by the evidence; otherwise the residue is stated"
    - "FND-05 and FND-06 stay Pending (no hosted run exists); status edits to PRF-10, RUN-04, RUN-05 are made only where evidence meets the requirement text"
    - "04-HANDOFF installed-package hashes (bound to e9b43808...) are NOT re-sealed; the 5278d4b package identity is noted as a follow-up for the final handoff re-seal"
    - "STATE.md names Phase 4 open only for hosted CI (04-10 Task 1: G5 4-minute lane-step-cap amendment plus a separate hosted-run window, both owner) and the final handoff re-seal"
    - "claim-lint.sh and inventory-lint.sh pass; no lane, throughput or hosted run was executed"
  artifacts:
    - path: ".planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md"
      provides: "dated section for both consumed windows plus c7e1097 context"
    - path: "docs/performance.md"
      provides: "new throughput sample table, scoped wording"
    - path: ".planning/todos/done/2026-11-11-qualify-required-lane-runtime.md"
      provides: "closed todo (if criteria met)"
  key_links:
    - from: ".planning/REQUIREMENTS.md"
      to: ".planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md"
      via: "status rows cite the 5278d4bd54dc evidence section"
---

<objective>
Record, truthfully and without running anything, the two consumed Phase 4 windows on candidate 5278d4bd54dc (required lane PASS 98.17s loaded; three throughput samples) and propagate the true status to the runtime record, performance doc, runtime todo, requirements, roadmap, handoff and STATE.

Purpose: the repo currently says "no passing required lane or throughput run exists". That is now false and must be corrected, while FND-05/FND-06 and the G5 hosted window stay honestly open.
Output: edited docs only, one commit.

HARD STOPS (apply to every task): run no lane, throughput or hosted window. Never run `scripts/check.sh --lane required` or any `scripts/phase4-runtime.sh` run mode. No GitHub write. Do not edit `.github/workflows/required.yml` or `docs/decisions/G5-hosting.md`. Do not change any target (150/240), row timeout, row, control or mutant. Use `/bin/bash` for scripts. Evidence under `build/evidence/` is read-only. AGENTS.md takes precedence over anything here.
</objective>

<execution_context>
@~/.claude/gsd-core/workflows/execute-plan.md
@~/.claude/gsd-core/templates/summary.md
</execution_context>

<context>
@AGENTS.md
@.planning/STATE.md
@.planning/REQUIREMENTS.md
@.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md
@.planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md
@.planning/phases/04-headless-runner-and-installed-artifact-proof/04-VALIDATION.md
@.planning/phases/04-headless-runner-and-installed-artifact-proof/04-10-PLAN.md
@.planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md
@docs/performance.md
@docs/decisions/phase4-runtime-windows.md
</context>

<tasks>

<task type="auto">
  <name>Task 1: Record the consumed windows (04-RUNTIME.md, docs/performance.md) and disposition the runtime todo</name>
  <files>.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md, docs/performance.md, .planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md, .planning/todos/done/2026-11-11-qualify-required-lane-runtime.md</files>
  <read_first>
    - build/evidence/phase4-runtime-5278d4bd54dc/approval.tsv, consumption.tsv, required.log (tail), run-required.out, run-throughput.out, throughput-metadata.txt, throughput-observations.txt, throughput-1.log, throughput-2.log, throughput-3.log, host-throughput-1.txt, host-throughput-2.txt, host-throughput-3.txt, uptime.before
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md (last section is "Consumed required-lane window at c7e1097b78e0 (2026-12-01)"; mirror its style)
    - docs/performance.md (the Emulated throughput table and the Required-lane wall time section)
    - .planning/todos/done/2026-11-11-reject-facade-debug-hook-imports.md (done-file front matter convention: status: done) and the todo to be dispositioned
  </read_first>
  <action>
Step A, re-confirm before writing. Re-read the evidence files and confirm each of these against them; if any differs, write the evidence value and flag the difference in the SUMMARY. Facts: candidate commit 5278d4bd54dc6c2a3c55052152196b1a9ba59c5a, tree 7ea63574cb2de5894fa2bbd39b948d267e48b68028c69fa1b61bf6cf3eb3b330, package_manifest_sha256 3573d80fac7021b0eb3235ce4bd55ca0754f7df11eea7ef9e830f436d310b9a4, runner_sha256 059dcf4d543a678eeb2918410a27d2a1de7b909553c2b3f3d2e7ba75ae6e2d8a, owner_reply "yes approve" recorded 2026-12-01T22:26:00Z, required_runs=1, throughput_runs=3, hosted_runs=0, max_build_jobs=8; required result `CHECK RESULT: PASS (42/42 required, 42 controls, lane=required) run=20261201T222625Z-61695`, real 98.17s, start load1 31.24 on 18 CPUs, BUDGET mode=loaded ceiling=240 verdict=ok, consumption row `required 1/1 exit=0,budget_exit=0,identity_exit=0`, SLOWEST rows check-rights 44s, checker-selftest 29s, core-tests 21s, poison-differential 21s, identity-determinism 17s; throughput consumption rows 1/3, 2/3, 3/3 pass then `3/3 complete`.

IMPORTANT sample order: the evidence logs give, in sample order 1, 2, 3, elapsed_ns 3,934,000 / 3,219,000 / 3,377,000 and master_clocks_per_second 25,420,437 / 31,066,790 / 29,613,266. Use exactly this order (the task brief listed the same three values in a different order). Read the one-minute load before each sample from host-throughput-N.txt (the sample-1 file shows load averages 17.61 24.77 26.99). Each sample: 100,004 clocks executed, 1 frame, 149 audio samples, 74 chunks, guest verdict 600d, failure bits 0000, progress/video/audio repeatability digests ca144a13..., 53d6b099..., 6bbfbc0a... (full values in throughput-observations.txt).

Step B, 04-RUNTIME.md: append one new section dated 2026-12-01 titled for the consumed windows at 5278d4bd54dc, after the existing c7e1097 section. Content, in this order: (1) bound candidate and approval (commit, tree, package manifest sha, runner sha, owner reply and scope as recorded in approval.tsv, hosted_runs=0, build-job cap 8, workers 4); (2) required lane window: command `/bin/bash scripts/check.sh --lane required --require-clean`, result, wall time, load, mode, ceiling, verdict, slowest rows, all three exit codes 0, consumed, not to be retried; compare to the 397.66s serial measurement at 9038d34 (state the load differed and that this is a record, not a causal claim about the scheduler); (3) the earlier c7e1097 window context in one short paragraph: 83.19s with all 42 rows and controls passing but final FAIL from the latent E_ORPHAN fixed in 5278d4b (cross-reference the existing section, do not rewrite it); (4) throughput window: three samples table, sample order as above, runner sha, identity digests equal to the earlier repeatability observations, with the sentence that these are installed-runner measurements of one identified diagnostic profile on one host under load; (5) stale-lock note: the first throughput command was refused with `runtime.concurrent-or-locked` before starting, so nothing was consumed, because Finder had written a `.DS_Store` into the leftover `.runtime-lock` directory; the lock directory held nothing else and no process owned it, so it was removed by hand; (6) recurring environment hazard: Finder `.DS_Store` files have now broken a precondition in `.tools/` (RUN-05 SDK manifest, earlier this day), `build/evidence/` and `.runtime-lock`; recommend closing Finder windows on the repository (and optionally the owner's own Finder setting) before any window; (7) what this does and does not show: loaded-mode ceiling 240s is met by a passing lane; the idle 150s target was not at issue because the host was loaded (mode=loaded) and is neither claimed met nor measured; no target, timeout, row, control or mutant changed; local evidence from one machine under load; no hardware-accuracy, hosted CI, browser, release or ABI claim; hosted CI (FND-05/FND-06) remains unevidenced. Do not describe the loaded pass as an idle-qualified result. Do not use the words in the claim-lint ban list (see checks/claim-lint.sh) in docs/ prose.

Step C, docs/performance.md: add a second throughput table after the existing 2026-11-12 table, headed with the candidate (commit 5278d4bd54dc, tree prefix 7ea63574cb2d, installed runner sha 059dcf4d543a678eeb2918410a27d2a1de7b909553c2b3f3d2e7ba75ae6e2d8a, package manifest sha 3573d80f...), columns Sample / Host elapsed / Master clocks per host second / one-minute load before sample; same workload (s0-ntsc-lorom, seed 0123456789abcdef, content a8f3e9eb..., recording 5f5194a3..., 100000 requested master clocks, 100,004 executed). State: three fresh invocations, no warmup, 60s per-process and 180s total limits, all passed semantic and identity checks, digests equal to the earlier candidate's, host macOS 26.6.2 arm64 Mac17,9 18 CPUs. Label them installed-runner measurements of this identified diagnostic profile on the named candidate under observed host load; explicitly not accuracy evidence, not a benchmark claim, not a performance target, and not comparable to the earlier candidate's table without noting the different candidate, package and load. Then in the Required-lane wall time section add a paragraph: the 5278d4bd54dc run passed 42/42 rows and 42 controls in 98.17s in loaded mode against the unchanged 240s ceiling; the idle 150s target was not measured; the earlier Phase 3 319.13s and Phase 4 555.93s/397.66s results stay recorded as history. Keep the existing sentence that harness wall time and emulated throughput are separate measurements.

Step D, runtime todo disposition. Check each exit criterion in the todo body against the evidence: reproducible wall-time baseline with exact source, content, recording, profile, output, host and resource conditions recorded (approval.tsv plus the new 04-RUNTIME section); throughput kept distinct from the wall-time gate (yes); every required check/control, 14 mutants + none, four jobs (now cap 8 by owner-approved docs/decisions/phase4-build-cap-2026-12-01.md) and row timeouts preserved (verify by reading consumption/required.log that rows are 42/42 and by `git diff 9038d34 -- checks/lane-budget.tsv` showing no timeout/target change; read only); history-extraction opportunity evaluated before a patch (documented in the 2026-11-13 sections); no target silently raised; no blind retry. The gating failure was the loaded 240s ceiling (319.13s at load 51); a passing lane at 98.17s in loaded mode meets it. If all of this holds, close the todo: append a `## Closure (2026-12-01)` section giving the evidence and stating the residue plainly (the idle 150s figure was not measured on an idle host; that is an unmet measurement, not a failure, and does not reopen the Phase 3 deferral whose failed gate was the loaded ceiling; hosted-lane timing is a separate FND-06 matter), set front matter `status: done`, and `git mv` the file from `.planning/todos/pending/` to `.planning/todos/done/` (the done directory is the repo convention, per the existing done todo). If any criterion is not met, leave the file in pending, set no done status, and add a `## Disposition (2026-12-01)` section naming exactly what remains.
  </action>
  <verify>
    <automated>/bin/bash checks/claim-lint.sh && /bin/bash checks/inventory-lint.sh && grep -c "5278d4bd54dc" .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md docs/performance.md && grep -n "25,420,437" docs/performance.md && ! git status --short | grep -E "required.yml|G5-hosting"</automated>
  </verify>
  <done>04-RUNTIME.md has the new dated section with all seven parts; performance.md has the second throughput table with scoped labels and the wall-time paragraph; the todo is either in .planning/todos/done/ with status done and a Closure section, or still pending with a Disposition naming the remainder; both lints pass; no file outside the listed ones changed.</done>
</task>

<task type="auto">
  <name>Task 2: Propagate true statuses (REQUIREMENTS, ROADMAP, HANDOFF, STATE) and commit</name>
  <files>.planning/REQUIREMENTS.md, .planning/ROADMAP.md, .planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md, .planning/STATE.md</files>
  <read_first>
    - .planning/REQUIREMENTS.md lines for PRF-10, RUN-04, RUN-05, FND-05, FND-06 (checkbox list near lines 22-23, 66-67, 106 and traceability table near 155-156, 184-185, 205)
    - .planning/ROADMAP.md Phase 4 section (heading "### Phase 4", carry-over note, Success Criteria 1, 3, 4, 5, Gates, Plans list incl. 04-10) and the Phase 4 progress row near line 363
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md "Requirement status and limitations" table, "Exact native installed artifact" and the paragraph about the removed evidence.tsv
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-VALIDATION.md rows 04-04-01..03 and the PRF-10 rows
    - .planning/STATE.md Pending Todos, Blockers/Concerns (the 2026-12-01 bullets), Current Execution Outcome, Session Continuity / Next actor
    - the Task 1 04-RUNTIME.md section just written
  </read_first>
  <action>
Apply status edits with Edit (scoped replacements), never whole-file Write. Decide each requirement by reading its text against evidence; change a status only when the evidence fully covers every clause of the requirement text, and in every changed row cite the evidence location (04-RUNTIME.md section, date 2026-12-01).

PRF-10 ("a performance lane measures emulated throughput on identified equal workloads with output and profile held constant, and no optimization lands without a measured bottleneck"). Check three things: the installed throughput lane exists and produced passing samples on the identified workload with output mode and profile held constant (new and 2026-11-12 samples, same content/recording/profile/output mode); it is outside the PR gate (ROADMAP success criterion 5, docs/decisions/phase4-runtime-windows.md); and the optimizations that landed in this phase (history extraction, DAG scheduler, consumer-build reuse, ledger control) each had a recorded measurement in 04-RUNTIME.md. The runtime-qualification condition (loaded 240s ceiling) is met by the 98.17s passing lane. If all hold, mark PRF-10 `[x]` in the checkbox list and `Complete` in the traceability table with a note that harness wall time and emulated throughput remain separate measurements; if any clause is not covered, leave Pending and write exactly what is missing. Do not claim the idle 150s target.

RUN-05: already `[x]`/Complete in REQUIREMENTS.md from the 2026-12-01 WASI replay re-run (evidence build/evidence/phase04-wasi-replay/run.2w6ORD/evidence/evidence.tsv); leave it, but make 04-HANDOFF.md agree (its table and the paragraph saying the evidence was removed and no rerun is authorized are stale for RUN-05 only): set the row to Complete, determinism control only, cite the re-run and Q4 grant, keep "no browser claim".

RUN-04 ("audio checks assert sample counts and signal properties sufficient to catch silent, missing, truncated or stuck audio"): the evidence is 04-VALIDATION rows 04-04-01..03 (observer selftest with 16 named cases covering silence, stuck samples and omitted chunk; owner-approved observer-only interpretation of 2026-11-12 recorded and checked by `/bin/bash checks/audio-observer.sh --scope-record-check`) with S0 machine audio still counted silence. You may re-run that one read-only scope check and `/bin/bash checks/audio-observer.sh --selftest` to confirm they still pass (neither is a lane, throughput or hosted run; if either fails or takes unexpectedly long, stop and leave RUN-04 Pending). If both pass and the owner interpretation record exists, mark RUN-04 Complete with the stated bound ("observer-only per the 2026-11-12 owner interpretation; S0 machine audio is counted silence; machine waveform work stays Phase 7; no waveform or audio-quality claim"); the validation row 124 "resolve before requirement closure" is satisfied by that owner reply. If the owner record or checks do not support that reading, leave Pending and say why. This status does not depend on the new windows.

FND-05, FND-06: leave unchecked and `Pending (gate G5)`. Add one clause saying why: no hosted run exists; the local required lane passing does not substitute for a hosted run; 04-10 Task 1 needs the owner to amend the G5 4-minute hosted lane-step cap (the 98.17s local result is evidence for that conversation, not an amendment) and to grant a separate hosted-run window. Do not edit docs/decisions/G5-hosting.md or .github/workflows/required.yml.

ROADMAP.md Phase 4 section: keep the carry-over note's history but append a dated line that the required-lane qualification passed at 98.17s in loaded mode on 5278d4bd54dc (idle 150s not measured); tick nothing for 04-10 (Task 1 still blocked); update the Plans line/04-10 annotation only to say Task 1 remains blocked on the G5 cap amendment and a separate hosted-run window; update Success Criteria status markers only if the file uses them; leave the Phase 4 progress-table row "In Progress" style as the file already has it (check its wording). Gate lines for G5 stay open.

04-HANDOFF.md: update the PRF-10 row to the status decided above with evidence; update RUN-04 and RUN-05 rows; keep FND-05/FND-06 Pending. Do NOT edit the "Exact native installed artifact" hashes (bound to commit e9b43808..., manifest e576d86c...): nothing in the file or in 04-10-PLAN.md Task 2 requires re-sealing at this point. Add one short follow-up sentence in the status section noting that the 5278d4bd54dc installed package (manifest sha 3573d80f...) is a later candidate whose throughput/lane evidence is in 04-RUNTIME.md, and that the handoff package identity must be re-sealed to the final candidate once the hosted-CI step closes or the candidate otherwise stops moving. Keep the "hardware_accuracy=model-not-qualified ..." keep-list paragraph unchanged.

STATE.md (factual, no new claims): (a) Pending Todos: remove the runtime todo bullet if Task 1 moved it to done, else keep with its disposition; (b) Blockers/Concerns: append one bullet recording the consumed 5278d4bd54dc windows (required lane PASS 42/42 rows and controls, 98.17s loaded, 240s ceiling ok, idle 150s not measured; 3/3 throughput samples pass; both windows consumed, not retried; stale `.runtime-lock` with a Finder `.DS_Store` removed after a refused-before-start command; recommend closing Finder windows), and amend the last 2026-12-01 bullet ("Not qualified: no passing required lane, throughput or hosted run exists") by appending a supersession note rather than deleting it; (c) Current Execution Outcome: rewrite to state Phases 1-3 complete; Phase 4 Plans 01-09 complete; the required lane now has a passing consumed local window and throughput passed; Plan 04-10 Task 2 done, Task 1 blocked; Phase 4 stays open only for hosted CI (G5 amendment of the 4-minute hosted lane-step cap and a separate hosted-run window, both owner decisions, plus a GitHub route with repository creation and full-history push capability as the existing text states) and the final handoff re-seal; profile remains unqualified; milestone incomplete; (d) Next actor / Session Continuity: Project owner: decide the G5 lane-step-cap amendment, supply the GitHub route, and authorize the separate hosted-run window; no local window remains granted or renews; then the handoff re-seal. Add this quick task row (261201-oaa) to Quick Tasks Completed with the commit hash left to be filled after commit (use the short hash once known, amend STATE in the same commit only if the hash is known beforehand; otherwise leave a follow-up commit-free note and write the row with the directory link only after committing, in a second small docs commit).

Finish: run `/bin/bash checks/claim-lint.sh` and `/bin/bash checks/inventory-lint.sh`; both must pass (fix over-claim wording in docs/ if flagged). Confirm `git status --short` lists only files from this plan plus the quick-task PLAN/SUMMARY, and that no file under `.github/` or `docs/decisions/G5-hosting.md` changed. Stage explicit paths only (not `git add -A`; `build/` evidence is ignored and stays uncommitted). Commit with message `docs(quick-261201-oaa): record passing Phase 4 required lane and throughput windows at 5278d4bd54dc` ending with the line `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`.
  </action>
  <verify>
    <automated>/bin/bash checks/claim-lint.sh && /bin/bash checks/inventory-lint.sh && grep -n "FND-05\|FND-06" .planning/REQUIREMENTS.md | grep -c "Pending" && ! git diff HEAD~1 --name-only | grep -E "^\.github/|G5-hosting|required\.yml" && git log -1 --format=%B | grep -q "Co-Authored-By: Claude Sonnet 5.5"</automated>
  </verify>
  <done>REQUIREMENTS, ROADMAP, HANDOFF and STATE agree with each other and with 04-RUNTIME.md: PRF-10, RUN-04 and RUN-05 changed only where evidence covers their text (with cited evidence and bounds), FND-05/FND-06 Pending with the reason; HANDOFF package hashes untouched with a re-seal follow-up noted; STATE names hosted CI (G5 cap amendment, separate hosted window) and the final re-seal as the only open Phase 4 items; both lints pass; one commit exists with the required trailer; no lane/throughput/hosted run was executed.</done>
</task>

</tasks>

<threat_model>
## Trust Boundaries

| Boundary | Description |
|----------|-------------|
| evidence files to docs | numbers and hashes copied by hand from ignored local logs into tracked docs |
| docs to readers/owner | status wording can over-claim qualification |

## STRIDE Threat Register

| Threat ID | Category | Component | Severity | Disposition | Mitigation Plan |
|-----------|----------|-----------|----------|-------------|-----------------|
| T-oaa-01 | Tampering | transcribed figures and hashes | medium | mitigate | Task 1 Step A re-reads each fact from evidence files and uses log order for samples; differences flagged in SUMMARY |
| T-oaa-02 | Repudiation | over-claiming status (idle target, hosted CI, accuracy) | high | mitigate | explicit "idle 150s not measured" and "no hosted/accuracy/browser/release claim" wording; FND-05/06 stay Pending; claim-lint run |
| T-oaa-03 | Elevation of privilege | accidentally consuming a window or editing G5/workflow | high | mitigate | HARD STOPS block lane/throughput/hosted runs and edits to G5-hosting.md and required.yml; final diff check |
| T-oaa-04 | Information disclosure | evidence/secrets committed | low | accept | build/ is git-ignored and only explicit docs paths are staged |
| T-oaa-SC | Tampering | package installs | low | accept | no packages installed by this plan |
</threat_model>

<verification>
- Both lints pass; `git show --stat HEAD` lists only the docs/planning files above.
- Every number in 04-RUNTIME.md and docs/performance.md matches the evidence files.
- STATE.md, ROADMAP.md, REQUIREMENTS.md and 04-HANDOFF.md tell one consistent story.
</verification>

<success_criteria>
The repo records the passing 98.17s loaded required lane and the three throughput samples on 5278d4bd54dc without any over-claim, closes the runtime todo only if its criteria are met, updates only the requirements the evidence covers, leaves FND-05/FND-06 and the HANDOFF package seal honestly open, and no restricted action was taken.
</success_criteria>

<output>
Create `.planning/quick/261201-oaa-record-passing-phase-4-required-lane-and/261201-oaa-SUMMARY.md` when done
</output>
