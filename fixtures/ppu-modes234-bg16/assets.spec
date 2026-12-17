# fixtures/ppu-modes234-bg16/assets.spec - original PPU fixture for the Modes 2-4 16x16 cell rule (plan 58-02; MODE-12).
# Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by ppu_fixture_apply in
# tests/core/ppu_cases_modes234.h. Original to this repository: every tile and colour is authored here, no third-party
# art or tool output is read. Licence Apache-2.0 (G10, provisional until checked before any public step).
#
# Reserved address map (byte ranges are pairwise disjoint; the cases write their own map words at 0x0000-0x0FFF):
#   Mode 2 BG1 4bpp, char base 0x2000 (BG12NBA low nibble 1): base cell tile 0x080 (quadrants 0x081/0x090/0x091) at
#     0x3000-0x323F, tile 0x000 at 0x2000-0x201F, tiles 0x00F/0x010 at 0x21E0-0x221F, wrap base tile 0x3FF at
#     0x9FE0-0x9FFF.
#   Mode 2/3 BG2 4bpp, char base 0x6000 (nibble 3): tile 0x200 (quadrants 0x201/0x210/0x211) at 0xA000-0xA23F.
#   Mode 3/4 BG1 8bpp, char base 0x0000 (nibble 0): tile 0x200 (quadrants 0x201/0x210/0x211) at 0x8000-0x847F and the
#     8x8 changed-size fallback tile 0x180 at 0x6000-0x603F.
#   Mode 4 BG2 2bpp, char base 0x6000 (nibble 3): tile 0x300 (quadrants 0x301/0x310/0x311) at 0x9000-0x911F and the
#     8x8 changed-size fallback tile 0x100 at 0x7000-0x700F.
# The 8x8 changed-size fallbacks live at tile 0 at their own char base: the 8x8 control reads an empty map word
# (tile 0), so the bytes there double as tile 0 for the shallower depth. The 8bpp fallback 0x180 at 0x6000 is also
# 4bpp tile 0 at 0x6000 (the same 32 planar bytes read at 4bpp), so one record serves both depths.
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
# Mode 2 BG1 4bpp at char base 0x2000. The map entry 0x0080 names tile 0x080 as the top-left quadrant; the other
# quadrants are 0x081 (top-right), 0x090 (bottom-left) and 0x091 (bottom-right). Tile 0x000 is the changed-size
# control's map column 1 entry and the 0x400 wrap's top-right quadrant; tiles 0x00F/0x010 are the wrap's
# bottom-left/bottom-right quadrants; tile 0x3FF is the wrap base.
solid 0x2000 0x080 4 1
solid 0x2000 0x081 4 2
solid 0x2000 0x090 4 3
solid 0x2000 0x091 4 4
solid 0x2000 0x000 4 5
solid 0x2000 0x00F 4 6
solid 0x2000 0x010 4 7
solid 0x2000 0x3FF 4 1
#
# Mode 2/3 BG2 4bpp at char base 0x6000. The map entry 0x0200 names tile 0x200 as the top-left quadrant; the other
# quadrants are 0x201/0x210/0x211 at 0xA000-0xA23F.
solid 0x6000 0x200 4 1
solid 0x6000 0x201 4 2
solid 0x6000 0x210 4 3
solid 0x6000 0x211 4 4
#
# Mode 3/4 BG1 8bpp at char base 0x0000. The map entry 0x0200 names tile 0x200 as the top-left quadrant; the other
# quadrants are 0x201/0x210/0x211 at 0x8000-0x847F. Tile 0x180 at 0x6000-0x603F is the 8x8 changed-size fallback
# (the 8x8 control reads an empty map word, tile 0, which is the same 32 planar bytes at 4bpp).
solid 0x0000 0x200 8 1
solid 0x0000 0x201 8 2
solid 0x0000 0x210 8 3
solid 0x0000 0x211 8 4
solid 0x0000 0x180 8 5
#
# Mode 4 BG2 2bpp at char base 0x6000. The map entry 0x0300 names tile 0x300 as the top-left quadrant; the other
# quadrants are 0x301/0x310/0x311 at 0x9000-0x911F. Tile 0x100 at 0x7000-0x700F is the 8x8 changed-size fallback.
# 2bpp has only three non-transparent pixel values, so the bottom-right quadrant repeats the top-left colour.
solid 0x6000 0x300 2 1
solid 0x6000 0x301 2 2
solid 0x6000 0x310 2 3
solid 0x6000 0x311 2 1
solid 0x6000 0x100 2 3
