# Phase 48 exact-module re-pin (2026-12-12)

Tracked provenance for the exact Libretro module after the v1.9 and v1.10 core
changes. The values below are copied from the `ARTIFACT-IDENTITY` and
`SRAM-FIXTURE-IDENTITY` lines printed by the recorded command on the recorded
source commit. No value was hand-transcribed from an earlier phase and no build
output or private path is committed.

Scope: owner-local, L4 diagnostic/model evidence for the exact built artifact.
This record does not claim commercial compatibility, hardware accuracy, a browser
target or a release.

## Source

- source commit: `a71e938fd99cb2d515336af74c67faedc4d2d9e2`
- command: `/bin/bash checks/libretro-contract.sh --case sram`
- host: macOS arm64
- date: 2026-12-12

The contract builds the relocated package and the exact module from the current
source, runs the 13-case SRAM contract against that module, and prints one
`ARTIFACT-IDENTITY` line on success. The v1.9 core changes (VMAIN remap, 16x16
flip/wrap, direct colour, OBJ fixes) and the v1.10 rendering-breadth changes
(Modes 2-6, hires/`$2133`, Mode 7 OBJ) all land in `c/core/` before this pin, so a
single re-pin folds them in. This re-pin supersedes the Phase 38 value and is the
last source-affecting step of v1.10.

## Reproducible identity

The module SHA-256 is the candidate-identity gate. It is reproducible from the
same source and the recorded command.

| field | value |
|-------|-------|
| `module_sha256` (Phase 38, superseded) | `3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867` |
| `module_sha256` (Phase 48, live pin) | `17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c` |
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
| `package_manifest_sha256` | `54c957696344364795fababca006729328e16eecdc36a80e85a7dda92b0dae05` |

## Fixture identities

Both SRAM fixtures are original, generated build-only content from
`fixtures/s0/diag-cart.spec` by `scripts/gen-cart.sh`.

```
SRAM-FIXTURE-IDENTITY: id=cart-sram-pass bytes=32768 sha256=19d0d6f5a67bf6ae039985772b32e9dca15b1651f94edf8d0953b6b6d4a7cbee source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=3930e6dd579680a545ac3eb0a16244f7b9bfa7504ab8165d1328c2e38583d0e7
SRAM-FIXTURE-IDENTITY: id=cart-sram-fail bytes=32768 sha256=b25894554f148b808f005363d0456f638d00480a04d95c19042e438e68bc99f9 source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=3930e6dd579680a545ac3eb0a16244f7b9bfa7504ab8165d1328c2e38583d0e7
```

## ARTIFACT-IDENTITY line (verbatim)

```
ARTIFACT-IDENTITY: module_sha256=17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c package_manifest_sha256=54c957696344364795fababca006729328e16eecdc36a80e85a7dda92b0dae05 fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

## Contract result

All 13 SRAM cases pass (`1..13`, no `not ok`), the completion line prints
`PASS: exact module SRAM contract cases completed`, and
`SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass` confirms the
module identity did not move during the run.

## Supersession

This re-pin supersedes the Phase 38 pin
`3ab718b850f8d46238db29ce4500b59410441466057ddaaeda40fb3494592867` and, through
it, the earlier Phase 33 (`5f4db6c1...`), Phase 29 (`4ad83cf6...`), Phase 25
(`168e189c...`) and Phase 19 (`ee49f723...`) pins. The Phase 38 document
(`docs/evidence/phase38-module-repin.md`) and every earlier record and
capability-envelope section stay append-only history; this record states the
supersession and does not rewrite them.

A candidate carrying the Phase 38, Phase 33, Phase 29, Phase 25 or Phase 19 hash
is no longer accepted: it refuses with `runtime.candidate-invalid` before
install, spawn or any owner effect. The live pin is asserted by
`test_phase48_module_repin_provenance_matches_the_pin`; the Phase 38 provenance
test is frozen to its own literal.

## Re-run on the re-pinned module

Date: 2026-12-12 (UTC). Host: macOS arm64 (18 CPUs). Every command ran on the
clean post-pin commit `dd036e1b32bdcba337de83a3c0018bb8eece4da9`
(`git status --porcelain` empty) against the module SHA-256
`17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c`. The module
source commit is `a71e938fd99cb2d515336af74c67faedc4d2d9e2`; the later re-run
commit changes only `docs/`, not the module source, so the module identity is
unchanged. Each contract invocation prints the same `module_sha256` for the source
it built; the `package_manifest_sha256` is the run-specific build product and is
not a gate.

The printed `module_sha256` from the re-run `--case sram` equals
`TESTED_MODULE_SHA256`:

- `TESTED_MODULE_SHA256` (recorded pin): `17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c`
- `--case sram` printed `module_sha256`: `17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c`
- compared pair: equal (`PIN == RUN`)

| # | command | exit | result |
|---|---------|------|--------|
| 1 | `/bin/bash checks/libretro-contract.sh --case sram` | 0 | `1..13`, no `not ok`; `SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass`; `PASS: exact module SRAM contract cases completed`; printed `module_sha256=17ade559...` equals the pin |
| 2 | `/bin/bash scripts/check.sh --lane owner-local --out <out-of-tree>` | 0 | `CHECK RESULT: PASS (12/12 required, 12 controls, lane=owner-local) run=20261212T061200Z-38527`; `libretro-link`, `libretro-contract`, `libretro-boot`, `boot-build`, `boot-cases`, `boot-replay`, `boot-live`, `scenario-build`, `scenario-replay`, `prism-build`, `prism-replay` and `phase25-decoy-rehearsal` all `PASS`; real wall time 112 s |
| 3 | `/bin/bash scripts/check.sh --lane required --require-clean --out <out-of-tree>` | 0 | `check run=20261212T061357Z-74251 lane=required tree=fc93275b3925581e worktree=clean`; `CHECK RESULT: PASS (56/56 required, 56 controls, lane=required)`; real wall time 145 s, 1-minute load 4.77 before / 12.50 after |
| 4 | `/bin/bash checks/libretro-link.sh` | 0 | `PRODUCT-EXPORTS: exact 25 pinned retro_* symbols`; `PRODUCT-DEPENDENCIES: system libraries only`; `PASS: optional arm64 Libretro module linked from the relocated normal package` |

The re-run `ARTIFACT-IDENTITY` line from command 1 (module identity equal to the
pin; the package manifest is specific to this rebuild):

```
ARTIFACT-IDENTITY: module_sha256=17ade559b7917868afa1da9bfef051a9d6fdcc9c589c28dff752627568aa0b0c package_manifest_sha256=c0ac2332284ae01c0679674f03ae69e2bd5b161a180af5d8fbc2a59e16f67440 fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

No module source change is made during or after this re-run: the only edits after
the pin are the evidence record and the capability-envelope append, so the module
identity stays `17ade559...`, `git diff --stat -- libretro/ c/core/ c/facade/
include/` is empty, the 25 `retro_*` exports are unchanged and
`sizeof(superfriendo_core_sys) == 529792` still compiles.

**Lane-budget observation (tech debt, not a gate).** This required-lane run
measured 145 s at a 1-minute load of 4.77 before / 12.50 after, under the 150 s
reported idle target. The near-idle lane has measured about 161 s in prior
phases, over the 150 s reported idle target but under the 240 s loaded ceiling;
both figures are reported targets, not enforced gates. No ceiling, timeout, lane
row or inventory was edited; a future lane-affecting change should re-measure.

