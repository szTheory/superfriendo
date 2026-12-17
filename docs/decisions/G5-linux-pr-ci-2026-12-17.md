# G5 amendment 2026-12-17: Linux-only pull-request CI, gated platform releases

**Owner decision (2026-12-17, owner-direct).** The owner decided that pull-request CI is
Linux only. macOS and Windows do not have to pass on every pull request; they must pass before
a release, and publishing must depend on them. The platform gates also run weekly when `main`
has changed, and by manual dispatch. The owner authorised this work through the normal pull-request
flow. Verbatim:

> My decision: pull-request CI is Linux only. macOS and Windows don't have to pass on every
> PR; they must pass before a release, and publishing must depend on them. Also run them nightly
> or weekly when main has changed, unless you find a reason not to. A Mac app or host may keep a
> path-filtered Mac job.

**What changed, and only this.**

- `.github/workflows/required.yml` keeps its path (the G5-pinned workflow) and now has five jobs:
  `classify` (always runs, about ten seconds), `required-shard-1` and `required-shard-2` (the full
  lane, gated on the classifier), `required-shard-3` (the light lane, always runs, installs no
  LLVM, CMake or Wasmtime), and `ci-required` (the single required context). All jobs run on
  `ubuntu-24.04`. The `on:` block drops both path filters; `classify` runs
  `scripts/classify-changes.sh` over the PR base/head or the push before/after and fails closed
  to `code=true` on any error, empty diff or missing base.
- The light shard 3 carries `bash32-compat`, `inventory-lint`, `check-rights`, `rights-detectors`,
  `language-record`, `claim-lint` and `claims-report`. Every other required row stays on shard 1
  or 2, so the three shards cover the required inventory exactly once. `check-names`,
  `claim-check` and `identity-validate` do not move. Rows a claim cites stay on shard 1:
  `scheduler-adr`, `s0-source` (with its `s0-profile` reader) and `audio-claim-ipl` were moved
  there from the light shard because `claim-check` requires a PASS record for every cited row in
  the same run and cannot see another shard's records; a future claim that cites a shard-2 or
  shard-3 row still fails loudly (`claim.evidence-not-passed`), never silently.
- The Linux toolchain is pinned: LLVM 21.1.8 from apt.llvm.org noble by the checked-in
  `checks/ci-toolchain-linux.sha256` manifest, CMake >= 3.31 from the Kitware archive (key
  fingerprint `4DBEBE3EEC96E7B8C6EC5BE99E92FDC6C5B9BA75`), and Wasmtime
  `wasmtime-v50.0.1-x86_64-linux.tar.xz` with sha256
  `685466455dd42a14774a86c36c8f2e45cbb9bd6d92a850139315df60a75498a5`.
- `.github/workflows/platform-gate.yml` runs weekly (`cron: '0 6 * * 1'`), by manual dispatch and
  by `workflow_call`. A `guard` job compares the last successful platform-gate run on `main` with
  the main head and skips the platform jobs when they already cover it. The macOS job runs the
  full three-shard lane with the pinned Homebrew LLVM 21 bottle and aarch64 macOS Wasmtime. The
  Windows job is a compile-only probe (`cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang`,
  build, then the core test sweep if it builds) and is explicitly not a required lane; there is
  no Windows artifact today.
- `.github/workflows/release.yml` runs on `v*` tag pushes and manual dispatch. `linux`, `macos` and
  `windows` rebuild and rerun their gates from scratch; `publish` has `needs: [linux, macos,
  windows]`, `if: always()`, fails unless every result is `success` (never `skipped` or
  `cancelled`), verifies every `SHA256SUMS`, asserts the owner-approved asset list in
  `checks/release-assets.expected`, and only then runs `gh release create --prerelease
  --verify-tag`. `contents: write` is set only on `publish`, and an automated publish additionally
  requires `vars.RELEASE_OWNER_APPROVED=true`. No release was created by this change.
- `checks/ci-workflow.sh` pins the three workflows and keeps every safety property: no secrets,
  no write permission outside the release `publish` job, no `pull_request_target`, `self-hosted`,
  cache or `continue-on-error`, pinned action SHAs, and evidence collection on every shard.
- `checks/dag.tsv` moves the ten light rows and the `s0-source` producer to shard 3; the shard
  split is enforced by `checks/inventory-lint.sh` and the merged-evidence selftest.

**Supersession.** This decision replaces the one-shot hosted-window model for current CI. The
G5 record's `runtime_window_superseded_by` field points at this file, and `--authority-check`
validates this record's workflow hash, pins and owner attribution instead of requiring the
consumed window to be unused. The historical window records are not rewritten or deleted.

**Residual.** The Linux apt and Kitware installs are pinned by package hashes and a signing-key
fingerprint, but the Ubuntu archive itself is not hash-pinned. The shared-library packaging
pipeline that produces the `.so`/`.dylib` release assets is not implemented yet, so the release
`linux` and `macos` jobs refuse at the asset-staging step until it lands; this is owner-gated and
no release can be created. The Windows compile probe may fail until the facade's POSIX calls are
ported; that is a real pre-release gate, not a weakened one.

## Branch protection (applied 2026-12-17)

After the first fully green run of the restructured workflow on PR #3 (run 50061709726), `main`
branch protection was applied with exactly one required context, `CI required`, `strict: true`,
`enforce_admins: true`, no required reviews, and force pushes and deletions refused. The shard
jobs and the classifier are not required contexts; the aggregator evaluates them.

## Decision record

```text
format=phase4-g5-linux-pr-ci-v1
decision=approved
owner_reply=My decision: pull-request CI is Linux only. macOS and Windows don't have to pass on every PR; they must pass before a release, and publishing must depend on them.
owner_reply_attribution=owner
decision_date=2026-12-17
repository=szTheory/superfriendo
workflow=.github/workflows/required.yml
workflow_sha256=42a03fa5ece7e937aa539724303fa942ebbca0d4d82cac06b91d4168e1f65ea4
runner_label=ubuntu-24.04
runner_arch=X64
required_context=CI required
pr_ci=linux-only
platform_gate=weekly-on-main-change
release_publish=owner-gated
shard_count=3
required_jobs=5
workflow_triggers=push-main,pull-request-main,workflow_dispatch
push_paths_ignore=none
checkout_action_sha=3d3c42e5aac5ba805825da76410c181273ba90b1
upload_action_sha=cf430e030ddbb5b0abf93d22962f4752f3646cd9
download_action_sha=d3f86a106a0bac45b974a628896c90dbdf5c8093
linux_llvm_manifest=checks/ci-toolchain-linux.sha256
wasmtime_linux_asset=wasmtime-v50.0.1-x86_64-linux.tar.xz
wasmtime_linux_asset_sha256=685466455dd42a14774a86c36c8f2e45cbb9bd6d92a850139315df60a75498a5
kitware_key_fingerprint=4DBEBE3EEC96E7B8C6EC5BE99E92FDC6C5B9BA75
release_assets_file=checks/release-assets.expected
supersedes=runtime-window-one-shot-model
```
