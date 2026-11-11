# Phase 3: S0 Vertical Slice - Research

**Researched:** 2026-11-10  
**Domain:** C17 SNES machine integration, cartridge loading, event scheduling, deterministic outputs  
**Confidence:** MEDIUM

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions

#### First target — owner-selected scope
- **D-01:** The owner accepted the proposed first implementation target by replying
  `follow ur recs`: NTSC timing model, LoROM mapping, no enhancement chip or SRAM,
  one standard controller on port 1, initial 256×224 non-interlaced video, and
  explicitly labelled silent audio with correct sample counts. This selects the
  bounded initial target; it does not promise game compatibility or hardware accuracy.
- **D-02:** G4 remains open for the concrete tested profile record before any
  profile-scoped claim or Phase 3 exit. The accepted initial target does not
  silently confirm unresolved hardware revision stance, exact timing values,
  SMP/DSP ratio or power-on phase. Derive technical fields from primary evidence
  and diagnostics, then present the concrete record at that genuine boundary.
- **D-03:** Use original diagnostic content built from repository source. The silent
  slice executes no protected IPL; label its APU-port shortcut in output and claims.
  Full SPC700/DSP audio and the later IPL decision remain in their roadmap phases.

#### Evidence and inherited contracts
- **D-04:** Preserve the canonical C17/CMake implementation, host-free deterministic
  core, per-access bus accounting, driven-mask/latch ownership, seeded power-on
  discipline and same-core scheduler/stall seam established in Phase 2. Extend
  existing ADRs explicitly when integration needs a new rule; do not silently
  change the meaning of existing CPU/vector contracts or bless changed goldens.
- **D-05:** The original diagnostic needs a semantic guest PASS/FAIL assertion plus
  separate progress, raw video and raw audio observations. Hashes supplement those
  assertions. Include a genuinely failing diagnostic variant, loader refusal cases,
  two-instance isolation and same-input repeatability. Frames remain self-describing;
  fixed initial geometry does not permit a fixed frame-length assumption.
- **D-06:** Keep fixture provenance, identity records, exact inventories and meaningful
  negative controls. The pinned 65816 fixture's G3 approval is settled; other
  third-party fixtures still need separate approval. Optional external CPU ROMs
  are unnecessary for this slice. Keep the existing 14 core mutants plus the none
  control; do not remove controls or raise that cap silently as new tests are added.

#### Required security predecessor
- **D-07:** Fold the transferred facade debug-import guard into this phase BEFORE
  any facade expansion. Current facade/header exposes no debug hook, but the
  import checker accepts any defined core symbol. Add an explicit permissible-core
  import ratchet or debug-import rejection and a planted reference to a real defined
  debug hook that the old checker misses and the new checker rejects. Retain all
  existing host-import and section controls. Accountable implementation/verifier
  work is tracked in the pending todo and Phase 3 roadmap prerequisite.

#### Execution and engineering discretion
- **D-08:** Work on main sequentially as configured; no worktree or runtime switch.
  All automated apps/tests default to the background. Preserve the four-job cap
  and specific retry/resource limits. Approval includes required local tests,
  reviews, fixes and bounded retests; do not invent a new permission gate for each
  command or because a command takes time. An added readiness heuristic is advisory,
  not a substitute for the actual approved gate. Historical Phase 2 allowances are
  consumed and are not renewed by starting this phase.
- **D-09:** Reuse the current validated implementation and real consumer contracts;
  make the original headless diagnostic the tracer before expanding peripheral
  behavior. Resolve frame-boundary choice C3, input expansion C4, timing ratios and
  power-on phase autonomously through primary-source research and diagnostics as
  the roadmap directs. Numeric implementation details are not new owner questions
  unless they change scope, authority, risk, cost or a required boundary.

**Source:** copied verbatim from [03-CONTEXT.md](03-CONTEXT.md) `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:20-74]`.

### The agent's Discretion

Architecture/module seams, diagnostic generator/assembly method, internal API, narrow PPU, event ordering, bounded scheduling, refusal tokens, test decomposition and performance remedies are engineering decisions. Prefer a flat dependency tree and existing tools/original helpers. Do not install a toolchain or dependency, copy emulator code or promise a public ABI. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:76-83]`

### Deferred Ideas (OUT OF SCOPE)

Other regions/mappings, SRAM, enhancement chips, additional controllers and broader video modes are outside this target. Full audio, private-scenario qualification, hosted CI, public release, license/name clearance and sibling-repository changes remain gated in their roadmap phases. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:147-153]`
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| MAC-01 | “A LoROM cartridge with header detection loads; copier-header, non-power-of-two and ambiguous-region inputs are refused visibly, with generated fixtures and refusal tests” | Strict bounded loader, per-input refusal cases, generated original fixtures, and header metadata policy. |
| MAC-02 | “The machine runs a master-clock timeline with scanline, NMI, vblank and IRQ events and basic DMA, with a guest-independent frame boundary decided by a diagnostic” | Extend the existing same-core scheduler/bus hold seam; add timestamped device events and diagnostic-derived boundary. |
| MAC-03 | “A standard joypad on port 1 is readable by auto-poll and manual read, and a diagnostic records which input the latch captured” | Implement both read paths against timestamped events and assert the captured state at each path. |
| MAC-04 | “A minimal PPU produces a deterministic raw framebuffer sufficient to display an original diagnostic result” | A narrow guest-programmed background/render path and raw-frame observation; do not claim broader PPU behavior. |
| MAC-05 | “Audio output has the correct per-frame sample counts at the profile's SMP/DSP ratio; any APU port shortcut is labelled and backs no audio claim” | Derive and record ratio/phase before count assertions; emit labelled silence and test cumulative counts. |
| MAC-06 | “An original diagnostic ROM, built from in-repo source, reports its verdict through guest-visible state a headless runner can assert, without needing SRAM” | In-tree source/generator and fixture ledger; guest WRAM verdict checked semantically by the headless test. |
| COR-02 | “Two independent machine instances can run in the same process without sharing mutable state, demonstrated by a test” | Keep mutable CPU/device/output/input state instance-owned; interleave two instances in one process. |
| COR-03 | “Given the same profile, content and input recording, two fresh runs produce identical machine progress, raw video and raw audio” | Compare each observation stream separately and assert the guest verdict; hashes remain repeatability evidence. |
| COR-05 | “Each emitted frame is self-describing (dimensions, field/region, master clocks consumed) and no fixed frame-length constant is assumed” | Extend the video descriptor for region and actual elapsed clocks; measure frame boundary from diagnostics. |
| PRF-01 | “Maintainer can read a profile record naming hardware revision stance, region/timing, cartridge mapping, peripherals, IPL source, power-on RAM pattern and phase, and SMP/DSP clock ratio” | Produce the profile record with unresolved fields explicit; record IPL as not executed/deferred for this slice. |
| PRF-05 | “Maintainer confirms or amends the first hardware/region/cartridge/controller profile before any profile-scoped claim is made [GATE: first-profile]” | Preserve G4 as the owner-controlled exit and claim gate. |

**Source:** exact requirement values and descriptions quoted from [REQUIREMENTS.md](../../REQUIREMENTS.md) `[VERIFIED: .planning/REQUIREMENTS.md:29-41,54-59]`. The roadmap binds these eleven IDs to Phase 3 `[VERIFIED: .planning/ROADMAP.md:162-173]`.
</phase_requirements>

## Summary

Plan this as one vertical integration through the existing C17 machine: close the facade import guard first, then add cartridge ownership/loading, the SNES bus/device events, the diagnostic, and the per-frame observations around the canonical core. The project already has a host-free CPU/bus/scheduler, explicit read/write boundary, seeded power-on, and a same-core hold seam; extending those is the lowest-risk route. `[VERIFIED: c/core/sys.h:7-22,24-35; docs/adr/0002-bus-contract.md:21-27; docs/adr/0003-scheduler-and-stall-seam.md:19-33]`

The accepted first target fixes the scope but deliberately leaves several numbers unsettled. Nintendo’s developer manual documents useful high-level behavior for DMA, vblank/NMI, interrupts, controller auto-poll, and video modes; it does not by itself provide the exact event ordering, frame boundary, phase, or SMP/DSP ratio this project needs. Keep those as diagnostic decisions and include the resulting evidence in the concrete profile record before G4. `[CITED: https://floating.muncher.se/bot/manual/book1_text.pdf] [VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:20-33; .planning/ROADMAP.md:174-178]`

**Primary recommendation:** Build a source-generated LoROM diagnostic and headless semantic oracle first; drive bus, scheduler, PPU, DMA, input and silent audio from the canonical per-instance state and common bus; record all timing assumptions in ADR/profile artifacts; keep G4 blocking for hardware-profile claims and phase exit. `[ASSUMED]`

## Architectural Responsibility Map

This is an in-process C emulator, so the useful boundaries are host adapter, deterministic core, and verification consumer rather than web tiers. `[ASSUMED]`

| Capability | Primary Tier | Secondary Tier | Rationale |
|------------|-------------|----------------|-----------|
| Read content bytes, own ROM copy, validate allocation/lifecycle | Host adapter/facade | Headless runner | File access and allocation stay outside the host-free core; current facade already validates, copies, swaps content and preserves a session on refusal. `[VERIFIED: include/xkq/xkq.h:34-60; c/facade/facade.c:80-99]` |
| LoROM map, WRAM, CPU accesses and cartridge reads | Deterministic core | Host adapter supplies immutable content view | CPU-side mapping must use the same bus boundary; content lifetime/identity belongs to the host-owned loaded resource, not serialized machine state. `[VERIFIED: docs/adr/0002-bus-contract.md:21-27; docs/adr/0003-scheduler-and-stall-seam.md:104-108] [ASSUMED: content-view seam]` |
| Master-clock line/frame events, NMI/IRQ, DMA and CPU stalls | Deterministic core | Diagnostic observes events | Event effects must participate in canonical time and the existing hold/bus seam. `[VERIFIED: docs/adr/0003-scheduler-and-stall-seam.md:19-33,92-102]` |
| PPU register state, raw pixels, input latch, silent sample counts | Deterministic core | Facade/consumer copies outputs | Device state belongs to each machine; host output and presentation must not alter emulation. `[VERIFIED: AGENTS.md:31-34,66-69; .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:41-45]` |
| Guest verdict, progress, raw video/audio comparison | Headless verification consumer | Fixture generator | Assert semantic behavior separately from stream hashes and keep each stream independently observable. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:41-45; .planning/ROADMAP.md:169-173]` |
| Concrete profile confirmation | Owner gate | Profile record/maintainer | G4 requires confirmation before scoped claims or phase exit. `[VERIFIED: .planning/ROADMAP.md:173-177]` |

## Standard Stack

### Core

| Library/tool | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| C | C17 | Canonical deterministic machine implementation | The project has committed to C17; CMake explicitly sets the language standard. “`set(CMAKE_C_STANDARD 17)`”, “`set(CMAKE_C_STANDARD_REQUIRED ON)`”, “`set(CMAKE_C_EXTENSIONS OFF)`”. `[VERIFIED: CMakeLists.txt:6-8]` |
| CMake | Minimum 3.25 | Build core, facade, diagnostic generator and existing host tests | Existing project build is CMake-based and requires at least 3.25. “`cmake_minimum_required(VERSION 3.25)`”. `[VERIFIED: CMakeLists.txt:3-8]` |
| Project-owned test/check scripts | Existing | Core cases, inventory, negative controls and canonical validation | Phase 2 established `scripts/check.sh`, `checks/inventory.tsv`, and a project-owned core harness. `[VERIFIED: .planning/phases/02-65c816-cpu-and-bus-contract/02-VALIDATION.md:17-23]` |

### Supporting

| Tool/pattern | Version | Purpose | When to Use |
|---------|---------|---------|-------------|
| Existing compiler and a narrow original-content generator | Local compiler observed as Apple Clang 21.0.0; no 65816 assembler was found on PATH | Generate build-only original diagnostic bytes from readable in-repo source | Use only if a tiny purpose-specific emitter remains understandable; do not install an assembler or build a general-purpose assembler. `[VERIFIED: local environment probe] [ASSUMED: generator shape]` |
| Existing SHA-256/helper and fixture ledger | In-repo | Bind generated content and observation artifacts to source/build identity | Identity helps detect drift; it is not rights evidence. `[VERIFIED: AGENTS.md:43-49; .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:46-50]` |

**Installation:** none. No external package, runtime, ROM, firmware, or toolchain installation is recommended for this phase. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:76-83]`

## Project Constraints (from AGENTS.md)

- Keep deterministic machine behavior separate from host files, clocks, controller discovery/mapping, audio devices, windowing and presentation; shape the consumer boundary around the headless runner. `[VERIFIED: AGENTS.md:31-34]`
- Prefer one canonical core with adapters; add a dependency only when its lifetime, platform, license and supply-chain costs are justified by concrete value. `[VERIFIED: AGENTS.md:35-42]`
- Use original diagnostic content with explicit provenance, identity and suitable rights. Never add commercial ROMs, private saves, credentials or protected firmware; a hash is not permission. `[VERIFIED: AGENTS.md:43-46]`
- Scope accuracy/compatibility statements to tested hardware/region/cartridge/peripheral profiles and evidence; green tests, another emulator, or a repeatable hash alone do not prove hardware accuracy. `[VERIFIED: AGENTS.md:47-49]`
- Keep checks offline where possible, with meaningful negative controls, separate progress/raw video/raw audio observations, and the existing four-job cap for this phase. `[VERIFIED: AGENTS.md:61-69; .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:62-67]`
- Run automated apps and tests in the background by default. `[VERIFIED: AGENTS.md:3-10]`
- Complete the imported facade debug-import guard before expanding the facade: the current checker accepts any defined `xkq_core_*` symbol, so add an allowlist or explicit debug-symbol rejection plus a planted-reference control while preserving existing host-import and section controls. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:52-59; checks/facade-imports.sh:144-162]`
- Do not promise public ABI stability or add a dependency/toolchain in this phase. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:76-83]`

## Architecture Patterns

### System Architecture Diagram

```mermaid
flowchart LR
  A[Build-only original diagnostic source] --> B[Generated LoROM bytes + provenance]
  C[Host runner: bytes + timed input] --> D[Facade validates and owns content]
  B --> D
  D --> E[Canonical per-instance machine state]
  E --> F[CPU accesses through common bus]
  F --> G[Master-clock scheduler and due events]
  G --> H[PPU / vblank / NMI / IRQ]
  G --> I[DMA transfer and CPU hold]
  G --> J[Joypad auto/manual latch]
  G --> K[Silent sample-count accumulator]
  F --> L[Guest WRAM verdict]
  H --> M[Raw frame + self-description]
  J --> L
  K --> N[Raw silent audio + sample count]
  L --> O[Headless semantic PASS/FAIL assertion]
  M --> P[Separate progress/video/audio observations]
  N --> P
  O --> P
```

The flow is a recommended decomposition, not a claim that these components already exist. Keep event ordering explicit at synchronization points and preserve one machine implementation. `[ASSUMED]`

### Recommended Project Structure

Prefer the existing unity core and test layout, adding focused include fragments and source-owned checks where possible. `c/core/sys.c` is documented as the machine’s unity root, with `.inc` parts included from it; `tests/core` has a project-owned host-test target and the checker forbids recompiling core sources there. `[VERIFIED: c/core/sys.h:16-18; tests/core/CMakeLists.txt:1-9; checks/core-tests.sh:9-18]`

```text
c/core/                 # canonical machine, bus, device/event fragments
c/facade/               # content ownership, refusal/lifecycle and output copies
include/xkq/             # experimental consumer contract (no public ABI promise)
fixtures/                # ledger entry and readable original diagnostic source/spec
scripts/                 # build-only diagnostic generator and focused checks
tests/core/              # white-box behavior cases linked to shipped core
checks/                  # required rows, controls and exact case inventory
docs/adr/                # bus/scheduler amendments and derived timing decisions
```

The tree is a planning suggestion, not a verified future path allocation. `[ASSUMED]`

### Pattern 1: Content ownership and refusal

**What:** Validate the caller’s byte span before allocation; copy into per-machine owned storage; switch content only after validation/allocation/copy succeeds; preserve the previous active session if loading fails. Keep ROM bytes out of the serialized mutable core state and give the core a read-only access path whose lifetime is tied to the owning machine. `[VERIFIED: include/xkq/xkq.h:34-60; c/facade/facade.c:80-99; docs/adr/0003-scheduler-and-stall-seam.md:104-108] [ASSUMED: new ROM view API]`

**When to use:** Every ROM load and reload. Strictly accept the in-scope mapping and reject malformed, copier-wrapped, non-power-of-two, SRAM/chip-bearing or region-ambiguous content visibly; these are this loader’s scope rules, not claims about physical hardware. Nintendo’s manual documents header registration data and checksum handling for non-power-of-two physical capacities, so refusing those images is a project input policy. `[CITED: https://floating.muncher.se/bot/manual/book1_text.pdf] [ASSUMED: refusal policy implementation]`

**Implementation notes:** Parse with checked bounds/arithmetic; decide how unambiguous header candidates and region fields are identified; use stable refusal IDs; test allocation failure and verify refused loads preserve state. Do not infer actual console region solely from a cartridge’s destination metadata. `[CITED: https://floating.muncher.se/bot/manual/book1_text.pdf] [ASSUMED: parser policy]`

The existing L0 generator writes build-time bytes from readable in-repository source and does not commit those bytes. Reuse that source/spec/identity pattern for the LoROM diagnostic, but keep the 65816 emitter small and purpose-specific; no assembler was available in the probed environment. `[VERIFIED: scripts/gen-l0.sh:1-16] [VERIFIED: local environment probe] [ASSUMED: narrow generator choice]`

### Pattern 2: Reuse the bus/scheduler seam

**What:** Route CPU, DMA and device register accesses through the canonical bus, keeping cycle accounting and latch ownership in the shared boundary. Use named component synchronization points, timestamped event history and the existing monotone hold path for DMA stalls. `[VERIFIED: docs/adr/0002-bus-contract.md:21-27; docs/adr/0003-scheduler-and-stall-seam.md:19-33,92-102]`

**When to use:** CPU accesses to cartridge/PPU/APU registers, DMA reads/writes, and NMI/IRQ/vblank edges. Nintendo documents DMA across A/B buses, CPU suspension while DMA runs, vblank/NMI relationships, and IRQ timers; the manual supports those high-level behaviors but not every cycle-ordering detail required by the new implementation. Derive ordering using original diagnostics and record it in ADRs. `[CITED: https://floating.muncher.se/bot/manual/book1_text.pdf] [ASSUMED: exact event ordering]`

**Implementation notes:** Retain instruction-atomic CPU execution and settle due events before observations. Add explicit integration cases for simultaneous NMI/IRQ edges, vblank acknowledge, a register access at an event boundary, and DMA interruption/stall behavior. Do not copy community timing tables as project truth. `[VERIFIED: docs/adr/0003-scheduler-and-stall-seam.md:25-33,98-102] [ASSUMED: phase test cases]`

### Pattern 3: Derive frame/audio output from elapsed machine time

**What:** Make a diagnostic select a guest-independent frame boundary; record start/end master clocks and calculate each frame’s consumed clocks from the run itself. Give every descriptor dimensions, field, region and actual elapsed clocks; do not use a single assumed frame length. `[VERIFIED: .planning/ROADMAP.md:169-173; .planning/REQUIREMENTS.md:41]`

For silent audio, track a cumulative rational sample phase against elapsed master clocks, and report each frame’s sample-count delta. Do not compute counts from a rounded “samples per frame” constant: variable line/frame timing and phase can otherwise accumulate drift. Ratio and epoch remain profile decisions until diagnostic evidence exists. `[ASSUMED]`

```text
on frame completion:
    frame_end = current_master_clock
    clocks_consumed = frame_end - frame_start
    sample_total = rational_samples_elapsed(frame_end, profile_ratio, sample_epoch)
    frame_samples = sample_total - previous_sample_total
    emit raw frame descriptor and this frame's silent sample block
```

This is pseudocode only; `profile_ratio`, phase/epoch, frame-boundary rule and overflow-safe rational arithmetic must be derived and recorded before it becomes an implementation contract. `[ASSUMED]` Nintendo’s manual states a 32 kHz sound-sample rate but the material reviewed here did not provide a project-usable main-clock conversion ratio/phase; treat that gap as open rather than as a verified incompatibility. `[CITED: https://floating.muncher.se/bot/manual/book1_text.pdf] [ASSUMED: unresolved ratio/phase]`

### Pattern 4: Keep observations semantic and separate

The machine must report the guest-visible verdict through WRAM, while the headless consumer separately records progress, raw video bytes and raw audio samples. Require a deliberately failing diagnostic variant; compare two fresh runs across each stream independently; interleave two instances; include missing/wrong/shifted input or impossible-verdict controls. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:41-50; .planning/ROADMAP.md:169-173]`

For the PPU, implement only enough guest-programmed output to display the original diagnostic result, preferably a single low-resolution background path without OBJ, scroll, interlace, broad modes or host-side PASS overlay. This is a bounded engineering recommendation, not validated PPU accuracy. `[ASSUMED]`

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|------------|-------------|-----|
| Machine timing | A second scheduler, CPU loop, or device-local clock | Existing canonical core, bus and scheduler/stall ADR seams | One bus owner for time keeps DMA and CPU observations coherent. `[VERIFIED: docs/adr/0002-bus-contract.md:21-27; docs/adr/0003-scheduler-and-stall-seam.md:19-33]` |
| Content state | A mutable global ROM pointer or ROM bytes inside the serialized core block | Per-machine owned immutable content plus a documented read-only core view | ADR states pointers and host resources are not machine state; separate content identity from state serialization. `[VERIFIED: docs/adr/0003-scheduler-and-stall-seam.md:104-108] [ASSUMED: new ROM view]` |
| Diagnostic ROM tooling | A general assembler or new dependency for one original test program | A small generator driven by readable in-repo source and exact identity/rights ledger | Existing generated-content pattern avoids binary-only test assets and new toolchain cost. `[VERIFIED: scripts/gen-l0.sh:1-16; AGENTS.md:39-46] [ASSUMED: narrow emitter]` |
| Audio in the silent slice | A speculative SPC700/DSP implementation, fake non-silent samples, or rounded per-frame count | Labelled silence and a measured, cumulative sample-count phase | This is enough for MAC-05’s count observation and preserves the later audio subsystem scope. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:31-33; .planning/REQUIREMENTS.md:58]` |
| Pixel output | A host-generated status overlay or a broad PPU built before the guest diagnostic needs it | A small guest-programmed raw PPU path | The frame should show guest state and expose raw machine output; broader video is deferred. `[VERIFIED: .planning/ROADMAP.md:169-173; .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:147-153] [ASSUMED: rendering path]` |

**Key insight:** The integration risk is order and ownership across CPU, events, bus, output and per-instance resources. Keeping these inside one canonical machine and validating them with a guest diagnostic avoids parallel rules and misleading hashes. `[VERIFIED: docs/adr/0002-bus-contract.md:21-27; docs/adr/0003-scheduler-and-stall-seam.md:19-33] [ASSUMED: synthesis]`

## Common Pitfalls

### Pitfall 1: Treating the accepted target as a qualified hardware profile

**What goes wrong:** A code comment or claim implies one confirmed console revision/timing/phase/ratio before G4.  
**Why it happens:** NTSC and LoROM were accepted as scope labels, while the precise record remains open.  
**How to avoid:** Record assumptions and diagnostic results; present the complete profile record at G4; keep claims diagnostic-only before confirmation. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:20-33; .planning/ROADMAP.md:173-178]`  
**Warning signs:** Any compatibility/accuracy claim names only “NTSC” or a ROM hash rather than tested hardware and evidence. `[VERIFIED: AGENTS.md:47-49]`

### Pitfall 2: Free-running device time or DMA-only memory accesses

**What goes wrong:** CPU and PPU see different event order, latches diverge, or DMA happens without stalling the CPU.  
**Why it happens:** A second scheduler or direct memory path bypasses the canonical bus.  
**How to avoid:** Use explicit sync points, common bus read/write paths, event-boundary cases, and the existing hold fixpoint. Do not assume timing solely from the CPU vector suite. `[VERIFIED: docs/adr/0002-bus-contract.md:21-27; docs/adr/0003-scheduler-and-stall-seam.md:19-33,92-102]`

### Pitfall 3: Storing host pointers or external resources in serializable state

**What goes wrong:** State hashes depend on addresses, two instances alias content, or a saved state cannot be rebound consistently.  
**Why it happens:** ROM allocation/lifetime is mixed into emulated device state.  
**How to avoid:** Keep owned content per facade instance, keep pointer/resource metadata out of core serialization, bind run identity to content/profile, and test concurrent-in-process interleaving. `[VERIFIED: c/facade/facade.c:16-20,80-99; docs/adr/0003-scheduler-and-stall-seam.md:104-108] [ASSUMED: SNES content binding]`

### Pitfall 4: Fixed frame counts mask variable time or fractional audio drift

**What goes wrong:** Descriptor says a constant duration even when the diagnostic crosses a different beam boundary, or audio counts drift after repeated frames.  
**How to avoid:** Compute per-frame master-clock delta and cumulative rational sample delta. Use the chosen diagnostic and record ratio/phase, instead of importing emulator constants. `[VERIFIED: .planning/REQUIREMENTS.md:41,58; .planning/ROADMAP.md:171-177] [ASSUMED: sample algorithm]`

### Pitfall 5: Expanding the facade before closing its import boundary

**What goes wrong:** A future facade can import an internal debug entry while the current check reports it as valid.  
**How to avoid:** Make the transferred allowlist/debug rejection and planted real-debug-symbol control a predecessor of facade expansion; retain host-import and section controls. `[VERIFIED: checks/facade-imports.sh:144-162; .planning/todos/pending/2026-11-11-reject-facade-debug-hook-imports.md:14-24]`

## Code Examples

The existing access pattern is one shared bus boundary that owns time and holds; component sync points are explicit. Extend the ADR before implementation freezes exact ordering. `[VERIFIED: docs/adr/0002-bus-contract.md:21-27; docs/adr/0003-scheduler-and-stall-seam.md:19-33]`

```text
before an observable bus/device result:
    effective_time = canonical_bus_access_start(address, cycle_kind)
    catch_up_due_components(effective_time)
    apply/register_read_or_write_through_canonical_bus()
    service_events_due_before_next_observation()
```

The operations above illustrate a boundary; exact ordering for a coincident write/event, DMA start, and interrupt sample is an open diagnostic decision, not an established hardware fact. `[ASSUMED]`

## State of the Art

| Old/current foundation | Phase 3 extension | Impact |
|------------------------|-------------------|--------|
| CPU/bus model without SNES devices | Add devices as lazy components at named sync points and through the existing hold seam | Preserve CPU/vector behavior while adding line/frame events. `[VERIFIED: docs/adr/0003-scheduler-and-stall-seam.md:19-33,41-58]` |
| Facade’s experimental toy content profile and copy/refusal lifecycle | Add bounded LoROM validation/content identity and the machine consumer contract | Keep current allocation/refusal semantics and tests; no public ABI stability promise. `[VERIFIED: include/xkq/xkq.h:34-60,98-100; c/facade/facade.c:80-99]` |
| Video descriptor contains no region member | Add region or equivalent metadata and actual master clocks consumed for SNES frames | Current descriptor lists dimensions, format, stride, field, reserved and time; Phase 3 requires field/region/clocks. `[VERIFIED: include/xkq/xkq.h:132-140; .planning/REQUIREMENTS.md:41]` |
| Existing power-on phase is explicitly a model, not a profile | Derive and record profile power-on phase and seed/pattern stance with a diagnostic | Do not re-use the existing phase modulus as SNES truth; existing VRAM/APU device phase are unmodelled. `[VERIFIED: docs/power-on.md:49-51,79-85; docs/power-on.tsv:16-23]` |

**Deprecated/outdated:** No external emulator implementation or timing constants are promoted to this project’s current standard. SNESdev/Anomie reverse-engineering pages can point to diagnostic questions, but are secondary community evidence and must not override the original-content tests/profile record. `[CITED: https://snes.nesdev.org/wiki/Timing] [CITED: https://github.com/gilligan/snesdev/blob/master/docs/timing.txt]`

## Environment Availability

| Dependency | Required By | Available | Version | Fallback |
|------------|------------|-----------|---------|----------|
| C compiler | Core, test harness, optional original content generator | ✓ | Apple Clang 21.0.0 observed | — |
| CMake | Project build | ✓ | 4.4.3 observed; project minimum is 3.25 | — |
| 65816 assembler | Optional diagnostic source build approach | ✗ found on PATH | — | Prefer a narrow source generator using the already-present compiler; do not install a toolchain. `[VERIFIED: local environment probe] [ASSUMED: fallback]` |
| External package/service | None identified for this scope | — | — | None required. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:76-83]` |

`Step 2.6`: the only optional dependency probed was an assembler; the selected project/toolchain and build already exist locally. No external installs are needed. `[VERIFIED: CMakeLists.txt:3-8; local environment probe]`

## Validation Architecture

Validation is enabled: “`"nyquist_validation": true`”. `[VERIFIED: .planning/config.json:22-28]`

### Test Framework

| Property | Value |
|----------|-------|
| Framework | Project-owned C17 core harness plus shell inventory/control checks; no external test framework. `[VERIFIED: .planning/phases/02-65c816-cpu-and-bus-contract/02-VALIDATION.md:17-23; tests/core/CMakeLists.txt:1-9]` |
| Config file | `tests/core/CMakeLists.txt`, `checks/inventory.tsv`, `checks/core-tests.expected`. `[VERIFIED: tests/core/CMakeLists.txt:1-9; .planning/phases/02-65c816-cpu-and-bus-contract/02-VALIDATION.md:19-23]` |
| Quick run command | Add a focused Phase 3 row in `checks/inventory.tsv`; its command should run the diagnostic, assert semantic verdict/metadata, and exercise its negative control. The new row ID is a planning task, not yet present. `[ASSUMED]` |
| Full required command | `CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash scripts/check.sh --lane required --require-clean`. `[VERIFIED: .planning/phases/02-65c816-cpu-and-bus-contract/02-VALIDATION.md:19-23]` |
| Scheduled command | `/bin/bash scripts/check.sh --lane scheduled`; retain existing scheduled CPU-vector evidence where core CPU behavior changes. `[VERIFIED: .planning/phases/02-65c816-cpu-and-bus-contract/02-VALIDATION.md:21-23]` |

### Phase Requirements → Test Map

| Req ID | Behavior | Test Type | Automated Command | File Exists? |
|-------------|----------|-----------|-------------------|-------------|
| MAC-01 | Accept supported LoROM; visibly refuse generated copier-header, non-power-of-two and ambiguous/unsupported images; failed reload preserves active session | Unit + integration | New focused loader check + control | ❌ Wave 0 row/fixtures |
| MAC-02 | Scanline/frame/NMI/vblank/IRQ; DMA via bus and CPU hold; diagnostic chooses frame boundary | Unit + integration | New focused timeline/diagnostic check + event-order control | ❌ Wave 0 cases |
| MAC-03 | Manual and automatic joypad reads capture expected timestamped states | Integration | New diagnostic input recording check + shifted/wrong-input control | ❌ Wave 0 case |
| MAC-04 | Guest-programmed result appears in deterministic raw framebuffer | Integration | New raw-frame/guest-verdict check + failing diagnostic control | ❌ Wave 0 case |
| MAC-05 | Silent output has exact cumulative per-frame sample counts for recorded profile ratio/phase | Unit + integration | New audio-count check + missing/truncated/count control | ❌ Wave 0 case |
| MAC-06 | Original source-built diagnostic reports PASS/FAIL via guest WRAM, without SRAM | Integration | New source-build/headless diagnostic check, good and failing variants | ❌ Wave 0 generator/row |
| COR-02 | Interleaved machine instances do not share mutable state or outputs | Unit + integration | Add core case and same-process consumer check | ❌ Wave 0 case |
| COR-03 | Two fresh runs with same profile/content/recording match progress, raw video and raw audio | Integration | New deterministic replay check | ❌ Wave 0 row |
| COR-05 | Frame descriptor contains dimensions/field/region/actual clocks; no fixed duration | Unit + integration | New descriptor/frame-boundary check + variable-boundary control | ❌ Wave 0 case |
| PRF-01 | Profile record lists all required fields and unresolved values plainly | Documentation/claim check | Add profile-record structure/check to canonical gate | ❌ Wave 0 artifact/check |
| PRF-05 | Owner confirms/amends record before profile claims and Phase 3 exit | Blocking-human gate | G4 review evidence; no automation substitutes | ❌ Gate remains open |

Test rows and command names above are recommendations; do not invent literal case IDs before they are registered. The current harness compares its actual case list against a checked-in exact inventory and rejects missing/skipped/unlisted cases, so any added case requires explicit inventory updates. `[VERIFIED: checks/core-tests.sh:1-18; .planning/phases/02-65c816-cpu-and-bus-contract/02-VALIDATION.md:19-23]`

### Sampling Rate

- **Per task:** Run the focused check for the changed subsystem and its meaningful negative control; keep automated execution in the background and parallelism at the authorized four-job cap. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:62-67]`
- **Per wave:** Run focused rows for touched loader/core/facade/diagnostic paths, then the required lane at integration points. `[ASSUMED]`
- **Phase gate:** Required clean-tree lane green, all Phase 3 generated fixture and claim artifacts reconciled, and G4 profile confirmation before any profile-scoped claim or phase exit. `[VERIFIED: .planning/phases/02-65c816-cpu-and-bus-contract/02-VALIDATION.md:19-23; .planning/ROADMAP.md:173-177]`

### Wave 0 Gaps

- [ ] Add source/spec and reproducible build-only generator for original diagnostic bytes, with exact fixture identity/provenance; do not commit ROM bytes if build-time generation suffices. `[ASSUMED]`
- [ ] Add loader success/refusal/allocation-failure coverage and a failed-load-preserves-session control. `[ASSUMED]`
- [ ] Register core cases for bus mapping, event order, DMA holds, PPU register/read semantics, input capture, audio count phase and frame metadata. Keep the existing 14-mutant-plus-none cap and use targeted semantic controls rather than adding mutants. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:46-50] [ASSUMED: test decomposition]`
- [ ] Add integrated diagnostic good/failing variants, separate output comparisons, two-instance interleaving and replay negative controls. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:41-50]`
- [ ] Complete facade debug-import guard and planted real-symbol control before facade expansion. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:52-59]`
- [ ] Extend the scheduler ADR and profile record with diagnostic-derived C3/C4, frame/event ordering, ratio, power-on phase and hardware revision stance; preserve G4. `[VERIFIED: .planning/ROADMAP.md:173-178]`

## Security Domain

Security enforcement is enabled at level 1: “`"security_enforcement": true`”, “`"security_asvs_level": 1`”. `[VERIFIED: .planning/config.json:50-52]`

### Applicable ASVS Categories

| ASVS 5.0 category | Applies | Standard control |
|-------------------|---------|------------------|
| V2 Validation and Business Logic | Yes | Parse untrusted cartridge metadata with explicit bounds, allowlisted supported mapping, checked arithmetic, and visible refusal; generated malformed inputs exercise the rejection path. `[CITED: https://github.com/OWASP/ASVS/blob/master/5.0/docs_en/OWASP_Application_Security_Verification_Standard_5.0.0_en.json] [ASSUMED: control mapping]` |
| V5 File Handling | Yes | Treat ROM bytes as untrusted file content, enforce size/format limits before allocation, own copies per instance, and verify failed loads preserve the prior machine. `[CITED: https://github.com/OWASP/ASVS/blob/master/5.0/docs_en/OWASP_Application_Security_Verification_Standard_5.0.0_en.json] [ASSUMED: control mapping]` |
| Authentication/session/access control | No | This phase introduces no network identity or account/session model; do not add auth machinery to a local emulator core. `[ASSUMED]` |
| Cryptography | Narrowly applicable | Reuse the existing digest helper for identity; a content hash identifies bytes but does not certify rights or trust. Do not invent encryption or security guarantees. `[VERIFIED: AGENTS.md:43-49]` |

### Known Threat Patterns

| Pattern | STRIDE | Mitigation |
|---------|--------|------------|
| Truncated/oversized/malformed cartridge input | Tampering / Denial of Service | Bounds-first parsing, overflow checks, maximum accepted size, refusal before mutating active state. `[ASSUMED]` |
| Facade import of core debug function | Elevation of privilege / Information disclosure | Complete the required explicit import ratchet and planted-symbol control before expanding facade. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:52-59]` |
| Shared mutable content, buffers, input or device state across instances | Information disclosure / Tampering | Per-instance ownership and deterministic interleaving isolation test. `[VERIFIED: .planning/REQUIREMENTS.md:38-39] [ASSUMED: implementation controls]` |
| Hash-only success signal | Repudiation / Tampering | Assert guest WRAM verdict and semantic input/event behavior alongside independent progress/video/audio observations. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:41-45]` |

## Assumptions Log

| # | Claim | Section | Risk if Wrong |
|---|-------|---------|---------------|
| A1 | A narrow source generator can emit a small original LoROM diagnostic with existing C tools and no assembler installation. | Standard Stack / Architecture | Generator may be brittle; phase plan should constrain scope or use another already-available method. |
| A2 | Per-instance facade-owned immutable ROM bytes can be presented to the core without placing pointers in serialized machine state. | Architecture | Wrong ownership/lifetime can break replays or instance isolation; define/review before implementation. |
| A3 | A small guest-programmed background path is sufficient to render readable PASS/FAIL text for the 256×224 target. | Pattern 4 | May need a slightly broader narrow PPU contract; do not implement generic video prematurely. |
| A4 | Cumulative rational sample accounting is the right implementation shape after ratio and epoch are measured. | Pattern 3 | Overflow/edge behavior could make counts incorrect; use profile-recorded ratio and focused boundary tests. |
| A5 | Current Nintendo manual coverage is sufficient for high-level DMA/controller/interrupt research, but not exact machine-cycle ordering. | Summary / Patterns | If primary evidence is insufficient, keep claims narrow and rely on original authored diagnostics, not another emulator. |
| A6 | “No assembler found on PATH” reflects this machine’s observed environment only; a phase worker may discover a different preinstalled tool. | Environment | Avoid an unnecessary tool install or an incorrect assumption about the worker environment. |

## Open Questions (RESOLVED)

All six planning questions have a settled, execution-owned decision route below; none remains an unassigned research prerequisite to accepting the plans. RESOLVED means the implementation policy, accountable tasks and closure criteria are fixed. It does **not** mean numeric calibration, diagnostic tests, hardware measurements or G4 have passed. Those evidence states remain pending execution per D-09; G4 remains owner-only per D-02. Cited primary-source facts, derived model choices and eventual diagnostic observations must remain separate in the timing/profile records.

1. **RESOLVED — C3 frame boundary.** Candidate policy: compare v-wrap and vblank-start as guest-independent beam boundaries using the same original diagnostic; choose one explicit deterministic rule and define the initial partial-frame interval. Planning ownership is 03-02.1 for sourced candidates/assumptions and 03-07.1/2 for the actual beam/descriptor decision. Closure requires loop/WAI/STP guest-independent completion, threshold-minus/equal/plus and applicable variable-duration tests, actual elapsed-clock metadata, and a recorded C3 rationale in docs/decisions/phase3-timing.md. A source-supported beam fact remains distinct from a chosen model boundary; diagnostic consistency is not hardware truth. Candidate values and tests are pending, with the resulting record reviewed at G4 in 03-15.2.

2. **RESOLVED — Interrupt/event/DMA ordering.** Candidate policy: preserve the existing canonical per-access effect-time, interrupt-sampling and hold contracts unless a documented SNES model amendment is required; specify one stable coincident-event order rather than infer it from host scheduling. 03-02.1 records source facts and assumptions; 03-07.1 establishes timeline ties, 03-08.1/2 establishes vblank/NMI/IRQ enable/read/acknowledge and guest handler observations, and 03-10.1/2 establishes bounded DMA hold/service/frame ordering. Closure requires independently authored before/at/after and acknowledge/peek tests, guest event reports, shared-bus accounting/stall evidence and amended ADR case links. The existing ADR is a repository model contract, not measured SNES edge evidence; all new tests are pending and hardware revision/edge limitations remain explicit in the G4 packet.

3. **RESOLVED — SMP/DSP ratio and initial phase.** Candidate policy: use an explicit rational master-to-SMP-to-DSP relationship and separate SNES beam/audio epoch; the manual's nominal 32 kHz alone must not be represented as an exact conversion or measured phase. 03-02.1 performs the bounded primary-source derivation and names any remaining numerical choice as a deterministic model assumption; 03-12.1/2 implements and independently checks cumulative rational counts, fractional carry, actual partial/variable frame intervals and arithmetic limits. Closure requires authored exact-integer expected counts, observed silent byte lengths/labels and the ratio/numerator/denominator/epoch evidence in the profile/timing record, completed by 03-14.2. No number or measurement is asserted here; calibration/tests remain pending. Existing poweron-v1 streams remain unchanged, protected IPL is not executed, and G4 in 03-15.2 reviews the explicit model assumptions without implying DSP/audio accuracy.

4. **RESOLVED — Minimum guest result/PPU path.** The interface choice is a versioned fixed WRAM report copied through xkq_read_report, with the guest's own result rendered by a narrow mode-0 BG1 tile/palette/VRAM path using original glyphs. 03-03.1/03-04.1 owns the original genuine PASS/FAIL program and report, 03-05.1/03-06.1 owns public headless semantic observation, and 03-09.1/2 owns guest PPU uploads and independent raw-pixel assertions. Closure requires a real good guest and deliberately failing guest to produce their respective WRAM reports and distinct correct raw glyphs, including independent video-only failure controls and exact fixture provenance. This is a selected engineering design within D-01/D-05, not a claim of broad PPU coverage; implementation/test evidence is pending and its limits remain in the G4 record.

5. **RESOLVED — C4 timestamp-to-capture rule.** The selected representation is absolute master-clock input events governed by the S0 profile, with distinct manual serial and auto-poll capture state; retain the strict bounded queue and explicit atomic-overshoot delivery contract. 03-02.1/03-06.1/2 owns candidate tie/lookahead documentation and public recording delivery; 03-11.1/2 owns final capture/busy order and guest-observed results. Closure requires one-clock-before/equal/after capture tests, manual bit order/trailing reads, auto-poll busy edges, both captured report values and non-vacuous missing/wrong/shifted-input controls, with final C4 examples recorded by 03-14.2. The manual's high-level auto-poll description is a source fact; exact capture order/phase is an explicitly tested model rule, not fabricated hardware observation. Tests remain pending and the final profile is subject to G4.

6. **RESOLVED — Concrete G4 profile fields and authority.** The record schema and policy are fixed: hardware revision stance/model limitations; region/timing and C3/C4; LoROM/no chip/no SRAM; one port-1 standard pad; 256x224 noninterlaced geometry; IPL not executed/later gate; preserved seeded RAM policy and separate beam/audio phase; exact rational SMP/DSP/sample relationship with fact/assumption/evidence status. 03-02.1 creates the complete owner-unconfirmed candidate, 03-14.2/3 fills tested fields and the clean required-lane/evidence packet, and 03-15.1/2 presents the concrete recommendation and actual blocking-human owner decision. Closure of engineering readiness requires s0-profile --ready and the complete current-run evidence; closure of G4 additionally requires the actual owner reply bound to that exact tested record and post-reply --confirmed. Both execution evidence and owner confirmation are pending. Initial target delegation is not G4, and no scoped claim or Phase 3 exit is authorized before it. `[VERIFIED: .planning/phases/03-s0-vertical-slice/03-CONTEXT.md:20-33; .planning/ROADMAP.md:173-177]`

## Sources

### Primary / authoritative

- Nintendo, *SNES Development Manual Book I* (original document hosted by a third-party mirror) — header registration, checksum examples, high-level CPU/DMA/PPU/vblank/IRQ/joypad/audio behavior. https://floating.muncher.se/bot/manual/book1_text.pdf `[CITED]`
- Western Design Center, W65C816S datasheet — CPU contract/startup background; not used as SNES bus-timing evidence. https://www.westerndesigncenter.com/wdc/documentation/w65c816s.pdf `[CITED]`
- OWASP ASVS 5.0.0 official release and standard JSON — current input-validation and file-handling categories. https://github.com/OWASP/ASVS/releases/tag/v5.0.0 and https://github.com/OWASP/ASVS/blob/master/5.0/docs_en/OWASP_Application_Security_Verification_Standard_5.0.0_en.json `[CITED]`

### Secondary leads only

- SNESdev wiki timing page — community reverse-engineering reference; no timing constants from it are treated as confirmed project facts. https://snes.nesdev.org/wiki/Timing `[CITED]`
- Anomie timing notes — community reconstruction lead only; the project’s diagnostics and recorded sources determine its own values. https://github.com/gilligan/snesdev/blob/master/docs/timing.txt `[CITED]`

### Repository evidence

- `.planning/phases/03-s0-vertical-slice/03-CONTEXT.md`, `.planning/REQUIREMENTS.md`, `.planning/ROADMAP.md`, `.planning/STATE.md`, `.planning/bootstrap/EMULATOR-DNA.md`, and `docs/decisions/phase3-initial-target-proposal.md` — scope, gates, design choices and prior project constraints. `[VERIFIED: opened this session]`
- `c/core/sys.h`, `c/core/sys.c`, `c/core/bus.inc`, `c/core/sched.inc`, `c/core/power_on.inc`, `c/facade/facade.c`, `include/xkq/xkq.h`, `docs/adr/0002-bus-contract.md`, `docs/adr/0003-scheduler-and-stall-seam.md`, `tests/core/`, `checks/`, `scripts/gen-l0.sh`, and the pending facade import todo — implementation seams, test framework, ownership and required security predecessor. `[VERIFIED: opened this session]`

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH — C17/CMake and project-owned validation are settled and source-checked.
- Architecture: MEDIUM — existing CPU/bus/scheduler contracts are clear; the new ROM-view, PPU and runner seams need a Phase 3 decision.
- Hardware/timing: LOW-to-MEDIUM — primary manual supports high-level behavior, but project-specific frame/order/ratio/phase remain unresolved diagnostics.
- Pitfalls/security: MEDIUM — repository controls and ASVS file/input risks are clear; the exact new controls belong in the phase plan.

**Research date:** 2026-11-10  
**Valid until:** 2026-12-10 for stable architecture/source; recheck tool availability and external documentation if the phase starts later.
