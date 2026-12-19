# Release notes

One markdown file per release, named after the tag: `docs/release-notes/<tag>.md`. The release
workflow passes the file to `gh release create --notes-file`, so the notes live in the release body
and are never an asset. A missing notes file refuses the publish, and a notes file never enters the
seven-name asset set in `checks/release-assets.expected`.

Phase 66 records the convention. Phase 68 adds `v0.1.0-preview.10.md` for the next preview release,
and later releases add their own `<tag>.md` in the commit that cuts the tag.

The notes are prose, not a claim: the release body repeats the scope note and makes no
compatibility, hardware-accuracy, timing or audio-fidelity statement. See `docs/release.md` for the
full release contract.
