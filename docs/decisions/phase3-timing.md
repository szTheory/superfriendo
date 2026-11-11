# Phase 3 timing candidate: S0 NTSC/LoROM

Status: **engineering candidate, not a qualified hardware profile**  
Prepared: 2026-11-11  
Profile: `s0-ntsc-lorom.profile`  
Owner gate: G4 pending; `owner_confirmed=no`; `profile_scoped_claims=none`

This record freezes deterministic model parameters for the S0 implementation and
names what the evidence does not establish. It does not add hardware timing
measurements. The source pass was limited to the timing items needed by the
candidate; no new recurring runtime allowance or physical-hardware check was
introduced.

## Source facts and scope

| Primary source / locator | High-level fact used | Limit of the fact |
|---|---|---|
| Nintendo, *SNES Development Manual*, Book I, §13.2-13.3, printed pp. 2-13-1–2 ([PDF](https://floating.muncher.se/bot/manual/book1_text.pdf)) | A standard controller has up to 16 automatically read bits; reads are unreliable during the hardware read interval. The text describes about 215 μs from V-Blank/NMI, about 3.4 scanlines, and a start about 18 μs / 48 slow machine cycles after V-Blank begins. | The manual gives approximate and partly differing 580/576-cycle equivalents. It does not define this project's master-clock event priority, snapshot point, input timestamp tie rule, or a cycle-exact interval. |
| Nintendo, *SNES Development Manual*, Book I, §16.1-16.2, printed p. 2-16-1 ([PDF](https://floating.muncher.se/bot/manual/book1_text.pdf)) | The H/V count timer can generate an interrupt at a vertical or horizontal position, including a position within a scanline. | It does not determine the candidate's comparison edge, tie order, acknowledgement behavior, or a qualified beam phase. |
| Nintendo, *SNES Development Manual*, Book I, §17.1, printed pp. 2-17-1–2 ([PDF](https://floating.muncher.se/bot/manual/book1_text.pdf)) | General DMA transfers between the A and B buses; channels are considered in ascending channel order; the CPU is suspended during DMA. | This is not a full cycle-level DMA schedule. Phase 3's byte accounting remains the inherited model rule in ADR 0003. |
| Reused from `03-RESEARCH.md`, Pattern 3: Nintendo manual §7.3.2.1, printed p. 3-7-11 ([PDF](https://floating.muncher.se/bot/manual/book1_text.pdf)) | The manual describes BRR source data sampled at 32 kHz. | This is source-data sampling, not proof of the SNES DSP's physical output clock or its relationship to the SMP/master clocks. |

The existing ADR 0003 retains the 8-master-clock DMA byte unit, access effect at
`t_eff = start + cost`, named synchronization points and NMI-over-IRQ sampling
priority. Those remain project model contracts, not hardware measurements.

## Candidate constants and hand calculations

All values in this table are explicitly **MODEL ASSUMPTIONS** unless marked as
an inherited project rule above. The initial accepted target selects NTSC,
non-interlace and 224 visible lines; it does not confirm these numeric clocks.

| Parameter | Candidate | Units / derivation | Evidence status |
|---|---:|---|---|
| Scanline width | 1364 | master-clock ticks; 341 candidate PPU dots × 4 ticks/dot | MODEL ASSUMPTION, chosen to keep the existing power-on phase domain coherent |
| Field length | 262 | lines, numbered 0–261 | MODEL ASSUMPTION; no short-line or alternating-field behavior in this candidate |
| Visible area | 224 | lines 0–223, 256 pixels each | Initial target plus candidate coordinate convention |
| V-Blank start | line 224, horizontal tick 0 | first line after the 224 visible lines | MODEL ASSUMPTION |
| V-Blank end / beam wrap | line 0, horizontal tick 0 after line 261 | C3 frame boundary is this wrap | MODEL ASSUMPTION; original diagnostic is consistent with this model, not hardware measurement |
| Master clocks per nominal field | 357,368 | 1364 × 262 = 357,368 | Hand calculation; also equals the existing `poweron-v1` phase modulus, without changing that stream |
| Candidate slow CPU cycle | 8 master clocks | inherited ADR 0003 slow-access accounting | Project rule; not a new hardware claim |
| Auto-read start | V-Blank + 384 master clocks | 48 slow cycles × 8 clocks/cycle | Conversion of the manual's approximate 18 μs / 48-cycle start into the project clock; MODEL ASSUMPTION |
| Auto-read result available | V-Blank + 4608 master clocks | 576 slow cycles × 8 clocks/cycle; 4608 / 1364 = 3.378 scanlines | Selects the manual's 576-cycle approximation, not the competing 580 figure; MODEL ASSUMPTION |
| Auto-read busy interval | `[VBlank+384, VBlank+4608)` | 4224 master clocks; result registers update at the end | MODEL ASSUMPTION for interval and publication point |
| Master oscillator | 21,477,272 / 1 Hz | explicit candidate conversion base | MODEL ASSUMPTION; not established by the cited manual sections |
| SMP oscillator | 1,024,000 / 1 Hz | explicit candidate conversion base | MODEL ASSUMPTION; not established by the cited manual sections |
| DSP output rate | 32,000 / 1 samples/s | selected from the manual's nominal BRR source rate, with the distinction above | MODEL ASSUMPTION for output rate |
| SMP/master ratio | 128,000 / 2,684,659 SMP ticks/master tick | reduce 1,024,000 / 21,477,272 by 8 | Hand calculation from the two assumed oscillator values |
| DSP/SMP ratio | 1 / 32 output samples/SMP tick | 32,000 / 1,024,000, both candidate rates | Hand calculation; MODEL ASSUMPTION |
| Silent samples/master tick | 4,000 / 2,684,659 | reduce 32,000 / 21,477,272 by 8 | Hand calculation; not an audio-quality or hardware-rate claim |

Independent arithmetic for sample counts uses cumulative integer division, never
a rounded per-frame constant:

```text
samples_at(t) = floor((t - sample_epoch) * 4000 / 2684659)
frame_samples = samples_at(frame_end) - samples_at(previous_frame_end)
```

For the nominal 357,368-clock field and initial remainder 0:
`357368 * 4000 = 1,429,472,000`; division by `2,684,659` gives 532
samples with remainder 1,233,412. At two nominal fields, cumulative samples are
1,064 with remainder 2,466,824. This hand calculation is an arithmetic oracle
for the model, not evidence that a console emits those samples at those times.

## Event and boundary candidate

### Beam geometry and C3

The candidate beam has lines 0–261 and horizontal master-clock positions 0–1363.
A candidate dot is four master clocks. Lines 0–223 are visible; line 224 starts
V-Blank. The first field boundary is line 261 wrapping to line 0 at horizontal
position 0. Output-frame accounting begins and ends at this wrap, independently
of guest execution. A V-Blank start may set status and request NMI, but does not
itself close an output frame.

### Phase 03-07 diagnostic observation and choice

The generated, source-owned `diag-s0-pass.sfc` was run with recording seed
`0123456789abcdef`. The independent `poweron-v1` tag-3 calculation is
`phase0 = word(seed, tag=3, word=0) mod 357368 = 258567`; in the candidate beam
this starts at line 189, horizontal tick 771. Hand arithmetic gives the field
length `1364 × 262 = 357368`, the first partial interval
`357368 − 258567 = 98801`, and line-224 V-Blank start
`1364 − 771 + (224 − 189 − 1) × 1364 = 46969`.

The original guest trace reached V-Blank at expected clock 46,969 and observed
clock 46,970 after an instruction-atomic return, with `frame_id=0` and
`vblank=1`. At wrap it observed clock 98,802 while the exact event timestamp
and first `frame_time` were both 98,801, with `frame_id=1`. The installed runner
requested end 100,000, beyond that first boundary, and copied the first
256×224 frame with 512-byte stride, region NTSC, non-interlaced field, and
`time_consumed=98801`. A second observation through requested end 500,000
returned the next frame at boundary 456,169 with an actual full interval of
357,368 clocks. These observations select line-261-to-0 wrap as C3 for this
deterministic engineering model and establish its initial partial interval.

There is no short line, interlace, alternating field length, or skipped clock
in the selected model. These omissions are explicit model assumptions, not
claims about a console. The C3 evidence is diagnostic model consistency only;
it is not a hardware timing measurement, an accuracy qualification, or G4
confirmation. The public frame duration records the event-to-event interval;
the progress duration separately reports the actual advance delta, which may
include instruction overshoot.

There is no short line, interlace, alternating field length, or skipped clock in
the candidate. These are explicitly **not modeled**, rather than asserted absent
from hardware. The generated source diagnostic recorded above distinguishes the
V-Blank transition from the following beam wrap, with no frame close at V-Blank
and exactly one close at wrap. This tests the selected model boundary; it cannot
establish console behavior.

### C3 raw video snapshot and narrow BG1 model

The SNES Development Manual identifies `$2100` as display blanking and
brightness, `$2115` as VRAM address increment control, and the `$2116-$2119`
VRAM address/data ports ([Book I PDF](https://floating.muncher.se/bot/manual/book1_text.pdf)).
The [SNESdev PPU register reference](https://snes.nesdev.org/wiki/PPU_registers)
specifies the `$2115` increment-port bit and 1/32/128-word selector, `$2107`
screen-base units, and `$210B` character-base units. Its [tile format and
tilemap references](https://snes.nesdev.org/wiki/Tiles) describe mode-0 BG1 as
2bpp, with 16 bytes per tile, two plane bytes per row, 10-bit tile indices,
palette groups of four, and 32x32 tilemaps.

The implementation follows those register and data-layout descriptions for a
restricted profile: one 32x32, 8x8-tile BG1 in mode 0, zero scroll, no other
layers or objects, and no larger map. `$2107` selects the tilemap word base;
`$210B` selects the BG1 tile byte base. VMAIN selectors 0, 1, 2 and 3 step by
1, 32, 128 and 128 words respectively, and bit 7 selects the low or high data
port for increments. Full-graphic remapping selectors are unsupported in this
model: VRAM data reads are undriven and writes do nothing while remapping is
selected. This explicit open-bus behavior is a model limit, not hardware
behavior. Supported VRAM reads return the addressed byte directly; the hardware
read buffer and dummy-read behavior are not modeled.

Completed raw video is rendered when the existing candidate beam wraps at C3.
Each completed frame uses the register and memory state after all earlier
effects through that timestamp; a PPU write tied to C3 is applied after that
frame snapshot and affects the next one. Brightness scales each 5-bit color
channel with integer floor division by 15, and forced blank outputs black.
These snapshot, brightness-rounding, and no-raster rules are deterministic
project assumptions. New PPU registers, VRAM and CGRAM start at explicit zero
model defaults; they do not claim console power-on values and do not alter the
existing `poweron-v1` WRAM, CPU, phase or latch streams.

### C4 input timestamps and ordering

Input events are absolute unsigned master-clock timestamps. Queue order is
`(timestamp, insertion_sequence)`; equal timestamps preserve insertion order.
At timestamp `t`, apply every queued input event with `at <= t` before settling
beam/device events or taking an input capture. Thus an event exactly at the
candidate auto-read start is visible to that capture; an event one tick later is
not. The standard-pad auto-read snapshots all 16 bits atomically at its start,
keeps the previous published result during the busy interval, and publishes the
snapshot at `V-Blank + 4608`. This atomic snapshot is a MODEL ASSUMPTION; the
manual's approximate busy period does not specify per-bit capture timing.

ADR 0003 S12 also carries the inherited 256-master-clock multiple constraint
for repeated auto-read starts. This bounded primary-source pass did not find a
source that resolves its exact phase or recurrence. The candidate records that
constraint separately as pending C4 evidence; the 03-11 boundary diagnostic
must either pin a deterministic recurrence and examples or amend S12 before
`--ready` can pass. It is not presented as a Nintendo manual fact.

For a CPU bus access, settle due events at `t_eff = start + cost`, then perform
the access effect. If a queued host-input event and an observation/capture share
a timestamp, host input is applied first. A register read observes flags after
all due events at that timestamp and clears its acknowledgement flag only after
producing the read value. Writes take effect after due events at the same
`t_eff`. These choices extend ADR 0003's end-of-access effect rule and are
falsifiable with before/tie/after original diagnostic cases.

The installed headless replay uses absolute returned `progress.ticks` as its next
S0 time origin. `progress.time_consumed` is the per-advance delta; it is not an
absolute timestamp. Each request is capped at 1364 master clocks, and the runner
offers parsed events through the requested target plus a bounded 256-clock
lookahead before advancing. An S0 advance may return at a completed frame before
its target; the runner continues from returned progress and collects each frame
once. The recording's `end` remains the exclusive requested horizon, while
instruction-atomic progress may finish beyond that end. These limits describe
the runner's scheduling contract; they do not establish that the S0 facade
currently accepts input. Until plan 03-11 wires the public queue, a recorded S0
event must fail visibly as `facade.UNSUPPORTED set_input`.
The 03-11 installed-runner tests must exercise real event delivery at the chosen
capture/latch/busy boundaries, including timestamps inside the instruction
overshoot/lookahead path, and use shifted/absent controls to catch dropped or
mis-timed events. Core-only joypad cases cannot establish this consumer path.

### Interrupts and DMA

- V-Blank start at line 224/horizontal 0 sets the candidate blank flag. If the
  NMI enable bit is set at that edge, queue one NMI assertion; enabling NMI later
  while the flag is already set does not synthesize a new edge. Reading `$4210`
  returns the current flag and then clears it. This acknowledgement detail is a
  MODEL ASSUMPTION pending the diagnostic.
- A programmed V/H timer match queues one IRQ assertion at the candidate beam
  coordinate. Reading `$4211` returns the current IRQ flag and then clears it.
  A later matching event can set it again. Same-time NMI and IRQ are both
  timestamped; the inherited scheduler model gives NMI priority at instruction
  sampling. Exact compare and acknowledge behavior remains a MODEL ASSUMPTION.
- `$420B` arms general DMA for the next access boundary. Active channels transfer
  in ascending channel order; each byte costs the inherited 8 master clocks,
  events are settled between byte units, and CPU work resumes after the final
  byte. No separate start/finish penalty is modeled. A zero count is interpreted
  as 65,536 bytes in this candidate. These extension details are model rules,
  not hardware timing assertions.

### Phase and memory tags

`poweron-v1` remains byte-for-byte unchanged. Its existing seeded `phase0` is
mapped to the candidate beam at machine clock zero:
`line = phase0 / 1364`, `horizontal = phase0 % 1364`, where
`phase0 = word(seed, tag=3, word=0) mod 357368`. This is the existing model
phase, not a measured reset alignment. The new audio accumulator is independent:
`sample_epoch_master_clock=0`, initial remainder `0`; it does not consume or
rewrite the `poweron-v1` phase stream. Reserved region tags for future S0 memory
remain `vram=5`, `oam=6`, `cgram=7`, `aram=8`, `dsp=9`,
`smp_dsp_phase=10`; no tag stream or prior golden changes in this plan.

## Falsifiable original diagnostics

| Candidate | Diagnostic that can falsify the implementation rule | Expected result under this model |
|---|---|---|
| C3 frame close | Advance across line 224, then across line 261→0; inspect frame count and elapsed clocks | V-Blank alone does not close a frame; wrap closes exactly one |
| C4 exact tie | Core cases preserve insertion order for two events at the same timestamp. Separately run one-event XKQR recordings just before, at, and after poll-start through moved-prefix `xkq-replay`, including a timestamp reached during instruction overshoot | The core tie's final insertion-ordered value is captured; an event at poll-start is visible, +1 is not; publication occurs at busy-end; shifted/absent runner controls fail semantically |
| Effect/event order | Place a PPU/status event at `t_eff−1`, `t_eff`, and `t_eff+1`; read at the same effect time | Due event at `t_eff` is visible before read; the next tick is not |
| NMI/IRQ acknowledgement | Read status before, at, and after event; enable NMI before/after edge; overlap IRQ and NMI | Read returns the set value then clears; only pre-enabled NMI produces the edge; NMI wins simultaneous sample |
| DMA accounting | Transfer 1, 2, and 257 bytes while checking master time and guest progress | Exactly 8 clocks/byte, ordered channels, due events serviced between bytes, CPU held until completion |
| SMP/DSP rational count | Compare independent wide-integer `floor(t*4000/2684659)` against whole and split advances around quotient boundaries | Same cumulative count and same frame deltas for every chunking; no rounded per-frame drift |
| Beam/audio phase | Use fixed seeds whose phase words land at first and last beam positions; start sample accumulator at epoch 0 | Beam mapping follows tag 3; audio phase remains independent and its first partial frame is reproducible |

These diagnostics establish named model semantics and reproducible arithmetic.
They do not establish physical hardware timing. C3 now has a source-diagnostic
model-consistency trace above and remains marked `candidate`; C4, ratio, and phase
evidence also remain `candidate` until their profile-scoped tests record outcomes.
`--ready` must not pass before all required evidence refs exist; only a later exact
owner record can satisfy `--confirmed`.
