# fixtures/ppu-modes56-mosaic/assets.spec - original PPU fixture for the Mode 5/6 source-domain mosaic rule (plan 58-04; MODE-17).
# Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by ppu_fixture_apply in
# tests/core/ppu_cases_modes234.h. Original to this repository: every tile and colour is authored here, no third-party
# art or tool output is read. Licence Apache-2.0 (G10, provisional until checked before any public step).
#
# Mode 5 is forced hires with BG1 4bpp on the main (odd) pixel and BG2 2bpp on the sub (even) pixel; Mode 6 is
# forced hires with BG1 4bpp on both parities (the case enables only the main screen). One per-pixel-column gradient
# tile per depth: pixel = (1 + column + row) mod 2^bpp, so row 0 columns 0/1/2/3 carry 1/2/3/4 at 4bpp and 1/2/3/0
# at 2bpp. A mosaic origin that moves the fetch by one or two source columns (or by one or two source rows) changes
# the CGRAM index the case reads.
#
# Reserved address map (byte ranges are pairwise disjoint; the cases write their own map words at 0x0000/0x0400):
#   BG1 4bpp main, char base 0x4000 (BG12NBA low nibble 2): tile 1 at 0x4020-0x403F.
#   BG2 2bpp sub, char base 0x6000 (BG12NBA high nibble 3): tile 1 at 0x6010-0x601F.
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
# BG1 4bpp main tile 1: pixel = (1 + column + row) mod 16 -> row 0 CGRAM 1..8, row 2 starts at 3, row 4 at 5.
grad 0x4000 1 4 1 1 1
#
# BG2 2bpp sub tile 1: pixel = (1 + column + row) mod 4 -> row 0 CGRAM 1,2,3,transparent.
grad 0x6000 1 2 1 1 1
