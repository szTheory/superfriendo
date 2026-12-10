# Phase 29 exact-module re-pin (2026-12-09)

Tracked provenance for the exact Libretro module that the Phase 29 observation
path pins. The values below are copied from the `ARTIFACT-IDENTITY` and
`SRAM-FIXTURE-IDENTITY` lines printed by the recorded command on the recorded
source commit. No value was hand-transcribed from an earlier phase and no build
output or private path is committed.

Scope: owner-local, L4 diagnostic/model evidence for the exact built artifact.
This record does not claim commercial compatibility, hardware accuracy, a
browser target or a release.

## Source

- source commit: `d260b8f89af6951ab6da90a4d2ecfb2789ecdf0a`
- command: `/bin/bash checks/libretro-contract.sh --case sram`
- host: macOS arm64
- date: 2026-12-09

The contract builds the relocated package and the exact module from the current
source, runs the 13-case SRAM contract against that module, and prints one
`ARTIFACT-IDENTITY` line on success. The Phase 29 adapter change
(`XKQ_LIBRETRO_FRAME_EXPORT_RGB565` sidecar export) changes the module identity,
so this re-pin supersedes the Phase 25 value.

## Reproducible identity

The module SHA-256 is the candidate-identity gate. It is reproducible from the
same source and the recorded command.

| field | value |
|-------|-------|
| `module_sha256` | `fec6b95c44e6ef7e5dd38f4b141ed0df9938375209bed3c36c6b2b58810e8f26` |
| `fixture_sha256` (S0 PASS content) | `a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a` |
| `fixture_bytes` | `32768` |
| `header_revision` | `ae22debd425c33fe355ac2e51d9a140d7e8b3fa6` |
| `header_sha256` | `469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da` |

## Run-specific evidence

The package manifest is a build product of the recorded run. It is recorded as
run-specific evidence, not as a reproducible gate; the SRAM contract proves the
module against the relocated package that produced it.

| field | value |
|-------|-------|
| `package_manifest_sha256` | `0b9dc1dcff3b4a19246e41ba3b5b5a4eb2841df6e26a10330d9aa6f50058879e` |

## Fixture identities

Both SRAM fixtures are original, generated build-only content from
`fixtures/s0/diag-cart.spec` by `scripts/gen-cart.sh`.

```
SRAM-FIXTURE-IDENTITY: id=cart-sram-pass bytes=32768 sha256=19d0d6f5a67bf6ae039985772b32e9dca15b1651f94edf8d0953b6b6d4a7cbee source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=9152fd84adeb47aaef01d6b9b62ad141930d024bbf5892554042cbd170d68f5a
SRAM-FIXTURE-IDENTITY: id=cart-sram-fail bytes=32768 sha256=b25894554f148b808f005363d0456f638d00480a04d95c19042e438e68bc99f9 source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=9152fd84adeb47aaef01d6b9b62ad141930d024bbf5892554042cbd170d68f5a
```

## ARTIFACT-IDENTITY line (verbatim)

```
ARTIFACT-IDENTITY: module_sha256=fec6b95c44e6ef7e5dd38f4b141ed0df9938375209bed3c36c6b2b58810e8f26 package_manifest_sha256=0b9dc1dcff3b4a19246e41ba3b5b5a4eb2841df6e26a10330d9aa6f50058879e fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

## Contract result

All 13 SRAM cases pass (`1..13`, no `not ok`), the completion line prints
`PASS: exact module SRAM contract cases completed`, and
`SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass` confirms the
module identity did not move during the run.

The prior Phase 25 pin
`168e189c4e5800ebe95c3cb07e46041456c0df81255a9786398b20cf56f76221` is no
longer accepted: a candidate carrying that hash refuses with
`runtime.candidate-invalid` before install, spawn or any owner effect.
