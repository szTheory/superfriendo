# PPU-03: does the Castle Platformer scenario need the SPC700/APU handshake?

Status: evidence record and recommendation to the owner. It resolves no gate
(G8-G11 stay open). Static source reading only; no ROM was built or run.

## Question

Does the candidate scenario (Castle Platformer, NTSC rebuild) perform the IPL
boot upload over `$2140-$2143` (or otherwise depend on APU port replies), and
what does that imply for the Phase 6/7 order and the timing of G9 (SPC700 IPL
stance)? (REQUIREMENTS PPU-03; ROADMAP Phase 5 criterion 4; research item C5.)

## Sources

All read-only, fetched into the session scratchpad, not copied into this repo,
never built or executed.

| Item | Identity |
|------|----------|
| Game | https://github.com/undisbeliever/castle_platformer, commit `79e2eb4e74702693b4248e15e00c7e6beebd271f` (2022-04-26), the repository HEAD at read time |
| Shared library (submodule `snesdev-common`, `.gitmodules` url `undisbeliever/1gam-common`) | commit `aeefd05495cbe78910c1f402cdb0a132d4c169ac` (2022-04-26), pinned by the game's gitlink |
| Licence text read | `LICENSE` in both repos: MIT, "Copyright (c) 2015, The UnDisbeliever" |

## Evidence

Line numbers are for the pinned commits above.

1. **Library modules linked are a closed list that excludes the sound
   module.** Game `Makefile:4`:
   `API_MODULES = reset-snes sfc-header block screen math resourceloader metasprite metatiles/metatiles-1x16 background-events`.
   The library's APU upload code lives in `routines/snesgss.s` and `snesgss.h`
   (it contains `LoadSpcData_KnownSize` and writes `APUIO0-2`); `snesgss` is
   not in that list. `snesdev-common/Makefile.in:32-33` builds only the listed
   modules.
2. **No game source references audio.** A case-insensitive search of the game
   tree (excluding `.git`) for `214[0-3]`, `APUIO`, `spc`, `apu`, `sound`,
   `audio`, `ipl`, `smp` finds nothing in `src/`, `resources/`, `Makefile`,
   `config.h`. Hits exist only inside the submodule: the symbol definitions
   `APUIO0-3 = $2140-$2143` (`includes/registers.inc:906-909`), `snesgss.s`/
   `snesgss.h`, `utils/snesgss_build_incs.py`, and an unrelated example.
3. **Boot/reset path never touches `$2140+`.** `routines/reset-snes.s`
   `ResetRegisters` clears `$2105-$210C`, `$210D-$2114`, `$2123-$2133`
   (`FOR_X` loops at lines 94-96, 99-103, 115-117), then `HDMAEN` and `MEMSEL`
   (lines 120, 123). The highest register written is `$2133`. `src/main.s`
   `Main` goes straight to `GameLoop__Init`, `GameLoop__PlayGame`,
   `Credits__ShowCredits`. `src/gameloop.s:65-66` enables NMI and auto-joypad
   (`NMITIMEN_VBLANK_FLAG | NMITIMEN_AUTOJOY_FLAG`).
4. **No gameplay path blocks on an APU port.** The only wait loops found are:
   `Screen__WaitFrame` (`snesdev-common/routines/screen.s`; `WAI` until `frameCounter` changes,
   `routines/screen.s:23-28`; also `credits.s:64,75,76,92`), the auto-joypad
   poll on `HVJOY` (`src/controller.s:33-35`), and entity-animation frame
   waits (`entity-animation.s` `BC_WaitFrames*`, bytecode delays, not hardware
   polls). `src/interrupts.s` reads only `RDNMI` (line 37); `IrqHandler` and
   `CopHandler` are bare `RTI`. No `APUIO` read occurs anywhere in the game or
   in the linked modules.
5. **No audio blob in the build.** The game repo has no `.bin`, `.spc`,
   `.brr`, `.wav` or `.ogg` file. The only SPC image in the library repo is
   `examples/simon_says/resources/snesgss/export/spc700.bin`, an example that
   is not part of this build (no reference from the game). Its provenance and
   licence were not examined. `config.h` has `REGION NTSC` (confirms the NTSC
   rebuild premise).
6. **Provenance note (asset, not audio).** `resources/images4bpp/credits.*`
   (`credits.pcx`, `credits.xcfgz`) is the "credits are just text using GIMP"
   image (`credits.source`); this matches the already-recorded exclusion for
   unclear font provenance and is unrelated to APU.

## Conclusion

| Level | Answer | Basis |
|-------|--------|-------|
| Required for boot | **No**, as far as static reading shows | Items 1-4: no code in the game or linked library writes or reads `$2140-$2143`; reset writes stop at `$2133`; no wait depends on an APU reply. |
| Required for the scenario's semantic assertions | **No** | Boot, game loop, credits and input depend only on NMI, `HVJOY`/auto-joypad, PPU, DMA. Semantic state (map, entity, player) lives in WRAM. |
| Order consequence | **Phase 6 before Phase 7 stays.** G9 need not move before Phase 6, and no audio-stubbed variant is needed because the unmodified build already does not use audio. | Items 1-5. |

Recommendation to the owner (not a decision): leave G9 timed "before Phase 7".
The ROADMAP's conditional ("if Phase 5 finds that the scenario needs the APU
handshake, G9 moves before Phase 6") is not triggered by this evidence.

## What a Phase 3 "port shortcut" emulator does with it

The Phase 3 model (`apu-port-shortcut=open-bus`, `ipl=not-executed`; see
`docs/decisions/phase3-timing.md` and `phase3-initial-target-proposal.md`)
does not run the SPC700/IPL, so a program that waited for the IPL's ready
signal would never see it and would hang. Because this source makes no APU port
access, that hang path is not reachable from the code read; the shortcut would
simply never be exercised by this scenario. Any stray port read would see the
labelled open-bus value, so the claim line must keep stating
"APU-port shortcut, IPL not executed" and make no audio claim.

## Remaining uncertainty

- Static reading only. The ROM was not assembled or traced, so the linked image
  was not inspected; a runtime port access from an unlinked or generated path
  is excluded by search, not by observation. Confirming it is cheap once the
  ROM exists: log CPU accesses to `$2140-$2143` on the headless runner (it
  would be a Phase 6 check, subject to G8).
- The search was text-based on the file set at the pinned commits. Macro
  expansion in `includes/*.inc` and `routines/*.s` of the linked modules was
  searched for `214x`/`APUIO` with no hit, but not exhaustively traced by hand.
- `frameCounter` incrementing from the NMI (`Screen_VBlank`) was inferred from
  the wait loop's structure, not traced.
- Upstream is stable (last push 2022); pinned SHAs above would need re-reading
  if the candidate changes.
- Licence findings are from `LICENSE` files only. OpenGameArt asset licence
  pages remain unverified (HTTP 403 to earlier researchers; not re-checked
  here). The unclear-provenance credits assets stay excluded.

## What this does not establish

- Not a fixture approval: G8 (scenario sources/assets, asset audit) is
  untouched, and nothing from the game or library has entered this repo.
- Not a statement about other candidates (for example Memory Game shares the
  same author's runtime library, but was not read here).
- Not evidence of PPU/HDMA/NMI behaviour sufficiency (PPU-01/02), of emulator
  accuracy, or of compatibility; it is a source-reading result about one pinned
  revision.
- Does not resolve G9 and does not choose an IPL stance (a), (b) or (c).
