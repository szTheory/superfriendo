# fixtures/ppu-mode0-layers/assets.spec - original PPU fixture for the Mode 0 four-layer, scroll, 16x16 and
# 64x64 rules (plan 59-02; MODE-18). Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob
# replayed by ppu_m0_fixture_apply in tests/core/ppu_cases_modes0.h. Original to this repository: every tile and
# colour is authored here; no third-party art or tool output is read. Licence Apache-2.0 (G10, provisional until
# checked before any public step).
#
# Reserved address map (byte ranges are pairwise disjoint; the cases write their own map words at word range
# 0x0000-0x0FFF = bytes 0x0000-0x1FFF):
#   BG1 2bpp, char base 0x2000 (BG12NBA low nibble 1): tile 0x010 at 0x2100-0x210F (the scroll probe's solid tile;
#     tile 0x000 at 0x2000-0x200F is left empty) and tile 0x011 at 0x2110-0x211F (the 64x64 screen-3 tile).
#   BG2 2bpp, char base 0x4000 (BG12NBA high nibble 2): tile 0x020 at 0x4200-0x420F.
#   BG3 2bpp, char base 0x6000 (BG34NBA low nibble 3): tile 0x005 at 0x6050-0x605F (the 8x8 changed-size fallback)
#     and the 16x16 quadrants 0x080/0x081/0x090/0x091 at 0x6800-0x691F.
#   BG4 2bpp, char base 0x8000 (BG34NBA high nibble 4): the red row-0 tile 0x000 at 0x8000-0x800F and the green
#     row-1 tile 0x001 at 0x8010-0x801F; tile 0x002 at 0x8020-0x802F and tile 0x080 at 0x8800-0x880F are left
#     empty (transparent) for the cleared-row control and for BG4's view of BG3's shared map entry.
#
# CGRAM: 0 backdrop, 1 red, 2 green, 3 blue, 4 yellow, 5 magenta, 6 cyan, 7 white.
cgram 0 0x4000
cgram 1 0x001F
cgram 2 0x03E0
cgram 3 0x7C00
cgram 4 0x03FF
cgram 5 0x7C1F
cgram 6 0x7FE0
cgram 7 0x7FFF
#
# BG1 2bpp at char base 0x2000: tile 0x010 (red) is the scroll probe's solid tile; tile 0x011 (green) is the
# 64x64 screen-3 map's tile; tile 0x000 is left empty so the HOFS=8 probe reads the backdrop.
solid 0x2000 0x010 2 1
solid 0x2000 0x011 2 2
#
# BG2 2bpp at char base 0x4000: tile 0x020 (green) is the per-layer-enable probe's tile.
solid 0x4000 0x020 2 2
#
# BG3 2bpp at char base 0x6000: tile 0x005 (blue) is the 8x8 changed-size fallback; the 16x16 cell's stored
# top-left entry names tile 0x080 (red) and the other quadrants are 0x081 (green), 0x090 (blue) and 0x091 (red,
# repeating the top-left colour: 2bpp has only three non-transparent pixel values, so four distinct quadrant
# colours are not expressible with one shared palette).
solid 0x6000 0x005 2 3
solid 0x6000 0x080 2 1
solid 0x6000 0x081 2 2
solid 0x6000 0x090 2 3
solid 0x6000 0x091 2 1
#
# BG4 2bpp at char base 0x8000: map row 0's tile 0x000 is red and map row 1's tile 0x001 is green, so a VOFS=8
# write shifts the sampled row from red to green.
solid 0x8000 0x000 2 1
solid 0x8000 0x001 2 2
