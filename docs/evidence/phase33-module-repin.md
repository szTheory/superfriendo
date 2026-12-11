# Phase 33 exact-module re-pin (2026-12-11)

Tracked provenance for the exact Libretro module that the Phase 34 owner-observed
live run consumes. The values below are copied from the `ARTIFACT-IDENTITY` and
`SRAM-FIXTURE-IDENTITY` lines printed by the recorded command on the recorded
source commit. No value was hand-transcribed from an earlier phase and no build
output or private path is committed.

Scope: owner-local, L4 diagnostic/model evidence for the exact built artifact.
This record does not claim commercial compatibility, hardware accuracy, a
browser target or a release.

## Source

- source commit: `61cc2400a3ddb55970695a77e5e1d1a6bbc8fea3`
- command: `/bin/bash checks/libretro-contract.sh --case sram`
- host: macOS arm64
- date: 2026-12-11

The contract builds the relocated package and the exact module from the current
source, runs the 13-case SRAM contract against that module, and prints one
`ARTIFACT-IDENTITY` line on success. The Phase 33 capture-surface change
(`XKQ_LIBRETRO_FRAME_EXPORT_AT`, `XKQ_LIBRETRO_AUDIO_EXPORT_S16LE` + `_RUNS`, and
the one-shot `xkq:fault` line) changes the module identity, so this re-pin
supersedes the Phase 29 value.

## Reproducible identity

The module SHA-256 is the candidate-identity gate. It is reproducible from the
same source and the recorded command.

| field | value |
|-------|-------|
| `module_sha256` (Phase 29, superseded) | `4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f` |
| `module_sha256` (Phase 33, live pin) | `5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1` |
| `fixture_sha256` (S0 PASS content) | `a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a` |
| `fixture_bytes` | `32768` |
| `header_revision` | `ae22debd425c33fe355ac2e51d9a140d7e8b3fa6` |
| `header_sha256` | `469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da` |
| frontend version (Phase 34) | `1.22.2` |

The Phase 34 frontend under test is the owner's installed RetroArch,
`/Applications/RetroArch.app`, `CFBundleShortVersionString` `1.22.2`, arm64.

## Run-specific evidence

The package manifest is a build product of the recorded run. It is recorded as
run-specific evidence, not as a reproducible gate; the SRAM contract proves the
module against the relocated package that produced it.

| field | value |
|-------|-------|
| `package_manifest_sha256` | `6f209567a67a45da5938a3df7da52e17feaa2ec7b7e01f659e6ec6d4cf290acd` |

## Fixture identities

Both SRAM fixtures are original, generated build-only content from
`fixtures/s0/diag-cart.spec` by `scripts/gen-cart.sh`.

```
SRAM-FIXTURE-IDENTITY: id=cart-sram-pass bytes=32768 sha256=19d0d6f5a67bf6ae039985772b32e9dca15b1651f94edf8d0953b6b6d4a7cbee source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=9152fd84adeb47aaef01d6b9b62ad141930d024bbf5892554042cbd170d68f5a
SRAM-FIXTURE-IDENTITY: id=cart-sram-fail bytes=32768 sha256=b25894554f148b808f005363d0456f638d00480a04d95c19042e438e68bc99f9 source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=9152fd84adeb47aaef01d6b9b62ad141930d024bbf5892554042cbd170d68f5a
```

## ARTIFACT-IDENTITY line (verbatim)

```
ARTIFACT-IDENTITY: module_sha256=5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1 package_manifest_sha256=6f209567a67a45da5938a3df7da52e17feaa2ec7b7e01f659e6ec6d4cf290acd fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

## Contract result

All 13 SRAM cases pass (`1..13`, no `not ok`), the completion line prints
`PASS: exact module SRAM contract cases completed`, and
`SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass` confirms the
module identity did not move during the run.

## Supersession

This re-pin supersedes the Phase 29 pin
`4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f`. The Phase 29
document (`docs/evidence/phase29-module-repin.md`) and any claim or envelope that
cites it stay append-only history; this record states the supersession and does
not rewrite them. Phase 35 (CLOSE-02) decides whether the claim or capability
envelope is regenerated.

A candidate carrying the Phase 29, Phase 25 or Phase 19 hash is no longer
accepted: it refuses with `runtime.candidate-invalid` before install, spawn or
any owner effect. The live pin is asserted by
`test_phase33_module_repin_provenance_matches_the_pin`; the Phase 29 provenance
test stays frozen to its own literal.
