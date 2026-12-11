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

## Re-run on the re-pinned module

Date: 2026-12-11 (UTC). Host: macOS arm64. Every command ran on the clean
post-pin commit `ea10064` (`git status --porcelain` empty) against the module
SHA-256
`5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1`. Each
contract invocation prints the same `module_sha256` for the source it built; the
`package_manifest_sha256` below is the run-specific build product and is not a
gate.

The printed `module_sha256` from the re-run `--case sram` equals
`TESTED_MODULE_SHA256`:

- `TESTED_MODULE_SHA256` (recorded pin): `5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1`
- `--case sram` printed `module_sha256`: `5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1`
- compared pair: equal (`PIN == RUN`)

| # | command | exit | result |
|---|---------|------|--------|
| 1 | `bash checks/libretro-boot.sh` | 0 | `ok 1..6` guest/status/video/input/audio/refused-load; `ok 1 - libretro.boot-frame-export`, `boot-export-at`, `boot-audio-export`, `boot-fault-line`, `boot-fault-absence`, `boot-unset-identity`; `PASS: exact module delivered the boot-envelope guest report, progress, frame, input, audio and refused-load property from the relocated package (module sha256=5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1 bytes=159568)` |
| 2 | `bash checks/libretro-boot.sh --control` | 1 (expected) | every boot signal, frame-export, frame-at and audio-export control failed for its intended reason; final `FAIL-REASON: libretro.boot-control-detected every boot signal, frame-export, frame-at and audio-export control failed for its intended reason` |
| 3 | `bash checks/libretro-contract.sh --case lifecycle` | 0 | `1..4`, no `not ok`; `ok 1 - lifecycle.reentry_keeps_session` … `ok 4 - lifecycle.allocation_failures_recover`; `PASS: moved headless runner and exact module independently reproduced the S0 diagnostic signals` |
| 4 | `bash checks/libretro-contract.sh --case sram` | 0 | `1..13`, no `not ok`; `SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass`; `PASS: exact module SRAM contract cases completed`; printed `module_sha256=5f4db6c1...` equals the pin |
| 5 | `bash checks/libretro-link.sh` | 0 | `PRODUCT-EXPORTS: exact 25 pinned retro_* symbols`; `PRODUCT-DEPENDENCIES: system libraries only`; `PASS: optional arm64 Libretro module linked from the relocated normal package` |
| 6 | `cd checks && PYTHONDONTWRITEBYTECODE=1 python3 -B -m unittest phase21_transaction_test.OwnerSmokeBridgeTests phase21_transaction_test.TransactionRecoveryTests` | 0 | `Ran 98 tests`, `OK` |
| 7 | `/bin/bash scripts/check.sh --lane required --require-clean` | 0 | `check run=20261211T020916Z-43337 lane=required tree=9131d0b03ea64dbd worktree=clean`; `CHECK RESULT: PASS (55/55 required, 55 controls, lane=required) run=20261211T020916Z-43337` |

The re-run `ARTIFACT-IDENTITY` line from command 4 (module identity equal to the
pin; the package manifest is specific to this rebuild):

```
ARTIFACT-IDENTITY: module_sha256=5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1 package_manifest_sha256=ee85d6d7bc9eac7dd82a1afdffad11214e5f27e0f925a1c2f0f5332939829797 fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

No source change was made during or after this re-run: the only edits in this
plan after the pin are the evidence record and the `checks/` provenance test, so
the tree stays clean and the recorded pin remains valid for the Phase 34 live
run. The export path used by the boot case lives only in the check's task-owned
temporary directory; no frame bytes, exported file or private path is recorded
here.
