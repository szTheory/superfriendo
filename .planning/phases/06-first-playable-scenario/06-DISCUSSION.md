# Phase 6 discussion record (2026-12-02, auto-follow of synthesized recommendations)

Owner inputs (owner-direct): `docs/decisions/phase6-7-owner-batch-2026-12-02.md` and
`docs/decisions/phase6-7-owner-batch-2-2026-12-02.md` ("follow ur recs"). The decisions below are
agent syntheses of read-only lenses (emulation core, test/evidence, rights, build/toolchain, scope)
plus an adversarial pass; they are autonomous defaults for reversible choices, not owner decisions.

## D6-01 Line-latched rendering (PPU-01)
Render each visible line at its line boundary from the PPU registers as they stand then. A PPU
register write is appended to a bounded write log with its (line, horizontal) timestamp; a write at
any horizontal position takes effect from the next line boundary. This is a stated model rule, not a
hardware claim: mid-scanline effects inside one line are NOT modelled and are on the not-tested list.
Adversarial: "timestamped" without in-line effect could look like fake coverage. Mitigation: the
diagnostic asserts the log entries AND the next-line effect, with a negative control that moves the
write one line later and must change the output; the claim names the rule.
Alternative rejected: dot-accurate renderer (large, no evidence source in scope).

## D6-02 Multiply/divide (PPU-01 scenario need)
$4202/$4203 and $4204-$4206 with results at $4214-$4217 computed at write time. Hardware latency
(8 and 16 machine cycles) is not modelled; listed as not tested. Reads of the result after division
by zero follow the documented values (quotient $FFFF, remainder = dividend).

## D6-03 Mode 1 scope
BG1-BG3 in mode 1 (4bpp BG1/BG2, 2bpp BG3), 8x8 tiles, scroll registers with the documented
write-twice latch, OBJ of the two selectable sizes with priority from OAM, simple priority rule per
mode 1 table. No windows, colour math, mosaic, hires, interlace, offset-per-tile, mode 7; each is a
refusal or an unmodelled register recorded on the not-tested list.

## D6-04 HDMA
Direct and indirect tables, transfer patterns 0-4, line counter with repeat bit, executed once per
visible line at the line boundary before rendering, by writes to the existing PPU register path.
Timing against the CPU is not claimed (cycle-level DMA/HDMA is deferred TIM-01).

## D6-05 Scenario (PPU-02)
An original-asset variant, NOT labelled Castle Platformer as a compatibility claim, built with pinned
ca65/ld65 (owner batch 2) from original in-repo source. Art and tables come from small deterministic
in-repo C generators with provenance (replaces pcx2snes and python3-tmx). Semantic assertions are
WRAM values derived from the authored game logic; frame digests are repeatability only. Claim rung L4
with a not-tested list. cc65 is a build-time tool: the built ROM is a generated-build-only fixture.
Adversarial: pinned cc65 could be mistaken for a runtime dependency; the ledger row and check mark it
build-time and the required lane must not need it (ROM rebuilt only in a scheduled/owner-local row, with
the built ROM's hash recorded; the required lane replays from the generator-built copy via the existing
generated-build-only pattern if cc65 is absent -> NOT allowed to skip quietly: the row is
owner-local until the toolchain is acquired).

## D6-06 Evidence ordering
Original diagnostics (mul/div, scroll, OBJ, mode 1, HDMA, IRQ, write log) first, each with negative
controls; then scenario build; then replay with WRAM assertions and the L4 claim.

## Not decided here
G6, G7, G10, G11. Every lane or throughput window needs a one-line owner yes.
