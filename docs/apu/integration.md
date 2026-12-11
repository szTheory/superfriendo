# APU integration into the machine (plan 07-07)

IPL fidelity: original clean-room boot routine implementing the documented upload protocol only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent.

The SPC700 core, the S-DSP model, the 64 KiB audio RAM and the clean-room boot routine of `c/apu/` are parts of the unity
translation unit `c/core/sys.c` (`#include "../apu/spc700.c"` and `"../apu/dsp.c"`). They remain standalone units with their
own checks (`apu-tests`, `dsp-tests`, `spc700-vectors`, `apu-purity`). All APU state lives in the fixed-size `superfriendo_core_sys`
block (`snes_spc`, `snes_dsp`, `snes_audio_ring`, `snes_apu_cycles`, `snes_apu_dsp_n`) and is written by
`superfriendo_core_sys_write_state` (`SUPERFRIENDO_SNES_APU_STATE_BYTES`, appended to `SUPERFRIENDO_SNES_APPENDED_BYTES`).

## What changed for the guest

- `$2140-$2143` read the four SMP-to-CPU port bytes (driven, not open bus) and write the CPU-to-SMP port bytes; `$2144-$217F`
  mirror the four ports. The Phase 3 labelled open-bus port shortcut is gone: a CPU guest that waits for `$AA` / `$BB` now
  sees them from the boot routine, and the documented upload protocol works end to end.
- Power-on: the SMP is reset into the boot routine (ROM overlay on), ARAM is zero, the DSP register file is zero except
  `FLG = $E0` (soft reset, mute, echo write disabled), so a machine without APU traffic produces all-zero samples. These are
  model defaults, not measured power-on values.

## Scheduling model (model assumptions, not hardware claims)

- One SMP cycle = 2684659 / 128000 master clocks (about 1.024 MHz of the 21.477 MHz master clock; profile
  `s0-ntsc-lorom` `smp_dsp_ratio`). 32 SMP cycles make one 32 kHz sample, so the sample-count model of Phase 3
  (4000 samples per 2684659 master clocks, remainder carried) is unchanged: `snes_audio_samples_total` still comes from
  `snes_audio_project`, and `snes_apu_dsp_n` must equal it at every settled point (a mismatch refuses time as a range fault).
- The APU is brought up to date inside `snes_audio_advance`, which runs at every event boundary and before every device
  access (`sched_access_start` and the access-end settle). The SMP executes whole instructions until its cycle count reaches
  `samples * 32 + remainder * 32 / 2684659`; an instruction may overshoot by its length. The DSP runs one sample whenever the
  SMP cycle count has crossed the next multiple of 32 and the count model has not yet been exceeded, so frame and window sample
  counts are exactly the old model's.
- The DSP register file is `snes_dsp.reg`. An SMP write to `$F3` is forwarded to `superfriendo_core_dsp_write` after the instruction;
  SMP reads of `$F3` see a mirror refreshed after every sample and every forwarded write (a read can lag a hardware-changing
  register such as ENDX by less than one sample).
- The ring holds the last 8192 stereo S16LE pairs (`snes_audio_ring`, sample `n` in slot `n % 8192`); the facade reads the
  samples of one advance (at most 6250 for the 4 MiB advance cap) with `superfriendo_core_snes_audio_copy`. The core never changes the
  sample rate (`checks/apu04-native-rate.sh`).

## Limits (not claimed)

The interpolation is an original cubic B-spline, not the hardware gaussian table. The DSP runs one whole sample at a time,
not 32 time slots. The SMP is instruction-atomic with documented cycle counts; no per-cycle bus activity, no SMP-side
open-bus or DSP-side timing quirks. The boot routine is not the Nintendo IPL. No third-party sound driver or ARAM image was
run; the only upload tested is an original hand-assembled program (`tests/core/core_tests.c`, `apu.ipl-upload-note`). The
oracles are hand-derived from `docs/apu/dsp-model.md`, which is this model's own text.
