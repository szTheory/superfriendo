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

**Checks —** current model case [`brr-filters`](../../tests/apu/dsp_tests.c#L92); planned Phase 14 source-derived BRR sequence and history assertions. The existing case is not an independent manual oracle.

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

**Model convention:** the repository's integer sample scale is `2^14`; therefore `(31/32)×16384=15872`. The manual gives the normalized recurrence, not this integer scale. Current model case [`brr-filters`](../../tests/apu/dsp_tests.c#L92) is a model check; planned Phase 14 coverage will add source-derived literal expectations.

**Boundary —** input range 12 is within the documented domain. Range 13 is the first value above it. The current model's [`brr-ranges`](../../tests/apu/dsp_tests.c#L71) case records its range-13 output (`d=−1` produces `−2048`) as model behavior only; hardware behavior for range 13 is **Unqualified**. The manual does not establish invalid-range handling.

### M-BRR-3 — Signed nibble text and integer conversion

**Manual print-level inconsistency —** §3-2, printed 3-2-2/PDF 158, visibly prints the 4-bit two's-complement interval `−7 ~ +8`. The bit encoding gives a different mathematical bound: `1000₂` is `8−16=−8`, while `0111₂=+7`. This is a mathematical reading of the manual's stated encoding, not a hardware observation; the printed interval remains recorded as printed.

**Model convention —** do rational arithmetic before integer conversion. For example, `d=−1`, `r=0` gives `R=−1/32768`; with the repository's `2^14` scale the intermediate is `−1/2`. Truncation toward zero is `0`; floor is `−1`. Where matching the existing arithmetic-shift model convention means floor, define it with a positive denominator and bounded representable operands: `q=n/d`, `rem=n%d`, then decrement `q` when `rem<0`. Do not rely on a negative signed shift to choose rounding.

The source does not specify the repository's integerization. The current decoder's clamp-to-signed-16-bit followed by 15-bit wrap is a **Model convention** ([decoder](../../c/apu/dsp.c#L97), [model description](dsp-model.md)); neither its order nor invalid-range behavior is sourced by the manual. Use bounded wide intermediates and positive denominators, with no negative signed shifts, out-of-range signed conversions, or signed overflow. The cited portable-arithmetic support is [WG14 N1570](https://www.open-std.org/JTC1/SC22/WG14/www/docs/n1570.pdf), the **2011 committee draft**, §§6.3.1.3, 6.5, 6.5.5, and 6.5.7; exact published C17 wording is not claimed here.
