---
phase: quick-261201-nzm
plan: 01
type: execute
wave: 1
depends_on: []
files_modified:
  - checks/inventory.tsv
  - checks/inventory.ids
  - checks/dag.tsv
  - docs/checks.md
  - scripts/tests/lane-accounting.sh
  - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md
  - .planning/STATE.md
autonomous: true
requirements: [QUICK-261201-nzm]

estimate:
  tokens: 60000
  raw_tokens: 30000
  tasks: 3
  confidence: low

must_haves:
  truths:
    - "scripts/lib/reconcile.awk, run against the real checks/inventory.tsv and the real checks/*.sh list, prints no E_ORPHAN line; ci-workflow.sh, installed-runner.sh and package-manifest.sh are each referenced by a row cmd."
    - "The required lane still has exactly 42 rows, with unchanged ids, cmds, controls and timeouts; the three new rows are lane scheduled."
    - "checks/inventory-lint.sh passes (including dag-* tokens) and its --control still exits 1 with its own token."
    - "scripts/tests/lane-accounting.sh passes a synthetic all-PASS required results file with zero reconcile lines, and its negative controls report E_ORPHAN (fake script and a stripped reference) and E_MISSING; it executes no inventory row."
    - "04-RUNTIME.md and STATE.md record the consumed c7e1097b78e0 window honestly (83.19s loaded, 42/42 rows and controls PASS, identity ok, final FAIL from latent E_ORPHAN, consumed, no retry, no qualification claim)."
  artifacts:
    - path: checks/inventory.tsv
      provides: "three scheduled rows: package-manifest, installed-runner, ci-workflow"
    - path: scripts/tests/lane-accounting.sh
      provides: "cheap reconcile preflight over the real inventory with synthetic results, plus --control"
  key_links:
    - from: scripts/tests/lane-accounting.sh
      to: scripts/lib/reconcile.awk
      via: "awk -v lane=required -v run_id -v inv=checks/inventory.tsv -v res=SYNTHETIC -v chk=LIST -f"
    - from: checks/inventory.tsv
      to: checks/dag.tsv
      via: "one dag row per runnable-lane inventory row (inventory-lint dag-missing)"
---

<objective>
Fix the latent `RECONCILE E_ORPHAN` defect that made the consumed required-lane window (commit c7e1097b78e0) end FAIL/exit 3 although 42/42 rows and 42/42 controls passed. Three scripts in checks/ (ci-workflow.sh, installed-runner.sh, package-manifest.sh) are referenced by no inventory row cmd or control_cmd.

Purpose: a passing required lane must be reachable. The fix must not change the required lane (42 rows, same time/identity set), so the rows go in the `scheduled` lane. The proof must not spend a lane window.
Output: 3 scheduled inventory rows (+ ids, dag, docs), a no-execution reconcile preflight with negative controls, and honest recording of the consumed window.

HARD STOPS (executor must obey all): never run `scripts/check.sh --lane required` (or any lane) on the real inventory; never run `scripts/phase4-runtime.sh` run modes (`--run-required`, `--run-throughput`) or `--approval-check`; no throughput or hosted run; no GitHub write; do not edit `.github/workflows/required.yml` or `docs/decisions/G5-hosting.md`; do not change the 150/240 targets or any existing timeout. Use `/bin/bash` explicitly (never bare `bash`). Do not claim runtime qualification anywhere.
Tracer-first: not applicable (single-path inventory defect fix); Task 2 is the end-to-end proof of the accounting path.
</objective>

<execution_context>
@~/.claude/gsd-core/workflows/execute-plan.md
@~/.claude/gsd-core/templates/summary.md
</execution_context>

<context>
@.planning/STATE.md
@AGENTS.md
@checks/inventory.tsv
@checks/dag.tsv
@checks/inventory-lint.sh
@scripts/lib/reconcile.awk
@docs/checks.md

Verified facts the tasks rely on (do not re-derive):
- reconcile.awk marks a checks/*.sh as referenced when a whitespace-split token of a row's `cmd` (col 4) or `control_cmd` (col 6) matches `(^|/)checks/NAME.sh$`. The orphan check is lane-independent, so a `scheduled` row clears it. Its record format is 8 TAB fields: `RUN_ID id outcome exit reason start dur control` (scripts/check.sh `record()`); the sentinel line is `RUN-COMPLETE required=N passed=N`, which reconcile skips. check.sh builds the checks list as the basenames of `checks/*.sh`.
- Rows run as `/bin/bash -c "$cmd"` from repo root. The runner exports `CHECK_OUT=$OUT/work` to every row, so there is NO per-row env convention in the inventory (grep of inventory.tsv for `CHECK_OUT=` is empty). The new cmds therefore follow the plain convention `/bin/bash checks/ID.sh --selftest` and inherit the runner's CHECK_OUT (package-manifest.sh and installed-runner.sh only default to build/check/phase04-* when it is unset).
- None of the three scripts has a failing control mode: each accepts only `--selftest` (ci-workflow.sh also takes --authority-check etc., none a control). So each new row uses the documented `no-control: REASON` form, valid only for scheduled/measured/owner-local/planned/retired lanes; control_reason is `-`.
- Existing scheduled rows (gitleaks-advisory, wasm-digest, ...) use dag weight 4, depends `-`, evidence `lane not audited for parallel use; exclusive`. Required lane = 42 rows at HEAD.
- The lint's `ids-unlisted` check requires each new id appended to checks/inventory.ids; `dag-missing` requires a dag row per runnable row. build-relocate and runner-output (required, rung L0, timeout 180) are the rung analogues; use rung L1 for the two package/installed rows only if the existing wasm-digest L1 rationale fits, else L0 - pick one and keep it consistent with docs.
</context>

<tasks>

<task type="auto">
  <name>Task 1: Add the three scheduled inventory rows with ids, dag rows and docs, lint clean</name>
  <files>checks/inventory.tsv, checks/inventory.ids, checks/dag.tsv, docs/checks.md</files>
  <precondition>HEAD is c7e1097 or a descendant with a clean tracked tree; `awk -F'\t' '!/^#/ && $2=="required"' checks/inventory.tsv | wc -l` prints 42.</precondition>
  <action>
Per the task statement (this is the whole fix for the E_ORPHAN defect):

1. checks/inventory.tsv: append three TAB-separated 8-column rows after the final `wasm-digest` row, lane `scheduled`, exact column order id, lane, rung, cmd, timeout_s, control_cmd, control_reason, why:
   - `package-manifest`: cmd `/bin/bash checks/package-manifest.sh --selftest`; timeout 300 (it runs about 14s standalone; confirm by timing it once, see verify, and keep a generous multiple because it bootstraps runner-output --happy-path); control_cmd `no-control: selftest bootstraps the real runner output and validates the package manifest; the script has no failing control mode`; control_reason `-`; why: an installed package manifest or run-evidence identity binding drifts or stops being validated.
   - `installed-runner`: cmd `/bin/bash checks/installed-runner.sh --selftest`; this row builds sanitized binaries and a moved-prefix consumer. Time it once standalone (verify step) with a scratch CHECK_OUT and set timeout_s to at least 4x the measured wall time, never less than 600; if you elect not to run it, use 900 and say "unmeasured" in docs. control_cmd `no-control: ...` (same style; note the script internally runs build-relocate --control for its wrong-prefix proof); why: the moved sanitized runner and the independent installed consumer diverge on the same original S0 recording.
   - `ci-workflow`: cmd `/bin/bash checks/ci-workflow.sh --selftest`; timeout 120 (cheap static policy check; confirm by timing); control_cmd `no-control: ...` (the script has no control mode; its selftest already feeds synthetic missing/duplicate/reordered/skipped/cancelled evidence cases); why: the hosted required-path workflow policy, pins or retained-evidence validation drifts. State in why that its report is local configuration evidence, not hosted evidence.
   Do not put the literal word for any removed construct or any TAB inside a field; keep why to one sentence. Do NOT edit, reorder or retime any existing row. Do not add a `CHECK_OUT=` prefix: the runner already exports CHECK_OUT per row and no other row sets it (decision: plain convention; the scripts honor the inherited value).
2. checks/inventory.ids: append the three ids, one per line, at the end (append only).
3. checks/dag.tsv: append three rows in inventory order after `wasm-digest`: weight 4, depends_on `-`, evidence `lane not audited for parallel use; exclusive` (the file header states non-required lanes are weight 4 and unaudited). Read the header comment once to confirm and do not change it.
4. docs/checks.md: add a section `## Phase 4 scheduled rows` after the Phase 2 scheduled rows table (before "Configuration and precondition variables" is acceptable, or at the end of the Phase 2 rows area) with a table in the file's existing column form (id, lane, rung, timeout_s, control token, what it catches) for the three rows, control token column `none (no-control)`, plus 3-4 sentences: they are scheduled-lane only (run by `scripts/check.sh --lane scheduled`, never by the required lane, so the required lane stays 42 rows), they exist because reconcile reports E_ORPHAN for any checks/*.sh no row references (the consumed c7e1097b78e0 window ended FAIL for exactly this reason), and measured standalone times (or "unmeasured" for any row not timed). Also add one sentence to the existing E_ORPHAN reason-code row/prose if there is a natural place that says every checks/*.sh needs a referencing row in ANY lane. Do not edit the DAG/build-cap prose or any target.
5. Keep the required lane untouched: no change to any line whose second column is `required`.
  </action>
  <verify>
    <automated>/bin/bash checks/inventory-lint.sh && { /bin/bash checks/inventory-lint.sh --control; test $? -eq 1; } && test "$(awk -F'\t' '!/^#/ && $2=="required"' checks/inventory.tsv | wc -l | tr -d ' ')" = 42 && git diff -U0 checks/inventory.tsv | grep -E '^[-+][^-+]' | awk -F'\t' '$2 != "scheduled" || NF != 8 { bad=1 } END { exit bad }' && /bin/bash -c 'CHECK_OUT=build/check/nzm-scratch-pm /bin/bash checks/package-manifest.sh --selftest && CHECK_OUT=build/check/nzm-scratch-ci /bin/bash checks/ci-workflow.sh --selftest'</automated>
  </verify>
  <done>
- inventory-lint exits 0 (prints `inventory-lint: checks/inventory.tsv ok`, no dag-* or ids-unlisted reports); `--control` exits 1 (never 0 or 2) with its own report.
- The git diff of inventory.tsv adds exactly 3 lines, all 8-column `scheduled` rows; required row count is still 42; no existing line changed.
- package-manifest and ci-workflow selftests pass standalone with a scratch CHECK_OUT under build/check and their measured seconds are recorded in the docs section; the installed-runner time is recorded (measured with a scratch CHECK_OUT, or marked unmeasured with timeout 900).
- No lane was run; scratch directories under build/check are untracked/ignored.
  </done>
</task>

<task type="auto" tdd="true">
  <name>Task 2: Add scripts/tests/lane-accounting.sh, a no-execution reconcile preflight with negative controls</name>
  <files>scripts/tests/lane-accounting.sh, docs/checks.md</files>
  <behavior>
    - Positive: reconcile.awk over real checks/inventory.tsv + real checks/*.sh basenames + a synthetic results file (one PASS record per `required` row in inventory order, run_id matching, plus `RUN-COMPLETE required=N passed=N`) prints zero lines.
    - Negative A: appending a fake basename (for example `zz-lane-accounting-fake.sh`) to the checks list prints exactly `RECONCILE E_ORPHAN zz-lane-accounting-fake.sh`.
    - Negative B: a copy of the inventory with every `checks/package-manifest.sh` token neutralized (renamed to `checks/package-manifest.gone`) while the real list still has package-manifest.sh prints `RECONCILE E_ORPHAN package-manifest.sh`.
    - Negative C: dropping one PASS record from the synthetic results prints `RECONCILE E_MISSING <that id>` (proves the harness is not vacuous).
    - `--control`: runs the positive case against a checks list that includes the fake orphan and therefore expects zero lines; the script must detect the non-zero output and exit 1 with `FAIL-REASON: lane-accounting.orphan`.
  </behavior>
  <action>
Create scripts/tests/lane-accounting.sh in the style of scripts/tests/dag-scheduler.sh (`#!/bin/bash`, `set -u`, `LC_ALL=C`, ROOT from `$(dirname "$0")/../..`, `cd "$ROOT"`, a `mktemp -d "${TMPDIR:-/tmp}/sf-laneacct.XXXXXX"` scratch with a cleanup trap, `CASE NAME ok` / `CASE NAME FAIL ...` lines, exit 0 only when every selected case passes). Header comment: NOT an inventory row; a cheap preflight to run before spending any required-lane window; it executes no inventory row and never calls scripts/check.sh; scratch only.

Implementation notes (prose; write the code yourself):
- Build the real checks list exactly as scripts/check.sh does: basenames of `checks/*.sh`, one per line (empty-glob safe).
- Derive the required-lane ids with awk from checks/inventory.tsv (skip `#` comments, blank lines and the header; second column equals `required`), in inventory order. Fail with exit 2 and `ENV:` if that list is empty.
- Synthetic results: for each id print one 8-field TAB line `RUN_ID<TAB>id<TAB>PASS<TAB>0<TAB>-<TAB>0<TAB>1<TAB>pass` (use the same field order as check.sh `record()`; the control/outcome words only need to satisfy reconcile, which reads fields 1 and 2), then `RUN-COMPLETE required=N passed=N`. Use a fixed fake run id such as `lane-accounting-run`.
- Invoke exactly: awk -v lane=required -v run_id=RUN_ID -v inv=checks/inventory.tsv (or the scratch copy) -v res=SYNTH -v chk=LIST -f scripts/lib/reconcile.awk, piped through `sort -u` as check.sh does, and compare the output text, not just the exit status.
- Positive case also prints the required-row count so the transcript shows it (do not hardcode 42 in the script).
- `--control` as in behavior; any unknown argument exits 2 with a usage line. Named case arguments optional (no argument runs all).
- It must not read or write build/, must not run any inventory cmd or control_cmd, and must not call git.

Then add a short paragraph to docs/checks.md under the existing scheduler-controls prose (the "scripts that are deliberately NOT inventory rows" paragraph is the natural neighbour) naming `scripts/tests/lane-accounting.sh`: run it before requesting any required-lane window; it only proves inventory/checks-list accounting against synthetic PASS records and says nothing about row behavior, timing or qualification.
  </action>
  <verify>
    <automated>/bin/bash scripts/tests/lane-accounting.sh && { /bin/bash scripts/tests/lane-accounting.sh --control; test $? -eq 1; } && /bin/bash -n scripts/tests/lane-accounting.sh</automated>
  </verify>
  <done>
- The script prints `CASE ... ok` for positive, negative-orphan-fake, negative-orphan-stripped-ref and negative-missing and exits 0; `--control` exits 1 with `FAIL-REASON: lane-accounting.orphan`.
- To prove the positive case is meaningful, re-run Negative B logic against git stash-free evidence: `git show HEAD:checks/inventory.tsv` fed to the positive case in a scratch run (not by editing the repo) reports exactly the three E_ORPHAN lines for ci-workflow.sh, installed-runner.sh, package-manifest.sh (record this once in the task summary; HEAD baseline = 3 orphans, post-fix = 0).
- Nothing under build/ was executed or changed by this script; no inventory row ran.
  </done>
</task>

<task type="auto">
  <name>Task 3: Record the consumed window honestly in 04-RUNTIME.md and STATE.md, commit</name>
  <files>.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md, .planning/STATE.md</files>
  <action>
Use `Edit` (scoped), never whole-file Write. Source facts only from build/evidence/phase4-runtime-c7e1097b78e0/{required.log,consumption.tsv,run-required.out,uptime.before} and the task statement; read those once and quote exact values (run id `20261201T221355Z-22343`, tree id `8ff458d74b6b6c0e`, approval_sha256 `392f4b2c9d682ad816fe4c216e83147f110b736fe7efc12c814320ac3d87727f`, consumption row `required 1/1 exit=3,budget_exit=1,identity_exit=0`; confirm the load figure 42.85 and budget verdict from run-required.out rather than trusting memory, and correct this text if the file says otherwise).

1. 04-RUNTIME.md: append a section `## Consumed required-lane window at c7e1097b78e0 (2026-12-01)` after the last section stating, in plain factual bullets: the one owner-approved window ("yes i approve", 2026-12-01) ran; wall 83.19s at load average 42.85 (loaded mode, ceiling 240, budget verdict ok); 42/42 required rows PASS and 42/42 controls PASS; identity_exit=0; final verdict FAIL, exit 3, solely from `RECONCILE E_ORPHAN` for ci-workflow.sh, installed-runner.sh and package-manifest.sh (scripts no inventory row referenced); the same three orphans were already present in the earlier 9038d34 lane log, so this was a latent inventory defect, not a row or scheduler fault, and the required lane could never have ended PASS before this fix; the window is consumed (consumption.tsv) and must not be retried or reused; the post-run cleanup printed two harmless `rm: Directory not empty` warnings for the snapshot under `.runtime-lock`. Then a "Fix" bullet: three scheduled rows added (required lane still exactly 42 rows, no timeout or target changed), `scripts/tests/lane-accounting.sh` added as a no-execution preflight, and the tracked change moves the candidate so a new candidate must be frozen. Close with an explicit "Not a qualification" sentence: a passing required lane is still required; the 150/240-second targets and all timeouts are unchanged; the 83.19s figure is a measurement of one failed-verdict run under load, not qualification; no throughput or hosted run occurred and any new window needs its own one-line yes on the re-frozen candidate.
2. STATE.md: (a) update `last_activity_desc` and the `Last activity:` line to name quick task 261201-nzm (E_ORPHAN fix; no lane run); (b) append one bullet to the decisions/context list near the other 2026-12-01 bullets with the same facts compressed to 3-4 sentences, including the consumed-window and no-retry statement and "not qualified"; (c) amend the `Next actor:` paragraph minimally: the owner decides whether to authorize a fresh exact required-lane window on the newly frozen candidate after this fix; do not delete the existing hosted/G5 content. Do not touch `state_head`, progress counters or any target text.
3. Run the full check list in verify, then commit all changed tracked files from all three tasks (one commit per task is also fine if Tasks 1-2 were not yet committed): `git add` the explicit file list from files_modified, message `fix(quick-261201-nzm): reference ci-workflow, installed-runner and package-manifest from scheduled inventory rows; record consumed window` ending with the trailer `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Do not push.
  </action>
  <verify>
    <automated>/bin/bash scripts/tests/lane-accounting.sh && /bin/bash checks/inventory-lint.sh && /bin/bash scripts/tests/dag-scheduler.sh && grep -c 'Consumed required-lane window at c7e1097b78e0' .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md && git status --porcelain | grep -v '^??' | wc -l</automated>
  </verify>
  <done>
- 04-RUNTIME.md has the new section with all stated facts and the not-a-qualification sentence; STATE.md updated as specified; neither claims runtime qualification and neither changes 150/240 or any timeout.
- lane-accounting, inventory-lint and the dag-scheduler fast cases pass; no `scripts/check.sh --lane required`, phase4-runtime run mode, throughput, hosted or GitHub action was executed.
- Changes are committed locally with the required Co-Authored-By trailer; `.github/workflows/required.yml` and `docs/decisions/G5-hosting.md` are untouched (`git diff --stat HEAD~1 -- .github docs/decisions/G5-hosting.md` is empty for a single-commit run, or equivalent per commit).
  </done>
</task>

</tasks>

<threat_model>
## Trust Boundaries

| Boundary | Description |
|----------|-------------|
| local repo to evidence | Recorded window facts must match build/evidence files; mis-recording would overstate runtime status |
| inventory to lane accounting | Rows decide what the required lane runs and reconciles |

## STRIDE Threat Register

| Threat ID | Category | Component | Severity | Disposition | Mitigation Plan |
|-----------|----------|-----------|----------|-------------|-----------------|
| T-nzm-01 | Repudiation | 04-RUNTIME.md / STATE.md | medium | mitigate | Quote values from consumption.tsv/required.log/run-required.out; explicit "not a qualification" and "no retry" statements |
| T-nzm-02 | Tampering | required lane membership | high | mitigate | New rows only in `scheduled`; verify gate asserts required count 42 and the diff adds only scheduled lines |
| T-nzm-03 | Elevation | accidental lane/window consumption | high | mitigate | Hard stops stated; preflight and verifies never call check.sh or phase4-runtime.sh; synthetic results only |
| T-nzm-04 | Tampering | a no-control row masking a defect | low | accept | Rows are scheduled-only, `no-control:` is lint-valid there, and the scripts have no failing control mode; documented in why/docs |
| T-nzm-SC | Tampering | npm/pip/cargo installs | high | accept | No package installs in this plan |
</threat_model>

<verification>
- `/bin/bash checks/inventory-lint.sh` exits 0; `--control` exits 1.
- `/bin/bash scripts/tests/lane-accounting.sh` all cases ok; `--control` exits 1.
- Required row count 42; git diff of inventory.tsv adds only 3 scheduled lines.
- Source audit: GOAL (fix E_ORPHAN, accounting honest) -> Tasks 1-3; CONTEXT task items (1) rows/ids/dag/docs -> Task 1, (2) preflight + control -> Task 2, (3) honest recording -> Task 3, (4) tree valid for re-freeze -> Task 3 note; no deferred items included.
</verification>

<success_criteria>
The three orphan scripts are referenced by scheduled inventory rows; reconcile over the real inventory with synthetic all-PASS required results is clean and its controls fire; the consumed window is recorded without a qualification claim; nothing was run that spends a window.
</success_criteria>

<output>
Create `.planning/quick/261201-nzm-fix-e-orphan-reconcile-failure-inventory/261201-nzm-SUMMARY.md` when done
</output>
