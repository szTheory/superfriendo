# fixtures/ppu-mode0-priority/assets.spec - original PPU fixture for the Mode 0 priority, window, colour-math
# and mosaic rules (plan 59-03; MODE-19). Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1
# blob replayed by ppu_m0_fixture_apply in tests/core/ppu_cases_modes0.h. Original to this repository: every tile
# and colour is authored here; no third-party art or tool output is read. Licence Apache-2.0 (G10, provisional
# until checked before any public step).
#
# One shared 2bpp character base at byte 0x4000 (all four Mode 0 layers use BG12NBA/BG34NBA nibble 2), so each
# layer's colour comes only from its own tile index and its map entry's palette bits.
#
# Reserved address map (byte ranges are pairwise disjoint; the cases write their own map words at word range
# 0x0000-0x0FFF = bytes 0x0000-0x1FFF):
#   map words 0x0000-0x0FFF (bytes 0x0000-0x1FFF) are left unwritten for the cases: BG1 row 0 at 0x0000, BG2 row 0
#     at 0x0400, and BG3/BG4 rows 0-1 at 0x0800-0x083F (BG3SC and BG4SC share the $0800 base, and BG4VOFS=8 makes
#     BG4 read row 1).
#   char base 0x4000 (bytes 0x4000-0x409F): tile 0x000 is the transparent tile; tiles 0x001-0x008 are the eight
#     solid tiles, one per layer/priority combination, and tile 0x009 is the per-column gradient used by the window
#     and mosaic probes.
#
# The 2bpp fetch returns palette * 4 + pixel with pixel 0 transparent, so the eight solid tiles use palettes 0-3
# with pixel values 1 and 2 and the map entries supply the palette. That reaches the eight distinct CGRAM indices
# 1, 2, 5, 6, 9, 10, 13 and 14; a 0-7 palette could reach only six non-transparent colours.
#
# CGRAM: sixteen distinct 15-bit values, 0 backdrop, 1 red, 2 green, 3 blue, 4 yellow, 5 magenta, 6 cyan, 7 white,
# 8-15 the low-value greys the math case adds to.
cgram 0 0x4000
cgram 1 0x001F
cgram 2 0x03E0
cgram 3 0x7C00
cgram 4 0x03FF
cgram 5 0x7C1F
cgram 6 0x7FE0
cgram 7 0x7FFF
cgram 8 0x0421
cgram 9 0x0842
cgram 10 0x1084
cgram 11 0x2108
cgram 12 0x4210
cgram 13 0x5294
cgram 14 0x6739
cgram 15 0x7BDE
#
# Tile 0x000: transparent (every pixel 0), so a layer pointed at it contributes nothing.
solid 0x4000 0x000 2 0
#
# Tiles 0x001-0x008: pixel values 1/2 alternating. With the map-entry palette (0-3) the eight distinct CGRAM
# indices are 0x001 pixel1 pal0 -> 1, 0x002 pixel2 pal0 -> 2, 0x003 pixel1 pal1 -> 5, 0x004 pixel2 pal1 -> 6,
# 0x005 pixel1 pal2 -> 9, 0x006 pixel2 pal2 -> 10, 0x007 pixel1 pal3 -> 13, 0x008 pixel2 pal3 -> 14.
solid 0x4000 0x001 2 1
solid 0x4000 0x002 2 2
solid 0x4000 0x003 2 1
solid 0x4000 0x004 2 2
solid 0x4000 0x005 2 1
solid 0x4000 0x006 2 2
solid 0x4000 0x007 2 1
solid 0x4000 0x008 2 2
#
# Tile 0x009: per-pixel-column gradient, row 0 pixels 1,2,3,0,1,2,3,0 (pixel = (1 + column) mod 4), so a window
# mask or a mosaic block origin that moves the fetch by one column changes the CGRAM index the case reads.
grad 0x4000 0x009 2 1 1 0
