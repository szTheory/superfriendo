# fixtures/ppu-modes234-opt-left/assets.spec - original PPU fixture for the two-rule leftmost OPT exception
# (plan 58-03; MODE-15). Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by
# ppu_fixture_apply in tests/core/ppu_cases_modes234.h. Original to this repository: every tile, map word and colour
# is authored here, no third-party art or tool output is read. Licence Apache-2.0 (G10, provisional until checked
# before any public step).
#
# The documented rule (snes.nesdev.org/wiki/Offset-per-tile): the leftmost column of tiles is not affected by the
# offsets, and the 0th entry applies instead to the second visible column. Visible column N therefore reads table
# entry N-1. With 16x16 cells the visible column is x >> 4 (cell-origin sampling; the per-8-pixel alternative is not
# tested).
#
# Reserved address map (byte ranges are pairwise disjoint; the map words below are the only VRAM words written):
#   Mode 2/4 BG1 4bpp, char base 0x2000 (BG12NBA low nibble 1): 8x8 column tiles 0x200-0x204 at 0x6000-0x609F and
#     the 16x16 sub-scene cells 0x110/0x111 at 0x4200, 0x120/0x121 at 0x4400 and 0x130/0x131 at 0x4600. The same tile
#     numbers name the 8bpp tiles below, so one BG1 map row serves both depths.
#   Mode 3/4 BG1 8bpp, char base 0x0000 (nibble 0): 8x8 column tiles 0x200-0x204 at 0x8000-0x813F.
#   Mode 2/3 BG2 4bpp, char base 0x6000 (nibble 3): 8x8 column tiles 0x300-0x304 at 0xC000-0xC09F.
#   Mode 4 BG2 2bpp, char base 0x6000 (nibble 3): 8x8 column tiles 0x300-0x304 at 0x9000-0x904F (2bpp has three
#     non-transparent values, so columns 0 and 3 share pixel 1 and columns 2 and 4 share pixel 3). The same tile
#     numbers name the 4bpp BG2 tiles, so one BG2 map row serves both depths.
#
# Map words: BG1 row 0 columns 0-4 = tiles 0x200-0x204 (palette 0), BG2 row 0 columns 0-4 = tiles 0x300-0x304, the
# BG3 OPT table at word 0x0800 (entry 0 = BG1 H 8, entry 1 = BG1 H 16, entry 2 = BG2 H 8, and a vertical BG1 entry at
# word 0x0827 that the cases leave unasserted), and the 16x16 sub-scene map at word 0x0C00: cell columns 0/1/2 =
# tiles 0x110/0x120/0x130, with words 0x0C03 and 0x0C04 mirroring cells 1 and 2 so the 8x8-shift mutant reads the
# same entry as the 16x16 shift.
#
# CGRAM: 0 backdrop, 1 red, 2 green, 3 blue, 4 yellow, 5 magenta, 6 cyan, 7 white, 8 a distinct dark grey.
cgram 0 0x4000
cgram 1 0x001F
cgram 2 0x03E0
cgram 3 0x7C00
cgram 4 0x03FF
cgram 5 0x7C1F
cgram 6 0x7FE0
cgram 7 0x7FFF
cgram 8 0x0421
#
# Mode 2/4 BG1 4bpp at char base 0x2000: five distinct 8x8 column tiles (0x200-0x204 at 0x6000-0x609F) and the
# 16x16 sub-scene cells.
solid 0x2000 0x200 4 1
solid 0x2000 0x201 4 2
solid 0x2000 0x202 4 3
solid 0x2000 0x203 4 4
solid 0x2000 0x204 4 5
solid 0x2000 0x110 4 1
solid 0x2000 0x111 4 2
solid 0x2000 0x120 4 3
solid 0x2000 0x121 4 4
solid 0x2000 0x130 4 5
solid 0x2000 0x131 4 6
#
# Mode 3/4 BG1 8bpp at char base 0x0000: five distinct 8x8 column tiles (the 8bpp pixel is the CGRAM index).
solid 0x0000 0x200 8 1
solid 0x0000 0x201 8 2
solid 0x0000 0x202 8 3
solid 0x0000 0x203 8 4
solid 0x0000 0x204 8 5
#
# Mode 2/3 BG2 4bpp at char base 0x6000: five distinct 8x8 column tiles (0x300-0x304 at 0xC000-0xC09F).
solid 0x6000 0x300 4 1
solid 0x6000 0x301 4 2
solid 0x6000 0x302 4 3
solid 0x6000 0x303 4 4
solid 0x6000 0x304 4 5
#
# Mode 4 BG2 2bpp at char base 0x6000: five distinct 8x8 column tiles.
solid 0x6000 0x300 2 1
solid 0x6000 0x301 2 2
solid 0x6000 0x302 2 3
solid 0x6000 0x303 2 1
solid 0x6000 0x304 2 3
#
# BG1 row 0 columns 0-4 (word 0x0000-0x0004) and BG2 row 0 columns 0-4 (word 0x0400-0x0404).
mapword 0x0000 0x0200
mapword 0x0001 0x0201
mapword 0x0002 0x0202
mapword 0x0003 0x0203
mapword 0x0004 0x0204
mapword 0x0400 0x0300
mapword 0x0401 0x0301
mapword 0x0402 0x0302
mapword 0x0403 0x0303
mapword 0x0404 0x0304
#
# BG3 OPT table at word 0x0800: H entry 0 (BG1 +8), H entry 1 (BG1 +16), H entry 2 (BG2 +8), and a vertical BG1
# entry at V row column 7 (word 0x0827) that no asserted column reaches.
mapword 0x0800 0x2008
mapword 0x0801 0x2010
mapword 0x0802 0x4008
mapword 0x0827 0x2008
#
# 16x16 sub-scene map at word 0x0C00: cell columns 0/1/2 = tiles 0x110/0x120/0x130; words 0x0C03/0x0C04 mirror
# cells 1/2 for the 8x8-shift control.
mapword 0x0C00 0x0110
mapword 0x0C01 0x0120
mapword 0x0C02 0x0130
mapword 0x0C03 0x0120
mapword 0x0C04 0x0130
