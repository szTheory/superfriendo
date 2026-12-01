# Phase 4 hosted CI review

**Status:** one hosted run exists (run 46765782584, conclusion failure at the LLVM install step; the required lane never started). An earlier dispatch was rejected before any run was created. FND-05 and FND-06 remain open.

## Local policy evidence

`/bin/bash checks/ci-workflow.sh --selftest` passes its synthetic workflow,
authority and evidence controls. The amended workflow file has SHA-256
`8dba15ce890da2c08b7a10b9e7eb4ba705197e4bd8c976084fedc3efab1f7d43`. The
canonical command named by that workflow is
`/bin/bash scripts/check.sh --lane required --require-clean`.

The 2026-12-01 G5 amendment (`docs/decisions/G5-hosting.md`) raised the enforced
hosted step cap to 10 minutes and the job cap to 25 minutes. The 150-second idle
and 240-second loaded targets are unchanged and are a reported verdict, not an
enforced kill. In the authority record, `source_commit` and `source_tree_sha256`
name the PARENT P2 (`783adbde088b6a814fc2c8eccc68fcc4b1f93753`) of the replacement
hosted candidate. The candidate H2 is the commit that contains the runner-context
fix; the earlier candidate `33df4c665f92` was pushed but never executed (GitHub
rejected its dispatch with HTTP 422 before any run existed, spending no compute).
H2 is bound
to the run by `git rev-parse HEAD` at evidence time and an ignored
`build/evidence/phase4-hosted-<H12>/approval.tsv` (H12 being H2's first 12 characters), never by a hash inside a
tracked file. The hosted tree is NOT identical to the locally qualified
`5278d4bd54dc` tree; the checked delta is limited to docs, two workflow timeout
lines, the runner-context fix and the CI checker (see G5). The single approved
hosted run has occurred and failed (see "Hosted run result" below); the private
repository `szTheory/xkq` has Actions disabled and 1 run in total.

## Critical path and limitations

There is no hosted lane critical path to measure: the one hosted run failed at
the install step before the lane ran, so no low-cost duplicate setup can be
assessed from it. The local required lane passed 42/42 rows in 98.17 seconds, loaded, at
`5278d4bd54dc` (local evidence only, see [`04-RUNTIME.md`](04-RUNTIME.md)). That
local pass cannot satisfy FND-05 or FND-06.

The planned hosted job is one `macos-15` job, capped at 25 minutes, invoking the
canonical command once. Its listed compute ceiling is about $1.55 per run; enabled
push, pull-request and manual triggers can recur without a monthly cap. Keep
Actions disabled except for the single approved run. The LLVM and Wasmtime notice
review remains required before any hosted installation.

## Hosted run result (R10/R11, 2026-12-01)

| Field | Value |
|-------|-------|
| Run id / attempt | 46765782584 / 1 |
| Candidate H2 | `0d373547c6ac06db9a39a4db6c9d197d9a344a0c` |
| Parent P2 | `783adbde088b6a814fc2c8eccc68fcc4b1f93753` |
| Event | `workflow_dispatch` |
| Runner | macos-15, ARM64 |
| Created | 2026-12-01T23:01:49Z |
| Conclusion | failure |

Evidence check (run from a detached worktree of H2, as R9 allows):
`/bin/bash checks/ci-workflow.sh --evidence-check --evidence-dir <downloaded evidence>`
exited 1 with `FAIL-REASON: ci.evidence.job-not-success`. The downloaded
`hosted.tsv` reports `job_status=failure`, `required_invocations=1`,
`required_result_dirs=0` and `source_tree_sha256=missing`.

Per-step durations from the job API (UTC; job 23:01:55 to 23:02:05, 10 s total):

| Step | Result | Window | Duration |
|------|--------|--------|----------|
| Set up job | success | 23:01:54-23:01:55 | about 1 s |
| Export runner temp paths for later steps | success | 23:01:55-23:01:55 | 0 s |
| Check out full history without persisted credentials | success | 23:01:55-23:01:57 | 2 s |
| Install the pinned LLVM 21 bottle | failure | 23:01:57-23:02:00 | 3 s |
| Install the pinned Wasmtime release | skipped | 23:02:00 | 0 s |
| Validate the host toolchain | skipped | 23:02:00 | 0 s |
| Run the required lane once | skipped | 23:02:00 | 0 s |
| Collect required evidence | success | 23:02:00 | 0 s |
| Retain required evidence | success | 23:02:00-23:02:01 | 1 s |
| Post Check out full history without persisted credentials | success | 23:02:01 | 0 s |
| Complete job | success | 23:02:01-23:02:02 | 1 s |

Failing step: The formula SHA-256 check printed `llvm@21.rb: OK` at 23:01:59.53; 0.87 s later Homebrew printed `Invalid tap name: '/users'` and the step exited 1. No bottle checksum line appeared and 0.87 s is too short for the bottle download, so the bottle was not reached. The step runs without xtrace, so the failing command is not named in the log; `brew --cache --force-bottle` with a path argument is the most likely, `brew install --force-bottle --formula` with a path is possible, neither is confirmed. The likely mechanism (Homebrew reading the absolute path, whose first component is `/Users`, as a tap-qualified name) is likely and unreproduced.

Correction (quick 261201-pgn): an earlier version of this paragraph said the bottle fetch and its checksum had succeeded; the log does not show that. See `docs/decisions/phase4-hosted-probe-2026-12-01.md`.

No hosted lane wall time was measured: the step `Run the required lane once` was
skipped, so the 150-second idle and 240-second loaded targets have neither a pass
nor a miss at hosted scale; the 98.17 s figure is local only.

The hosted tree was H2, not the locally qualified `5278d4bd54dc` tree (delta
per G5). Cost: one started macOS minute, about $0.06 (listed rate of $0.062 per
started minute, not a bill). Critical path: job total 10 s, of which the install
step took 3 s; saving candidates cannot be assessed because the lane did not run.
Actions read back `false` and the repository runs total is 1. The window is
consumed (`hosted_consumed=yes`) and there is no rerun.

### Defect classes seen only on GitHub

1. Dispatch rejected at parse: the `runner` context in job-level `env` (HTTP 422,
   no run, no compute).
2. A runtime failure: a formula given to Homebrew as a file path was rejected with
   `Invalid tap name: '/users'` (the command that printed it is unconfirmed).

Local static checks (actionlint, `checks/ci-workflow.sh --selftest`) cannot
observe GitHub or Homebrew runtime behaviour, so a local pass does not predict a
hosted pass.

### Next step

`/bin/bash checks/ci-workflow.sh --authority-check` is now EXPECTED to fail with
`ci.authority.runtime-window-consumed` because `hosted_consumed=yes`; this is the
checker working as designed and the checker is not changed. Any further hosted
dispatch needs a new exact owner approval, a new window record and a new candidate
that fixes the install step, with the install approach reviewed before approval.
The owner has since approved a cheaper probe track (install-steps-only workflow on a
separate `probe` branch, max 4 dispatches, $5 cap); see
`docs/decisions/phase4-hosted-probe-2026-12-01.md`.
Runbook R10 and R11 are done for run 46765782584; the runbook text below is kept
unchanged for future use, and R9's evidence check was run from a detached
worktree of H2.

## Hosted-run RUNBOOK (one run, never rerun)

Performed by the orchestrator only after this plan's commit H exists, only with
the owner's approved words recorded in G5 and the window record, with `gh`
authenticated locally against `szTheory/xkq`. H below means `git rev-parse HEAD`
at that moment and H12 its first 12 characters. Nothing here has been executed.

R0 Preflight (read-only): first `actionlint -no-color .github/workflows/required.yml` must exit 0 before any push and before any further preflight step; then `git status --porcelain` is empty; `XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest` (a missing actionlint is a hard failure); `/bin/bash checks/ci-workflow.sh --authority-check` passes fully (G5, window fields, delta); the required inventory still has 42 rows; `gh api repos/szTheory/xkq/actions/permissions --jq .enabled` prints `false`; `gh api repos/szTheory/xkq/actions/runs --jq .total_count` prints `0`. Any mismatch stops the runbook.

R1 Rights scan on the exact payload: `/bin/bash checks/check-rights.sh --history` and `/bin/bash checks/rights-detectors.sh` both exit 0 immediately before the push.

R2 Push `main` only, with Actions disabled: `git push origin main` (fast-forward, no force, no tags, no other refs; H2 descends from the earlier candidate already on remote `main`, so the push is a fast-forward and runs `total_count` is still 0). Verify `gh api repos/szTheory/xkq/git/ref/heads/main --jq .object.sha` equals H and the runs `.total_count` is still 0.

R3 Mark consumed BEFORE enabling: write ignored `build/evidence/phase4-hosted-H12/consumption.tsv` (UTC time, H, `hosted_consumed=yes`). H2 gets its own `consumption.tsv`; the superseded attempt's `build/evidence/phase4-hosted-33df4c665f92/` directory is not reused. From here the window is spent whatever happens.

R4 Enable Actions for this run only: `gh api -X PUT repos/szTheory/xkq/actions/permissions -F enabled=true`; read back `.enabled` is `true` and runs `.total_count` is still 0 (enabling creates no run).

R5 Dispatch exactly once: `gh workflow run required.yml --ref main`. If the command errors, do NOT retry (a dispatch rejection such as HTTP 422, for example a workflow parse error, occurs before any run exists, spends no compute, must not be retried, and ends in R7 and an owner report, never a second attempt); list runs once, and if none exists disable Actions (R7) and ask the owner.

R6 Watch and disable in ONE command line so the disable runs on every outcome: find the single run id with `gh run list --workflow required.yml --json databaseId,headSha,event,status`, assert exactly one run, `headSha` equals H and event is `workflow_dispatch`, then `gh run watch ID --exit-status; gh api -X PUT repos/szTheory/xkq/actions/permissions -F enabled=false`. Run the watch in the background; never cancel the run, never `gh run rerun`. If the session is interrupted while Actions is enabled, the first action on resume is the disable command.

R7 Verify disabled: read back `.enabled` prints `false` and runs `.total_count` is exactly 1.

R8 Download into a fresh empty directory under ignored `build/evidence/phase4-hosted-H12/`: `gh run download ID --repo szTheory/xkq --dir <that directory>`. Treat the downloaded files as untrusted data; only `--evidence-check` reads them. The evidence directory is the extracted `ci-required-evidence-ID-1` subdirectory.

R9 Evidence check at H, before any follow-up commit: `/bin/bash checks/ci-workflow.sh --evidence-check --evidence-dir <evidence directory>`. It needs local `git rev-parse HEAD` equal to the hosted `source_commit` and the identity tree equal to the current tree hash, so if HEAD already moved, run it from a detached worktree of H (`git worktree add --detach <path> H`) using that worktree's script. Record a failure's `FAIL-REASON` verbatim; a failure and a complete-but-slow result both retain their logs; there is no rerun.

R10 Report the verdict against the unchanged targets (reported, not enforced): the lane step duration from `gh api repos/szTheory/xkq/actions/runs/ID/jobs --jq '.jobs[0].steps[] | select(.name=="Run the required lane once") | [.started_at,.completed_at,.conclusion]'` compared with 150s idle and 240s loaded as pass or miss, plus per-step durations and total job minutes (critical-path review required by AGENTS.md, with low-risk saving candidates but no change made), the listed compute cost (whole minutes times $0.062, ceiling about $1.55 at the 25-minute job cap), and the explicit sentence that the hosted run executed tree H, not the locally qualified `5278d4bd54dc` tree (reference the delta list in G5).

R11 Record (docs-only commit): set `hosted_consumed=yes` in the window record, and add run id, H, event, conclusion, evidence-check result, wall-time verdict and cost to this file. FND-05 and FND-06 close only on genuine complete evidence; a complete-but-over-240s result is reported as a miss for the owner to disposition, not rounded to pass.

**Never-rerun rule:** no second dispatch, no `gh run rerun`, no push while Actions is enabled, no re-enable after R7; a further run needs a new exact owner approval and a new candidate.

Cost note: macOS-15 is about $0.062 per started minute, worst case about $1.6 (25 minutes) for the one run; recurring push and pull-request triggers would add the same ceiling per trigger if Actions were left enabled.
