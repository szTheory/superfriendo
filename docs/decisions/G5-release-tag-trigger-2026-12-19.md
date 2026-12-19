# G5 amendment 2026-12-19: release tag trigger, preflight and notes file

**Owner decision 2026-12-19 (owner-direct).** The owner directed that releases are cut through
GitHub Actions with CI/CD, that Linux ships with the next release, and that the release workflow
be a real tag-triggered pipeline rather than a manual owner-assembled one. Verbatim:

> we want to be cutting new releases for all the systems and stuff using CI CD ... next time we
> cut a release, we need to definitely cut the Linux release as well. Not just Mac.

and, on the release handoff:

> My Steam Deck is the main playtest target, so please make a verified Linux x86-64 core part of
> the release handoff.

This is the one authorised workflow amendment scoped by the Phase 66 roadmap. It changes exactly
one workflow file; `checks/ci-workflow.sh` is updated to pin the new shape, which is checker
maintenance, not a second workflow edit.

Authority: owner decision 2026-12-19 (owner-direct), recorded above.

## What changed, and only this

- `.github/workflows/release.yml` gains the real trigger `push: tags: ['v*']` alongside the
  existing `workflow_dispatch` tag input. The resolved tag is `${{ inputs.tag || github.ref_name }}`
  everywhere; the checkout ref is `${{ inputs.tag || github.ref }}`.
- A new `preflight` job (`ubuntu-24.04`, five minutes) runs before the platform gates. It checks
  out the tag without persisted credentials, then refuses: a tag that is not `v*`; a tag with
  characters outside `[0-9A-Za-z._-]`; a tag absent from `origin`; a tag commit that is not `HEAD`
  (a moved tag); an existing *release* (`gh release view`, with a clear not-found proceeding and
  any other error failing closed); a dirty worktree; a missing `docs/release-notes/<tag>.md`; and
  an asset list that is not exactly seven names or contains a notes asset.
- `linux`, `macos` and `windows` gain `needs: preflight`. `publish` gains
  `needs: [preflight, linux, macos, windows]` and includes `preflight` in its result loop, so a
  skipped or cancelled preflight refuses the publish.
- The `linux` and `macos` staging steps replace the "build/release is absent" refusal with
  `/bin/bash scripts/release.sh --platform linux-x86_64 --version "$TAG"` and
  `--platform macos-arm64 --version "$TAG"`. The required lane still reruns first, and the staged
  `.info` carries the resolved tag on both triggers.
- The final create adds the reviewed body: `gh release create "$TAG" --prerelease --verify-tag
  --title "$TAG" --notes-file "docs/release-notes/$TAG.md" "$RUNNER_TEMP"/release/*`. The notes
  are never an asset.
- `checks/ci-workflow.sh` pins the five-job shape, the exact trigger line, the preflight
  fragments, the staging hand-off, the notes file and the new `needs` shape, and adds four
  negative controls (commented trigger, duplicated trigger, removed preflight, removed notes
  file, wrong needs). Its selftest was red before this amendment
  (`ci.workflow.fragment-count:tags::0`) and is green after it.

## Safety properties unchanged

- `contents: read` stays at the workflow top; `contents: write` stays only on `publish`.
- No secrets, no cache, no workflow-level `container:`, no `continue-on-error`, no `|| true`.
- The owner gate `vars.RELEASE_OWNER_APPROVED=true` is unchanged and still the last check before
  the create.
- The downloaded-byte verification, the combined `SHA256SUMS`, the exact seven-name diff against
  `checks/release-assets.expected` and `--prerelease --verify-tag` are unchanged.
- The seven-name asset set is unchanged; the packaging pipeline is now implemented and staged by
  `scripts/release.sh`, so the platform gates no longer refuse at staging.
- No check, control or inventory row was weakened or skipped.

## No other workflow

`other_workflow_changed=none`: `.github/workflows/required.yml` and
`.github/workflows/platform-gate.yml` are byte-identical to the tree bound by
`docs/decisions/G5-linux-pr-ci-2026-12-17.md`.

## Residual

This record authorises the workflow shape, not a publication. No tag, release, publication or push
was created by this amendment. The next preview release is Phase 68 and needs the owner's explicit
yes; the release notes file for that tag is added in the commit that cuts it.

## Decision record

```text
format=phase4-g5-release-tag-trigger-v1
decision=approved
owner_reply=we want to be cutting new releases for all the systems and stuff using CI CD ... next time we cut a release, we need to definitely cut the Linux release as well. Not just Mac.
owner_reply_attribution=owner
decision_date=2026-12-19
repository=szTheory/superfriendo
workflow=.github/workflows/release.yml
workflow_sha256=4745e1db6a19c415056141f1de86500d740e52085ffd4146f6fd1b3657e09045
workflow_triggers=push-tag-v-prefix,workflow_dispatch-tag-input
release_preflight=refuse-unsafe-absent-moved-tag-existing-release-dirty-tree-missing-notes-wrong-asset-set
release_staging=scripts/release.sh-platform-with-resolved-tag
release_body=docs/release-notes-tag-md-notes-file
owner_gate=vars.RELEASE_OWNER_APPROVED
contents_read_top=yes
contents_write_publish_only=yes
downloaded_byte_verification=yes
combined_sha256sums=yes
seven_name_diff=yes
prerelease_verify_tag=yes
release_assets_file=checks/release-assets.expected
other_workflow_changed=none
supersedes=manual-owner-assembled-preview-release
```
