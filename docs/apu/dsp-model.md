# S-DSP model (plans 07-04, 07-05, 07-06)

These formulas describe the repository's software model. The `brr-source-*`, `adsr-source-events`, and `gain-source-events` cases in `tests/apu/dsp_tests.c` use independent manual calculations recorded in [`source-map.md`](source-map.md). Older BRR, noise, pitch, echo, and mix regressions remain hand-derived from this model description; they are not independent hardware oracles.

IPL fidelity: original clean-room boot routine implementing the documented upload protocol only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent.

`c/apu/dsp.[ch]` is a standalone, host-free S-DSP model. Plan 07-07 wires it into the machine (docs/apu/integration.md); it takes the 64 KB
audio RAM as a parameter, and produces one stereo S16 pair per `xkq_core_dsp_sample` call at the native 32 kHz
rate (APU-04: `checks/apu04-native-rate.sh` scans `c/` and `include/` for resampling and drift-correction patterns
and keeps the contract sentences in `dsp.h`; rate conversion, if any host wants it, lives outside the core).

## What is modelled, as formulas

- **Sample** = one call. The global counter first steps `0x77FF`..`0` (0 wraps to `0x77FF`); the noise LFSR steps when
  the FLG noise rate fires. A rate `r` fires when `(counter + offset[r]) % period[r] == 0`; rate 0 never fires, rate
  31 always. Periods: 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80, 64, 48, 40, 32,
  24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1 for rates 1..31; offsets 1040 (periods divisible by 3), 536 (by 5), else 0.
- **Key-on**: block address from DIR + 4*SRCN, counter 0, env 0, mode attack, history 0, first block decoded, ENDX bit
  cleared, then five silent samples. **Key-off**: release (env -8 per sample, floor 0). FLG bit 7 stops every voice.
- **BRR block** (9 bytes): header `RRRRFFLE` (range, filter, loop, end), 16 signed nibbles, high nibble first. For
  documented ranges `0..12`, let `floor(n/d)` use a positive divisor and bounded signed operands: compute C's
  truncating quotient `q=n/d` and remainder `r=n%d`, then subtract one from `q` when `r<0`. The base sample is
  `s=floor(n*2^range/2)`. With `p1,p2` the prior two decoded samples, filter 1 adds
  `p1+floor(-p1/16)`, filter 2 adds `2*p1+floor(-3*p1/32)-p2+floor(p2/16)`, and filter 3 adds
  `2*p1+floor(-13*p1/64)-p2+floor(3*p2/16)`. These explicit quotients preserve the existing model's signed-floor
  behavior without negative signed shifts. The model then clamps to `[-32768,32767]`; for signed 15-bit wrap, it
  subtracts `32768` when the clamped value is above `16383`, or adds `32768` when it is below `-16384`. The range-above-12
  output (`n<0 ? -2048 : 0`) remains model-only because the manual domain ends at 12. Scale, floor, clamp, and wrap are
  repository model conventions, not manual claims.
- **Pitch counter**: add `P = PL | (PH & 0x3F) << 8` per sample (pitch modulation: `P += ((prev_out >> 5) * P) >> 10`
  for a voice whose PMON bit is set, using the previous voice's post-envelope output of the same sample; capped at
  `0x3FFF`). Bits 15..12 select the sample, bits 11..4 the interpolation phase. At `0x10000` the end flag sets ENDX;
  with the loop flag the voice continues at the loop address from DIR, without it the voice stops (env 0).
- **Interpolation**: original cubic B-spline weights `w0..w3` for phase `f` (sum 2048, `xkq_core_dsp_kernel`), applied to
  the newest four samples as `(sum >> 11) * 2`. NOT the hardware gaussian table.
- **Noise** (NON bit): sample `= (int16)(lfsr << 1)`; LFSR `(l >> 1) | (((l << 14) ^ (l << 13)) & 0x4000)`, seed `0x4000`.
- **Envelope** (11-bit): ADSR (ADSR1 bit 7): attack rate `2*AR+1`, +32 (+1024 at rate 31) until `>= 0x7E0`, then decay;
  decay rate `2*DR+16`, `env -= ((env-1) >> 8) + 1`, to sustain when `env >> 8 <= SL`; sustain rate `SR`, same decrease.
  GAIN (ADSR1 bit 7 clear): direct `env = (g & 0x7F) * 16`; else rate `g & 0x1F`, mode `(g >> 5) & 3`: linear decrease
  -32, exponential decrease, linear increase +32, bent increase +32 below `0x600` else +8. Clamp `0..0x7FF`.
- **Voice out** `= (sample * env) >> 11`; ENVX `= env >> 4`; OUTX `= out >> 8`. Mix `L += (out * VOLL) >> 7` with a signed
  8-bit volume, clamped to 16 bits after every add; EON voices also feed the echo sum.
- **Echo** (EDL*2048 bytes, 4 for EDL 0, at ESA*256): read the pair at the position, 15-bit history `>> 1`, FIR
  `sum(h[i]*COEFi) >> 6` over the seven older taps clamped, plus `(h[7]*COEF7) >> 6` clamped, then `* 2`; feedback
  `in = echo_sum + (fir * EFB) >> 7`, clamped, low bit cleared, written unless FLG bit 5; the position advances by 4.
- **Output**: `clamp((sum * MVOL) >> 7 + (fir * EVOL) >> 7)`; FLG bit 6 mutes the output only.

## Limits (not claimed)

One whole sample per call, not 32 hardware time slots: register timing inside a sample, key-on and counter phase
quirks, the hardware gaussian table, FIR/echo clamping order details and every real-hardware measurement are NOT
modelled. The oracles in `tests/apu/dsp_tests.c` are hand-derived from the formulas above; they show that the code
implements these formulas, not that these formulas equal the hardware. No test uses another emulator's output.
