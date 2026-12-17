# fixtures/ppu-modes234-mosaic/assets.spec - original PPU fixture for the Modes 2-4 mosaic rule (plan 58-03; MODE-14).
# Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by ppu_fixture_apply in
# tests/core/ppu_cases_modes234.h. Original to this repository: every tile and colour is authored here, no third-party
# art or tool output is read. Licence Apache-2.0 (G10, provisional until checked before any public step).
#
# One per-pixel-column gradient tile per depth: pixel = (1 + column + row) mod 2^bpp, so at row 0 columns 0/1/2/3
# carry pixel values 1/2/3/4 and adjacent rows differ. A block origin that moves the fetch by one or two pixel
# columns therefore changes the CGRAM index the case reads.
#
# Reserved address map (byte ranges are pairwise disjoint; the cases write their own map words at 0x0000-0x0FFF):
#   Mode 2 BG1 4bpp, char base 0x2000 (BG12NBA low nibble 1): tile 0x100 at 0x4000-0x401F.
#   Mode 2/3 BG2 4bpp, char base 0x6000 (nibble 3): tile 0x200 at 0xA000-0xA01F.
#   Mode 3/4 BG1 8bpp, char base 0x0000 (nibble 0): tile 0x200 at 0x8000-0x803F.
#   Mode 4 BG2 2bpp, char base 0x6000 (nibble 3): tile 0x300 at 0x9000-0x900F (2bpp wraps mod 4, so column 3 is
#     pixel 0 = transparent; the Mode 4 BG2 HOFS control relies on that documented wrap).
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
# Mode 2 BG1 4bpp at char base 0x2000, tile 0x100: row 0 pixels 1..8 -> CGRAM 1..8.
grad 0x2000 0x100 4 1 1 1
#
# Mode 2/3 BG2 4bpp at char base 0x6000, tile 0x200: the same gradient at 4bpp.
grad 0x6000 0x200 4 1 1 1
#
# Mode 3/4 BG1 8bpp at char base 0x0000, tile 0x200: the 8bpp pixel is the CGRAM index.
grad 0x0000 0x200 8 1 1 1
#
# Mode 4 BG2 2bpp at char base 0x6000, tile 0x300: row 0 pixels 1,2,3,0,1,2,3,0 -> CGRAM 1,2,3,transparent,...
grad 0x6000 0x300 2 1 1 1
