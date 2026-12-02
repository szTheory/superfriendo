# G8: Castle Platformer asset audit and ledger preparation (nothing vendored)

Status: audit record from read-only research on 2026-12-02. No byte of the
game, its library or its assets is in this repository. Authority: the owner
batch in `phase6-7-owner-batch-2026-12-02.md` (approval in principle at one pin;
ledger entry, asset audit and rights checks still required).

Pins: game `79e2eb4e74702693b4248e15e00c7e6beebd271f`, library
`aeefd05495cbe78910c1f402cdb0a132d4c169ac`; both repositories carry an MIT
`LICENSE` ("Copyright (c) 2015, The UnDisbeliever").

| Group | Provenance statement found | Class |
|-------|----------------------------|-------|
| `src/*` and linked library modules (about 5,000 and 7,300 lines of 65816 assembly) | repository MIT licence | original to the author, MIT |
| `resources/entities/*.pcx`, `metatilesets/castle_platformer.pcx` | `.source` files credit third-party OpenGameArt packs as CC0 | third-party, claim unverified (licence pages returned 403): EXCLUDE |
| `metatilesets/castle_platformer.overlay.png`, `screenshot.png` | none | unclear: EXCLUDE |
| `images4bpp/credits.*` | mixed art, font unstated | unclear: EXCLUDE (existing exclusion) |
| `metatilemaps/level_0[1-5].tmx`, `entities/*.inc`, `metatilesets/*.inc` | none | likely MIT but indexed to the excluded art; replaced with the art |
| submodule fonts and `spc700.bin` | unreferenced by this build | do not vendor |

Consequence: with every third-party visual excluded, the scenario is the
author's engine code plus original art, tile properties, metasprite tables and
maps. It is an original-asset variant, not "Castle Platformer"; the pin names
the engine source only. Toolchain: the build needs `ca65`/`ld65` (cc65), plus
`pcx2snes`, `ucon64` and a python `tmx` module, none of which is installed
except cc65 and none of whose licences are verified here. Original in-repo
replacements for the three small tools are feasible; pinning cc65 as the only
external tool is a new toolchain authority decision (blocking-human, G1-class)
and is NOT made here.

Remaining before vendoring: owner decision on the cc65 pin; original asset set
and its review; a `fixtures/LEDGER.tsv` row per file with exact sha256, build
command, licence and an `owner:` decision binding; `checks/check-rights.sh`
and `--history` clean.
