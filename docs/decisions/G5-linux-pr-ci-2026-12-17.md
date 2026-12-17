# G5 amendment: Linux-only pull-request CI (2026-12-17)

**Status:** owner decision recorded 2026-12-17. This amendment changes the CI policy in
`G5-hosting.md`; it does not authorize a release, a publication job, new secrets, or a
change to the required lane's evidence claims.

## Owner decision (quoted)

> "My decision: pull-request CI is Linux only. macOS and Windows don't have to pass on
> every PR; they must pass before a release, and publishing must depend on them. Also run
> them nightly or weekly when main has changed, unless you find a reason not to. A Mac app
> or host may keep a path-filtered Mac job."

Steps 0 and 1 of the accompanying cross-project-lessons note are authorized through the
normal pull-request flow. Existing stops remain: no release or publication is authorized
by this amendment, no device or physical test, no commercial ROM, no new dependency.

## What changes from G5-hosting.md

| Field | Before | After |
|---|---|---|
| Pull-request runner | `macos-15` (two shards) | `ubuntu-24.04` (required lane, three shards) |
| Trigger filters | `paths-ignore: .planning/**` on push and PR | none; a fail-closed classifier job decides heavy vs light |
| Required context | the two shard jobs (never configured in branch protection) | one always-run `CI required` aggregator |
| macOS gate | every PR | platform gate: weekly when `main` changed, manual dispatch, and release |
| Windows gate | none | platform gate (scope is an owner decision; see below) |
| Release | manual, no workflow | publish job that `needs:` every platform gate and fails on a missing asset (owner-gated) |
| Branch protection | none (verified 404, no rulesets) | `CI required` only, applied after the new workflow has run once |

## Required before the workflow flip

The Linux port is not a YAML-only change. The adversarial review confirmed two traps:

1. **The facade section gate must use the ELF parser.** `checks/facade-imports.sh` calls
   `purity_sections_macho`, which shells out to `size -m`. GNU `size` rejects `-m`; the
   output is empty and the "no mutable static" gate passes vacuously. The port must call
   `purity_sections_elf` explicitly.
2. **The mutation expectations are Mach-O-shaped.** `checks/core-purity-mutations.sh`
   requires `macho-*` findings for eight classes. The ELF port must rewrite the expected
   tokens (`purity.float`, `purity.section`, `purity.opcode`) without dropping a class.

Also required: a Linux branch in `scripts/ci-environment.sh` (bash version, host pair,
clang/LLVM, `sha256sum` fallbacks), a Linux Wasmtime asset, and a pinned LLVM 21.1.8
acquisition. No upstream Linux x86_64 tarball exists for 21.1.8; the cheapest honest
route is apt.llvm.org with a checked-in sha256 manifest, which trusts the repository
signature. A digest-pinned container is the stricter alternative.

`checks/ci-workflow.sh` pins the current workflow exactly (two jobs, `macos-15`, the
trigger block, the G5 binding). It must be rewritten and its selftest fixtures updated in
the same change, or the scheduled `ci-workflow` row goes red.

## Branch protection (to apply after one successful PR run)

```json
{
  "required_status_checks": { "strict": true, "contexts": ["CI required"] },
  "enforce_admins": true,
  "required_pull_request_reviews": null,
  "restrictions": null,
  "required_linear_history": false,
  "allow_force_pushes": false,
  "allow_deletions": false,
  "required_conversation_resolution": true
}
```

Only `CI required` is listed. Listing a shard job would block every PR in which that job
is skipped. `strict: true` requires branches to be up to date. `enforce_admins: true`
removes the owner's emergency bypass; that is the owner's choice.

## What this amendment does not settle

- Release authority: a publish job with `contents: write` and an expected-platform
  manifest is new authority. The preview authorization covers a manual preview release,
  not an automated release gate.
- Windows scope: there is no Windows artifact or batch lane. A compile-only job is a
  probe, not a required lane.
- LLVM acquisition trust on Linux (apt.llvm.org vs a pinned container).
- PR-time purity coverage: ELF-only purity means a Mach-O-only regression is caught at
  release, not on the PR. Accept explicitly or keep a path-filtered macOS job.
- Pushing the 53 source and 105 planning commits that are ahead of their remotes.
