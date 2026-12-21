# The release channel

**Authority:** owner decision 2026-12-19. The owner directed that releases are cut through GitHub
Actions with CI/CD from now on and that the Linux x86_64 pair ships with the macOS arm64 pair; the
Steam Deck is the main playtest target, and Windows remains a compile-only gate rather than a
release asset.

The executable contract is `scripts/release.sh`. The asset set is pinned by
`checks/release-assets.expected`. The release workflow amendment is recorded in
`docs/decisions/G5-release-tag-trigger-2026-12-19.md`, with the hosting decision in
`docs/decisions/G5-hosting.md`. Identifier history is in `docs/rename-map.md`.

## The seven release assets

Every release carries exactly these seven names. A missing, extra or renamed asset refuses the
publish; a notes file is never an asset.

| Asset | Platform | Kind |
|-------|----------|------|
| `libsuperfriendo-linux-x86_64.so` | Linux x86_64 | module |
| `libsuperfriendo-linux-x86_64.info` | Linux x86_64 | metadata |
| `libsuperfriendo-macos-arm64.dylib` | macOS arm64 | module |
| `libsuperfriendo-macos-arm64.info` | macOS arm64 | metadata |
| `SHA256SUMS` | all | combined checksums |
| `LICENSE` | all | license text |
| `NOTICE` | all | provenance and third-party notice |

The platform pair is built by one command per host: `scripts/release.sh --platform linux-x86_64`
or `--platform macos-arm64`. The Linux build runs natively on a host whose glibc is 2.33 or older
and otherwise re-executes inside a digest-pinned `debian:bookworm-slim` container; the macOS build
runs natively on arm64.

## Asset name vs install name

RetroArch and ES-DE locate a core by file name, so the distributed asset names carry the platform
while the installed names are fixed. Install the `_libretro` rename for both the module and its
`.info`; that rename is the standard install for both hosts.

| Distributed asset | Installed as |
|-------------------|--------------|
| `libsuperfriendo-linux-x86_64.so` | `superfriendo_libretro.so` |
| `libsuperfriendo-linux-x86_64.info` | `superfriendo_libretro.info` |
| `libsuperfriendo-macos-arm64.dylib` | `superfriendo_libretro.dylib` |
| `libsuperfriendo-macos-arm64.info` | `superfriendo_libretro.info` |

The Linux asset name and the install name differ for a frontend reason. RetroArch derives an info
id by truncating the core name at its last underscore unless the suffix is `_libretro`, so
`libsuperfriendo-linux-x86_64.so` would derive `libsuperfriendo-linux-x86` and would not find the
shipped `libsuperfriendo-linux-x86_64.info`. The macOS asset name has no underscore, so it derives
its full name and finds its `.info` directly; the standard install is still the `_libretro` rename,
which derives `superfriendo_libretro` and finds `superfriendo_libretro.info`. This is a naming
convention, not a compatibility statement.

## Install

RetroArch reads the module from its `cores` directory and metadata from its `info` directory, so
the two files go to separate places. The Steam Deck Flatpak keeps both under the application
config directory:

```sh
CORES="$HOME/.var/app/org.libretro.RetroArch/config/retroarch/cores"
INFO="$HOME/.var/app/org.libretro.RetroArch/config/retroarch/info"
install -m 0644 libsuperfriendo-linux-x86_64.so "$CORES/superfriendo_libretro.so"
install -m 0644 libsuperfriendo-linux-x86_64.info "$INFO/superfriendo_libretro.info"
```

The Steam Deck Flatpak module directory is
`~/.var/app/org.libretro.RetroArch/config/retroarch/cores` and its metadata directory is
`~/.var/app/org.libretro.RetroArch/config/retroarch/info`. On a desktop install the same two
commands apply with `CORES` set to `~/.config/retroarch/cores` and `INFO` set to
`~/.config/retroarch/info`. The example installs the `.info` in `info`, matching the directory
model above.

ES-DE uses the same RetroArch core directory; install the `_libretro` rename there as well so the
frontend and RetroArch resolve the same module and metadata.

## Version injection

The tracked `libretro/superfriendo_libretro.info` holds the sentinel
`display_version = "@VERSION@"`. `scripts/release.sh --version V` (or `GITHUB_REF_NAME` in the
workflow) replaces the sentinel in the staged copies only; the tracked file keeps the sentinel so
it stays stable across milestones. The staged `.info` must contain zero sentinels and exactly one
`display_version`. `SHA256SUMS-<platform>` is computed after injection.

## Provenance and notes in the release body

Release notes live in `docs/release-notes/<tag>.md` and are passed to `gh release create` with
`--notes-file`. They are never an asset and never enter the seven-name set. The release body also
carries the provenance record: the source commit, the per-platform artifact identity line and the
combined `SHA256SUMS`.

## Claim boundary

The release channel produces artifacts; it makes no compatibility, hardware-accuracy, timing or
audio-fidelity claim. The published pre-releases are experimental and carry the scope note in
`docs/decisions/public-previews-2026-12-10.md`. No commercial ROM, private save, owner capture or
protected firmware is shipped or retained in the tree.

## Pointers

- `checks/release-assets.expected` — the authoritative seven-name set.
- `docs/decisions/G5-release-tag-trigger-2026-12-19.md` — the one authorised workflow amendment.
- `docs/decisions/G5-hosting.md` — the CI hosting decision chain.
- `docs/rename-map.md` — the identifier rename record.
