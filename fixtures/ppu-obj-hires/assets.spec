# fixtures/ppu-obj-hires/assets.spec - original PPU fixture for the 256-dot OBJ at the hires column in Modes 5/6
# (plan 60-04; OBJ-01, OBJ-02). Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob
# replayed by ppu_fixture_apply in tests/core/ppu_cases_obj.h. Original to this repository: every tile and colour is
# authored here; no third-party art or tool output is read. Licence Apache-2.0 (G10, provisional until checked before
# any public step).
#
# Both cases render Modes 5 and 6 with OBJ enabled on both parities, OBSEL=$00 (8x8 small size, 16x16 large) and
# write their own map words. The byte ranges are disjoint: the six OBJ 4bpp tiles at byte 0 (tile n at n * 32), the
# BG1 4bpp tile 0x10 at byte $4000 (fetched at $4200) and the BG2 2bpp tile 0x10 at byte $6000 (fetched at $6100).
#
# CGRAM: 0 backdrop, OBJ palette 0 pixel values 1..6 at 129..134 (128 + palette*16 + pixel), OBJ palette 1 pixel 1
# at 145, BG1 palette 1 pixel 1 at 17 = GREEN (Mode 5 4bpp and Mode 6 4bpp index 0x11) and BG2 palette 2 pixel 1 at
# 9 = MAGENTA (Mode 5 2bpp).
cgram 0 0x4000
cgram 9 0x7C1F
cgram 17 0x03E0
cgram 129 0x001F
cgram 130 0x03E0
cgram 131 0x7C00
cgram 132 0x03FF
cgram 133 0x7C1F
cgram 134 0x7FE0
cgram 145 0x0010
#
# OBJ 4bpp tiles at byte base 0: tile 0 solid pixel 1 (RED), tile 1 solid pixel 2 (GREEN), tile 2 top-left pixel 5
# (MAGENTA, the asymmetric tile), tile 3 solid pixel 6 (CYAN), tile 16 solid pixel 3 (BLUE), tile 17 solid pixel 4
# (YELLOW). The main sprite names tile 0; the backdrop-rank control's second sprite names tile 3.
solid 0 0 4 1
solid 0 1 4 2
corner 0 2 4 5
solid 0 3 4 6
solid 0 16 4 3
solid 0 17 4 4
#
# BG1 4bpp tile 0x10 at byte $4000, solid pixel 1 -> palette 1 -> CGRAM 17 GREEN (fetched at $4200).
solid 0x4000 0x10 4 1
#
# BG2 2bpp tile 0x10 at byte $6000, solid pixel 1 -> palette 2 -> CGRAM 9 MAGENTA (fetched at $6100).
solid 0x6000 0x10 2 1
