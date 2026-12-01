---
phase: quick-261201-oqv
plan: 01
type: execute
wave: 1
depends_on: []
files_modified:
  - .github/workflows/required.yml
  - checks/ci-workflow.sh
  - docs/decisions/G5-hosting.md
  - docs/decisions/phase4-runtime-windows.md
  - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md
autonomous: false
requirements: [FND-05, FND-06]

estimate:
  tokens: 80000
  raw_tokens: 80000
  tasks: 3
  confidence: low

must_haves:
  truths:
    - "Nothing in this plan starts until the executor prompt carries the owner's verbatim approval of the replacement hosted candidate H2 (the runner-context workflow fix plus the single hosted run now to be executed on H2); the exact words are recorded in G5-hosting.md and the runtime-window record."
    - "The workflow no longer uses any runner context at job level: WASMTIME, CI_EVIDENCE_DIR and CI_ENV_REPORT reach every later step, including both `if: always()` steps, with identical names and values, through a first step that appends them to GITHUB_ENV from the shell RUNNER_TEMP."
    - "actionlint 1.7.12 exits 0 on the workflow file at H2, and a local policy gate (selftest) runs it when installed, refuses when it fails, reports explicitly when it is missing, and hard-fails when XKQ_REQUIRE_ACTIONLINT=1."
    - "A control refuses any `${{ runner.` expression in the workflow or job header region (before `steps:`), and negative controls prove the gate fails on the original defect."
    - "Permissions, triggers, runner, pinned action SHAs, install steps, evidence steps, the 150/240 targets, the 42 required rows, row timeouts, every existing control and the three already-amended caps (job 25, lane step 10, LLVM 10, Wasmtime 2) are unchanged."
    - "The replacement candidate H2 is the commit containing the fix; G5 source_commit/source_tree_sha256 name its PARENT P2; H2 is never named in a tracked file; ignored build/evidence/phase4-hosted-<H2 12>/approval.tsv binds H2. The earlier H (33df4c665f92) was pushed but never executed: GitHub rejected the dispatch with HTTP 422 before any run existed, spending no compute; this is recorded as history."
    - "The window record keeps hosted_runs=1 and hosted_consumed=no for H2; nothing is pushed, enabled, dispatched or run on GitHub by this plan."
  artifacts:
    - path: ".github/workflows/required.yml"
      provides: "job env without runner context; first step exporting the three variables via GITHUB_ENV"
    - path: "checks/ci-workflow.sh"
      provides: "job-level runner-context control, export-step pins and behavioural equivalence check, actionlint policy gate with negative controls, correction-record authority pins"
    - path: "docs/decisions/G5-hosting.md"
      provides: "correction section quoting owner approval, new workflow_sha256, P2-bound source fields"
    - path: "docs/decisions/phase4-runtime-windows.md"
      provides: "hosted window record (hosted_runs=1, hosted_consumed=no) with correction fields"
    - path: ".planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md"
      provides: "runbook with new R0 actionlint step and 422 note"
  key_links:
    - from: "checks/ci-workflow.sh"
      to: ".github/workflows/required.yml"
      via: "workflow_check pins, awk job-header scan, run-body execution of the export step, actionlint_check"
    - from: "checks/ci-workflow.sh"
      to: "docs/decisions/G5-hosting.md"
      via: "authority_check record_field pins and delta_check"
---

<objective>
Fix the hosted-workflow parse error (job-level `${{ runner.temp }}`, rejected by GitHub with HTTP 422 at dispatch, no run created, no compute spent) and prepare a replacement hosted candidate H2 as one local commit with a runbook. PLANNING-ONLY until the owner approves.

HARD GATE (read first): the executor MUST NOT start Task 1 until its prompt states that the owner approved the replacement candidate (the workflow fix and the single hosted run on H2) AND quotes the owner's exact words. If the quote is absent or covers only part, return `## CHECKPOINT REACHED` and change nothing. Never paraphrase or invent the words; record them verbatim (G5 `correction_owner_reply`, window record `correction_owner_reply`).

HARD STOPS: no GitHub write, no `git push`, no Actions enable/disable, no workflow dispatch, no `scripts/check.sh --lane required`, no `scripts/phase4-runtime.sh` run mode, no lane or throughput run, no network access by any command here. No change to the 150/240 targets, the 42 required rows, any row timeout, any existing control, or the caps job 25 / lane step 10 / LLVM 10 / Wasmtime 2. All shell via `/bin/bash`. Run bounded local checks in the background when they exceed about a minute (AGENTS.md).

Purpose: the workflow passed every local static check yet GitHub rejected it. actionlint 1.7.12 (installed at /opt/homebrew/bin/actionlint) reports exactly three errors at required.yml lines 20-22 (`runner` context not allowed in job-level env) and nothing else, with shellcheck 0.11.0 on PATH. The local checker never parsed the file the way GitHub does; this plan fixes the defect and closes that gap with a policy gate.

Output: one commit H2 (fixed workflow, checker, G5 record, window record, runbook), an ignored candidate approval record, and a hand-back naming H2, its parent P2, the delta, and actionlint/shellcheck findings.

Candidate structure (same as the previous plan): commit this plan as P2 first; G5 `source_commit`/`source_tree_sha256` name P2 (clean tree hash computed before any edit). H2 is the child commit; `evidence_check` binds the hosted artifact to H2 by `git rev-parse HEAD` and tree hash at evidence time; ignored `build/evidence/phase4-hosted-<12-char H2>/approval.tsv` records H2. The existing ignored `build/evidence/phase4-hosted-33df4c665f92/` directory belongs to the superseded attempt and is left untouched.
</objective>

<execution_context>
@~/.claude/gsd-core/workflows/execute-plan.md
@~/.claude/gsd-core/templates/summary.md
</execution_context>

<context>
@.planning/STATE.md
@AGENTS.md
@.github/workflows/required.yml
@checks/ci-workflow.sh
@docs/decisions/G5-hosting.md
@docs/decisions/phase4-runtime-windows.md
@.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md
@.planning/quick/261201-oek-g5-hosted-ci-amendment-raise-lane-step-c/261201-oek-PLAN.md
</context>

<tasks>

<task type="auto" tdd="true">
  <name>Task 1: Fix the workflow, add checker pins/controls and the actionlint policy gate</name>
  <files>.github/workflows/required.yml, checks/ci-workflow.sh</files>
  <precondition>The executor prompt quotes the owner's verbatim approval of the replacement candidate H2 (workflow fix plus the single hosted run on H2). `git status --porcelain` shows nothing except untracked files under `.planning/quick/261201-oqv-fix-hosted-workflow-runner-context-parse/` (this plan). `command -v actionlint` resolves.</precondition>
  <reversibility rating="reversible">Local text edits only; nothing external happens.</reversibility>
  <read_first>
.github/workflows/required.yml; checks/ci-workflow.sh (workflow_check, step_timeout helpers, authority_check, selftest); scripts/ci-environment.sh lines near 134 (CI_ENV_REPORT consumer); checks/wasm-replay.sh (WASMTIME consumer); checks/bash32-compat.sh
  </read_first>
  <behavior>
    - actionlint on the fixed workflow exits 0; on a scratch copy with `WASMTIME: ${{ runner.temp }}/wasmtime/wasmtime` re-added under job env it exits non-zero and actionlint_check refuses with reason `workflow.actionlint-failed`.
    - workflow_check refuses that scratch copy with reason beginning `workflow.job-level-runner-context:` even when actionlint is absent.
    - Executing the export step's run body with RUNNER_TEMP=/scratch and a scratch GITHUB_ENV file yields exactly three lines WASMTIME=/scratch/wasmtime/wasmtime, CI_EVIDENCE_DIR=/scratch/ci-required-evidence, CI_ENV_REPORT=/scratch/ci-required-evidence/environment.tsv in that order; a mutated value is refused with reason beginning `workflow.export-step:`.
    - Moving the export step after the Wasmtime install step is refused with reason beginning `workflow.step-order:`.
    - actionlint_check with a missing binary returns success with an explicit NOTICE by default and returns failure with reason `workflow.actionlint-missing` when XKQ_REQUIRE_ACTIONLINT=1.
  </behavior>
  <action>
Step 0, bind the parent (before editing anything). Commit exactly this plan directory as `docs(quick-261201-oqv): add runner-context fix plan`, message ending with the line `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Then P2 = `git rev-parse HEAD` (40 hex). Require `git status --porcelain` empty and `/bin/bash scripts/tree-hash.sh` ending in `worktree=clean`; TREE_P2 = its 64-hex. Resolve LQ = `git rev-parse 5278d4b` (expect `5278d4bd54dc6c2a3c55052152196b1a9ba59c5a`). Record `actionlint -no-color .github/workflows/required.yml` output and exit status at P2 (expect exactly the three runner-context errors, exit 1) as the baseline.

Workflow fix (.github/workflows/required.yml), smallest change that keeps every consumer reading the same names and values:
1. Delete only the three job-level env lines `WASMTIME`, `CI_EVIDENCE_DIR`, `CI_ENV_REPORT` (currently lines 20-22). `PURITY_LLVM` stays as the sole job-level env entry.
2. Insert a new FIRST step, before the checkout step, named exactly `Export runner temp paths for later steps`, with no `if`, no timeout, no env and a `run: |` block that begins with `set -eu` then appends exactly three lines to `"$GITHUB_ENV"`, each its own `printf '%s\n'`-style line in this order and with these values built from the shell `$RUNNER_TEMP` (never a `${{ }}` expression): `WASMTIME=$RUNNER_TEMP/wasmtime/wasmtime`, `CI_EVIDENCE_DIR=$RUNNER_TEMP/ci-required-evidence`, `CI_ENV_REPORT=$RUNNER_TEMP/ci-required-evidence/environment.tsv`. Use one `printf '%s\n' ... >> "$GITHUB_ENV"` per variable (form `printf 'NAME=%s\n' "$RUNNER_TEMP/..." >> "$GITHUB_ENV"`), so the string `ci-required-evidence` still appears on exactly four lines in the file (two in this step, the artifact `name:` and `path:` lines) and the existing count-4 pin stays valid and unweakened.
3. Why first: GITHUB_ENV writes are visible to every later step, including the `if: always()` collect and upload steps that run after a failure (a failed earlier step does not discard them). Putting the export before checkout keeps CI_EVIDENCE_DIR set even if checkout fails, exactly as the old job-level env guaranteed. Consumers confirmed: the Wasmtime install step reads `$WASMTIME` and so must come after the export; `checks/wasm-replay.sh` reads `WASMTIME`; `scripts/ci-environment.sh` reads `CI_ENV_REPORT`; `collect_evidence` reads `CI_EVIDENCE_DIR` and `CI_ENV_REPORT`.
4. Do not touch permissions, triggers, runner, pinned action SHAs, the LLVM and Wasmtime install steps, the lane step, the collect step, the upload step (its step-level `path: ${{ runner.temp }}/ci-required-evidence` is legal where the `runner` context is available and stays), or any timeout value. The new step avoids the forbidden fragments the checker already refuses (`if:`, `cache:`, `release:`, `secrets.`, `|| true`) and the `if: always()` count stays 2.
Run `actionlint -no-color .github/workflows/required.yml` and require exit 0 with empty output. Then run actionlint with `-verbose` to confirm shellcheck integration was active, and run it once with the pyflakes and shellcheck integrations as installed; report every finding (expected none) in the hand-back without changing anything not required. Also list residual GitHub-side-only failure classes no local tool can see (action SHA resolvability, runner label availability, remote formula/bottle/Wasmtime URLs) as a note for the owner; do not attempt network checks.

Checker (checks/ci-workflow.sh), bash 3.2 only (no mapfile, no `${v,,}`, no associative arrays, no `|&`), reason variable `reason`, no subshell loop that loses `reason`, every control stays able to fail:
1. Helpers placed beside `step_timeout`: `first_step_name FILE` (awk: print the text after `      - name: ` on the first such line); `job_header_runner_expression FILE` (awk over every line before the first `^    steps:$` line; print the line number of the first line matching `\$\{\{[^}]*runner[.[]`, covering both `${{ runner.temp }}` and `${{runner.temp}}`); `export_step_body FILE` (awk: lines of the `run: |` block of the step named `Export runner temp paths for later steps`, ending at the next `      - name:`, with the ten-space indent removed); `export_step_check FILE` (create a scratch dir with `mktemp -d`, run the extracted body with `env -i PATH=/usr/bin:/bin RUNNER_TEMP=<scratch>/rt GITHUB_ENV=<scratch>/genv /bin/bash -c`, then require the captured `GITHUB_ENV` file to equal exactly the three expected lines; always remove the scratch dir; refuse with reason `workflow.export-step:<short detail>`).
2. In `workflow_check`, add after the existing `step_timeout_pin` lines and before the other pins: refuse with `workflow.job-level-runner-context:<line>` when `job_header_runner_expression` prints anything; require `first_step_name` equals `Export runner temp paths for later steps` with reason `workflow.step-order:<observed>`; require the export step to precede `Install the pinned Wasmtime release` (compare their line numbers) with the same reason prefix; `expect_contains '>> "$GITHUB_ENV"' "$file" 3`; run `export_step_check`. Keep every existing pin.
3. New `actionlint_check FILE [BIN]` (BIN defaults to `actionlint`; the second argument exists so a control can point at a missing binary without PATH tricks): if `command -v "$BIN"` fails, then with `XKQ_REQUIRE_ACTIONLINT=1` set `reason=workflow.actionlint-missing` and return 1, otherwise print to stderr `ci-workflow: NOTICE actionlint not installed; GitHub-side workflow parse check SKIPPED (set XKQ_REQUIRE_ACTIONLINT=1 to make this a hard failure)` and return 0 (the skip is a deliberate, visible default for contributors without the tool; the hosted-window preflight sets the flag). Otherwise run `"$BIN" -no-color "$FILE"` capturing stdout and stderr; non-zero status sets `reason=workflow.actionlint-failed`, prints the captured output to stderr and returns 1. Never pipe actionlint into another command in a way that hides its status.
4. In `selftest`, right after the first `workflow_check "$WORKFLOW"` call, call `actionlint_check "$WORKFLOW"` and refuse with its reason on failure. Add controls (scratch copies under the selftest temp dir via awk/sed, never the real file): (a) insert `      WASMTIME: ${{ runner.temp }}/wasmtime/wasmtime` after the `PURITY_LLVM` line, and a second copy with the no-space form `${{runner.temp}}`: `workflow_check` refuses each with reason beginning `workflow.job-level-runner-context:`; (b) the (a) copy passed to `actionlint_check` is refused with `workflow.actionlint-failed` when actionlint is installed (when it is not installed print the NOTICE and skip only this control, but still run (a), (c) and (d)); (c) a copy with the export step moved after the Wasmtime step is refused with `workflow.step-order:`-prefixed reason, and a copy with the export step deleted is refused (reason `workflow.step-order:` or `workflow.export-step:`); (d) a copy where the exported `WASMTIME` value is altered (for example `wasmtime/wasmtime` to `wasmtime/other`) is refused with `workflow.export-step:`-prefixed reason; (e) `actionlint_check "$WORKFLOW" /nonexistent/actionlint` returns 0 with the NOTICE by default and returns 1 with reason `workflow.actionlint-missing` under `XKQ_REQUIRE_ACTIONLINT=1` (set the variable only for that single call, not for the rest of the selftest); (f) the real step-level `path: ${{ runner.temp }}/...` in the unmodified workflow must NOT trip the job-header scan (covered by the positive `workflow_check` on the real file).
5. Keep the actionlint call inside `--selftest` (a scheduled inventory row with a 120-second timeout; actionlint runs well under a second), so no inventory row, required count, DAG or delta-allowlist entry changes. Do not add a new script.

Record pins for the correction (also in checks/ci-workflow.sh): in `authority_check`, add after the existing amendment greps: `grep` checks with their own reasons that `correction_owner_reply=` is non-empty (`authority.correction-reply-missing`), `correction_owner_reply_attribution=owner` (`authority.correction-attribution-missing`), `correction_date=` is a date (`authority.correction-date-missing`), plus `record_field` pin `prior_candidate_result=dispatch-rejected-http-422-no-run-no-compute` in the existing pinned list, and in the window-record checks that `correction_owner_reply=` is non-empty (`authority.runtime-window-correction-missing`). Update the synthetic selftest fixtures (g5.tsv and windows.tsv) with the new fields and add controls: a g5 fixture lacking `correction_owner_reply` is refused with `authority.correction-reply-missing`; one with a different `prior_candidate_result` is refused with `authority.g5-scope-mismatch`; a window fixture lacking `correction_owner_reply` is refused with `authority.runtime-window-correction-missing`. Keep the existing `delta_check`/allowlist exactly as is (checks/ci-workflow.sh is already allowed).

Using test-first order inside this task: add the new controls and pins first and run `/bin/bash checks/ci-workflow.sh --selftest` to see them fail against the unfixed workflow (red), then apply the workflow fix (green).
  </action>
  <verify>
    <automated>actionlint -no-color .github/workflows/required.yml && XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest && test "$(grep -n 'runner\.temp' .github/workflows/required.yml | wc -l | tr -d ' ')" = 1 && test "$(grep -n '>> "\$GITHUB_ENV"' .github/workflows/required.yml | wc -l | tr -d ' ')" = 3  # [HEAD=4 EXPECT=1: only the step-level artifact path keeps runner.temp] [HEAD=0 EXPECT=3 for GITHUB_ENV appends] [actionlint HEAD exit=1 EXPECT=0]</automated>
  </verify>
  <done>actionlint exits 0 on the workflow; `--selftest` passes with all old controls plus the new job-level, step-order, export-equivalence, actionlint-failed, actionlint-missing and correction-record controls; the workflow diff is limited to deleting three env lines and adding the first step; no other tracked file changed besides the P2 plan commit.</done>
</task>

<task type="auto">
  <name>Task 2: Re-bind G5 and window records, update the runbook</name>
  <files>docs/decisions/G5-hosting.md, docs/decisions/phase4-runtime-windows.md, .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md</files>
  <precondition>Task 1 complete, `actionlint -no-color .github/workflows/required.yml` exits 0 and `/bin/bash checks/ci-workflow.sh --selftest` passes. The workflow file is final: WF_SHA2 = `shasum -a 256 .github/workflows/required.yml` is computed now, after the last workflow edit. No hash of H2 is known or written.</precondition>
  <reversibility rating="reversible">Documentation text only; nothing external happens.</reversibility>
  <read_first>
docs/decisions/G5-hosting.md (amendment section and decision record block); docs/decisions/phase4-runtime-windows.md (hosted window record); .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md (status, local policy evidence, RUNBOOK R0-R11)
  </read_first>
  <action>
Use scoped Edit, never whole-file Write, on all three files. The owner's reply is recorded verbatim, single line, exactly as quoted in the executor prompt; `correction_date` is the date the owner replied (`date -u +%F` at execution if the prompt gives none).

G5 (docs/decisions/G5-hosting.md):
1. Status paragraph: state that the private repository exists with Actions disabled, `main` was pushed at the superseded candidate, a dispatch was rejected before any run was created, and no hosted workflow has run.
2. Update the "Repository facts" paragraph of the amendment section: `main` was pushed to `szTheory/xkq` at the earlier candidate (commit `33df4c665f920bcf1b7448045c71c5abaa664fe5`, parent `ab01abb18b070cc1725083a7c127df4d24168930`); Actions was enabled for the run, dispatch was rejected (see correction), Actions disabled again (read back false), runs `total_count` 0.
3. Add `## Correction 2026-12-01: hosted workflow parse error` after the amendment section, covering: `gh workflow run required.yml --ref main` was rejected by GitHub with HTTP 422 `failed to parse workflow: (Line: 20, Col: 17): Unrecognized named-value: 'runner'. Located at position 1 within expression: runner.temp` (also lines 21 and 22); the `runner` context is not available in job-level env; the rejection created NO run and spent NO compute (runs total_count 0, read once, no retry); the earlier hosted window was never executed (the ignored consumption.tsv for it marks it spent by procedure only); what changed (three job-level env lines removed, a first step exporting the same three variables with the same values through GITHUB_ENV from `$RUNNER_TEMP`, checker pins/controls, an actionlint policy gate with negative controls, this record, runbook R0); what did not change (everything listed in the amendment's "did not change" paragraph, the 150/240 targets, caps, 42 rows); that the single approved hosted run is now to be executed on the replacement candidate H2, which is the commit containing this record and is never named inside a tracked file; the owner's approval of the replacement candidate verbatim in a blockquote, labelled with the date.
4. Update the "Parent binding" paragraph and the "Local versus hosted delta" subsection: parent is now P2 (the commit containing the oqv plan); command run by the executor at P2 `git diff --name-only 5278d4bd54dc HEAD` with its actual output listed; state that H2 additionally changes only files already on that list (workflow, checker, this record, the window record, the Phase 4 CI review), so the allowlist needs no new path; keep the plain-words statement that the hosted run executes tree H2, not the locally qualified tree, and that the earlier attempt's tree never ran.
5. Decision record block: set `workflow_sha256=WF_SHA2`, `source_commit=P2`, `source_tree_sha256=TREE_P2`; add `correction_owner_reply=<verbatim>`, `correction_owner_reply_attribution=owner`, `correction_date=<date>`, `prior_candidate_result=dispatch-rejected-http-422-no-run-no-compute`. Leave every other field byte-identical (including `amendment_owner_reply`, `owner_reply`, `hosted_candidate*`, caps, targets, `local_qualified_commit`). Do not mention any lane-time number as a hosted result.

Window record (docs/decisions/phase4-runtime-windows.md): update the Status line (hosted window approved for exactly one run, not consumed; one earlier dispatch rejected at parse time created no run; replacement candidate approved); add a short paragraph under the hosted window record pointing to the G5 correction and recording the earlier attempt in prose as history; in the fenced record keep `decision=approved`, `hosted_runs=1`, `hosted_consumed=no` and every existing line unchanged, and add lines `correction_owner_reply=<verbatim>`, `correction_owner_reply_attribution=owner`, `correction_date=<date>`. Keep the sentence that `hosted_consumed` flips to `yes` in the post-run record commit and in the ignored `consumption.tsv` written for H2 before dispatch.

Runbook (04-CI-REVIEW.md): keep the status line honest (no hosted run exists; one dispatch was rejected before a run was created; FND-05 and FND-06 stay open); replace the workflow SHA-256 with WF_SHA2; update the authority paragraph (source_commit names P2; the candidate H2 is the commit containing the fix; earlier candidate `33df4c665f92` was pushed but never executed); then edit the runbook: prepend to R0 a new first command, `actionlint -no-color .github/workflows/required.yml` must exit 0 before any push (and before any further preflight step), and run the selftest in R0 as `XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest` so a missing actionlint is a hard failure; add to R2 that H2 descends from the earlier candidate already on remote `main`, so the push is a fast-forward and runs `total_count` is still 0; add to R5 the note that a dispatch rejection (HTTP 422, for example a workflow parse error) occurs before any run exists, spends no compute, must not be retried, and ends in R7 and an owner report, never a second attempt; in R3 state that H2 gets its own `build/evidence/phase4-hosted-H12/consumption.tsv` and the superseded attempt's directory is not reused. Leave R1, R4, R6-R11, the never-rerun rule and the cost note otherwise unchanged. The runbook states nothing as executed.
  </action>
  <verify>
    <automated>grep -q '^correction_owner_reply=' docs/decisions/G5-hosting.md && grep -q '^correction_owner_reply=' docs/decisions/phase4-runtime-windows.md && grep -qx 'hosted_consumed=no' docs/decisions/phase4-runtime-windows.md && grep -qx "workflow_sha256=$(shasum -a 256 .github/workflows/required.yml | awk '{print $1}')" docs/decisions/G5-hosting.md && grep -q 'actionlint -no-color .github/workflows/required.yml' .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md && /bin/bash checks/claim-lint.sh  # [HEAD=absent EXPECT=present for the correction fields] [HEAD=absent EXPECT=present for the runbook actionlint step]</automated>
  </verify>
  <done>G5, window record and runbook carry the correction, the verbatim owner words, the new workflow hash and parent binding, the history of the rejected dispatch (no run, no compute), `hosted_runs=1`/`hosted_consumed=no`, and the new R0 actionlint step plus the 422 note; no tracked file names H2.</done>
</task>

<task type="auto">
  <name>Task 3: Verify locally with no network, commit candidate H2, write the ignored approval record</name>
  <files>docs/decisions/G5-hosting.md, docs/decisions/phase4-runtime-windows.md, .github/workflows/required.yml, checks/ci-workflow.sh, .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md</files>
  <precondition>Tasks 1 and 2 complete; no command below uses the network; no push, Actions change, dispatch, lane or throughput run occurs.</precondition>
  <reversibility rating="reversible">One local commit; no push. Undo with a normal revert if the owner changes the decision.</reversibility>
  <read_first>
checks/inventory.tsv (required row count); AGENTS.md "Checker rights scans"; scripts/tests/lane-accounting.sh header
  </read_first>
  <action>
Run in order from the repository root with `/bin/bash`, stopping at the first failure (fix and rerun only that check; never run the lane): `actionlint -no-color .github/workflows/required.yml` (exit 0); `XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest`; `/bin/bash checks/inventory-lint.sh`; `/bin/bash checks/claim-lint.sh` and `/bin/bash checks/claim-lint.sh --corpus`; `/bin/bash checks/bash32-compat.sh` (confirms the checker edits are bash 3.2 safe); `/bin/bash scripts/tests/lane-accounting.sh` (no-execution inventory reconcile preflight); count required rows with the checker's awk (`$1 !~ /^#/ && $2 == "required"` over checks/inventory.tsv) and require exactly 42, with `git diff --quiet P2 -- checks/inventory.tsv checks/inventory.ids checks/dag.tsv`; because checker shell assignments changed, run `/bin/bash checks/check-rights.sh --history` and `/bin/bash checks/rights-detectors.sh` (single required rows, not the lane; run in the background and read the result). Run `/bin/bash checks/ci-workflow.sh --authority-check` before committing and record the result: G5 pins and window fields pass; a delta-only refusal is acceptable before the commit.

Then stage exactly the five files above and commit one commit H2 with message `ci(quick-261201-oqv): fix job-level runner context in required workflow and add actionlint gate` ending with `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Confirm `git rev-parse HEAD^` equals P2 and `git diff --name-only P2 HEAD` is a subset of the five files. Create no SUMMARY.md or other tracked file before the hosted run (the tree must stay clean at H2).

After the commit: require `git status --porcelain` empty; run `/bin/bash checks/ci-workflow.sh --authority-check` again, which must pass completely (G5 pins including the correction fields, window `decision=approved`, `hosted_runs=1`, `hosted_consumed=no`, parent-bound source fields, delta against 5278d4bd54dc); re-run `XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest` once; re-run `actionlint -no-color .github/workflows/required.yml`. Compute TREE_H2 via `/bin/bash scripts/tree-hash.sh` (must end `worktree=clean`) and write the ignored, candidate-specific `build/evidence/phase4-hosted-<H2 12>/approval.tsv` (`git check-ignore` first; refuse symlinked paths) with: `format=xkq-hosted-approval-v1`, correction owner reply verbatim and attribution, `approval_recorded_utc`, `candidate_commit=H2`, `candidate_tree_sha256=TREE_H2`, `parent_commit=P2`, `parent_tree_sha256=TREE_P2`, `local_qualified_commit=LQ`, `workflow_sha256=WF_SHA2`, `superseded_candidate_commit=33df4c665f920bcf1b7448045c71c5abaa664fe5`, `superseded_candidate_result=dispatch-rejected-http-422-no-run-no-compute`, `max_job_minutes=25`, `max_required_step_minutes=10`, `lane_target_seconds=240`, `lane_target_enforcement=reported-not-enforced`, `hosted_runs=1`, `rerun=forbidden`, `required_command=/bin/bash scripts/check.sh --lane required --require-clean`, and the delta file list from `git diff --name-only LQ H2`. Hand back to the orchestrator without pushing: H2, P2, TREE_H2, TREE_P2, WF_SHA2, the delta list, every verification result with exit status, the 42-row confirmation, the baseline and final actionlint outputs with the shellcheck-integration finding (expected none), the residual-risk list from Task 1, and the statement that the updated runbook (R0 to R11 in 04-CI-REVIEW.md, now starting with the actionlint gate) is ready and unexecuted.
  </action>
  <verify>
    <automated>actionlint -no-color .github/workflows/required.yml && XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest && /bin/bash checks/ci-workflow.sh --authority-check && test "$(awk -F '\t' '$1 !~ /^#/ && $2 == "required"' checks/inventory.tsv | wc -l | tr -d ' ')" = 42 && test -z "$(git status --porcelain)" && changed=$(git diff --name-only HEAD^ HEAD) && test -z "$(printf '%s\n' "$changed" | grep -vxE '\.github/workflows/required\.yml|checks/ci-workflow\.sh|docs/decisions/G5-hosting\.md|docs/decisions/phase4-runtime-windows\.md|\.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW\.md')"</automated>
  </verify>
  <done>All no-network checks pass; required inventory is 42 rows with inventory files unchanged; H2 is one local commit whose parent is P2 and whose changed paths are only the five files; actionlint exits 0; `--authority-check` passes completely at H2; the ignored approval record exists; nothing was pushed, enabled, dispatched or run on GitHub; the orchestrator has H2, P2, the hashes, the delta and the findings.</done>
</task>

</tasks>

<threat_model>
## Trust Boundaries

| Boundary | Description |
|----------|-------------|
| owner approval to executor | Approval words arrive in the executor prompt; absent words mean no change |
| workflow text to GitHub | GitHub parses and runs the workflow remotely; local checks must mirror its parser |
| workflow step to later steps | Values cross steps through GITHUB_ENV, which later steps trust |
| local repo to GitHub private repo | Source leaves the machine only in the later runbook push, after the rights scan |

## STRIDE Threat Register

Threat IDs continue the phase's `T-oek-*` register under this plan's own prefix.

| Threat ID | Category | Component | Severity | Disposition | Mitigation Plan |
|-----------|----------|-----------|----------|-------------|-----------------|
| T-oqv-01 | Elevation of privilege | Executing before owner approval of H2 | high | mitigate | Precondition and HARD GATE: no edit without the owner's verbatim words; CHECKPOINT otherwise |
| T-oqv-02 | Tampering | GITHUB_ENV export step injects or mis-sets variables | medium | mitigate | Values are fixed literals plus `$RUNNER_TEMP`; no untrusted input; `>> "$GITHUB_ENV"` count pinned to 3; step executed locally in selftest and compared to the exact three lines |
| T-oqv-03 | Tampering | Job-level `runner` expression reintroduced | high | mitigate | Header-region scan control plus actionlint gate, each with a negative control built from the original defect |
| T-oqv-04 | Repudiation | Gate silently skipped when actionlint missing | medium | mitigate | Explicit stderr NOTICE by default; `XKQ_REQUIRE_ACTIONLINT=1` hard-fails; R0 and the final verification set the flag; control for the missing-binary path |
| T-oqv-05 | Denial of service / cost | Actions left enabled or a rejected dispatch retried | high | mitigate | Runbook unchanged on disable-in-one-line, read-backs and never-rerun; new note that a 422 creates no run and is never retried; this plan performs no GitHub action |
| T-oqv-06 | Repudiation | Hosted evidence claimed for a tree that was not executed | high | mitigate | Evidence check binds HEAD and tree hash at H2; G5 states the earlier attempt never ran and H2 is not the locally qualified tree; delta allowlist unchanged |
| T-oqv-07 | Information disclosure | Private data in pushed history | high | mitigate | `check-rights.sh --history` and detector controls before the commit and again in R1 immediately before the push |
| T-oqv-SC | Tampering | npm/pip/cargo installs | low | accept | No package-manager install is added; actionlint and shellcheck are pre-installed local dev tools, not project dependencies; pinned LLVM and Wasmtime acquisitions unchanged |
</threat_model>

<verification>
- `actionlint -no-color .github/workflows/required.yml` exits 0 (baseline at P2: three runner-context errors, exit 1).
- `XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest` passes with new and retained controls.
- `/bin/bash checks/ci-workflow.sh --authority-check` passes completely at H2.
- inventory-lint, claim-lint (plain and corpus), bash32-compat, lane-accounting preflight pass; exactly 42 required rows; inventory.tsv, inventory.ids, dag.tsv unchanged; check-rights --history and rights-detectors pass.
- No push, no GitHub write, no Actions change, no dispatch, no lane or throughput run occurred.
</verification>

<success_criteria>
A single local commit H2 exists whose parent P2 is named in G5, whose workflow no longer uses a runner context at job level and exports the same three variables with the same values to every later step, whose checker refuses the original defect through both a header-scan control and an actionlint gate (hard-fail under an env flag, visible notice otherwise), whose records quote the owner's approval and tell the true history of the rejected dispatch, and for which an updated unexecuted runbook (R0 now starting with the actionlint gate) is ready. The single hosted run remains a separate, owner-approved, one-time action.
</success_criteria>

<output>
Create `.planning/quick/261201-oqv-fix-hosted-workflow-runner-context-parse/261201-oqv-SUMMARY.md` ONLY AFTER the hosted run (or after the orchestrator confirms the candidate stays unpushed), as a docs-only commit; never before H2 is pushed and evidenced, so the tree at H2 stays clean.
</output>
