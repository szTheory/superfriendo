# ADR 0002: Bus contract of the machine core

## Status

Accepted 2026-11-10. Autonomous default (not an owner decision); its reversal cost rises after Phase 3, when the first device and the first scheduler consumer depend on the pack, the latch owners and the boundary. It is written after the bus (plan 02-01, `c/core/bus.inc`, `c/core/sys.h`) and before any PPU or DMA code reads it. The decisions it records are D-04 and D-06 to D-12 of the Phase 2 context; the deviations from their literal text are listed under Deviations. A Phase 3 amendment dated 2026-11-11 records the first opt-in ROM-only LoROM path below; the Phase 2 evidence remains historical.

## Criterion

From D-07 to D-12 and requirement COR-06: the bus is the single place where time advances and where a byte reaches the CPU. A reader must be able to predict, from this text alone, the byte, the driven mask, the latch it came from, the master clocks the access cost and the state it changed. The contract must be testable without a PPU, a cartridge or a scheduler, must keep the shipped object free of imports, mutable globals and function pointers (the purity rows), and must leave room for the Phase 3 devices without changing the pack.

## Evidence summary

- Speed classes: the Anomie memory map as reproduced on wiki.superfamicom.org (fast 6, slow 8, extra-slow 12 master clocks) and fullsnes v1.6 ("SNES Memory Map/Control", the same classes in MHz: 3.58, 2.68, 1.78). Internal cycles cost 6 (snes.nesdev.org Timing).
- Open bus: snes.nesdev.org Open bus and MMIO registers pages and fullsnes ("PPU1/PPU2 Open Bus", "Open Bus for DMA"): reads may drive all, some or none of the eight bits, writes drive all eight, undriven bits keep the last value on the data bus, the PPU1 and PPU2 output latches are separate from the CPU latch, and a PPU write does not touch an output latch.
- Source disagreements, recorded and not hidden. (1) snes.nesdev.org Timing lists extra-slow only for the two joypad ports and 6 for most MMIO; the memory map and fullsnes make the whole `$4000-$41FF` window extra-slow. Two sources agree, so the window costs 12 here; the unused part of it is listed as not tested. (2) wiki.superfamicom.org says "bit 1 of `$420D`"; the nesdev MMIO page and fullsnes say bit 0. Bit 0 is used. (3) The size of the latch decay (about two frames, per-bit refresh, cartridge-dependent) is not modelled; its description is summarised in the latch rules below.
- Vector data (02-RESEARCH.md, "Verified vector facts" 1): the emulation-mode read-modify-write dummy cycle (`---wemxl`: WR and MLB set, no VDA, VPA or VPB) carries a value and is a real write (WDC datasheet note 17). This is the fact behind the NOMEM rule below.
- The unmapped-read table `tests/bus/unmapped.expect` is hand-derived from these tables before any run; the white-box cases in `tests/core/core_tests.c` pin every rule on this page; the mutants listed under Consequences prove that those cases fail when the rule is broken.

## Decision

The core has one fixed-size state block (`superfriendo_core_sys`, caller-provided, all-zero is a valid state) and one entry-point family, `superfriendo_core_bus_*`, declared in `c/core/sys.h`. Nothing in `include/superfriendo/superfriendo.h` or the facade refers to it. Rules are in the next section; the facts that need a reason are:

- The bus owns the clock. Time advances only inside the boundary (D-10), never in a device or in the CPU.
- Cost is a pure function of the address, MEMSEL and the kind of cycle, never of the device behind the address (D-09).
- A read returns one packed word, so a device that drives only some bits cannot be mistaken for one that drives all (D-07).
- The four latches are separate fields with separate owners, so a Phase 3 device can load exactly one of them (D-08).
- A hold is the one time-only primitive through which refresh, DMA and a coprocessor will delay the CPU later (D-11, CPU-03 primitive).

## Rules

### The pack and its invariant (D-07)

`superfriendo_core_bus_read` returns one `uint32_t`:

| Bits | Field |
|------|-------|
| 7:0 | the byte the CPU sees: `(device & driven)` OR `(latch[src] & ~driven)` |
| 15:8 | the driven mask: 1 = the addressed device drove that bit |
| 18:16 | `src`: the latch that supplied the undriven bits (0 CPU, 1 PPU1, 2 PPU2, 3 zero, 4 ones, 5 CPU internal bus, reserved; 6 and 7 are reserved and read as 0) |
| 19 | NOMEM: no device was accessed |
| 31:20 | zero |

The device layer returns `value | driven << 8`. A row with no device drives nothing (driven 0), which is the fail-closed default: a device that drives all eight bits must say so. The invariant is asserted by `core-tests` on every read: every bus read in `tests/core` goes through the checking helper `rd()`, which captures the four latches before the read and checks, on the returned pack, that the undriven bits equal the undriven bits of the selected latch and that bits 31:20 are clear (the rule `coretest.unchecked-read` refuses a direct call elsewhere; the case `bus.checked-read-fires` proves the helper reports a bad pack).

### The four latch owners and their rules (D-08)

`latch_cpu`, `latch_ppu1`, `latch_ppu2` and `latch_cpuint` are separate fields. `latch_cpuint` is reserved for the 5A22 internal read bus that the registers in `$4016-$437F` may use; the core never writes it in Phase 2.

- A read sets `latch_cpu` to the merged byte. A write sets `latch_cpu` to the written byte.
- An idle or NOMEM cycle changes no latch. This is recorded as an assumption (lead decision, not measured on hardware here).
- CPU activity never writes a PPU latch. Which register loads which PPU latch, and the refresh of those latches, is Phase 3 content.
- No latch decays. The best-known behaviour is about two frames with each bit refreshed independently when it is driven, and a cartridge may hold or force undriven bits; none of that is modelled, and the driven mask is exactly the information a later per-bit decay would need.
- A debug setter (`superfriendo_core_debug_set_latch`) preloads a latch by owner id 0..3 (cpu, ppu1, ppu2, cpuint); tests use it with the pure merge `superfriendo_core_bus_merge`.

### The region table (D-09)

A const parallel-array table in `bus.inc` (positional columns: offset low and high, cost, device, latch source, `phase3` marker). Bank classes: SYS = banks `$00-$3F` and `$80-$BF`, CART-LOW = `$40-$7D`, WRAM = `$7E-$7F`, CART-HIGH = `$C0-$FF`.

| Row | Banks | Offsets | Cost (master clocks) | Device in Phase 2 |
|-----|-------|---------|----------------------|-------------------|
| 1 | SYS | `$0000-$1FFF` | 8 | low-RAM mirror of WRAM |
| 2 | SYS | `$2000-$20FF` | 6 | none |
| 3 | SYS | `$2100-$21FF` | 6 | none (phase3: PPU registers) |
| 4 | SYS | `$2200-$3FFF` | 6 | none |
| 5 | SYS | `$4000-$41FF` | 12 | none (phase3: joypad ports) |
| 6 | SYS | `$4200-$43FF` | 6 | the `$420D` write only (phase3: the rest) |
| 7 | SYS | `$4400-$5FFF` | 6 | none |
| 8 | SYS | `$6000-$7FFF` | 8 | none |
| 9 | SYS | `$8000-$FFFF` | 8 in banks `$00-$3F`; in banks `$80-$BF` 6 if MEMSEL bit 0 is set, else 8 | none |
| 10 | CART-LOW | `$0000-$FFFF` | 8 | none |
| 11 | WRAM | `$0000-$FFFF` | 8 | WRAM (128 KiB in the state block) |
| 12 | CART-HIGH | `$0000-$FFFF` | 6 if MEMSEL bit 0 is set, else 8 | none |

Sources are listed under Evidence summary. Rows marked phase3 carry an asserted cost and a placeholder driven mask (open bus); the claims name them as not tested. The `$4000-$41FF` window is taken as extra-slow (12) for its whole width; the part of it that no register uses is not tested, because the sources disagree there. MEMSEL is bit 0 of the `$420D` write only; the new value takes effect from the next access, and the cost of the write itself comes from the value before it. A read of `$420D` is open bus (undriven), so the CPU latch shows.

The pure function `superfriendo_core_bus_cost` is checked by `bus.speed-oracle` against an independent if/else predicate for every bank, every page, both ends of the page, both MEMSEL values and the kinds of cycle (262,144 address points per MEMSEL value).

### Phase 3 ROM-only LoROM path (plan 03-04)

The table above records the Phase 2 map: cartridge rows were then open bus. Plan 03-04 adds an opt-in SNES mode for the generated S0 diagnostic through `superfriendo_core_snes`, without changing the legacy `superfriendo_core_sys` or flat-tail path. The immutable, caller-owned `superfriendo_core_rom_view` is at the envelope tail, after the state block. A state-only bus call reads that view only when `snes_enabled` is set by a successful `superfriendo_core_snes_power_on`.

The accepted input is a power-of-two image from 32 KiB through 4 MiB, without a 512-byte copier prefix. The loader bounds-checks before reading the header at `$00:7FC0`, rejects two plausible LoROM candidates at `$00:7FC0` and `$00:FFC0`, and requires a reset vector of at least `$8000`, a nontrivial complementary checksum pair, and a declared size matching the actual image length. It accepts only ROM-only, no-SRAM LoROM headers. Destination metadata values 0 and 1 are the input's NTSC-compatible policy; they do not identify the console's hardware region or establish accuracy. Unsupported mappings, ambiguous metadata and malformed headers return stable refusal IDs before changing the envelope.

In this mode, `$00-$3F` and `$80-$BF` map ROM at `$8000-$FFFF`; `$40-$7D` and `$C0-$FF` map their full 64 KiB banks; `$7E-$7F` remain WRAM. The file offset uses the bank's low seven bits and address's low 15 bits, mirrored by the validated power-of-two image size. ROM is immutable: writes are ignored after the shared bus boundary accounts for the access. Reads use the same cost, latch and trace path as other accesses; unimplemented windows remain open bus. The generated PASS/FAIL guests and mapping tests exercise this model. These checks establish deterministic core behavior for this input contract, not hardware compatibility.

### Phase 55 amendment (2026-12-16): two-part mirroring and the copier strip

The Phase 3 paragraph above is historical. Phase 55 (SIZE-01..05) widens the accepted input: an image from 32 KiB through the unchanged 4 MiB cap is accepted when its size, after stripping a 512-byte copier prefix detected by `(size & 0x7FFF) == 0x200`, is a power of two or the sum of exactly two distinct powers of two. A size needing three or more powers refuses `snes.size-unsupported-shape`; over-cap refuses `snes.size-over-cap` before the strip. The declared ROM-size field is compared against the next power of two of the stripped content length, not exact equality.

The file offset is no longer `index & (content_bytes - 1)`. `snes_map_offset` implements the documented two-part rule: the larger power-of-two block occupies the low addresses and the smaller block repeats to the next power of two (for a 3 MiB image, index `0x100000``-``0x1FFFFF` reads the smaller 1 MiB block, not an alias of the low block). The validator, the bus and the generated size fixtures share the one rule; reads beyond the source remain open bus. Copier-prefixed images are mapped through the stripped view, and the descriptor records `source_bytes` (stripped content) and `mapped_bytes` (next power of two). The checks establish deterministic model behaviour for this input contract, not hardware compatibility.

### The NOMEM rule as clarified

A cycle is NOMEM (pack bit 19, cost 6, no device access, latch unchanged) if and only if none of VDA, VPA and VPB is set and the cycle is not a write. A cycle with WR set performs its store. The reason: in emulation mode the modify cycle of a read-modify-write instruction is a write with only WR and MLB set (for example the second write of `ASL dp`, vector `06.e` test 1, 112 such cycles in the 3,060-test sample, WDC datasheet note 17), so a rule that looks only at the three address pins would drop a real write. For example, a write with only WR and MLB at `$00:1234` in flat mode stores the byte, costs 8 and sets the CPU latch. The rule holds in flat mode and in the SNES map. A NOMEM read returns the CPU latch with driven 0 and source CPU.

### Flat mode (D-04)

A test-only mode for the CPU vector runner. The caller allocates `sizeof(superfriendo_core_sys)` plus 16 MiB and enables it through `superfriendo_core_debug_set_flat`, which refuses a tail argument below 16 MiB and any call after the first bus access (the core cannot check the allocation: it is a caller promise). Memory is the tail directly after the struct (`sizeof(superfriendo_core_sys) % 16 == 0` keeps it aligned); every read drives all eight bits; an access costs 8 and an internal cycle costs 6; the address is masked to 24 bits. Flat mode is not a second bus: it is a branch inside the same functions, so the shipped object contains it and the debug API is the only way to reach it.

### The boundary algorithm (D-10)

For every read, write and idle cycle, the boundary first preflights the complete operation, including any due debug injection. It checks that `start + cost` is within the supported clock range, that `stall` fits the trace's 32-bit field, and that the accounting and trace counters can advance. Only then does it apply `stall_total += stall`, perform the access or idle, set `clock = start + cost`, increment `accesses`, update the latch and append the trace record. `t_eff = start + cost`; an `EFFECT_OFFSET` parameter that moves the effective time inside a cycle is a Phase 3 calibration and does not exist yet.

`superfriendo_core_sys_run` accepts targets through `2^62`; the clock is a u64 timestamp and each access is checked so `start + cost` fits the full u64 range. This leaves room for an instruction quantum to finish after its target is reached. If a boundary cannot pass its preflight, it sets the sticky `SUPERFRIENDO_FAULT_TIME_RANGE` and performs no time, accounting, memory, latch or trace mutation for that access. `superfriendo_core_sys_run` reports `SUPERFRIENDO_RUN_FAULT`. A refused read returns an unchanged-latch NOMEM-shaped placeholder; its value is not a completed bus result once the fault is set.

### The hold seam (D-11)

`superfriendo_core_bus_hold(s, owner, until)` forbids any bus cycle from starting before `until`. It is monotone: a hold not later than the current clock or than the current hold is a no-op, and the owner (NONE, REFRESH, DMA, HDMA, EXT0, EXT1) is recorded only when the hold grows. It is time-only: it changes no latch, address or value. A growing hold is refused unchanged if its stall would exceed `UINT32_MAX` or if the deadline leaves no room for a 12-clock access before `UINT64_MAX`. The holder computes `until`, including any resume alignment; the bus does not know about 2 to 8 clock alignment. The injector that places a stall between two accesses of one instruction, the sync policy and the interrupt-line hook belong to the scheduler ADR (0003).

### The trace ring (D-12)

32 records of exactly 24 bytes (`t_start`, `w0 = addr24 | pins8 << 24`, `w1 = value | has_value << 8 | driven << 16 | src << 24`, `cost`, `stall`), `trace_count` (64-bit), a sticky overflow flag that is set when more than 32 records were appended since the last mark (`superfriendo_core_debug_trace_mark`, called by the harness after every step), and no place in a digest or in serialization. `stall` remains 32-bit; a hold or injected stall that cannot fit it is refused instead of truncated. A write stores the data with driven `0xFF` and source CPU; a NOMEM or idle record stores value 0 with `has_value` 0; an idle cycle without an address stores `0xFFFFFF`.

### Translation units and purity

`c/core/sys.c` is the one translation unit of the machine; its parts are `.inc` files reached by quoted includes, so every `.c` file in the directory stays self-contained. A multi-`.c` core needs a closure-check upgrade of the purity rows; that is a Phase 3 decision point. All exported names start `superfriendo_core_`; the tables are `static const`; no function pointer, mutable global, libc call or float exists in the object (rows `core-purity`, `core-purity-mutations`, `wasm-core-object`).

## Deviations

CONTEXT.md is not edited. Each row departs from or adds to the literal text of a locked decision; each is an autonomous default recorded for the owner to read, with `ack=autonomous-default` (no owner reply was requested or fabricated).

| Id | Locked text | Handling | Resolution |
|----|-------------|----------|------------|
| DEV-B1 | D-04 "NOMEM for no-pin cycles" | Clarified to exclude writes: NOMEM (bit 19, cost 6, no device access, latch unchanged) iff none of VDA, VPA and VPB is set and the cycle is not a write. A write with only WR and MLB (the emulation-mode read-modify-write dummy write, datasheet note 17) performs the store and costs 8 in flat mode. Applies in flat mode and in the SNES map. Source: 02-RESEARCH.md Decision challenge 1. | ack=autonomous-default |
| DEV-B2 | D-03 and D-06 name lists | Added `superfriendo_core_debug_trace_mark` (D-12's sticky overflow needs a drain mark; the harness drains after every step), the pure cost function `superfriendo_core_bus_cost` (used by the oracle and by the boundary) and the pure merge `superfriendo_core_bus_merge`, both exported. | ack=autonomous-default |
| DEV-B3 | area C D6 unmapped table | The read of `$80:8000` after the `$420D` write is listed as `$5A` there; under D-08 a write sets the CPU latch to the written byte, so the read returns `$01` with driven `$00` and cost 6. Recorded in the header of `tests/bus/unmapped.expect`. | ack=autonomous-default |

Smaller choices made while implementing, not deviations: a hold that is not later than the clock leaves `hold_until` and `hold_owner` unchanged; `SUPERFRIENDO_BUS_BYTE` of a NOMEM read is the CPU latch with driven 0 and source CPU; reserved sources 6 and 7 read as 0 in the core and are reported as a violation by the test helper.

## Consequences

- The tests are proven to fail when the contract is broken. The required row `core-mutants` applies five source substitutions to a temp copy of the core, rebuilds it unsanitized and requires each to fail exactly its hand-derived set of cases: `bus-double-charge` (the read boundary charges the cost twice), `bus-ignore-hold` (a hold never delays the CPU), `bus-alias-ppu1-cpu` (the PPU1 latch is read from the CPU latch), `bus-driven-ff-unmapped` (a row with no device drives `$FF`) and `bus-hold-changes-latch` (a hold writes the CPU latch). Its control is a comment-only mutant that must survive. Deriving those sets found two gaps in the first version of two cases (a merge check whose PPU1 and CPU latches agreed in the undriven bits, and a hold sequence that ended with a fully driven read that hid the latch); both cases were strengthened in the same plan.
- Reversal cost: after Phase 3 every device returns `value | driven << 8`, loads a named latch, and every scheduler hold goes through one primitive; changing the pack, the latch owners or the boundary order then touches all of them.
- The latch behaviour for DMA and HDMA reads differs from CPU open bus (DMA reads of unused areas return `$FF`; whether HDMA updates the latch is unresolved in the sources). Phase 2 does not decide it; the source enum already has the values (`3` zero, `4` ones) that Phase 3 needs.
- Not tested and not claimed: latch decay, the unused part of `$4000-$41FF`, DRAM refresh and DMA timing, the effect time of a MEMSEL write inside its own cycle, PPU and joypad register contents, and any cartridge row.
- The unity-TU rule keeps the purity rows single-file; a second `.c` file in `c/core` is a Phase 3 decision with its own check upgrade.
