# fixtures/ppu-modes234-map64/assets.spec - original PPU fixture for the Modes 2-4 64x64 map rule (plan 58-02; MODE-13).
# Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by ppu_fixture_apply in
# tests/core/ppu_cases_modes234.h. Original to this repository: every tile and colour is authored here, no third-party
# art or tool output is read. Licence Apache-2.0 (G10, provisional until checked before any public step).
#
# Reserved address map (byte ranges are pairwise disjoint; the cases write their own map words at 0x0000-0x0FFF):
#   Mode 2 BG1 4bpp, char base 0x2000 (BG12NBA low nibble 1): tiles 0x100-0x103 at 0x4000-0x407F and the 16x16
#     quadrant tiles 0x110/0x111 at 0x4200-0x423F.
#   Mode 3/4 BG1 8bpp, char base 0x0000 (nibble 0): tiles 0x200-0x203 at 0x8000-0x80FF and the 16x16 quadrant
#     tiles 0x210/0x211 at 0x8400-0x847F.
# The same 8x8 planar encoding serves the 8x8 map probes and the 16x16 quadrant rule (the base cell's +1/+16/+17
# quadrants are the next tiles in tile-index space).
#
# CGRAM: 0 backdrop, 1 red, 2 green, 3 blue, 4 yellow.
cgram 0 0x4000
cgram 1 0x001F
cgram 2 0x03E0
cgram 3 0x7C00
cgram 4 0x03FF
#
# Mode 2 BG1 4bpp at char base 0x2000: the four screen tiles and the 16x16 BL/BR quadrant tiles.
solid 0x2000 0x100 4 1
solid 0x2000 0x101 4 2
solid 0x2000 0x102 4 3
solid 0x2000 0x103 4 4
solid 0x2000 0x110 4 1
solid 0x2000 0x111 4 2
#
# Mode 3/4 BG1 8bpp at char base 0x0000: the four screen tiles and the 16x16 BL/BR quadrant tiles.
solid 0x0000 0x200 8 1
solid 0x0000 0x201 8 2
solid 0x0000 0x202 8 3
solid 0x0000 0x203 8 4
solid 0x0000 0x210 8 1
solid 0x0000 0x211 8 2
