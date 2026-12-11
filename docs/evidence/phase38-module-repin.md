# Phase 38 exact-module re-pin (2026-12-11)

Tracked provenance for the exact Libretro module after the Phase 36 rename to the
`superfriendo` surface and the Phase 38 W-1 live-guest coverage. The values below
are copied from the `ARTIFACT-IDENTITY` and `SRAM-FIXTURE-IDENTITY` lines printed
by the recorded command on the recorded source commit. No value was hand-transcribed
from an earlier phase and no build output or private path is committed.

Scope: owner-local, L4 diagnostic/model evidence for the exact built artifact.
This record does not claim commercial compatibility, hardware accuracy, a browser
target or a release.

## Source

- source commit: `80a7085a6a4078f03e3baf4e68becd2fd3ce97a2`
- command: `/bin/bash checks/libretro-contract.sh --case sram`
- host: macOS arm64
- date: 2026-12-11

The contract builds the relocated package and the exact module from the current
source, runs the 13-case SRAM contract against that module, and prints one
`ARTIFACT-IDENTITY` line on success. The Phase 36 rename (`xkq` -> `superfriendo`
across the public surface, the 25 `retro_*` exports unchanged) changes the module
identity, so this re-pin supersedes the Phase 33 value. The W-1 live-guest work
changed only the mock frontend and the boot check, not the module source, so it is
folded into this single pin.

## Reproducible identity

The module SHA-256 is the candidate-identity gate. It is reproducible from the
same source and the recorded command.

| field | value |
|-------|-------|
| `module_sha256` (Phase 33, superseded) | `5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1` |
| `module_sha256` (Phase 38, live pin) | `3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867` |
| `fixture_sha256` (S0 PASS content) | `a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a` |
| `fixture_bytes` | `32768` |
| `header_revision` | `ae22debd425c33fe355ac2e51d9a140d7e8b3fa6` |
| `header_sha256` | `469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da` |
| frontend version | `1.22.2` |

The frontend under test is the owner's installed RetroArch,
`/Applications/RetroArch.app`, `CFBundleShortVersionString` `1.22.2`, arm64.

## Run-specific evidence

The package manifest is a build product of the recorded run. It is recorded as
run-specific evidence, not as a reproducible gate; the SRAM contract proves the
module against the relocated package that produced it.

| field | value |
|-------|-------|
| `package_manifest_sha256` | `04db4d68640eb9d7bffb992cdd2aee3c3faa5e8dd04f61ccc3278f97ab80787e` |

## Fixture identities

Both SRAM fixtures are original, generated build-only content from
`fixtures/s0/diag-cart.spec` by `scripts/gen-cart.sh`.

```
SRAM-FIXTURE-IDENTITY: id=cart-sram-pass bytes=32768 sha256=19d0d6f5a67bf6ae039985772b32e9dca15b1651f94edf8d0953b6b6d4a7cbee source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=3930e6dd579680a545ac3eb0a16244f7b9bfa7504ab8165d1328c2e38583d0e7
SRAM-FIXTURE-IDENTITY: id=cart-sram-fail bytes=32768 sha256=b25894554f148b808f005363d0456f638d00480a04d95c19042e438e68bc99f9 source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=3930e6dd579680a545ac3eb0a16244f7b9bfa7504ab8165d1328c2e38583d0e7
```

The two live ROMs consumed by the W-1 boot cases are original build-only content
from `fixtures/boot/boot-guest.s` (the `VARIANT_LIVE` and `VARIANT_LIVE_CONTROL`
arms) by `scripts/build-boot.sh`, pinned in the committed pin files:

| pin file | variant | rom_sha256 |
|----------|---------|------------|
| `fixtures/boot/rom-live.sha256` | `boot-live` | `da0778a66bdfcb9a39349660993baf4b2d2a8fedfb127f4dbeec3b8f9c135afa` |
| `fixtures/boot/rom-live-control.sha256` | `boot-live-control` | `411a1c900edabebcd7db9b6bdb9496381905eae2fb0f93c953f6e67c87fb80c7` |

## ARTIFACT-IDENTITY line (verbatim)

```
ARTIFACT-IDENTITY: module_sha256=3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867 package_manifest_sha256=04db4d68640eb9d7bffb992cdd2aee3c3faa5e8dd04f61ccc3278f97ab80787e fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

## Contract result

All 13 SRAM cases pass (`1..13`, no `not ok`), the completion line prints
`PASS: exact module SRAM contract cases completed`, and
`SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass` confirms the
module identity did not move during the run.

## W-1 live-guest coverage

The v1.7 audit W-1 gap was that the extended `boot-live` guest (motion, colour,
non-silent audio) was proven through the exact module only by the owner-observed
run, not automatically. `checks/libretro-boot.sh` now runs `--case boot-live`
(121 frames: direct-core report/progress/input/audio-count, whole last frame, the
hand-derived colour step at `video.f16`/`f17`, the motion at `video.f119`/`f120`,
unchanged BG3/backdrop pixels, and at least 60,000 non-silent audio frames) and
`--case boot-live-control` (the static/muted control: same direct-core signals and
whole frame, silence, and no colour step or motion) through this exact module. The
`live-colour`, `live-motion` and `live-tone` mutations and the
`boot-live-control-control` case prove neither live case is vacuous.

## Supersession

This re-pin supersedes the Phase 33 pin
`5f4db6c1cc763a4ddf89bb4d92228d770619f54ef3b5a35611597473f79809a1` and, through
it, the earlier Phase 29, Phase 25 and Phase 19 pins. The Phase 33 document
(`docs/evidence/phase33-module-repin.md`) and any claim or envelope that cites it
stay append-only history; this record states the supersession and does not rewrite
them. The previous module name `xkq_libretro.dylib` is superseded by
`superfriendo_libretro.dylib`. Phase 39/40 own any claim or envelope update and the
public preview; this record makes no release, tag or claim change.

A candidate carrying the Phase 33, Phase 29, Phase 25 or Phase 19 hash is no longer
accepted: it refuses with `runtime.candidate-invalid` before install, spawn or any
owner effect. The live pin is asserted by
`test_phase38_module_repin_provenance_matches_the_pin`; the Phase 33 provenance test
is frozen to its own literal.

## Re-run on the re-pinned module

Date: 2026-12-11 (UTC). Host: macOS arm64. Every command runs on the clean
post-pin commit against the module SHA-256
`3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867`. Each contract
invocation prints the same `module_sha256` for the source it built; the
`package_manifest_sha256` is the run-specific build product and is not a gate.

The printed `module_sha256` from the re-run `--case sram` equals
`TESTED_MODULE_SHA256`:

- `TESTED_MODULE_SHA256` (recorded pin): `3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867`
- `--case sram` printed `module_sha256`: `3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867`
- compared pair: equal (`PIN == RUN`)

| # | command | exit | result |
|---|---------|------|--------|
| 1 | `bash checks/libretro-boot.sh` | 0 | pending Task 4 |
| 2 | `bash checks/libretro-boot.sh --control` | 1 (expected) | pending Task 4 |
| 3 | `bash checks/libretro-contract.sh --case lifecycle` | 0 | pending Task 4 |
| 4 | `bash checks/libretro-contract.sh --case sram` | 0 | pending Task 4 |
| 5 | `bash checks/libretro-link.sh` | 0 | pending Task 4 |
| 6 | `bash checks/phase21-transaction-controls.sh` | 0 | pending Task 4 |
| 7 | `bash scripts/check.sh --lane owner-local --out <out-of-tree>` | 0 | pending Task 4 |
| 8 | `bash scripts/check.sh --lane required --require-clean --out <out-of-tree>` | 0 | pending Task 4 |
| 9 | `cd checks && python3 -B -m unittest phase21_transaction_test.OwnerSmokeBridgeTests phase21_transaction_test.TransactionRecoveryTests` | 0 | pending Task 4 |

No source change is made during or after this re-run: the only edits after the pin
are the evidence record and the `checks/` provenance test, so the tree stays clean
and the recorded pin remains valid for the owner-local and required lanes.
