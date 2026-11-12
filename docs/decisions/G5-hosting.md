# G5: Private hosted CI proposal

**Status:** owner approved the exact private-hosting proposal on 2026-11-12.
The connected GitHub tools do not expose repository creation or full-history push,
so those approved actions remain technically unavailable here. No hosted workflow
was run.

## Exact proposal

| Field | Proposal |
|---|---|
| Repository | `szTheory/xkq` |
| Visibility | Private |
| Default branch | `main` |
| Workflow | `.github/workflows/required.yml` |
| Runner | GitHub-hosted `macos-15` (Apple Silicon arm64) |
| Workflow triggers | Push to `main`, pull request to `main`, manual `workflow_dispatch` |
| Job cap | 20 minutes, one job, no matrix or cache |
| Required lane cap | 4 minutes (240 seconds), exact required command once |
| Tool acquisition | Pinned LLVM 21 bottle (at most 1 GiB download / 4 GiB installed) and pinned Wasmtime 50.0.1 archive (at most 64 MiB download / 128 MiB installed); 4 GiB free-space precheck |
| Evidence retention | Seven days; required results, logs, environment record and run identity only |
| Actions | Checkout `3d3c42e5aac5ba805825da76410c181273ba90b1`; upload-artifact `cf430e030ddbb5b0abf93d22962f4752f3646cd9` |
| Current first source commit | Pending commit and clean-tree binding before any upload |
| Actions setting before upload | Disabled; keep disabled until the separate runtime-window approval |
| Account plan and spend ceiling | Unknown; max listed compute is $1.24 per completed 20-minute job, but automatic triggers have no monthly cap |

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
rounds each job up to the next whole minute. A job capped at 20 minutes therefore
has a maximum listed compute cost of $1.24 per run before any account-included
compute usage. The actual account plan, remaining allowance and overage settings
are not visible here. If the workflow remains enabled, every later push to
`main`, pull request to `main` and manual dispatch can start another job, each
with the same 20-minute cap. This workflow does not impose a monthly run-count or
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

## Decision record

```text
format=phase4-g5-hosting-v1
decision=approved
owner_reply=Yes; follow your recommendations
owner_reply_attribution=owner
owner_reply_scope=exact-private-proposal-and-recurring-trigger-cost-accepted
decision_date=2026-11-12
repository=szTheory/xkq
repository_availability=github-api-404;creation-availability-unconfirmed
visibility=private
default_branch=main
workflow=.github/workflows/required.yml
workflow_sha256=d6d3c5c572614aaa33734515588a30386eb593a0d725ef2e7294ee1aa2234609
source_commit=pending
source_tree_sha256=pending
checkout_action_sha=3d3c42e5aac5ba805825da76410c181273ba90b1
upload_action_sha=cf430e030ddbb5b0abf93d22962f4752f3646cd9
runner_label=macos-15
runner_arch=ARM64
max_job_minutes=20
max_required_step_minutes=4
max_runs=one
workflow_triggers=push-main,pull-request-main,workflow_dispatch
repository_actions=disabled-until-runtime-window
enable_actions=after-window-approval
repeat_run_spend=owner-accepted-per-trigger
account_billing=unknown-accepted
artifact_retention_days=7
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
