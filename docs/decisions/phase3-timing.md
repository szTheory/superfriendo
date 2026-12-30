# Phase 3 timing candidate: S0 NTSC/LoROM

Status: **engineering candidate, not a qualified hardware profile**  
Prepared: 2026-11-11  
Profile: `s0-ntsc-lorom.profile`  
Owner gate: G4 confirmed 2026-11-11 for the exact S0 model candidate;
`owner_confirmed=G4:2026-11-11`; `profile_scoped_claims=none`

This record freezes deterministic model parameters for the S0 implementation and
names what the evidence does not establish. It does not add hardware timing
measurements. The source pass was limited to the timing items needed by the
candidate; no new recurring runtime allowance or physical-hardware check was
introduced.

## Source facts and scope

| Primary source / locator | High-level fact used | Limit of the fact |
|---|---|---|
| Nintendo, *SNES Development Manual*, Book I, §13.2-13.3, printed pp. 2-13-1–2 ([PDF](https://floating.muncher.se/bot/manual/book1_text.pdf)) | A standard controller has up to 16 automatically read bits; reads are unreliable during the hardware read interval. The text describes about 215 μs from V-Blank/NMI, about 3.4 scanlines, and a start about 18 μs / 48 slow machine cycles after V-Blank begins. | The manual gives approximate and partly differing 580/576-cycle equivalents. It does not define this project's master-clock event priority, snapshot point, input timestamp tie rule, or a cycle-exact interval. |
| Nintendo, *SNES Development Manual*, Book I, CPU register list printed pp. 2-28-8–9 and controller-data figure printed pp. 4-9-12–13 ([PDF](https://floating.muncher.se/bot/manual/book1_text.pdf)) | Serial SD0–SD11 are active-high B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R; SD12–SD15 are signature `0000`; SD16 is connected status (`1` attached, `0` absent). `$4219` lists B through Right; `$4218` lists A/X/L/R. | The manual does not define this project's queue encoding, event timing, tied-event order, post-SD16 idle value, or undriven-bit merge behavior. |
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

The implementation keeps this rational phase on the canonical master-clock
timeline with `sample_epoch_master_clock=0` and remainder 0. This epoch is an
explicit candidate assumption, independent from the seeded `poweron-v1` beam
phase. The public facade reports the cumulative count and returns exactly four
zero bytes per sample frame (stereo signed 16-bit little-endian); repeated reads
of an advance return the same silence and do not advance machine time. A zero
sample interval still returns a valid descriptor and an empty byte range.

The installed-consumer check observes the source-built diagnostic at exact
candidate frame boundaries 98,801 and 456,169 clocks. The independent host
oracle gives cumulative counts 147 and 679, hence frame deltas 147 and 532.
Instruction-atomic progress returns at clocks 98,816 and 456,184 respectively;
these 15-clock tails add no sample frames under the model. The runner reconciles
every observed chunk with its actual progress interval, then reports the
boundary cumulative count, post-boundary count and progress overshoot separately.
At final progress 500,008 the cumulative count is 744 and the silent byte total
is 2,976. A second passing run requests end 500,001, completes at 500,008 and
observes a valid final zero-sample chunk; the next cumulative sample boundary is
500,018. Missing data, a short buffer, and a wrong descriptor count each have
separate negative controls. These establish internal model consistency only:
the output is labelled `audio=silent-count-model`, does not execute an SPC700 or
DSP, does not estimate a waveform or audio quality, and does not close G4 or
claim hardware timing accuracy.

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
snapshot at `V-Blank + 4608`; busy is `[V-Blank + 384, V-Blank + 4608)`. When
`$4200.0` is enabled at line 224, the candidate repeats at the line-224 edge of
each following nominal 357,368-clock field. The manual supports up to 16
automatically read controller bits and describes approximate start/busy timing,
but does not specify an atomic snapshot edge, exact interval, or recurrence.
Those values and tie rules remain MODEL ASSUMPTIONS.

The provisional 256-master-clock multiple constraint formerly recorded in ADR
0003 S12 is withdrawn. The selected one-per-field recurrence is
`1364 × 262 = 357368` clocks, and independent division gives
`357368 = 1395 × 256 + 248`; it cannot also be a multiple of 256. No cited
Nintendo source established that constraint or an exact recurrence. The new
candidate records repeat-at-line-224 explicitly, with no hardware timing claim.

The host state accepts the twelve active-high buttons in serial wire order
`B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R`. The Nintendo manual's standard
controller string places signature `0000` at SD12–SD15 and attached status `1`
at SD16. Manual `$4016` shifts the twelve host bits after a high-to-low strobe,
then the four signature zeros and connected bit; later unused reads idle high
by model choice. High-strobe reads return the current B bit. The manual's CPU
chart labels `$4219` D7 through D0, in order, as B,Y,Select,Start,Up,Down,Left,
Right; `$4218` D7 through D4 are A,X,L,R and D3 through D0 are the zero
signature. Thus host bits 0..7 map in reverse order to `$4219` D7..D0, while
host bits 8..11 map in reverse order to `$4218` D7..D4. The auto word is
`$4219:$4218`, with host B at word bit 15 and the signature in word bits 3..0.
`$4212` drives only bits 0 and 7 for busy and V-Blank; unattached `$4017` is
undriven. These serial fields and register bit positions are source facts from
the Nintendo development manual. Queue encoding, strobe, exact edge timing,
post-SD16 idle behavior and driven masks are candidate-model assumptions.

The asymmetric guest mask `0x0A52` (Y, Up, Left, X, R) makes the two capture
paths reveal bit-order mistakes: manual WRAM and the canonicalized auto result
must both report `0x0A52`, while the hardware auto registers hold `$4219=0x4A`
and `$4218=0x50`. For comparison, `0x0222` (Y, Down, X) maps to register word
`0x4440` (`$4219=0x44`, `$4218=0x40`).

Independent boundary expectations for `S = VBlank + 384` and
`E = VBlank + 4608` are: `S-1` input is visible; equal-time inputs at `S` apply
in insertion order before capture; `S+1` is too late for that capture; busy is
set at `E-1`; an input tied at `E` updates current state before the prior
snapshot publishes and busy clears; `E+1` changes only current state. For
example, wire mask `0x0222` (Y, Down, X) independently maps to auto report
`0x4440`; signature bits stay zero and serial SD16 remains a separate
connected-status read. The core boundary case encodes these outcomes, including
pending-queue serialization and same-time insertion. The installed runner
remains the separate evidence for public delivery and instruction-atomic
lookahead/overshoot.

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
instruction-atomic progress may finish beyond that end. Plan 03-11 now exercises
the installed `xkq_set_input` route at S−1/S/S+1 and E−1/E/E+1, verifies
guest-observed manual and auto captures, and sends real lookahead and overshoot
events. Applied-event counts are checked after timestamps are reached; absent
and wrong-state controls must fail their guest expectations. These checks prove
the selected model and runner contract, not physical hardware edge timing.

### Interrupts and DMA

> Superseded in part by ADR 0003, "Phase 3 interrupt integration" (the Phase 80
> flag rules). A `$4200` write that takes bit 7 from 0 to 1 while the RDNMI flag
> is set and no edge is pending now schedules one NMI. The flag also clears at
> the end of V-Blank, and a `$4200` write with bits 4 and 5 both clear
> acknowledges the timer IRQ. The text below is the Phase 3 candidate as written.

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
consistency trace above. Phase 3's source-built diagnostic and required replay
checks now exercise the selected C3/C4 event order, rational silent-count model,
and seeded phase mapping. The profile marks those implementation rules `tested`;
that status means the named model behavior passed its current-run checks, not that
the values match a console. The clean run identity and S0 evidence sidecar are
recorded in `03-EVIDENCE.md` and generated under `build/check/` by the required
lane. All timing, oscillator, snapshot, recurrence, and initial phase values
remain candidate model assumptions where the cited source does not set them.
`--ready` checks the model evidence references. The exact owner decision is now
recorded in `docs/decisions/G4-first-profile.md`; `--confirmed` verifies its
date and the final administrative profile hash. `profile_scoped_claims=none`
remains, and the record does not qualify hardware accuracy.

## Tested diagnostic-model evidence

The profile is `confirmed` by G4 as a bounded diagnostic software model; its
evidence status remains tested-model-only and no profile-scoped claim is active.
The fixed NTSC/LoROM candidate was exercised through the source-built S0
workload and its exact required checks. `tested` labels a passed software-model
observation. It does not upgrade the selected
1364 × 262 geometry, oscillator ratios, pad snapshot point, or reset alignment
into measured hardware facts. The first interval from seeded phase 258,567 to
wrap is 98,801 master clocks; subsequent nominal fields are 357,368 clocks.
The generated diagnostic observes V-Blank at line 224 without closing a frame,
then closes at line 261-to-0 wrap. The candidate auto-read starts at V-Blank +
384, publishes at +4608, and repeats once per modeled field. Its before/tie/after
input cases, guest captures, event ordering, and refusal controls are listed in
`03-EVIDENCE.md#c3-c4-event-order-and-dma`.

The independent integer oracle uses 4,000/2,684,659 silent samples per master
clock, epoch 0 and remainder 0. It yields 147 samples over the first 98,801
clocks and 532 over the following field; the runner separately checks cumulative
counts at actual progress clocks. The guest-visible output remains silence with
an APU-port open-bus shortcut, and the SPC700/IPL and DSP do not execute. The
seeded beam phase is tag 3 modulo 357,368; the sample epoch is independent of
that beam phase. These checks establish deterministic model arithmetic only.
Exact current-run identity, generated artifact hashes, profile values, semantic
assertions and controls are captured by `build/check/run-identity.txt` and
`build/check/work/s0-run-evidence.tsv`; the review packet records the clean run
identity and result.

## Later changes (2026-12-30)

The text above is kept as written. Two places no longer match the current checks
and core. Nothing else in this record was re-checked.

- **Lines 79-84, installed-consumer clocks.** `checks/s0-replay.sh` now gives
  instruction-atomic progress at 98,810 and 456,178 clocks (98,816 and 456,184
  above), so each tail is 9 clocks, not 15. Final progress is 500,002 (500,008
  above), both for the request ending at 500,000 and for the one ending at
  500,001. Unchanged: the boundaries 98,801 and 456,169, the cumulative counts
  147, 679 and 744, the frame deltas 147 and 532, the 2,976 silent bytes and
  the next sample boundary at 500,018.
- **Line 206, register bits.** `$4017` bits 4-0 are now driven: bits 4-2 read 1
  and bits 1-0 read 0, and bits 7-5 stay undriven. `$4212` drives bits 0 and 7
  as above and also bit 6 for H-blank, which reads 1 from master clock 1024 of
  the 1364-clock line. Both are model rules read from `c/core/sys.c`.
