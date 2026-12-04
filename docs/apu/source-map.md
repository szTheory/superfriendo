# APU Source-to-Oracle Map

This ledger separates statements in Nintendo's manual from choices in this repository's diagnostic model and behavior the available evidence does not settle. Each numeric example is independently calculated from its stated input; it is not a hardware measurement.

## Source identity

| Source | Identity and role |
|---|---|
| M — Nintendo, *SNES Development Manual*, Book I, Chapter 3 | Third-party scan and text-layer mirror: <https://floating.muncher.se/bot/manual/book1_text.pdf>, retrieved 2026-12-03. SHA-256: `e3b2f00859e39422a36a989bb8b61ab22546a7b7b1b0badc63ec48da44708388`. The digest identifies the inspected file; it does not identify the mirror as Nintendo-hosted or grant redistribution rights. |

The cited pages were compared in the supplied digest-matched PDF: printed 3-2-1/PDF 157, 3-2-2/158, 3-6-1/167, 3-7-1/168, 3-7-3/170, 3-7-4/171, 3-7-5/172, 3-7-6/173, and 3-7-12/179. Printed pagination is recorded separately from the one-based PDF page. The render agrees with the text layer on the cited content. In particular, the reversed nibble bounds on 3-2-2/158 and the GAIN formula/table-heading conflict on 3-7-4/171 and 3-7-5/172 are visible in the printed pages themselves.

Evidence labels used below:

- **Manual** — a paraphrase of the cited printed statement, or explicitly a mathematical reading of the manual's encoding. This describes documentation, not measured hardware.
- **Model convention** — a repository/API choice or a conversion needed to compare a rational source calculation with this model.
- **Unqualified** — no numeric or behavioral hardware expectation follows from the stated source and inputs.

## BRR

### M-BRR-1 — Block, nibble order, and filter inputs

**Manual —** §3-2, printed 3-2-1/PDF 157, and §7-3, printed 3-7-12/PDF 179. A BRR block has one header byte and eight data bytes containing sixteen 4-bit samples. The filter field selects 0 through 3; filter 0 has no history input, filter 1 uses the immediately previous decoded sample, and filters 2 and 3 use the previous two decoded samples. The block diagram labels the two nibbles of each data byte high then low.

For each data byte `b`, extract `uH = (b >> 4) & 15` before `uL = b & 15`; those are separate, successive sample positions. Convert either unsigned nibble `u` to its mathematical signed value as `d = u` for `u < 8`, otherwise `d = u - 16`. For the repeated byte `0x11`, range `r=12`, filter 1, and initial history `x₋₁=0, x₋₂=0`: high position `d=+1` gives `R=1/8` and `x₀=1/8`; update history to `(x₋₁,x₋₂)=(1/8,0)`, then low position `d=+1` gives `R=1/8` and `x₁=1/8 + (15/16)(1/8)=31/128`. Repetition does not collapse two positions or reuse stale history.

**Checks —** [`brr-source-range-edges`](../../tests/apu/dsp_tests.c#L119) covers high-before-low nibble order, signed endpoints, and the documented range domain. [`brr-source-filter-history`](../../tests/apu/dsp_tests.c#L167) supplies advancing history for filters 1–3. The older [`brr-filters`](../../tests/apu/dsp_tests.c#L224) case remains a separate model regression, not an independent manual oracle.

### M-BRR-2 — Normalized sample equation and documented domain

**Manual —** §3-2, printed 3-2-2/PDF 158, with the range limit also stated at 3-2-1/PDF 157. The normalized base term and recurrence are `R = d × 2^(r−15)` and `x = R + a·x₋₁ + b·x₋₂`. The printed coefficients are:

| Filter | `a` | `b` | History required |
|---:|---:|---:|---|
| 0 | `0` | `0` | none |
| 1 | `15/16` (`0.9375`) | `0` | `x₋₁` |
| 2 | `61/32` (`1.90625`) | `−15/16` (`−0.9375`) | `x₋₁`, `x₋₂` |
| 3 | `115/64` (`1.796875`) | `−13/16` (`−0.8125`) | `x₋₁`, `x₋₂` |

The documented range field is `0..12`; the manual calls 12 the maximum. A filter-2 or filter-3 result without both prior decoded samples has no reproducible number and remains **Unqualified** until those inputs are supplied.

**Worked filter-1 expectation — Manual calculation:** input `d=+4`, `r=12`, `x₋₁=1/2`, `x₋₂=0`. Then `R=4×2^(12−15)=1/2`, and `x=1/2+(15/16)(1/2)+0=31/32`.

**Model convention:** the repository's integer sample scale is `2^14`; therefore `(31/32)×16384=15872`. The manual gives the normalized recurrence, not this integer scale.

**Checks —** [`brr-source-range-edges`](../../tests/apu/dsp_tests.c#L119) compares literal expected values for ranges 0–12 after the separate `2^14` conversion. [`brr-source-filter-history`](../../tests/apu/dsp_tests.c#L167) checks the filter-1, filter-2, and filter-3 recurrences with explicit prior samples. The retained range-13 value is in [`brr-ranges`](../../tests/apu/dsp_tests.c#L98) and is model-only.

**Boundary —** input range 12 is within the documented domain. Range 13 is the first value above it. The current model's [`brr-ranges`](../../tests/apu/dsp_tests.c#L98) case records its range-13 output (`d=−1` produces `−2048`) as model behavior only; hardware behavior for range 13 is **Unqualified**. The manual does not establish invalid-range handling.

### M-BRR-3 — Signed nibble text and integer conversion

**Manual print-level inconsistency —** §3-2, printed 3-2-2/PDF 158, visibly prints the 4-bit two's-complement interval `−7 ~ +8`. The bit encoding gives a different mathematical bound: `1000₂` is `8−16=−8`, while `0111₂=+7`. This is a mathematical reading of the manual's stated encoding, not a hardware observation; the printed interval remains recorded as printed.

**Model convention —** do rational arithmetic before integer conversion. For example, `d=−1`, `r=0` gives `R=−1/32768`; with the repository's `2^14` scale the intermediate is `−1/2`. Truncation toward zero is `0`; floor is `−1`. Where matching the existing arithmetic-shift model convention means floor, define it with a positive denominator and bounded representable operands: `q=n/d`, `rem=n%d`, then decrement `q` when `rem<0`. Do not rely on a negative signed shift to choose rounding.

**Checks —** [`brr-source-range-edges`](../../tests/apu/dsp_tests.c#L119) checks `$78` and `$F0` as successive signed nibble inputs, including scaled `−1/2` floor behavior. The retained [`brr-ranges`](../../tests/apu/dsp_tests.c#L98) range-13 output is explicitly model-only.

The source does not specify the repository's integerization. The current decoder's clamp-to-signed-16-bit followed by 15-bit wrap is a **Model convention** ([decoder](../../c/apu/dsp.c#L116), [model description](dsp-model.md)); neither its order nor invalid-range behavior is sourced by the manual. Use bounded wide intermediates and positive denominators, with no negative signed shifts, out-of-range signed conversions, or signed overflow. The cited portable-arithmetic support is [WG14 N1570](https://www.open-std.org/JTC1/SC22/WG14/www/docs/n1570.pdf), the **2011 committee draft**, §§6.3.1.3, 6.5, 6.5.5, and 6.5.7; exact published C17 wording is not claimed here.

## DSP register access

### M-DSP-1 — Select before each data transfer

**Manual —** §3-6, printed 3-6-1/PDF 167: load a DSP register address through `$F2`; write or read the selected register's data through `$F3`. §3-7, printed 3-7-1/PDF 168, maps address `$00` to voice 0 left volume (VOLL).

**Input and ordered operation:** select `$00` by writing `$00` to `$F2`; write `$20` to `$F3`; select `$00` again by writing `$00` to `$F2`; read `$F3`. The register-map meaning makes the target voice 0 VOLL. The expected `$20` readback is a **Model convention** for this writable-register test input; the manual establishes the address/data access sequence, not a physical readback observation. Address selection precedes every transfer.

**Checks —** standalone [`dsp-source-register-access`](../../tests/apu/apu_tests.c#L315) runs SPC700 instructions that select `$00`, write `$20`, select a second byte `$01`, write `$A5`, and reselect before each read. It checks address selection without data mutation, addressed writes with the peer preserved, and both readbacks. Writable-byte readback is standalone model behavior. The older [`dsp-register-passthrough`](../../tests/apu/apu_tests.c#L297) case retains the bit-7 write-ignore model check. Current guest case [`apu.ipl-upload-note`](../../tests/core/core_tests.c#L4773) exercises the uploaded SPC program's `$F2/$F3` writes and checks model state; it does not establish source-derived guest readback. Phase 15 retains guest-path selection, write, and read assertions. These are model/test checks, not bus-timing observations on hardware.

## ADSR and GAIN

### M-ENV-1 — ADSR attack and decay/sustain factors

**Manual —** §3-7, printed 3-7-3/PDF 170. In ADSR mode, the attack rule adds `1/64`; the decay and sustain rule uses the factor `1−1/256 = 255/256`. The page's parameter table provides rounded durations, not a per-output-sample event schedule.

**Worked attack — Manual calculation:** input normalized envelope `E=1/2`, exactly one attack update event. `E′=1/2+1/64=32/64+1/64=33/64`. **Model convention:** with the repository's 2048 envelope scale, `(33/64)×2048=1056`. The manual provides the rational step, not the 2048 scale, event scheduling, transition/clamp policy, or register conversion.

**Checks —** [`adsr-source-events`](../../tests/apu/dsp_tests.c#L326) checks independent one-event attack, decay, and sustain expectations. Its event selection and integer conversion are model conventions; the one-event example is not a timing claim.

### M-ENV-2 — GAIN modes and the printed table conflict

**Manual —** §3-7, printed 3-7-4/PDF 171. The rendered page describes five modes: direct designation from D0–D6; linear increase by `1/64`; bent increase by `1/64` through `0.75`, then `1/256` through `1`; linear decrease by `1/64`; and exponential decrease by multiplication by `1−1/256 = 255/256`. It says the present envelope value indicated by ENVX is the initial value.

**Worked exponential step — Manual calculation:** input `E=1/2` and exactly one exponential-decrease update event. `E′=(1/2)×(255/256)=255/512`. **Model convention:** with the repository's 2048 envelope scale, `(255/512)×2048=1020`. This does not choose a per-sample cadence.

**Printed conflict —** the rendered next page, §3-7 printed 3-7-5/PDF 172, labels Table 3-7-3's exponential-decrease column `0 → 1/10` and lists rounded durations. Both statements are present in the scanned print, not just its text layer. The heading conflicts with the preceding page's decrease formula as a direction/target description; the rounded duration and heading do not define an exact update schedule. Exact elapsed-sample cadence and a schedule inferred from that table are **Unqualified**.

**Checks —** [`gain-source-events`](../../tests/apu/dsp_tests.c#L397) checks direct GAIN and one-event results for linear decrease, exponential decrease, linear increase, and bent increase on both sides of normalized `3/4`. The test labels the `0x600` integer threshold and event selection as model conventions; release remains a model-only result. The older [`gain-and-release`](../../tests/apu/dsp_tests.c#L365) case remains a model regression.

## ENVX

### M-ENVX-1 — Present envelope readout

**Manual —** §3-7, printed 3-7-6/PDF 173: ENVX is the present ADSR/GAIN envelope value, is rewritten each `Ts` of `31.25 μsec`, and has seven unsigned bits (D7 is zero).

**Worked conversion — Model convention:** take the independently calculated one-event attack envelope `1056` above. For this bounded, nonnegative model value, `floor(1056/16)=66`, which fits the seven-bit ENVX field. The seven-bit/current-value statement is from the manual; division by 16 and the resulting model readout are repository conventions, not a conversion specified on the cited page.

**Checks —** [`adsr-source-events`](../../tests/apu/dsp_tests.c#L326) and [`gain-source-events`](../../tests/apu/dsp_tests.c#L397) assert ENVX readouts alongside the corresponding envelope state. Division by 16 and the resulting seven-bit model value are repository conversion conventions. The manual's refresh period does not establish the repository's sample-call scheduling.

## Raw sample output

### M-AUDIO-1 — Source rate and repository copy representation

**Manual —** §3-7, printed 3-7-6/PDF 173, gives the ENVX refresh interval `Ts=31.25 μsec`; Chapter 3 §7-3, printed 3-7-12/PDF 179, says source sound is sampled at `32 kHz`. The reciprocal is `1/(31.25×10⁻⁶ seconds)=32,000 per second`, consistent with that separately printed source rate. This arithmetic relates the stated periods; it does not by itself establish the machine's hardware timing or a one-to-one host copy schedule.

**Model convention / API evidence:** the repository emits one stereo signed-16-bit little-endian pair per model DSP sample call ([model description](dsp-model.md), [integration contract](integration.md)). The copy bytes are left sample low byte, left sample high byte, right sample low byte, right sample high byte, as shown by the ring write ([`c/core/sys.c`](../../c/core/sys.c#L565)) and the integration test's channel-byte decode ([`apu_sample`](../../tests/core/core_tests.c#L4738)). These are repository representation and scheduling conventions; neither byte order, channel-copy layout, frame count, interpolation, nor mix level follows from the cited manual pages.

**Checks —** current guest/model case [`apu.ipl-upload-note`](../../tests/core/core_tests.c#L4773) exercises the uploaded diagnostic program and its expected model samples. Current [`apu.negative-controls`](../../tests/core/core_tests.c#L4821) covers tampered input and a stalled upload that never reaches the program; current [`apu.silent-without-traffic`](../../tests/core/core_tests.c#L4851) checks all-zero output when there is no APU traffic. Phase 15 also verifies the guest sample count and contiguous raw-byte representation through the model copy API. These checks establish behavior of this diagnostic model path, not hardware qualification.

## Signed model regressions

These are **Model regression** cases hand-derived from [`dsp-model.md`](dsp-model.md), not additional manual-derived expectations. They make the model's C17 signed arithmetic and output bytes explicit while retaining the source-derived/manual values and evidence classes above.

- [`signed-voice-output`](../../tests/apu/dsp_tests.c#L698) checks a negative decoded voice sample, ENVX, OUTX, mixed stereo values, and the little-endian echo slot `FE FF 02 00`.
- [`signed-envelope-zero`](../../tests/apu/dsp_tests.c#L729) checks decay entering sustain at zero, a sustain and exponential GAIN event at zero, and the `257 -> 255` boundary with ENVX 15.
- [`signed-pitch-noise`](../../tests/apu/dsp_tests.c#L760) checks the `0x4001` noise bit pattern as `-32766`, post-envelope `-32511`, OUTX `0x81`, and two negative floored PMON stages ending at pitch counter 32.
- [`signed-echo`](../../tests/apu/dsp_tests.c#L783) checks signed little-endian echo words, older/newest FIR terms, negative EVOL and EFB values, and output bytes `FC FF 04 C0`.

These cases are excluded from manual-derived and hardware-accuracy claims. They establish the standalone model's literal behavior on the tested C17 toolchain; they do not establish output identity across independently configured C17 implementations.

## Evidence limits

APU-05 makes these entries a provenance and correction threshold, not an accuracy claim. The manual and the displayed arithmetic are the independent evidence for source-derived expectations. [`dsp-model.md`](dsp-model.md), [`dsp.c`](../../c/apu/dsp.c), and the linked tests identify repository conventions and current diagnostic behavior; they do not independently prove hardware behavior. Existing [standalone claim](../../claims/apu-dsp-001.claim) and [integrated claim](../../claims/apu-integrated-001.claim) remain diagnostic-only and retain their listed `not_tested` limits.

| Topic | Evidence needed before proposing a downstream core correction |
|---|---|
| BRR formula, coefficients, signed nibble, and range | A legible, identity-matched page for the cited equation and coefficients. Resolve the printed `−7 ~ +8` error from the bit encoding or an independent clear source; do not treat range 13 or conversion details as manual behavior. Phase 14's named source cases record the independently calculated values and model conversion. |
| `$F2/$F3` | The clear manual interface and register-map pages support the transaction and address meaning. Any guest-route correction also needs a guest-level test that identifies that route; a direct helper check is insufficient. |
| ADSR and GAIN | Use the legible printed formula and a single explicit update input. To infer exact GAIN direction, duration, or cadence from the conflicting `0 → 1/10` table, first obtain an independent clear or corroborating source that resolves the conflict; the rounded table alone is insufficient. |
| ENVX conversion | The manual supports the unsigned seven-bit present-value and refresh statements. A correction to the internal-to-ENVX mapping needs a clear or corroborated source for that mapping; the current model's shift cannot serve as its own oracle. |
| Raw samples and output bytes | Keep manual source rate separate from the repository copy API. A hardware scheduling or byte-format claim needs evidence that directly establishes that hardware behavior; repository tests only establish the repository's contract. |

Unqualified here means the cited source and stated inputs do not support a hardware result. In particular, this ledger does not qualify invalid BRR ranges, exact envelope event cadence, physical DSP timing, audio bytes as hardware output, or any hardware profile. The G9 boundary remains: the machine uses an original clean-room boot routine implementing the documented upload protocol only; it is not byte-equivalent to the Nintendo IPL, and boot timing and post-boot state are not claimed equivalent ([`integration.md`](integration.md)).

Three descriptor-free judgment constraints remain flagged-unverified by automated enforcement: the third-party mirror must not be described as Nintendo-hosted or substituted with a different scan; the PDF, rendered pages, and bulk transcriptions must not be redistributed or treated as rights-cleared by the digest; and manual agreement or model checks must not be promoted to physical-hardware qualification or Nintendo IPL equivalence. Their disclosure is retained here for review.
