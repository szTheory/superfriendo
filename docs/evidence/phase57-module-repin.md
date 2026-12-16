# Phase 57 exact-module re-pin (2026-12-16)

Tracked provenance for the exact Libretro module after the v1.12 core, public-header
and adapter changes. The live values below are copied from the `ARTIFACT-IDENTITY`
and `SRAM-FIXTURE-IDENTITY` lines printed by the recorded command on the recorded
source commit; no live module, fixture or header value was hand-transcribed from an
earlier phase. The superseded Phase 52 `module_sha256` row is quoted history from
the Phase 52 record, and the frontend version is owner-local context that is not
re-checked in this phase. No build output or private path is committed.

Scope: owner-local, L4 diagnostic/model evidence for the exact built artifact.
This record does not claim commercial compatibility, hardware accuracy, a browser
target or a release.

## Source

- source commit: `f30376e84adb7c50355f1ea83e9c67d93788e7d5`
- command: `/bin/bash checks/libretro-contract.sh --case sram`
- host: macOS arm64
- date: 2026-12-16

The contract builds the relocated package and the exact module from the current
source, runs the 13-case SRAM contract against that module, and prints one
`ARTIFACT-IDENTITY` line on success. The pinned source commit contains every Phase
53-56 admission change (the two-power-sum size admission and
`snes.size-unsupported-shape`, the folded-checksum-pair-as-metadata rule, and the
inferred headerless mapping) and the Phase 57-01 adapter log fix that names the
admission region source (`declared` / `inferred-ntsc` / `unavailable`) on the
loaded line, so a single re-pin folds them in. This re-pin supersedes the Phase 52
value and is the last source-affecting step of v1.12.

## Reproducible identity

The module SHA-256 is the candidate-identity gate. It is reproducible from the
same source and the recorded command.

| field | value |
|-------|-------|
| `module_sha256` (Phase 52, superseded) | `ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac` |
| `module_sha256` (Phase 57, live pin) | `7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623` |
| `fixture_sha256` (S0 PASS content) | `44adb33092f33200b65d83659f381f198ea05834961ee2d4a36d0ee8972bb7c1` |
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
| `package_manifest_sha256` | `d6ad096fb720da96c6bce53505d3459b9b8ac08564105eecc71f6dfb1b4d9a01` |

## Fixture identities

Both SRAM fixtures are original, generated build-only content from
`fixtures/s0/diag-cart.spec` by `scripts/gen-cart.sh`.

```
SRAM-FIXTURE-IDENTITY: id=cart-sram-pass bytes=32768 sha256=19d0d6f5a67bf6ae039985772b32e9dca15b1651f94edf8d0953b6b6d4a7cbee source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=3930e6dd579680a545ac3eb0a16244f7b9bfa7504ab8165d1328c2e38583d0e7
SRAM-FIXTURE-IDENTITY: id=cart-sram-fail bytes=32768 sha256=b25894554f148b808f005363d0456f638d00480a04d95c19042e438e68bc99f9 source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=3930e6dd579680a545ac3eb0a16244f7b9bfa7504ab8165d1328c2e38583d0e7
```

## ARTIFACT-IDENTITY line (verbatim)

```
ARTIFACT-IDENTITY: module_sha256=7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623 package_manifest_sha256=d6ad096fb720da96c6bce53505d3459b9b8ac08564105eecc71f6dfb1b4d9a01 fixture_sha256=44adb33092f33200b65d83659f381f198ea05834961ee2d4a36d0ee8972bb7c1 fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

## Contract result

All 13 SRAM cases pass (`1..13`, no `not ok`), the completion line prints
`PASS: exact module SRAM contract cases completed`, and
`SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass` confirms the
module identity did not move during the run. The same run proves the Phase 57-01
adapter log fix inside the pinned module: the `sram.admission_refusals` case
requires `region=NTSC source=declared ` on the declared load and
`region=NTSC source=inferred-ntsc ` on the inferred-region load, and rejects the
other token on each.

## Supersession

This re-pin supersedes the Phase 52 pin
`ff7a74949416a72f7248a3f9d2b9dc5adb3e1c54704cd474f4a6858188be0bac` and, through
it, the earlier Phase 48 (`17ade559...`), Phase 38 (`3ab718b8...`), Phase 33
(`5f4db6c1...`), Phase 29 (`4ad83cf6...`), Phase 25 (`168e189c...`) and Phase 19
(`ee49f723...`) pins. The Phase 52 document
(`docs/evidence/phase52-module-repin.md`) and every earlier record and
capability-envelope section stay append-only history; this record states the
supersession and does not rewrite them.

A candidate carrying the Phase 52, Phase 48, Phase 38, Phase 33, Phase 29, Phase
25 or Phase 19 hash is no longer accepted: it refuses with
`runtime.candidate-invalid` before install, spawn or any owner effect. The live
pin is asserted by `test_phase57_module_repin_provenance_matches_the_pin`; the
Phase 52, Phase 48 and Phase 38 provenance tests are frozen to their own literals.

## Re-run on the re-pinned module

Date: 2026-12-16 (UTC). Host: macOS arm64 (18 CPUs). Every command ran on the
clean post-pin commit `741ac5ee2a6f1c47f6c99448ecb82318205bb15d`
(`git status --porcelain` empty) against the module SHA-256
`7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623`. The module
source commit is `f30376e84adb7c50355f1ea83e9c67d93788e7d5`; the later pin commit
changes only `checks/` and `docs/`, not the module source, so the module identity
is unchanged. Each contract invocation prints the same `module_sha256` for the
source it built; the `package_manifest_sha256` is the run-specific build product
and is not a gate.

The printed `module_sha256` from the re-run `--case sram` equals
`TESTED_MODULE_SHA256`:

- `TESTED_MODULE_SHA256` (recorded pin): `7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623`
- `--case sram` printed `module_sha256`: `7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623`
- compared pair: equal (`PIN == RUN`)

| # | command | exit | result |
|---|---------|------|--------|
| 1 | `/bin/bash checks/libretro-contract.sh --case sram` | 0 | `1..13`, no `not ok`; `SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass`; `PASS: exact module SRAM contract cases completed`; printed `module_sha256=7a35b390...` equals the pin |
| 2 | `/bin/bash scripts/check.sh --lane owner-local --out <out-of-tree>` | 0 | `CHECK RESULT: PASS (12/12 required, 12 controls, lane=owner-local) run=20261216T151238Z-70273`; `libretro-link`, `libretro-contract`, `libretro-boot`, `boot-build`, `boot-cases`, `boot-replay`, `boot-live`, `scenario-build`, `scenario-replay`, `prism-build`, `prism-replay` and `phase25-decoy-rehearsal` all `PASS`; real wall time 110 s |
| 3 | `/bin/bash scripts/check.sh --lane required --require-clean --out <out-of-tree>` | 0 | `check run=20261216T151428Z-3147 lane=required tree=370f70d2079b51a7 worktree=clean`; `CHECK RESULT: PASS (59/59 required, 59 controls, lane=required)`; real wall time 146 s, 1-minute load 6.02 before / 16.73 after |

The re-run `ARTIFACT-IDENTITY` line from command 1 (module identity equal to the
pin; the package manifest is specific to this rebuild):

```
ARTIFACT-IDENTITY: module_sha256=7a35b390c7965183e933f9a77787c7cb75420d7594d90d01826723f415edd623 package_manifest_sha256=4a276c7a1788b0119ba7541cf5281ba50e67cc61ce67856fe04a95a595b0cbda fixture_sha256=44adb33092f33200b65d83659f381f198ea05834961ee2d4a36d0ee8972bb7c1 fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

No module source change is made during or after this re-run: the only edits after
the pin are this evidence record, so the module identity stays `7a35b390...`,
`git diff --stat -- libretro/ c/core/ c/facade/ include/` is empty, the 25
`retro_*` exports are unchanged and `sizeof(superfriendo_core_sys) == 529792`
still compiles.

**Lane-budget observation (tech debt, not a gate).** This required-lane run
measured 146 s at a 1-minute load of 6.02 before / 16.73 after: under both the
150 s idle target and the 240 s loaded ceiling. Both figures are reported targets,
not enforced gates. No ceiling, timeout, lane row or inventory was edited.


