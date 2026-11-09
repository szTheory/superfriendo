# Architecture Research

**Domain:** Deterministic SNES / Super Famicom emulator core with a narrow host boundary (project: Superfriendo)
**Researched:** 2026-11-09
**Scope:** TARGETED architecture dimension only: component boundaries, timing/scheduling model, core/host/adapter seams, libfuturo fit/gap, build order. Not a features or stack survey.
**Overall confidence:** MEDIUM. The libfuturo fit/gap analysis is HIGH (read directly from a local checkout). SNES hardware/timing statements are MEDIUM-to-LOW (community wiki pages, cross-checked where noted, not hardware-verified). The scheduler recommendation is an engineering judgment (hypothesis).

## Evidence legend

Every claim below carries one tag. Nothing tagged `[H]` or `[L]` is accepted scope or hardware fact.

| Tag | Meaning |
|-----|---------|
| `[V]` | Verified in this session by reading a local file (path and line cited) or a fetched page whose text states it |
| `[L]` | Lead: one public source, or a source that was only partly retrievable. Re-check before relying on it. Per the `classify-confidence` seam, web fetch/search sources rate LOW unless independently confirmed |
| `[H]` | Hypothesis / recommendation derived by this research. Needs owner or evidence acceptance |
| `[C]` | Computed by this research from cited inputs (arithmetic shown) |

## libfuturo inspected

| Item | Value |
|------|-------|
| Checkout | `/Users/jon/projects/libfuturo` (read-only; nothing modified) |
| Commit | `3af87f828dcf67e64d31227db124d18662524940` (`git describe`: `v1.6-78-g3af87f8`), 2026-11-09 11:08 -0500, subject "docs(quick-261109-ela-01): complete AJD host audio metadata verification quick" |
| Worktree state | `include/`, `src/`, `docs/contract.md` unmodified. Only `.planning/` files are modified or untracked (one modified `.planning/quick/.../261104-ajd-...-VERIFICATION.md`, plus untracked planning, `docs/coordination/`, `build/`, `.DS_Store`). The conclusions below do not depend on those files |
| Project version | `project(libfuturo VERSION 0.1.0 LANGUAGES C)` (`CMakeLists.txt:2`). `0.1.0` is documented as unpublished (`README`/`docs/development.md`). `libfuturo.h` has no version macro (grep for `VERSION` in the header returns nothing) |
| API status | "Experimental"; "no stable binary or plugin ABI is promised" (`README.md`; `docs/contract.md:3-4`, `:369-376`) |
| Profiles present | `synthetic-v1`, `nesturbator-ntsc-v1` (NES), `muhtari-ntsc-v1`/`-v2` (Atari 7800, opt-in). **No SNES profile**, and no mention of SNES or Superfriendo anywhere in the checkout (recursive grep, excluding `build/` and `.git`) |
| Evidence profile | Local macOS arm64 only (`docs/development.md`, "Required local profile"); hosted CI manual-only and its allowance spent |

---

## Recommended Architecture

### System overview (data flows downward as requests, upward as outputs)

```
 HOSTS (own files, wall clock, devices, UI, storage policy)           [H]
 +----------------------+  +------------------+  +----------------------+
 | headless runner      |  | native player    |  | browser/WASM player  |
 | (FIRST; CI consumer) |  | (later)          |  | (only if promised)   |
 +----------+-----------+  +--------+---------+  +----------+-----------+
            |                       |                       |
            |   logical input per frame  ^   raw video / raw audio /
            |   ROM bytes, profile id    |   progress counters / SRAM bytes
            v                            |
 ADAPTERS (thin; no machine logic)                                    [H]
 +--------------------------------------------------------------------+
 |  Superfriendo core C API  <--------+---- libfuturo adapter          |
 |  (canonical, own, narrow)          |     (src/<core>_adapter.c-style;|
 |                                    |      lives on libfuturo's side) |
 +-----------------+--------------------------------------------------+
                   |
 DETERMINISTIC MACHINE CORE (no files, clocks, devices, threads, globals)
 +--------------------------------------------------------------------+
 |  machine/profile config  (region, power-on phase, RAM init, devices)|
 |                                                                    |
 |   +--------+   +----------+   +---------+   +-----------+          |
 |   | S-CPU  |<->| Bus/Map  |<->| Cartridge|  | Ports/    |          |
 |   | 65C816 |   | A-bus/B- |   | ROM/SRAM |  | Input dev |          |
 |   | +DMA   |   | bus/WRAM |   | (+chips  |  | (pads)    |          |
 |   | +HDMA  |   +----+-----+   |  later)  |  +-----------+          |
 |   | +timers|        |         +---------+                          |
 |   +---+----+        |                                              |
 |       |        +----v-----+    +---------+     +--------+          |
 |       |        | PPU1+PPU2|    | S-SMP   |<--->| S-DSP  |          |
 |       |        | (one     |    | SPC700  |     | 32kHz  |          |
 |       |        | component)    | +IPL+4  |     | stereo |          |
 |       |        +----+-----+    | ports   |     +---+----+          |
 |       |             |          +----+----+         |               |
 |  +----v-------------v---------------v--------------v-----------+   |
 |  | Timeline: one integer master-clock axis + catch-up sync     |   |
 |  +--------------------------------------------------------------+  |
 |  Output sinks (core-owned): frame buffer, audio sample queue       |
 |  State: explicit, flat, serializable (no hidden stack state)       |
 +--------------------------------------------------------------------+
```

Plain-text reading: hosts feed bytes and logical input in; the core feeds raw video/audio/progress/SRAM out. The core never calls back into a host during a run. All adapters sit on one canonical core.

### Component boundaries

| Component | Owns | Talks to | Must NOT know about |
|-----------|------|----------|---------------------|
| **Machine/profile config** | Region (NTSC/PAL), RAM power-on policy, power-on clock phase, connected devices, accuracy level, fixed SMP/DSP-to-master ratio | Everything at create/load | Host paths, wall time |
| **Timeline** | Integer master-clock counter; per-component `clock` offsets; catch-up and event queue (frame, scanline, IRQ compare, DMA/HDMA triggers) | All components | Host pacing |
| **S-CPU (65C816 + on-chip I/O)** | Instruction execution, bus-cycle cost accounting, NMI/IRQ, multiplier/divider, auto-joypad, WRAM access ports, DMA/HDMA controller | Bus, PPU regs, APU ports, input ports, Timeline | Video format, audio rate |
| **Bus / memory map** | A-bus/B-bus decode, WRAM (128 KiB), open-bus behavior, per-access speed class | CPU, DMA, Cartridge, PPU, SMP ports | Mapper-specific policy (Cartridge owns it) |
| **Cartridge** | Header detection, LoROM/HiROM/ExHiROM mapping, ROM/SRAM, SRAM persistence span; later coprocessor hosting | Bus, Timeline (coprocessors need clocks) | File I/O, save-file format |
| **PPU (PPU1+PPU2 as one component)** | VRAM/OAM/CGRAM, H/V counters and latches, BG/OBJ/window/color-math, scanline and frame events, raw pixel output | CPU/DMA via B-bus, Timeline | RGB conversion policy, scaling, palette beautification |
| **S-SMP (SPC700 + IPL ROM + timers + 4 ports)** | SPC700 execution, 64 KiB ARAM share, I/O ports to the CPU, 64-byte boot ROM | CPU (ports only), S-DSP, Timeline | Host audio device |
| **S-DSP** | 8 voices, echo, 32 kHz stereo sample production | S-SMP/ARAM, audio sink | Resampling, device buffering |
| **Controller ports** | Per-port device state machines (standard pad first), serial shift, auto-poll latch values | CPU, input latch | Physical device discovery/mapping |
| **Output sinks** | Core-owned frame buffer and audio sample queue; per-frame metadata (width, height, interlace field, overscan) | Core API | Presentation |
| **State/serialization** | Explicit flat state, state hash (observation), later snapshot | All components | Container format and storage policy (host/adapter) |
| **Core C API** | Create/destroy, load, set input, run, outputs, media copy/import, later observation | Adapters, runner | Any host concern |
| **libfuturo adapter** | Mapping `lf_*` to core API; RGB24 expansion; status/postcondition mapping | libfuturo public header, core API | Machine logic |
| **Headless runner** | ROM file read, input-movie playback, output capture and hashing, semantic assertions | Core API directly (and, separately, libfuturo) | Machine internals |

Ownership of the fixed ratio between the SMP/DSP clock and the master clock sits in the machine profile, not in a component (see Timing, below).

### Data flow (explicit direction)

1. **Setup (host -> core):** ROM bytes (single span), configuration id (region, devices), power-on policy. Core copies content during load; the host may free its bytes (matches `docs/contract.md` LC-OWN-01).
2. **Per frame (host -> core):** one logical input value, then "run one frame". Input is constant for the whole frame.
3. **Run (core internal):** the CPU drives the timeline; other components catch up lazily (see Timing). No callbacks to the host.
4. **Outputs (core -> host):** raw 15-bit pixel words plus frame metadata; stereo S16 PCM at the profile's native rate; progress counters and stop reason; SRAM bytes on request. Adapters convert; hosts present.
5. **Persistence (core -> host -> storage):** the host copies SRAM out and owns files, staging and acknowledgment. The core does no I/O.

---

## SNES timing and scheduling model

### What the sources say (leads, with tags)

| Fact | Source | Tag |
|------|--------|-----|
| NTSC master clock 945/44 MHz (about 21.4773 MHz); PAL 21.281370 MHz | snes.nesdev.org Timing | `[L]` |
| Normal scanline 1364 master clocks; 1360 (short: NTSC, interlace off, field=1, V=240); 1368 (long: PAL, interlace on, field=1, V=311) | snes.nesdev.org Timing | `[L]` |
| 262 (NTSC) / 312 (PAL) scanlines per frame; idealized 357,368 / 425,568 master clocks per frame; interlace adds a line on even frames | snes.nesdev.org Timing | `[L]` |
| DRAM refresh pauses the CPU 40 master clocks mid-scanline; H counter 0-339; V 0-261 / 0-311 | Timing page; fullsnes "SNES PPU Timers and Status" agrees on counter ranges | `[L]` cross-checked |
| VBlank begins at V=225, or V=240 with overscan (SETINI) | Timing page, fullsnes | `[L]` cross-checked |
| Bus speed classes derive from master/6 (3.58 MHz), master/8 (2.68 MHz), and slower joypad-port waits (1.78 MHz) | fullsnes "SNES Memory Control", "CPU On-Chip I/O Ports" | `[L]` |
| DMA stops the CPU; starts after the next opcode read; HDMA init at start of scanline 0, first table entry at end of scanline 0; an HDMA during a DMA pauses it; some revisions crash if a DMA ends as an HDMA begins | snes.nesdev.org DMA registers | `[L]` |
| Auto-joypad read runs in roughly the first three lines of vblank, in the background, results in $4218-$421F | snes.nesdev.org Controller reading | `[L]` |
| In ares, auto-poll starts at the display-end line when the CPU's own counter is on a 256-clock boundary and H is between 130 and 384 (`CPU::joypadEdge`). That ties the poll start to the CPU's power-on phase | ares `sfc/cpu/timing.cpp` (raw GitHub fetch) | `[L]` |
| S-DSP clocked by an independent 24.576 MHz ceramic resonator: one stereo sample per 768 resonator cycles (32 kHz nominal); real consoles measured 32000-32160 Hz; clock may drift with temperature | snes.nesdev.org S-SMP | `[L]` |
| SPC700 runs at 1.024 MHz; four ports $F4-$F7 (CPU sees $2140-$2143); 64-byte IPL ROM at $FFC0; boot handshake $AA/$BB then $CC; roughly 520 master clocks per uploaded byte | snes.nesdev.org S-SMP, Booting the SPC700 | `[L]` |
| Standard pad serial order (MSB first): B, Y, Select, Start, Up, Down, Left, Right, A, X, L, R, then four ID bits | snes.nesdev.org Standard controller | `[L]` |

Computed from the above (not stated on any page):

- `[C]` Idealized NTSC frame rate = (945,000,000/44) / 357,368 = **29,531,250 / 491,381 Hz = 60.0985 Hz** (exact rational, reduced). It is idealized because it ignores the short/long lines. If the short line really recurs on alternating frames, the true cadence is a two-frame average; verify before declaring an exact cadence in any profile.
- `[C]` Stereo sample frames per NTSC video frame at 32000 Hz = 32000 / 60.0985 = 532.46, so 532 or 533 (1,064 or 1,066 int16 values). At 32040 Hz: 533.12. PAL at 32000 Hz: about 639.9 per frame (50.007 Hz). A per-call audio capacity must therefore cover roughly 534 stereo frames (1,068 int16) NTSC and 641 (1,282 int16) PAL, plus profile slack.

### Candidate scheduling models

| Model | How it works | Cost | Fit to Superfriendo goals |
|-------|-------------|------|---------------------------|
| **A. Lockstep** | Every component steps every master clock (or a fixed small quantum) | Slowest; simplest to reason about | Good reference oracle for tests. Poor default |
| **B. Catch-up with explicit clocks** | The CPU is the driver. Each other component keeps a clock offset. It is advanced only when the CPU touches shared state (PPU/APU registers, counter latches, IRQ compares, DMA) or at scanline/frame boundaries | Fast; sync points are a short, enumerable list | Best match. State lives in plain variables, so snapshots and hashing are straightforward |
| **C. Cooperative threads (libco-style)** | Same lazy catch-up as B, but each component keeps its own stack and yields mid-function | Fast; code reads like hardware | Costs: stack-resident state is hard to serialize (the design article says so directly), needs platform-specific context switching, and conflicts with "state/replay must be easy" |

Evidence for C and for B-in-practice:

- `[L]` byuu/near's "Cooperative Threading" article (archived at `archive.ares-emu.net/near.sh/articles/design/cooperative-threading.html`): each component is a cooperative thread with its own cycle counter; synchronization is just-in-time ("wait() only advances the counter, and the CPU catches up the APU only when it reads a shared memory region"). It states this cut bsnes' synchronization from millions of times per second to a few thousand, that cooperative threads make "save states considerably harder" than explicit state machines, and that the author accepted a performance penalty for consistency and simpler code.
- `[L]` ares `ares/sfc/` is split into `cartridge, controller, coprocessor, cpu, dsp, expansion, memory, ppu, ppu-performance, slot, smp, system` (directory listing). In `sfc/cpu/timing.cpp`, `CPU::step()` advances its own thread and then calls `Thread::synchronize(...)` on peripherals and coprocessors; `CPU::scanline()` forces `Thread::synchronize(smp, ppu.thread())`; DRAM refresh, HDMA setup/trigger and joypad polling are driven by H-counter comparisons inside `step()`. The SMP thread is created at `system.apuFrequency() / 12.0`. So the production-proven shape is "CPU drives, others lazily catch up, scanline is a hard sync point".
- `[L]` libretro docs list bsnes accuracy, balanced and performance profiles that "contain minor differences in the PPU (graphics) emulation"; ares keeps `ppu` and `ppu-performance` as separate directories. A secondary forum report claims accuracy is roughly 40% slower than balanced (anecdotal). Do not import those numbers.

### Recommendation `[H]`: Model B, implemented as explicit state machines, no stack switching

1. **One integer time axis.** Master clocks as a signed 64-bit counter. Components hold `clock` offsets relative to it. The SMP/DSP pair runs at a fixed rational ratio chosen by the machine profile. The real resonator varies by console (32000-32160 Hz), so the ratio is a **profile parameter that must be recorded**, not a constant hidden in code.
2. **Bus-cycle accounting from day one.** Every CPU bus access adds its speed-class cost (6/8/12 master clocks `[L]`) and internal cycles add their own. Retrofitting cycle counts into an instruction-stepped CPU is the most expensive late change. Start with exact per-access cost even if the first test ROMs don't need it.
3. **Mandatory catch-up points (enumerated, testable):** PPU register access ($2100-$213F, especially counter latches $2137/$213C/$213D), APU port access ($2140-$2143), on-chip I/O ($4200-$421F), IRQ/NMI compare events, DMA/HDMA start and per-line triggers, scanline start, frame end. Anything else may run ahead.
4. **PPU accuracy ladder behind a fixed interface.** Level 0: render per scanline from latched state, with register writes catching the PPU up first so mid-scanline writes at least land on the correct line. Level 1: dot-accurate rendering. The component interface (clock, `catch_up(to)`, register read/write, output line) does not change between levels, so adapters and tests are unaffected. Start with **one** PPU implementation. Do not build a second "performance" PPU until a measured workload demands it (AGENTS.md: one canonical machine implementation).
5. **SMP/DSP resumption granularity:** whole SPC700 instruction (cycle-counted) and DSP sample slot. Catch-up is forced when the CPU touches the four ports.
6. **Explicit state only.** No coroutines, no fibers, no global component singletons, no hidden static state. Every component's state is plain data inside the instance struct, so (a) independent instances work, (b) a state hash can be taken at any frame boundary from day one, and (c) snapshots become a serialization job rather than a redesign. The ares excerpts reference `cpu`, `smp`, `ppu`, `system` as free-standing globals (`ppu.vdisp()`, `smp.clock`, `system.apuFrequency()`); that style conflicts with the independent-instance audit required by `EMULATOR-DNA.md`.
7. **Deterministic power-on.** Real hardware has semi-random initial RAM and clock phase. ares' joypad start condition depends on the CPU counter phase (`[L]` above), so initial CPU/PPU/SMP alignment can change guest-visible behavior. The profile must fix RAM-fill policy and initial phase, and record them in every run record. Tests must not assert on values that depend on an unspecified power-on state (AGENTS.md: record input timing and machine profile).
8. **Single-threaded core.** Hosts may present or play audio on other threads; the core is serialized per instance (matches libfuturo LC-LIFE-01).
9. **Frame boundary is core-defined and guest-independent.** Hypothesis: a "frame" ends when the V counter wraps to 0 (start of the next frame), not at vblank start. Vblank start moves with the guest's overscan setting (225 vs 240 `[L]`), which would make the frame definition guest-controlled. With input constant over the whole advance, any fixed boundary preserves determinism; the auto-poll latch then sees the input given at the start of that frame. Latency tuning comes later. Validate with a diagnostic ROM that records which input value auto-poll captured.

### Fidelity and speed choices

| Decision | Recommended | Rejected | Why |
|----------|-------------|----------|-----|
| Scheduler | B: explicit-state catch-up | C: coroutine threads; A: lockstep as the product | State inspectability, WASM/portability, snapshot cost. Keep a slow lockstep mode only if it earns its keep as an oracle `[H]` |
| CPU granularity | Instruction-stepped with per-bus-access cost | Instruction-granular with a flat cycle table | Access speed varies by address; DMA/HDMA/refresh interleave at access boundaries |
| PPU | Scanline renderer with write-catch-up, upgradeable to dot | Per-dot from the start | Gets a first frame sooner. Interface fixed so the upgrade is local |
| Audio | Native 32 kHz stereo out of the core | Resample to 48 kHz in the core | Resampling is device policy. Existing hosts expect 48 kHz mono (see gap table), but that is a host fact, not a core requirement |
| Pixels | Core emits raw 15-bit words + metadata | Core emits RGB24 | Color expansion, gamma and palette are presentation policy; adapters convert and the profile documents the conversion |
| Dual implementations ("accuracy"/"performance") | One implementation, accuracy levels as internal knobs | Forked cores | Duplicate cores drift. Measure first |

---

## libfuturo fit/gap against SNES needs

All rows cite the checkout above. "Verdict" legend: **FIT** works as is; **FIT*** works if the SNES profile document pins a rule (no header change implied); **PARTIAL** representable but undefined/unexercised; **GAP-now** blocks the adapter proof; **GAP-later** real, but does not block a first narrow profile.

| # | SNES need | libfuturo current state (evidence) | Verdict | Smallest action |
|---|-----------|------------------------------------|---------|-----------------|
| 1 | Instance lifecycle, injected allocator, no allocation in the run path | Opaque `lf_instance`, `lf_create/lf_destroy`, optional paired allocator (`libfuturo.h:71-76, 305-307`; `docs/contract.md:27-35` LC-LIFE-01). The Nesturbator adapter allocates scratch at create and performs no caller-allocator calls during `lf_advance` (`docs/nesturbator-profile.md:133-134`). Muhtari adapter does the same (`docs/muhtari-profile.md:84-90`) | **FIT** | Core allocates at create/load only; state is flat so this is cheap. Approx. state: WRAM 128 KiB, VRAM 64 KiB, ARAM 64 KiB plus ROM `[L]` (standard figures, not re-verified here) |
| 2 | Registering a new core/profile | Profile selection is hard-coded: `strcmp` against fixed IDs in `src/synthetic.c:68-85`, `lf_create` rejects any other ID (`:363-366`), `lf_instance` has one member per core and an `lf_owner_kind` enum (`:36-56`), and each core needs ~12 `lf_<core>_*` functions declared in `src/libfuturo_internal.h:14-43` (Nesturbator) and `:56-89` (Muhtari). There is **no plugin or registration API**; the docs defer independently installable plugins (`docs/bootstrap/architecture.md:13`, `AGENTS.md` product notes) | **GAP-now (structural)** | A SNES profile is a *patch to libfuturo's repo* (new `src/superfriendo_adapter.c`, new owner kind, new internal header block, CMake wiring), not something Superfriendo can ship out-of-tree. Adapter cost reference: `src/muhtari_adapter.c` is 1,185 lines, `src/nesturbator_adapter.c` 1,110 |
| 3 | Core source acquisition into libfuturo's build | CMake `FetchContent`s each core from a **public git origin at an exact commit**, verifies origin URL, full `HEAD` and clean tree, and **errors on any `FETCHCONTENT_SOURCE_DIR_<CORE>` override** (`cmake/NesturbatorProbe.cmake:6-10, 12-17, 44-53, 70-83`; `cmake/MuhtariProbe.cmake:14-19`). Installed packages colocate the core archive and relocation tests assume this (`docs/development.md`, canonical command description) | **GAP-now** | Tied to the owner's open decision "public vs private repository". Spike route: a throwaway scratch clone of libfuturo with a local-source patch, labeled non-qualifying. Qualified route: requires a public Superfriendo repo and pinned commit. Never edit the owner's libfuturo checkout |
| 4 | Implementation language | Core libraries are static C targets linked into a C17 CMake project (`CMakeLists.txt:2`; `docs/development.md` "Required local profile": C17, Apple Clang, CMake >= 3.25). The in-tree evidence profile is macOS arm64 only | **Constraint** | If libfuturo is a target consumer, the core must expose a C ABI and build under CMake with the C toolchain. A non-C language adds its toolchain to libfuturo's pinned-source build. Feed this into the open language decision |
| 5 | Input sampled at advance start | `LF_INPUT_AT_ADVANCE_START` (`libfuturo.h:44-46`); `lf_set_input` only updates pending input (`docs/contract.md:66-73` LC-INPUT-01); adapters apply input before the frame call (`src/nesturbator_adapter.c:529-537`); sampled value echoed in `lf_run_result.sampled_buttons` (`libfuturo.h:121`). Muhtari defines its sample point at VBLANK (`docs/muhtari-profile.md:99`) | **FIT*** | The SNES profile must define the frame boundary (recommended: V counter wrap, see Timing item 9). Auto-poll and manual `$4016` reads both see the same per-frame value |
| 6 | Two standard pads (12 buttons each) in a 32-bit mask | `lf_input.buttons` is `uint32_t` (`libfuturo.h:78-85`). Masks are profile-defined and may vary by configuration (`docs/muhtari-profile.md:37-40`: `0xF1F1` vs `0xF1` by selector). Nesturbator uses port lanes of 8 bits (`libfuturo.h:80-83`) | **FIT*** | Proposed layout `[H]`: port 0 = bits 0-11, port 1 = bits 16-27, in serial order B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R. Uses 24 of 32 bits |
| 7 | Multitap (up to 5 pads = 60 bits), mouse (relative X/Y), Super Scope / Justifier (pointer + trigger) | `lf_input` carries one button mask and nothing else (`libfuturo.h:78-85`). No axis, pointer or wide-input field | **GAP-later** | Not needed for a first pad-only profile. Name the gap, attach a trigger: "first accepted use case needing a multitap or pointing device". Do not extend speculatively |
| 8 | Sub-frame input timing and lag/poll observation | Contract: "no sub-frame input update is promised" (`docs/nesturbator-profile.md:125`); result reports only the sampled mask. No "was input polled this frame" signal | **GAP-later** | Needed for TAS-style lag detection, not for the proof. The runner can observe poll behavior through the core's own API instead |
| 9 | Single content byte span | `lf_load_request.content_data/content_size_bytes` plus optional configuration id (`libfuturo.h:87-93`); caller bytes borrowed for the call, core copies (LC-OWN-01, LC-LOAD-01 at `docs/contract.md:37-64`); per-profile max (`max_content_bytes`, `libfuturo.h:185`; Nesturbator 64 MiB `docs/nesturbator-profile.md:26`) | **FIT** for a plain cartridge | Core detects copier header and LoROM/HiROM from the span. Profile sets a content limit sized to the largest in-scope cartridge |
| 10 | Firmware / second image (DSP-n/Cx4/ST010 program ROM, Super Game Boy, Sufami Turbo, BS-X) | One span only; no named resource slots (`libfuturo.h:87-93`). The libfuturo architecture notes list multi-part media and firmware slots only as candidate vocabulary (`docs/bootstrap/architecture.md:36`) | **GAP-later** | Not in a no-coprocessor first profile. Also a rights gate: firmware dumps are protected content under AGENTS.md. Trigger: first coprocessor profile |
| 11 | SPC700 IPL boot ROM (64 bytes, inside the console) | No firmware concept at all in the API. The SNES needs no BIOS for the CPU, but the S-SMP boots from a 64-byte ROM `[L]` that every real program's startup handshake depends on | **Open rights decision** | Not an API gap. Options: (a) original clean-room boot routine implementing the documented handshake and upload protocol (behavior risk: guests that jump into IPL routines), or (b) embed the original bytes after a rights decision. Choice (b) is `blocking-human` under AGENTS.md ("protected firmware"). Flag for the roadmap discussion |
| 12 | Video format | `LF_VIDEO_GRAY8/RGB24/INDEX8` (`libfuturo.h:48-52`). INDEX8 means raw profile color numbers, no palette applied (`docs/contract.md:94-97`) | **FIT*** with RGB24 | SNES final pixels are 15-bit BGR after color math/direct color, not palette indexes, so INDEX8 does not apply. The adapter expands 15-to-24 bits; the expansion rule is a profile claim `[H]` |
| 13 | Output geometry (256x224 / 239-240 lines, 512 hires, 448/478 interlace; mode can change mid-run) | `lf_profile.video_width/height` are fixed per profile; adapters write constants (`src/nesturbator_adapter.c:205-206`; `src/synthetic.c:143-144`). `lf_run_result` also carries width/height (`libfuturo.h:135-136`) but nothing defines per-call change. Preflight must reject short buffers **before** guest work (LC-LIMIT-01, `docs/contract.md:99-106`), so capacity must be knowable before the frame's mode is | **PARTIAL** | First profile: fixed 256x224, non-interlaced, and the profile states hires/interlace/overscan behavior explicitly (for example: out of profile). Larger scope: fixed worst-case canvas (512x478 RGB24 = 734,208 bytes `[C]`) with a documented doubling rule. Per-call variable size needs a contract clarification that no current profile supplies |
| 14 | Stereo S16 audio at the SNES native rate | Header declares `audio_rate_numerator/denominator`, `audio_channels`, S16 interleaved (`libfuturo.h:54-60, 116-143, 157-191`). **Every existing profile is mono** (`src/nesturbator_adapter.c:187,209`; `src/synthetic.c:125,147`). The unit of `audio_capacity_samples`/`audio_produced_samples` for more than one channel is not defined: the synthetic profile says only "measured in samples" (`docs/synthetic-profile.md`, Audio and video outputs), and its mono 8000 Hz output appends two int16 values per step. No test or profile exercises `audio_channels=2` | **PARTIAL** | SNES profile doc pins "a sample is one int16 element; stereo frames = samples/2", rate `32000/1` (or the profile's chosen ratio), channels 2, and a per-call cap (about 1,068 int16 NTSC `[C]`). Its own test must exercise channels=2. No header change is implied `[H]`, but ask libfuturo's owner to confirm the unit reading |
| 15 | Audio rate and host support | In-tree macOS reference host accepts only 48000/1 mono S16 (`tests/installed-macos-host/LFHostAudioMetadata.h:9-14`) and treats `channels=2` and other rates as refused metadata (`tests/installed-macos-host/LFHostTests.m:44-48`); its session also hard-codes Muhtari's cadence 39375000/656711 (`LFHostSession.m:264-265`) | **Host limitation, not contract** | Do not use that host for SNES. The first consumer is Superfriendo's own headless runner. Resampling 32 kHz stereo to a device is a host job |
| 16 | Bounded execution at frame granularity | Fields `max_work_units`, `atomic_quantum_units`, `max_overshoot_units`, `time_unit` (`libfuturo.h:165-169`); both real adapters use 1 frame per call, quantum 1, overshoot 0 (`src/nesturbator_adapter.c:173-177`; `src/muhtari_adapter.c:271-275`) | **FIT** | `LF_TIME_FRAME`, max 1 frame per call |
| 17 | Finer progress (scanline or master clock) | `lf_time_unit` has only `SYNTHETIC_STEP`, `FRAME`, `NES_HALF_MASTER_TICK` (`libfuturo.h:34-42`). Muhtari sets `core_ticks_valid=0` rather than inventing ticks (`docs/muhtari-profile.md:103`) | **GAP-later** (`FIT` with ticks invalid) | Proof reports `core_ticks_valid=0`. A SNES master-clock unit would be a new enum value; defer until a consumer needs per-call tick evidence |
| 18 | Steady frame cadence | `frame_rate_numerator/denominator`, both positive or both zero (`libfuturo.h:187-190`); `LF_TIME_FRAME` explicitly allows unequal intervals and a short first interval (`libfuturo.h:34-39`; `docs/contract.md:86-92`). Muhtari declares an exact rational (`src/muhtari_adapter.c:291-292`) | **FIT*** | Idealized NTSC is 29,531,250/491,381 `[C]` but short/long lines and interlace make real cadence non-uniform. Declare it only after the core's own cadence is measured; `0/0` is the safe default (as Nesturbator does) |
| 19 | Battery SRAM save | `lf_copy_media` / `lf_import_media` (`libfuturo.h:319-336`); `media_extent_bytes=0` marks content-dependent extent (`libfuturo.h:182-183`); import allowed only after load and before the first positive advance (`libfuturo.h:330-334`); host owns files, staging, acknowledgment (LC-HOST-01, `docs/contract.md:120-152`); Nesturbator precedent for battery media (`docs/nesturbator-seams.md`, "Battery memory" row) | **FIT** for one SRAM span | Media identity names the slot; the SNES profile defines the identity string and when generation changes |
| 20 | Extra persistent media (RTC state, coprocessor NVRAM) | One media identity and one extent per loaded session (`libfuturo.h:145-155`) | **GAP-later** | Trigger: first RTC/NVRAM coprocessor cartridge in scope |
| 21 | Snapshots / rewind | `LF_CAP_SNAPSHOT`, size/capture/restore (`libfuturo.h:203-302`). Every real route is exact-fixture, exact-build, exact-profile qualified, with a per-adapter envelope and hashing (`docs/contract.md:154-340`); no stable format | **GAP-later** | Out of the first proof. Keeping core state flat and explicit keeps this a serialization task |
| 22 | Reset / power-cycle | No `lf_reset`. A successful load starts a fresh session (`docs/contract.md:55-64`; `docs/nesturbator-profile.md:56`) | **FIT*** | Reload content for a power cycle. SNES soft reset not needed for the first profile |
| 23 | Region and device choice | Configuration id selects variant at load and query (`libfuturo.h:91-93, 194-201`); Muhtari uses it for topology (`docs/muhtari-profile.md:28-45`) | **FIT** | `configuration_id` = region + port devices. Unlisted ids return `LF_UNSUPPORTED` |
| 24 | Deep observation for semantic assertions (registers, WRAM/VRAM, trace) | The public header has none. libfuturo's own architecture notes list read-only observations only as a candidate domain (`docs/bootstrap/architecture.md:41, 57`) | **Not provided** | Use Superfriendo's own core API in the runner for deep assertions. Through libfuturo, a diagnostic ROM can publish its verdict via battery SRAM (`lf_copy_media`) or rendered output. This makes semantic assertions possible without extending the API `[H]` |
| 25 | Errors, limits, refusal preservation | `lf_status` set, per-op postconditions, "rejected load must not replace the active session" (`libfuturo.h:14-21`; `docs/contract.md:55-64, 99-118`) | **FIT** | Reuse the same refusal-controls style in the SNES profile tests |
| 26 | Concurrency | `LF_CAP_CONCURRENT_USE`; contract serializes calls per instance (`docs/contract.md:27-35`); real profiles report unsupported (`src/synthetic.c:316-318, 345-347`) | **FIT** | Core still must have no mutable globals so independent instances can be interleaved safely |

### Summary of the fit

- **Contract shape fits well** for a narrow first profile: single ROM span, a frame-at-a-time advance with input at advance start, RGB24 video, S16 audio, one SRAM span, config-selected region.
- **Two items are blocking for an adapter proof and are structural, not semantic:** rows 2 and 3 (libfuturo has no registration mechanism and requires a public pinned origin).
- **Two items need profile-document rules, with no known header change:** audio unit/stereo (row 14) and output geometry (row 13).
- **Everything that would require extending the header** (wide or pointer input, finer time units, extra media slots, firmware slots, observation) is **GAP-later** with a named trigger. None is needed for the first profile, so none is proposed.

### Smallest adapter proof `[H]`

Goal: learn exactly where libfuturo does and does not fit, with minimal code, without building a long-lived duplicate contract.

1. **Prerequisite:** Superfriendo slice S0 exists (see Build order): a core that loads an original diagnostic ROM, runs frames, and produces video, audio and SRAM. Do not build the adapter against a stub; a stub hides the audio-count and geometry questions that are the point.
2. **Superfriendo side:** keep one canonical core API of its own (instance, load, set input, run frame, outputs, media copy/import). Design it from the needs in the data-flow section, **not** by copying Nesturbator or Muhtari's core API layouts (AGENTS.md: do not copy another emulator's API layout).
3. **libfuturo side (scratch clone only):** add one profile (placeholder id, for example `superfriendo-snes-s0`) with:
   - one config (NTSC, two standard pads), input mask `0x0FFF0FFF` (layout in row 6)
   - `LF_TIME_FRAME`, max 1 unit per call, `core_ticks_valid=0`, `frame_rate` `0/0`
   - `LF_VIDEO_RGB24`, fixed 256x224, stride >= 768
   - S16 interleaved, 2 channels, native rate `32000/1`, capacity cap from `[C]` above
   - `lf_copy_media`/`lf_import_media` for a small SRAM span
   - Content-dependent `media_extent_bytes=0`
   - Adapter body modeled on the shape of `src/muhtari_adapter.c` (preflight, scratch, copy-after-complete-frame), written fresh
4. **Source acquisition:** spike with a local-source patch in the scratch clone (non-qualifying). Qualified evidence needs a public pinned repo (row 3, `blocking-human`).
5. **Session to run** (through both the libfuturo public API and Superfriendo's runner, expecting byte-identical results):
   - fresh instance, load ROM, advance N frames with scripted masks
   - semantic assertion: diagnostic ROM stores what it read from `$4218/$4219` (and a manual `$4016` read) into SRAM; the harness compares with the scripted input via `lf_copy_media`
   - frame bytes: literal expectations for a simple generated image (backdrop color, one BG tile)
   - audio: expected per-frame sample counts derived independently (532/533 stereo frames pattern at the chosen rate) and silence/non-silence classification, using an independent arithmetic oracle
   - refusal controls: truncated ROM, oversized content, unsupported config, buffer one-too-small (preflight no-advance), post-refusal continuation matches an untouched twin
   - negative controls: deliberately wrong expected pixel, no-input vs input, wrong-input run must fail
6. **Outputs:** a written gap list, each item marked "profile rule" or "needs contract change", with the trigger that would justify a change. No upstream header change proposed from this proof alone.
7. **Pass/fail meaning:** a pass shows the adapter route works for this exact profile and ROM. It does not qualify a SNES route, hardware accuracy, or any other target (EMULATOR-DNA: "a successful adapter build is not by itself a qualified SNES route").

---

## Recommended project structure (language-neutral) `[H]`

```
core/                    # deterministic machine; no I/O, clocks, devices, globals
  timeline/              # master clock, event queue, catch-up
  cpu/                   # 65C816 + on-chip I/O (DMA/HDMA, mul/div, IRQ/NMI, auto-poll)
  bus/                   # address decode, WRAM, per-access speed
  ppu/                   # PPU1+PPU2 as one component
  smp/ dsp/              # SPC700 + IPL + ports; S-DSP
  cart/                  # header detect, mappers, SRAM; coprocessors later (one dir each)
  input/                 # port devices
  state/                 # state hash now; snapshot later
core-api/                # Superfriendo's own narrow C-callable boundary + docs
adapters/libfuturo/      # adapter source + notes (placement: libfuturo tree; see gap row 2)
host/runner/             # headless runner: ROM read, movie playback, capture, assertions
fixtures/                # generator sources, build recipe, provenance, license per fixture
tools/                   # fixture ROM builder / small assembler (owned) or declared dev tool
tests/                   # CPU vectors, component tests, scenario movies, controls
```

Rationale: `core/` has no dependency on `host/` or `adapters/` (enforce with a build-level check). `core-api/` is the only thing adapters and the runner may include. `fixtures/` keeps generation inputs, bytes, provenance and expected verdicts separate (EMULATOR-DNA).

## Patterns to follow

### Pattern 1: Catch-up with explicit clocks
**What:** every non-driver component stores `clock` (master-clock units, signed 64-bit). `catch_up(target)` runs it to `target`. The CPU calls it before touching shared state.
**When:** always; it is the scheduling backbone.
**Trade-off:** you must keep the sync-point list complete. Missed points show up as ordering bugs in timing tests, so give each sync point a test.
```c
/* sketch only; not a proposed API */
static inline void bus_access(Machine *m, u32 addr, AccessKind k) {
  Timeline *t = &m->timeline;
  t->cpu_clock += speed_class_clocks(m, addr);   /* 6 / 8 / 12 [L] */
  if (is_shared_state(addr)) sync_peers(m, addr, t->cpu_clock);
}
```

### Pattern 2: Output-as-data, convert at the adapter
**What:** the core writes raw 15-bit pixel words and S16 stereo samples plus a small per-frame metadata record into core-owned buffers. Adapters copy and convert after a **complete** frame (the same discipline `src/nesturbator_adapter.c:539-584` uses).
**When:** every host path. **Trade-off:** one extra copy per frame; keeps raw-framebuffer tests independent of presentation.

### Pattern 3: Preflight, then run
**What:** validate every extent, capacity and limit before any guest work; rejected calls change nothing (LC-LIMIT-01). For audio this means a conservative per-call capacity, as both real adapters do.
**When:** all run/media/load entry points.

### Pattern 4: Determinism record
**What:** every run record names: core build identity, machine profile (region, power-on RAM policy, power-on phase, SMP/DSP ratio, devices, accuracy level), ROM identity (hash + size), and the input movie with explicit per-frame values. Output observations (progress counters, state hash, video digest, audio digest) are separate fields.
**When:** from the first runner. This is the AGENTS.md "record input timing and machine profile" rule made concrete.

## Anti-patterns to avoid

### Anti-pattern 1: Stack-switching schedulers
**What:** one coroutine/fiber per component. **Why bad:** state hides in stacks, so savestate and state hashing need heroic work; platform-specific; hostile to WASM. **Instead:** Model B with explicit state.

### Anti-pattern 2: Global component singletons
**What:** `extern CPU cpu;` style globals. **Why bad:** breaks independent instances and the reentrancy audit (a context-shaped API does not prove independence). **Instead:** one `Machine` struct passed explicitly.

### Anti-pattern 3: Frame as the only time unit inside the core
**What:** core can only be driven in whole frames. **Why bad:** sub-frame timing tests (DMA/HDMA, IRQ position, auto-poll start) become impossible to observe. **Instead:** the core API (not libfuturo) offers "run to scanline / run N master clocks" for the runner's component tests. libfuturo only needs the frame API on top.

### Anti-pattern 4: Treating libfuturo as the test surface
**What:** asserting guest behavior only through `lf_*`. **Why bad:** libfuturo exposes no registers/memory/trace (row 24), so semantic checks would degrade to hashes. **Instead:** runner uses the core API for deep assertions and uses libfuturo as an adapter-conformance consumer.

### Anti-pattern 5: Hash-only verification
**What:** stable frame hash as correctness proof. **Why bad:** proves repeatability only (EMULATOR-DNA). **Instead:** semantic guest assertions (SRAM/port-reported diagnostics) plus independent vectors.

### Anti-pattern 6: Hiding profile parameters in code
**What:** constants for power-on phase, RAM fill, SMP/DSP ratio buried in source. **Why bad:** claims can't name their profile; replays diverge silently. **Instead:** explicit machine-profile fields, echoed into run records.

## Build order (dependencies and early executable path) `[H]`

The goal is an executable path (headless runner + install proof) before full hardware coverage, with each step independently verifiable.

| Step | Deliverable | Depends on | Early-path value | Verification seam |
|------|-------------|-----------|------------------|-------------------|
| **0. Foundations** | Language/build decision; one canonical `check` command; run-record and movie formats; original fixture builder (small owned assembler or declared dev tool); CI skeleton with exact test inventory and visible skips | Owner decisions (language, license is not required yet) | Everything after is testable and reproducible | Negative controls for the harness itself (always-pass detector) |
| **1. CPU in isolation** | 65C816 instruction set with per-access cost accounting; flat-memory test bus | 0 | Largest well-specified unit; independent vectors exist | `[L]` SingleStepTests/65816 JSON vectors (per-cycle bus activity; assume a flat 16 MB space, so they check semantics and cycle order, not SNES bus speeds; verify license and SPC700 availability before use) |
| **2. S0 vertical slice** | LoROM mapper + SRAM, WRAM, bus decode, H/V timeline with NMI/vblank, basic DMA, minimal PPU (forced blank off, backdrop color, one BG), two-pad ports with auto-poll, SMP **port stub** that completes the IPL handshake, silent stereo audio at the right per-frame sample counts, frame hash and raw frame dump | 1 | **First executable end to end.** Diagnostic ROM runs, reports through SRAM and pixels | Semantic: ROM writes joypad values to SRAM; literal pixels; sample-count arithmetic |
| **3. Headless runner + install proof** | Runner installed as a package, run from a relocated prefix; movie playback; separate video/audio/progress outputs; fresh isolated state per run | 2 | Delivers the seed's "headless runner and install proof" at S0 scope | Installed-artifact test, not source-tree test; wrong-input and no-input controls |
| **4. libfuturo adapter proof** | Scratch-clone profile per "Smallest adapter proof"; gap list | 2 (3 for the cross-check) | Answers the fit question with evidence before more code builds on assumptions | Byte-identical results through both routes; refusal controls |
| **5. PPU coverage** | BG modes 0-7, OBJ, windows, color math, mosaic, hires/interlace; scanline renderer with write-catch-up | 2 | Visible correctness | PPU test ROMs from the SNESdev index (rights per ROM), original diagnostics |
| **6. APU** | SPC700 core, S-DSP, real IPL behavior, port sync, audio output | 2 (port stub replaced) | Any real game stalls at boot without APU handshake, so this gates playable homebrew | SPC700 vectors (`[L]`), audio count/signal assertions |
| **7. Timing fidelity** | Cycle-level DMA/HDMA, DRAM refresh, IRQ/NMI edge cases; optional dot-level PPU | 5, 6 | Accuracy claims per profile | Timing test ROMs; claims named by tested profile |
| **8. Cartridge breadth** | HiROM/ExHiROM, SRAM variants, then each coprocessor as its own evidence rung (firmware/rights gates) | 2 | Compatibility growth | Per-chip evidence, per-profile claims |
| **9. Hosts and extras** | Native interactive host (pacing, device audio, resample); browser only if promised; snapshots/rewind/debugger | 3, 6 | Play and tooling | Host/package tests matched to promised scope |

Ordering notes:
- Step 4 deliberately comes right after S0 (not after full hardware) so contract gaps surface while changing the adapter is cheap.
- Steps 5 and 6 can run in parallel after S0; step 7 needs both.
- Basic DMA lands in S0 because almost any non-trivial diagnostic uploads tile data through it; CPU-only VRAM writes are the fallback if S0 must stay smaller.
- The APU port stub in S0 is a labeled shortcut. It must be removed in step 6 and must not appear in any compatibility claim.

## Scaling considerations

"Scale" here means workload and fidelity tiers, not users. No throughput figures are asserted; measure on identified equal workloads before optimizing (AGENTS.md).

| Concern | Narrow first profile | Broad game coverage | Highest fidelity |
|---------|---------------------|---------------------|------------------|
| Time model | Scanline-level PPU, access-cost CPU | Same plus cycle-level DMA/HDMA | Dot-level PPU, tighter SMP/DSP sync |
| Likely first bottleneck | Test harness wall time, not the core | PPU rendering per scanline | Sync frequency between CPU and PPU/SMP |
| Mitigation | Keep fast suite small and offline | Profile PPU first; catch-up reduces syncs | Enumerated sync points; measure before widening |
| State size | Flat arrays, a few hundred KiB plus ROM | Same | Same |
| Parallelism | Independent instances only | Independent instances only | Single-threaded core; host threads for presentation |

## Integration points

### Internal boundaries

| Boundary | Communication | Notes |
|----------|---------------|-------|
| CPU <-> PPU | Bus access plus catch-up call; PPU raises line/frame events into the Timeline | Counter latch reads are the sharpest sync point |
| CPU <-> SMP | Four port latches (two one-way values each); catch-up on access | Handshake protocol in `Booting the SPC700` `[L]`; same-cycle read/write hazard documented `[L]` |
| SMP <-> DSP | Shared ARAM, fixed rational clock relation | The profile's resonator-ratio choice affects audio per frame |
| Core <-> adapter | Core C API calls; data copied after complete frame | No callbacks from core |
| Adapter <-> libfuturo | `lf_*` public header only | Registration is a libfuturo-side patch (gap row 2) |
| Runner <-> core | Core C API directly | Deep assertions live here |

### External services

None. No network, files, clocks or devices inside the core. Hosts own all of those.

## Open questions this research could not settle

1. **Exact cadence.** Whether the short NTSC line recurs on alternating frames (making real cadence a two-frame average) is unverified; do not declare an exact `frame_rate` in a profile until measured.
2. **SMP/DSP-to-master ratio.** The resonator is independent and varies by console (32000-32160 Hz `[L]`). Choose and record one value per profile; evidence for which value to pick was not found in this pass.
3. **IPL ROM provenance.** Original-equivalent vs embedded original bytes is a rights decision (`blocking-human`); also decide how faithfully the original boot code's timing and entry points must be reproduced.
4. **Frame boundary definition.** V-wrap is a hypothesis; confirm with a ROM that records the auto-poll latch against scripted input.
5. **Geometry strategy.** Fixed 256x224 profile vs fixed 512x478 canvas vs a contract clarification for per-call size. Decide at the first-profile discussion.
6. **libfuturo owner confirmation** of the stereo sample-unit reading (row 14) and of whether a SNES profile patch is welcome before a public Superfriendo pin exists.
7. **Fixture toolchain.** Original diagnostic ROMs need a 65816 build path (owned minimal assembler vs a declared dev-only tool); this is a dependency/rights choice under the flat-dependency rule.
8. **SingleStepTests license and coverage** for 65816 and SPC700 were not verified (search listing only; a combined `ProcessorTests` repo is archived).

## Sources

**Local, verified (HIGH for what they state):**
- `/Users/jon/projects/libfuturo/include/libfuturo/libfuturo.h` (342 lines, commit `3af87f8`)
- `/Users/jon/projects/libfuturo/docs/contract.md`; `docs/nesturbator-profile.md`; `docs/muhtari-profile.md`; `docs/synthetic-profile.md`; `docs/nesturbator-seams.md`; `docs/development.md`; `docs/bootstrap/architecture.md`
- `/Users/jon/projects/libfuturo/src/synthetic.c`, `src/libfuturo_internal.h`, `src/nesturbator_adapter.c`, `src/muhtari_adapter.c`
- `/Users/jon/projects/libfuturo/cmake/NesturbatorProbe.cmake`, `cmake/MuhtariProbe.cmake`, `CMakeLists.txt`
- `/Users/jon/projects/libfuturo/tests/installed-macos-host/LFHostAudioMetadata.h`, `LFHostTests.m`, `LFHostSession.m`
- `/Users/jon/projects/superfriendo/AGENTS.md`, `.planning/PROJECT.md`, `.planning/bootstrap/PROJECT-SEED.md`, `.planning/bootstrap/EMULATOR-DNA.md`

**Web leads (LOW per the confidence seam unless cross-checked; accessed 2026-11-09):**
- SNESdev wiki: [Timing](https://snes.nesdev.org/wiki/Timing), [S-SMP](https://snes.nesdev.org/wiki/S-SMP), [S-DSP registers](https://snes.nesdev.org/wiki/S-DSP_registers), [DMA registers](https://snes.nesdev.org/wiki/DMA_registers), [Controller reading](https://snes.nesdev.org/wiki/Controller_reading), [Standard controller](https://snes.nesdev.org/wiki/Standard_controller), [Booting the SPC700](https://snes.nesdev.org/wiki/Booting_the_SPC700), [Emulator tests](https://snes.nesdev.org/wiki/Emulator_tests)
- [Fullsnes (Martin Korth)](https://problemkaputt.de/fullsnes.htm): only the first ~100k characters of a ~900k-character page were read (timers/status, memory control, I/O ports); controller formats and the SNES timing/APU-timing sections were not reached
- [near.sh "Cooperative Threading"](https://archive.ares-emu.net/near.sh/articles/design/cooperative-threading.html) (archived design article)
- ares source: [`ares/sfc` directory](https://github.com/ares-emulator/ares/tree/master/ares/sfc), `sfc/cpu/cpu.cpp`, `sfc/cpu/timing.cpp`, `sfc/smp/smp.cpp` (raw GitHub). Excerpts only; the value of `apuFrequency()` and the `Thread::synchronize` internals were not seen
- [libretro bsnes accuracy docs](https://docs.libretro.com/library/bsnes_accuracy/) (search snippets only; the raw doc URL returned 404, so profile differences are second-hand)
- [SingleStepTests](https://github.com/SingleStepTests) 65816 suite (search listing only)
- Not used as authority: any other emulator's timing numbers, API layout, thresholds or license (AGENTS.md)

---
*Architecture research for: Superfriendo (SNES/Super Famicom emulator core)*
*Researched: 2026-11-09*
