# Feature Research

**Domain:** SNES / Super Famicom emulator (deterministic core, evidence-backed claims, headless runner, clean core/host boundary)
**Project:** Superfriendo (working name; no trademark clearance)
**Researched:** 2026-11-09 (all "accessed" dates below are 2026-11-09)
**Mode:** Targeted ecosystem research (features / first profile / fixtures / evidence ladder). Not a sibling-emulator survey.
**Overall confidence:** MEDIUM-HIGH. Licence findings for the repos marked "verified" come from the LICENSE text or repo metadata fetched on the access date (HIGH). Hardware statements are **leads from SNESdev wiki / fullsnes, not verified implementation facts** (MEDIUM at best) and must be re-derived from primary docs and tests during implementation.

**Reading guide.** "Verified" = I read the licence text or the author's explicit statement. "Unverified" = no licence grant found (the legal default is all rights reserved), so the item is NOT redistributable or vendorable until the owner or author grants rights. A matching hash proves identity only. Every third-party row below is a **recommendation for the owner to confirm**; per `PROJECT.md`, fixture rights are a per-fixture `blocking-human` decision.

---

## Headline Findings (things that can change scope or first-profile decisions)

1. **A strong, legally clean first executable path exists with no APU.** `gilyon/snes-tests` `cputest` (MIT, rebuildable with ca65/ld65 + Python 3, LoROM, no coprocessor) exercises the 65C816 and needs only: WRAM, minimal PPU text display (BG mode 0, VRAM/CGRAM writes via general DMA ch0), the `$4210` vblank flag, `$4212`/`$4218` auto-joypad. I confirmed in `cputest/main.asm` that it touches no `$2140-$2143` APU ports, no HDMA and no NMI/IRQ delivery (`$4200` is written with NMI/IRQ off, auto-joypad on). Pass/fail is on-screen text plus zero-page result variables (`test_num`, `result_*`), so a headless runner can assert semantically.
2. **The SPC700 IPL boot ROM is a rights and design decision that gates audio, game playback and `spctest`.** Every game uploads code to the APU through the 64-byte IPL ROM (leads: SNESdev "Booting the SPC700", "S-SMP"). That ROM is Nintendo firmware, so it falls under the "no protected firmware in source/public CI" rule. `gilyon/snes-tests` `spctest` explicitly has the SPC "jump to IPL ROM" after tests and uses the IPL upload protocol, so a pure upload-protocol shortcut (HLE, as `takahirox/snes-rust` does: "firmware-free, high-level IPL upload protocol ... IPL instruction timing and general firmware execution are not emulated") will not satisfy every test. Options: (a) clean-room original replacement IPL written from the documented protocol (original code, own provenance); (b) owner-supplied IPL image loaded at runtime, never committed; (c) HLE upload only. **Recommend (a) as default with an explicit "IPL fidelity" line in the profile claim; owner must confirm the rights stance (`blocking-human`).**
3. **Public test material is mostly NOT redistributable.** Only a few suites carry verified open licences: `gilyon/snes-tests` (MIT), `SingleStepTests/65816` and `/spc700` (MIT), `undisbeliever/snes-test-roms` (zlib, per-file SPDX), `absindx/SNES-TestRoms` (BSL-1.0, mostly SA-1). `PeterLemon/SNES` (krom), `bbbradsmith/SNES_stuff` (except `dizworld`), blargg's SNES tests, byuu's DMA/HDMA tests and the `higan/snes-test-roms` aggregate have **no licence grant found**. Nintendo's official test programs are commercial and excluded.
4. **Many of the best hardware-behaviour tests are observational, not self-checking.** undisbeliever's tests are written to display something on real hardware (header comments describe plots/HDMA bars); `akatsuki105/snes-test-roms` TODO (a clone of the higan collection) literally lists "figure out ... how to tell if it's passed or failed". Without an authored pass criterion, those tests support only "differential/observed" claims. Only the CPU/SPC ROMs and the JSON vectors have mechanical verdicts.
5. **Legal playable-game candidates exist but need build work.** `undisbeliever/castle_platformer` (MIT + CC0 art per README, NTSC, silent) and `undisbeliever/memory-game` (MIT, README states the game is MIT; upstream is `REGION PAL` and silent). `takahirox/snes-rust` already audited both and found two traps worth inheriting: credits/lettering font provenance and the PAL region flag (details under Homebrew). Neither is a "playable commercial-like" audio game; upstream has no music.
6. **Console revision/region is part of the profile, not a footnote.** SNESdev's DMA page lists revision-dependent behaviour (DMA/HDMA crash on some revisions; DMA failing on some CPU revisions when `BBADn=$00`), and undisbeliever's tree has `quick-model-1-dma-crash` and `scpu-a-dma-bug`. A claim "NTSC" is incomplete without a named chip-revision stance (even if the stance is "revision-agnostic documented behaviour only").
7. **Stale seed link.** The `EMULATOR-DNA.md` bsnes Accuracy link (`libretro/docs/.../bsnes_accuracy.md`) now 404s. Current page: `docs/library/bsnes.md` / https://docs.libretro.com/library/bsnes/ (bsnes core is **GPLv3** and lists optional coprocessor firmware files; do not copy code or tables). Fix the reference when `EMULATOR-DNA.md` is next touched (out of scope for me to edit).

---

## Candidate First Profiles

Hardware columns are **leads** (SNESdev wiki: Memory_map, ROM_header, Timing, DMA_registers, S-SMP, Controller_reading; fullsnes; all accessed 2026-11-09), not verified facts.

| # | Candidate profile | CPU 65C816 | PPU | DMA/HDMA | APU (SPC700+DSP+IPL) | Timing | Evidence available with clean rights | Verdict |
|---|-------------------|-----------|-----|----------|----------------------|--------|--------------------------------------|---------|
| A0 | **NTSC, LoROM, no chip, no SRAM, 1 standard joypad, "CPU+minimal video" slice** (no audio) | Full instruction set, emulation/native modes, WRAM, auto-joypad regs, `$4210` flag | Only what cputest needs: force-blank/INIDISP, BG1 mode 0 text, VMAIN/VMADD/VMDATA, CGRAM; raw framebuffer output | General DMA (mode 1/2 patterns) only | None (APU ports return open/idle) | Instruction order + vblank flag; no cycle-exact claim | `cputest-basic`/`full` (MIT); `SingleStepTests/65816` (MIT); original diagnostics | **Best first milestone slice.** Proves harness, headless runner, deterministic input, fixture pipeline. Too narrow to be the final "first profile". |
| A1 | **A0 + full NTSC LoROM game path: BG modes 0-1, OBJ, scroll, CGRAM, VRAM, joypad, HDMA, NMI/IRQ, no audio** | + interrupts, mul/div, WRAM port | Modes 0/1, sprites, priority, scroll; later modes staged | + HDMA | Stub only | Scanline-level (1364 master clocks/line, 262 lines NTSC leads); not cycle-exact | Castle Platformer build (MIT/CC0, silent) replay | **Recommended "first profile" target** together with A2. |
| A2 | **A1 + audio: SPC700, 3 timers, 8-voice DSP/BRR/echo, 32 kHz output, IPL (original/clean-room)** | same | same | same | Full SPC700 instruction set; DSP voices, ADSR/GAIN, noise, echo/FIR, pitch mod; IPL | SPC700/DSP clock relation (nominal 1.024 MHz / 32 kHz; real consoles vary 32000-32160 Hz, lead) | `spctest` (MIT), `SingleStepTests/spc700` (MIT), modified Memory Game with original music (see snes-rust precedent), original diagnostics | Required for any "playable" claim; sequence after A1. |
| B | NTSC **HiROM**, no chip | same as A | same | same | same | same | No clean HiROM game or test found in this research (gap) | Add after A2 as a mapper-only increment; needs an original HiROM diagnostic fixture (generate in-project). |
| C | **PAL** (50 Hz, 312 lines, different master clock lead) | same | geometry, overscan | same | same | different clocks/frame; long line behaviour | Memory Game uses upstream PAL flag but snes-rust forced NTSC; no verified PAL-correct test | Defer; its own profile with its own fixtures. |
| D | + **battery SRAM** | same | same | same | same | same | Only an original in-project SRAM round-trip diagnostic (no clean SRAM game or test identified in this research) | Small increment after A2; forces save-file format/identity decision. |
| E | + **peripherals** (mouse, multitap, Super Scope) | same | same | same | same | manual `$4016/$4017` strobe timing | `ctrltest`, `mset` exist (no licence found) | Defer; need original or licensed fixtures. |
| F | + **coprocessors** (DSP-1..4, Super FX/GSU, SA-1, Cx4, S-DD1, SPC7110, ST01x) | same | same | same | same | separate clocks per chip | `absindx` SA-1 tests (BSL-1.0); Cx4/SPC7110 check programs live inside commercial games | **Anti-first.** Several chips need external firmware (bsnes docs list DSP1-4, Cx4, ST010/011/018 firmware files), so rights gate blocks it. Each chip is its own profile. |

### Recommendation (for the owner to confirm)

> **First profile: "NTSC / LoROM / no coprocessor / no SRAM / standard joypad on port 1 / original IPL" (A1+A2), reached in two ordered slices: A0 first (CPU+minimal video, no audio) so the whole machine+harness+runner+replay pipeline exists early, then A1/A2 to reach a source-built MIT/CC0 playable homebrew scenario.** Claims must name this profile and enumerate the unclaimed areas (cycle-exact timing, PAL, HiROM, SRAM, peripherals, coprocessors, console-revision quirks).

Why: it is the only combination where (1) every needed fixture has a verified open licence or can be generated in-project, (2) each subsystem has a mechanical oracle (JSON vectors, ROM verdict, semantic game state), (3) NTSC LoROM is what both audited homebrew builds use, and (4) it defers rights-gated pieces (firmware chips, copyrighted test programs). **Risk to flag:** the "playable homebrew" scenario is silent upstream and uses one author's shared library, so it demonstrates one runtime family, not broad compatibility (snes-rust's own audit says the same).

---

## Evidence Ladder (proposed, to confirm)

Each rung states what claim it can support. Rung numbers are labels for requirements, not a release gate.

| Rung | Evidence | Claim it can support | Oracle independence |
|------|----------|----------------------|---------------------|
| L0 | Original in-project diagnostics, generated from source, with negative controls (no-input, wrong-input, impossible expectation) | Harness works; determinism (same input+profile => same outputs) | None (self-referential) |
| L1 | Per-instruction JSON vectors: `SingleStepTests/65816`, `SingleStepTests/spc700` | CPU/SPC instruction semantics vs the vector authors' model, including bus-cycle trace (65816) | Independent code, but generated by a reference model whose provenance is only loosely documented (65816 README doesn't name its source; spc700 says "JSMoo-based"). Not hardware proof. |
| L2 | Self-checking ROM suites: `gilyon` `cputest`, `spctest` | Whole-machine CPU/SPC700 behaviour as seen by a program, no timing | Authored by third party; real-hardware pass status not stated by me |
| L3 | Hardware-register/timing behaviour ROMs: undisbeliever tests, absindx (SA-1 later) | Specific documented quirks (auto-joypad timing, INIDISP, HDMA/DMA interactions) | Only where a mechanical pass criterion exists; otherwise "observation". **Author an expected-result note per test before using it.** |
| L4 | Source-built playable homebrew replays (Castle Platformer, Memory Game) with semantic guest assertions (score/state/progress) plus frame/audio digests | "Runs this build correctly for N frames of recorded input" (a game scenario, not compatibility) | Hash = repeatability only; semantic asserts carry the weight |
| L5 | Owner-local optional lanes: Nintendo test programs, commercial games, user-supplied ROMs | Informational only, never in source/public CI | Policy decision (blocking-human) |
| L6 | Physical hardware observation | Hardware accuracy claims | None planned (blocking-human) |

Rules carried from `AGENTS.md`/`EMULATOR-DNA.md`: differential agreement with another emulator (higan/bsnes/Mesen) cannot select correctness; hashes tie to identity not permission; "fully accurate" is not allowed; per-profile claims only.

---

## Fixture Inventory (rights verified where stated)

Columns: licence finding, rebuildable from source, mechanical pass criterion, intended rung, recommendation. All accessed 2026-11-09.

### Verified open licences (candidates to vendor/fetch-by-pin, owner to confirm)

| Fixture | Source URL | Licence finding | Rebuild from source | Pass criterion | Rung | Notes / recommendation |
|---------|-----------|-----------------|--------------------|----------------|------|------------------------|
| gilyon `cputest` (65C816 full/basic) | https://github.com/gilyon/snes-tests (v1.4 released 2025-06-10) | **MIT**, "Copyright (c) 2023 gilyon" (LICENSE text read; GitHub reports MIT). `cputest/font.bin` (2048 bytes) has no stated provenance: ask/verify before vendoring bytes; building from source and not committing the font avoids the question only if the font is separable (it is a build input, so it is not) | Yes: `python3 make_cpu_tests.py && ca65 main.asm && ld65 -C lorom.cfg` (ca65/ld65: zlib licence, https://github.com/cc65/cc65 LICENSE read) | On-screen success/fail text; fail shows A/X/Y/P/S and waits for a joypad key; zero-page `test_num`/`result_*`. Does **not** test cycle counts, hardware interrupts or MMIO | L2 | **Adopt first.** Fetch at pinned commit, build in CI, record source+toolchain+hash. Add a headless assertion on the `txt_success` tilemap text or the final PC loop. |
| gilyon `spctest` (SPC-700) | same repo, `spctest/` | **MIT** (same LICENSE); font.bin caveat as above | Yes; additionally needs `spcasm` (https://github.com/kleinesfilmroellchen/spcasm). Licence of spcasm **unverified by me**: repo root listing returned only `README.md`; a third-party page suggested BSD-2-Clause, not confirmed at source. | Results exchanged through `$2140-$2143` (documented in `spctest.asm` header comments); on success SPC jumps back to IPL ROM; fail reports PSW/A/X/Y. Does **not** test timers, dummy reads, DSP, S-SMP MMIO | L2 | Needs the IPL decision (headline #2). Tool dependency risk (spcasm moved/unclear): prefer pinning the generated `.spc` outputs from the release zip with their source or write an equivalent original assembler step. |
| SingleStepTests 65816 | https://github.com/SingleStepTests/65816 (latest commit 2026-10-16: "Correct `cycles` entries for JSR (a,x)") | **MIT**, "Copyright (c) Thomas Harte, et al" (file is `LICENCE`) | n/a (JSON data, ~489 MB repo) | Per-test initial/final registers+RAM and per-cycle bus trace (VDA/VPA/VPB/RWB/E/M/X/MLX flags). Assumes 16 MB flat RAM, not SNES memory map; MVN/MVP limited to 200 tests / 1000 bytes | L1 | **Pin to an exact commit** (data was corrected two weeks before access). Fetch in scheduled lane; run a deterministic sample in the fast gate. Bus-trace comparison is valuable but SNES memory speeds/DMA aren't modelled. |
| SingleStepTests spc700 | https://github.com/SingleStepTests/spc700 (single commit 2024-05-10) | **MIT**, "Copyright (c) 2024 SingleStepTests" | n/a (~16 MB; `v1/00.json`-style, 256 files) | Per-instruction state vectors; no README, so format/assumptions must be reverse-read from the JSON | L1 | Pin commit. Oracle source (JSMoo-based) is not independent hardware evidence. |
| undisbeliever `snes-test-roms` | https://github.com/undisbeliever/snes-test-roms (pushed 2026-05-01) | **zlib**, "Copyright (c) 2016 Marcus Rowe"; individual files carry SPDX-License-Identifier: Zlib (checked `joypad_bounce_test.asm`). Check `resources/` art for third-party notices before shipping ROM bytes | Yes: `GNUmakefile` + `bass-untech` submodule (https://github.com/undisbeliever/bass-untech, "my own personal fork of bass"). **bass / bass-untech licence not stated in GitHub metadata (unverified).** Only tags are `v20210106`, `v20210217` | Mostly none authored: header comments describe plots/graphics to compare on hardware (e.g. joypad bounce, auto-joy timing, INIDISP glitches, DMA-ends-at-HDMA-start, quick-model-1-dma-crash, scpu-a-dma-bug) | L3 | **High-value for later rungs, but not as pass/fail tests.** Treat each test as "needs an authored expected-output note from source reading + SNESdev/fullsnes" before it becomes evidence. Source is zlib so we can fork/annotate with provenance. |
| absindx `SNES-TestRoms` | https://github.com/absindx/SNES-TestRoms (pushed 2025-08-17) | **BSL-1.0** "as a general rule ... unless specified in each folder" (README + LICENSE read; per-folder overrides not audited) | Yes with asar 1.81 (asar licence reported NOASSERTION: unverified) | SA-1 RAM-protection/reboot tests; "Utility ROMs ... do not match the expected values" (hardware probes) | L3 (later, coprocessor profile) | Defer to a coprocessor milestone. Documents hardware used (SHVC-1A0N-20, SHVC-1L5B-20): a good model for how profiles should name boards. |
| takahirox `snes-rust` diagnostics | https://github.com/takahirox/snes-rust (MIT) | MIT for original diagnostics (`tests/roms/PROVENANCE.md`: `smoke.bin`, in-memory generated DMA guests); the bundled demo games are "All rights reserved" | Generated by Python stdlib / Rust tests | Original guests assert numeric results in WRAM | prior art | **Do not copy bytes.** Use as a pattern (generate original guests in-project) and as a warning (their DMA/audio claims are their own). |

### Unverified or not redistributable (do not vendor; reference or ask the author)

| Fixture | Source URL | Licence finding | Notes |
|---------|-----------|-----------------|-------|
| PeterLemon "krom" `SNES` | https://github.com/PeterLemon/SNES | **No LICENSE file** (GitHub: no licence; README grants none, says code is by "krom (Peter Lemon)"). Repo also contains `Translate/` text, `SPC700/FFVIIPrelude.spc`, `Axel-F.spc` and similar third-party-derived content | **Do not vendor.** Useful for the ideas (CPU/SPC700 test layout) only. Could ask the author for a written grant per file. |
| rainwarrior `SNES_stuff` (ctrltest, mset, twoship, elasticity, colourmath, multest, extbgtest, palcycle, iplfast...) | https://github.com/bbbradsmith/SNES_stuff | No repo licence. Only `dizworld` states a licence: source **CC BY 4.0** (art from OpenGameArt under CC licences with per-asset notes). `twoship`/`colourmath` readmes cover art only. Binaries are committed (.sfc) | Treat all but `dizworld` as unverified. `ctrltest` is the most useful (24-bit controller line reads, auto-read variants); request a licence from the author or write an original equivalent. |
| blargg SNES tests (`blargg_2010-03-14.zip`: controller_strobebehavior, test_timer_*, timer_at_power_reset, exec_io tests, RAM-disable-IPL) | https://snescentral.com/article.php?id=1115 (mirror, "last updated June 22, 2017") ; original host http://blargg.8bitalley.com/parodius/snes-tests/ returned **404** (and an expired TLS certificate via WebFetch) | No licence. Mirror footer: "(c) Evan G ... Do not use material on this site without permission." Test descriptions on the page are the mirror author's guesses | **Do not vendor.** Topically important (timers, IPL RAM disable, strobe behaviour) so write original equivalents from source-derived semantics, or obtain permission. TASVideos page records higan/lsnes/BizHawk passing 9/9. |
| byuu/Near DMA & HDMA tests (test_dma, test_dmavalid, test_dmasync, test_hdma, test_hdmatiming, test_hdmadisable, test_hdmasync, test_mdrhdma) | https://snescentral.com/article.php?id=1123 (updated June 24, 2017; "packages include source code") | No licence; same site notice; author attribution on the page is byuu | Per page "only show a blue screen". **Do not vendor.** Ask rights holder; otherwise write original DMA/HDMA diagnostics. |
| `higan/snes-test-roms` (aggregate: blargg-spc-6, PeterLemon, tukuyomi bsnes tests, lidnariq PPU bus activity and SMP clock measurement, tepples, KungFuFurby, VitorVilela7, 93143 hblank-dma-vram, absindx, gilyon, undisbeliever ...) | https://gitlab.com/higan/snes-test-roms (GitLab API: `license: null`) | Aggregate with no licence and mixed authorship | Use only as a **discovery inventory** of what exists. Never the source for vendored bytes; each item needs its own upstream licence check. |
| Other SNESdev-listed items: gradient-test (NovaSquirrel, SMWCentral), Two Ship, PPU bus activity, Elasticity, mset, forum multiplier thread | https://snes.nesdev.org/wiki/Emulator_tests | Index page says only that the wiki footer is CC0, which "covers the wiki's content, not necessarily the linked ROMs" | Inventory only. |
| SourMesen `SnesTests`, VitorVilela7 `SnesSpeedTest`, darthcloud `blueretro_test_rom_snes`, ddribin `hdrv-snes-test` | GitHub (via repo search) | None found by GitHub metadata, except ddribin: CC0-1.0 per metadata (content/`pics` not audited) | Unverified; low priority. |
| Nintendo "Official SNES testing suite" (SNES Test Program, Controller Test Program, Aging Cassette), Mega Man X2/X3 Cx4 test, SPC7110 Check Program | https://tasvideos.org/Emulatorresources/SNESaccuracytests | Commercial/Nintendo copyright; no licence stated | **Excluded from source and public CI.** Whether the owner uses them privately (never committed) is `blocking-human`. TASVideos page is a useful historical results table (not an oracle). |

### Toolchain licences (for "rebuild from source" claims)

| Tool | Licence finding | Use |
|------|-----------------|-----|
| ca65/ld65 (cc65) | zlib (LICENSE read, https://github.com/cc65/cc65, pushed 2026-11-08) | Builds gilyon tests and both audited homebrew games. **Preferred assembler.** |
| bass / bass-untech | Unverified (no licence in GitHub metadata) | Needed by undisbeliever tests; risk if we must redistribute binaries or build recipes. |
| spcasm | Unverified at source | Needed by spctest. |
| asar | Reported NOASSERTION (unverified) | Needed by absindx tests. |
| WLA-DX | NOASSERTION in metadata (unverified) | Used by rainwarrior iplfast. |

---

## Legally Clean Playable Homebrew Candidates

| Candidate | Source URL | Licence evidence | Hardware profile | Verdict |
|-----------|-----------|------------------|------------------|---------|
| **Castle Platformer** v1.04 | https://github.com/undisbeliever/castle_platformer (last push 2022-04-26) | Code/maps/runtime **MIT**, "Copyright (c) 2015, The UnDisbeliever" (LICENSE read). README says art is CC0 from OpenGameArt (Jetrel "Castle Platformer", qubodup "Simple SVG ice platformer tiles", Jason-Em/GrafxKid "Classic hero and baddies pack"); I could not re-open OGA (HTTP 403 to my fetch), but snes-rust's audit independently records the same CC0 per-asset sources. Shared runtime `undisbeliever/1gam-common` (MIT per GitHub metadata) | `config.h` `REGION NTSC`; no audio upstream. Build needs pcx2snes, ucon64, Tiled, python3-tmx, ImageMagick (heavy; snes-rust replaced the converters) | **Best candidate for a replay scenario.** Inherit snes-rust's audit lessons: exclude `credits.pcx`/`credits.xcfgz` (GIMP font uncertainty) and replace the credits screen; pin exact commits. Do not copy their build scripts or hashes. |
| **Memory Game** | https://github.com/undisbeliever/memory-game (last push 2022-04-26) | README: "This game is released under the MIT license" (explicitly the game, not just code); GitHub: MIT. `1gam-common` runtime MIT | Upstream `config.h` has `REGION PAL` (!), silent; 30-card matching puzzle; D-pad+B only | Good second scenario (different state machine, joypad-only). Needs an NTSC rebuild (change region flag) and replacement `sprites.pcx` lettering if font provenance is unclear (snes-rust excluded it). Same-author shared library means it is not independent evidence of runtime diversity. |
| NovaSquirrel `snes-platformer-example` | https://github.com/NovaSquirrel/snes-platformer-example (pushed 2025-07-08) | `LICENSE.txt` is an MIT-style grant ("Copyright (c) 2022 NovaSquirrel"); GitHub reports "Other". README credits Kenney 16x16 (surt/kenney) and GrafxKid art from OpenGameArt (licences unverified: OGA 403); audio samples public-domain per `audio/samples/nesdoug/_source.txt` | Uses Terrific Audio Driver (SPC700 + DSP music; driver zlib, compiler MIT per its LICENSE.md); repo ships `tad-compiler.exe` binary; makefile derived from Damian Yerrick's template (permissive notice read); has `lz4` code (licence unchecked) | **Promising for an audio-carrying scenario**, but needs a per-asset audit (art, songs, lz4, prebuilt compiler binary) before it is cleared. Later milestone. |
| Sure Instinct | https://github.com/BenjaminSchulte/SureInstinct | MIT per GitHub; contains its own engine/toolchain (FMA assembler, QT bsnes-plus fork) | Author says it may be hard to compile and offers no support | Not recommended as a fixture (build cost, unaudited assets). |
| snes-rust demos (`shionari.sfc`, `yonaki.sfc`) | https://github.com/takahirox/snes-rust | "All rights reserved" with maintainer permission for their own site only; MIT does not cover the games | n/a | **Excluded.** Not redistributable by us. |
| Lizard (rainwarrior, itch.io) | itch.io devlog | Source CC BY; content excluded from licence; may be NES-only (snippet unclear) | unknown | Not a candidate. |

**Other original option:** generating an original in-project playable (e.g. a minimal game) removes all rights questions but costs authoring time; keep as a fallback if audits of the above stall.

---

## Feature Landscape

### Market table stakes (what any SNES emulator is expected to do; sequencing is project-specific)

| Feature | Why expected | Complexity | Notes / when for Superfriendo |
|---------|--------------|------------|-------------------------------|
| ROM loading with header detection (LoROM/HiROM/ExHiROM, copier-header strip, checksum validation, region byte) | Cannot run content otherwise | LOW-MED | Leads: SNESdev ROM_header (header at `$FFC0` in CPU space; file offset $7FC0 LoROM, $FFC0 HiROM, $40FFC0 ExHiROM; map mode in `$FFD5`; coprocessor nibble in `$FFD6`; region `$FFD9`). First slice: LoROM only; **reject unsupported mappers/chips explicitly with a refusal, never guess**. |
| 65C816 CPU (emu/native modes, all addressing modes, interrupts, mul/div, WRAM port) | Core | HIGH | A0. Vectors available (L1) and ROM suite (L2). |
| PPU: BG modes 0-7, OBJ, windows, color math, mosaic, hires/interlace, Mode 7 | Visible output | HIGH | Stage: modes 0/1 + OBJ first (A1), later modes by evidence. Many tricky cases listed on SNESdev "Tricky-to-emulate games" (leads, mapped by hardware area) |
| DMA + HDMA (8 channels; priority; HDMA tables direct/indirect) | Nearly all games rely on it | MED-HIGH | HDMA in A1; documented revision quirks (lead) belong to the profile claim. |
| Auto-joypad read and manual strobe | Input | LOW-MED | Lead: auto-read begins at vblank start, runs ~3 scanlines, `$4212` bit 0 = busy; manual `$4016/$4017` for 24-bit/mouse-class devices (SNESdev Controller_reading). Input timing is part of the replay format. |
| SPC700 + S-DSP audio, IPL | Games upload sound code | HIGH | A2; IPL decision first (headline #2). Leads: 64 KiB ARAM, three timers (8/8/64 kHz), 8 voices, BRR, Gaussian interpolation, echo/FIR. **Source discrepancy to resolve:** SNESdev S-SMP gives CONTROL (`$F1`) reset `$B0`; fullsnes lists `$80`. Leave to test-derived resolution. |
| Video/audio output to host (frame buffers, PCM) | Playability | LOW-MED | Via raw outputs; presentation is a host concern. |
| Battery SRAM load/save | Many games need it | MED | Profile D; save format distinct from state format. |
| Save states, rewind, fast-forward, screenshots, cheats | Common features in popular emulators | MED-HIGH | **Not table stakes for this project's first milestone.** State format, if any, is a separate versioned artifact tied to determinism work. |
| Coprocessor support (DSP-1..4, GSU/Super FX, SA-1, Cx4, S-DD1, SPC7110, ST01x) | Needed by a subset of commercial games | VERY HIGH | Each chip = its own profile; several need external firmware. Not first profile. |
| PAL/regional support, overscan and aspect handling | Library coverage | MED | Separate profile (C). |
| Controller mapping, window, shaders, configuration UI | Users expect a full frontend | MED | Host concerns; outside the core. |

### Project table stakes (must exist for the North Star, regardless of market expectations)

| Feature | Why required | Complexity | Dependencies |
|---------|--------------|------------|--------------|
| **Named profile object + claim records** (hardware revision stance, region, mapper, chips, peripherals, timing fidelity) and a per-claim evidence list | Core Value: honest claims | MED | None; defines the vocabulary for everything else. Refusal path for out-of-profile content. |
| **Deterministic machine core, host-free** (no files, clocks, devices inside) | Core Value | MED | Requires explicit input-timing and output-separation model |
| **Headless runner** (loads content, applies recorded input, advances N frames/cycles, emits machine progress, raw video, raw audio separately, exit code) | Evidence and CI | MED | Core; fixture pipeline |
| **Deterministic input recording ("movie")** with explicit timing and fresh isolated state | Replay evidence | MED | Auto-joypad semantics (what is sampled when). Must record machine profile in the header. |
| **Semantic guest assertions + hashes** (WRAM/zero-page results, APU port protocol, on-screen text, game state) | Hashes prove only repeatability | MED | Fixtures with authored pass criteria |
| **Fixture intake pipeline**: source URL, pinned commit, toolchain, build steps, exact SHA-256, licence text, redistribution decision, accessed date | Rights rule; hash is not permission | LOW-MED | Per-fixture `blocking-human` approval |
| **Negative controls** (no input, wrong input, impossible expectation, corrupted fixture, missing skipped check fails visibly) | Prevent always-pass harness | LOW | Runner |
| **Canonical local command == fast CI path** | AGENTS.md | LOW | Early |
| **Refusal behaviour for unsupported content** (malformed/oversized ROM, unsupported mapper/chip/region, bad buffers) with state preservation on failed load | Boundary contract | LOW-MED | Header detection |
| **Installed-artifact consumer proof** | AGENTS.md: test the artifact users install | MED | First consumer decision |

### Differentiators

| Feature | Value Proposition | Complexity | Notes |
|---------|-------------------|------------|-------|
| **Evidence ladder with per-profile support matrix** published with the code (claims link to fixture IDs and runs) | Directly answers "what exactly works?" | MED | The matrix itself is deliverable output; prior art: snes-rust docs per-issue validation (copy the idea, not the structure) |
| **Tri-output observation** (progress/video/audio) plus semantic asserts as first-class replay artifacts | Catches silent audio, stuck video, early halts | MED | Include signal-level audio asserts (not just non-zero), raw framebuffer before scaling |
| **Rebuilt-from-source fixtures bound to hashes** (fetch pinned source, build, compare, run) | Stale binaries cannot satisfy a new change | MED | ca65/ld65 path verified; others need toolchain-licence decisions |
| **Per-test "expected result notes"** for observational hardware tests (turn undisbeliever-style demos into mechanical checks with documented derivation) | Converts demos into evidence | HIGH, long-lived | Do per test, only after the subsystem exists; cite SNESdev/fullsnes and label as lead until a test confirms |
| **Optional timing-fidelity tiers named in the profile** (e.g. instruction-level, scanline-level, cycle-level) with the claim bound to the tier | Avoids false accuracy claims; allows performance work without breaking claims | MED | Mirrors the published bsnes profile idea only as an observation (accuracy/balanced/performance are bsnes' own labels, GPLv3 docs) |
| **libfuturo adapter proof** (one canonical core + small adapter) | Owner-requested integration test | MED | Per project docs: logical-button 32-bit mask sampled at advance start; one content byte span; gray8/RGB24/index8 video; S16 audio. **Fit concerns to test, not assume:** SNES auto-joypad sampling happens at vblank, SNES video is 15-bit BGR (RGB24 conversion needed), 256x224/239 (hires 512, interlace up to 448/478) frame geometry, 32 kHz-class stereo audio, content needing IPL/firmware side inputs. I did not re-inspect libfuturo; this is from the project docs. |
| **Deterministic replay as the regression format** for the CI fast lane | Fast, trustworthy feedback | MED | Bounded by fixture rights |
| **Compatibility corpus restricted to legally clean scenarios** with an honest "this does not predict commercial compatibility" statement | Credibility | LOW | Companion to the matrix |

### Anti-Features (do not build, or do not build yet)

| Feature | Why requested | Why problematic | Alternative |
|---------|---------------|-----------------|-------------|
| Unqualified "plays X% of the library" or "cycle-accurate" claims | Marketing, user expectation | Violates the Core Value; no oracle; commercial ROMs cannot be in CI | Per-profile claim tables tied to fixtures |
| Bundling or auto-fetching commercial ROMs, Nintendo test programs, protected firmware (IPL, coprocessor ROMs) | "Just works" experience | Rights; hash is not permission | Original/clean-room replacements; user-supplied optional files outside source/CI; explicit owner decision |
| Copying another emulator's timing tables, chip implementations, accuracy-profile structure, or hacks | Fast start | GPL/licence contamination (bsnes docs: GPLv3), borrowed bugs, "differential agreement" self-deception | Derive from primary docs and tests; use others only as inventories |
| Vendoring third-party test ROM binaries from collections (higan collection, SNES Central mirrors) | Convenient | No licence grant; unknown provenance; no pass criteria | Build from verified-licence source or write originals |
| Full coprocessor suite in the first profile | Wide compatibility appeal | Firmware rights, separate chips, unbounded schedule | Profile F per chip, later |
| Savestates/rewind/netplay/shaders/frontends in milestone 1 | Competing emulators have them | Not required for the evidence goal; state format creates compatibility obligations and slows determinism proof | Add after core is stable; separate versioned format |
| HLE shortcuts presented as hardware behaviour (e.g. IPL upload protocol shortcut, HLE coprocessors) | Avoids firmware | Fails tests that execute the real code path (`spctest` jumps to IPL ROM); hides timing | Allow only as a named, labelled profile mode with explicit non-claims |
| Mid-scanline-accurate everything up front | Accuracy appeal | Large cost before a runner exists; no clean oracle yet | Scanline-level first; refine per measured failing evidence |
| Hardware/emulator comparison as proof (matching another emulator's output) | Cheap "verification" | Shared assumptions; AGENTS.md says it is not proof | Use as a bug finder only |
| Broad CI matrices and caches before a measured need | Familiar practice | AGENTS.md: add jobs only for distinct failure classes | One local command, one fast required lane |

---

## Feature Dependencies

```
Profile object + claim records
    └──requires──> ROM header detection + refusal paths
                       └──requires──> Original diagnostics (L0) generator [fixture pipeline]

Deterministic core
    ├──requires──> Machine clock/scheduler model (scanline-level first)
    │                  ├──requires──> 65C816 CPU ──verified by──> SingleStepTests/65816 (L1) ──> cputest (L2)
    │                  ├──requires──> DMA/HDMA ──verified by──> original DMA diagnostics ──> undisbeliever (L3, with expected-result notes)
    │                  └──requires──> PPU registers/VRAM/CGRAM/OAM ──raw framebuffer──> Castle replay (L4)
    ├──requires──> Auto-joypad/input model ──requires──> Movie (input recording) format
    └──requires──> APU: IPL decision ──requires──> SPC700 ──verified by──> SingleStepTests/spc700 (L1) ──> spctest (L2)
                                          └──requires──> DSP/BRR/echo ──> Memory Game with original music (L4 audio)

Headless runner ──requires──> Core + Movie + raw output taps (progress/video/audio)
Installed-consumer proof ──requires──> Headless runner + package format (decision)
libfuturo adapter proof ──requires──> Headless runner + core contract (do not extend libfuturo speculatively)
SRAM profile ──requires──> save-file format decision (distinct from state format)
Coprocessor profile ──requires──> firmware rights decision (blocking-human) + per-chip fixtures
PAL profile ──conflicts-with (as an assumption)──> NTSC-only constants baked into the core
```

### Dependency Notes

- **cputest requires almost nothing else**, which is why A0 is the earliest honest executable path.
- **spctest requires the IPL decision**, so the audio rung is gated by a rights call, not by engineering effort.
- **Castle Platformer replay requires** PPU (BG, OBJ, scrolling), NMI/IRQ delivery (game loop), DMA, joypad auto-read; it does not require audio.
- **Memory Game (original upstream) requires an NTSC rebuild** (upstream region flag is PAL).
- **PAL conflicts with hard-coded NTSC timing constants** (lead: 312 lines, different master clock); parameterize timing by profile from the start even if only NTSC is claimed.

---

## MVP Definition

### Launch With (first milestone slices, in order)

- [ ] **Profile + claim record skeleton, ROM header detection, refusal paths** (LoROM/NTSC only) — everything else hangs off it.
- [ ] **Headless runner + movie format + tri-output observation + negative controls**, driven by an original in-project diagnostic (L0).
- [ ] **65C816 core verified by SingleStepTests/65816 sample and `cputest` (L1/L2)** with minimal PPU/DMA/joypad as needed (A0).
- [ ] **PPU modes 0/1 + OBJ, NMI/IRQ, HDMA** sufficient for Castle Platformer replay (A1), with semantic assertions (L4).
- [ ] **Canonical local command + fast CI path** from the first runnable commit.

### Add After Validation (v1.x)

- [ ] **APU (SPC700 + DSP) with documented IPL stance**; `spctest`, spc700 vectors, modified Memory Game with original audio (A2).
- [ ] **libfuturo adapter proof** and installed-artifact consumer once the runner contract is stable.
- [ ] **Authored expected-result notes** for chosen undisbeliever tests (L3), one per subsystem touched.
- [ ] **HiROM and SRAM** profiles with original diagnostics.
- [ ] **Measured performance lane** on an equal workload (cputest full and Castle replay).

### Future Consideration (v2+)

- [ ] PAL profile; remaining PPU modes (2-7, hires, interlace, Mode 7 EXTBG) with per-mode evidence.
- [ ] Peripherals (mouse, multitap, Super Scope); coprocessors one chip at a time with firmware rights resolved.
- [ ] Save states and rewind as separately versioned artifacts.
- [ ] Physical-hardware observation (`blocking-human`; none planned).

---

## Feature Prioritization Matrix

| Feature | User/Project Value | Cost | Priority |
|---------|-------------------|------|----------|
| Profile + claim records, refusal paths | HIGH | MED | P1 |
| Headless runner + movie + separate outputs | HIGH | MED | P1 |
| 65C816 + L1/L2 verification | HIGH | HIGH | P1 |
| Fixture intake pipeline (provenance, hashes, licence) | HIGH | LOW-MED | P1 |
| PPU modes 0/1 + OBJ + HDMA + interrupts | HIGH | HIGH | P1 |
| APU + IPL stance + spctest | HIGH | HIGH | P2 (gated by rights decision) |
| libfuturo adapter proof | MED-HIGH | MED | P2 |
| Authored L3 expected-result notes | HIGH (long-term) | HIGH | P2/P3 |
| HiROM, SRAM | MED | LOW-MED | P2 |
| PAL, other PPU modes, peripherals | MED | MED-HIGH | P3 |
| Coprocessors | MED | VERY HIGH | P3 |
| Save states, rewind, frontend polish | LOW (for this North Star) | MED-HIGH | P3 |

---

## Competitor / Prior-Art Notes (inputs, not oracles)

| Reference | What to take | What not to take |
|-----------|--------------|------------------|
| snes-rust (https://github.com/takahirox/snes-rust, MIT) | Pattern of source-built audited games with allowlist, exact commit pins, replacement credits/lettering; original generated diagnostic guests; explicit "this does not establish ... support" disclaimers; IPL-free HLE as a documented non-claim | Its status/results do not qualify Superfriendo; its hashes and build scripts are its own; its demo games are not redistributable by us |
| bsnes/ares/higan family (GPLv3 for bsnes core per libretro docs) | Published idea of named accuracy/performance profiles; list of firmware files per coprocessor; frame rates reported by the libretro core (~60.0988 NTSC, ~50.0070 PAL) as observational data | Source code, tables, structure, accuracy claims |
| TASVideos accuracy page (https://tasvideos.org/Emulatorresources/SNESaccuracytests) | Historical pass/fail record for blargg suite, Nintendo suite, Cx4, SPC7110 across higan/lsnes/BizHawk/snes9x/ZSNES | Not an oracle; results are for old emulator versions |
| SNESdev "Tricky-to-emulate games" | Map of hardware areas where bugs bite (open bus, NMI/IRQ edge cases, VRAM-write-during-render, DMA/HDMA timing, SPC cycle sensitivity, RAM power-on state) to design original diagnostics | Naming commercial games in public fixtures |

---

## Gaps to Address (phase-specific research needed later)

- **IPL rights and fidelity**: legal comfort with an original replacement IPL; behaviour that games/tests depend on beyond the upload protocol (RAM state after boot, `$F1` control bits, `$FFC0` readback). Needs primary-source + test-derived research before the audio phase.
- **Original diagnostic suite design**: DMA/HDMA, PPU registers, timers, strobe behaviour, SRAM, HiROM. Because most public tests are unlicensed, plan to author originals from SNESdev/fullsnes and publish expected outputs with `evidence = source-derived` labels.
- **SingleStepTests provenance**: identify the reference models behind the 65816 and SPC700 vectors (README for 65816 does not name one; spc700 has no README) before treating them as independent evidence.
- **gilyon `font.bin` provenance** and spcasm/bass/asar licence status.
- **OpenGameArt asset licences** (my fetches got HTTP 403): re-verify art licences for Castle, Nova example before intake.
- **Console-revision stance**: which S-CPU/S-PPU revision behaviours the first profile claims or explicitly excludes.
- **First-consumer decision** (native vs browser) affects the first host adapter but not the core; leave to discussion.
- **libfuturo fit** was not re-examined here; confirm with a small adapter proof (see differentiators).
- **Frame rate/clock constants**: SNESdev Timing page gives 945/44 MHz (~21.4773 MHz) NTSC master clock, 1364-clock lines, 262 lines; derived ~60.09 Hz (the page does not state the frame rate; libretro/bsnes reports ~60.0988). Treat as leads, to be verified against tests.

---

## Sources

Hardware leads (SNESdev wiki, community-maintained, CC0 wiki content; accessed 2026-11-09; confidence MEDIUM as leads):
- https://snes.nesdev.org/wiki/Emulator_tests (13 test entries; no per-ROM licences)
- https://snes.nesdev.org/wiki/Timing, /Memory_map, /ROM_header, /DMA_registers, /S-SMP, /Booting_the_SPC700, /Controller_reading, /Tricky-to-emulate_games, /Main_Page
- https://problemkaputt.de/fullsnes.htm (fullsnes; consulted for APU boot ROM/`$F1`; first 100k characters only)
- https://docs.libretro.com/library/bsnes/ (via `libretro/docs` `docs/library/bsnes.md`; GPLv3 core, firmware list, frame rates)

Fixture and licence evidence (accessed 2026-11-09; confidence HIGH where the LICENSE text was read):
- https://github.com/gilyon/snes-tests (MIT), including `cputest/README.md`, `cputest/main.asm`, `spctest/README.md`, `spctest/spctest.asm`
- https://github.com/SingleStepTests/65816 (MIT, `LICENCE`), https://github.com/SingleStepTests/spc700 (MIT)
- https://github.com/undisbeliever/snes-test-roms (zlib), https://github.com/undisbeliever/bass-untech (licence unstated)
- https://github.com/absindx/SNES-TestRoms (BSL-1.0 general rule)
- https://github.com/PeterLemon/SNES (no licence), https://github.com/bbbradsmith/SNES_stuff (no repo licence; `dizworld` CC BY 4.0)
- https://snescentral.com/article.php?id=1115 (blargg), https://snescentral.com/article.php?id=1123 (byuu DMA/HDMA); site notice "Do not use material on this site without permission"
- http://blargg.8bitalley.com/parodius/snes-tests/ (404 / expired certificate when accessed)
- https://gitlab.com/higan/snes-test-roms (no licence), https://github.com/akatsuki105/snes-test-roms (clone with TODO)
- https://tasvideos.org/Emulatorresources/SNESaccuracytests (Nintendo suites, Cx4, SPC7110; no licences)
- https://github.com/undisbeliever/castle_platformer, https://github.com/undisbeliever/memory-game, https://github.com/undisbeliever/1gam-common (MIT per LICENSE/metadata)
- https://github.com/NovaSquirrel/snes-platformer-example (MIT-style LICENSE.txt), https://github.com/undisbeliever/terrific-audio-driver (zlib/MIT/ISC by component)
- https://github.com/takahirox/snes-rust (MIT; `tests/roms/CLEARED-GAMES.md`, `tests/roms/PROVENANCE.md`; demos all rights reserved)
- https://github.com/cc65/cc65 (zlib)

Method note: search-provider MCPs were disabled in `.planning/config.json`, so the `research-plan` seam was not used; research ran via `gh api`, WebFetch and WebSearch directly. No third-party files were downloaded or executed; SHA-256 hashes for fixtures are to be recorded at intake.
