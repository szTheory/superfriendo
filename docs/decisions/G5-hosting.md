# G5: Private hosted CI proposal

**Status:** owner approved the exact private-hosting proposal on 2026-11-12
and the hosted lane step-cap amendment plus one hosted run on 2026-12-01 (see the
amendment section). The private repository exists with Actions disabled. One
dispatch was rejected before any run was created (see the correction section).
Six hosted runs exist. Run 46765782584 (window 1, candidate `0d373547c6ac`) failed
in the LLVM install step before the lane ran. Run 46772683523 (window 2, candidate
`0866d9e253dc`) failed at the installed-size check of the same step. Run 46786464626
(window 3, candidate `fe75ff4a1ff2`) passed the required lane (42/42 rows and 42
controls, 73 s) and then failed in the evidence collector, so the hosted evidence is
incomplete by this repo's own checker. Three probe runs ran on a separate `probe`
branch (46769712830 failed, 46769920283 passed, 46785815957 passed). Actions stays
disabled. A replacement candidate (window 4, evidence-collector fixes) is PREPARED
LOCALLY, is NOT APPROVED and has not been pushed or run (see the fourth amendment).

## Exact proposal

| Field | Proposal |
|---|---|
| Repository | `szTheory/superfriendo` (originally `szTheory/xkq`; renamed by the owner 2026-12-03, see the rename amendment) |
| Visibility | Private |
| Default branch | `main` |
| Workflow | `.github/workflows/required.yml` |
| Runner | GitHub-hosted `macos-15` (Apple Silicon arm64) |
| Workflow triggers | Push to `main`, pull request to `main`, manual `workflow_dispatch` |
| Job cap | 35 minutes (amended 2026-12-03 from 25; before that 20), one job, no matrix or cache |
| Required lane cap | 20-minute enforced step cap (amended 2026-12-03 from 10; before that 4); the 150s idle / 240s loaded targets are the reported verdict, not an enforced kill; exact required command once |
| Tool acquisition | Pinned LLVM 21 bottle (at most 1 GiB download / 4 GiB installed) and pinned Wasmtime 50.0.1 archive (at most 64 MiB download / 128 MiB installed); 4 GiB free-space precheck |
| Evidence retention | Seven days; required results, logs, environment record and run identity only |
| Actions | Checkout `3d3c42e5aac5ba805825da76410c181273ba90b1`; upload-artifact `cf430e030ddbb5b0abf93d22962f4752f3646cd9` |
| Current first source commit | Pending commit and clean-tree binding before any upload |
| Actions setting before upload | Disabled; keep disabled until the separate runtime-window approval |
| Account plan and spend ceiling | Unknown; max listed compute is about $1.55 per completed 25-minute job (amended 2026-12-01; the earlier $1.24 figure is superseded), but automatic triggers have no monthly cap |

The payload is the tracked repository tree and full Git history. Full history is
needed by `checks/check-rights.sh --history`. The existing rights scan and fixture
ledger must pass against the exact payload immediately before upload. The `.tools`
WASI SDK, build outputs, private saves, credentials and untracked local files are
not part of the repository payload. The artifact uploader retains only the small
run manifest, result table, timing/reconciliation files, row logs, environment
record and `run-identity.txt`; it excludes build products and fixture content.

Repository Actions must be disabled before source upload, and remain disabled
until the separate Phase 4 runtime-window approval. GitHub documents that disabling
Actions prevents all repository workflows from running ([repository Actions
settings](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/enabling-features-for-your-repository/managing-github-actions-settings-for-a-repository)).
After the runtime-window decision, the owner can enable Actions and authorize the
single manual dispatch. Since the committed workflow has push and pull-request
triggers, enabling it also enables future runs on those events; the recurring-spend
decision below therefore remains necessary.

The workflow has read-only `contents` permission. Checkout does not persist its
credential. It uses no owner-provided secrets or write token; the LLVM bottle
download uses a short-lived anonymous pull token for public GHCR content and does
not persist it. The workflow defines no `pull_request_target`, self-hosted runner,
release, publication, deployment, package cache or extra job.
Fork pull requests use the ordinary `pull_request` event; GitHub documents a
read-only token and no secrets for forked PR workflows. No public visibility,
project license, trademark clearance or release authority is included.

## Current runner and action evidence

The current runner-image release is
[macos-15-arm64 image 20261111.0535.1](https://github.com/actions/runner-images/releases/tag/macos-15-arm64%2F20261111.0535).
The runner-images README maps `macos-15` to arm64. Its detailed software README
currently lists image `20261104.0514.1` (the image project says README updates can
lag deployment by two to three days): Bash 3.2.57, Clang/LLVM 17.0.0, Homebrew
Clang/LLVM 18.1.8, CMake 4.4.5, Node.js 22.23.4, Homebrew 7.0.12 and zstd 1.5.7.
That published software list contains neither LLVM 21 nor Wasmtime. Their
acquisitions are pinned and fail if LLVM 21 is already present unexpectedly; the
preflight does not install or silently substitute tools.

`actions/checkout` v7.0.1 is pinned to the full commit SHA above. Its release
commit is GitHub-signed and verified, its action manifest uses Node 24, and its
license is MIT. `actions/upload-artifact` v7.0.2 is pinned to its full commit SHA;
its release commit is GitHub-signed and verified, its action manifest uses Node
24, and its license is MIT. Checkout is needed to run the source; artifact upload
is needed to retain failure evidence. Both are immutable source pins, not movable
version tags.

## LLVM 21 acquisition proposal

The runner image does not include the exact cross-compiler tools used by the
required lane. The proposed one-job acquisition uses the official Homebrew core
formula source at commit
`dd6e54abecf3241795c49082ca071e041e9dbf47` (file SHA-256
`2ba944badd13923d5403ecd413fb9e53513363c748905299ed331557b80b39ff`). It selects
LLVM 21.1.8 and the Apple Silicon macOS 15 bottle SHA-256
`63d776e3c1865f647b9c3df8dba8ef2ab024f6f045a07b7f1cdf5af6e0d0e9c3` from the
Homebrew formula metadata, fetched from its GHCR content-addressed URL. The
formula identifies the package license as Apache-2.0 with the LLVM exception and
declares `zstd` as a runtime dependency. The workflow requires the runner image's
existing zstd package and refuses to install another dependency. `--force-bottle`
prevents a source build; Homebrew automatic updates are disabled, and both formula
and bottle hashes are checked before installation.

LLVM's own license file explains that some included third-party software has
separate terms. The bottle is used only as an ephemeral CI compiler, is never
uploaded as a project artifact, and is not redistributed with the emulator. The
exact package notice inventory still needs review before an owner-authorized
installation. The size limits above are enforced ceilings; the bottle was not
downloaded here, so its actual compressed and installed sizes are unmeasured.

The workflow also downloads the official [Wasmtime 50.0.1 Apple Silicon macOS CLI
archive](https://github.com/bytecodealliance/wasmtime/releases/tag/v50.0.1) from
the immutable `v50.0.1` release. The [GitHub release API](https://api.github.com/repos/bytecodealliance/wasmtime/releases/tags/v50.0.1)
reports an asset size of 9,463,036 bytes and SHA-256
`960e5216c7ebd7e9b45e6561d15821b8b801b7d54aee28c7b91921aeb30c65c8`; the
release commit is GitHub-verified. The workflow enforces a 64 MiB download cap,
checks the digest, extracts into the ephemeral runner temp directory, and checks
the exact runtime version and 128 MiB installed-tree ceiling. It is not added to
the source tree or retained evidence. Wasmtime is Apache-2.0 with the LLVM
exception ([license](https://github.com/bytecodealliance/wasmtime/blob/main/LICENSE)).
Its bundled dependency notice inventory also needs review before an owner-
authorized installation.

## Cost and repeat behavior

GitHub currently lists standard macOS hosted compute at $0.062 per minute and
rounds each job up to the next whole minute. A job capped at 25 minutes therefore
has a maximum listed compute cost of about $1.55 per run (amended 2026-12-01; the earlier $1.24 figure for a 20-minute cap is superseded for per-run exposure) before any account-included
compute usage. The actual account plan, remaining allowance and overage settings
are not visible here. If the workflow remains enabled, every later push to
`main`, pull request to `main` and manual dispatch can start another job, each
with the same 25-minute cap. This workflow does not impose a monthly run-count or
spend cap. The owner must decide whether that recurring behavior is acceptable
and check the account's billing controls.

The one-run cap in the future runtime-window record applies to the agent's first
hosted qualification attempt. It does not silently set an account-wide monthly
budget. A failed or cancelled attempt is retained when GitHub completes the
artifact step; a missing artifact or skipped/cancelled/failed row remains a
failed evidence result. No blind rerun is permitted.

## Developer experience

Docker is not needed for local C development or the required host checks. The
canonical local path remains CMake with the host's Apple Clang and an explicit
`PURITY_LLVM` path; the separate WASI SDK remains project-local under `.tools`.
The host's Wasmtime 50.0.1 is checked by preflight and is not silently downloaded.
The workflow's temporary runtime install does not add a local dependency manager.
The required lane includes Apple/Mach-O checks, so a Linux container cannot
replace this macOS runner. Docker can remain an optional way to provision the
WASI SDK for contributors who already use containers; it adds no capability to
this required CI job.

## Amendment 2026-12-01: hosted lane step cap

**Why.** The local required lane passed 42/42 rows and controls in 98.17 seconds
at load 31 on 18 CPUs. A hosted `macos-15` runner has 3 vCPUs and is likely 2-3
times slower per core, so the earlier 4-minute enforced step cap could cancel the
single hosted window mid-lane and leave incomplete evidence. This amendment raises
the enforced cap so one run can finish with complete evidence.

**What changed.** Two timeout lines in `.github/workflows/required.yml` (job 20 to
25 minutes; the `Run the required lane once` step 4 to 10 minutes), the CI checker
`checks/ci-workflow.sh` (name-scoped step-timeout pins, controls that refuse the old
value, 11 minutes and swapped caps, a delta allowlist, and amendment record
checks), this record, the runtime-window record, and the hosted-run runbook in
the Phase 4 CI review. The per-run listed compute ceiling becomes about $1.55
(25 minutes at $0.062 per minute); recurring-trigger exposure is otherwise
unchanged.

**What did not change.** Permissions, triggers, runner, pinned action SHAs, the
LLVM (10 minute) and Wasmtime (2 minute) step caps, install steps, evidence
steps, the 42 required rows, every row timeout and every existing control.

**The 240 seconds is reported, not enforced.** The 150-second idle and 240-second
loaded targets are unchanged. They are the reported hosted verdict (pass or miss)
against the measured lane step duration. The 10-minute step cap and 25-minute job
cap are the only enforced limits; no run is killed for exceeding 240 seconds. A
complete-but-slow result is a reported miss for the owner to disposition, not a
pass.

**Repository facts.** The private repository `szTheory/xkq` was created
2026-12-01 with the locally authenticated `gh`. `main` was pushed to `szTheory/xkq`
at the earlier candidate (commit `33df4c665f920bcf1b7448045c71c5abaa664fe5`, parent
`ab01abb18b070cc1725083a7c127df4d24168930`). Actions was enabled for the run, the
dispatch was rejected (see the correction section), Actions was disabled again
(read back false), and the repository has 0 runs (`total_count` 0).

**Owner approval (verbatim).** The agent asked the owner to approve the G5
amendment and one hosted run (raise the hosted step cap from 4 to 10 minutes and
the job cap from 20 to 25 minutes; 150s/240s targets stay as the reported verdict;
one `workflow_dispatch` run with Actions enabled only for that run then disabled
again; cost ceiling about $1.55 per run; the hosted commit differs from the
locally qualified commit by docs, two workflow timeout lines and the CI checker;
Actions disabled after the run reaches a terminal state or on anomaly). The
owner's reply, verbatim:

> yes

This covers both the amendment and the single hosted run.

**Parent binding (history, superseded by the second amendment).** A commit cannot
contain its own hash. At that time `source_commit` and `source_tree_sha256` named
the PARENT P2 of the replacement hosted candidate H2 (the commit
`783adbde088b6a814fc2c8eccc68fcc4b1f93753`, which contains the correction plan,
and its clean tree hash), not the candidate. H2 was the commit that contains the
correction record. It was bound to the run by `git rev-parse HEAD` at evidence time
(the evidence check requires the hosted `source_commit` to equal local HEAD and the
identity tree to equal the current tree hash) and by an ignored
`build/evidence/phase4-hosted-<candidate-12>/approval.tsv`. The binding rule is
unchanged; the parent is now P (second amendment).

## Correction 2026-12-01: hosted workflow parse error

**What happened.** `gh workflow run required.yml --ref main` was rejected by GitHub
with HTTP 422 `failed to parse workflow: (Line: 20, Col: 17): Unrecognized
named-value: 'runner'. Located at position 1 within expression: runner.temp`; lines
21 and 22 had the same error. The `runner` context is not available in job-level
`env`. The rejection created NO run and spent NO compute (runs `total_count` 0, read
once, no retry). The earlier hosted window was never executed; the ignored
`consumption.tsv` for it marks the window spent by procedure only.

**What changed.** The three job-level env lines (`WASMTIME`, `CI_EVIDENCE_DIR`,
`CI_ENV_REPORT`) were removed from `.github/workflows/required.yml`. A new first
step exports the same three variables with the same values to `GITHUB_ENV` from the
shell `$RUNNER_TEMP`, so every later step, including both `if: always()` steps, sees
them. The checker `checks/ci-workflow.sh` gained a job-header runner-context control,
export-step pins with a behavioural equivalence check, an actionlint policy gate
(visible notice when actionlint is missing, hard failure under
`XKQ_REQUIRE_ACTIONLINT=1`) with negative controls reproducing the defect, and pins
for this correction record. This record, the window record and the runbook (new R0
actionlint step and a note that a dispatch rejection is never retried) were updated.

**What did not change.** Everything in the amendment's "did not change" paragraph:
permissions, triggers, runner, pinned action SHAs, the LLVM and Wasmtime install
steps, evidence steps, the 42 required rows, every row timeout and every existing
control, the 150-second and 240-second targets (reported, not enforced), the
caps (job 25, lane step 10, LLVM 10, Wasmtime 2 minutes), and the cost ceiling of
about $1.55 per run.

**Replacement candidate.** The single approved hosted run is now to be executed on
the replacement candidate H2, which is the commit containing this record and is
never named inside a tracked file. The earlier candidate was pushed but never
executed.

**Owner approval of the replacement candidate (verbatim, 2026-12-01).** The agent
asked the owner to approve the replacement hosted candidate and one hosted run
(fix the parse error by exporting the three variables through `GITHUB_ENV`, add the
actionlint gate, re-bind to H2 with a new workflow hash, one hosted run on H2 under
the same runbook with Actions enabled only for that run, cost ceiling and targets
unchanged). The owner's reply, verbatim:

> yes

## Amendment 2026-12-01 (second): local-tap LLVM install and replacement evidence candidate

**Why.** Hosted run 46765782584 (candidate `0d373547c6ac`, the window consumed by
that run) failed in `Install the pinned LLVM 21 bottle` with
`Invalid tap name: '/users'`: the formula check printed `llvm@21.rb: OK`, then
the error followed 0.87 s later, and the bottle was not reached. Homebrew read the
absolute formula path as a tap-qualified name. The lane never started.

**Probe track.** The owner approved a cheaper probe track (up to 4 short
install-only dispatches of a separate unbound workflow on a `probe` branch, total
hosted spend capped at $5); the record is
`docs/decisions/phase4-hosted-probe-2026-12-01.md`. Results:

- Probe 1 (run 46769712830, probe commit c31c0dd, variant A: local tap created
  with `brew tap-new --no-git xkq/local`, formula copied in, fully qualified
  reference) failed with the verbatim message `Refusing to load formula
  xkq/local/llvm@21 from untrusted tap xkq/local` and Homebrew's `brew trust` hint.
- Probe 2 (run 46769920283, probe tip 4e83ec7, variant A2 = A plus trust of
  `xkq/local`) passed every step in 20 s: tap creation, trust, the cache query
  `brew --cache --force-bottle xkq/local/llvm@21`, the bottle fetch with its sha256
  check, the install (about 10 s; `llvm@21` 21.1.8_1 installed but unlinked because
  the runner image carries `llvm@18`), the verbatim Wasmtime step and the verbatim
  `Validate the host toolchain` step. Runner facts from that run: macOS 15.8.2
  arm64, Homebrew 7.0.15, bash 3.2.57, cmake 4.5.1, Apple clang 17.0.0, Homebrew
  clang 21.1.8 at `/opt/homebrew/opt/llvm@21/bin`.

**What changed in the workflow.** The LLVM install step now creates the local tap
with `--no-git`, trusts only `xkq/local` (a freshly created tap holding only the
sha256-verified formula, copied in after the digest check), and uses the fully
qualified `xkq/local/llvm@21` for both the cache query and the install. No path
form of any Homebrew command remains. Three plain progress markers name the phase
of a failure; no xtrace exists anywhere. The anonymous GHCR token is still used
only for the one bottle fetch and never printed.

**The one deliberate change beyond the probed variant.** Probe 2 shows `du:
/opt/homebrew/Cellar/llvm@21/21.1.8: No such file or directory` followed by
`integer expression expected`: the keg directory is `21.1.8_1`, so the old
installed-size check measured nothing and the 4 GiB ceiling was fail-open. The step
now measures `/opt/homebrew/Cellar/llvm@21` and fails closed on an empty or
non-numeric result. The ceiling itself (4 GiB) is unchanged.

**What did not change.** Permissions, triggers, runner, pinned action SHAs, the
formula and bottle pins, the zstd, llvm@21-absent and free-space prechecks, the
Wasmtime step, the evidence steps, the 42 required rows, every row timeout, the
150-second and 240-second targets (reported, not enforced), the caps (job 25, lane
step 10, LLVM 10, Wasmtime 2 minutes) and the cost ceiling of about $1.55 per
evidence run.

**What stays unverified.** The whole required lane on the hosted runner has never
run. The hosted runner differs from the local machine (cmake 4.5.1 against local
4.4.3, Apple clang 17.0.0 against local 21, Node v22) and the lane has not been
exercised against those differences. This record does not claim the lane will pass.

**Cost.** Three hosted runs so far (one failed required run and two probes), about
$0.12 at the listed rate of $0.062 per started macOS minute (a listed rate, not a
bill). The total hosted spend cap is $5 under the owner's approval; the evidence
run ceiling is about $1.55.

**Owner approval (verbatim, 2026-12-01).** The agent proposed up to 4 short probe
dispatches of a separate unbound workflow to iterate on the Homebrew LLVM install
fix, then, when a probe passes, to port the fix to `required.yml`, re-bind and do
the single full-lane dispatch as the evidence run, with total hosted spend capped
at $5. The owner's reply, verbatim:

> approve

The agent reads that as the conditional grant recorded in the probe decision record
(port the fix, re-bind, one full-lane evidence dispatch) and nothing else.

**Parent binding (history, superseded by the third amendment).** A commit cannot contain its own hash. `source_commit` and
`source_tree_sha256` in the decision record name the PARENT P: the commit
`dd105cb21f2d4206a484548b31e2618aa53be949`, which contains the workflow port and
the checker, with its clean tree hash
`44da6dd69895ab34ab3b548165e8465118b710c399a09ac40e9ce6dd4991cd8a`. The evidence
candidate H is the child commit that contains this record; it differs from P only
in documentation, so the workflow bytes are identical at P and H and
`workflow_sha256` binds both. H is never named in a tracked file; it is bound to
the run by `git rev-parse HEAD` at evidence time and by an ignored
`build/evidence/phase4-hosted-<candidate-12>/approval.tsv`.

### Local versus hosted delta

- Locally qualified commit LQ: `5278d4bd54dc6c2a3c55052152196b1a9ba59c5a`. Local
  required lane PASS 42/42 rows and controls in 98.17 seconds, loaded; this is
  local evidence only.
- Parent P: `dd105cb21f2d4206a484548b31e2618aa53be949`.
- Command run by the executor at P: `git diff --name-only 5278d4bd54dc HEAD`,
  output: `.github/workflows/required.yml`, `.planning/REQUIREMENTS.md`,
  `.planning/ROADMAP.md`, `.planning/STATE.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md`,
  `.planning/quick/261201-oaa-record-passing-phase-4-required-lane-and/261201-oaa-PLAN.md`,
  `.planning/quick/261201-oaa-record-passing-phase-4-required-lane-and/261201-oaa-SUMMARY.md`,
  `.planning/quick/261201-oek-g5-hosted-ci-amendment-raise-lane-step-c/261201-oek-PLAN.md`,
  `.planning/quick/261201-oqv-fix-hosted-workflow-runner-context-parse/261201-oqv-PLAN.md`,
  `.planning/quick/261201-p2g-record-hosted-run-46765782584-result-llv/261201-p2g-PLAN.md`,
  `.planning/quick/261201-p2g-record-hosted-run-46765782584-result-llv/261201-p2g-SUMMARY.md`,
  `.planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-PLAN.md`,
  `.planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-SUMMARY.md`,
  `.planning/quick/261201-pno-port-verified-llvm-local-tap-install-fix/261201-pno-PLAN.md`,
  `.planning/todos/done/2026-11-11-qualify-required-lane-runtime.md`,
  `checks/ci-workflow.sh`, `docs/decisions/G5-hosting.md`,
  `docs/decisions/phase4-hosted-probe-2026-12-01.md`,
  `docs/decisions/phase4-runtime-windows.md`, `docs/performance.md`.
- The delta allowlist in `checks/ci-workflow.sh` gained exactly one docs path,
  `docs/decisions/phase4-hosted-probe-2026-12-01.md` (the probe-track decision
  record, already in the delta). Candidate H changes only the three docs files
  (this record, the window record and the Phase 4 CI review) relative to P.
- In plain words: the hosted run executes tree H (LQ plus docs, the workflow
  timeout, runner-context and install changes, and checker changes), NOT the
  locally qualified tree, and the earlier attempts' trees never completed. The
  workflow and checker are not executed by the required lane. No claim may say the
  hosted run tested the locally qualified tree. `--authority-check` enforces this
  with a path allowlist.

## Amendment 2026-12-01 (third): installed-size measurement fix and replacement evidence candidate (PREPARED, NOT APPROVED)

**Why.** Hosted run 46772683523 (window 2, candidate `0866d9e253dc`, parent
`dd105cb21f2d4206a484548b31e2618aa53be949`) failed after about 24 s in
`Install the pinned LLVM 21 bottle` with `ENV: pinned LLVM installation exceeds 4
GiB` (exit 2), after the tap, trust, cache query, bottle check and `brew install`
had succeeded. The step measured `du -skL /opt/homebrew/Cellar/llvm@21`, which
follows symlinks and counts files repeatedly: 5,221,488 KB, against 1,598,436 KB
(about 1.5 GiB) of real disk usage from `du -sk` and the 4 GiB (4,194,304 KB)
ceiling. The fail-open original step measured a nonexistent versioned directory and
passed, which masked this; the second amendment made it fail closed on the right
directory but kept the dereference flag. The Wasmtime step, toolchain validation and
the lane were skipped, so no hosted lane wall time was measured and the 150/240
targets have no hosted verdict. Window 2 is consumed (`hosted_consumed=yes`) and is
not rerun. See the CI review for the step table.

**What changed.** Exactly one workflow line: the measurement is now
`/usr/bin/du -sk /opt/homebrew/Cellar/llvm@21` (no dereference). The numeric
fail-closed guard is kept and the ceiling stays at 4 GiB
(`llvm_installed_ceiling_bytes=4294967296`). The checker pins the measurement and
guard lines exactly and has controls for the dereference flag (combined and split
spellings), other directories, a missing guard and a guard that no longer aborts.

**What did not change.** Permissions, triggers, runner, pinned action SHAs, the
formula and bottle pins, the zstd, llvm@21-absent and free-space prechecks, the
Wasmtime step and its own installed-size measurement (which keeps its dereference
flag and passed in probe 2), the evidence steps, the 42 required rows, every row
timeout, the 150-second and 240-second targets (reported, not enforced), and the
caps (job 25, lane step 10, LLVM 10, Wasmtime 2 minutes).

**What stays unverified.** The whole required lane on the hosted runner has never
run. The hosted runner differs from the local machine (cmake 4.5.1 against local
4.4.3, Apple clang 17.0.0 against local 21, Node v22) and the lane has not been
exercised against those differences. The first hosted lane wall time is still
unmeasured. This record does not claim the lane will pass.

**Process lesson.** The install-only probes stopped one step short of the real
path. A probe must exercise every step up to and including the lane before an
evidence window is spent. A lane probe is prepared on the local `probe` branch for
that purpose; it was approved on 2026-12-02 and passed as probe 3 (run 46785815957).

**Cost.** Four hosted runs so far (two required runs and two probes), about $0.25
at the listed rate of $0.062 per started macOS minute (an estimate, not a bill).
The total hosted spend cap is $5; the evidence run ceiling is about $1.55.

**AUTHORITY: window 3 is APPROVED (recorded 2026-12-02).** The owner replied
"Follow your recommendations. approve" to the proposal of a lane probe (probe 3 of
4) followed, if it passed, by the single evidence run on this candidate. The probe
passed (below), so the single evidence dispatch on this candidate is approved. No
rerun of the same candidate is approved, and a failed or inconclusive run needs a
new owner decision. The `install_fix_*` fields in the decision record carry the
owner's reply for window 3.

> Owner decision for window 3 (2026-12-02): "Follow your recommendations. approve" (reply to the agent's proposal: lane probe 3 of 4 then, if it passes, the single evidence run on this candidate; lane probe 3, run 46785815957 on probe commit 568da21, PASSED 42/42 required rows and 42 controls with a 67 s hosted lane step on a 5-CPU macos-15 runner; spend cap $5 total).

**Approval protocol (not executed).** After an owner reply, ONE docs-only child
commit A of the candidate H changes only the window-3 `decision` and owner-reply
fields in `docs/decisions/phase4-runtime-windows.md` and the blockquote above, and
the orchestrator writes a fresh ignored approval record for A. Until then
`--authority-check` refuses with `authority.runtime-window-not-approved`, by design.

**Parent binding (history, superseded by the fourth amendment).** A commit cannot contain its own hash. `source_commit` and
`source_tree_sha256` in the decision record name the PARENT P: the commit
`7a23664507644c97de217701c8629aa7d369769f`, which contains the workflow fix and the checker, with its clean tree hash
`5591eecf6efb3ec5b993fa165078200eb096a39845799fa0c6778da49edd80a8`. The candidate H is the child commit that contains this record; it differs from
P only in documentation, so the workflow bytes are identical at P and H and
`workflow_sha256` binds both. H is never named in a tracked file; it is bound to
a run by `git rev-parse HEAD` at evidence time and by an ignored
`build/evidence/phase4-hosted-<candidate-12>/approval.tsv`.

### Local versus hosted delta (third)

- Locally qualified commit LQ: `5278d4bd54dc6c2a3c55052152196b1a9ba59c5a` (local
  required lane PASS 42/42 rows and controls in 98.17 seconds, loaded; local
  evidence only).
- Parent P: `7a23664507644c97de217701c8629aa7d369769f`.
- Command run by the executor at P: `git diff --name-only 5278d4bd54dc HEAD`,
  output:
  `.github/workflows/required.yml`,
  `.planning/REQUIREMENTS.md`,
  `.planning/ROADMAP.md`,
  `.planning/STATE.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md`,
  `.planning/quick/261201-oaa-record-passing-phase-4-required-lane-and/261201-oaa-PLAN.md`,
  `.planning/quick/261201-oaa-record-passing-phase-4-required-lane-and/261201-oaa-SUMMARY.md`,
  `.planning/quick/261201-oek-g5-hosted-ci-amendment-raise-lane-step-c/261201-oek-PLAN.md`,
  `.planning/quick/261201-oqv-fix-hosted-workflow-runner-context-parse/261201-oqv-PLAN.md`,
  `.planning/quick/261201-p2g-record-hosted-run-46765782584-result-llv/261201-p2g-PLAN.md`,
  `.planning/quick/261201-p2g-record-hosted-run-46765782584-result-llv/261201-p2g-SUMMARY.md`,
  `.planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-PLAN.md`,
  `.planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-SUMMARY.md`,
  `.planning/quick/261201-pno-port-verified-llvm-local-tap-install-fix/261201-pno-PLAN.md`,
  `.planning/quick/261201-q2l-hosted-evidence-run-2-failed-on-llvm-siz/261201-q2l-PLAN.md`,
  `.planning/todos/done/2026-11-11-qualify-required-lane-runtime.md`,
  `checks/ci-workflow.sh`,
  `docs/decisions/G5-hosting.md`,
  `docs/decisions/phase4-hosted-probe-2026-12-01.md`,
  `docs/decisions/phase4-runtime-windows.md`,
  `docs/performance.md`.
- Candidate H changes only four docs files relative to P: this record, the window
  record, the probe decision record and the Phase 4 CI review. The workflow and
  checker are byte-identical at P and H. The delta allowlist is unchanged.
- In plain words: a hosted run would execute tree H or the approval child A, NOT the
  locally qualified tree. No claim may say a hosted run tested the locally
  qualified tree.

## Amendment 2026-12-02 (fourth): evidence-collector fixes and replacement evidence candidate (APPROVED 2026-12-02)

**Why.** Hosted run 46786464626 (window 3, candidate `fe75ff4a1ff2bcfbe3179f3c0e027de49a777018`)
passed the required lane: `CHECK RESULT: PASS (42/42 required, 42 controls,
lane=required)` in 73 s on a 5-CPU `macos-15` runner. That 73 s is a single
measurement reported against the 150/240-second targets (not enforced), not a trend.
Then `Collect required evidence` failed in under 1 s with `cp: ... environment.tsv
and ... environment.tsv are identical (not copied)` and `FAIL-REASON:
ci.evidence.copy-environment`. Two collector defects: (1) the environment report
`$RUNNER_TEMP/ci-required-evidence/environment.tsv` lies inside the collector's
target directory, so the unconditional copy was a file onto itself; (2) the collector
read the run identity from inside the run directory, but `checks/identity-validate.sh`
writes it at `build/check/run-identity.txt`, the parent of `build/check/work`, so the
retained artifact has no identity and its manifest says `source_tree_sha256=missing`.
The repo's own `--evidence-check` on a copy of the artifact refuses with
`FAIL-REASON: ci.evidence.source-tree`; the hosted evidence is incomplete. Window 3 is
consumed (`hosted_consumed=yes`) and is not rerun.

**What changed.** The checker only (`checks/ci-workflow.sh`): the environment copy
skips a file that is already the target; the identity is read from
`build/check/run-identity.txt` (a regular, non-symlink file) and copied to
`required/run-identity.txt`; an absent identity with results present refuses
`evidence.identity-source-missing`; new controls run the collector against a layout
shaped like `scripts/check.sh` output (verified once against a scratch-inventory
`scripts/check.sh` run) and then the checker; layout pins on `scripts/check.sh` and
`checks/identity-validate.sh`; two new G5 pins, `prior_hosted_run_result_3` and
`evidence_identity_source`. `evidence_check` is unchanged and not weakened.

**What did not change.** The workflow bytes and `workflow_sha256`, permissions,
triggers, runner, pinned action SHAs, the LLVM and Wasmtime pins and steps, the
evidence upload step, the 42 required rows, every row timeout, the 150/240-second
targets (reported, not enforced) and the caps 25/10/10/2.

**What stays unverified.** The fixed collector has run only against the local
scratch-inventory layout and synthetic fixtures. The hosted runner's own
`build/check/run-identity.txt` was never retained, so its presence is inferred from the
passing identity row and not observed. A hosted `--evidence-check` has never passed on
a real artifact. The 73 s lane time is one sample on a 5-CPU runner. cmake 4.5.1,
Apple clang 17.0.0 and Node v22 on the runner differ from local.

**Process lesson.** The evidence path must be exercised against a layout produced by
the real runner, and the hosted artifact's `--evidence-check` must pass, before any
requirement closes.

**Cost.** Six hosted runs, about $0.45 at the listed $0.062 per started macOS minute
(an estimate, not a bill). The total hosted spend cap is $5; the evidence run ceiling
is about $1.55.

**AUTHORITY: window 4 is APPROVED (recorded 2026-12-02).** The owner replied "yes" to the proposal of one hosted evidence run on candidate H b794c25cc106 (tree 80b5925f..., workflow sha 9a4f1e16...). The grant is exactly one dispatch; no rerun is approved and a failed or inconclusive run needs a new owner decision. Closing FND-05/FND-06 requires the hosted artifact's `--evidence-check` to pass.

> Owner decision for window 4 (2026-12-02): "yes" (reply to the proposal of one hosted evidence run on H b794c25cc106 with the fixed collector; spend cap $5 total).

**Approval protocol (executed as A2).** After an owner reply, ONE docs-only child commit
A2 of the candidate H changes only the window-4 `decision` and owner-reply fields in
`docs/decisions/phase4-runtime-windows.md` and this section's blockquote, and the
orchestrator writes a fresh ignored approval record for A2. Until then
`--authority-check` refuses with `authority.runtime-window-not-approved`, by design.

**Parent binding.** A commit cannot contain its own hash. `source_commit` and
`source_tree_sha256` in the decision record name the PARENT P: the commit
`28704d0152ca63a39d2b3994d28c32bcc6214358`, which contains the checker fixes, with its clean tree hash
`618a670de8c5e62e417c72b3eb4ad9021d9b8071d40be74e1ef0a3a91b57525f`. The candidate H is the docs-only child that contains this record; the
workflow bytes are identical at P and H and `workflow_sha256` binds both. H is never
named in a tracked file; it is bound to a run by `git rev-parse HEAD` at evidence time
and by an ignored `build/evidence/phase4-hosted-<candidate-12>/approval.tsv`.

### Local versus hosted delta (fourth)

- Locally qualified commit LQ: `5278d4bd54dc6c2a3c55052152196b1a9ba59c5a` (local
  required lane PASS 42/42 rows and controls in 98.17 seconds, loaded; local
  evidence only).
- Parent P: `28704d0152ca63a39d2b3994d28c32bcc6214358`.
- Command run by the executor at P: `git diff --name-only 5278d4bd54dc HEAD`,
  output:
  `.github/workflows/required.yml`,
  `.planning/REQUIREMENTS.md`,
  `.planning/ROADMAP.md`,
  `.planning/STATE.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md`,
  `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md`,
  `.planning/quick/261201-oaa-record-passing-phase-4-required-lane-and/261201-oaa-PLAN.md`,
  `.planning/quick/261201-oaa-record-passing-phase-4-required-lane-and/261201-oaa-SUMMARY.md`,
  `.planning/quick/261201-oek-g5-hosted-ci-amendment-raise-lane-step-c/261201-oek-PLAN.md`,
  `.planning/quick/261201-oqv-fix-hosted-workflow-runner-context-parse/261201-oqv-PLAN.md`,
  `.planning/quick/261201-p2g-record-hosted-run-46765782584-result-llv/261201-p2g-PLAN.md`,
  `.planning/quick/261201-p2g-record-hosted-run-46765782584-result-llv/261201-p2g-SUMMARY.md`,
  `.planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-PLAN.md`,
  `.planning/quick/261201-pgn-hosted-probe-track-decision-record-and-l/261201-pgn-SUMMARY.md`,
  `.planning/quick/261201-pno-port-verified-llvm-local-tap-install-fix/261201-pno-PLAN.md`,
  `.planning/quick/261201-q2l-hosted-evidence-run-2-failed-on-llvm-siz/261201-q2l-PLAN.md`,
  `.planning/quick/261201-sbj-hosted-evidence-run-3-lane-pass-failed-i/261201-sbj-PLAN.md`,
  `.planning/todos/done/2026-11-11-qualify-required-lane-runtime.md`,
  `checks/ci-workflow.sh`,
  `docs/decisions/G5-hosting.md`,
  `docs/decisions/phase4-hosted-probe-2026-12-01.md`,
  `docs/decisions/phase4-runtime-windows.md`,
  `docs/performance.md`.
- Candidate H changes only three docs files relative to P: this record, the window
  record and the Phase 4 CI review. The workflow and checker are byte-identical at P
  and H.
- In plain words: a hosted run would execute tree H or the approval child A2, NOT the
  locally qualified tree. No claim may say a hosted run tested the locally qualified
  tree.

## Decision record

```text
format=phase4-g5-hosting-v1
decision=approved
owner_reply=Yes; follow your recommendations
owner_reply_attribution=owner
owner_reply_scope=exact-private-proposal-and-recurring-trigger-cost-accepted
decision_date=2026-11-12
repository=szTheory/superfriendo
repository_previous_name=szTheory/xkq
repository_rename_date=2026-12-03
repository_rename_attribution=owner-performed
repository_availability=created-2026-12-01-private-actions-disabled
visibility=private
default_branch=main
workflow=.github/workflows/required.yml
workflow_sha256=42a03fa5ece7e937aa539724303fa942ebbca0d4d82cac06b91d4168e1f65ea4
source_commit=28704d0152ca63a39d2b3994d28c32bcc6214358
source_tree_sha256=618a670de8c5e62e417c72b3eb4ad9021d9b8071d40be74e1ef0a3a91b57525f
checkout_action_sha=3d3c42e5aac5ba805825da76410c181273ba90b1
upload_action_sha=cf430e030ddbb5b0abf93d22962f4752f3646cd9
runner_label=ubuntu-24.04
runner_arch=X64
max_job_minutes=35
max_required_step_minutes=20
max_runs=one
workflow_triggers=push-main,pull-request-main,workflow_dispatch
push_paths_ignore=none
concurrency=per-ref-cancel-in-progress
repository_actions=disabled-until-runtime-window
enable_actions=after-window-approval
repeat_run_spend=owner-accepted-per-trigger
account_billing=unknown-accepted
artifact_retention_days=7
core_mutants_row_timeout_seconds=900
llvm_formula_ref=dd6e54abecf3241795c49082ca071e041e9dbf47
llvm_formula_sha256=2ba944badd13923d5403ecd413fb9e53513363c748905299ed331557b80b39ff
llvm_bottle_sha256=63d776e3c1865f647b9c3df8dba8ef2ab024f6f045a07b7f1cdf5af6e0d0e9c3
wasmtime_version=50.0.1
wasmtime_asset=wasmtime-v50.0.1-aarch64-macos.tar.xz
wasmtime_asset_sha256=960e5216c7ebd7e9b45e6561d15821b8b801b7d54aee28c7b91921aeb30c65c8
wasmtime_download_ceiling_bytes=67108864
wasmtime_installed_ceiling_bytes=134217728
wasmtime_license=Apache-2.0 WITH LLVM-exception
llvm_download_ceiling_bytes=1073741824
llvm_installed_ceiling_bytes=4294967296
llvm_license=Apache-2.0 WITH LLVM-exception
rights_history_check=required-before-upload
project_license=unselected
public_visibility=not-authorized
repository_creation=approved
source_upload=approved
hosted_execution=window-gated
runtime_window=separate-owner-approval-required
lane_target_seconds=240
lane_target_enforcement=reported-not-enforced
amended_max_run_cost_usd=1.55
local_qualified_commit=5278d4bd54dc6c2a3c55052152196b1a9ba59c5a
local_qualified_result=lane-pass-42-of-42-98.17s-loaded-local-evidence-only
hosted_candidate=child-of-source_commit-containing-this-record
hosted_candidate_binding=ignored-build/evidence/phase4-hosted-<candidate-12>/approval.tsv-and-HEAD-at-evidence-time
amendment_owner_reply=yes
amendment_owner_reply_attribution=owner
amendment_date=2026-12-01
correction_owner_reply=yes
correction_owner_reply_attribution=owner
correction_date=2026-12-01
prior_candidate_result=dispatch-rejected-http-422-no-run-no-compute
runtime_window_sequence=4
install_fix_owner_reply=approve
install_fix_owner_reply_attribution=owner
install_fix_date=2026-12-01
prior_hosted_run_result=run-46765782584-failed-llvm-install-lane-not-run
prior_hosted_run_result_2=run-46772683523-failed-llvm-size-check-lane-not-run
installed_size_method=du-sk-cellar-llvm@21-no-dereference
prior_hosted_run_result_3=run-46786464626-lane-pass-collector-failed-evidence-incomplete
evidence_identity_source=build-check-run-identity-txt-copied-to-required
install_method=local-tap-superfriendo-local-trusted-no-git-fully-qualified
hosted_total_spend_cap_usd=5
ci_efficiency_owner_reply=Yeah, you should go ahead and fix, like, make the CI CD more efficient. I think now is a good time.
ci_efficiency_owner_reply_attribution=owner
ci_efficiency_decision_date=2026-12-15
required_jobs=5
shard_count=3
core_mutants_b_row_timeout_seconds=900
shard_assignment=core-mutants:1,core-mutants-b:2,light-lane:3
pr_ci=linux-only
required_context=CI required
platform_gate=weekly-on-main-change
release_publish=owner-gated
light_lane_shard=3
linux_llvm_manifest=checks/ci-toolchain-linux.sha256
wasmtime_linux_asset=wasmtime-v50.0.1-x86_64-linux.tar.xz
wasmtime_linux_asset_sha256=685466455dd42a14774a86c36c8f2e45cbb9bd6d92a850139315df60a75498a5
kitware_key_fingerprint=4DBEBE3EEC96E7B8C6EC5BE99E92FDC6C5B9BA75
release_assets_file=checks/release-assets.expected
runtime_window_superseded_by=docs/decisions/G5-linux-pr-ci-2026-12-17.md
shard_owner_reply=Follow your recommendations.
shard_owner_reply_attribution=owner
shard_decision_date=2026-12-15
```

## Approved scope and implementation status

The recommendation is native CMake for local C development, with Docker optional
for contributors who want a containerized WASI SDK. The owner approved private
GitHub CI at `szTheory/xkq`, uploading the tracked source and full history, and
accepting the recurring trigger exposure: each enabled push, pull-request or
manual run can cost up to $1.24 in listed macOS compute, without a monthly cap;
the account billing plan remains unknown. The target returned 404 to the connected
GitHub API, so creation availability is still unconfirmed. The connector exposes
repository reads and per-file/Git-object operations, but no repository creation or
full-history push. Project policy requires GitHub operations to use that connector,
so no repository or upload has occurred.

The authorization is now recorded, but it does not authorize enabling Actions or
starting a hosted job now. Keep Actions disabled during upload and until the
separate one-run runtime-window decision. The first uploaded commit and tree must
be bound after any final local edits, with the rights-history scan repeated against
the exact payload immediately before upload. LLVM and Wasmtime bundled notice
inventories must be reviewed before tool installation. No public visibility,
project license, trademark clearance or release authority is included.

## Amendment 2026-12-03 (fifth): repository renamed by the owner (same private repository, same scope)

Owner words (owner-direct, 2026-12-03): "okay i renamed it to https://github.com/szTheory/superfriendo btw just now".
The owner renamed the existing private repository from `szTheory/xkq` to `szTheory/superfriendo` in the GitHub
settings. This is the same repository (same visibility, private; same default branch; Actions still disabled; no run
is scheduled), so the approved G5 scope is unchanged: no authority is added, no hosted run is authorised, no
visibility change, no tag, no release. GitHub redirects the old name.

What this amendment changes, and only this:

- The machine line `repository=` in the decision record above now reads `szTheory/superfriendo`. The old value is kept
  in `repository_previous_name=szTheory/xkq`, with `repository_rename_date=2026-12-03` and
  `repository_rename_attribution=owner-performed`. `checks/ci-workflow.sh` (`authority_check` and its selftest
  controls, including the wrong-value control) pins the new name.
- `.github/workflows/required.yml` does not name the repository and is unchanged, so `workflow_sha256` still binds.
- Historical text above, and in earlier records, that says `szTheory/xkq` records what was true when each run, push
  or approval happened (hosted runs 46765782584, 46772683523, 46786464626 and 46794378889 ran on that name). It is left
  as written.
- The `xkq` identifier prefix and `xkq/local` Homebrew tap name are unrelated to the repository name and stay (ADR 0001).

See `docs/decisions/public-readiness-batch-2026-12-03.md` for the owner approval of this change and the name-leak
consequence (the working name now appears in the repository name by the owner's choice).

## Amendment 2026-12-03 (sixth): Actions enabled on the public repository by the owner

Owner words (owner-direct, 2026-12-03): "we can enable actions now we dont need it disabled". Full record:
`docs/decisions/github-settings-and-actions-2026-12-03.md`.

The owner enabled Actions on the public repository `szTheory/superfriendo` and said it need not stay disabled. For this
repository this supersedes the earlier constraints "Actions disabled except one approved window, one run, no rerun"
(and the matching `repository_actions=disabled-until-runtime-window`, `enable_actions=after-window-approval`,
`max_runs=one` lines); those lines are the frozen approval-time text of the earlier owner approval and are not
rewritten, and the historical window records stay as written.

Now allowed: `.github/workflows/required.yml` runs on push to `main`, pull request to `main`, and manual dispatch.
Hardening applied (read back): `allowed_actions=selected` (GitHub-owned only, no verified-creator, no patterns); fork
pull request approval `all_external_contributors`; default workflow token read; workflow cannot approve PR reviews.

Not claimed: costs and limits are unverified. Public-repository standard-runner minutes are expected to be free, but
macOS runner pricing for public repositories was marked unverified in the packet. The workflow file is unchanged, so its
`workflow_sha256` binding is intact. Nothing else in the G5 scope changes: no tag, no release, no libfuturo change.

## Amendment 2026-12-03 (seventh): hosted caps raised after the first full-lane hosted run (job 25 to 35, lane step 10 to 20 minutes)

Owner words (owner-direct, 2026-12-03): "follow ur recs", approving exactly the batch the main session quoted: raise two
row timeouts in `checks/inventory.tsv` (check-rights 120 to 300 s, poison-differential 60 to 180 s) and raise the workflow
caps (lane step 10 to 20 minutes, job 25 to 35 minutes), then re-run once on `workflow_dispatch`.

Evidence: hosted run 47160460599 (push to `main`, 10 minutes, failure; retained artifact in ignored
`build/evidence/hosted-47160460599/`). 48 of 52 rows passed; check-rights hit its 120 s timeout (E_TIMEOUT; local 30 to 40 s);
the poison-differential row passed but its control took 116 s against a 60 s limit (E_CONTROL_WRONG_EXIT); claim-check and
identity-validate were blocked by check-rights; the lane step used 537 s of the 600 s cap, with core-mutants (316 s) on the
critical path. The hosted 5-CPU macos-15 runner is about 3.5 times slower than local.

What this amendment changes, and only this:

- `.github/workflows/required.yml`: job `timeout-minutes` 25 to 35 and the `Run the required lane once` step 10 to 20. Every
  other line is identical. `workflow_sha256` in the decision record is now `0a4d8df5d2f5ca06953d19852acbca7805644c2fc639be584f10d383e0452f12` (was `9a4f1e16a079f7a3f1b6ecfc5c49bffd155c866cf2284ec2536d778829ab718a`) together with
  `max_job_minutes=35` and `max_required_step_minutes=20`; `checks/ci-workflow.sh` pins and its negative controls (old cap,
  one over the cap, swapped caps) move with them. The LLVM install step cap stays 10 minutes.
- `checks/inventory.tsv`: two row timeouts as above. The earlier owner batch said to keep every per-row timeout, so this is an
  owner-approved ruling that supersedes it for these two rows only. No other row timed out in the retained logs; none changed.
  No check or control was weakened and no row skipped.
- The 150 s idle / 240 s loaded targets are unchanged and apply to local runs only (`docs/checks.md`, hosted-lane timing).

Cost: the listed macOS rate is $0.062 per minute rounded up per job, so a 35-minute job is at most about $2.17 listed compute.
The macOS runner price for public repositories is UNVERIFIED and is not claimed to be free. The frozen
`amended_max_run_cost_usd=1.55` line belongs to the 2026-12-01 approval and is not rewritten.

## Amendment 2026-12-03 (eighth): core-mutants row timeout raised 300 to 600 s after the second hosted run

Owner words (owner-direct, 2026-12-03): "follow ur recs", approving exactly the batch the main session presented: raise the
`core-mutants` row timeout in `checks/inventory.tsv` from 300 to 600 s (about twice the hosted time), recorded as an extension
of the seventh-amendment timeout ruling. Nothing else changes.

Evidence: hosted run 47164443376 (push on 96d9208, failure; retained in ignored `build/evidence/hosted-47164443376/`). It failed
only because core-mutants hit its 300 s row timeout (316 s in run 47160460599). check-rights (127 s of 300) and
poison-differential (121 s of 180) passed under the seventh-amendment values; claim-check and identity-validate were blocked
by core-mutants. SLOWEST: core-mutants 300 s (timeout), check-rights 127, poison-differential 121, core-tests 86,
identity-determinism 80; lane step 532 s.

What this amendment changes, and only this: the `core-mutants` timeout field in `checks/inventory.tsv` (300 to 600). The
workflow file is untouched, `workflow_sha256` stays `0a4d8df5d2f5ca06953d19852acbca7805644c2fc639be584f10d383e0452f12`, and
no check, control or mutant was weakened or skipped. The 600 s row timeout is below the 1200 s lane step cap.

## Amendment 2026-12-15 (ninth): required-lane trigger filter, per-ref concurrency and core-mutants margin

**Owner words (owner-direct, 2026-12-15).** The owner asked for the CI/CD path itself to be made more efficient now,
rather than at a later milestone. Verbatim:

> Yeah, you should go ahead and fix, like, make the CI CD more efficient. I think now is a good time.

The selected option is "Trigger + concurrency + margin": filter the workflow trigger, collapse superseded runs per ref,
and give the `core-mutants` row more margin. Caching was rejected as a lever because the lane is genuine CPU work.

**Measured evidence (already-completed hosted runs only).** These are runs that finished on 2026-12-14 and
2026-12-15; NO hosted run was executed, dispatched or claimed for this change. Hosted required lane run 49452369016
spent 13m16s in the lane step and run 49384743661 spent 11m12s. LLVM install was 38 s and 29 s; Wasmtime 1-2 s. Caching
is therefore not the lever, and `actions/cache` is already a forbidden control in `checks/ci-workflow.sh`. Inside run
49452369016 the row split was core-mutants 573 s (72% of the lane), check-rights 142 s, poison-differential 105 s,
core-tests 80 s, identity-determinism 78 s, build-relocate 64 s, and the other ~30 rows about 200 s. core-mutants is
genuine CPU work: locally the core object builds in 0.19 s, the 300-case test binary in 0.38 s, binary startup is about
3 ms, and running all 300 cases one process each takes 11.3 s (101 mutants x 300 cases x about 34 ms). Batching cases
into one process would save about 9%, not worth the isolation risk. 20 of the last 30 commits on `main` were
`.planning`-only and each fired a full required-lane run; two ran concurrently on 2026-12-15 (runs 49653442986 and
49653613461 for commits e3af6129 and cb73e0eb). `scripts/tree-hash.sh` hashes `.planning` as one gitlink entry (mode
160000), so a planning-only commit changes only that one line and every byte the lane reads is identical; skipping
those runs costs no evidence.

**What changed, and only this.**

- `.github/workflows/required.yml` gained a `paths-ignore` list under BOTH `push` and `pull_request`, with the two
  patterns `.planning` and `.planning/**`. Both patterns are required because a submodule bump reports the changed path
  as exactly `.planning`, which `.planning/**` does not match. `workflow_dispatch` is unchanged.
- The same file gained a top-level concurrency block between `permissions:` and `jobs:`, with group
  `required-${{ github.workflow }}-${{ github.ref }}` and `cancel-in-progress: true`. No other workflow line changed:
  no cache, no second job, no new permission, no `continue-on-error`, no `|| true`, no runner change, and the LLVM and
  Wasmtime install steps are untouched.
- `checks/inventory.tsv` raised the single `core-mutants` row timeout from 600 to 900 s. Its id, lane, rung, command,
  control command, control reason and why text are unchanged, and no row was added or removed.
- `checks/ci-workflow.sh` compares the whole `on:` block as an exact string (so an added, removed or widened filter
  refuses), pins the concurrency block and its position, and adds four negative controls: a removed paths-ignore, a
  filter widened to `**`, a disabled cancel and a changed group. It also pins the three new record fields below, with a
  drift control for each.
- `docs/checks.md` records these hosted measurements and shows the `core-mutants` row timeout as 900 s.
- The decision-record `workflow_sha256` is now `2d9d6b7bf834ba51093dfd238367a18a4670588e45148a92e5e1031c0113f0f8`,
  with new fields `push_paths_ignore=.planning,.planning/**`, `concurrency=per-ref-cancel-in-progress` and
  `core_mutants_row_timeout_seconds=900`. This also resolves a pre-existing drift: the record still held
  `0a4d8df5...` from the seventh amendment while the workflow had been `5be656...` since commit 18c1a7d (2026-12-10,
  the public-surface rename), so `--authority-check` failed with `ci.authority.g5-scope-mismatch` before this change.
  The same 2026-12-10 rename left the record's `install_method` line naming the old `xkq/local` tap while the checker
  and the live workflow have used `superfriendo/local` since that commit; the record line is re-pinned to
  `local-tap-superfriendo-local-trusted-no-git-fully-qualified`, matching the workflow, so the re-pin removes both
  stale lines from the same rename rather than only the workflow hash.

**What did not change.** No check, control, mutant or inventory row was weakened or skipped. The trigger filter skips
only a push or pull request whose ENTIRE change is the `.planning` gitlink; a change touching any other path still
triggers the lane. The 150 s idle and 240 s loaded local targets are unchanged. The LLVM and Wasmtime install steps,
the caps (job 35, lane step 20, LLVM 10, Wasmtime 2 minutes) and the evidence steps are unchanged.

**Residual (recorded, not fixed).** After the re-pin, `--authority-check` still fails with
`ci.authority.runtime-window-consumed`. The latest record in `docs/decisions/phase4-runtime-windows.md` is window 4
with `hosted_consumed=yes`, and the sixth amendment superseded the one-window model without updating the
runtime-window checker logic. This task deliberately does not change that logic; the residual is the pre-existing
condition, not a regression from this amendment.

## Amendment 2026-12-15 (tenth): shard core-mutants across two required jobs

**Owner approval (owner-direct, 2026-12-15).** The owner approved the follow-on CI/CD efficiency work and the
sharded required lane. Verbatim:

> Yes, follow your recommendations. Make sure whatever you do is CI/CD efficient. Lessons learned.

and, on the shard design:

> Follow your recommendations.

The selected lever is CPU parallelism: split the `core-mutants` sweep across two hosted required jobs. Caching stays
forbidden (the lane is genuine CPU work, not a fetch), and the assignment is deliberately conservative.

**Measured baseline (already-completed hosted run only; no run executed for this change).** Hosted run 49666711746
on runner image `macos-15-arm64` spent 632 s in the lane step with `CHECK RESULT: PASS (56/56 required, 56 controls)`.
The row split was core-mutants 441 s (70% of the lane), check-rights 124 s, poison-differential 87 s, core-tests
76 s, identity-determinism 57 s, snapshot-roundtrip 48 s and build-relocate 48 s. `core-mutants` did 101 mutants
x about 13 s = 1313 s of work in 441 s, so its effective parallelism was about 3 on that runner; the mutant work is
irreducible CPU, so a second job with its own cores is the remaining lever.

**What changed, and only this.**

- `checks/core-mutants.sh` gained `--shard i/N`: a deterministic partition over the 1-based mutant-row ordinal
  (row k goes to shard `((k-1) % N) + 1`). `none` never runs in a shard; `--control` with `--shard` is a usage
  error (exit 2); preflight validates the whole table and the full `--expect` count in every shard, prints
  `shard=i/N mutants=M`, refuses an empty shard (`mutants.shard-empty`) and asserts the preflight count at run time
  (`mutants.shard-count`). The three-sweep equivalence proof (one unsharded run plus both shards) showed the union of
  the shards' `MUTANT` lines byte-identical to the unsharded run: 101 mutants unsharded, 51 in shard 1 and 50 in
  shard 2, no `none`, no overlap. No per-mutant declared-set assertion was relaxed.
- `scripts/check.sh` gained `--shard i/N`: it runs the rows assigned to shard i plus their transitive `depends_on`
  producers (even cross-shard) and reports the honest `shard=i/N assigned=A run=R passed=P` counts. `--shard` with
  `--workers 1`, a non-default `--inventory` or a missing dag table is refused. The `--workers 1` serial path and the
  non-shard `CHECK RESULT`/`RUN-COMPLETE` lines are byte-identical (serial-golden and checker-selftest still pass).
- `checks/dag.tsv` gained a fifth `shard` column (default 1). `core-mutants` keeps its id as shard 1; a new
  `core-mutants-b` row (weight 4, depends_on s0-source) is shard 2. `checks/inventory.tsv` runs `core-mutants` with
  `--shard 1/2` and inserts `core-mutants-b` (`--shard 2/2`) immediately after it, so `identity-validate` stays the
  last required row; `checks/inventory.ids` appends the new id. `checks/inventory-lint.sh` refuses a shared
  core-mutants shard (`dag-shard-conflict`) and a wildcard row off shard 1 (`dag-shard-wildcard`).
- `.github/workflows/required.yml` has exactly two jobs (`required`, `required-shard-2`), both `runs-on: macos-15`
  and `timeout-minutes: 35`, each pinning its own `--shard` lane command, its own evidence directory and its own
  artifact name. The `on:` block, `permissions:` block and per-ref `concurrency:` block are unchanged, `strategy:`
  stays forbidden, and no cache, `continue-on-error`, `|| true` or new permission was added.
- `checks/ci-workflow.sh` pins the two-job shape (exact job ids and names, per-job lane and collect commands,
  two checkout pins, two upload pins, shard-specific evidence directories and artifact names; one- or three-job
  workflows, a wrong or missing `--shard` and both jobs pinned to shard 1 all refuse). `--collect-evidence` takes a
  shard argument; `--evidence-check` accepts a set of shard artifacts and requires the union to cover the required
  inventory exactly once, with exactly one identity record cross-validated against every artifact's commit and the
  current tree. `checks/ci-workflow.sh --selftest` passes with the merged-evidence positive case and negative
  controls for a missing shard artifact, a missing assigned row, a failed producer re-run, a missing identity
  record, a duplicated identity record and mismatched shard identities.
- The decision record's `workflow_sha256` is now `3460bbce7bc14c3751e4e9a79d1df3fe46080be0d90ad337a7861ec850abd21d`,
  with new fields `required_jobs=2`, `shard_count=2`, `core_mutants_b_row_timeout_seconds=900` and
  `shard_assignment=core-mutants:1,core-mutants-b:2`.

**Wildcard scoping.** `claim-check` and `identity-validate` declare `depends_on = *`. If a shard-1 wildcard row
pulled `core-mutants-b` (shard 2) in as a producer, shard 1 would run the whole sweep again and the split would
gain nothing. In shard mode a wildcard therefore expands only over earlier same-lane rows assigned to the same
shard, and wildcard rows must be assigned shard 1. This does not weaken the aggregate verdict: `core-mutants` keeps
its id so every claim that cites it still resolves in shard 1; `core-mutants-b` is cited by no claim; and the two
required jobs plus the evidence union enforce that `core-mutants-b` passed. A future claim that cites a cross-shard
row fails loudly in `claim-check` (`claim.evidence-not-passed`), never silently.

**Residual (recorded, not fixed).** The wall-clock reduction is projected at about 30-40 % (about 380-420 s from
the 632 s baseline) and is UNMEASURED until the next hosted run. The split is deliberately conservative: every
existing row stays on shard 1 and only `core-mutants-b` moves to shard 2, so the lane wall is `max(shard 1,
shard 2)`, not a halving. A balanced split was considered and rejected as an unvalidated risk, because it would
require redoing the wildcard-scoping and cross-shard-citation analysis. No hosted run was executed, dispatched or
claimed for this change. The cross-artifact union check is a `--selftest`/manual audit, not an automatic CI gate:
neither job runs `--evidence-check` over both artifacts, so union coverage is by construction plus that audit. Each
job installs LLVM and Wasmtime (about +40 s per job), and the real hosted wall clock must be measured on the next
run. After this amendment `--authority-check` still stops at the pre-existing `ci.authority.runtime-window-consumed`
residual (window 4 has `hosted_consumed=yes`); this task records that residual and does not fix it.

**What did not change.** No check, control, mutant or inventory row was weakened or skipped. The 150 s idle and
240 s loaded local targets are unchanged. The LLVM and Wasmtime install steps' content, URLs, hashes and sizes are
unchanged. The row timeouts, caps and evidence steps are unchanged apart from the new shard argument.

## Amendment 2026-12-17 (eleventh): Linux-only pull-request CI and gated platform releases

**Owner approval (owner-direct, 2026-12-17).** The owner decided pull-request CI is Linux only,
macOS and Windows must pass before a release, publishing must depend on them, and the platform
gates also run weekly when `main` has changed and by manual dispatch. The full decision record,
verbatim owner reply and residual notes are in
`docs/decisions/G5-linux-pr-ci-2026-12-17.md`; this section is the dated pointer the G5 record
names in `runtime_window_superseded_by`.

What this amendment changes, and only this: the decision-record fields `workflow_sha256`
(now the required workflow hash), `runner_label=ubuntu-24.04`, `runner_arch=X64`,
`push_paths_ignore=none`, `required_jobs=5`, `shard_count=3` and the shard assignment (the ten
light rows and the `s0-source` producer move to shard 3), plus the new fields `pr_ci`,
`required_context`, `platform_gate`, `release_publish`, `light_lane_shard`,
`linux_llvm_manifest`, `wasmtime_linux_asset`, `wasmtime_linux_asset_sha256`,
`kitware_key_fingerprint`, `release_assets_file` and `runtime_window_superseded_by`.
`.github/workflows/required.yml` becomes a five-job Linux workflow with a classifier, three
shards and the `CI required` aggregator; `.github/workflows/platform-gate.yml` and
`.github/workflows/release.yml` are added. `checks/ci-workflow.sh` pins all three and keeps the
existing safety properties.

**Supersession.** `runtime_window_superseded_by` points at the new decision record, so
`--authority-check` validates that record's workflow hash, pins and owner attribution instead of
requiring the consumed one-shot window to be unused. The historical window records and the old
G5 fields are not rewritten or deleted. No release was created and no branch protection was
applied by this change.

## Amendment 2026-12-19 (twelfth): release tag trigger, preflight and notes file

**Owner decision (owner-direct, 2026-12-19).** The owner directed that releases are cut through
GitHub Actions with CI/CD from now on and that the Linux x86_64 pair ships with the macOS arm64
pair. The full record, verbatim owner reply and residual notes are in
`docs/decisions/G5-release-tag-trigger-2026-12-19.md`; this section is the dated pointer.

What this amendment changes, and only this: `.github/workflows/release.yml` gains the real
`push: tags: ['v*']` trigger alongside manual dispatch, a five-minute `preflight` job that refuses
an unsafe, absent or moved tag, an existing release, a dirty tree, a missing notes file and a
wrong asset set, `needs: preflight` on the three platform gates, a `publish` that also needs the
preflight and passes `--notes-file "docs/release-notes/$TAG.md"`, and `scripts/release.sh
--platform ... --version "$TAG"` staging on Linux and macOS. `checks/ci-workflow.sh` pins the new
shape and its selftest goes from red (`ci.workflow.fragment-count:tags::0`) to green.

**What did not change.** `contents: read` at the top, `contents: write` only on `publish`, the
owner gate `vars.RELEASE_OWNER_APPROVED`, the downloaded-byte verification, the combined
`SHA256SUMS`, the exact seven-name diff, `--prerelease --verify-tag`, the forbidden-token list and
the per-ref concurrency. `.github/workflows/required.yml` and `.github/workflows/platform-gate.yml`
are unchanged (`other_workflow_changed=none`), so the decision-record `workflow_sha256` above and
the `G5-linux-pr-ci-2026-12-17` binding stay intact. No tag, release, publication or push was
created by this amendment.
