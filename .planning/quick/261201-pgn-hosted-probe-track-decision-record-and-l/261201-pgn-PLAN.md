---
phase: quick-261201-pgn
plan: 01
type: execute
wave: 1
depends_on: []
files_modified:
  - docs/decisions/phase4-hosted-probe-2026-12-01.md
  - docs/decisions/phase4-runtime-windows.md
  - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md
  - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md
  - .planning/STATE.md
  - .planning/quick/261201-p2g-record-hosted-run-46765782584-result-llv/261201-p2g-SUMMARY.md
  - .planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-SUMMARY.md
  - .github/workflows/probe.yml   # added ONLY on the local branch `probe`, never on main
autonomous: true
requirements: [FND-05, FND-06]   # both stay Pending; this plan only prepares the probe track

estimate:
  tokens: 70000
  raw_tokens: 35000
  tasks: 3
  confidence: low

must_haves:
  truths:
    - "Every doc sentence claiming the LLVM bottle download or its SHA-256 check passed in run 46765782584 is replaced by what the log shows: only the formula checksum (llvm@21.rb: OK at 23:01:59.53) printed, then Invalid tap name: '/users' at 23:02:00.40 (0.87 s later), no bottle checksum line, so the bottle was not reached"
    - "The failing command is recorded as not identifiable from the log (no xtrace); brew --cache --force-bottle with a path argument is the most likely, brew install --force-bottle --formula with a path is possible; both unconfirmed"
    - "docs/decisions/phase4-hosted-probe-2026-12-01.md records the owner's verbatim 'approve', the 4-dispatch, $5, probe-branch, main-protection and stop-condition terms, and grants the one full-lane run only after a probe passes plus the separate required.yml port and re-binding steps"
    - "Local branch probe is exactly one commit ahead of the docs commit on main and adds only .github/workflows/probe.yml; main is clean; nothing is pushed"
    - "actionlint -no-color exits 0 on probe.yml and required.yml; claim-lint, inventory-lint and the ci-workflow selftest exit 0 on main; check-rights --history is clean on main and on the probe tip"
  artifacts:
    - path: docs/decisions/phase4-hosted-probe-2026-12-01.md
      provides: owner-authority record for the hosted probe track
    - path: .github/workflows/probe.yml
      provides: unbound install-only probe workflow (branch probe only)
  key_links:
    - from: .github/workflows/probe.yml
      to: .github/workflows/required.yml
      via: Wasmtime install and Validate-the-host-toolchain steps copied verbatim; LLVM step rewritten with the local-tap method
---

<objective>
Record the owner-approved hosted probe track, correct the already-committed overstatement about run 46765782584, and prepare (locally only) the `probe` branch holding an unbound install-only workflow.

Purpose: iterate cheaply on the Homebrew install fix without touching the SHA-bound required.yml or G5 binding fields.
Output: one decision record, corrected docs, one main docs commit, one local branch `probe` with one commit.

HARD STOPS (whole plan): no push of any branch, no Actions enable, no dispatch, no GitHub write (read-only `gh run view` is fine), no lane or throughput run, never run `scripts/check.sh --lane required` or `phase4-runtime.sh` run modes, no edit to `.github/workflows/required.yml`, `checks/ci-workflow.sh`, or any G5 binding field (`docs/decisions/G5-hosting.md` untouched). Use `/bin/bash` for every script. Every commit message ends with the trailer `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`.
</objective>

<execution_context>
@~/.claude/gsd-core/workflows/execute-plan.md
@~/.claude/gsd-core/templates/summary.md
</execution_context>

<context>
@AGENTS.md
@.planning/STATE.md
@.github/workflows/required.yml
@docs/decisions/phase4-owner-batch-2026-12-01.md
@docs/decisions/phase4-runtime-windows.md
@.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md
@.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md

Facts already verified by the planner against `gh run view 46765782584 --repo szTheory/xkq --log` (read-only):
- Log timestamps for step "Install the pinned LLVM 21 bottle": `/Users/runner/work/_temp/llvm@21.rb: OK` at 23:01:59.5347Z, then `##[error]Invalid tap name: '/users'` at 23:02:00.4005Z (0.87 s later), then `##[error]Process completed with exit code 1.` No bottle checksum line exists; the step runs under `set -eu` without xtrace, so the failing command is not named in the log.
- Docs to correct (found by grep; the p2g PLAN.md is a historical plan and is left as is):
  - 04-CI-REVIEW.md lines ~78-84 ("Failing step:" paragraph) and ~101-102 (defect class 2, says "`brew install` of a downloaded formula path").
  - 04-RUNTIME.md ~line 399 ("from `brew install --force-bottle --formula`").
  - STATE.md ~line 226 (hosted run bullet; does not claim bottle passed but is silent on which command; add the correction).
  - docs/decisions/phase4-runtime-windows.md ~line 149 ("from `brew install --force-bottle --formula`"; the "Hosted window result" section).
  - 261201-p2g-SUMMARY.md: does not repeat the claim; add one "Correction" line pointing to this quick task.
- Local tools present: actionlint, shellcheck, brew (offline `brew help` only; never run a brew command that needs the network).
</context>

<tasks>

<task type="auto">
  <name>Task 1: Decision record plus bottle-claim correction (main, docs only)</name>
  <files>docs/decisions/phase4-hosted-probe-2026-12-01.md, docs/decisions/phase4-runtime-windows.md, .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md, .planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md, .planning/STATE.md, .planning/quick/261201-p2g-record-hosted-run-46765782584-result-llv/261201-p2g-SUMMARY.md</files>
  <action>
1. Re-confirm the log facts with one read-only `gh run view 46765782584 --repo szTheory/xkq --log` filtered to the LLVM step tail (the two lines after the `##[endgroup]`). If it differs from the facts above, follow the log and say so in the SUMMARY.

2. Create docs/decisions/phase4-hosted-probe-2026-12-01.md. Header in the same key:value style as docs/decisions/phase4-owner-batch-2026-12-01.md, then the prose sections. Header keys: status confirmed; decision approve-hosted-probe-track; owner_reply_date 2026-12-01; owner_reply approve (verbatim, one word, quoted in the prose too); owner_reply_attribution owner-direct; scope hosted-probe-track-before-evidence-run; probe_workflow .github/workflows/probe.yml; probe_branch probe; max_probe_dispatches 4; spend_cap_usd 5; windows_granted none-in-this-record-except-the-conditional-full-lane-run-below. Prose sections, in order:
   - What the agent proposed and the owner approved: quote the proposal text verbatim (the "Probe runs: allow up to 4 short probe dispatches ..." paragraph as given in the task brief), then state "approve" is read as approval of that proposal and of nothing else.
   - Terms: probe.yml is a separate workflow, `on: push: branches: [probe]` only (a workflow file can be dispatched through the API only from the default branch, so the probe is triggered by pushing the dedicated `probe` branch; pushes to `probe` do not trigger required.yml, which runs on push/pull_request to main and workflow_dispatch). Each probe runs only the install steps (LLVM, Wasmtime, toolchain validation), about 1-4 macOS minutes. Maximum 4 probe dispatches in total, total hosted spend capped at $5 (listed rate $0.062 per started macOS minute, a listed rate and not a bill), Actions enabled only per dispatch and disabled and read back right after, no rerun of the same candidate (each retry is a new commit on `probe`), every candidate rights-scanned with `checks/check-rights.sh --history` on the exact payload before it is pushed, the probe branch carries exactly one added file.
   - Main protection: main is never changed by a probe iteration; required.yml, checks/ci-workflow.sh and G5 binding fields stay untouched until a probe passes; pushing `probe` never pushes main or tags.
   - Stop condition: if probes keep failing after 4, stop and bring the owner the option to defer FND-05/FND-06 (they stay Pending until then). No fifth probe without a new owner yes.
   - Conditional grant: the owner's "approve" also covers the ONE full-lane evidence dispatch, but only after (a) a probe passes, (b) the fix is ported to required.yml and the G5 re-binding is made, each as a separate recorded step with its own commit, and (c) the full-lane candidate is rights-scanned and frozen. This record does not itself amend G5 or the runtime windows record, and it does not reopen the consumed hosted window of run 46765782584.
   - Variant ladder for probe iterations (recorded here, implemented in the probe.yml header comment): A (first dispatch) local tap created with `brew tap-new --no-git xkq/local`, formula copied to the tap's Formula directory, fully qualified name `xkq/local/llvm@21` for both `brew --cache --force-bottle` and `brew install --force-bottle`; B `brew extract` of the pinned formula into the local tap (needs a homebrew/core clone, which is not present in API mode; expected to cost minutes and may need an environment change, unproven whether any route exists without Homebrew developer mode, so it is a last resort); C git-initialised local tap (`brew tap-new xkq/local`, then commit the formula into the tap with a throwaway identity) with the same fully qualified name, to try if A fails because the tap must be a git repository. The bottle always comes from the pinned GHCR blob sha256 63d776e3c1865f647b9c3df8dba8ef2ab024f6f045a07b7f1cdf5af6e0d0e9c3 placed at the path `brew --cache --force-bottle` reports.
   - Correction note (short): see step 3; the run 46765782584 bottle download did not occur as previously documented.
   - Gates left open: G6-G11 untouched, FND-05 and FND-06 stay Pending.

3. Corrections, each an `Edit` of the exact sentence, wording to say what the log shows and nothing more: "The formula SHA-256 check printed `llvm@21.rb: OK` at 23:01:59.53; 0.87 s later Homebrew printed `Invalid tap name: '/users'` and the step exited 1. No bottle checksum line appeared and 0.87 s is too short for the bottle download, so the bottle was not reached. The step runs without xtrace, so the failing command is not named in the log; `brew --cache --force-bottle` with a path argument is the most likely, `brew install --force-bottle --formula` with a path is possible, neither is confirmed. The likely mechanism (Homebrew reading the absolute path, whose first component is `/Users`, as a tap-qualified name) is likely and unreproduced."
   - 04-CI-REVIEW.md: rewrite the "Failing step:" paragraph (remove "bottle download and its SHA-256 check passed" and the claim that `brew install` was the printing command) and defect class 2 (say a formula given as a file path was rejected by Homebrew, command unconfirmed). Add a one-line "Correction (quick 261201-pgn)" pointing to docs/decisions/phase4-hosted-probe-2026-12-01.md. Update the Next step paragraph minimally to mention the probe track (do not alter the `--authority-check` expectation text).
   - 04-RUNTIME.md "Hosted run result" bullet and docs/decisions/phase4-runtime-windows.md "Hosted window result" bullet: replace "from `brew install --force-bottle --formula`" with the corrected wording above (shortened). Do not touch any binding or status field in phase4-runtime-windows.md other than that sentence.
   - STATE.md hosted-run bullet: append the correction sentence and a pointer to the probe decision record; do not add the quick-task table row yet (done in Task 3 once the commit hash exists).
   - 261201-p2g-SUMMARY.md: add a "Correction" section: the "Homebrew mechanism" statement stays, and the bottle-download claim in the p2g PLAN and the earlier docs was wrong; see 261201-pgn.

4. After the edits, `grep -rniE "bottle download|download and its|bottle.*(checksum|sha-?256).*passed" docs .planning/STATE.md .planning/phases/04-headless-runner-and-installed-artifact-proof` must return only lines that state the correction (negations), and the p2g PLAN.md (historical) may still match; leave it. Do not edit required.yml, checks/ci-workflow.sh or docs/decisions/G5-hosting.md.

5. Commit on main (stage only the files listed): message `docs(quick-261201-pgn): record hosted probe track and correct the run 46765782584 bottle claim` plus the Co-Authored-By trailer. Do not use `git add -A`.
  </action>
  <verify>
    <automated>/bin/bash -c 'set -eu; cd /Users/jon/projects/superfriendo; f=docs/decisions/phase4-hosted-probe-2026-12-01.md; test -f "$f"; grep -Fq "owner_reply: approve" "$f"; grep -Fq "max_probe_dispatches: 4" "$f"; grep -Fq "spend_cap_usd: 5" "$f"; grep -Fq "probe_branch: probe" "$f"; ! grep -rnE "bottle download and its|download and its SHA" docs .planning/STATE.md .planning/phases/04-headless-runner-and-installed-artifact-proof; git diff --quiet HEAD~1 HEAD -- .github/workflows/required.yml checks/ci-workflow.sh docs/decisions/G5-hosting.md; git status --porcelain | wc -l | grep -qx 0; git log -1 --format=%B | grep -Fq "Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>"'</automated>
  </verify>
  <done>Decision record exists with all required header keys and terms; the five docs state what the log shows; required.yml, ci-workflow.sh and G5-hosting.md unchanged by the commit; main committed and clean.</done>
</task>

<task type="auto">
  <name>Task 2: Local branch `probe` with the unbound probe workflow (not pushed)</name>
  <files>.github/workflows/probe.yml</files>
  <action>
Precondition: Task 1 committed, `git status --porcelain` empty, current branch main.

Create the branch from main with `git switch -c probe` and add exactly one file, `.github/workflows/probe.yml`, written with the Write tool. Source for every copied step is `.github/workflows/required.yml` as read at HEAD; copy bytes exactly where the instruction says verbatim.

Structure of probe.yml, top to bottom:
- Header comment block (shell-style `#` lines): purpose (install-steps-only probe, unbound to G5, not evidence, never the required lane); trigger rationale (a workflow file can be dispatched through the API only from the default branch, so this runs on push to the `probe` branch only); the variant ladder A/B/C exactly as in docs/decisions/phase4-hosted-probe-2026-12-01.md with A implemented here and B and C described as the next edits if A fails; a note that the probe never uploads artifacts, uses no secrets, and each iteration is a new commit (no reruns); max 4 dispatches and the $5 cap, citing the decision record path.
- `name: Superfriendo install probe`.
- `on:` with only `push:` and `branches: [probe]`. No workflow_dispatch, no pull_request.
- `permissions:` with `contents: read`.
- `concurrency:` group `probe-${{ github.ref }}`, `cancel-in-progress: false`. (Only `github` context is used at this level.)
- One job `probe`, name `Install-steps probe`, `runs-on: macos-15`, `timeout-minutes: 20`, job-level `env` with only `PURITY_LLVM: /opt/homebrew/opt/llvm@21/bin` (a literal; do not use the `runner` context at job level, that was the 422 defect).
- Step 1, name `Export runner temp paths for later steps`: the same body as required.yml (WASMTIME, CI_EVIDENCE_DIR, CI_ENV_REPORT lines, same `# shellcheck disable=SC2129` comment) plus one added line writing `PROBE_START=$(date +%s)` to `$GITHUB_ENV`.
- Step 2: the same pinned checkout action line (`actions/checkout@3d3c42e5aac5ba805825da76410c181273ba90b1`) with `persist-credentials: false`, `fetch-depth: 1`, `lfs: false`, `submodules: false` (scripts/ci-environment.sh needs only the working tree; if it needs history, use 0).
- Step 3, name `Install the pinned LLVM 21 bottle (variant A: local tap)`, `timeout-minutes: 10`, same three HOMEBREW_NO_* env vars as required.yml. Body: identical to required.yml lines 44-62 (set -eu; zstd present check; llvm@21 absent check; 4 GiB free check; formula curl with the same pinned raw.githubusercontent URL; formula SHA-256 check), but name the downloaded file variable `formula_src` and print `PROBE: t=<seconds since PROBE_START> formula ok`. Then the same anonymous ghcr pull-token step (required.yml lines 63-67). Then the local-tap block: run `brew tap-new --no-git xkq/local`; `tap_dir=$(brew --repository xkq/local)`; `mkdir -p "$tap_dir/Formula"`; copy `formula_src` to `"$tap_dir/Formula/llvm@21.rb"`; set `formula_ref=xkq/local/llvm@21`; `bottle_cache=$(brew --cache --force-bottle "$formula_ref")`; echo `PROBE: tap_dir`, `PROBE: bottle_cache` and a timestamp line before and after each of these Homebrew commands so a failing command is named by the log (add `set -x` immediately before the tap block and `set +x` after the install so xtrace identifies the failing command; make sure no secret is in scope at that point: the Authorization header variable holds only an anonymous public token, and still `unset pull_header` immediately after the bottle curl and keep xtrace off around that curl). Then the pinned blob curl and its SHA-256 check exactly as required.yml lines 69-75 with the same blob digest 63d776e3c1865f647b9c3df8dba8ef2ab024f6f045a07b7f1cdf5af6e0d0e9c3, then `brew install --force-bottle --formula "$formula_ref"`, then the 4 GiB installed-size check on `/opt/homebrew/Cellar/llvm@21/21.1.8` exactly as required.yml lines 77-81, then a final `PROBE:` elapsed line.
- Step 4: `Install the pinned Wasmtime release`, copied verbatim from required.yml lines 83-102.
- Step 5: `Validate the host toolchain`, copied verbatim (`run: /bin/bash scripts/ci-environment.sh --check`).
- Step 6, name `Probe diagnostics`, `if: always()`: `set +e`; print `brew --version`, `sw_vers`, `brew list --versions llvm@21 zstd`, `ls "$(brew --cellar)"`, `"$PURITY_LLVM/clang" --version` (tolerate absence), `df -h`, `brew tap`, `ls -la "$(brew --repository xkq/local)/Formula"` (tolerate absence), and `PROBE: total elapsed <now - PROBE_START>s`. Every command guarded with `|| true`-style tolerance so the step never masks the earlier failure; also print `PROBE: variant=A`.
- No artifact upload, no secrets, no `GITHUB_TOKEN` use beyond the default read-only contents permission, no lane step.

Quality gates for the file: `actionlint -no-color .github/workflows/probe.yml` exits 0 (shellcheck is on PATH so actionlint will lint the run scripts; fix findings rather than suppress; add `# shellcheck disable=SCxxxx` only where unavoidable and give the reason in the same comment, for instance SC2129 as in required.yml). Keep the YAML free of the literals `v1`, `placeholder`, `for now` and similar scope-reduction words (claim-lint style discipline). Confirm flag spellings offline only: `HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_ANALYTICS=1 brew help tap-new` and `brew help --cache` (or `brew --cache --help`); if `--no-git` or `--force-bottle` is not an accepted flag on the local Homebrew, adjust the variant text and report it in the SUMMARY. Do not run any brew command that installs, taps, updates or downloads.

Commit on branch probe (stage only that one file): `ci(quick-261201-pgn): add unbound install-only probe workflow (variant A: local tap)` plus the Co-Authored-By trailer. Then `git switch main`. Do NOT push, do not set an upstream.
  </action>
  <verify>
    <automated>/bin/bash -c 'set -eu; cd /Users/jon/projects/superfriendo; actionlint -no-color .github/workflows/probe.yml; actionlint -no-color .github/workflows/required.yml; test "$(git rev-parse --abbrev-ref HEAD)" = main; git diff --stat main...probe | tee /dev/stderr | grep -c "probe.yml" | grep -qx 1; test "$(git diff --name-only main...probe | wc -l | tr -d " ")" = 1; test "$(git rev-list --count main..probe)" = 1; git show probe:.github/workflows/probe.yml | grep -Fq "branches: [probe]"; ! git show probe:.github/workflows/probe.yml | grep -qE "workflow_dispatch|pull_request|secrets\\."; git show probe:.github/workflows/probe.yml | grep -Fq "persist-credentials: false"; git status --porcelain | wc -l | grep -qx 0; ! git branch -r | grep -q "origin/probe"'</automated>
  </verify>
  <done>Branch `probe` is one commit ahead of main, adds only probe.yml, lints clean, never pushed; checked-out branch is main and clean.</done>
</task>

<task type="auto">
  <name>Task 3: Local verification, rights scans, SUMMARY and STATE row (no network)</name>
  <files>.planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-SUMMARY.md, .planning/STATE.md</files>
  <action>
On main, run and record exit codes: `actionlint -no-color .github/workflows/required.yml`; `/bin/bash checks/claim-lint.sh`; `/bin/bash checks/inventory-lint.sh`; `XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest`; `/bin/bash checks/check-rights.sh --history`. Use each script's own documented invocation (read its usage line first; if claim-lint or inventory-lint take no flags, run them bare). These are static checks only; do not run scripts/check.sh.

Rights scan of the probe candidate: `git switch probe`, run `/bin/bash checks/check-rights.sh --history`, `git switch main`. Confirm the pair `git diff --stat main...probe` (only probe.yml) and `git rev-list --count main..probe` equal 1. If any check fails, fix the cause (never weaken a check), amend the docs commit on main or the probe commit on probe as appropriate, and re-run.

Write 261201-pgn-SUMMARY.md (frontmatter in the style of 261201-p2g-SUMMARY.md: phase quick-261201-pgn, plan 01, status complete, requirements [FND-05, FND-06], commits list): what was recorded, the corrected claim, the probe branch hash, the exit codes above, the confirmed brew flag spellings, the variant ladder pointer, and the explicit non-actions (no push, no Actions enable, no dispatch, FND-05/06 still Pending). Add to STATE.md the quick-task table row `261201-pgn | Hosted probe track: decision record, bottle-claim correction, local probe branch (unpushed) | 2026-12-01 | <docs commit hash> | [261201-pgn-hosted-probe-track-decision-record-and-l](./quick/261201-pgn-hosted-probe-track-decision-record-and-l/)`, update `last_activity` and `last_activity_desc` frontmatter lines and the "Last activity" line in the same style as the p2g entries, and note that the next step is the owner-gated push of branch `probe` (Actions enabled per dispatch only). Commit SUMMARY and STATE on main with message `docs(quick-261201-pgn): add summary and quick task row` plus the trailer. Re-run `/bin/bash checks/claim-lint.sh` and `/bin/bash checks/inventory-lint.sh` after the commit. Finish on main with `git status --porcelain` empty, `git branch -r` still showing no origin/probe, and `gh api repos/szTheory/xkq/actions/permissions --jq .enabled` unneeded (do not call; no GitHub interaction in this task).
  </action>
  <verify>
    <automated>/bin/bash -c 'set -eu; cd /Users/jon/projects/superfriendo; actionlint -no-color .github/workflows/required.yml; /bin/bash checks/claim-lint.sh; /bin/bash checks/inventory-lint.sh; XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest; /bin/bash checks/check-rights.sh --history; test "$(git rev-parse --abbrev-ref HEAD)" = main; test -z "$(git status --porcelain)"; test "$(git rev-list --count main..probe)" = 1; test "$(git diff --name-only main...probe)" = ".github/workflows/probe.yml"; test -f .planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-SUMMARY.md; git log -1 --format=%B | grep -Fq "Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>"'</automated>
  </verify>
  <done>All static checks exit 0 on main; check-rights --history is clean on main and the probe tip (probe tip scan recorded in the SUMMARY); SUMMARY and STATE row committed; main clean; probe unpushed.</done>
</task>

</tasks>

<threat_model>
## Trust Boundaries

| Boundary | Description |
|----------|-------------|
| local repo -> private GitHub repo | the probe branch will later be pushed; its content becomes public to the repo's collaborators and CI |
| probe runner -> ghcr.io / raw.githubusercontent.com / github.com releases | untrusted downloads, pinned by SHA-256 |

## STRIDE Threat Register

| Threat ID | Category | Component | Severity | Disposition | Mitigation Plan |
|-----------|----------|-----------|----------|-------------|-----------------|
| T-pgn-01 | Tampering | probe.yml downloads (formula, bottle, Wasmtime) | high | mitigate | every download keeps its pinned SHA-256 check before use; formula checked before it is copied into the tap; bottle checked before `brew install` |
| T-pgn-02 | Information disclosure | xtrace and diagnostics output in a public log | medium | mitigate | xtrace enabled only around brew commands where only an anonymous public GHCR token exists, turned off around the bottle curl, token unset immediately; no secrets, no artifact upload; `persist-credentials: false` |
| T-pgn-03 | Elevation of privilege | workflow permissions and triggers | medium | mitigate | `permissions: contents: read`; trigger limited to push on branch `probe`; no pull_request or workflow_dispatch; required.yml unaffected |
| T-pgn-04 | Repudiation / Denial (cost) | uncontrolled probe pushes | medium | mitigate | decision record caps 4 dispatches and $5, Actions enabled per dispatch only and read back disabled; no rerun of the same candidate |
| T-pgn-05 | Information disclosure | commercial ROMs or private data in pushed history | high | mitigate | `checks/check-rights.sh --history` on main and on the probe tip before any push (executed in Task 3) |
| T-pgn-SC | Tampering | npm/pip/cargo installs | high | accept | no package-manager install tasks in this plan; the only Homebrew action is the pinned LLVM bottle already audited in G5-notice-review.md |
</threat_model>

<verification>
Task verify commands pass in order. Final state: main clean at the summary commit; local branch `probe` one commit ahead of the docs commit with only probe.yml; no remote `probe`; Actions and runs on szTheory/xkq unchanged (no GitHub interaction beyond the read-only log read).
</verification>

<success_criteria>
- Decision record and corrections committed on main; no doc still claims the bottle download or checksum passed in run 46765782584.
- `probe` branch ready locally for the owner-gated first dispatch (variant A), B and C documented for later iterations.
- All static checks green; nothing pushed, enabled or dispatched; required.yml, checks/ci-workflow.sh and G5-hosting.md untouched.
</success_criteria>

<output>
Create `.planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-SUMMARY.md` when done
</output>
