# ADR 0003: Scheduler and stall seam

## Status

Accepted 2026-11-10. Autonomous default (not an owner decision); its reversal cost rises after Phase 3. A Phase 3 amendment dated 2026-11-11 records the ROM-only LoROM scheduler path while retaining the Phase 2 evidence below. A Phase 64 amendment dated 2026-12-18 corrects the S0 event-DMA description to an incrementing transfer.

## Criterion

From D-11 and D-13 through D-17, COR-07, CPU-03 and ROADMAP SC5: give the CPU, future timing components and a second bus master one deterministic time contract. The decision must be testable in the same C core before a PPU, DMA engine or coprocessor exists, preserve the pure bus boundary in ADR 0002, and state what the tests do and do not prove.

## Evidence summary

- The master-clock costs and bus effect boundary follow [ANOMIE's SNES timing notes], fullsnes' “SNES Timings” and “CPU Clock Cycles”, and snes.nesdev.org “Timing” and “DMA registers”. ADR 0002 records their disagreement about `$4000-$41FF` and the selected 12-clock model.
- The scheduler model follows the component-local clocks and just-in-time synchronization described by near's “Cooperative Threading” and nesdev's “Catch-up”. ares is used as structural context only. No other emulator's timing values or API are adopted as evidence for this core.
- The machine tests use original 65C816 byte programs, an original deterministic probe device, an injected hold, field-wise serialized state, trace count/fold and SHA-256. The fixtures prove internal consistency and mutation sensitivity; they are not hardware captures or a hardware-accuracy claim.

## Decision

Use a hybrid scheduler: the CPU is the only free-running driver, and its quantum is instruction-atomic (one MVN/MVP byte iteration when those opcodes are implemented). Every access still passes through the bus boundary. Components with state catch up only at named synchronization points; counters and event conditions that are pure functions of the master clock are evaluated analytically.

The shipped default is `LAZY`. `EAGER_ACCESS` is a reference policy on the same core. The debug API may set the policy only before the first access. A single monotone hold delays the next bus-cycle start, so another master can use the seam without adding function pointers or a second machine implementation. The existing core run loop, WAI/STP behavior, probe and interrupt sampling hook are the Phase 2 slice of this contract.

## Rules

### Quantum and invariants

One CPU instruction is the scheduling quantum. MVN/MVP runs one byte iteration per quantum so an event or interrupt can be serviced between bytes; interrupt entry is a bounded CPU sequence. WAI advances in 6-clock idle cycles while no line wakes it. STP consumes no further bus cycles and moves the clock directly to the requested target. The CPU remains instruction-atomic: callers cannot return in the middle of an instruction.

The scheduler preserves four invariants: **I1**, master time never decreases; **I2**, at a quantum boundary each lazy component's clock is no later than the CPU clock; **I3**, an event due at or before an observation time has been serviced before that observation; **I4**, catch-up is associative, so `catch_up(a); catch_up(b)` has the same state as `catch_up(b)` for `a <= b`, and catching up to the current clock is a no-op. In Phase 2, I2-I4 are extension rules for components; the probe and equivalence tests exercise the catch-up boundary that exists now.

### Component rule

A component's `catch_up(t)` reads only its own state, analytic timeline functions, and timestamped history owned by other components with entries at or before `t`. It never reads another component's current mutable state. This keeps update order explicit and gives the equivalence harness a concrete hidden-coupling failure to detect.

### Sync points

`t_eff` means the access effect time in “Time and guard”. Phase tags say when the contract is hooked or implemented; `-` means no Phase 2 case is required for that row.

| Id | Trigger | Needs | Phase | Phase 2 cases |
|---|---|---|---|---|
| S01 | CPU access to `$2100-$213F` | Catch PPU up to `t_eff` before applying the access; timestamp writes and return driven bits with the proper PPU latch | P3 | - |
| S02 | `$2137`, `$213C/$213D`, `$213F` read; `$4201` bit 7 falls | Evaluate the exact beam dot analytically, including short/long lines and latch time `t_eff` | P3 | - |
| S03 | `$2140-$217F` APU access | Catch SMP/DSP up to `t_eff`; preserve the two one-way latch pairs and same-cycle read/write behavior | stub-P3 | - |
| S04 | `$4200` or `$4207-$420A` write | Re-arm IRQ/NMI events and apply the `$4200.7` NMI-line rule | P3 | `s0.status-peek, s0.interrupt-events, s0.interrupt-ties, guest-event-order` |
| S05 | `$4210/$4211` acknowledge or `$4212` read | Evaluate blanking and joypad-busy from beam position; re-arm acknowledged events | P3 | `s0.status-peek, s0.interrupt-events, s0.interrupt-ties` |
| S06 | `$4016/$4017` manual joypad or `$4218-$421F` read | Evaluate queued input at the access time; use the 12-clock port cost | P3 | - |
| S07 | `$4214-$4217` multiply/divide access | Track result-ready time and per-CPU-cycle progress | P3-P4 | - |
| S08 | `$420B` write | Arm DMA for the next access boundary and align it to the absolute 8-clock grid | P3 | - |
| S09 | DMA byte unit | Account for per-byte/channel overhead and service events between byte units; realign at completion | P3 | - |
| S10 | `$420C` write; HDMA init and per-line start | Re-arm the horizon; HDMA waits for the current CPU cycle, outranks DMA and may pause it | P6 | - |
| S11 | DRAM refresh window | Apply the 40-clock hold using absolute-clock modulo 8 and per-line phase | P3 | - |
| S12 | Auto-joypad window | Candidate start at V-Blank +384, publish at +4608, repeat once per candidate field | P3 | `s0.pad-auto, s0.pad-boundary` |
| S13 | Instruction interrupt sample | Sample timestamped IRQ/NMI lines at the prior instruction's final-cycle poll clock | hook-P2/P3 | `sched.poll-sample, s0.interrupt-events, s0.interrupt-ties, guest-event-order` |
| S14 | WAI or STP | WAI idles or wakes at the defined boundary; STP runs to target without bus cycles | P2/P3 | `sched.wai-idle, sched.wai-wake-i1, cpu.hand-wai-wake-i0, cpu.hand-stp-until-reset, sched.stp-halt, sched.hold-during-wai, s0.interrupt-events` |
| S15 | Line or frame boundary | Advance line/field/frame counters and settle renderers at the boundary | P3 | `s0.event-threshold, s0.frame-boundary, s0.frame-duration, s0.interrupt-events, s0.interrupt-ties` |
| S16 | End of advance or read API | Settle every state-carrying component to the final CPU clock | P2 | `sched.settle-end-of-run` |
| S17 | Every bus access | Update the data-bus latch inside the shared bus boundary; DMA/HDMA must use the same boundary | P2 | `bus.latch-owners, bus.pack-invariant` |
| S18 | Cartridge resource shared with another master | Catch the master up to `t_eff`, then apply the hold fixpoint | seam-P2 | `sched.stall-a, sched.stall-b, sched.stall-c, sched.inject-mid-instruction` |

The S01-S18 list is the implementation checklist. A Phase 3 device adds its own case at each implemented row; an unlisted point may run ahead only when it cannot affect an observation.

### Per-access cost

The bus boundary supplies the CPU-cycle cost; devices do not select it. The Phase 2 CPU and internal-cycle contract is:

| Access | Cost (master clocks) |
|---|---:|
| CPU internal or NOMEM cycle | 6 |
| `$00-$3F/$80-$BF:$0000-$1FFF` WRAM mirror | 8 |
| `$2000-$3FFF` | 6 |
| `$4000-$41FF` | 12 |
| `$4200-$5FFF` | 6 |
| `$6000-$7FFF` | 8 |
| `$00-$3F:$8000-$FFFF`, `$40-$7D`, `$7E-$7F` | 8 |
| `$80-$BF:$8000-$FFFF` or `$C0-$FF` | 6 with MEMSEL bit 0 set, otherwise 8 |
| DMA byte unit | 8 |

These values follow ANOMIE's “SNES timing” map and fullsnes' “CPU Clock Cycles”; snes.nesdev.org “Timing” and “DMA registers” are the cross-check. The sources disagree about `$4000-$41FF`: snes.nesdev.org lists 12 only for the two joypad ports, while ANOMIE and fullsnes support the whole window. The core keeps the 12-clock window from ADR 0002; unused addresses in that range remain untested. MEMSEL is bit 0 of `$420D`, effective on the next access. The independent speed oracle checks the implemented address/cost map.

### Time and guard

The core clock is an unsigned 64-bit count of master clocks since power-on. It is monotone; access counts and `phase0` are separate. `phase0` is an offset into a future beam function and is never added to `clock`. All clock differences are taken only after an unsigned ordering check. A target greater than `2^62` is refused before changing state. The clock uses the u64 range; every boundary checks that `start + cost` fits before changing state, leaving room for an instruction-atomic quantum to overshoot its target. Accounting additions are checked as part of the same preflight.

For an access beginning at `start` with cost `cost`, its effect time is `t_eff = start + cost` (D-10). `EFFECT_OFFSET` names the future profile parameter that can move a device effect inside this window. Phase 2 leaves it at the end of the access. Phase 3 calibrates it only when a device with effect timing that matters is present. Tests use absolute clocks when seed-independent and phase-relative assertions where phase affects the expectation.

### Sync policies and test-only stepping

`LAZY` (0) catches a component up at its named synchronization points and is the default. `EAGER_ACCESS` (1) additionally catches every component up after every bus access to the resulting clock. `EAGER_TICK` is deferred until Phase 3 needs a cycle-stepped component reference. `superfriendo_core_debug_set_sync_policy` is a test/debug API, not a facade option, and refuses changes after the first access.

The original probe device is mapped at `$00:5F00`, owns its clock, a 16-bit Galois LFSR and a divider, and catches up in periods of `divider * 8`. Reads at offsets 0 and 1 return the LFSR bytes; a write at offset 0 changes the divider. `sched.equiv-p1`, `sched.equiv-p2` and `sched.equiv-p3` run CPU-only, probe, and injected-stall programs under both policies and target chunks `{whole, 1, 7, 1364}` through clock 20,000. Each run must match serialized state, trace count/fold and SHA-256. The `sched-skip-pre-write-sync` mutant must be caught by P2. This proves consistency across the two implemented policies, not equivalence to physical hardware; PPU and SMP rows extend the same harness when those components exist.

### Hold and fixpoint

`hold_until` is monotone: `superfriendo_core_bus_hold` grows it only when the requested time is later than both the current clock and current hold. The owner changes only with a growing hold. A growing hold is refused unchanged if the resulting stall exceeds `UINT32_MAX` or if its deadline plus the maximum 12-clock access would exceed `UINT64_MAX`. A hold changes time only; it does not change an address, value or latch. Each access starts at `max(clock, hold_until)`, adds the representable difference to `stall_total`, performs its cycle and advances to `start + cost`. The master computes its own resume alignment before asking for a hold.

Phase 2 has one hold slot and a one-shot access-ordinal injector reachable through the debug API. The injector refuses lengths above `UINT32_MAX` or lengths that cannot leave room for a maximum access before `UINT64_MAX`. If a previously armed injection becomes out of range before it fires, the boundary sets the sticky `SUPERFRIENDO_FAULT_TIME_RANGE` and does not consume the injection or mutate access state; `superfriendo_core_sys_run` reports `SUPERFRIENDO_RUN_FAULT`. A future master may catch up or add a due event while the boundary is settling; the scheduler repeats the hold/event checks to a fixed point before allowing the access. This loop must have an explicit bound and fail closed if it cannot converge. Overlapping requests merge by maximum time, not by summing durations.

### Interrupt sampling

IRQ and NMI hooks store absolute assertion times. At an instruction boundary, the Phase 2 poll samples the previous instruction's final-cycle start. NMI wins over a simultaneously due IRQ; IRQ is pending only when the I value visible at that poll is clear. CLI, SEI, PLP, REP and SEP expose the I value from before their own execution, while RTI exposes its pulled I value. A due interrupt sets its pending bit and the next step performs entry before fetching the next opcode. The hand-derived Table 5-7 group 22a shape is 8 cycles native and 7 cycles emulation: a discarded opcode-fetch-shaped read, an internal cycle, native-only PBR push, PCH/PCL/P pushes, then VPB vector reads. Emulation pushes P with bit 4 clear; entry sets I, clears D and PBR, and selects native/emulation NMI or IRQ vectors. WAI wakes when either line is asserted at or before its idle-step start; an unmasked IRQ vectors, while a masked IRQ resumes at the following instruction without vectoring. STP remains halted until power_on begins reset.

These sampling, I-visibility and entry-shape details are explicit Phase 2 assumptions derived from the cited datasheet tables and scheduler rule; they have no independent Phase 2 hardware oracle. `sched.poll-sample`, `cpu.hand-nmi-entry-native`, `cpu.hand-nmi-entry-emulation`, `cpu.hand-irq-entry-native`, `cpu.hand-irq-entry-emulation`, `cpu.hand-cop-vectors`, `cpu.hand-nmi-beats-irq`, `cpu.hand-irq-masked`, `cpu.hand-rti-new-i`, `cpu.hand-wai-wake-i0`, `cpu.hand-stp-until-reset`, and `cpu.hand-mvn-interrupt-between` record those assumptions and their selected cases. `cpu.hand-mvn-x1-wrap` records the X-width index rule. S13 timing of real interrupt sources and DMA deferral remain Phase 3 work.

### Serialization

`superfriendo_core_sys_write_state` writes exactly `SUPERFRIENDO_SYS_STATE_BYTES` (131,296 bytes) field by field in little-endian order: 128 KiB WRAM, eight 64-bit time/phase fields, the 80-byte CPU state, and twenty 32-bit machine fields, including explicit padding. It does not copy struct padding. Compile-time assertions keep `sizeof(superfriendo_core_sys)` aligned for the flat-memory tail.

The trace ring, `trace_count`, `trace_mark`, sticky overflow flag and `trace_fold` are observations, not serialized machine state. `sync_policy` is also excluded because it selects a reference execution strategy, not a machine input. Equivalence compares trace count and fold separately from the serialized bytes and digest. State loading is deferred; no pointers, stacks or host resources enter machine state.

### Phase 3 ROM-only LoROM path (plan 03-04)

The S0 tracer keeps one CPU and one scheduler: cartridge reads and writes still cross the shared bus boundary, and `superfriendo_core_sys_run` still executes instruction-atomic quanta. In SNES mode, scheduler settlement delegates to the static `snes_settle_events` seam; this ROM-only slice has no scheduled cartridge events. The static read-effect and write seams preserve the existing access start and accounting rules, and later device slices can add behavior there without introducing callbacks or mutable globals.

The serialized state keeps the exact `SUPERFRIENDO_SYS_STATE_BYTES` legacy prefix. SNES mode requires `SUPERFRIENDO_SNES_STATE_BYTES` and appends the four-byte mode header plus the candidate's mutable beam, input, frame, PPU, DMA, and audio state. The first header byte records `snes_enabled`; its three reserved bytes are zero. The borrowed ROM pointer, byte length and content remain outside serialized mutable state in the envelope tail. `s0.view-state`, `s0.seed-regions`, `s0.mode-isolation`, and `s0.state-partitions` check the prefix, extension, initialization and equivalent-run boundaries alongside the power-on goldens.

### Phase 3 canonical S0 state (plan 03-13)

The legacy state is 131,296 bytes. Its 131,072-byte WRAM, eight 64-bit time/phase fields, 80-byte CPU state and twenty 32-bit machine fields are written field by field in little-endian order. The S0 extension is 181,652 bytes, for a total `SUPERFRIENDO_SNES_STATE_BYTES` of 312,948. It accounts for the 4-byte mode header, 12 beam/timer words, six event/frame clocks, 288 bytes of queued and captured input state, the 114,688-byte latest raw frame, 48 bytes of PPU registers, 65,536 bytes of VRAM, 512 bytes of CGRAM, 352 bytes of DMA channel registers, 32 bytes of per-channel remaining counts, 24 bytes of DMA control/reserved words, three 64-bit DMA timing/totals, and 48 bytes of silent-audio timing/count state. `s0.seed-regions` powers poisoned envelopes with the five existing seed inputs and checks every output/memory region is explicitly initialized; `s0.state-partitions` compares the whole serialized state at a common completed target across `LAZY` and `EAGER_ACCESS` and four target partitions, then checks guest report, progress, raw frame bytes, and audio counters independently.

The state block intentionally excludes the trace ring and its count/mark/fold/overflow observations, the debug `sync_policy`, the external flat-memory tail, and the envelope's ROM view pointer, length and immutable content. Trace count/fold are checked separately; `s0.mode-isolation` verifies bare, flat-tail and SNES envelope lengths and lifetimes. The ROM view is caller-owned configuration, not mutable machine state; the flat tail is a separate debug memory contract. No state-load contract is implied. These exact lengths and internal equality cases establish serialization and same-core consistency only; they do not qualify hardware accuracy.

### Provisional facade advance contract

The Phase 3 facade candidate is `superfriendo_advance(m, units, out)`: add `units` to the absolute target, run instruction-atomic quanta until the CPU clock reaches or passes it, then settle components to the resulting clock. Report actual progress from the clock; overshoot by one quantum is expected and is not an error. Splitting the same target interval into chunks must yield the same settled machine state.

For SNES profiles, the provisional per-call range is `1..2^22` master clocks; Phase 3 may lower it with a reason. Events and input use absolute master-clock timestamps. Before an advance, the driver queues every event with `at <= next target`. Phase 2 does not wire this candidate into the installed facade, choose frame-advance syntax, or confirm a hardware profile.

### Phase 3 S0 timing candidate

`docs/decisions/phase3-timing.md` and `profiles/s0-ntsc-lorom.profile` record a
complete pending NTSC/LoROM candidate. For this implementation only, the model
uses 1364 master clocks per line, 262 lines, 224 visible lines, and V-Blank at
line 224. The candidate output frame closes at the beam wrap from line 261 to
line 0; V-Blank is a separate event. No short line or field-length variation is
modeled until C3 evidence says otherwise. These values are deterministic model
choices, not additions to the evidence summary or hardware claims.

All device effects use the existing `t_eff = start + cost` point: settle events
at or before `t_eff`, then apply the bus effect. Absolute input events sort by
timestamp and insertion sequence; inputs at a capture timestamp are applied
before the capture. The candidate pad auto-read begins 384 master clocks after
line-224 V-Blank, snapshots one 16-bit standard-pad report atomically, remains
busy through `VBlank + 4608`, and publishes the report at that end edge. When
`$4200.0` is enabled at the V-Blank edge, the candidate repeats once at each
following line-224 edge in the 357,368-clock nominal field model.

This amends the earlier provisional S12 phrase “256-multiple rule.” The selected
per-field recurrence advances by `1364 × 262 = 357368` master clocks; hand
division gives `357368 = 1395 × 256 + 248`, so the two rules cannot both hold.
The bounded Nintendo manual material supports up to 16 automatically read
controller bits and describes approximate start/busy timing, but supplies no
exact recurrence or 256-clock phase rule. The old constraint is therefore
withdrawn as unsupported; the per-field recurrence is an engineering candidate,
not a sourced hardware fact or a G4 qualification.

For this candidate, host state is a 12-bit active-high mask in standard serial
wire order `B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R`. This matches the
Nintendo manual's bit string; its standard-controller signature occupies serial
bits 12–15 as `0000`, and serial bit 16 reports a connected controller as `1`.
Manual `$4016` reads shift the twelve buttons after a high-to-low strobe, return
four signature zeros, then the connected bit; later unused reads idle high by
model choice. High-strobe reads expose the current B bit. For auto registers,
the candidate maps host bits 0..7, in B,Y,Select,Start,Up,Down,Left,Right
order, to `$4219` D7..D0; host bits 8..11, A,X,L,R, map to `$4218` D7..D4.
The auto word is `$4219:$4218`, so host B is word bit 15, Right is bit 8,
R is bit 4, and `$4218` D3..D0 is the zero signature. This keeps the four
reserved zeros inside the 16-bit report distinct from SD16's attached-pad
status bit; later reads idle high only by model choice. `$4212` drives
busy bit 0, H-Blank bit 6 and V-Blank bit 7. `$4017` with nothing on the second
port drives bits 4-2 as 1 and bits 1-0 as 0, and bits 7-5 stay open bus (driven
since plan 80-03; SNESdev MMIO registers and anomie). The manual establishes the
named serial fields, signature, attached status, and auto-register bit
positions; exact strobe, scheduling, post-SD16 idle and driven-mask behavior
remain diagnostic-model assumptions.

The independent boundary oracle uses `S = VBlank + 384` and `E = VBlank + 4608`:
an event at `S-1` is visible, tied events at `S` are applied in insertion order
before capture, and `S+1` is too late; busy remains set at `E-1`, while an event
tied at `E` is applied before the captured result publishes and busy clears;
`E+1` affects only subsequent input state. The core cases assert these outcomes,
including two equal-time events and serialized pending events. The installed
runner's recording tests remain the separate evidence for facade delivery and
instruction-atomic lookahead/overshoot.
Reads of `$4210` and `$4211` return their set flag before clearing it. DMA keeps
the existing 8-clock byte accounting and event settlement between bytes. NMI,
IRQ, capture, acknowledgement and phase details remain model assumptions even
after the named original diagnostics pass; those tests show model consistency,
not an independent hardware match.

### Phase 3 interrupt integration (plan 03-08)

The mapped candidate supports `$4200`, `$4207-$420A`, and `$4210-$4212`. `$4200`
bit 4 enables the H timer IRQ and bit 5 the V timer IRQ (official development
manual, NMITIMEN). V-time compares use candidate line 224; H-time compares use
`HTIME * 4` master clocks. At a tied V-time compare with NMI enabled, both status
flags become pending at the same modeled boundary and the existing CPU sampler
gives NMI priority. A `$4210/$4211` read returns the sampled flag before
acknowledging it; a pure peek does not settle the device or change its status.
Repeating an enabled `$4200` write before V-Blank leaves the guest with one NMI
entry.

Four flag rules follow the documentation (Phase 80). They are model behaviour,
not tested against hardware:

- A `$4200` write that takes bit 7 from 0 to 1 while the RDNMI flag is set and no
  edge is pending schedules one NMI at the write's completion clock (SNESdev
  "MMIO registers" and fullsnes: the NMI follows bit 7 AND the flag). A rewrite
  with bit 7 already set, or a write after the flag was read, adds no edge.
- The RDNMI flag is cleared at the end of V-Blank (the wrap to line 0) as well as
  by reading `$4210` (development manual, RDNMI). A latched edge is not retracted.
- A `$4200` write leaving bits 4 and 5 both clear acknowledges the timer IRQ as a
  `$4211` read does: the flag and the asserted line are cleared (development
  manual, TIMEUP).
- `$4210` drives the flag in bit 7 and CPU version 2 in bits 3-0; bits 6-4 stay
  open bus (fullsnes and SNESdev).

The first of these replaces the earlier candidate rule that late enable
synthesizes no edge.

The cases `s0.interrupt-events` and `s0.interrupt-ties` pin the tie order and one
entry per source, and `s0.status-peek` pins the read-then-acknowledge order, the
late-enable rule and access effects immediately before, at, and after event
times. The installed consumer cases named `ports_*` pin the enable bits and the
four flag rules through the public facade. The generated original LoROM
diagnostic reads `$4212`, enters its real NMI and IRQ vectors, reads each
acknowledge register, and records handler counts plus NMI-before-IRQ order in
WRAM. The installed runner asserts those report fields and rejects an altered
event-order expectation. These checks establish consistency within this
deterministic model; the line-224 choice, four-clock H compare step, tie priority,
and the four flag rules have no independent hardware trace here. They do not
qualify SNES hardware accuracy.

### Phase 3 basic general DMA (plan 03-10)

A write to `$420B` records a pending request at the ordinary device effect
time, `t_eff = start + cost`. The scheduler begins it at the next safe
instruction boundary, with channel 0 as the highest priority. `$43x0-$43xA`
provide the eight basic channels; the implementation covers transfer modes
0-7, A-to-B/B-to-A direction, fixed/increment/decrement A addressing, and the
zero-count value of 65,536 bytes. HDMA, refresh fidelity, and unverified chip
edges remain out of scope.

Each DMA byte consists of one four-clock A-bus access and one four-clock
B-bus access through the common bus boundary. The DMA initiator owns those
records and does not recurse through the CPU hold/injector path. The CPU gets
one eight-clock wait charge per byte, plus any initial alignment gap. This
prevents double charging while keeping each side's accesses, masks, latches,
timestamps, and trace entries visible. `s0.dma-boundary` verifies that a
request at the supported `2^62` target is accepted and that a request beyond
it is refused before a transfer unit changes WRAM/VRAM, addresses, counts,
traces, or stall totals (apart from the sticky fault). A second coherent
near-`UINT64_MAX` case rejects the first byte before either half-access.

The scheduler preflights the whole selected transfer's time and accounting
before activation. Service remains byte-atomic and yields at a target or
completed frame, with the channel, pattern, and remaining count serialized for
resume. `s0.dma-transfer` checks the original guest bytes and modes;
`s0.dma-stall` checks CPU hold, resume, trace/cost accounting, and enabled
NMI/IRQ latches while the CPU is held. The source-built S0 guest adds a
6,144-byte fixed-source transfer before its first V-Blank, then uploads its
tile bytes and palette through DMA. Its guest-owned transcript at
`$7E:1F10-$7E:1F1E` records source, count, additive checksum, modeled byte
clocks, and completion; the guest validates the transcript and reads back
every uploaded VRAM tile byte before setting `ppu_tile_result` bit 0. The
public input fields retain their existing zero/unused meaning. A separate
CPU-written `C` tile and independent copied-pixel checks remain as an upload
oracle.

For the fixed `poweron-v1` seed used by the guest proof, line 224 is scheduled
at master clock 46,969 from `phase0=258,567`. The long transfer starts at
3,056 and ends at 52,208 in the observed run. NMI and IRQ status are both
latched during DMA; the scheduled event is observed after the whole byte at
46,976 while the CPU PC remains held. The public replay then checks one NMI,
one IRQ, NMI-first order, completion, and the raw pixels. These timestamps and
orders describe this candidate model and do not qualify hardware timing.

The original guest's interrupt handlers preserve A around status reads and
report writes. The first DMA integration run exposed why: when an interrupt
arrived between `LDA #1` and a report store, the handler's unpreserved A
replaced the completion marker. `PHA`/`PLA` around each handler makes the
completion record stable across the interrupt boundary.

The candidate's assumed SMP/master and DSP/SMP ratios and the rational silent
sample accumulator are recorded with units, epoch and hand calculations in the
timing decision. The BRR source-data sample rate cited there is not treated as
proof of the DSP output rate. `poweron-v1` stays unchanged; the profile maps its
existing phase stream to the beam and gives audio an independent epoch. These
candidate rules do not alter the Phase 2 CPU/vector cases, sync IDs, cost table
or acceptance boundary. G4 stays open and no profile-scoped claim is permitted.

### Rejected alternatives and revisit triggers

- **Lockstep as the product:** rejected as the default because per-access or per-master-clock work is unnecessary for the initial product path. `EAGER_ACCESS` retains a same-core reference mode.
- **libco-style cooperative threads:** rejected because stack-resident state makes deterministic snapshots and replay harder, adds platform assembly, and has no verified WebAssembly port.
- **Resumable micro-step CPU:** deferred, not ruled out. It can return between accesses and may be needed for a second driver that changes shared memory during an instruction; it would require a CPU execution rewrite.
- **Per-opcode cycle table with lazy PPU catch-up:** rejected because a fixed opcode total cannot describe MEMSEL, access-level holds, DMA or refresh timing inside an instruction.

Revisit the quantum if a coprocessor requires two drivers interleaved within one instruction, a Phase 3 diagnostic needs sub-access resolution the analytic model cannot provide, a component cannot satisfy I4, measured sync counts show a throughput cliff, or a native/WebAssembly digest divergence is traced to scheduling. Do not infer that any rejected approach is impossible; these are current defaults with explicit triggers.

### Phase 64 amendment (2026-12-18): the S0 event-DMA transfer is incrementing

The Phase 3 paragraph above is historical. The source-built S0 guest's 6,144-byte event transfer is an
incrementing transfer (control `$40`: mode 0, address-adjust bits 4-3 = `00`; bit 6 is set and is HDMA-indirect
only, so general DMA ignores it). It crosses the first V-Blank while the CPU is held and its A1T ends at `$1AFF`
(`$02FF + 6,144`). Separately, the `s0.dma-boundary` zero-count (65,536-byte) transfer returns A1T to `$FFFE`
because 65,536 increments wrap the 16-bit offset.

## Deviations

This ADR records autonomous defaults, not owner approval. Relative to the earlier scheduler research proposal, Phase 2 ships `EAGER_ACCESS` but defers `EAGER_TICK` until a real component needs it; keeps a 32-record observation ring with a full trace count/fold rather than treating the ring as the trace identity; and provides interrupt-line timestamps and a poll hook while deferring entry timing. The facade advance contract stays provisional until Phase 3 wires and tests a consumer. Each is bounded to missing components or a boundary not yet implemented; no hardware timing claim is added.

## Consequences

- Future PPU, SMP, DMA, refresh and HDMA code must document which sync rows it implements and add cases for those rows.
- The access boundary, monotone hold and component rule give later master code one place to account for time and expose ordering mistakes.
- The L0 checks demonstrate self-consistency and regression detection. They do not prove a named SNES region, cartridge or peripheral profile is accurate.
- The remaining risk is that the probe exercises only one original device and cannot prove every future component satisfies I4. Extend the equivalence tests and compare supported profiles against suitable diagnostics before making accuracy claims.

See [ADR 0002](0002-bus-contract.md) for the bus pack, latch ownership and per-access contract.
