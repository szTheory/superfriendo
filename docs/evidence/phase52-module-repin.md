# Phase 52 exact-module re-pin (2026-12-15)

Tracked provenance for the exact Libretro module after the v1.11 core changes.
The live values below are copied from the `ARTIFACT-IDENTITY` and
`SRAM-FIXTURE-IDENTITY` lines printed by the recorded command on the recorded
source commit; no live module, fixture or header value was hand-transcribed from
an earlier phase. The superseded Phase 48 `module_sha256` row is quoted history
from the Phase 48 record, and the frontend version is owner-local context that is
not re-checked in this phase. No build output or private path is committed.

Scope: owner-local, L4 diagnostic/model evidence for the exact built artifact.
This record does not claim commercial compatibility, hardware accuracy, a browser
target or a release.

## Source

- source commit: `1e0f065c42778da1172e00127fee36ff9b6c643b`
- command: `/bin/bash checks/libretro-contract.sh --case sram`
- host: macOS arm64
- date: 2026-12-15

The contract builds the relocated package and the exact module from the current
source, runs the 13-case SRAM contract against that module, and prints one
`ARTIFACT-IDENTITY` line on success. The pinned source commit contains the Phase
49 `$2180-$2183` WRAM data-port fix (writes route to the WRAM port before the PPU
dispatch, the 17-bit address with one-byte transfer, post-increment and 0x1FFFF
wrap, and the port address serialized in the first former HDMA reserved word with
the state size unchanged) and every Phase 50/51 corner change (Mode 5/6 16x16
tiles, EXTBG, Mode 6 hires colour math, Mode 7 OBJ colour math and mosaic), so a
single re-pin folds them in. This re-pin supersedes the Phase 48 value and is the
last source-affecting step of v1.11.

## Reproducible identity

The module SHA-256 is the candidate-identity gate. It is reproducible from the
same source and the recorded command.

| field | value |
|-------|-------|
| `module_sha256` (Phase 48, superseded) | `17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c` |
| `module_sha256` (Phase 52, live pin) | `ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac` |
| `fixture_sha256` (S0 PASS content) | `a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a` |
| `fixture_bytes` | `32768` |
| `header_revision` | `ae22debd425c33fe355ac2e51d9a140d7e8b3fa6` |
| `header_sha256` | `469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da` |
| frontend version | `1.22.2` |

The frontend version is the owner's installed RetroArch, `1.22.2`, arm64. It is
recorded here as owner-local context only and is not re-checked in this phase.

## Run-specific evidence

The package manifest is a build product of the recorded run. It is recorded as
run-specific evidence, not as a reproducible gate; the SRAM contract proves the
module against the relocated package that produced it.

| field | value |
|-------|-------|
| `package_manifest_sha256` | `3a9c156bec026f6c2ed76be72133889663a4a6b319ab5f29a29332d54bad5242` |

## Fixture identities

Both SRAM fixtures are original, generated build-only content from
`fixtures/s0/diag-cart.spec` by `scripts/gen-cart.sh`.

```
SRAM-FIXTURE-IDENTITY: id=cart-sram-pass bytes=32768 sha256=19d0d6f5a67bf6ae039985772b32e9dca15b1651f94edf8d0953b6b6d4a7cbee source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=3930e6dd579680a545ac3eb0a16244f7b9bfa7504ab8165d1328c2e38583d0e7
SRAM-FIXTURE-IDENTITY: id=cart-sram-fail bytes=32768 sha256=b25894554f148b808f005363d0456f638d00480a04d95c19042e438e68bc99f9 source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=3930e6dd579680a545ac3eb0a16244f7b9bfa7504ab8165d1328c2e38583d0e7
```

## ARTIFACT-IDENTITY line (verbatim)

```
ARTIFACT-IDENTITY: module_sha256=ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac package_manifest_sha256=3a9c156bec026f6c2ed76be72133889663a4a6b319ab5f29a29332d54bad5242 fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

## Contract result

All 13 SRAM cases pass (`1..13`, no `not ok`), the completion line prints
`PASS: exact module SRAM contract cases completed`, and
`SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass` confirms the
module identity did not move during the run.

## Supersession

This re-pin supersedes the Phase 48 pin
`17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c` and, through
it, the earlier Phase 38 (`3ab718b8...`), Phase 33 (`5f4db6c1...`), Phase 29
(`4ad83cf6...`), Phase 25 (`168e189c...`) and Phase 19 (`ee49f723...`) pins. The
Phase 48 document (`docs/evidence/phase48-module-repin.md`) and every earlier
record and capability-envelope section stay append-only history; this record
states the supersession and does not rewrite them.

A candidate carrying the Phase 48, Phase 38, Phase 33, Phase 29, Phase 25 or
Phase 19 hash is no longer accepted: it refuses with `runtime.candidate-invalid`
before install, spawn or any owner effect. The live pin is asserted by
`test_phase52_module_repin_provenance_matches_the_pin`; the Phase 48 and Phase 38
provenance tests are frozen to their own literals.

## Re-run on the re-pinned module

Date: 2026-12-15 (UTC). Host: macOS arm64 (18 CPUs). Every command ran on the
clean post-pin commit `791071308b0b4dd387f855fe9e960e82db179073`
(`git status --porcelain` empty) against the module SHA-256
`ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac`. The module
source commit is `1e0f065c42778da1172e00127fee36ff9b6c643b`; the later re-run
commit changes only `docs/`, not the module source, so the module identity is
unchanged. Each contract invocation prints the same `module_sha256` for the source
it built; the `package_manifest_sha256` is the run-specific build product and is
not a gate.

The printed `module_sha256` from the re-run `--case sram` equals
`TESTED_MODULE_SHA256`:

- `TESTED_MODULE_SHA256` (recorded pin): `ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac`
- `--case sram` printed `module_sha256`: `ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac`
- compared pair: equal (`PIN == RUN`)

| # | command | exit | result |
|---|---------|------|--------|
| 1 | `/bin/bash checks/libretro-contract.sh --case sram` | 0 | `1..13`, no `not ok`; `SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass`; `PASS: exact module SRAM contract cases completed`; printed `module_sha256=ff7a7494...` equals the pin |
| 2 | `/bin/bash scripts/check.sh --lane owner-local --out <out-of-tree>` | 0 | `CHECK RESULT: PASS (12/12 required, 12 controls, lane=owner-local) run=20261215T200447Z-7290`; `libretro-link`, `libretro-contract`, `libretro-boot`, `boot-build`, `boot-cases`, `boot-replay`, `boot-live`, `scenario-build`, `scenario-replay`, `prism-build`, `prism-replay` and `phase25-decoy-rehearsal` all `PASS`; real wall time 157 s |
| 3 | `/bin/bash scripts/check.sh --lane required --require-clean --out <out-of-tree>` | 0 | `check run=20261215T200729Z-93100 lane=required tree=e126c8ec3f31a1b9 worktree=clean`; `CHECK RESULT: PASS (56/56 required, 56 controls, lane=required)`; real wall time 206 s, 1-minute load 14.94 before / 26.38 after |

The re-run `ARTIFACT-IDENTITY` line from command 1 (module identity equal to the
pin; the package manifest is specific to this rebuild):

```
ARTIFACT-IDENTITY: module_sha256=ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac package_manifest_sha256=cbfce08f4a8b9434933456ab630c4d1b204ab206d09b2f3fbf60ca93db0587aa fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

No module source change is made during or after this re-run: the only edits after
the pin are the evidence record and the capability-envelope append, so the module
identity stays `ff7a7494...`, `git diff --stat -- libretro/ c/core/ c/facade/
include/` is empty, the 25 `retro_*` exports are unchanged and
`sizeof(superfriendo_core_sys) == 529792` still compiles.

**Lane-budget observation (tech debt, not a gate).** This required-lane run
measured 206 s at a 1-minute load of 14.94 before / 26.38 after: under the 240 s
loaded ceiling and over the 150 s reported idle target. Both figures are reported
targets, not enforced gates. No ceiling, timeout, lane row or inventory was
edited; a future lane-affecting change should re-measure.

