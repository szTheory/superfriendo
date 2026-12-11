# ADR 0002: Project identity — `Superfriendo`

## Status

Accepted, 2026-12-11. Decided by the owner at the v1.7-to-v1.8 milestone boundary
(2026-12-11): "Can we rename XKQ to Superfriendo as soon as possible?" and, when
deferred, "eventually, just so you know, I want to get all those things renamed so
it's not like obscure and weird and hard to find what about this history of this
code name and stuff." Supersedes [ADR 0001](0001-neutral-identifier-prefix.md).

This ADR is not name clearance. Gate G11 stays open; the name is the project's
working identity, not a cleared trademark.

## Context

ADR 0001 (2026-11-09) chose the coined token `xkq` as a neutral identifier prefix
*before* the first exported symbol existed. Its criterion was deliberate: a short
token with no dictionary meaning and none of the working name's roots, never shown
to end users, chosen so that the identifier surface would not depend on a name that
might not survive clearance.

That reasoning no longer holds. The project is public (2026-12-03), has shipped a
public preview (`v0.1.0-preview.1`, 2026-12-11), and its identity is now part of how
the owner and any future reader find and understand it. The codename is obscure: a
reader who meets `xkq` in an older commit, tag, artifact or log line cannot tell what
the project is. The owner asked for the identity to be the real name and for the
codename's history to stay discoverable.

## Decision

The project's public identity is `Superfriendo`:

| Item | Value |
|---|---|
| C API prefix | `superfriendo_*` |
| Macro / environment prefix | `SUPERFRIENDO_*` |
| Public header | `include/superfriendo/superfriendo.h` |
| CMake package and target | `superfriendo`, `superfriendo::superfriendo` |
| Static library | `libsuperfriendo.a` |
| Libretro module | `superfriendo_libretro.dylib` / `.so` |
| Headless runner and consumers | `superfriendo-run`, `superfriendo-replay`, `superfriendo-contract`, and the rest of the `superfriendo-*` tools |
| Installed share dir | `share/superfriendo/` |
| Capture and build environment | `SUPERFRIENDO_LIBRETRO_*`, `SUPERFRIENDO_*` |
| Log tokens | `superfriendo:*` |
| Text format ids | `superfriendo-*` (for example `superfriendo-save-v1`, `superfriendo-run-identity-v1`) |
| Digest domains | `superfriendo-progress-v0`, `superfriendo-video-v0`, `superfriendo-audio-v0`, `superfriendo-state-v0` |

The complete old → new mapping is checked in at
[`docs/rename-map.md`](../rename-map.md); it is the authoritative record for every
renamed identifier and path.

## Retained under the retired token

The rename does **not** change the frozen wire formats or the values derived from
them, because they are committed bytes that existing recordings, snapshots,
fixtures and pinned generated ROMs depend on:

- Content magic `XKQL0` (hex `584b514c30000000`) and the `.xkqr`/`.xkqs`/`.xkqb`
  recording, save and SRAM extensions.
- Recording magic line `XKQR 1`.
- Save magic `XKQS` and SRAM magic `XKQB`.
- The frame-export magic `XKQFRM1`.
- The fixed 21-byte ROM-title constants in `tools/gen-s0.c` and `tools/gen-cart.c`
  (a longer title would overflow the SNES header and change the pinned ROM hashes).
- The 25 `retro_*` Libretro exports and the hardware profile ids
  (`s0-ntsc-lorom`, `s0-ntsc-lorom-sram`, `s0-ntsc-hirom`, and the rest).

These are format and ABI facts, not the project's name. The rename map records them
as intentionally retained, and `checks/check-names.sh` strips them before its
retired-token scan.

## Consequences

- **Discoverability.** The public surface carries the real name. The retired token
  survives only in the frozen formats above, in dated history (`docs/adr/0001-*`,
  `docs/decisions/`, `docs/evidence/`, `docs/lessons.md`, `docs/libfuturo-proof/`,
  `.planning/`, git history), and in the rename map and this ADR. A reader who finds
  `xkq` can trace it here.
- **Compatibility.** Text format ids change, and there is no cross-version promise
  for snapshots, recordings or manifests (ADR 0001 already made the snapshot format
  experimental). The frozen binary magics do not change, so committed recordings and
  generated fixtures remain valid.
- **Guard.** `checks/check-names.sh` now enforces the `superfriendo` prefix and
  confines the retired token to the history paths and the frozen literals
  (`names.retired-token`); its `names.symbol`, `names.header`, `names.package`,
  `names.magic` and `names.adr-missing` checks remain.
- **Reversibility.** A second rename would touch the same surface again; the rename
  map is the record to extend, not rewrite.
- **Not clearance.** Collision-free and presentable are not cleared. G11 remains
  open, and this project is not affiliated with or endorsed by Nintendo.
