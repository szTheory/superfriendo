# Capability Envelope — s0-ntsc-lorom at L0 diagnostic/model

This document states what the software model supports and does not support on the first
screen for the `s0-ntsc-lorom` profile at the **L0 diagnostic/model** evidence rung. It is
model-not-qualified hardware: no console, revision, cartridge, peripheral, host or timing is
observed here. It makes no commercial compatibility claim and no audio-fidelity claim. The
standing repository boundary applies: a green model case, a repeatable hash or another
program's output does not establish hardware behaviour.

The feature facts below come from the implemented core (`c/core/sys.c`, `c/apu/`) and from
the existing claims, not from hardware. Each row names the claim or case that carries it.

## Evidence and citation rules

- Required-lane evidence is cited by its claim id and case name: `ppu-model-001`
  (`core-tests`) and `apu-integrated-001` (`core-tests`, `apu-tests`, `dsp-tests`,
  `audio-claim-ipl`).
- Owner-local evidence is cited only as owner-local: `boot-envelope-001` (`boot-cases`,
  `boot-replay`) and the Phase 24 `libretro-boot` exact-module row. These need the pinned
  cc65 and the built module, and are citable only on their recorded owner-local run.
- Owner-local evidence is never presented here as required-lane evidence, and this document
  creates no new profile, dependency or required-lane row.

## Supported first-screen features

| Feature | Status | Evidence or reason |
|---------|--------|--------------------|
| Mode 1 BG1 4bpp | supported | `ppu-model-001` (`core-tests`); model rule in `snes_m1_bg_pixel` |
| Mode 1 BG2 4bpp | supported | `ppu-model-001` (`core-tests`); model rule in `snes_m1_bg_pixel` |
| Mode 1 BG3 2bpp | supported | `ppu-model-001` (`core-tests`); model rule in `snes_m1_bg_pixel` (16-byte tile rows) |
| 8x8 tiles | supported | `ppu-model-001` (`core-tests`); selected per layer when the BGMODE size bit is clear |
| 16x16 tiles | supported | `ppu-model-001` (`core-tests`: `ppu.mode1-bg16-*`); model rule in `snes_m1_bg_pixel16` |
| +1 / +16 / +17 quadrants | supported | `ppu-model-001` (`core-tests`: `ppu.mode1-bg16-*`); top-left entry plus +1, +16, +17 tile-index offsets, wrap modulo 0x400 |
| `$2106` mosaic 1x1-16x16, per-layer enable, screen-anchored | supported | `ppu-model-001` (`core-tests`: `ppu.mosaic-*`); block grid anchored at screen 0, block origin fetch, OBJ never mosaicked |
| OBJ in Mode 1 | supported | `ppu-model-001` (`core-tests`); `boot-envelope-001` (`boot-replay` named OBJ pixel 0x7c1f); `snes_obj_line` runs only in Mode 1 |
| HDMA patterns 0-4 | supported | `ppu-model-001` (`core-tests`); `boot-replay` HDMA gradient pixels; model rule in `snes_hdma_line` (patterns 5-7 and B-to-A refused) |
| Colour math and windows | supported | `ppu-model-001` (`core-tests`: `ppu.math-bg3-enable`, `ppu.m7-tm-bit1`, `ppu.m7-tsw-gate`); `boot-replay` blended/plain colour-math band |
| Forced blank and brightness | supported | `ppu-model-001` (`core-tests`); `snes_render_line` forced-blank bit and floor-scaled 5-bit brightness model rule |
| Documented SPC700 upload handshake | supported | `apu-integrated-001` (required-lane `core-tests`: `apu.ipl-upload-note`); `boot-envelope-001` (owner-local `boot-cases`: `boot.handshake`) |

## Unsupported first-screen features

| Feature | Status | Reason or existing refusal/model rule |
|---------|--------|----------------------------------------|
| Mode 0 BG2-BG4 | unsupported | only one 32x32, 8x8-tile, 2bpp Mode 0 BG1 is modelled; BG2-BG4 are not drawn |
| Modes 2-6 | unsupported | the line renderer composes only Mode 0 BG1, Mode 1 and Mode 7 BG1; Modes 2-6 show the backdrop |
| Hires / interlace | unsupported | the model frame is fixed 256x224; hi-res and interlace modes are not modelled |
| Offset-per-tile | unsupported | not modelled |
| Direct color / EXTBG | unsupported | `ppu-model-001`: Mode 1's 16-colour BG1 ignores CGWSEL bit 0 (`ppu.mode1-direct-color-scope`); direct colour is applied only to Mode 7 BG1 (`ppu.m7-direct-color`), which is not the Mode 1 first screen; `$2133` is stored or ignored |
| Mode 7 OBJ | unsupported | `ppu-model-001`: a transparent or masked Mode 7 BG1 pixel shows the backdrop; no sprite is composed |
| OBJ 34-tile / time-over limit | unsupported | `ppu-model-001`: only a 32-sprite range limit is modelled; the per-line tile limit and time-over flags are not |
| Coprocessors | unsupported | no enhancement chip is modelled |
| PAL | unsupported | only the `s0-ntsc-lorom` profile exists; PAL region and timing are not modelled |

## Boundary and empty behavior

- **8x8 vs 16x16:** selected per layer on BGMODE bits 4-6. An unset bit leaves that layer at
  8x8; bit 7 has no Mode 1 effect because BG4 is not drawn.
- **Mosaic size:** `$2106` low nibble selects 1x1-16x16; 1x1 is the identity. Enable is
  per-layer (low bits), the block grid is anchored at screen 0, and OBJ is never mosaicked.
- **Mode 1 bit depth:** BG3 is 2bpp while BG1 and BG2 are 4bpp. BG3 uses 16-byte tile rows and
  a `palette*4` index; BG1/BG2 use 32-byte rows and `palette*16`.
- **Empty 16x16 map entries:** resolve to tile 0 with quadrants 0, 1, 16 and 17, and wrap
  modulo 0x400.
- **Empty input:** with no OBJ, mosaic disabled, or zero enabled layers, the pixel resolves to
  the backdrop (CGRAM 0) or to the defined model output for the mode; nothing is invented.

## Ordering and interaction

- **BG priority:** the Mode 1 rank table orders OBJ priority 0-3 and the BG1/BG2/BG3 low/high
  ranks; BGMODE bit 3 selects the rank row. A higher rank wins.
- **Window evaluation before colour math:** a window removes a layer pixel before the priority
  comparison; colour math is applied after composition, so a masked pixel never contributes.
- **Mosaic before layer composition:** the BG fetch (scroll, map wrap, tile, flip, palette,
  priority bit) is evaluated at the block origin, while the window and the priority comparison
  stay at the actual pixel.
- **Mode 1 BG3 2bpp vs 4bpp boundary:** the depth changes the tile stride and the palette base,
  as above; the compositor reads each layer at its own depth.
- **Colour-math / window overlap:** the colour window W1 gates math outside it (CGWSEL `$10`);
  a pixel inside the window is blended and the same row outside the window is plain.

## PPU status, beam and multiply reads (BOOT-07)

- `$2134-$2136` (multiply result), `$2137` (latch) and `$213C-$213F` (beam) are `not_tested`.
- Reads return open-bus zero in the model; these registers are not modelled.
- The boot guest reads only `$213B` (CGRAM readback) at `fixtures/boot/boot-guest.s:387,389`;
  it never reads `$2134-$2136`, `$2137` or `$213C-$213F`.
- Exact reopening condition: a **named title profile** or a boot-envelope need that reads PPU
  status, beam or multiply registers. Until then these reads stay deferred at `not_tested`.

## Evidence boundary

- Every hardware and commercial line is `not_tested`. No console, revision, cartridge,
  peripheral, host, timing or audio device is qualified.
- This envelope is not a compatibility or accuracy claim and does not assert that a game boots.
- No new profile is created: the only profile named here is `s0-ntsc-lorom`. The feature rows are
  L0 diagnostic/model statements; the owner-local rows (`boot-envelope-001` and the Phase 24
  `libretro-boot` delivery) are cited only as owner-local L4 evidence and do not raise the
  envelope's rung.
- The supported and unsupported rows describe the model's rules. They do not upgrade any
  owner-local observation to required-lane evidence.

## Deferred guarded trial (v1.5)

The guarded trial was deferred because no owner version-2 guarded request and no
revision-matched six-area evidence were supplied. No owner image was read, installed or
launched; the recorded outcome is a validated no-launch with zero effects, kept as an L5
owner-local observation and not cited here as evidence. This document records the deferral
only: it does not change any feature status, does not present the no-launch as support or
failure of any first-screen feature, and creates no new profile. The trial reopens only with
the owner version-2 guarded request naming the battery profile plus revision-matched
six-area evidence.

## End-to-end evidence and claim close-out (v1.6)

This section is additive. It records the Phase 28-29 evidence and restates the milestone
boundary; it changes no supported or unsupported row above, raises no rung, creates no
profile, and makes no hardware, compatibility, timing or audio claim.

### End-to-end evidence (Phases 28-29)

| Evidence | What it shows | Rung |
|----------|---------------|------|
| `boot-tile16` and `boot-tile16-control` (Phase 28) | render 16x16 BG1-BG3 tiles; the hand-derived frame shows the stored top-left entry plus its +1/+16/+17 quadrants, and the control differs for its own reason | L4 owner-local |
| `boot-mosaic` and `boot-mosaic-control` (Phase 28) | render `$2106` screen-anchored mosaic blocks whose fetch is evaluated at the block origin and whose window/priority decision is at the actual pixel; the control differs for its own reason | L4 owner-local |
| base boot variant | is the unchanged 8x8/no-mosaic control | L4 owner-local |
| `boot-frame-export` (Phase 29) | writes frame 6 (`video.f6`, `snes_frame_id` 7) as a 32-byte header plus 114,688 little-endian RGB565 bytes to task-owned scratch via `SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565`; the tracked observation record holds no frame bytes | L4 owner-local |
| Phase 29 module re-pin | SHA-256 `4ad83cf6e4bccf18e533d0e23761a50cb271a0b00a7fb3283c73d1dd7754785f`, superseding `fec6b95c44e6ef7e5dd38f4b141ed0df9938375209bed3c36c6b2b58810e8f26`, recorded in `docs/evidence/phase29-module-repin.md` | L4 owner-local |

### Per-seam external oracle presence

This table is evidence provenance. It changes no rung and no row above. Agreement with an
external oracle shows only agreement with that oracle's model on the stated cases, not
hardware behavior.

| Seam | External oracle | Stated cases |
|------|-----------------|--------------|
| CPU (65C816) | present | the 3,060 pinned SingleStepTests 65816 sample in the required lane; the full 5,080,400-vector set is scheduled-only and not cited |
| APU (SPC700) | partial | a 2,048-test pinned SingleStepTests SPC700 sample; no external oracle for the DSP or machine integration |
| Bus / DMA | absent | repo-authored model-contract tests only |
| Interrupts | absent | hand-derived model cases only |
| PPU | absent | no separate PPU model; pixels are hand-derived and asserted against the emulator implementation |
| Cartridge | absent | hand-derived map tables and original guests only |
| Exact module / observation path | absent | model self-consistency only |

### Per-line and mid-line model limitation

The model composes one line at a time. A register write is visible from the next line
boundary by a stated model rule. Mid-line and mid-scanline effects are not modelled. The
model frame is a 256x224 model frame, not a per-dot hardware raster.

### libfuturo adapter proof provenance

The libfuturo adapter proof is historical evidence pinned at
`4177a43e67312e2db88ab21cba13aa7350063105`. The local libfuturo sibling repository now
reports API 8, and the corrected seven-row gap list stands. LFU-04 is an authority gate, not a licence gate, because the G10 licence decision resolved Apache-2.0 on 2026-12-03.
Re-pinning or re-running the proof is a separate owner decision; this section does not
re-pin, re-run or alter the gap rows or identity values.

### Not tested (v1.6)

- 16x16/mosaic hardware behavior: the Phase 28 owner-local cases exercise the model's per-layer selection, quadrants, mosaic grid, origin fetch and actual-pixel window on s0-ntsc-lorom; they are owner-local L4 evidence not cited by the required-lane `ppu-model-001` claim; console tile selection, mosaic timing, origin fetch and revision behavior are not tested.
- owner-title feature use: no commercial or third-party title, and no title using 16x16 tiles, mosaic, HDMA, colour math or windows, is tested.
- owner-image use of the observation path: the producer, custody reader and classifier are proven only with the in-repo boot fixture and synthetic exports; no owner image, live RetroArch child or host display is tested; a non-boot frame fails closed as not-observed.
- The milestone remains L0/L4 model-level only, with no owner image, commercial compatibility, hardware accuracy, timing, audio fidelity, release, tag or binary distribution; the guarded trial stays deferred behind the owner's version-2 request and revision-matched six-area evidence, and no owner image was read, installed or launched.

### Not tested (v1.7)

- motion hardware behaviour: the Phase 32 `boot-live` guest's object motion and palette cycle are model pixels driven by the machine clock; no console sprite motion, OAM evaluation timing, scanline scheduling or revision behaviour is tested.
- audio hardware behaviour: the Phase 32 BRR tone is the B-spline DSP model's output; no console BRR decode, envelope timing, mixing, DAC or analog audio path is tested.
- audio fidelity: the tone's RMS and Goertzel fundamental are model-derived assertions, not audibility or fidelity; no listening test, reference recording or hardware comparison exists.
- timing: no vblank write window, DMA budget, sub-frame input timing or raster timing is tested; the model accepts VRAM/CGRAM/OAM writes at any time.
- host playback: the Phase 34 live run is an owner-local L5 observation of the original guest in the owner's RetroArch 1.22.2; it is not a host qualification, and the missing `superfriendo:unloaded` marker on RetroArch's quit path is recorded as an accepted override.
- compatibility: no commercial or third-party title is tested; no compatibility list exists; the Phase 34 run used only the original `boot-live` fixture.
- The milestone remains an owner-local L4/L5 observation and L0 model evidence, with no compatibility, hardware accuracy, timing, audio fidelity, release, tag or binary distribution.

### v1.8 identity and release hygiene (2026-12-11)

- The public surface was renamed from the retired codename to `Superfriendo` (ADR 0002, superseding ADR 0001; the full old → new map is in `docs/rename-map.md`). The frozen wire formats and the 25 `retro_*` exports intentionally retain the old spelling; they are format and ABI facts, not the project name.
- The exact Libretro module was re-pinned once to `3ab718b8…` on the renamed tree, folding in ROM-only save-state parity (`superfriendo-save-v1`) and the `boot-live` module case that closes the v1.7 audit's W-1.
- Save-state parity is owner-local mock evidence through the exact module: a loaded ROM-only LoROM reports a 528,476-byte state, and a serialize/unserialize round trip reproduces the following four frames' video and audio digests. The battery SRAM profile, HiROM and a faulted machine are refused by the facade; there is no cross-version snapshot promise, and no frontend save-state compatibility is tested.
- The v1.7 statement that no release or binary distribution was created is superseded by the owner-authorised public preview cadence (2026-12-10); `v0.1.0-preview.1` was published under the old name and the v1.8 preview follows under the new name. No compatibility, hardware-accuracy, timing or audio-fidelity claim is made.
- Release hygiene: the `check-rights --history` cost is bounded by a per-blob cache (warm ~23–26 s vs ~57–62 s) with detector coverage unchanged; the missing Phase 34/35 VALIDATION/SECURITY audits are dispositioned in `docs/evidence/v1.7-audit-dispositions.md`.
- The milestone adds no emulation capability. The model remains L0/L4 evidence plus the v1.7 L5 owner-local observation.

### v1.9 Deck-guided game support (2026-12-11)

- **VMAIN address remap.** The model applies the documented 32/64/128-byte VMAIN address remap on `$2118/$2119` writes instead of refusing them, so a BG map/tile upload under a remap mode is no longer silently zeroed while OAM/OBJ survive. Proven by an original Mode-1 guest whose remap-upload variant failed before the fix. The `$2139/$213A` VRAM read path stays open-bus under a remap mode (stated model limit).
- **16x16 BG tiles.** Whole-cell flip and 0x3FF wrap at a nonzero base are pinned by a required-lane case; the base quadrant rule was already correct, so the case fixes nothing and now guards it. Verified against primary documentation (10-bit character number, bits 14/15 flip, BG carry-outs).
- **Direct colour.** CGWSEL bit 0 is honoured for Mode 7 (the documented 256-colour BG1 scope: modes 3, 4 and 7), encoding `BBGGGRRR`+`bgr` as `BBb00 GGGg0 RRRr0`. Mode 1 BG1 is 4bpp, so direct colour does not apply there; a control proves the non-application. Modes 3 and 4 are still not rendered.
- **OBJ fixes.** The multi-tile OBJ name now carries the column into the high nibble, so a 16x16/32x32 sprite whose base tile's low nibble is 0xF reads the correct quadrant; OBJ colour math applies to every sprite palette (the `idx >= 192` gate is removed).
- **Load admission.** A `superfriendo-admit` tool classifies every core content-refusal id into region, size, header, cartridge or content-size, and records the farthest stage observed (refused-at-load, loaded, rendered). It reads only the load outcome and stores no owner ROM, save, path or capture. The Deck sweep's 89 refusals are load-admission results, not emulation results. Every admission also records how it was admitted: the line prints `mapping`, `region` and `size` each as `declared` or `inferred` beside a derived `admitted` summary, so a loaded image is never presented as a correct one.
- The milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim. It remains L0/L4 model evidence plus the v1.7 L5 owner-local observation. The v1.9 preview is a separate, owner-authorised pre-release with a scope note and no compatibility claim.

### v1.10 Rendering breadth (2026-12-12)

- **Modes 2-6.** Mode 2 renders BG1/BG2 4bpp with the BG3-tilemap offset-per-tile; Mode 3 renders BG1 8bpp and BG2 4bpp with the documented priority; Mode 4 renders BG1 8bpp/direct colour and BG2 2bpp with the single-row OPT; Mode 5 is forced hires with BG1 4bpp main and BG2 2bpp sub; Mode 6 is forced hires with BG1 4bpp and the two-row BG3 OPT. Cited by `ppu-model-001` cases `ppu.mode2-opt`, `ppu.mode3-bg`, `ppu.mode3-direct-color`, `ppu.mode4-bg`, `ppu.mode4-direct-color`, `ppu.mode5-hires`, `ppu.setini` and `ppu.mode6-hires-opt`.
- **Hires and `$2133`.** The fixed 256x224 model frame represents the left 256 of the 512 hires columns (model column x = hires x, source x>>1, even = sub, odd = main); the right 256 columns are not modelled. `$2133` stores all bits and acts on pseudo-hires (bit 3) plus the Mode 5/6 forced hires; interlace and overscan are line-based non-effects; EXTBG is stored and not acted on. Cited by `ppu.mode5-hires` and `ppu.setini`.
- **Direct colour.** CGWSEL bit 0 is honoured for 256-colour BG1 in Modes 3, 4 and 7, encoding `BBGGGRRR` plus `bgr` as `BBb00 GGGg0 RRRr0`; Mode 3 uses the map palette group and the sub operand; Mode 4 uses the map palette group; Mode 7 BG1 is the existing scope. 4bpp/2bpp layers and OBJ are not direct-coloured. Cited by `ppu.mode3-direct-color`, `ppu.mode4-direct-color` and `ppu.m7-direct-color`.
- **Mode 7 OBJ.** Sprite tiles are always 4bpp/16-colour from the OBSEL-selected base; the sprite palette range 128+pal*16+pixel shares CGRAM with BG1; the priority order is OBJ.3 > OBJ.2 > OBJ.1 > BG1 > OBJ.0 > backdrop; OBJ is not direct-coloured. No Mode 7-specific OBJ tilemap or 8bpp sprite tile format is modelled. Cited by `ppu.mode7-obj`.
- **Stated limits.** The leftmost-column OPT exception is not modelled (the Phase 45/46/47 OPT model); the right 256 hires columns are not modelled; Mode 7 EXTBG/BG2, OBJ colour math and mosaic, the 34-tile/time-over limit, Mode 6 16x16 tiles and colour math, interlace/overscan effects, PAL and coprocessors are not modelled.
- **Boundary.** This section supersedes the earlier "Unsupported first-screen features" rows for Modes 2-6, hires/interlace, offset-per-tile, direct colour and Mode 7 OBJ; the earlier sections remain append-only history. The milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim; it remains L0/L4 model evidence plus the v1.7 L5 owner-local observation. The v1.10 preview is a separate, owner-authorised pre-release with a scope note and no compatibility claim.

### v1.11 WRAM fix and PPU corners (2026-12-15)

- **WRAM data port.** The Phase 49 `$2180-$2183` fix: writes route to the WRAM port before the PPU dispatch instead of being dropped; the address is 17-bit (low/high/bank bit) with one-byte transfer, post-increment and wrap at 0x1FFFF; the port address is serialized in the first former HDMA reserved word with the state size unchanged; pinned by `cpu.wram-port` and `ppu.wram-port-dma`. This single re-pin folds it in.
- **Mode 5/6 16x16 tiles.** Mode 5 BG1/BG2 and Mode 6 BG1 render 16x16 tiles when BGMODE bits 4-5 (Mode 5 BG1/BG2) or bit 4 (Mode 6 BG1) select them: the stored map entry is the top-left quadrant and the +1/+16/+17 quadrants follow with whole-cell H/V flip and the 0x400 wrap, the map coordinate wraps at the 512-source-pixel extent, and the 4bpp main / 2bpp sub fetch keeps even = sub, odd = main. Mode 6 keeps the documented two-row BG3 OPT and samples it at the cell's left source column (`x & ~15`) as a stated model rule; the per-8-pixel OPT-column alternative is not_tested. Cited by `ppu.mode5-bg16-quadrants`, `ppu.mode5-bg16-flip-wrap`, `ppu.mode5-bg16-scroll-mapsize`, `ppu.mode6-bg16-opt`, `ppu.mode6-bg16-flip-wrap` and `ppu.mode6-bg16-scroll-mapsize`.
- **EXTBG.** `$2133` bit 6 in Mode 7: BG2 is composed from the same 8-bit BG1 character pixel, 128x128 tilemap and M7HOFS/M7VOFS transform as BG1; bit 7 is the per-pixel priority (set BG2.1p, clear BG2.0p) and bits 6-0 are the 7-bit BG2 CGRAM index; the documented rank order is OBJ.3 > OBJ.2 > BG2.1p > OBJ.1 > BG1 > OBJ.0 > BG2.0p > backdrop; BG2 is layer 1 so CGADSUB bit 1 applies and direct colour is excluded. The ROADMAP "its own 128x128 tilemap" paraphrase is a stated interpretation: the documented shared-tilemap reading is implemented and the separate-map reading is not_tested. Cited by `ppu.mode7-extbg` and `ppu.mode7-extbg-math`.
- **Mode 6 hires colour math.** A main-pixel-only change: the odd (main) hires pixel goes through `snes_m1_color` at source column `x>>1`; the even (sub) pixel stays the raw composite; window and colour-window sampling at `x>>1` is not_tested. Cited by `ppu.mode6-color-math`.
- **Mode 7 OBJ colour math and mosaic.** OBJ colour math is CGADSUB bit 4 for every sprite palette; BG mosaic is BG1 bit 0 on both axes and BG2 bit 0 vertical / bit 1 horizontal, evaluated at the screen-anchored block origin, with OBJ unmosaicked; the ares alternative split is not_tested. Cited by `ppu.mode7-obj-math` and `ppu.mode7-mosaic`.
- **Owner-local lane.** The Phase 51 deferral of the owner-local module/link/boot lane is closed by the Phase 52 clean-tree gate: the 12/12 result is recorded in `docs/evidence/phase52-module-repin.md` and the plan SUMMARY, not asserted here in advance. The `v0.1.0-preview.6` pre-release is authorized and pending the orchestrator, which prepares and publishes it from the final commit after the owner's one-line yes.
- **Boundary.** This section supersedes the v1.10 statements that EXTBG is stored and not acted on and that Mode 6 colour math, Mode 7 OBJ colour math and mosaic are not modelled; the earlier sections remain append-only history. The milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim; it remains L0/L4 model evidence plus the v1.7 L5 owner-local observation. The v1.11 preview is a separate, owner-authorised pre-release with a scope note and no compatibility claim.

### v1.12 Admission breadth (2026-12-16)

- not_tested: the v1.12 widened admissions — an assumed NTSC region, a two-power size mirror, a checksum pair treated as metadata, and an unambiguous headerless mapping inference — are admission facts for the model, not evidence of correctness, compatibility, hardware accuracy or timing; PAL/SECAM 50 Hz, ExHiROM/ExLoROM, S-DD1/SA-1/SPC7110 and an invalid reset vector stay exact refusals, and the 4 MiB cap is unchanged; no owner content, distribution count or hardware observation is cited.

### v1.13 Modes 2-4 completeness and Mode 5/6 corners (2026-12-16)

- **Modes 2-4 16x16 tiles.** Modes 2 and 4 BG1 and BG2 and Mode 3 BG1 render 16x16 tiles when BGMODE bit 4 (BG1) or bit 5 (BG2) selects them, using the Mode 1 quadrant rule (+1/+16/+17, whole-cell H/V flip, 0x400 wrap) through the shared cell fetch. Mode 3 BG2 16x16 and 64x64 maps on BG2 in Modes 2-4 are modelled through the same fetch but have no named required-lane case and are not claimed. Cited by `ppu.mode2-bg16`, `ppu.mode3-bg16` and `ppu.mode4-bg16`.
- **Modes 2-4 64x64 maps.** Modes 2, 3 and 4 select and wrap 64x64 maps on BG1 (BG1SC bits 1-0) at the per-axis extent `hs * (big ? 512 : 256) - 1` source pixels, where `hs` is 1 or 2 from the horizontal map-size bit and `big` is the layer's 16x16 size bit. Cited by `ppu.mode2-map64`, `ppu.mode3-map64` and `ppu.mode4-map64`.
- **Modes 2-4 mosaic.** `$2106` mosaic applies to BG1 and BG2 at the screen-anchored block origin with the per-layer enable bit, while the window and the priority comparison stay at the actual pixel; in Mode 2 the OPT entry is evaluated at the mosaic-origin column (a stated model rule, with the actual-pixel alternative not_tested). Cited by `ppu.mode2-mosaic`, `ppu.mode3-mosaic` and `ppu.mode4-mosaic`.
- **Leftmost OPT exception.** Modes 2 and 4 implement the documented leftmost-column OPT exception as both halves together: visible column 0 uses the layer's normal HOFS/VOFS and OPT entry 0 applies to visible column 1; with 16x16 cells the OPT column is sampled at the cell origin (`x >> 4`). The per-8-pixel OPT-column alternative and the Mode 6 leftmost-column exception are not_tested. Cited by `ppu.mode2-opt-left` and `ppu.mode4-opt-left`.
- **Mode 5/6 corners.** Mode 5 fixed-colour math targets the main (odd) hires pixel at source column `x>>1`, while the even (sub) pixel stays the raw sub composite; screen add/sub in Mode 5 is not_tested. Mode 5/6 mosaic is applied in the hires source-column domain at the screen-anchored origin, with BG1 on bit 0 and Mode 5 BG2 on bit 1, and OBJ is never mosaicked; the hardware large-N mosaic table variant is not_tested. Cited by `ppu.mode5-color-math`, `ppu.mode5-mosaic` and `ppu.mode6-mosaic`.
- **Boundary.** This section supersedes the v1.10 "Stated limits" sentence that the leftmost-column OPT exception is not modelled; the earlier sections remain append-only history. The milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim; it remains L0/L4 model evidence plus the v1.7 L5 owner-local observation.

### v1.13 close-out: Mode 0, OBJ and PPU status/HDMA (2026-12-18)

- **Mode 0.** BG1-BG4 as four 2bpp layers with per-layer enable, BG scroll, 16x16 tiles, 64x64 maps, windows, colour math, mosaic and the documented 12-level order; `$210A` stores the BG4 map base; the manual's "modes 0 or 1" BG3-priority reading is a stated interpretation not followed; cited by `ppu.mode0-*`.
- **OBJ.** Composed in Modes 0 and 2-6 on each mode's order; 256-dot sprites in Modes 5/6; rotation base `(snes_ppu_oam_addr >> 2) & 0x7F` captured at the `$2103` write; the 32-sprite range limit and the 34-tile reverse-order time-over budget with flags cleared at line 0; a covering sprite with X in -256..-1 counts all its tiles. not_tested: the `>> 1` word-address reading, the hardware field-start latch, the sliver-granular mid-sprite cut, the manual's zero reading, OBJ interlace, hardware behaviour. Cited by `ppu.obj-*`.
- **PPU status, beam and multiply.** `$2134-$2136` return the Mode 7 signed 16x8 product of the latched M7A and M7B high byte; `$2137` latches the 9-bit H counter (`snes_horizontal >> 2`) and 9-bit V on the 0->1 transition; `$213C/$213D` return the latched low/high bytes with driven-zero upper bits; a `$213F` read resets the latch and selectors after sampling; `$213E/$213F` return STAT77/STAT78 with range/time-over, the interlace field bit, a PAL bit derived from the active NTSC region, PPU1 version 1 and PPU2 version 3; `$4212` bit 6 reports H-blank at `snes_horizontal >= 1024`. not_tested: hardware product delay and busy reads, the dot-granular H-blank alternative, the hardware H-counter clamp, the write-side `$213F` reset, the version nibbles, master/slave and open-bus values, the hardware PAL bit, hardware behaviour. Cited by `ppu.mul2134`, `ppu.slhv-latch`, `ppu.ophct-opvct`, `ppu.stat77`, `ppu.stat78`, `ppu.hvboj-hblank`.
- **HDMA.** One shared eight-entry DMA pattern table and a DMAP control latched at frame start; pattern 5 is `0,1,0,1` and patterns 6/7 are exact aliases of 2/3; B-to-A remains a tested refusal; a mid-frame `$43n0` write takes effect at the next frame start. not_tested: the hardware latch point and timing, hardware B-to-A behaviour, hardware patterns. Cited by `ppu.hdma-patterns`, `ppu.hdma-btoa`, `ppu.hdma-midframe-dmap`.
- **Boundary.** This section supersedes the earlier "Mode 0 BG2-BG4 unsupported" row (line 45), the "OBJ 34-tile / time-over limit unsupported" row (line 51), the "OBJ in Mode 1 ... `snes_obj_line` runs only in Mode 1" parenthetical (line 35), the "HDMA patterns 0-4 ... (patterns 5-7 and B-to-A refused)" parenthetical (line 36), and the BOOT-07 "`$2134-$2136`, `$2137` and `$213C-$213F` are `not_tested`. Reads return open-bus zero" sentences (lines 82-89). Earlier sections remain append-only history; the milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim.

### v1.14 DMA control decode correctness (2026-12-18)

- **General-DMA address adjust.** `$43n0` bits 4-3 decode as `00` increment, `01`/`11` fixed and `10` decrement; bit 5 is unused and bit 6 is HDMA-indirect only, never consulted by general DMA. A fixed-source transfer reads the same A-bus byte for every unit, so a VRAM, OAM or CGRAM fill receives one repeated value instead of streaming source data. Cited by `dma.fixed-vram`, `dma.fixed-oam`, `dma.decrement` and `dma.adjust-unused-bits`, with `sys-dma-adjust-superseded` and `sys-dma-adjust-3-fixed` as their exact-kill mutants; the transfer-pattern table (lengths 1/2/2/4/4/4/2/4 and per-byte B-bus offsets) and the direction bit are unchanged.
- **HDMA unchanged.** Bit-6 indirect addressing, the shared eight-entry transfer-pattern table, the frame-start control latch and the B-to-A tested refusal are unchanged; the HDMA timing residuals (visible-line scope and the one-line-early first entry) remain `not_tested`.
- **Model choices `not_tested`.** The `$FFFF`-wrap decrement, an A-bus address inside `$2000-$5FFF` MMIO, a `$420B` trigger on an HDMA-enabled channel, and DMA register power-on defaults are recorded model choices with no required-lane hardware comparison.
- **Boundary.** This section supersedes the Phase 64-corrected `docs/checks.md` prism sentence by reference; the earlier sections remain append-only history. The milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim; it remains L0 model evidence plus the v1.7 L5 owner-local observation.

### v1.15 Deck release channel and Deck binary check (2026-12-19)

- **Release channel.** `scripts/release.sh` builds each host's pair from one relocated package — `libsuperfriendo-linux-x86_64.so` plus `.info` and `libsuperfriendo-macos-arm64.dylib` plus `.info`. The packaged module exports exactly the 25 pinned `retro_*` symbols, links only libc/libSystem, reports `retro_api_version=1`, records a per-platform SHA-256, and on Linux asserts `NEEDED` is libc only and the maximum referenced `GLIBC_*` symbol is no newer than the bookworm floor `GLIBC_2.33`. The final release set is the seven names in `checks/release-assets.expected`; the Deck install rename is `superfriendo_libretro.so` and `superfriendo_libretro.info`. The tag-triggered workflow is owner-gated and takes the release body from `--notes-file`; no compatibility claim.
- **Deck binary check.** the exact Linux module `5214bafa…` (184,592 bytes) was renamed to `superfriendo_libretro.so` with its matching `.info` and ran the retained 4,200-call scripted replay on the two titles. The sampled story artwork, stage card and opening terrain and the publisher logo and intro artwork are coherent with readable text; the prior scrambled-tile symptom was absent at the inspected checkpoints; the outcome is `fixed`. This is an L5 owner-local observation only, never a CI row or a phase pass condition; no capture, save, ROM path, filename or content hash is retained; the class closes by observation and no first-bad-scene observation surface is built.
- **not_tested.** no compatibility, hardware-accuracy, timing or audio-fidelity claim; exact Snes9x frame parity not verified; the observation is bounded to the inspected checkpoints; the Linux artifact is built with the container's clang 14 / CMake 3.25, not the pinned LLVM 21 / Kitware CMake.
- **Boundary.** this section is append-only; the earlier sections remain history; the milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim; it remains L0 model evidence plus one owner-local L5 observation.

### v1.16 First visible frame and owner-local triage (2026-12-20)

- **Visibility definition and observation tool.** The first completed frame with at least one RGB565 pixel differing from the frame-boundary backdrop; the additive read-only `superfriendo_read_observation` accessor is experimental with no API/ABI promise; the non-installed `superfriendo-observe` tool prints one six-key record, runs an unconditional classifier self-test, reads no audio, hashes nothing and writes no capture; `REC_MAX_END` is 600,000,000 master clocks (1,678 frames).
- **First-frame fixtures.** Six original generated images with hand-derived expected frames and pixels; the NMI and WAI paths, the WAI-without-NMI control, the brightness-0 and never-clear controls reading spinning, and the STP control reading halted; one registered mutant; the required `firstframe-source` row.
- **Owner-local triage.** Both recorded titles read category spinning at the 1,678-frame cap with no visible frame; the run is the stall branch of the falsifier; the cause is unnamed and handed to v1.17; this is an L5 owner-local observation only, never a CI row, envelope claim or phase pass condition; no ROM, path, filename, content hash, save or capture is retained.
- **not_tested.** The claim `first-frame-observation-001` carries the exact lines for hardware first-frame timing, host/display latency, commercial-title behaviour, sub-frame timing, the "visible" proxy (a solid CGRAM-0-only screen reads spinning), per-line and mid-frame backdrop changes, colour math on the backdrop, audio, the frame bound, the category model, mutant scope and "loaded is never correct".
- **Boundary.** This section is append-only; earlier sections remain history; the milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim; it remains L0 model evidence plus one owner-local L5 observation.

### v1.17 Audio attribution and owner-local stall observation (2026-12-23)

- **Audio attribution claim.** `apu-attribution-001` (L0, diagnostic-only) reports the Anomie/fullsnes 16-bit saturating voice adder before MVOL, the cubic B-spline interpolation and host resampling as model conventions, with the four mix/MVOL cases `apu.mix-dense`, `apu.mix-sparse`, `apu.mvol-dense` and `apu.mvol-sparse` and `dsp.interp-hf-response` as evidence.
- **Instrument.** `consumer/audio_stats.{c,h}` reports `dc_offset`, `clip_fraction`, `nonuniform`, RMS and peak; `checks/audio-stats-mutants.tsv` registers its mutants; the `audio-observer` selftest runs the 29 cases; the `apumix-source` producer builds the original `fixtures/apu-mix/` images and asserts the three runner `AUDIO-STATS` observations.
- **The two guests.** The dense guest keys eight voices (unclamped sum 116,932, clamped 32,767, MVOL 127 gives 32,511) and the sparse guest keys two (sum 16,128 gives 16,002); both are original generated LoROM images with hand-derived BRR nibbles.
- **Documented clamp.** Each voice add clamps to 16 bits before MVOL scales the sum; the 0/1/64/127 sweep pins floor(32767*MVOL/128) and rejects the widened 57,552 counterfactual; the full 0..127 table is a stated rule rather than a linearity test.
- **Interpolation characterization.** The cubic B-spline f=0 impulse response is 0/-0.056/-0.893/-3.524/-7.317/-9.385 dB at DC/1/4/8/12/15 kHz; the 16 kHz figure is a stated model rule (682/2048 = -9.551 dB) and the locked prose -9.527 dB is not asserted; there is no 40 dB stopband claim.
- **Stall L5 note.** The owner-local 10,200-frame observation ran two stalled titles and one positive control (Metal Warriors, `first_visible_frame=339`); it is `inconclusive` for both stalled titles with `excluded {4,5}` and `not excluded {1,2,3,6}`, names no cause and is never a RED, and `apu-attribution-001` never cites it.
- **not_tested.** The claim carries the exact lines for:
  - hardware DSP fidelity: no console DSP measurement is used; every expected value is hand-derived from docs/apu/dsp-model.md and docs/apu/source-map.md.
  - console DAC and analog path: the 16-bit mix, the 32 kHz sample rate and the output level are model values; no DAC, analog filter or amplifier behaviour is measured or claimed.
  - mix level as a documented model rule: the 0/1/64/127 points pin floor(32767*MVOL/128) at 0/255/16383/32511 for the dense guest and 0/126/8064/16002 for the sparse guest, the slopes are 16128 and 7938 counts per 63 steps, the widened 57552 counterfactual is explicitly rejected, and the full 0..127 table is a stated rule; no linearity claim is made.
  - interpolation as an original kernel: the cubic B-spline is not the hardware gaussian table; the f=0 impulse response is characterized at 0/-0.056/-0.893/-3.524/-7.317/-9.385 dB for DC/1/4/8/12/15 kHz; the 16 kHz figure is a stated model rule (682/2048 = -9.551 dB) and the locked prose -9.527 dB is not asserted; there is no 40 dB stopband claim.
  - host resampling: none is built; the optional 48 kHz control was dropped; the core stays at its 32 kHz native rate and no resampler behaviour is asserted.
  - the actual frontend, RetroArch audio path and audio driver: no frontend, output plugin or device path is tested here, and no playback behaviour is claimed.
  - commercial-title audio: no commercial title, ROM, path, save or capture is used; no title-audio statement is made.
  - the sweep's out-of-range behaviour: MVOL bytes above $7F decode as signed values, so MVOL $80 on the dense clamped sum 32,767 yields -32767 and is not characterized; the separate single-voice VOL $80 negative-rail pin at MVOL 127 (all other voices zeroed) gives -28226; intermediate MVOL values are not asserted.
  - loaded is never correct: a load or a completed run is not a correctness, compatibility, hardware-accuracy or timing statement.
  - the owner-local L4 isolation and L5 stall observation are cited by nothing: they are observations only, never CI rows, claim evidence or phase pass conditions.
  - IPL fidelity: original clean-room boot routine implementing the documented upload protocol only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent.
- **Boundary.** This section is append-only; earlier sections remain history; the milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim; it remains L0 model evidence plus one owner-local L5 observation.

### v1.18 Stall fixes, chip header refusal and re-pin (2026-12-30)

- **Module pin.** The exact Libretro module pin moved once, from the v1.16 value to `ce72b38b9e21a2a7e424f5e34e26c26010e4ee42650620144343ae15421ed95d` (source commit `a42e08d`), with PIN == RUN; the record is `docs/evidence/v1.18-module-repin.md`. The hash identifies one built artifact as owner-local diagnostic evidence; it is not a release.
- **Timer interrupts.** `$4200` bit 4 enables the H timer IRQ and bit 5 the V timer IRQ, and clearing both acknowledges `$4211`. No claim states this; the required lane runs `ports_irq_v_only`, `ports_irq_h_only` and `ports_irq_disable_ack`.
- **NMI and `$4210`.** Enabling NMI in V-blank while the flag is set raises an NMI; the flag clears at the end of V-blank or when read; bits 3-0 read 2. No claim states this; `ports_nmi_late_enable`, `ports_rdnmi_clears_at_vblank_end`, `ports_rdnmi_version`.
- **Input, DMA and multiply reads.** `$421A-$421F` read 0; `$4017` bits 4-2 read 1 and bits 1-0 read 0; `$43x0-$43xA` read back; a multiply leaves the multiplier in `$4214` and 0 in `$4215`. No claim states these; `ports_joy2_reads_zero`, `ports_joyser1_bits`, `ports_dma_regs_readback`, `ports_muldiv_rddiv_multiply`.
- **Beam latch and I/O port.** Every `$2137` read latches the H/V counters while `$4201` bit 7 is set, a 1-to-0 change of that bit latches too, and `$4213` reads the `$4201` latch. `ppu-model-001` records it; `ports_slhv_every_read_latches`, `ports_wrio_latch_on_fall`, `ports_wrio_readback`.
- **VRAM reads.** The buffer behind `$2139/$213A` is loaded before the address increments, so the first read after setting the address is a dummy. No claim states this; `ports_vram_read_prefetch`.
- **CGRAM writes.** A colour lands with its second byte; a lone low byte changes nothing. No claim states this; `ports_cgram_low_byte_waits`.
- **Audio boot routine.** A block at `$0002` arrives intact, a re-entry clears zero page below `$F0`, and a first data byte written as soon as the command echo appears is taken. `apu-map-001` cites `apu-tests` (`upload-to-page-zero`, `reentry-clears-page-zero`); the installed case is `ports_upload_first_byte_at_once`. In the model the ready signature now appears 2417 audio CPU cycles after entry; that is not a hardware timing.
- **Unconfirmed model choice (WR-01).** A `$213F` read clears the counter-latch flag even while `$4201` bit 7 is clear and so holds the latch condition active. SNESdev says this is not known and that existing documentation suggests the flag is not cleared. `ppu-model-001` records it.
- **Chip header refusal.** The loader refuses, as `snes.mapping-unsupported`, a header that declares S-DD1, SA-1 or SPC7110 with a matching chipset, a sane size code and reset vector and a consistent checksum pair. Claim `cart-chip-refusal-001`. A refusal is not chip support.
- **Save states (D-81-03).** Snapshot version 2: `superfriendo_restore` refuses version 1 (`snapshot.version`), which builds before the Phase 80 boot routine wrote, including every published preview (preview.1 to preview.12). Where `docs/evidence/v1.18-module-repin.md` says "earlier builds", it means those version 1 builds. `state-snapshot-001` records it.
- **Web module.** The web module is owner-local, is not a release asset and supports no browser claim. The previous module (`web-superfriendo-8cc0d1154bda`) already wrote version 2, so the new module accepts its states (one original diagnostic image was tried). A host that matches saves on the exact build identity, as the libfuturo browser host does, refuses states from the previous module; that host was not run here.
- **Correction (D-81-04).** The v1.13 close-out sentence that `$2137` latches on the 0->1 transition is superseded: every read latches while `$4201` bit 7 is set, a 1-to-0 change of that bit also latches, and a read with the bit clear does not latch.
- **Stalled titles.** stalled-1: screen changed, not fixed. stalled-2: fixed. Both verdicts are for a core build, not the pinned module; they are an owner-local observation cited by no claim. "fixed" means only that the runner now sees a picture where it saw none; it is not a statement that a title plays, is correct or is compatible.
- **not_tested.**
  - hardware behaviour and timing for every change in this section; each one is a model rule.
  - the pinned module and the web module on either stalled title, and what a stalled title does after the observed frames.
  - any coprocessor, and any commercial title's compatibility.
  - save states between different builds that write the same version byte, beyond the one image above; a browser host.
  - IPL fidelity: original clean-room boot routine implementing the documented upload protocol only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent.
- **Boundary.** This section is append-only; earlier sections remain history; the milestone adds no compatibility, hardware-accuracy, timing or audio-fidelity claim; it remains L0 model evidence, owner-local artifact evidence and one owner-local L5 observation.
