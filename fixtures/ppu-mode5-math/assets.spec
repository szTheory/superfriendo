# fixtures/ppu-mode5-math/assets.spec - original PPU fixture for the Mode 5 fixed-colour colour-math rule (plan 58-04; MODE-16).
# Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by ppu_fixture_apply in
# tests/core/ppu_cases_modes234.h. Original to this repository: every tile and colour is authored here, no third-party
# art or tool output is read. Licence Apache-2.0 (G10, provisional until checked before any public step).
#
# Mode 5 is forced hires: BG1 is 4bpp on the main (odd) hires pixel and BG2 is 2bpp on the sub (even) hires pixel.
# The case (ppu.mode5-color-math) needs one solid main tile (palette 0 pixel 1 -> CGRAM 1) and one solid sub tile
# (palette 0 pixel 3 -> CGRAM 3), so the main pixel reads RED and the even/sub pixel reads BLUE and the two
# parities can never be confused.
#
# Reserved address map (byte ranges are pairwise disjoint; the case writes its own map words at 0x0000/0x0400):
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
# BG1 4bpp main tile 1: solid pixel 1 -> palette 0 * 16 + 1 = CGRAM 1 RED.
solid 0x4000 1 4 1
#
# BG2 2bpp sub tile 1: solid pixel 3 -> palette 0 * 4 + 3 = CGRAM 3 BLUE.
solid 0x6000 1 2 3
