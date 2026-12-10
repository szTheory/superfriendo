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

- source commit: `ebcab32aedbe9a7d966bfef9e5dd85f913d85f66`
- command: `/bin/bash checks/libretro-contract.sh --case sram`
- host: macOS arm64
- date: 2026-12-10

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
| `module_sha256` | `4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f` |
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
| `package_manifest_sha256` | `b4d41c4ddf1923d822e074dc385c04645dc223e77529715b19872cf63e120bb1` |

## Fixture identities

Both SRAM fixtures are original, generated build-only content from
`fixtures/s0/diag-cart.spec` by `scripts/gen-cart.sh`.

```
SRAM-FIXTURE-IDENTITY: id=cart-sram-pass bytes=32768 sha256=19d0d6f5a67bf6ae039985772b32e9dca15b1651f94edf8d0953b6b6d4a7cbee source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=9152fd84adeb47aaef01d6b9b62ad141930d024bbf5892554042cbd170d68f5a
SRAM-FIXTURE-IDENTITY: id=cart-sram-fail bytes=32768 sha256=b25894554f148b808f005363d0456f638d00480a04d95c19042e438e68bc99f9 source=fixtures/s0/diag-cart.spec source_sha256=d5e4dd0b35689916a5aa9786ad2b5a3f7b63c769a0a73579d5674f55b130f8bd generator=scripts/gen-cart.sh generator_sha256=9152fd84adeb47aaef01d6b9b62ad141930d024bbf5892554042cbd170d68f5a
```

## ARTIFACT-IDENTITY line (verbatim)

```
ARTIFACT-IDENTITY: module_sha256=4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f package_manifest_sha256=b4d41c4ddf1923d822e074dc385c04645dc223e77529715b19872cf63e120bb1 fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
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

## Re-run on the re-pinned module

Date: 2026-12-10 (UTC). Host: macOS arm64. Commands 1-10 ran on the clean
commit `421049d` (Task 1 committed, `git status --porcelain` empty) against the
module SHA-256
`fec6b95c44e6ef7e5dd38f4b141ed0df9938375209bed3c36c6b2b58810e8f26`, the
pre-code-review-fix value; commands 11-13 ran on the clean commit `9f22c62`
after the evidence and validation edits. The final post-fix re-pin is the
`4ad83cf6...` identity recorded above and in the final re-pin section below.
Each contract invocation prints the same `module_sha256` for the source it
built; the `package_manifest_sha256` below is the run-specific build product and
is not a gate.

| # | command | exit | result |
|---|---------|------|--------|
| 1 | `bash checks/libretro-contract.sh --case sram` | 0 | `1..13`, no `not ok`; `PASS: exact module SRAM contract cases completed`; `SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass` |
| 2 | `bash checks/libretro-contract.sh --case lifecycle` | 0 | `1..4`, no `not ok`; `PASS: moved headless runner and exact module independently reproduced the S0 diagnostic signals` |
| 3 | `bash checks/libretro-contract.sh --case outputs` | 0 | `1..5`, no `not ok`; `PASS: optional arm64 Libretro module linked from the relocated normal package`, `PASS: exact module matched the public facade and moved headless output`, `PASS: moved headless runner and exact module independently reproduced the S0 diagnostic signals` |
| 4 | `bash checks/libretro-contract.sh --preflight-sram` | 0 | `SRAM-PREFLIGHT: fixture-identity=pass case-declarations=pass package-preparation=not-entered` |
| 5 | `bash checks/libretro-contract.sh --preflight-sram-control` | 0 | `SRAM-PREFLIGHT-CONTROL: missing-case=detected wrong-identity=detected nonempty-retention=refused acl-retention=refused package-preparation=not-entered` |
| 6 | `bash checks/libretro-boot.sh` | 0 | `ok 1..6` guest/status/video/input/audio/refused-load for base, boot-tile16 and boot-mosaic; `ok 1 - libretro.boot-frame-export`; `PASS: exact module delivered the boot-envelope guest report, progress, frame, input, audio and refused-load property from the relocated package (module sha256=fec6b95c44e6ef7e5dd38f4b141ed0df9938375209bed3c36c6b2b58810e8f26 bytes=158832)` |
| 7 | `bash checks/libretro-boot.sh --control` | 1 (expected) | five export controls each failed for their own reason: `libretro.boot-frame-export-missing`, `-short`, `-format`, `-vacuous`, `-refused`; final `FAIL-REASON: libretro.boot-control-detected all six signal assertions and the five frame-export assertions failed for their intended reasons` |
| 8 | `bash checks/core-mutants.sh --preflight` | 0 | `core-mutants preflight: 101 mutants, 1 survival control; source edits and expected cases verified` |
| 9 | `bash scripts/check.sh --lane required --require-clean` | 0 | `check run=20261210T044850Z-14221 lane=required tree=97967cf6ce9515a8 worktree=clean`; `CHECK RESULT: PASS (53/53 required, 53 controls, lane=required) run=20261210T044850Z-14221` |
| 10 | `cd checks && PYTHONDONTWRITEBYTECODE=1 python3 -B -m unittest -v phase21_transaction_test.OwnerSmokeBridgeTests phase21_transaction_test.TransactionRecoveryTests` | 0 | `Ran 97 tests`, `OK` |
| 11 | `bash checks/libretro-link.sh` | 0 | `PRODUCT-EXPORTS: exact 25 pinned retro_* symbols`; `PASS: optional arm64 Libretro module linked from the relocated normal package` |
| 12 | `bash checks/phase21-transaction-controls.sh --record-controls` | 0 | `Ran 6 tests`, `OK` |
| 13 | `bash scripts/check.sh --lane required` (after the Task 2 edits) | 0 | `check run=20261210T045413Z-48712 lane=required tree=ed0e90a161950475 worktree=clean`; `CHECK RESULT: PASS (53/53 required, 53 controls, lane=required) run=20261210T045413Z-48712` |

The no-arg `bash checks/phase21-transaction-controls.sh` (`all`) exits 1 with
one pre-existing error, `NoLaunchTests.test_tracked_record_carries_no_forbidden_value_class`,
because its `OBSERVATION_PATH` still names the un-archived Phase 26 directory.
It is unrelated to this phase, reproduces on the pre-Phase-29 baseline, and is
recorded in the phase `deferred-items.md`; the plan gate runs the specific
`OwnerSmokeBridgeTests` and `TransactionRecoveryTests` classes (command 10),
which pass. The Phase 29 `SceneControlTests` — the reader, producer-custody,
child-environment handoff, observer and v2-record tests — run as command 14 in
the code-review fix section below and pass.

The re-run `ARTIFACT-IDENTITY` line from command 1 (module identity equal to the
pin; the package manifest is specific to this rebuild):

```
ARTIFACT-IDENTITY: module_sha256=4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f package_manifest_sha256=b4d41c4ddf1923d822e074dc385c04645dc223e77529715b19872cf63e120bb1 fixture_sha256=a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a fixture_bytes=32768 header_revision=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6 header_sha256=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
```

The export path used by the boot case lives only in the check's task-owned
temporary directory; no frame bytes, exported file or private path is recorded
here.

## Code-review fix pass (2026-12-10)

The Phase 29 code review raised three warnings. `libretro/xkq_libretro.c` now
pins the sidecar mode with `fchmod(fd, 0600)` after create (WR-01), and
`checks/phase21_owner_smoke.py`'s first-screen comments now describe the
producer-supplied `$7E:1F4A` backdrop and the `forced_blank=None` production
path (WR-03). This section records the re-run of the two affected checks
(WR-02): the previously unrecorded `SceneControlTests` and the boot check.

The WR-01 source edit changed the built module identity. The final post-fix
re-pin is recorded above: source commit `ebcab32`, module SHA-256
`4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f`, built by
`/bin/bash checks/libretro-contract.sh --case sram` on a clean tree. It
supersedes the pre-fix `fec6b95c44e6ef7e5dd38f4b141ed0df9938375209bed3c36c6b2b58810e8f26`
value, which is retained only as history. `TESTED_MODULE_SHA256` now carries the
post-fix hash, and the boot re-run below built that exact module (bytes 158880).

| # | command | exit | result |
|---|---------|------|--------|
| 14 | `cd checks && PYTHONDONTWRITEBYTECODE=1 python3 -B -m unittest -v phase21_transaction_test.SceneControlTests` | 0 | `Ran 19 tests`, `OK` |
| 15 | `bash checks/libretro-boot.sh` | 0 | `ok 1..6` for base, boot-tile16 and boot-mosaic; `ok 1 - libretro.boot-frame-export`; `PASS: exact module delivered the boot-envelope guest report, progress, frame, input, audio and refused-load property from the relocated package (module sha256=4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f bytes=158880)` |

Both commands ran on the clean fix commit `c00eabb` (WR-01 and WR-03 committed,
`git status --porcelain` empty) on macOS arm64.
