# fixtures/ppu-obj-limits/assets.spec - original PPU fixture for the 32-sprite range limit and the 34-tile time-over
# budget (plan 60-02; OBJ-04, OBJ-05). Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob
# replayed by ppu_fixture_apply (through ppu_obj_fixture_machine) in tests/core/ppu_cases_obj.h. Original to this
# repository: every tile and colour is authored here; no third-party art or tool output is read. Licence Apache-2.0
# (G10, provisional until checked before any public step).
#
# The two cases render Mode 1 with OBSEL=$00 (8x8 small size, 16x16 large size) and TM=$10 (OBJ only), so the only
# reads are the OBJ palette entries and the 4bpp OBJ tiles at name-table base 0 (tile n at byte n * 32). The bytes
# are the same set as fixtures/ppu-obj-rotation/assets.spec: ppu.obj-timeover names tile 1 (sprite 0, GREEN) and
# tile 0 (every other sprite, RED); ppu.obj-rangeover names tile 0 only. Tiles 2, 3, 16 and 17 are carried so the
# two OBJ fixture groups describe the same palette/tile scene and a changed byte always changes a rendered probe.
#
# CGRAM: 0 backdrop, then OBJ palette 0 pixel values 1..6 at 129..134 (128 + palette*16 + pixel) and OBJ palette 1
# pixel 1 at 145.
cgram 0 0x4000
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
# (YELLOW).
solid 0 0 4 1
solid 0 1 4 2
corner 0 2 4 5
solid 0 3 4 6
solid 0 16 4 3
solid 0 17 4 4
