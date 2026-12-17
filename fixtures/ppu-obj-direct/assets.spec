# fixtures/ppu-obj-direct/assets.spec - original PPU fixture for the Mode 3/4 direct-colour OBJ gate (plan 60-05;
# OBJ-05). Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by
# ppu_fixture_apply in tests/core/ppu_cases_obj.h. Original to this repository: every tile and colour is authored
# here; no third-party art or tool output is read. Licence Apache-2.0 (G10, provisional until checked before any
# public step).
#
# Both runs render Modes 3 and 4 with TM=$11 (BG1 + OBJ), OBSEL=$00 (8x8 small size, 16x16 large), BG1SC=$04 (map at
# word $0400, clear of the OBJ tiles at byte 0), BG12NBA=$02 (BG1 8bpp characters at byte $4000) and CGWSEL=$01
# (direct colour). Each run writes its own map words. The byte ranges are disjoint: the six OBJ 4bpp tiles at byte 0
# (tile n at n * 32), the BG1 8bpp tile 0x10 at byte $4000 (fetched at $4400) and the BG1 map at byte $0800.
#
# CGRAM: 0 backdrop, OBJ palette 0 pixel values 1..6 at 129..134 (128 + palette*16 + pixel), OBJ palette 1 pixel 1
# at 145, and CGRAM 18 = WHITE for the BG1 8bpp pixel index 0x12 (the CGWSEL=$00 control).
cgram 0 0x4000
cgram 18 0x7FFF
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
# (YELLOW). The one sprite names tile 0 (CGRAM 129 RED).
solid 0 0 4 1
solid 0 1 4 2
corner 0 2 4 5
solid 0 3 4 6
solid 0 16 4 3
solid 0 17 4 4
#
# BG1 8bpp tile 0x10 at byte $4000, solid pixel index 0x12 (the direct-colour derivation input; CGRAM 18 WHITE when
# direct colour is off).
solid 0x4000 0x10 8 0x12
