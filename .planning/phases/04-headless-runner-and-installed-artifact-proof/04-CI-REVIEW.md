# Phase 4 hosted CI review

**Status:** six hosted runs exist: three required dispatches and three probes. Run 46765782584 (window 1) failed at the LLVM install step. Run 46772683523 (window 2, candidate `0866d9e253dc`) failed at the installed-size check of the LLVM step. Run 46786464626 (window 3, candidate `fe75ff4a1ff2`) PASSED the required lane (42/42 required, 42 controls, 73 s) and then FAILED in the evidence collector, so the hosted evidence is incomplete by this repo's own checker (`ci.evidence.source-tree`). Probe runs: 46769712830 failed, 46769920283 passed, 46785815957 passed. Window 3 is consumed. FND-05 and FND-06 remain open. A replacement candidate with a collector fix is prepared locally as window 4 and is NOT approved; nothing has been pushed, Actions is disabled and no dispatch has occurred.

## Local policy evidence

`/bin/bash checks/ci-workflow.sh --selftest` passes its synthetic workflow,
authority and evidence controls. The amended workflow file has SHA-256
`0a4d8df5d2f5ca06953d19852acbca7805644c2fc639be584f10d383e0452f12`. The
canonical command named by that workflow is
`/bin/bash scripts/check.sh --lane required --require-clean`.

The 2026-12-01 G5 amendment (`docs/decisions/G5-hosting.md`) raised the enforced
hosted step cap to 10 minutes and the job cap to 25 minutes (the seventh amendment of 2026-12-03 raised them again, to 20 and 35 minutes). The 150-second idle
and 240-second loaded targets are unchanged and are a reported verdict, not an
enforced kill. In the authority record, `source_commit` and `source_tree_sha256`
name the PARENT P (`28704d0152ca63a39d2b3994d28c32bcc6214358`, the commit that contains the evidence-collector fixes and the checker) of the replacement evidence
candidate. The candidate H is the child docs-only commit that contains the fourth
amendment and the window 4 record (prepared, not approved); it is never named in a tracked file. H is bound to the run by
`git rev-parse HEAD` at evidence time and an ignored
`build/evidence/phase4-hosted-<H12>/approval.tsv` (H12 being H's first 12
characters). The earlier candidates `33df4c665f92` (rejected at parse, no run),
`0d373547c6ac` (run 46765782584, failed at install) and `0866d9e253dc` (run
46772683523, failed at the installed-size check) are history. The hosted tree is
NOT identical to the locally qualified `5278d4bd54dc` tree; the checked delta is
limited to docs, workflow changes and the CI checker (see G5). Window 1 was consumed
by run 46765782584 (see "Hosted run result" below); window 2 was consumed by
run 46772683523 (see "Hosted run result 2" below). The private repository
`szTheory/xkq` has Actions disabled and 6 runs in total at the time of writing.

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

### Install fix and evidence candidate (quick 261201-pno)

The probe track is done: probe 1 (run 46769712830) failed with `Refusing to load
formula xkq/local/llvm@21 from untrusted tap xkq/local`; probe 2 (run
46769920283) passed every install step, the Wasmtime step and the host toolchain
validation. The install step in `required.yml` now uses that trusted local tap on
the fully qualified reference, and its installed-size ceiling is measured on the
real Cellar directory and fails closed (probe 2 showed the old path measured
nothing). See the second amendment in `docs/decisions/G5-hosting.md`.

The whole required lane remains unproven on the hosted runner. Differences the
lane will meet and that have not been exercised: cmake 4.5.1 (local 4.4.3), Apple
clang 17.0.0 (local 21) and Node v22. A local pass of the checker does not predict
a hosted pass, and nothing here claims the lane will pass.

### Next step

Window 3 is consumed (run 46786464626: lane PASS, evidence collector failed, evidence
incomplete). Window 4 (the evidence-collector fixes) is PREPARED and NOT APPROVED, and
no probe is prepared. `/bin/bash checks/ci-workflow.sh --authority-check` REFUSES at
the candidate with `authority.runtime-window-not-approved` (latest window record
`decision=prepared-not-approved`); that refusal is the machine-visible not-approved
state, and it also refuses a consumed latest window with
`authority.runtime-window-consumed`. Any hosted step needs a new exact owner decision
first, then one docs-only child commit A2 that records it. Closing FND-05/FND-06 on the
current artifact would be a separate owner disposition and is not recorded. The runbook
below is ready and unexecuted.

## Hosted run result 2 (run 46772683523, 2026-12-01)

| Field | Value |
|-------|-------|
| Run id / attempt | 46772683523 / 1 |
| Candidate H | `0866d9e253dc4defac6c94abe9123ce255b1f389` |
| Parent P | `dd105cb21f2d4206a484548b31e2618aa53be949` |
| window_sequence | 2 |
| Event | `workflow_dispatch` |
| Runner | macos-15, ARM64 |
| Conclusion | failure |

Per-step timings from the job API (UTC; job 23:45:01 to 23:45:33, about 32 s):

| Step | Result | Window | Duration |
|------|--------|--------|----------|
| Set up job | success | 23:45:01-23:45:02 | about 1 s |
| Export runner temp paths for later steps | success | 23:45:02 | 0 s |
| Check out full history without persisted credentials | success | 23:45:02-23:45:04 | 2 s |
| Install the pinned LLVM 21 bottle | failure | 23:45:04-23:45:28 | 24 s |
| Install the pinned Wasmtime release | skipped | 23:45:28 | 0 s |
| Validate the host toolchain | skipped | 23:45:28 | 0 s |
| Run the required lane once | skipped | 23:45:28 | 0 s |
| Collect required evidence | success | 23:45:28 | 0 s |
| Retain required evidence | success | 23:45:28-23:45:29 | 1 s |
| Post Check out full history without persisted credentials | success | 23:45:29-23:45:30 | 1 s |
| Complete job | success | 23:45:30-23:45:31 | 1 s |

Failing step: `Install the pinned LLVM 21 bottle` exited 2 with `ENV: pinned LLVM
installation exceeds 4 GiB`. It did so AFTER the tap, trust, cache query, bottle
check and `brew install` had succeeded (Homebrew printed that `xkq/local/llvm@21`
was installed but not linked because llvm@18 is already installed).

Root cause, verified read-only on the local machine: `du -skL
/opt/homebrew/Cellar/llvm@21` reports 5,221,488 KB because the dereference flag
follows symlinks and counts files repeatedly, while `du -sk` without it reports
1,598,436 KB (about 1.5 GiB of real disk usage). The ceiling is 4,194,304 KB
(4 GiB). The ceiling's intent is installed disk usage, so the correct measurement
is the one without the dereference flag.

Why it was not seen earlier: the original step (before commit dd105cb) measured
the nonexistent versioned directory under the Cellar, so the check measured nothing
and passed fail-open. dd105cb fixed the path and made the check fail closed but
kept the dereference flag, which inflated the number past the ceiling.

No hosted lane wall time was measured: the step `Run the required lane once` was
skipped, so the 150-second idle and 240-second loaded targets have neither a pass
nor a miss at hosted scale.

The hosted tree was H (the candidate), not the locally qualified `5278d4bd54dc`
tree. Cost: about $0.06 for this run (one started macOS minute at the listed
$0.062; the job took about 32 s) and about $0.25 across four runs, an estimate and
not a bill. Actions read back `false` and the repository runs total is 4. Window 2
is consumed (`hosted_consumed=yes`) and there is no rerun.

Process lesson: the install-only probes stopped one step short of the real path. A
probe must exercise every step up to and including the lane before an evidence
window is spent; a size check that only runs after a successful install is a step
the probe skipped. This is a fourth hosted-only defect class on record (after the
HTTP 422 parse rejection, the install path error and the untrusted tap): a
measurement that no local static check could see. Nothing here states or implies
that the lane would pass.

## Hosted run result 3 (run 46786464626, 2026-12-02)

| Field | Value |
|-------|-------|
| Run id / attempt | 46786464626 / 1 |
| Candidate | `fe75ff4a1ff2bcfbe3179f3c0e027de49a777018` |
| window_sequence | 3 |
| Event | `workflow_dispatch` |
| Runner | macos-15, ARM64, 5 CPUs |
| Conclusion | failure |

Per-step timings from the job API (UTC; job 01:20:53 to 01:22:37, 104 s):

| Step | Result | Window | Duration |
|------|--------|--------|----------|
| Set up job | success | 01:20:53-01:20:54 | about 1 s |
| Export runner temp paths for later steps | success | 01:20:54 | 0 s |
| Check out full history without persisted credentials | success | 01:20:54-01:20:56 | 2 s |
| Install the pinned LLVM 21 bottle | success | 01:20:56-01:21:17 | 21 s |
| Install the pinned Wasmtime release | success | 01:21:17-01:21:18 | 1 s |
| Validate the host toolchain | success | 01:21:18-01:21:19 | 1 s |
| Run the required lane once | success | 01:21:19-01:22:32 | 73 s |
| Collect required evidence | failure | 01:22:32 | under 1 s |
| Retain required evidence | success | 01:22:32-01:22:34 | 2 s |
| Post Check out full history without persisted credentials | success | 01:22:34 | 0 s |
| Complete job | success | 01:22:34 | 0 s |

The lane. `Run the required lane once` succeeded in 73 s with `CHECK RESULT: PASS (42/42 required, 42 controls, lane=required) run=20261202T012119Z-1866`. The retained `results.tsv` has 42 PASS rows and the `RUN-COMPLETE required=42 passed=42` line. Slowest rows: check-rights 36 s, checker-selftest 21 s, core-tests 18 s, poison-differential 16 s, core-mutants 14 s. The 73 s is one measurement on a 5-CPU hosted runner under the lane's own load, reported against the 150-second idle and 240-second loaded targets (reported, not enforced). It is a single sample, not a distribution; no stability or trend is claimed.

The failure. `Collect required evidence` failed in under 1 s with `cp: .../ci-required-evidence/environment.tsv and .../ci-required-evidence/environment.tsv are identical (not copied)` and then `FAIL-REASON: ci.evidence.copy-environment`. The upload step still ran (`if: always()`) and retained `ci-required-evidence-46786464626-1`.

Root cause 1 (self-copy). `CI_ENV_REPORT` is `$RUNNER_TEMP/ci-required-evidence/environment.tsv`, which lies inside `CI_EVIDENCE_DIR`, the collector's `$target`. The unconditional copy of that file onto `$target/environment.tsv` copies a file onto itself, and `cp` exits non-zero.

Root cause 2 (identity at the wrong place). The real layout is `build/check/<RUN_ID>/{results.tsv,timing.txt,reconcile.txt,logs/}` plus `build/check/work/`, and `checks/identity-validate.sh` writes `run-identity.txt` at OUT, the parent of CHECK_OUT, that is `build/check/run-identity.txt` (`OUT=$(dirname "$CHECK_OUT")`, `REC="$OUT/run-identity.txt"`). The collector read only `<run_dir>/run-identity.txt`, a location nothing writes, so the artifact has no `required/run-identity.txt` and its manifest says `source_tree_sha256=missing`. Neither defect was reachable by earlier runs: the environment report did not exist until the lane had run, and the identity is written only by a passing identity row.

Evidence check on a copy of the downloaded artifact (reproduced locally, exit 1): `FAIL-REASON: ci.evidence.source-tree`. By this repo's own checker the hosted evidence is incomplete, so FND-05 and FND-06 cannot close on it.

Disposition. The underlying hosted lane result is a PASS. Closing the requirements on the current artifact would be an owner disposition, which is NOT recorded here. The artifact cannot be repaired after the fact: the identity record was never retained and fabricating it is not acceptable.

Cost: about $0.12 for this run (104 s is two started minutes at the listed $0.062) and about $0.45 across six runs, an estimate and not a bill. Actions read back `false` and the repository runs total is 6. Window 3 is consumed and there is no rerun.

Process lesson. The lane probe exercised every step up to and including the lane but not the evidence collection and the evidence check, so a fifth hosted-only defect class is on record: the evidence path was never run against a layout produced by the real runner. A collector fix must be proven against the real file layout (a scratch-inventory `scripts/check.sh --inventory ... --out ...` run) and by running the collector then the checker on it before any evidence window, and the hosted artifact's `--evidence-check` must pass before any requirement closes. Nothing here says the next run will pass.

## Hosted run result 4 (run 46794378889, 2026-12-02)

| Field | Value |
|-------|-------|
| Run / event / conclusion | 46794378889 / workflow_dispatch / success (attempt 1) |
| Commit | b614af9b71dd5e1cec917a47ab34ae6b4b225d3a (approval child A2 of H b794c25cc106; workflow and checker byte-identical to P) |
| Required lane | 42/42 rows and controls, 61 s (single sample, 5-CPU macos-15; 150 s idle and 240 s loaded targets met, reported not enforced) |
| Evidence check | `--evidence-check` PASSED: "retained required evidence is complete (42 rows, all controls passed)" |
| Step durations | setup 2s, checkout 2s, LLVM install 15s, Wasmtime 1s, toolchain 1s, lane 61s, collect 0s, retain 1s; job 1m26s |
| Extra run | Enabling Actions started push run 46794379679 on the same commit (success, 92 s job). Not a rerun dispatch; the repo has 8 runs, about $0.65 of the $5 cap |
| Tree | The hosted run executed tree A2, not the locally qualified 5278d4bd54dc tree (delta in G5) |

Low-risk saving candidates (none applied): the push trigger duplicates the dispatch
when Actions is enabled; the LLVM install is 15 s of an 86 s job.
FND-05 and FND-06 are closed on this complete artifact.

## Hosted-run RUNBOOK (one run, never rerun)

Performed by the orchestrator only after this plan's commit H and the owner-approval child commit A2 exist (window 4 is PREPARED and NOT APPROVED), only with
the owner's approved words recorded in G5 and the window record, with `gh`
authenticated locally against `szTheory/xkq`. H below means `git rev-parse HEAD`
at that moment and H12 its first 12 characters. Nothing here has been executed.

R0 Preflight (read-only): first `actionlint -no-color .github/workflows/required.yml` must exit 0 before any push and before any further preflight step; then `git status --porcelain` is empty; `XKQ_REQUIRE_ACTIONLINT=1 /bin/bash checks/ci-workflow.sh --selftest` (a missing actionlint is a hard failure); `/bin/bash checks/ci-workflow.sh --authority-check` passes fully (G5, window fields, delta), which requires the owner-approval child commit A2 (a refusal with `authority.runtime-window-not-approved` means STOP and ask the owner) and the ignored approval record for A2 reading `owner_approval=approved`; the required inventory still has 42 rows; `gh api repos/szTheory/xkq/actions/permissions --jq .enabled` prints `false`; `gh api repos/szTheory/xkq/actions/runs --jq .total_count` is read and recorded as the pre-dispatch total (6 is expected: three required runs and three probe runs). Any other value, or any mismatch above, stops the runbook until explained. The remote `main` and `probe` tips are read with read-only `gh api` GETs and recorded (do not assume them); the next push is a fast-forward of `main` from the recorded tip.

R1 Rights scan on the exact payload: `/bin/bash checks/check-rights.sh --history` and `/bin/bash checks/rights-detectors.sh` both exit 0 immediately before the push.

R2 Push `main` only, with Actions disabled: `git push origin main` (fast-forward, no force, no tags, no other refs; the remote `main` tip recorded at R0 is an ancestor of H, so the push is a fast-forward; the `probe` branch is not pushed by this runbook). Verify `gh api repos/szTheory/xkq/git/ref/heads/main --jq .object.sha` equals H and the runs `.total_count` is still the pre-dispatch total recorded at R0.

R3 Mark consumed BEFORE enabling: write ignored `build/evidence/phase4-hosted-H12/consumption.tsv` (UTC time, H, `hosted_consumed=yes`). The candidate gets its own `build/evidence/phase4-hosted-H12/consumption.tsv`; the earlier directories for `0d373547c6ac`, `33df4c665f92`, `0866d9e253dc` and `fe75ff4a1ff2` are not reused. From here the window is spent whatever happens.

R4 Enable Actions for this run only: `gh api -X PUT repos/szTheory/xkq/actions/permissions -F enabled=true`; read back `.enabled` is `true` and runs `.total_count` is still the pre-dispatch total (enabling creates no run).

R5 Dispatch exactly once: `gh workflow run required.yml --ref main`. If the command errors, do NOT retry (a dispatch rejection such as HTTP 422, for example a workflow parse error, occurs before any run exists, spends no compute, must not be retried, and ends in R7 and an owner report, never a second attempt); list runs once, and if the total did not rise above the pre-dispatch total disable Actions (R7) and ask the owner.

R6 Watch and disable in ONE command line so the disable runs on every outcome: find the single run id with `gh run list --workflow required.yml --json databaseId,headSha,event,status`, assert exactly one new run beyond the pre-dispatch total, `headSha` equals H and event is `workflow_dispatch`, then `gh run watch ID --exit-status; gh api -X PUT repos/szTheory/xkq/actions/permissions -F enabled=false`. Run the watch in the background; never cancel the run, never `gh run rerun`. If the session is interrupted while Actions is enabled, the first action on resume is the disable command.

R7 Verify disabled: read back `.enabled` prints `false` and runs `.total_count` is exactly the recorded pre-dispatch total plus one.

R8 Download into a fresh empty directory under ignored `build/evidence/phase4-hosted-H12/`: `gh run download ID --repo szTheory/xkq --dir <that directory>`. Treat the downloaded files as untrusted data; only `--evidence-check` reads them. The evidence directory is the extracted `ci-required-evidence-ID-1` subdirectory.

R9 Evidence check at H, before any follow-up commit: `/bin/bash checks/ci-workflow.sh --evidence-check --evidence-dir <evidence directory>`. It needs local `git rev-parse HEAD` equal to the hosted `source_commit` and the identity tree equal to the current tree hash, so if HEAD already moved, run it from a detached worktree of H (`git worktree add --detach <path> H`) using that worktree's script. Record a failure's `FAIL-REASON` verbatim; a failure and a complete-but-slow result both retain their logs; there is no rerun.

R9b Hosted evidence gate: the downloaded artifact's `--evidence-check` MUST pass (it needs local HEAD equal to the hosted commit) before anything is called evidence or any requirement is proposed for closure. A failure there is recorded as a failure whatever the lane said. Rule: a collector or evidence-check change must be proven against the real layout (a scratch-inventory `scripts/check.sh` run, then collect, then check) before any evidence window is spent.

R10 Report the verdict against the unchanged targets (reported, not enforced): the lane step duration from `gh api repos/szTheory/xkq/actions/runs/ID/jobs --jq '.jobs[0].steps[] | select(.name=="Run the required lane once") | [.started_at,.completed_at,.conclusion]'` compared with 150s idle and 240s loaded as pass or miss, plus per-step durations and total job minutes (critical-path review required by AGENTS.md, with low-risk saving candidates but no change made), the listed compute cost (whole minutes times $0.062, ceiling about $1.55 at the 25-minute job cap), and the explicit sentence that the hosted run executed tree H, not the locally qualified `5278d4bd54dc` tree (reference the delta list in G5).

R11 Record (docs-only commit): set `hosted_consumed=yes` in the window record, and add run id, H, event, conclusion, evidence-check result, wall-time verdict and cost to this file. FND-05 and FND-06 close only on genuine complete evidence; a complete-but-over-240s result is reported as a miss for the owner to disposition, not rounded to pass.

**Never-rerun rule:** no second dispatch, no `gh run rerun`, no push while Actions is enabled, no re-enable after R7; a further run needs a new exact owner approval and a new candidate.

Cost note: six hosted runs so far (three required runs and three probes), about $0.45 at the listed rate (an estimate, not a bill); the total hosted spend cap is $5 under the owner's `approve`. macOS-15 is about $0.062 per started minute, worst case about $1.6 (25 minutes) for the one evidence run; recurring push and pull-request triggers would add the same ceiling per trigger if Actions were left enabled.
