# fixtures/ppu-obj-priority/assets.spec - original PPU fixture for the per-mode OBJ composition order (plan 60-03;
# OBJ-01). Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by
# ppu_fixture_apply in tests/core/ppu_cases_obj.h. Original to this repository: every tile and colour is authored
# here; no third-party art or tool output is read. Licence Apache-2.0 (G10, provisional until checked before any
# public step).
#
# The four cases render Modes 0, 2, 3 and 4 with TM=$11 (BG1 + OBJ), OBSEL=$00 (8x8 small size, 16x16 large) and
# BG1SC=$04 (map at word $0400, clear of the OBJ tiles at byte 0). Each case writes its own map words. The byte
# ranges are disjoint: the OBJ 4bpp tiles at byte 0 (tile n at n * 32), the Mode 0 BG1 2bpp tile 0x10 at byte
# $4100, the Mode 2 BG1 4bpp tile 0x10 at byte $4200 and the Mode 3/4 BG1 8bpp tile 0x10 at byte $6400.
#
# CGRAM: 0 backdrop, OBJ palette 0 pixel values 1..6 at 129..134 (128 + palette*16 + pixel), OBJ palette 1 pixel 1
# at 145, and CGRAM 17 = GREEN for the BG1 pixels (Mode 2 palette 4 * 16 + pixel 1, Mode 0 palette 4 * 4 + pixel 1,
# Mode 3/4 the 8bpp index 0x11).
cgram 0 0x4000
cgram 129 0x001F
cgram 130 0x03E0
cgram 131 0x7C00
cgram 132 0x03FF
cgram 133 0x7C1F
cgram 134 0x7FE0
cgram 145 0x0010
cgram 17 0x03E0
#
# OBJ 4bpp tiles at byte base 0: tile 0 solid pixel 1 (RED), tile 1 solid pixel 2 (GREEN), tile 2 top-left pixel 5
# (MAGENTA, the asymmetric tile), tile 3 solid pixel 6 (CYAN), tile 16 solid pixel 3 (BLUE), tile 17 solid pixel 4
# (YELLOW). Mode 2 names tile 0 (sprite 0, RED), tile 3 (sprite 1, CYAN) and tile 16 (sprite 2, BLUE); Mode 0 names
# tile 0 for both contested sprites; Modes 3 and 4 name tile 0, tile 3 and tile 16.
solid 0 0 4 1
solid 0 1 4 2
corner 0 2 4 5
solid 0 3 4 6
solid 0 16 4 3
solid 0 17 4 4
#
# BG1 tiles, each solid pixel 1 (Mode 0/2) or index 0x11 = 17 (Mode 3/4). The Mode 2 BG1 is 4bpp at byte $4000, so
# tile 0x10 is fetched at $4200; the Mode 0 BG1 is 2bpp at the same character base, so tile 0x10 is fetched at
# $4100 (the same tile number reads different bytes at the other depth, so both are authored); the Mode 3/4 BG1 is
# 8bpp at byte $6000 (BG12NBA=$03), so tile 0x10 is fetched at $6400.
solid 0x4000 0x10 4 1
solid 0x4000 0x10 2 1
solid 0x6000 0x10 8 0x11
