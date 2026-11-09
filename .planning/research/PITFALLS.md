# Pitfalls Research

**Domain:** New SNES / Super Famicom emulator core ("Superfriendo"), greenfield, deterministic core plus headless consumer
**Researched:** 2026-11-09
**Scope:** SNES-specific pitfalls only. Cross-project lessons already in `.planning/bootstrap/EMULATOR-DNA.md` (profile-named claims, hash is not permission, differential agreement is not an oracle, negative controls, one canonical local command) are not restated; they are referenced where an SNES fact sharpens them.
**Overall confidence:** MEDIUM. Hardware-behavior claims come mostly from the community-maintained SNESdev wiki, cross-checked between pages where possible. No hardware-verified test suite was found that could upgrade them. Legal and trademark items are not legal advice and are not cleared.

## How to read the evidence grades

Each pitfall carries an **Evidence** tag:

- **Primary**: read this session in the SNESdev wiki, project documentation, the author's own writeups or a repository README (all accessed 2026-11-09). The wiki is community-authored from hardware tests, so "primary" means "closest available to hardware", not "official Nintendo specification". The GSD confidence seam rates a single web fetch as LOW. Findings confirmed by two independent pages are marked "cross-checked" and should be treated as MEDIUM.
- **Secondary**: a summary, aggregator, forum post or derived list (for example the "Tricky-to-emulate games" page, which is a Mesen-S bug list, not a hardware spec).
- **Unverified**: background knowledge of this domain that I could not re-confirm in this session. Do not make requirements depend on these without a phase-level check.

Where a fact names a number (clocks, cycles, sample counts) it comes from the cited page.

---

## Critical Pitfalls

### Pitfall 1: Instruction-granular CPU/PPU/SMP scheduling that cannot express mid-instruction and sub-scanline events

**What goes wrong:** The machine is built as "run one CPU instruction, then catch up the PPU/APU/DMA". Several real behaviors cannot be expressed that way, so the architecture needs a rewrite once the first affected game or test appears.

**Why it happens:** Most 65816 tutorials and the SingleStepTests style of CPU testing are per-instruction. The SNES bus is not uniform:

- One CPU cycle is 6, 8 or 12 master clocks, depending on region, MEMSEL, and which memory or register is touched. Internal-only cycles are 6 and JOYSER0/1 reads are 12. (SNESdev Timing)
- A nominal scanline is 1364 master clocks. DRAM refresh pauses the CPU for 40 of them mid-line. (SNESdev Timing)
- A DMA started by a write to $420B begins mid-way through the next instruction, just after its opcode fetch. HDMA that starts mid-DMA pauses the DMA. (SNESdev DMA registers, HDMA)
- The Mesen-S bug list names games that depend on this: "extra CPU cycle before DMA after writing $420B" (Mighty Morphin Power Rangers: The Fighting Edition), "NMI should run one more instruction before jumping to the vector" (Jaki Crush), "CPU read effects occur too late in the cycle" (Rendering Ranger R2), "DMA not suspended during HDMA" (Dekitate High School), and "SPC timing requires cycle-by-cycle execution" (ActRaiser 2, Illusion of Gaia, Tales of Phantasia). (SNESdev Tricky-to-emulate games)

**How to avoid:** Choose the scheduler model in the first machine phase and record it as an ADR before writing the PPU or DMA:

- One master-clock timeline. Each component is advanced to a timestamp, or is cycle-stepped.
- Every CPU bus access carries its own cost, so the cost comes from the address and MEMSEL, not from an opcode table.
- DMA, HDMA, DRAM refresh and IRQ/NMI edges are events on that timeline.
- A fast "catch-up" optimization is allowed only after a slow reference path exists to compare against.

**Warning signs:** A per-opcode cycle table. DMA implemented as "copy N bytes then add 8N cycles". HDMA performed "at start of hblank" with no clock position. The SPC700 run in 1-instruction slices against a fixed ratio.

**Phase to address:** Foundation and bus/scheduler phase, before the first PPU or DMA work. Likely needs a phase-level research flag.

**Evidence:** Primary (SNESdev Timing, DMA registers, HDMA; cross-checked). Game-impact claims are Secondary (Mesen-S bug list).

---

### Pitfall 2: Treating the nominal frame as constant length (60.0 Hz, 262 lines, 1364 clocks, fixed 256x224)

**What goes wrong:** Frame pacing, audio sync, movie timing and the raw-video contract assume a constant frame. The real machine varies:

- Short line: NTSC, interlace off, odd field, V=240, is 1360 clocks. Long line: PAL, interlace on, odd field, V=311, is 1368 clocks. Normal is 1364. Total NTSC frame is 357,368 master clocks, but the SNESdev page notes real frames vary with short/long lines, interlace (extra line on even frames), DRAM refresh and HDMA. (SNESdev Timing)
- Visible lines are 224 or 239 (overscan). Vblank starts at V=225 or V=240. PAL has 312 lines. (SNESdev Timing)
- Interlace and Mode 5/6 hires change the logical output size (a 512-wide or 448-high picture). I am confident of this from general SNES knowledge, but did not re-fetch the PPU mode pages. (Unverified)
- The SNESdev Timing page itself contains an internal inconsistency: one section says a 1364-clock line is 341 dots, while the breakdown gives 340 (336x4 + 4x5). Do not copy a dot count from a single wiki sentence.

**Why it happens:** Other consoles' projects lock "frame = fixed buffer, fixed clocks". EMULATOR-DNA already says to observe machine progress, video and audio separately; for the SNES this means the video buffer dimensions and the number of master clocks per frame are per-frame outputs, not constants.

**How to avoid:**

- Make the raw-video output self-describing per frame: width, height, field/interlace state, region and the master-clock count consumed.
- Make "advance one frame" a derived unit (advance until vblank start), not a primitive.
- Expose "advance N master clocks" or "advance to scanline" to tests, so that tests never depend on a frame being constant.
- Do not hard-code 60.0988 or 50.0 Hz pacing in the core. Pacing belongs to the host.

**Warning signs:** A single `FRAME_CYCLES` constant. Tests that compare a buffer of fixed size. Audio sample counts per frame that are exactly constant.

**Phase to address:** Foundation (output contract) and PPU phase. Also feeds the libfuturo adapter assessment, because libfuturo's video formats (gray8/RGB24/index8) and bounded execution must be checked against variable dimensions. That fit is a hypothesis in `PROJECT.md`, not a finding here.

**Evidence:** Primary (SNESdev Timing, with the dot-count inconsistency observed on that page). Output-size claim Unverified.

---

### Pitfall 3: No open-bus / stale-latch model in the bus and PPU register layer

**What goes wrong:** Reads from unmapped or write-only addresses return 0 (or a constant) instead of the last driven value. Games and some test ROMs depend on the stale value, so they hang or render wrongly.

Concretely (SNESdev Open bus; Tricky-to-emulate games):

- CPU reads that drive no or some bits repeat the previous bus value, usually the last instruction byte fetched, often the high byte of the read address. For indirect instructions it may be the high byte of the fetched indirect address. The value decays in about two frames, and a cartridge may change this behavior.
- PPU1 open bus applies to $2134-$2136, $2138-$213A, $213E and some write-only registers. PPU2 open bus applies to $213B-$213D and $213F. CGRAM reads leave bit 15 as PPU2 open bus.
- Named games affected: Combatribes (will not boot), Home Alone (crash after menu), Captain America and the Avengers, Rock n' Roll Racing, Super 3D Noah's Ark. "HDMA cannot affect open bus" locks up Speedy Gonzales level 6-1.

**Why it happens:** Open bus looks like an edge case. It becomes load-bearing only when it is hit, and by then the bus interface has hard-coded "read returns a byte" with no place for latch state.

**How to avoid:**

- Design the bus-read API so every read produces `(value, driven_mask)` and the bus owns the data latch. DMA and HDMA transfers update the latch too.
- Keep PPU1/PPU2 latches separate from the CPU latch.
- Add an original diagnostic ROM that reads each documented open-bus case. Without a hardware oracle, label the expected value as "documented expectation (SNESdev Open bus)" and not "hardware verified".
- The SNESdev page states the exact decay and the 5A22 internal read/write bus split are uncertain ("may have separate internal read and write buses"). Mark those items "best-known" in the profile claims.

**Warning signs:** A `read()` returning `u8`. A `// open bus: return 0` comment. A game that works with one register read ordering but not another.

**Phase to address:** Bus/CPU phase (API shape), PPU phase (PPU latches). Verification: diagnostic ROM plus semantic assertions.

**Evidence:** Primary for behavior description (single page, so MEDIUM), Secondary for game impacts.

---

### Pitfall 4: Believing DMA/HDMA is a simple memcpy with a cycle penalty

**What goes wrong:** DMA and HDMA are implemented from the register description only. Real behavior has many sharp edges, several of which are visible in specific games:

- The CPU halts until all channels in MDMAEN complete. DMA count 0 means 65536. The count resets to 0 after each DMA. The source bank does not change, so addresses wrap within a bank. DMA cannot read A-bus addresses overlapping $2100-$21FF, $4000-$41FF, $4200-$421F and $4300-$437F, and cannot copy WRAM to WRAM. (SNESdev DMA registers; Errata)
- HDMA initializes at scanline 0; the first entry runs at the end of hidden scanline 0, so line counts are off by one (a count of 23 affects line 24). A table byte of $00 ends the channel for the frame. Enabling a channel outside vblank without setting its state registers makes the controller read wrong addresses. (SNESdev DMA registers, HDMA)
- Patterns 5, 6, 7 are undocumented (6 duplicates 2, 7 duplicates 3). BBADn = $00 can silently fail on some CPU revisions. (SNESdev DMA registers, HDMA)
- **Hardware revision divergence.** On the first 5A22 revision a DMA finishing just before HDMA starts can crash the chip. On the second revision a recent HDMA write to INIDISP can make a following DMA fail silently and leave size registers unchanged. HDMA can stop for the whole frame if a DMA ends right as HDMA starts at scanline 0 with a previous read value of 0. (SNESdev Errata)
- Games depend on flags that simple implementations skip: HDMA "fixed transfer", "decrement" and "direction" flags and the "do transfer" flag (Batman Forever, The Lost Vikings, Aladdin, Super Ghouls'n Ghosts, Pocky & Rocky). DMA power-on state also matters (Heian Fuuunden). (Tricky-to-emulate games, Secondary)

**Why it happens:** The usual docs describe the documented path. Errata and revision-dependent behavior are found through test failures.

**How to avoid:**

- Make the CPU revision (and 1-CHIP vs 3-chip class, if modeled) an explicit field of the machine profile. Do not decide "which revision's crash to emulate" silently. State which hardware-dependent DMA/HDMA behaviors the first profile deliberately does not model.
- Initialize DMA registers to the power-on defaults documented ($FF for DMAPn/BBADn/UNUSEDn, $FFFFFF for A1Tn).
- Write original diagnostic programs for each documented edge case (zero count, bank wrap, forbidden A-bus, HDMA indirect and repeat, mid-frame enable). Record the expected result with a citation, not "matches emulator X".

**Warning signs:** A single DMA function used for both modes. No notion of channel state between lines. Tests that only DMA to VRAM in vblank.

**Phase to address:** Bus/DMA phase; flag for deeper phase research (revision-specific errata).

**Evidence:** Primary, cross-checked (SNESdev DMA registers, HDMA, Errata agree). Game impacts Secondary.

---

### Pitfall 5: Choosing one PPU rendering model and discovering late that timing-observable registers need per-dot timestamps

**What goes wrong:** A scanline renderer renders each line at one moment. A few games write PPU registers mid-scanline and break. The inverse mistake, a dot-accurate renderer from day one, costs speed and wins little for most content.

What the sources say:

- Near (byuu), "Edge of Emulation", 2020-01-21: scanline timing was essentially perfected, but per-pixel timing was off by a few cycles; only Air Strike Patrol intentionally relies on mid-scanline effects; bsnes defaults to the faster scanline renderer because it is indistinguishable for most games; guessing a latch timing can fix one game and break others, and re-testing 3,500+ titles is impractical. (Primary author writeup)
- A forum/wiki summary names Air Strike Patrol and Uniracers as mid-scanline games. (Secondary)
- Some latches are undocumented: Full Throttle Racing shows fine-X scroll bits latch before roughly cycle 40, "but the exact cycle is still unknown". (Near, Primary)
- PPUs are black boxes; VRAM is inaccessible during rendering, but OAM/CGRAM are accessible and the PPUs drive the address bus, which leaks hints. (Near, Primary)
- Known per-register behaviors that are easy to skip: VRAM, OAM and CGRAM are accessible only in vblank/force blank (OAM write/read behavior otherwise differs); VRAM read has a prefetch latch (the first read after an address write returns stale data and block reads need a dummy read); ignored VRAM writes may still increment the address (Kick Off); OAM address resets at vblank start; INIDISP brightness fades over many pixels and an early-read bug can show about one pixel of prior bus value. (SNESdev Reading and writing PPU memory; Errata; Tricky-to-emulate games)
- Mode 7 specifics: write-twice latch shared between scroll and matrix registers (an IRQ or HDMA writing between the two M7A writes corrupts MPY); scroll offsets latched at scanline start (NHL '94); Mode 7 window/direct color errors (MechWarrior, Aerobiz). (Errata; Tricky-to-emulate games)

**How to avoid:**

- Design the PPU so every register write and read is timestamped in master clocks, and so a renderer can be swapped. First implementation: the simplest correct renderer driven by timestamped register state, with a "pixel-accurate reference mode" kept for comparison. Do not commit to fast-path-only.
- Make fidelity claims per profile: for example "mid-scanline register effects: not modeled in profile P1, known affected: Air Strike Patrol, Uniracers".
- Do not tune a latch cycle to make one game pass without a source-derived test. Cite the observation. Near's whack-a-mole warning applies directly.
- Test the CPU-visible PPU side (register read/write windows, latches, vblank/hblank flags) separately from pixel output.

**Warning signs:** One function `render_frame()`. Register writes applied immediately to a "current" struct. PPU "tests" that are hashes from this emulator only.

**Phase to address:** PPU phase (architecture). Likely needs deeper research for mid-scanline and Mode 7/windowing details.

**Evidence:** Primary (Near 2020; SNESdev pages), Secondary (game lists).

---

### Pitfall 6: Power-on state: both "zero RAM" and "random RAM" break real software, and host entropy leaks into the core

**What goes wrong:** The machine is initialized to zero (clean) or randomized with host entropy. Real games need specific kinds of initial state, and a nondeterministic core cannot be replayed.

Evidence from the Mesen-S-derived bug list (Secondary; SNESdev Tricky-to-emulate games): zeroed RAM breaks Death Brade (duel ends instantly) and Power Drive (graphics break). Randomized SPC RAM breaks Bishoujo Senshi Sailor Moon: Another Story (static in intro music). Zeroed SRAM breaks Super Keiba 2 (black screen after menus). DSP KOF not initialized to $00 loses sound effects in Chester Cheetah and King of Dragons. DMA power-on state invalid corrupts Heian Fuuunden's title screen.

Plus: DMA registers have documented power-on defaults; DSP power-on/reset FLG is $E0 and the IPL boot ROM does not set FLG (SNESdev DMA registers; S-DSP registers, Primary). The CPU/PPU clock alignment at power-on and the exact RAM pattern on real consoles are, as far as I know, not fixed. (Unverified; check before specifying.)

**How to avoid:**

- Make the power-on RAM/VRAM/OAM/CGRAM/ARAM/DSP-register pattern an explicit, seeded part of the machine profile and record the seed in every run and movie. No host entropy, no uninitialized memory, no clock reads in the core.
- Provide a "pattern sweep" test lane (zero, 0xFF, seeded random ×N) for each diagnostic ROM, to find code that depends on initial state.
- Never claim "hardware-accurate power-on state" without a documented source. Say "profile P1 uses seeded pattern S; games requiring other patterns are listed".

**Warning signs:** `memset(…, 0, …)` as the only init. `rand()` or time-based seeds. Savestate comparison that differs between runs.

**Phase to address:** Foundation (determinism contract), then each component phase for its own initial state.

**Evidence:** Secondary (game list), Primary for DSP/DMA defaults.

---

### Pitfall 7: Header, mapper and region detection by guesswork; copier headers; non-power-of-two ROMs

**What goes wrong:** Content is detected by a single heuristic and mis-mapped. Symptoms range from a black screen to silent data corruption of saves.

Specifics (SNESdev ROM header, ROM file formats, Memory map; all Primary, cross-checked):

- Header at $00FFC0 in CPU space, at file offset $007FC0 (LoROM), $00FFC0 (HiROM) or $40FFC0 (ExHiROM). Detection must probe each location.
- A 512-byte copier header may precede the file. Size modulo 1024 equal to 512 suggests it, extension alone (.sfc/.smc/.fig/.swc) is unreliable, and the checksum does not cover the copier bytes. If no header is found, retry at a 512-byte offset.
- Checksum is computed as if the ROM were a power of two. Non-power-of-two dumps (a 3 MB cart = 2 MB + 1 MB) are two regions with the smaller one duplicated; emulators handle padding inconsistently and disagree. Homebrew and hacks often omit a valid checksum, and some flash carts reportedly rely solely on the checksum to tell LoROM from HiROM.
- Map mode at $FFD5 ($0 LoROM, $1 HiROM, $2 S-DD1, $3 SA-1, $5 ExHiROM, $A SPC7110). Chipset byte $FFD6 is nibble-coded; $FFBF is valid only with an expanded header (developer ID $33), and some early games only make it valid when $FFD4 is $00. Expansion RAM $FFBD is used mainly for the GSU, and for the SA-1 RAM size goes in $FFD8.
- Region: country code $FFD9 implies NTSC/PAL, but the wiki says discrepancies "have never been resolved", and code $10 is ambiguous (Brazil vs Nintendo Gateway System).
- Heuristic sanity checks exist (reset vector below $8000 is invalid; plausible first opcode; specified size not smaller than file; ASCII title with Shift-JIS exceptions). They are heuristics, not proof.

**How to avoid:**

- Separate three things in the design: detected layout (mapper, chip, RAM size, region), the confidence/evidence behind it, and the content identity (hash). Let the profile pin an explicit override and fail visibly ("refuse, explain") when two probes disagree with similar scores. Do not silently choose.
- Include refusal tests: empty file, file smaller than a header, 512-byte header on a LoROM and on a HiROM image, ROM with bad checksum, size not a power of two, reset vector below $8000, unsupported chipset byte.
- Build the header-detection fixtures yourself (original, generated), so detection behaves identically in CI and licensing is clean.
- Region/timing must come from the profile or an explicit override, never from the header alone.

**Warning signs:** A single `if checksum_ok { hirom }`. Tests that only load a known-good headerless LoROM.

**Phase to address:** Cartridge/content-loading phase. Standard patterns; unlikely to need deeper research, but needs the refusal-test design up front.

**Evidence:** Primary, cross-checked.

---

### Pitfall 8: SRAM and persistent-save handling that is lossy, mis-sized or conflated with state

**What goes wrong:** Battery data is lost on crash, mis-sized, mis-mapped, or confused with state.

- SRAM size comes from the header; when absent the file is a linear dump from the lowest SRAM address in the map. Emulators commonly write only on close; crash loses progress. The SRM format is the portable one; savestates have no standard format and are internal state dumps. (SNESdev Save file formats, Primary, but the page says nothing about RTC or coprocessor RAM)
- SRAM mapping errors are real: Fire Emblem: Thracia 776 and Ys III have "SRAM mappings incorrect" in the Mesen-S list. LoROM and HiROM place SRAM differently, and with SRAM present the upper-half mirroring in banks $40-$7D/$C0-$FF varies, with SRAM sometimes at $F0-$FF. (SNESdev Memory map, Tricky-to-emulate games)
- RTC and coprocessor-resident battery data (SA-1/GSU RAM, SPC7110 RTC) are not described by the SNESdev save-format page; formats must be chosen explicitly. (Gap)

**How to avoid:**

- Core exposes SRAM as a byte region with size and a "dirty" indicator. Host owns file policy, flush cadence and atomic write. Per EMULATOR-DNA, keep persistent-save format, state format and behavior revision distinct.
- Tie each save to content identity plus profile. A save produced under one mapping interpretation must not be silently loaded under another.
- Test: write, power-cycle, read back; wrong-size save file (smaller, larger); refusal preserves the existing save; "no input yet save was modified" negative control.
- Do not define an RTC or coprocessor-RAM persistent format until a target chip is in scope.

**Phase to address:** Cartridge/save phase and host/consumer phase.

**Evidence:** Primary (format page, limited), Secondary (game list).

---

### Pitfall 9: Audio treated as "a buffer of samples", with host-clock coupling, and a DSP modeled from its documented path only

**What goes wrong:** Audio is slightly off in ways no hash test notices: lost key-ons, clicks, echo corruption, drift against video, wrong pitch.

- **Clocks.** S-DSP 24.576 MHz, S-SMP 1.024 MHz, DAC nominally 32,000 Hz but real consoles range 32,000 to 32,160 Hz; the ceramic resonator often runs about 0.25% high and can rise 0.04% when warm. (SNESdev Timing, Primary) This means the core's raw audio rate is a profile constant (a nominal 32 kHz), and resampling to host rates and drift correction are host work. Never derive the sample rate from a host clock inside the core.
- **SPC timing is cycle-visible.** "Cycle-by-cycle execution" is needed for ActRaiser 2, Hiouden, Illusion of Gaia, Tales of Phantasia (Tricky-to-emulate games, Secondary). The CPU and SMP communicate through ports, so latency matters.
- **DSP quirks that simple implementations miss** (SNESdev S-DSP registers, Errata, Primary): KON/KOFF polled every second sample; internal KON bits clear 63 clocks after poll; writing KOFF too early can cancel a key-off; ADSR1-before-ADSR2/GAIN glitch; ENDX semantic; one noise generator; pitch modulation uses previous voice OUTX before volume; echo buffer wraps ARAM and can overwrite zero page; EDL changes take effect only at buffer wrap (up to 7680 samples, 240 ms); FIR clipping rules. The undocumented SMP TEST register ($F0) can slow/halt the clock, disable ARAM access or stop timers. TSET1/TCLR1 flag semantics; MUL/DIV flag rules.
- Mesen-S bug list: "DSP KOF not initialized to $00" lost effects in two games. (Secondary)

**How to avoid:**

- Core output is 32 kHz stereo PCM with a declared nominal rate. Report sample counts per advance; assert them. Keep resampling and any floating-point reconstruction out of the deterministic core, or isolate and label it.
- Port the DSP register-delay behavior as a documented list. Create original SPC programs (assembled from source in the repo) for each listed quirk, with sample-level assertions rather than listening.
- Test lanes: silent, truncated and stuck audio negative controls (per EMULATOR-DNA), plus "KON then KOFF within N samples" cases.
- Do not claim "DSP accurate" without a named list of verified behaviors.

**Warning signs:** `sample_rate = host_rate`. Echo implemented as "delay line of EDL×… samples" without wrap/ESA behavior. ENDX set when the sample "ends".

**Phase to address:** SPC700/DSP phase; host adapter phase for resampling.

**Evidence:** Primary, cross-checked (Timing, S-DSP registers, Errata).

---

### Pitfall 10: "Boots a game" and "matches another emulator" as evidence

**What goes wrong:** Early phases declare success when a title screen appears or when frames match another emulator. The SNES surface is large and failures are delayed and context-specific.

- Mesen-S's bug list includes many "crash after menu", "intro restarts", "won't boot" and "black screen at gameplay start" cases that came from tiny CPU, interrupt or DMA flag errors (for example BRK/COP incorrect broke Actraiser, Illusion of Gaia, Soul Blazer; ORA [d] incorrect corrupted Super Mario World's overworld). A title screen proves almost nothing. (SNESdev Tricky-to-emulate games, Secondary)
- The accuracy-whack-a-mole warning: fixes not verified against hardware break other games. (Near, "Edge of Emulation", 2020-01-21, Primary)
- Test-ROM results aggregators go stale and have gaps: the TASVideos SNES accuracy page was last edited 2014-10-27, has many unfilled cells, lists "Couldn't open"/"No?" entries and states no hardware verification. The SNESdev emulator-test index (last edit 2023-01-18) states no hardware verification for any ROM and no per-ROM license. (Primary for what those pages say)
- CPU instruction vector suites are useful but narrow. SingleStepTests/65816 gives about 20,000 tests per opcode (10,000 native, 10,000 emulated; MVN/MVP only 200 each) with cycle-by-cycle bus data, but assumes a single 16 MB RAM address space, calls itself "an aid to reimplementation" and makes no hardware-verification claim; its generator is not stated on the page. It does not exercise SNES bus speeds, open bus or DMA interaction. (GitHub README, Primary; MIT)

**How to avoid:**

- Each requirement states what the evidence tier is: documented expectation, original diagnostic with citation, vector suite, differential agreement, or hardware observation. "Matches emulator X" is recorded only as differential agreement.
- The first-profile exit criteria are semantic (diagnostic ROM reports PASS per test with a negative control that must report FAIL), not "game reaches menu".
- Use SingleStepTests-style vectors for the CPU core only, after confirming their generator and license, and say explicitly that they cover core instruction semantics, not SNES bus behavior.
- Keep a "what we did not test" section in every profile claim.

**Phase to address:** Foundation (verification design) and every component phase's success criteria.

**Evidence:** Primary for page contents and Near's article, Secondary for game lists.

---

### Pitfall 11: Test ROM and fixture rights traps (hash-matches and "public" test ROMs are not licenses)

**What goes wrong:** A convenient test ROM is vendored into the repository or CI, and the rights are unknown or incompatible with the (still unselected) project license.

Observed this session (all licence facts from the cited pages, accessed 2026-11-09):

- SNESdev Emulator tests: no license for any listed ROM; only the wiki footer says CC0 "unless otherwise noted", and the page does not say whether it covers the ROMs. No hardware-verified claims. (Primary)
- TASVideos SNES Accuracy Tests: names Blargg's suite, the "Official SNES testing suite" (Aging Test Program, Controller Test Program, SNES Test Program), a Mega Man X2/X3 Cx4 test (a commercial game), and an SPC7110 check program (a commercial game, which clears SRAM on first startup). The page names no authors besides Blargg and states no licenses. The official Nintendo programs and commercial-game-based tests are not redistributable. (Primary)
- undisbeliever/snes-test-roms: Zlib license, copyright Marcus Rowe (2016); source built with a `bass` submodule via a GNUmakefile; no hardware-verification notes. Usable with attribution and a "plainly marked as altered" rule. (Primary)
- PeterLemon/SNES: no license text found in the fetched page; includes prebuilt binaries of all demos; build via `bass`. Treat as all rights reserved until a license is found. (Primary, absence of evidence)
- SingleStepTests/65816: MIT license, generator not stated. (Primary)
- Super FX, DSP-n, ST010/ST011, Cx4 and other chip firmware: see Pitfall 12.

**How to avoid:**

- Default to original diagnostic ROMs authored in this repo (assembler source plus build recipe plus expected-result file). Record source, build steps, exact identity and licence per fixture, per `AGENTS.md`.
- For each external test ROM, add a `blocking-human` per-fixture rights decision before it enters public CI. Prefer "reference link, run locally, do not vendor".
- Do not use the TASVideos "official" Nintendo test programs, game-derived checks, or any dump of commercial content in repo or public CI.
- Keep a "fixture ledger" (file, source URL with access date, license text, hash, redistribution decision). A hash is identity only.

**Phase to address:** Foundation (fixture policy), re-checked at each phase that adds a fixture.

**Evidence:** Primary for each statement about what a page does or does not say. Not legal advice.

---

### Pitfall 12: Coprocessor sprawl, firmware rights, and no stable seam for "second CPU on the cartridge"

**What goes wrong:** Chips are added one at a time into the bus and scheduler with ad-hoc timing. Some require copyrighted program/data dumps the project cannot ship. Some, like the SA-1, are a second CPU needing arbitration.

What is known:

- Chip families seen in header/map-mode docs and ares/Mesen releases: DSP-n (NEC uPD77C25 in DSP-1 to 4), ST010/ST011 (modified uPD96050), Cx4 (Hitachi), GSU/SuperFX, SA-1, S-DD1, SPC7110, ST018 (ARM-based). (SNESdev ROM header; byuu 2012-03-06, Primary)
- Firmware: byuu's team obtained DSP and ST firmware by decapping chips. The Cx4 program was in the cartridge, and the ST018 had debug commands that allowed dumping. (byuu 2012-03-06, Primary.) Today's accuracy cores expect user-supplied files, for example dsp4.program.rom, cx4.data.rom, st010.data.rom, with checksums in libretro docs, and the Mesen-S release notes say it asks for firmware when a game needs one. (libretro docs search result, Secondary; Mesen-S not rechecked for Mesen2)
- HLE vs LLE: HLE ignores timing, is hard to make bit-accurate, and only DSP-1/DSP-2 were bit-perfect under HLE as of 2012; byuu completed LLE for all DSP programs on 2012-03-06. (byuu 2012-03-06, Primary but old)
- Recent activity: ares v145 (dated 2025-07-09 on its releases page) extended its ARM7TDMI core, used for GBA and the ST018, with coprocessor instructions and undocumented encodings; Mesen 2.1.0 (May; year not shown on the page, believed 2025) added ST018 support. (GitHub release pages, Secondary; dates should be rechecked)
- SA-1 as a second 65816, SuperFX program and RAM/ROM bus arbitration, and Super FX RPIX behavior (Yoshi's Island tunnel effects in the Mesen-S list) are real complexities. The SNESdev SuperFX page is a stub (512-byte cache, 14 registers, 98 instructions). Whether SuperFX needs external firmware: I believe not, but did not verify. (Unverified)
- Super Game Boy needs a Game Boy ROM and an SGB BIOS (ares README shows both being loaded). (Primary for the invocation; the BIOS rights are an inference)
- Legal precedent: Nintendo v. Tropic Haze (Yuzu) settled 2024-03-04 with a $2.4 million payment and surrender of domains; the DMCA theory targeted code that uses cryptographic keys. No court ruled on the merits, and SNES has no equivalent encryption; the relevant lesson is that Nintendo enforces against tooling and distribution. (Secondary, news summaries) Protected chip firmware is a different rights question from keys, and is owner policy: never ship it.

**How to avoid:**

- Do not promise any coprocessor in the first profile. Name the first profile as "no coprocessor" (or a deliberately chosen one) and keep chips behind a cartridge-board interface that supports: address-map regions, own clocked component on the master timeline, and own persistent RAM.
- Design the scheduler (Pitfall 1) to allow a second bus master that stalls the S-CPU. If that cannot be demonstrated in a small diagnostic, SA-1/SuperFX will force a rewrite.
- For each chip, record: firmware needed (yes/no), how a user supplies it, checksum, license/rights state, and HLE vs LLE decision with the timing consequence. Firmware loads from a user path and is never in the repo or CI.
- Treat chip support claims at "chip + game + firmware identity" granularity.

**Phase to address:** Cartridge-boundary design in the Bus phase; chip implementation in a later coprocessor phase. Needs per-chip research before planning.

**Evidence:** Primary (header page, byuu 2012), Secondary (release pages, legal news), Unverified (SuperFX firmware, SA-1 details).

---

### Pitfall 13: Naming and legal exposure around "Superfriendo", Nintendo marks and distribution

**What goes wrong:** The name or presentation draws a trademark objection, or the project is blamed for what users do with it.

- Search this session found a registered word mark SUPER FRIENDS (registration number 2861443, "Registered And Renewed"), and a DC Comics notice of opposition naming SUPER FRIENDS among its marks. The fetch of the Justia record was blocked (HTTP 403), so the owner, goods and services classes and status are not confirmed; the owner attribution rests on search-snippet text. "Superfriendo" is not identical, but it is a near neighbor ("Super" + "friend…") and the class coverage (software, games, entertainment) is unknown. (Secondary / Unverified)
- Nintendo marks: "Super Nintendo Entertainment System", "Super NES", "Super Famicom" are Nintendo names. I did not find a source in this session about Nintendo's position on use of those names in emulator project descriptions. (Gap)
- The emulator naming history in the wild: bsnes renamed to higan when it supported four consoles and later became ares. snes9x and bsnes avoid Nintendo marks in the product name. (Secondary, GameTechWiki-based summary)
- Nintendo's enforcement style: Tropic Haze settlement 2024-03-04; follow-on mass takedowns of Switch emulator forks on GitHub. (Secondary)
- Project policy: name selection is not clearance; the name decision is `blocking-human` before public release; license and visibility are open.

**How to avoid:**

- Do not put the display name in ABI symbols, package identifiers, file extensions or save-file magic unless a rename is cheap. Use a neutral internal identifier for those. (Reversible autonomous default.)
- Before any public repo, binary, domain or package name: commission a professional clearance search covering SUPER FRIENDS and other "Super …" marks in software/games/entertainment classes, and record the outcome. Owner decision.
- Describe compatibility factually ("emulates the Super Nintendo Entertainment System / Super Famicom hardware") in text and avoid Nintendo logos, console artwork and similar trade dress in UI or docs.
- Do not link to, host or instruct on obtaining commercial ROMs or protected firmware.

**Phase to address:** Release/legal gate phase, with the internal-identifier decision made at Foundation.

**Evidence:** Secondary / Unverified. Needs owner and professional input.

---

## Moderate Pitfalls

### Pitfall 14: Auto-joypad, controller ports and the "input sampled at advance start" hypothesis

**What goes wrong:** Input is modeled as a per-frame button mask. SNES software sees controllers through timed serial reads and auto-read.

- Auto-read begins between H=32.5 and H=95.5 of the first vblank scanline; HVBJOY right after vblank starts is unreliable; results can change on lag frames; auto-read takes roughly three scanlines; JOY1-4 values should stay stable until the next auto-read; auto-read reads only 16 bits (the mouse needs manual reads); unconnected ports read as zeros; JOYOUT bit 0 must be 0 during auto-read, and whether hardware blocks auto-read is a noted uncertainty. (SNESdev Errata, Controller reading, Primary)
- ares nightly added Super Multitap support and v148 "improved auto-joypad polling accuracy" for Super Game Boy (GitHub release page, Secondary), showing this area still changes.
- Hypothesis from `PROJECT.md` to check, not a finding: libfuturo samples input at advance start as a 32-bit logical-button mask. A standard pad fits, but mouse (relative motion), Super Scope (pointer/latch), multitap and per-port device types are not simple masks, and mid-frame manual polling changes what a game sees.

**Prevention:** Make input an event list with master-clock timestamps in the movie format, even if the first consumer only supplies per-frame masks that are expanded to a timestamped event. Specify the device type per port in the profile. Prove with a diagnostic that reads the pad manually and via auto-read in the same frame.

**Phase:** Foundation (movie/input format), Host adapter phase (libfuturo fit proof). **Evidence:** Primary for behaviors; libfuturo points are hypotheses.

---

### Pitfall 15: Multiply/divide, interrupts and CPU quirks implemented from the datasheet

**What goes wrong:** Hardware multiply and divide have timing and overlap rules. NMI enable edge cases and the 65816 emulation-mode and wrapping rules are skipped.

- Starting a new multiply ($4203) or divide ($4206) while the previous is running can give wrong RDMPY/RDDIV; the SNESdev obscure thread also notes an unmodeled "writing $4203 twice too fast" erroneous result. Enabling NMI via NMITIMEN bit 7 while the RDNMI vblank flag is already set fires an NMI immediately. (SNESdev Errata, Emulator tests, Primary)
- 65816: switching index registers to 8-bit clears the high bytes; JMP (addr)/JMP [addr] read their pointer from bank 0 while JMP/JSR (addr,x) read from the program bank; MVN/MVP change DB. (SNESdev Errata)
- NMI enabled partway through vblank not triggering (Alien vs Predator, Pocky & Rocky); V-IRQ not triggering when enabled for the current scanline (RoboCop vs The Terminator); BRK/COP bugs break several games. (Tricky-to-emulate games, Secondary)

**Prevention:** Model multiplier/divider as busy-state machines with latencies. Give the CPU core instruction vectors plus original interrupt-edge diagnostics. **Phase:** Bus/CPU phase. **Evidence:** Primary / Secondary.

### Pitfall 16: Region and PAL treated as a flag rather than a timing profile

PAL line count 312, master clock 21.281370 MHz, different vblank lengths and long-line rules (SNESdev Timing) change everything downstream, including DMA budget per frame (NTSC 224: 6,123 bytes of vblank DMA versus PAL 224: 14,398). The header region byte is ambiguous (Pitfall 7). **Prevention:** make region part of the machine profile, with NTSC first, and an explicit refusal or "unsupported profile" for PAL content until PAL has its own diagnostics. **Phase:** Bus/Scheduler and Cartridge. **Evidence:** Primary.

### Pitfall 17: Floating point and host nondeterminism in "deterministic" core paths

Mode 7 transform, DSP gaussian interpolation/echo filter, and colour math are fixed-point on hardware (the multiplier and FIR rules above). Using floating point, host math libraries, threads (for example a parallel PPU renderer whose output depends on scheduling), hash-map iteration order, struct padding or uninitialized memory makes outputs differ across hosts and compilers, silently voiding the "deterministic core" claim. **Prevention:** integer-only core, no wall-clock, no host RNG, single logical thread of machine state, cross-compiler/cross-OS hash runs of the same movie in CI as a distinct fault class. Optional parallelism is allowed only if outputs are proven identical. **Phase:** Foundation (policy), CI. **Evidence:** Unverified as to specific SNES defects; the rule follows from Pitfalls 5, 6, 9 and EMULATOR-DNA.

### Pitfall 18: Copying a mature emulator's timing tables, quirks or code

`AGENTS.md` already prohibits copying other emulators' timing facts or chip implementations. The SNES-specific risk is licence contamination: bsnes/ares-family code is not under a licence that has been selected for this project (ares README shows an ISC badge; bsnes licensing was not confirmed this session; Mesen-S/Mesen2 not checked). **Prevention:** derive behavior from SNESdev-style documentation and original tests; if a source file is ever consulted, record it in the fixture/provenance ledger and do not transcribe. **Phase:** Foundation. **Evidence:** Primary (ares badge) / Unverified (others).

---

## Minor Pitfalls

- **Dot-count copy errors.** Copying "341 dots" from one wiki sentence while the breakdown gives 340 for a normal line (Pitfall 2). Prevention: derive from the clock table, assert in a test.
- **VRAM block-read off-by-one.** Forgetting the latch makes reads shifted by one and the first two values repeat. Prevention: diagnostic for dummy read.
- **Undocumented DMA patterns 5/6/7.** Implement as the documented duplicates (6 as 2, 7 as 3) and test.
- **DMA/HDMA channel register scratch use.** Unused channel registers can act as fast RAM on hardware, so a "clean" register model may differ.
- **Wrong sample-count assumptions in raw audio tests.** Assert counts against the clock ratio, not a rounded 32 kHz × frame time.
- **Savestate/rewind scope creep.** Savestates have no standard (SNESdev Save file formats), so a state format is a project-owned artifact; keep it separate from SRAM format and version it only when a consumer needs it.

---

## Technical Debt Patterns

| Shortcut | Immediate Benefit | Long-term Cost | When Acceptable |
|----------|-------------------|----------------|-----------------|
| Per-opcode cycle table instead of per-access bus cost | Fast CPU bring-up | Rewrite when MEMSEL, DMA timing, DRAM refresh and open bus arrive (P1, P3) | Only as a throwaway spike that is not kept on `main` |
| Per-scanline PPU draw with immediate register application | Quick pictures | Mid-scanline games fail; latch guesses accumulate (P5) | Acceptable if register writes are timestamped from day one and the profile lists the limitation |
| HLE of coprocessors to avoid firmware | No firmware handling | Not bit-accurate; timing lost; per-chip divergence (P12) | Acceptable for a named profile that says "HLE, timing not modeled"; never as the accuracy claim |
| Zero-init everything | Simple | Games that need non-zero state break; seeds undocumented (P6) | Never as the only mode |
| Region from header only | Easy | Wrong timing for ambiguous codes (P7, P16) | Never as the sole source |
| Vendoring convenient public test ROMs | Faster test coverage | Rights unknown, relicensing blocked (P11) | Only after a per-fixture rights decision |
| Float math in Mode 7 or DSP | Easy code | Cross-host drift, nondeterminism (P17) | Never in core |
| Bundling firmware or ROM in CI "just to test" | Convenient | Violates owner policy and Nintendo-enforcement risk (P12) | Never |

## Integration Gotchas

| Integration | Common Mistake | Correct Approach |
|-------------|----------------|------------------|
| libfuturo adapter (hypotheses, per `PROJECT.md`) | Assuming one content byte span, 32-bit button mask, fixed video formats and advance-start input cover SNES | Prove a small adapter against a concrete diagnostic and record the specific gap: multi-resource content (SGB: GB ROM + BIOS; firmware paths), per-port device types, variable frame size, timestamped input, SRAM export |
| Host audio | Pushing core samples to a device at the nominal 32 kHz and trusting the host clock | Resample outside the core; handle 32,000-32,160 Hz real range and drift; keep raw counts observable |
| Host save files | Writing only at exit | Host-owned flush policy and atomic write; core exposes dirty SRAM |
| External test ROM suites | Running "all ROMs in the index" as pass/fail | Per-ROM inventory with expected verdict, licence and evidence tier; incomplete suites reported as skipped, visibly |
| SingleStepTests 65816 | Treating a 100% pass as "SNES CPU accurate" | Use for core instruction semantics only; it assumes 16 MB single address space and makes no hardware claim |

## Performance Traps

| Trap | Symptoms | Prevention | When It Breaks |
|------|----------|------------|----------------|
| Cycle-by-cycle everything from day one | Slow tests and CI | Establish reference slow path plus optimized path with differential check, only after correctness (EMULATOR-DNA) | When CI runs many frames of many diagnostics |
| Dot-based PPU always on | Throughput drop with little visible gain | Selectable renderer; per-profile claim | Whole-game workloads and WASM |
| Low-level coprocessor emulation (DSP-n, ST018, SA-1) | Large CPU cost (accuracy cores need much more headroom than Snes9x-class cores per a 2026 summary of the bsnes docs, Unverified) | Defer; measure on identified equal workloads | When chips enter scope |
| Fine-grained event queue | Overhead per master clock | Prove ordering semantics first; optimize by batching measured idle spans | After a benchmark workload exists |

## Security Mistakes

| Mistake | Risk | Prevention |
|---------|------|------------|
| Trusting header sizes and offsets from untrusted ROMs | Out-of-bounds read/write in the loader or mapper (size fields round up; non-power-of-two images; checksum-based mapper choice) | Bounds-check every mapped access against actual byte span length; fuzz header parsing; refusal tests (P7) |
| Mapping SRAM sizes from header without cap | Large allocation or wraparound | Cap and validate; size mismatch is a refusal |
| Firmware/ROM paths provided by host | Path traversal or reading unrelated files | Core takes bytes, host resolves paths (consistent with core/host separation) |
| Committing firmware, commercial ROMs or saves | Rights and takedown exposure | Fixture ledger, secret/ROM scanning in the canonical local command |
| Accepting malformed coprocessor firmware | Crashes in LLE interpreters | Treat firmware as untrusted input; checksum identify and refuse mismatch |

## UX Pitfalls

| Pitfall | User Impact | Better Approach |
|---------|-------------|-----------------|
| Silent fallback when firmware is missing | Game boots with missing 3D or sound; user blames emulator | Explicit refusal naming the chip and required file identity, without distributing it |
| Aspect ratio/overscan/hires ignored | Distorted picture; hires text unreadable | Host decides scaling; core reports dimensions, interlace and overscan state per frame |
| One "compatible" label | Over-promises | Per-profile claim lists (hardware/region/chip/peripheral) |

## "Looks Done But Isn't" Checklist

- [ ] **CPU core:** Often missing per-access cycle cost, DRAM refresh, open-bus latch. Verify with a diagnostic that measures a timed loop across a refresh and a read of unmapped space.
- [ ] **DMA/HDMA:** Often missing zero-count, bank wrap, forbidden A-bus, mid-frame enable, HDMA flags. Verify each with a diagnostic and a negative control.
- [ ] **PPU:** Often missing register access windows, VRAM latch, INIDISP behavior, OAM address reset and per-line latches. Verify CPU-visible behavior separately from pixels.
- [ ] **Audio:** Often missing KON/KOFF delays, echo wrap and EDL timing, ENDX semantics. Verify with sample-level assertions, not listening.
- [ ] **Header detection:** Often missing copier header, non-power-of-two, ambiguous region, expanded header. Verify with generated fixtures and refusals.
- [ ] **Saves:** Often missing size mismatch handling and crash-safe flush. Verify write/power-cycle/read and wrong-size refusal.
- [ ] **Determinism:** Often missing seeded power-on state and hash-stable runs across compilers/hosts. Verify the same movie on two toolchains.
- [ ] **Fixtures:** Often missing a rights decision. Verify the ledger lists source, licence and redistribution decision for every fixture.
- [ ] **Claims:** Often missing the "not tested" list. Verify every claim names profile and evidence tier.

## Recovery Strategies

| Pitfall | Recovery Cost | Recovery Steps |
|---------|---------------|----------------|
| P1 Wrong scheduler model | HIGH | Introduce master-clock timeline behind the existing component APIs, port DMA/HDMA/IRQ first; keep the diagnostic suite as the regression safety net |
| P3 No open-bus model | MEDIUM | Change bus read signature to carry a driven mask; fix all call sites; add diagnostics |
| P5 PPU renderer not timestamped | HIGH | Buffer register writes with timestamps; re-render from buffered state |
| P6 Power-on state ad hoc | MEDIUM | Centralize init into profile-owned seeded initializer; re-record movies |
| P7 Mapper misdetected in released saves | MEDIUM | Version the save-to-content binding; provide a migration or refusal |
| P11 Unlicensed fixture committed | MEDIUM to HIGH | Remove from tip, assess history rewrite per owner decision; regenerate fixture from original source |
| P13 Name conflict | MEDIUM | Use neutral internal identifiers so rename touches docs and branding only |

## Pitfall-to-Phase Mapping

Phase names are placeholders pending the roadmap; the "area" labels are the intended groupings.

| Pitfall | Prevention Area | Verification |
|---------|-----------------|--------------|
| P1 Scheduler granularity | Bus/scheduler (first machine phase); research flag | ADR recorded; diagnostic for DMA starting after opcode fetch and refresh pause; per-access cost test |
| P2 Variable frame | Foundation output contract + PPU | Test of frame clock counts across short/long lines and interlace; self-describing video output |
| P3 Open bus | Bus API + PPU latches | Diagnostic ROM with documented cases; negative control |
| P4 DMA/HDMA | Bus/DMA phase; research flag for revisions | Edge-case diagnostics; profile lists unmodeled revision behaviors |
| P5 PPU model | PPU phase; research flag | Timestamped-register design review; CPU-visible PPU diagnostics; per-profile limitation list |
| P6 Power-on state | Foundation + each component | Pattern sweep lane; seed recorded in movies |
| P7 Header/mapper | Cartridge phase | Generated fixtures plus refusal tests |
| P8 Saves | Cartridge/save + host phases | Power-cycle and wrong-size tests |
| P9 Audio/DSP | SPC700/DSP phase | Sample-count assertions, quirk programs, silent/truncated negative controls |
| P10 False confidence | Foundation verification design | Requirements name evidence tier; "not tested" lists |
| P11 Fixture rights | Foundation policy; each fixture-adding phase | Fixture ledger in the canonical local command |
| P12 Coprocessors | Cartridge-boundary design early; chips later; per-chip research | Second-bus-master diagnostic before first chip; firmware identity refusal tests |
| P13 Naming/legal | Foundation (neutral identifiers) + Release gate | Owner clearance decision recorded before public release |
| P14 Input | Foundation movie format + host adapter | Manual versus auto-read diagnostic; libfuturo gap note |
| P15 Mult/div/interrupts | Bus/CPU phase | Busy-state and NMI-edge diagnostics |
| P16 Region | Bus/scheduler + cartridge | Region in profile; PAL refusal until diagnosed |
| P17 Float/host nondeterminism | Foundation + CI | Same-movie hash across two toolchains |
| P18 Copy contamination | Foundation provenance | Provenance ledger review at milestone close |

## Developments in the last ~12 months (checked 2026-11-09)

Nothing found that changes the recommendation. Specifically:

- **No new hardware-verified SNES test suite was found.** A search turned up only the SNESdev index (last edit 2023-01-18), TASVideos accuracy page (last edit 2014-10-27) and an undated nesdev forum self-report about an FPGA implementation that passes about eight ROMs that bsnes/higan fail (unconfirmed, undated). Treat hardware-verified oracles as scarce; plan on original diagnostics with cited documentation. (Secondary/Unverified)
- **No new transistor-level PPU publication found.** Near's 2020 article describes the aspiration (die scans at 50x to 100x, a PPU breakout board); searches found die-shot and tracing repositories (S-PPU1/S-PPU2 tracing noted as complete or simulated) but nothing dated 2025-2026. PPU sub-scanline latch behavior remains partly unknown. (Primary 2020; Secondary for repositories)
- **Active emulators are still shipping SNES-adjacent fixes:** ares v145 (2025-07-09), v147 (2025-12-23), v148 (reported 2026-05-30), a nightly with Super Multitap (listed as 2026-09-23 in the release title); Mesen 2.1.0 (May, year not displayed; ST018 support) and 2.1.1 (July); bsnes nightly 2026-05-23 with v115 the last numbered release. Release-note dates were read from summarised pages and should be rechecked before citing. These indicate where peripheral and chip work still moves, not a new hardware oracle. (Secondary)
- **Super ZSNES** (announced 2026-04-27 per Notebookcheck, "very early development", GPU enhancements, no licence stated): an enhancement-oriented project, not an accuracy reference. Do not use it as a baseline. (Secondary)
- **Legal landscape:** nothing new found for SNES specifically; the 2024 Nintendo v. Tropic Haze settlement remains the salient enforcement precedent. (Secondary)

## Items that most deserve requirement-level treatment and phase flags

1. Scheduler model ADR before PPU/DMA (P1): highest rewrite cost.
2. Timestamped register/input events as the common currency (P5, P14, P17).
3. Explicit seeded power-on state in the profile (P6).
4. Output contract with per-frame dimensions and clock counts (P2).
5. Fixture ledger plus own-built diagnostics (P11); every external ROM is a `blocking-human` rights item.
6. Coprocessors are out of the first profile; reserve a seam for a second bus master (P12).
7. Name/clearance decision stays open and the internal identifiers stay neutral (P13).

Research flags for later phases: bus/scheduler and DMA revision behavior (P1, P4), PPU mid-scanline and latches (P5), SPC/DSP quirk list conformance (P9), each coprocessor individually (P12), libfuturo SNES fit (P14, Integration Gotchas).

## Sources

All accessed 2026-11-09 unless noted. Confidence uses the GSD seam (single web fetch = LOW); items cross-checked across two pages are treated as MEDIUM.

- SNESdev wiki, Timing: https://snes.nesdev.org/wiki/Timing (MEDIUM, cross-checked against DMA/Errata)
- SNESdev wiki, DMA registers: https://snes.nesdev.org/wiki/DMA_registers (MEDIUM)
- SNESdev wiki, HDMA: https://snes.nesdev.org/wiki/HDMA (MEDIUM)
- SNESdev wiki, Errata: https://snes.nesdev.org/wiki/Errata (MEDIUM)
- SNESdev wiki, Open bus: https://snes.nesdev.org/wiki/Open_bus (LOW/MEDIUM, single page)
- SNESdev wiki, S-DSP registers: https://snes.nesdev.org/wiki/S-DSP_registers (MEDIUM, cross-checked with Errata)
- SNESdev wiki, ROM header: https://snes.nesdev.org/wiki/ROM_header (MEDIUM)
- SNESdev wiki, ROM file formats: https://snes.nesdev.org/wiki/ROM_file_formats (MEDIUM)
- SNESdev wiki, Memory map: https://snes.nesdev.org/wiki/Memory_map (MEDIUM)
- SNESdev wiki, Save file formats: https://snes.nesdev.org/wiki/Save_file_formats (LOW/MEDIUM)
- SNESdev wiki, Controller reading: https://snes.nesdev.org/wiki/Controller_reading (MEDIUM, cross-checked with Errata)
- SNESdev wiki, Reading and writing PPU memory: https://snes.nesdev.org/wiki/Reading_and_writing_PPU_memory (MEDIUM)
- SNESdev wiki, Tricky-to-emulate games (Mesen-S bug list, Secondary): https://snes.nesdev.org/wiki/Tricky-to-emulate_games
- SNESdev wiki, Emulator tests (last edit 2023-01-18): https://snes.nesdev.org/wiki/Emulator_tests
- SNESdev wiki, SuperFX (stub) and DSP-1: https://snes.nesdev.org/wiki/SuperFX, https://snes.nesdev.org/wiki/DSP-1
- Near (byuu), "Edge of Emulation", 2020-01-21: https://archive.ares-emu.net/near.sh/articles/emulation/edge-of-emulation.html (MEDIUM, primary author)
- byuu, "SNES Coprocessors: The Future Has Arrived", 2012-03-06: https://byuunews.blogspot.com/2012/03/snes-coprocessors-future-has-arrived.html (MEDIUM, dated)
- TASVideos SNES Accuracy Tests (last edit 2014-10-27): https://tasvideos.org/EmulatorResources/SNESAccuracyTests
- undisbeliever/snes-test-roms (Zlib): https://github.com/undisbeliever/snes-test-roms
- PeterLemon/SNES (no licence found): https://github.com/PeterLemon/SNES
- SingleStepTests/65816 (MIT): https://github.com/SingleStepTests/65816
- ares README (ISC badge) and releases: https://github.com/ares-emulator/ares, https://github.com/ares-emulator/ares/releases (dates from a summarised page, LOW)
- bsnes releases: https://github.com/bsnes-emu/bsnes/releases (LOW; no change notes visible)
- Mesen2 releases: https://github.com/SourMesen/Mesen2/releases (LOW; years not shown)
- libretro bsnes firmware names via search result (Secondary): https://docs.libretro.com/library/bsnes_balanced/ (fetch returned 404 this session; filenames and checksums taken from the search summary, recheck before relying on them)
- Super ZSNES announcement, Notebookcheck (2026-04-27, modified 2026-10-05): https://www.notebookcheck.net/From-the-ashes-ZSNES-developers-announce-new-Super-Nintendo-emulator-Super-ZSNES.1283467.0.html
- Nintendo v. Tropic Haze settlement coverage (2024-03-04): https://www.techspot.com/news/102128-yuzu-developer-pays-nintendo-24-million-settle-lawsuit.html, https://www.mondaq.com/unitedstates/copyright/1452704/ninten-dont-breaking-down-the-yuzu-emulator-lawsuit (Secondary)
- SUPER FRIENDS mark search snippets (Justia record returned 403; owner and classes unconfirmed): https://trademarks.justia.com/781/82/super-78182043.html, https://natlawreview.com/article/super-heroes-fall-super-villains-still-stand (Secondary/Unverified)
- Project inputs: `.planning/PROJECT.md`, `AGENTS.md`, `.planning/bootstrap/EMULATOR-DNA.md`, `.planning/bootstrap/PROJECT-SEED.md`

---
*Pitfalls research for: SNES / Super Famicom emulator (Superfriendo)*
*Researched: 2026-11-09*
