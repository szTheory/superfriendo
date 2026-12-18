# DMA/HDMA control decode audit (Phase 64)

This file records, field by field, what the readable documentation says about every
general-DMA and HDMA control register that the model decodes, and what the model does
with it (`c/core/sys.c`, cited by `file:line`). It was written for AUDIT-01 and AUDIT-03.
The sources read were the snes.nesdev.org `DMA_registers` and `HDMA` pages and the
fullsnes `$43n0`/`$43xA` text; everything below is in the executor's own words, no source
text or table is copied, and nothing fetched is stored in the repository. Every verdict
means the model matches the best available source, and nothing here was observed on
hardware.

## Sources and what was read

| Source | Identity | What was read |
|--------|----------|---------------|
| S: snes.nesdev.org `DMA_registers` | `https://snes.nesdev.org/wiki/DMA_registers` | the `$43n0`-`$43n6` and `$420B` layout, the address-adjust meanings, the transfer-pattern lengths and per-byte B-bus offsets, and the "DMA only" and "unused" notes on the `$43n0` bits |
| H: snes.nesdev.org `HDMA` | `https://snes.nesdev.org/wiki/HDMA` | the `$43n0` direction and indirect bits, the "DMA only" address-adjust note, the table-entry format, the indirect-pointer format, the counter/repeat byte, `$420C`, and the "first entry at the end of scanline 0" statement |
| F: fullsnes (Martin Korth) | `https://problemkaputt.de/fullsnes.htm` | the `$43n0` bit layout ("4-3 A-BUS Address Step (0=Increment, 2=Decrement, 1/3=Fixed) (DMA only)"), the generic bit-7 direction wording, and the `$43nA` counter byte |

The fullsnes page is long; the `$43n0` text quoted above was read from its first portion,
and the "step is always incrementing for HDMA" statement is corroborated by the model
comment and the HDMA page.

Verdicts: `matches` (the model matches the best available source), `matches (ignored as
documented)` (the documentation says the field has no effect here and the model ignores it
too), `model choice — not_tested` (the model picks a rule the documentation does not
settle, and the chosen rule has no required-lane case that compares it against hardware),
and `not_tested` (an unexercised residual on an otherwise matching row). No row below is
`DISAGREE`, and no row carries a bare `correct` verdict.

## Rows

The general-DMA rows come first, then the general-DMA model choices, then the HDMA rows;
the order is fixed and is not re-sorted.

| Field | Register.bits | Documented meaning (source) | Model behaviour (file:line) | Verdict | Evidence |
|-------|---------------|-----------------------------|-----------------------------|---------|----------|
| Direction | `$43n0` bit 7 | 0 = A-to-B, 1 = B-to-A (S, F) | `if ((control & 0x80u) == 0u)` reads A and writes B, else reads B and writes A (`c/core/sys.c:3167-3175`) | matches | `s0.dma-transfer` 0x81 B-to-A block |
| Indirect | `$43n0` bit 6 | indirect pointer, HDMA only (S, F) | general DMA never consults bit 6; only the HDMA path reads it (`c/core/sys.c:2381-2385`, `c/core/sys.c:2421-2426`) | matches (ignored as documented) | `dma.adjust-unused-bits` 0x40 and `dma.fixed-vram` 0x49 leave bit 6 set with no general-DMA effect |
| Unused | `$43n0` bit 5 | unused (S, F) | the adjust mask is `(control >> 3) & 3u`, so bit 5 is never consulted (`c/core/sys.c:3187`) | matches (ignored as documented) | `dma.adjust-unused-bits` 0x20 and `dma.fixed-vram` 0x29 |
| Address adjust | `$43n0` bits 4-3 | `00` increment, `01`/`11` fixed, `10` decrement, general DMA only (S, F) | `adjust = (control >> 3) & 3u;` then `+1` for 0, `-1` for 2, unchanged for 1/3 (`c/core/sys.c:3187-3191`) | matches | `dma.fixed-vram` 0x09/0x19, `dma.fixed-oam` 0x08/0x18, `dma.decrement` 0x11/0x10, `dma.adjust-unused-bits` 0x20/0x40; mutants `sys-dma-adjust-superseded`, `sys-dma-adjust-3-fixed` |
| Transfer pattern | `$43n0` bits 2-0 | lengths 1/2/2/4/4/4/2/4 and the per-byte B-bus offsets of the documented table (S, F) | `k_snes_dma_pattern_length` = `{1,2,2,4,4,4,2,4}` and `k_snes_dma_pattern_offsets` (`c/core/sys.c:2365-2368`); `mode = control & 7u` (`c/core/sys.c:3161`) | matches | `s0.dma-transfer` loops all eight modes |
| B-bus address | `$43n1` | B-bus address low byte; the pattern offset is added (S, F) | `b_addr = 0x002100u | ((snes_dma_regs[channel][1] + pattern_offset) & 0xFFu)` (`c/core/sys.c:3166`) | matches | every `dma.*` case; `s0.dma-transfer` |
| A-bus address | `$43n2`/`$43n3` + `$43n4` | A1T low/high plus A1B bank form a 24-bit address (S, F) | `a_offset = [2] | ([3] << 8)`; `a_addr = (([4] & 0xFFu) << 16) | a_offset` (`c/core/sys.c:3164-3165`) | matches | every `dma.*` case |
| Byte count | `$43n5`/`$43n6` | DAS; zero means 65,536 (S, F) | `count = [5] | ([6] << 8)`; `remaining = count == 0u ? 65536u : count` (`c/core/sys.c:3077-3078`, `c/core/sys.c:3103`) | matches | `s0.dma-stall`, `s0.dma-boundary` |
| Trigger | `$420B` | writing a bit starts that channel (S, F) | `s->snes_dma_pending_mask |= data & 0xFFu` (`c/core/sys.c:2559`) | matches | every `dma.*` case |
| A-bus MMIO overlap | `$43n2`-`$43n4` | the documentation does not forbid an A-bus address inside `$2000-$5FFF` (S, F) | the A-bus read goes through the device path and is not refused (`c/core/sys.c:3168`, `c/core/sys.c:3172`) | model choice — not_tested | no required-lane case points the A-bus at MMIO; a device-register side effect is unobserved |
| Trigger on an HDMA-enabled channel | `$420B` vs `$420C` | the two enable masks are documented independently (S, H) | a `$420B` trigger does not consult `snes_hdma_enable` and is not refused (`c/core/sys.c:2559`, `c/core/sys.c:2571`) | model choice — not_tested | no required-lane case triggers a general DMA on a channel that is also HDMA-enabled |
| Register power-on defaults | `$4300`-`$437F` | the documentation states no power-on values (S) | every DMA register powers on as a model zero (`c/core/sys.c:270`) | model choice — not_tested | no required-lane case reads a DMA register before its first write |
| HDMA direction | `$43n0` bit 7 | 0 = A-to-B, 1 = B-to-A; the direction field is generic and is not stated to exclude HDMA (H, F) | frame-start refusal: `if ((snes_dma_regs[c][0] & 0x80u) != 0u) continue;` (`c/core/sys.c:2398`) | model choice — not_tested | `ppu.hdma-btoa` (refusal plus a direction-bit-clear control); the documentation defines bit 7 generically and does not state that B-to-A HDMA is unsupported, so the refusal is a model rule, not a documented exclusion |
| HDMA indirect | `$43n0` bit 6 | an indirect channel reads a two-byte data pointer from the table (H, F) | `if ((control & 0x40u) != 0u)` reads the two-byte pointer from `$43n5/6` and bank `$43n7` (`c/core/sys.c:2381-2385`, `c/core/sys.c:2421-2426`) | matches | `ppu.hdma-indirect`, `ppu.hdma-indirect-latch` |
| HDMA bits 4-3 | `$43n0` bits 4-3 | address adjust applies to general DMA only (H, F) | HDMA never consults bits 4-3; the table step is always `at + 1` (`c/core/sys.c:2424`, `c/core/sys.c:2430`) | matches (ignored as documented) | the documentation settles the meaning; no required-lane HDMA case sets bits 4-3, so the ignored field has no in-lane exercise |
| HDMA bit 5 | `$43n0` bit 5 | unused (S, F) | HDMA uses `control & 7u` and `control & 0x40u` only (`c/core/sys.c:2414-2418`) | matches (ignored as documented) | the documentation settles the meaning; no required-lane HDMA case sets bit 5, so the ignored bit has no in-lane exercise |
| HDMA pattern | `$43n0` bits 2-0 | the same pattern table as general DMA (H, F) | the shared `k_snes_dma_pattern_length`/`_offsets` table (`c/core/sys.c:2416-2418`) | matches | `ppu.hdma-patterns` |
| HDMA BBAD | `$43n1` | B-bus register low byte plus the pattern offset (H) | `0x2100u | ((snes_dma_regs[c][1] + k_snes_dma_pattern_offsets[mode][i]) & 0xFFu)` (`c/core/sys.c:2435`) | matches | `ppu.hdma-patterns` |
| HDMA table start/bank | `$43n2`/`$43n3`, `$43n4` | A2A low/high plus A2B bank (H, F) | `snes_dma_regs[c][8] = [2]; [9] = [3]`; the table bank is `[4]` (`c/core/sys.c:2372`, `c/core/sys.c:2400-2401`) | matches | `ppu.hdma-*` |
| HDMA indirect address/bank | `$43n5`/`$43n6`, `$43n7` | the data pointer low/high plus its bank, which does not change (H) | `[5]/[6]` and `[7]` (`c/core/sys.c:2382-2383`, `c/core/sys.c:2422-2426`) | matches | `ppu.hdma-indirect`, `ppu.hdma-indirect-latch` |
| HDMA current address | `$43n8`/`$43n9` | the current table address, which advances (H) | `[8]/[9]` advanced past the header or pointer (`c/core/sys.c:2373`, `c/core/sys.c:2387-2388`, `c/core/sys.c:2428-2432`) | matches | `ppu.hdma-*` |
| HDMA counter/repeat | `$43nA` | bit 7 repeat, bits 6-0 count; zero stops the channel (H, F) | `counter & 0x80u` sets the per-line flag; `left = (counter - 1u) & 0x7Fu` (`c/core/sys.c:2376`, `c/core/sys.c:2438-2442`) | matches | `ppu.hdma-counter`, `ppu.hdma-linecount` |
| HDMA enable | `$420C` | the HDMAEN channel mask (H) | `s->snes_hdma_enable = data & 0xFFu` (`c/core/sys.c:2571`) | matches | `ppu.hdma-channels` |
| HDMA per-line transfer | `$43n0`-`$43nA` | one entry per visible line, first entry at the end of scanline 0 (H) | `snes_hdma_line` runs for `next_line < 224` after `snes_hdma_init` at line 0 (`c/core/sys.c:2731-2735`, `c/core/sys.c:2407-2444`) | model choice — not_tested | `ppu.hdma-*`; the model transfers on visible lines 0-223 only and one line early relative to the documented first entry at the end of scanline 0, and neither timing detail is compared against hardware |

## What the table does and does not settle

- The direction, address-adjust, transfer-pattern, B-bus, A-bus, byte-count and trigger rows
  are the ones the `dma.*` cases rely on; the HDMA indirect, pattern, BBAD, table, current
  address, counter and enable rows are the ones the `ppu.hdma-*` cases rely on.
- The HDMA direction row, the HDMA per-line-transfer row, the general-DMA A-bus-MMIO and
  HDMA-enabled-trigger rows, and the power-on-defaults row are model choices, each recorded
  `model choice — not_tested` with its exact residual in the Evidence column.
- The two HDMA "ignored as documented" rows rest on the documentation's "DMA only" and
  "unused" notes, not on a required-lane case that sets those bits on an HDMA channel.
- Nothing here is a hardware observation, an accuracy statement or a compatibility claim.
