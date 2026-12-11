# Rename map: `xkq` → `Superfriendo`

**Decided:** 2026-12-11 (owner), recorded by [ADR 0002](adr/0002-superfriendo-identity.md),
which supersedes [ADR 0001](adr/0001-neutral-identifier-prefix.md).
**Executed:** milestone v1.8, Phase 36 (plan 36-01), commit series beginning `6e971c2`.

This is the authoritative old → new record for the rename. It exists so a reader who
finds the retired codename `xkq` in an older commit, tag, artifact, log line or
document can trace it to `Superfriendo` immediately. The retired token is written
out here deliberately: this file and ADR 0002 are the two history records allowed to
spell it.

## Renamed (public surface)

| Item | Old | New |
|---|---|---|
| C API prefix | `xkq_` | `superfriendo_` |
| Macro / env prefix | `XKQ_` | `SUPERFRIENDO_` |
| Public header | `include/xkq/xkq.h` | `include/superfriendo/superfriendo.h` |
| CMake package / target | `xkq`, `xkq::xkq` | `superfriendo`, `superfriendo::superfriendo` |
| CMake config dir / files | `lib/cmake/xkq`, `xkqConfig*.cmake`, `xkqTargets` | `lib/cmake/superfriendo`, `superfriendoConfig*.cmake`, `superfriendoTargets` |
| Static library | `libxkq.a` | `libsuperfriendo.a` |
| Libretro module | `xkq_libretro.dylib` / `.so` | `superfriendo_libretro.dylib` / `.so` |
| Libretro module source | `libretro/xkq_libretro.c` | `libretro/superfriendo_libretro.c` |
| Libretro fault module / mock / probe | `xkq_libretro_fault`, `xkq_libretro_mock`, `xkq_libretro_link_probe`, `xkq_link_probe_loader` | `superfriendo_*` equivalents |
| Headless runner | `xkq-run` | `superfriendo-run` |
| Consumer tools | `xkq-replay`, `xkq-contract`, `xkq-trace-diff`, `xkq-stream-export`, `xkq-audio-observer` | `superfriendo-*` equivalents |
| Test binaries | `xkq-core-tests`, `xkq-cpu-vectors`, `xkq-boot-cases` | `superfriendo-*` equivalents |
| Fuzz driver | `xkq-fuzz`, `tests/fuzz/xkq_fuzz.c` | `superfriendo-fuzz`, `tests/fuzz/superfriendo_fuzz.c` |
| Installed share dir | `share/xkq/` | `share/superfriendo/` |
| `.info` library name | `xkq` | `Superfriendo` |
| Capture / build env vars | `XKQ_LIBRETRO_*`, `XKQ_*` | `SUPERFRIENDO_LIBRETRO_*`, `SUPERFRIENDO_*` |
| Log tokens | `xkq:audio`, `xkq:audio-export`, `xkq:error`, `xkq:fault`, `xkq:guest`, `xkq:input`, `xkq:loaded`, `xkq:progress`, `xkq:readiness`, `xkq:refused`, `xkq:reset`, `xkq:title-progress`, `xkq:unloaded`, `xkq:video` | `superfriendo:*` equivalents |
| Text format ids | `xkq-save-v1`, `xkq-package-manifest-v1`, `xkq-source-identity-v1`, `xkq-run-identity-v1`, `xkq-run-manifest-v1`, `xkq-unbound-run-manifest-v1`, `xkq-guest-report-v1`, `xkq-trace-v0`, `xkq-trace-diff`, `xkq-fault-v0`, `xkq-fault-trace-v0`, `xkq-sram-v1`, `xkq-snapshot-sidecar-v1`, `xkq-cross-target-snapshot-evidence-v1`, `xkq-retained-sram-candidate-v1`, `xkq-ci-*` | `superfriendo-*` equivalents |
| Digest domains | `xkq-progress-v0`, `xkq-video-v0`, `xkq-audio-v0`, `xkq-state-v0` | `superfriendo-*` equivalents |
| Build sentinel / receipts / locks | `.xkq-check-out`, `.xkq-relocate-receipt`, `xkq-package-*.lock` | `.superfriendo-check-out`, `.superfriendo-relocate-receipt`, `superfriendo-package-*.lock` |
| Local brew tap | `xkq/local` | `superfriendo/local` |
| Temp-dir prefixes | `xkq-*.XXXXXX` | `superfriendo-*.XXXXXX` |
| Ledger ids | `boot-xkqr`, `boot-tile16-xkqr`, `boot-mosaic-xkqr`, `boot-live-xkqr`, `boot-live-control-xkqr` | `*-recording` equivalents |
| `NOTICE` first line | `xkq (neutral project identifier)` | `Superfriendo` |

## Retained under the retired token (frozen formats and ABI)

These keep the old spelling on purpose. They are committed bytes or fixed ABI, not
the project's name; changing them would break existing recordings, snapshots,
fixtures, pinned generated ROMs or the Libretro contract.

| Item | Value | Why retained |
|---|---|---|
| Content magic | `XKQL0` (hex `584b514c30000000`) | 8-byte committed format; a longer name does not fit |
| Recording magic line | `XKQR 1` | committed recordings |
| Recording / save / SRAM extensions | `.xkqr`, `.xkqs`, `.xkqb` | committed files |
| Save magic / SRAM magic | `XKQS`, `XKQB` | committed headers |
| Frame-export magic | `XKQFRM1` | committed module export format |
| ROM-title constants | the fixed 21-byte titles in `tools/gen-s0.c` and `tools/gen-cart.c` | a longer title overflows the SNES header and changes the pinned ROM hashes |
| Libretro exports | the 25 `retro_*` symbols | fixed ABI |
| Hardware profile ids | `diag-l0`, `s0-ntsc-lorom`, `s0-ntsc-lorom-sram`, `s0-ntsc-hirom`, `cpu-65816-flat`, `apu-spc700-flat` | profile names, not the codename |
| Historical rights disposition path | `.planning/phases/34-owner-observed-live-run/evidence/xkq_libretro.dylib` | a disposition must match an exact blob hash, path and literal |

## History files (unchanged by the rename)

`docs/adr/0001-neutral-identifier-prefix.md`, `docs/adr/0001-prefix-probe.txt`,
`docs/decisions/**`, `docs/evidence/**`, `docs/milestone-1-close.md`,
`docs/lessons.md`, `docs/libfuturo-proof/**`, `.planning/**`, git history, and the
published `v0.1.0-preview.1` artifact. These are provenance and are not rewritten.

## How to trace the codename

1. Find `xkq` in an old commit, tag, log line or document.
2. The public identifier or path it names maps to its `superfriendo` equivalent in
   the table above.
3. If it is one of the frozen formats or the ABI, it is intentionally retained — see
   the second table.
4. The reasoning is in [ADR 0002](adr/0002-superfriendo-identity.md); the original
   neutral-prefix decision is in [ADR 0001](adr/0001-neutral-identifier-prefix.md).
