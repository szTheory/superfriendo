# Phase 4 hosted CI review

**Status:** no hosted run exists to review (one dispatch was rejected before a run was created). FND-05 and FND-06 remain open.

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
lines, the runner-context fix and the CI checker (see G5). No hosted run has
occurred; the private repository `szTheory/xkq` exists with Actions disabled and 0
runs.

## Critical path and limitations

There is no hosted CI critical path to measure and no low-cost duplicate setup
to assess. The local required lane passed 42/42 rows in 98.17 seconds, loaded, at
`5278d4bd54dc` (local evidence only, see [`04-RUNTIME.md`](04-RUNTIME.md)). That
local pass cannot satisfy FND-05 or FND-06.

The planned hosted job is one `macos-15` job, capped at 25 minutes, invoking the
canonical command once. Its listed compute ceiling is about $1.55 per run; enabled
push, pull-request and manual triggers can recur without a monthly cap. Keep
Actions disabled except for the single approved run. The LLVM and Wasmtime notice
review remains required before any hosted installation.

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
