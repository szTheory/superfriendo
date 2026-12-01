---
phase: quick-261201-oek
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
  tokens: 70000
  raw_tokens: 70000
  tasks: 3
  confidence: low

must_haves:
  truths:
    - "Nothing in this plan starts until the executor prompt carries the owner's verbatim approval of BOTH the G5 amendment and the single hosted run; the exact words are recorded in G5-hosting.md and the runtime-window record."
    - "The workflow enforces a 10-minute required-step cap and a 25-minute job cap; LLVM (10) and Wasmtime (2) step caps, permissions, pinned actions, triggers, runner and install steps are unchanged."
    - "The 150s idle / 240s loaded targets are unchanged and are a REPORTED hosted verdict (pass/miss), never an enforced kill; the checker states this distinction in its pins, report and controls."
    - "The checker distinguishes the enforced step cap (per-step, name-scoped) from the reported 240s target, and every existing control still exists and can fail."
    - "The hosted candidate H is the commit that contains the amendment; G5 source_commit names its PARENT P; H is bound to the run by git rev-parse HEAD at evidence time plus an ignored build/evidence approval record, never by a hash inside a tracked file."
    - "A checked delta statement (checker-enforced path allowlist) shows the hosted tree differs from locally qualified 5278d4bd54dc only in docs, workflow timeouts and the CI checker; no claim says the hosted run tested the identical tree."
    - "The required inventory still has exactly 42 required rows; no lane, throughput, hosted run, push, GitHub write or Actions change happens in this plan."
  artifacts:
    - path: ".github/workflows/required.yml"
      provides: "job timeout 25, lane step timeout 10"
    - path: "checks/ci-workflow.sh"
      provides: "step-scoped timeout pins, target-vs-cap controls, amendment/delta authority checks"
    - path: "docs/decisions/G5-hosting.md"
      provides: "amended decision record, amendment section quoting owner approval, parent-bound source fields, local-vs-hosted delta"
    - path: "docs/decisions/phase4-runtime-windows.md"
      provides: "hosted window record (decision=approved, hosted_runs=1, hosted_consumed=no) and delta statement"
    - path: ".planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md"
      provides: "ordered hosted-run RUNBOOK"
  key_links:
    - from: "checks/ci-workflow.sh"
      to: ".github/workflows/required.yml"
      via: "name-scoped awk step-timeout pins plus exact-line counts"
    - from: "checks/ci-workflow.sh"
      to: "docs/decisions/G5-hosting.md"
      via: "authority_check record_field list and delta_check (local_qualified_commit, source_commit, path allowlist)"
---

<objective>
Prepare the G5 hosted-CI amendment as a bound, locally verified candidate commit H, plus a runbook for one hosted run. PLANNING-ONLY until the owner approves.

HARD GATE (read first): the executor MUST NOT start Task 1 until its prompt states that the owner approved the amendment AND the single hosted run, and quotes the owner's exact words. If the quote is absent or covers only one of the two, return `## CHECKPOINT REACHED` and change nothing. Never paraphrase or invent the words; record them verbatim (G5 `amendment_owner_reply`, windows record `owner_reply`).

HARD STOPS for this plan: no hosted run, no GitHub write, no `git push`, no Actions enable/disable, no `scripts/check.sh --lane required`, no `scripts/phase4-runtime.sh` run mode, no throughput run. No change to the 150/240 targets, the 42 required rows, any row timeout or any existing control. All shell via `/bin/bash`. Run bounded local checks in the background when they exceed about a minute (AGENTS.md).

Purpose: the local lane passed in 98.17s at load 31 on 18 CPUs, but a 3-vCPU hosted macos-15 runner is likely 2-3x slower per core, so the bound 4-minute step cap could cancel the single hosted window mid-lane. Raising the enforced cap to 10 minutes lets one run finish with complete evidence while 240s stays the reported verdict.

Output: one commit H (amended workflow, checker, G5 record, window record, runbook), an ignored candidate approval record, and a hand-back naming H, its parent P, and the delta.

Self-reference resolution (chosen, smallest meaningful): a commit cannot contain its own hash and the tree hash covers every tracked file, so H is NOT named inside tracked files. G5 `source_commit` / `source_tree_sha256` name the parent P (clean tree hash of P, computed before any edit). `evidence_check` already requires hosted `source_commit` == local `git rev-parse HEAD` and identity tree == current tree hash, which binds the artifact to H with no code change. H is additionally recorded in ignored `build/evidence/phase4-hosted-<12-char H>/approval.tsv` (same pattern as the local windows). A new `delta_check`, run only by `--authority-check` (never by `--selftest`, so later source commits cannot break the scheduled selftest row), refuses unless G5 `local_qualified_commit` and `source_commit` are ancestors of HEAD and every path in `git diff --name-only <local_qualified_commit> HEAD` is on a small allowlist.
</objective>

<execution_context>
@~/.claude/gsd-core/workflows/execute-plan.md
@~/.claude/gsd-core/templates/summary.md
</execution_context>

<context>
@.planning/STATE.md
@AGENTS.md
@docs/decisions/G5-hosting.md
@docs/decisions/phase4-runtime-windows.md
@.github/workflows/required.yml
@checks/ci-workflow.sh
@.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md
</context>

<tasks>

<task type="auto">
  <name>Task 1: Amend workflow caps, checker pins/controls, G5 record and window record</name>
  <files>.github/workflows/required.yml, checks/ci-workflow.sh, docs/decisions/G5-hosting.md, docs/decisions/phase4-runtime-windows.md</files>
  <precondition>The executor prompt quotes the owner's verbatim approval of the G5 lane-step-cap amendment (4 to 10 minutes, job 20 to 25 minutes, new per-run listed ceiling about $1.55) AND of exactly one hosted run. `git status --porcelain` is empty except untracked files under `.planning/quick/261201-oek-g5-hosted-ci-amendment-raise-lane-step-c/` (this plan).</precondition>
  <reversibility rating="reversible">All edits are local uncommitted-then-committed text; nothing external happens.</reversibility>
  <read_first>
checks/ci-workflow.sh (workflow_check, authority_check, selftest, write_review_report), .github/workflows/required.yml, docs/decisions/G5-hosting.md, docs/decisions/phase4-runtime-windows.md, scripts/tree-hash.sh
  </read_first>
  <action>
Step 0, bind the parent. If this plan's files are untracked, commit exactly them as `docs(quick-261201-oek): add G5 hosted CI amendment plan` (message ends with the attribution line `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`). Then P = `git rev-parse HEAD` (40 hex). Require `git status --porcelain` empty and `/bin/bash scripts/tree-hash.sh` ending in `worktree=clean`; TREE_P = its 64-hex. Also resolve LQ = `git rev-parse 5278d4b` (expect `5278d4bd54dc6c2a3c55052152196b1a9ba59c5a`). Do all of this BEFORE editing any other file. Keep P, TREE_P, LQ for the records below.

Workflow (.github/workflows/required.yml): change only two lines: the job `timeout-minutes` 20 to 25, and the `Run the required lane once` step `timeout-minutes` from its old four-minute value to 10. Do not touch permissions, triggers, runner, pinned action SHAs, env, the LLVM (10) and Wasmtime (2) step caps, install steps or evidence steps. Then compute WF_SHA = `shasum -a 256 .github/workflows/required.yml`.

Checker (checks/ci-workflow.sh), bash 3.2 only (no mapfile, no `${v,,}`, no associative arrays, no `|&`), reason variable named `reason` (never `token`), no subshell loop that loses `reason`:
1. Constants: rename `MAX_LANE_SECONDS` to `LANE_TARGET_SECONDS=240` (the reported verdict target, unchanged value); add `LANE_STEP_TIMEOUT_MINUTES=10`, `LLVM_STEP_TIMEOUT_MINUTES=10`, `WASMTIME_STEP_TIMEOUT_MINUTES=2`; set `MAX_JOB_MINUTES=25`. Update every use.
2. `workflow_check`: job-level exact line becomes the 25 value (count 1, built from `MAX_JOB_MINUTES`); the 10-minute step line count becomes 2 (LLVM and lane); the 2-minute step line stays 1; the old four-minute step line and old 20-minute job line must each count 0. Add a helper `step_timeout FILE STEP_NAME` (awk: from the `      - name: STEP_NAME` line to the next `      - name:` line, print the value of the first `        timeout-minutes:`; empty if none) and require exact equality for the steps `Install the pinned LLVM 21 bottle`, `Install the pinned Wasmtime release` and `Run the required lane once` against the three constants, refusing with reason `workflow.step-timeout:<step>:<observed>`. This scoped pin is what makes swapped caps detectable, since swapped values keep every exact-line count.
3. Add `step_cap_covers_target MINUTES` (true when MINUTES*60 is at least `LANE_TARGET_SECONDS`, digits-only guard like `timeout_allowed`). Keep the existing `timeout_allowed` equality and 241-overrun controls on `LANE_TARGET_SECONDS` exactly as they are (they now state the reported-verdict boundary).
4. `authority_check`: change the pinned `max_job_minutes` to 25 and `max_required_step_minutes` to 10; add pinned record fields `lane_target_seconds=240`, `lane_target_enforcement=reported-not-enforced`, `amended_max_run_cost_usd=1.55`; add `grep` checks (own reasons) that `local_qualified_commit=` is 40-hex (`authority.local-qualified-unbound`), `amendment_owner_reply=` is non-empty (`authority.amendment-reply-missing`), `amendment_owner_reply_attribution=owner` (`authority.amendment-attribution-missing`) and `amendment_date=` is a date. Keep every existing pin and the window checks untouched. Do NOT make `authority_check` call git history logic, so the synthetic selftest fixtures stay self-contained.
5. New `delta_paths_allowed` (arguments are repo-relative paths; refuse with reason `authority.delta-out-of-scope:<path>` on the first path outside the allowlist) and `delta_check G5_FILE`: read `local_qualified_commit` and `source_commit` from the G5 file, require 40-hex and `git cat-file -e <c>^{commit}`, require `git merge-base --is-ancestor` local_qualified to source_commit and source_commit to HEAD (reasons `authority.delta-ancestry`), then feed `git diff --name-only <local_qualified_commit> HEAD` to `delta_paths_allowed` and print one `ci-workflow: hosted candidate delta from <local_qualified 12> is limited to N allowed paths` line. The allowlist is exactly: `.github/workflows/required.yml`, `checks/ci-workflow.sh`, `docs/decisions/G5-hosting.md`, `docs/decisions/phase4-runtime-windows.md`, `docs/performance.md`, and any path under `.planning/`. Wire `delta_check` ONLY into the `--authority-check` branch after `authority_check` succeeds; do not call it from `--selftest`, `evidence_check` or `execution_guard` fixtures.
6. `selftest`: update the synthetic authority fixture to the new values and add every new field (synthetic 40-hex `local_qualified_commit`, synthetic amendment reply, attribution, date, the three pinned fields). Keep ALL existing controls. Add controls that must fail for their stated reason: (a) the lane step set back to the old four-minute value and (b) set to 11 minutes are each refused by `workflow_check` (reason begins `workflow.line-count:` or `workflow.step-timeout:`); (c) lane and Wasmtime caps swapped (lane 2, Wasmtime 10, all exact-line counts unchanged) is refused with reason beginning `workflow.step-timeout:` specifically; (d) `step_cap_covers_target 10` and `4` pass, `3` fails; (e) a G5 fixture still carrying the old `max_required_step_minutes` value is refused with `authority.g5-scope-mismatch`; (f) a fixture with a malformed `local_qualified_commit` is refused with `authority.local-qualified-unbound`; (g) `delta_paths_allowed` passes for the six allowed forms and refuses `src/core.c`, `checks/inventory.tsv`, `scripts/check.sh`, `.github/workflows/other.yml` and `.planning-x/file` with `authority.delta-out-of-scope`. Mutations of the workflow use awk or sed copies under the selftest temp dir, never the real file.
7. `write_review_report`: replace the `lane_outer_limit_seconds` line with `lane_target_seconds=$LANE_TARGET_SECONDS`, `lane_target_enforcement=reported-not-enforced` and `lane_step_timeout_minutes=$LANE_STEP_TIMEOUT_MINUTES`; `job_timeout_minutes` now prints 25.

G5 record (docs/decisions/G5-hosting.md): (a) update the exact-proposal table rows `Job cap` to 25 minutes and `Required lane cap` to "10-minute enforced step cap; 150s idle / 240s loaded targets are the reported verdict"; update the spend row and the Cost section to the new ceiling ($0.062 per minute times 25 is about $1.55 per completed job; the earlier $1.24 figure is superseded for per-run exposure; recurring-trigger exposure otherwise unchanged); (b) add a section `## Amendment 2026-12-01: hosted lane step cap` stating: why (98.17s local pass at load 31 on 18 CPUs; 3-vCPU hosted runner likely 2-3x slower), exactly what changed (two timeout lines, checker pins and controls, this record), what did not change, that 240s is reported pass/miss and not enforced, the repository facts (private `szTheory/xkq` created 2026-12-01 with the local authenticated gh, Actions disabled and read back, 0 runs), the owner's verbatim approval in a blockquote, and the "Local versus hosted delta" subsection below; (c) the delta subsection lists LQ (5278d4bd54dc, local lane PASS 42/42 rows and controls, 98.17s, loaded, local evidence only), P, the command `git diff --name-only 5278d4bd54dc HEAD` run by the executor and its output, and states in plain words that the hosted run executes tree H (LQ plus docs, workflow timeouts and checker changes), NOT the identical tree, that the workflow and checker are not executed by the required lane, and that no claim may say the hosted run tested the locally qualified tree; (d) in the decision record block set `workflow_sha256=WF_SHA`, `source_commit=P`, `source_tree_sha256=TREE_P`, `max_job_minutes=25`, `max_required_step_minutes=10`, change `repository_availability` to `created-2026-12-01-private-actions-disabled`, and add `lane_target_seconds=240`, `lane_target_enforcement=reported-not-enforced`, `amended_max_run_cost_usd=1.55`, `local_qualified_commit=LQ`, `local_qualified_result=lane-pass-42-of-42-98.17s-loaded-local-evidence-only`, `hosted_candidate=child-of-source_commit-containing-this-record`, `hosted_candidate_binding=ignored-build/evidence/phase4-hosted-<candidate-12>/approval.tsv-and-HEAD-at-evidence-time`, `amendment_owner_reply=<verbatim>`, `amendment_owner_reply_attribution=owner`, `amendment_date=2026-12-01`. Explain in prose that `source_commit`/`source_tree_sha256` name the parent P, not the candidate. Leave `owner_reply`, `repository_actions`, `enable_actions`, `hosted_execution`, `public_visibility`, `project_license` and every other existing field byte-identical. Do not mention any lane-time number as a hosted result.

Window record (docs/decisions/phase4-runtime-windows.md): update the Status line; replace the closing hosted paragraph with a pointer to the amendment; add a fenced `Hosted window record` block with exactly these lines: `format=phase4-hosted-window-v1`, `decision=approved`, `hosted_runs=1`, `hosted_consumed=no`, `owner_reply=<verbatim>`, `owner_reply_attribution=owner`, `decision_date=2026-12-01`, `trigger=workflow_dispatch-once`, `rerun=forbidden`, `actions_after_run=disabled-immediately`. State that `hosted_consumed` flips to `yes` in the post-run record commit and in ignored `consumption.tsv` before dispatch. Leave the historical local-window result prose and its `hosted_runs=0` sentence as history.
  </action>
  <verify>
    <automated>/bin/bash checks/ci-workflow.sh --selftest && test "$(grep -c '^    timeout-minutes: 25$' .github/workflows/required.yml)" -ge 1 && test "$(grep -c '^        timeout-minutes: 10$' .github/workflows/required.yml)" -ge 2 && test "$(grep -c '^max_required_step_minutes=10$' docs/decisions/G5-hosting.md)" -ge 1  # [HEAD=0 EXPECT>=1 for the job-25 line] [HEAD=1 EXPECT>=2 for the 10-minute step lines] [HEAD=0 EXPECT>=1 for the G5 step field]</automated>
  </verify>
  <done>Workflow shows job 25 / lane step 10 with all else unchanged; `--selftest` passes with the new and the retained controls; G5 and window records carry the amendment, owner words and delta statement; no file outside the four listed was changed; nothing committed yet except the optional plan commit P.</done>
</task>

<task type="auto">
  <name>Task 2: Write the hosted-run RUNBOOK</name>
  <files>.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md</files>
  <precondition>Task 1 complete and `/bin/bash checks/ci-workflow.sh --selftest` passes.</precondition>
  <reversibility rating="reversible">Documentation only; the runbook is performed later by the orchestrator, not by this plan.</reversibility>
  <read_first>
.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md, docs/decisions/G5-hosting.md (amendment section just written), checks/ci-workflow.sh (--evidence-check and --collect-evidence)
  </read_first>
  <action>
Edit (scoped Edit, not a full rewrite) 04-CI-REVIEW.md: keep the status line honest (no hosted run exists yet; FND-05 and FND-06 stay open), replace the stale G5 workflow SHA-256 with WF_SHA, update the authority paragraph (source_commit now names parent P; the candidate H is the commit containing the amendment), and replace the "Required next evidence" section with a `## Hosted-run RUNBOOK (one run, never rerun)` section. State at its top: performed by the orchestrator only after this plan's commit H exists, only with the owner's approved words recorded in G5 and the window record, with `gh` authenticated locally against `szTheory/xkq`; H below means `git rev-parse HEAD` at that moment and H12 its first 12 characters. Ordered steps, each with its command and expected result:

R0 Preflight (read-only): `git status --porcelain` empty; `/bin/bash checks/ci-workflow.sh --selftest`; `/bin/bash checks/ci-workflow.sh --authority-check` must pass fully (G5, window fields, delta); required inventory still 42 rows; `gh api repos/szTheory/xkq/actions/permissions --jq .enabled` prints false; `gh api repos/szTheory/xkq/actions/runs --jq .total_count` prints 0. Any mismatch stops the runbook.
R1 Rights scan on the exact payload: `/bin/bash checks/check-rights.sh --history` and `/bin/bash checks/rights-detectors.sh` both exit 0 immediately before the push.
R2 Push `main` only, with Actions disabled: `git push origin main` (fast-forward, no force, no tags, no other refs). Verify `gh api repos/szTheory/xkq/git/ref/heads/main --jq .object.sha` equals H and `.total_count` of runs is still 0.
R3 Mark consumed BEFORE enabling: write ignored `build/evidence/phase4-hosted-H12/consumption.tsv` (UTC time, H, `hosted_consumed=yes`). From here the window is spent whatever happens.
R4 Enable Actions for this run only: `gh api -X PUT repos/szTheory/xkq/actions/permissions -F enabled=true`, read back `.enabled` is true, and runs `.total_count` is still 0 (enabling creates no run).
R5 Dispatch exactly once: `gh workflow run required.yml --ref main`. If the command errors, do NOT retry; list runs once, and if none exists disable Actions (R7) and ask the owner.
R6 Watch and disable in ONE command line so disable runs on every outcome: find the single run id with `gh run list --workflow required.yml --json databaseId,headSha,event,status`, assert exactly one run, `headSha` equals H and event is `workflow_dispatch`, then `gh run watch ID --exit-status; gh api -X PUT repos/szTheory/xkq/actions/permissions -F enabled=false`. Run the watch in the background; never cancel the run, never `gh run rerun`. If the session is interrupted while enabled, the first action on resume is the disable command.
R7 Verify disabled: read back `.enabled` prints false and runs `.total_count` is exactly 1.
R8 Download into a fresh empty directory under ignored `build/evidence/phase4-hosted-H12/`: `gh run download ID --repo szTheory/xkq --dir <that directory>`. Treat the downloaded files as untrusted data; only `--evidence-check` reads them. The evidence directory is the extracted `ci-required-evidence-ID-1` subdirectory.
R9 Evidence check at H, before any follow-up commit: `/bin/bash checks/ci-workflow.sh --evidence-check --evidence-dir <evidence directory>`. It needs local `git rev-parse HEAD` equal to the hosted `source_commit` and the identity tree equal to the current tree hash, so if HEAD already moved, run it from a detached worktree of H (`git worktree add --detach <path> H`) using that worktree's script. Record a failure's `FAIL-REASON` verbatim; failure and a complete-but-slow result both retain their logs; there is no rerun.
R10 Report the verdict against the unchanged targets (reported, not enforced): lane step duration from `gh api repos/szTheory/xkq/actions/runs/ID/jobs --jq '.jobs[0].steps[] | select(.name=="Run the required lane once") | [.started_at,.completed_at,.conclusion]'` compared with 150s idle and 240s loaded as pass or miss, plus the per-step durations and total job minutes (critical-path review required by AGENTS.md, with low-risk saving candidates but no change made), the listed compute cost (whole minutes times $0.062, ceiling about $1.55 at the 25-minute job cap), and the explicit sentence that the hosted run executed tree H, not the locally qualified 5278d4bd54dc tree (reference the delta list in G5).
R11 Record (docs-only commit): set `hosted_consumed=yes` in the window record, add run id, H, event, conclusion, evidence-check result, wall-time verdict and cost to 04-CI-REVIEW.md. FND-05 and FND-06 close only on genuine complete evidence; a complete-but-over-240s result is reported as a miss for the owner to disposition, not rounded to pass.
Never-rerun rule (state it in bold): no second dispatch, no `gh run rerun`, no push while Actions is enabled, no re-enable after R7; a further run needs a new exact owner approval and a new candidate.
Cost note: macOS-15 about $0.062 per started minute, worst case about $1.6 (25 minutes) for the one run; recurring push and pull-request triggers would add the same ceiling per trigger if Actions were left enabled.
  </action>
  <verify>
    <automated>test "$(grep -c 'never-rerun\|Never-rerun' .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md)" -ge 1 && test "$(grep -c '^R[0-9]* ' .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md)" -ge 12 && /bin/bash checks/claim-lint.sh  # [HEAD=0 EXPECT>=1 for both greps]</automated>
  </verify>
  <done>The runbook lists R0 to R11 in order with exact commands, the unconditional disable-in-one-line rule, evidence-check-at-H guidance, the cost note, the never-rerun rule, and no claim of a hosted result; FND-05/06 still stated as open.</done>
</task>

<task type="auto">
  <name>Task 3: Verify locally with no network, commit candidate H, write the ignored approval record</name>
  <files>docs/decisions/G5-hosting.md, docs/decisions/phase4-runtime-windows.md, .github/workflows/required.yml, checks/ci-workflow.sh, .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md</files>
  <precondition>Tasks 1 and 2 complete; no network access is used by any command below.</precondition>
  <reversibility rating="reversible">One local commit; no push. Undo with a normal revert if the owner changes the decision.</reversibility>
  <read_first>
checks/inventory.tsv (required row count), AGENTS.md "Checker rights scans", scripts/tests/lane-accounting.sh header
  </read_first>
  <action>
Run, in order, from the repository root with `/bin/bash`, and stop at the first failure (fix and rerun only that check; never run the lane): `/bin/bash checks/ci-workflow.sh --selftest`; `/bin/bash checks/inventory-lint.sh`; `/bin/bash checks/claim-lint.sh` and `/bin/bash checks/claim-lint.sh --corpus`; `/bin/bash checks/bash32-compat.sh` (confirms the checker edits are bash 3.2 safe); `/bin/bash scripts/tests/lane-accounting.sh` (no-execution inventory reconcile preflight, reads nothing under build/); count required rows with the awk used by the checker (`$1 !~ /^#/ && $2 == "required"` over checks/inventory.tsv) and require exactly 42 and that `git diff --quiet HEAD -- checks/inventory.tsv checks/inventory.ids checks/dag.tsv` holds. Because checker shell assignments changed, also run the attributable history scan and detector controls required by AGENTS.md before committing: `/bin/bash checks/check-rights.sh --history` and `/bin/bash checks/rights-detectors.sh` (these are single required rows, not the lane; run in the background and read the result). Run `/bin/bash checks/ci-workflow.sh --authority-check` now and record its result: before the commit it can pass the G5 pins and window fields but delta_check works on committed state, so a pass or a delta-only refusal are both expected here.

Then stage exactly the five files above and commit one commit H with message `ci(quick-261201-oek): raise hosted lane step cap to 10 minutes and bind hosted candidate to parent` ending with `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Confirm `git rev-parse HEAD^` equals P and `git diff --name-only P HEAD` is a subset of the five files. Do NOT create SUMMARY.md or any other file before the hosted run (the tree must stay clean at H).

After the commit: require `git status --porcelain` empty; run `/bin/bash checks/ci-workflow.sh --authority-check` again, which must now pass completely (G5 pins, window `decision=approved`, `hosted_runs=1`, `hosted_consumed=no`, parent-bound source fields, delta_check against 5278d4bd54dc); re-run `--selftest` once. Compute TREE_H via `/bin/bash scripts/tree-hash.sh` (must end `worktree=clean`) and write the ignored, candidate-specific `build/evidence/phase4-hosted-<H12>/approval.tsv` (check `git check-ignore` first; refuse symlinked paths) with: `format=xkq-hosted-approval-v1`, owner reply verbatim and attribution, `approval_recorded_utc`, `candidate_commit=H`, `candidate_tree_sha256=TREE_H`, `parent_commit=P`, `parent_tree_sha256=TREE_P`, `local_qualified_commit=LQ`, `workflow_sha256=WF_SHA`, `max_job_minutes=25`, `max_required_step_minutes=10`, `lane_target_seconds=240`, `lane_target_enforcement=reported-not-enforced`, `hosted_runs=1`, `rerun=forbidden`, `required_command=/bin/bash scripts/check.sh --lane required --require-clean`, and the delta file list from `git diff --name-only LQ H`. Then hand back to the orchestrator without pushing: H, P, TREE_H, TREE_P, WF_SHA, the delta list, every verification result with exit status, the 42-row confirmation, and the statement that the runbook (R0 to R11 in 04-CI-REVIEW.md) is ready and unexecuted.
  </action>
  <verify>
    <automated>/bin/bash checks/ci-workflow.sh --authority-check && /bin/bash checks/ci-workflow.sh --selftest && test "$(awk -F '\t' '$1 !~ /^#/ && $2 == "required"' checks/inventory.tsv | wc -l | tr -d ' ')" = 42 && test -z "$(git status --porcelain)" && changed=$(git diff --name-only HEAD^ HEAD) && test -z "$(printf '%s\n' "$changed" | grep -vxE '\.github/workflows/required\.yml|checks/ci-workflow\.sh|docs/decisions/G5-hosting\.md|docs/decisions/phase4-runtime-windows\.md|\.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW\.md')"</automated>
  </verify>
  <done>All no-network checks pass; required inventory is 42 rows with inventory files unchanged; H is one local commit whose parent is P and whose changed paths are only the five files; `--authority-check` passes completely at H; the ignored approval record exists; nothing was pushed, enabled, dispatched or run on GitHub; the orchestrator has H, P, the hashes and the delta.</done>
</task>

</tasks>

<threat_model>
## Trust Boundaries

| Boundary | Description |
|----------|-------------|
| local repo to GitHub private repo | Source/history leaves the machine only in the later runbook push, after the rights scan |
| owner approval to executor | Approval words arrive in the executor prompt; absent words mean no change |
| hosted artifact to local checker | Downloaded evidence is untrusted input to `--evidence-check` |

## STRIDE Threat Register

| Threat ID | Category | Component | Severity | Disposition | Mitigation Plan |
|-----------|----------|-----------|----------|-------------|-----------------|
| T-oek-01 | Elevation of privilege | Executing before owner approval | high | mitigate | Precondition and HARD GATE: no edit without verbatim owner words covering amendment and the single run; CHECKPOINT otherwise |
| T-oek-02 | Tampering | Widened or swapped step caps in required.yml | high | mitigate | Name-scoped step-timeout pins, exact-line counts, selftest controls for old value, 11 minutes and swapped caps |
| T-oek-03 | Repudiation | Hosted evidence claimed for a different tree than tested | high | mitigate | evidence_check HEAD and tree equality at H; ignored approval record; checker delta allowlist; explicit not-identical-tree statement |
| T-oek-04 | Denial of service / cost | Actions left enabled, push and PR triggers recur | high | mitigate | Runbook disables in the same command line as the watch, read-back, run count exactly 1, never-rerun rule; $1.55 ceiling stated and owner-approved |
| T-oek-05 | Information disclosure | Private data in pushed history | high | mitigate | `check-rights.sh --history` plus detector controls before commit and again immediately before push |
| T-oek-06 | Tampering | Delta allowlist too loose | medium | mitigate | Exact path allowlist; negative controls for source, inventory, scripts, other workflows and prefix tricks |
| T-oek-07 | Spoofing | Downloaded artifact forged | low | accept | Read only by evidence_check against the stable inventory, local commit and tree; no code from it is executed |
| T-oek-SC | Tampering | npm/pip/cargo installs | low | accept | No package-manager install is added; pinned LLVM and Wasmtime acquisitions are unchanged and already hash-checked |
</threat_model>

<verification>
- `/bin/bash checks/ci-workflow.sh --selftest` passes with new and retained controls.
- `/bin/bash checks/ci-workflow.sh --authority-check` passes completely at H.
- inventory-lint, claim-lint (plain and corpus), bash32-compat, lane-accounting pass; exactly 42 required rows; inventory.tsv, inventory.ids, dag.tsv unchanged.
- check-rights --history and rights-detectors pass.
- No push, no GitHub write, no Actions change, no lane or throughput run occurred.
</verification>

<success_criteria>
A single local commit H exists whose parent P is named in G5, whose amended workflow caps are 25/10 with every other workflow property unchanged, whose checker pins distinguish the enforced cap from the reported 240s target and still fail on every negative control, whose records quote the owner's exact approval and state the local-vs-hosted delta, and for which an ordered, unexecuted runbook (R0 to R11) is ready. The hosted run itself remains a separate, owner-approved, one-time action.
</success_criteria>

<output>
Create `.planning/quick/261201-oek-g5-hosted-ci-amendment-raise-lane-step-c/261201-oek-SUMMARY.md` ONLY AFTER the hosted run (or after the orchestrator confirms the candidate stays unpushed), as a docs-only commit; never before H is pushed and evidenced, so the tree at H stays clean.
</output>
