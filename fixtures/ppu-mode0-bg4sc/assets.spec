# fixtures/ppu-mode0-bg4sc/assets.spec - original PPU fixture for the Mode 0 $210A BG4 map-base selection
# (plan 59-03; MODE-20). Read by tools/gen-ppu.c (via scripts/gen-ppu.sh); the output is the PPU1 blob replayed by
# ppu_m0_fixture_apply in tests/core/ppu_cases_modes0.h. Original to this repository: every tile and colour is
# authored here; no third-party art or tool output is read. Licence Apache-2.0 (G10, provisional until checked
# before any public step).
#
# Reserved address map (byte ranges are pairwise disjoint):
#   map words 0x0C00-0x0C3F (bytes 0x1800-0x187F): the $0C map base, rows 0 and 1, naming tile A (tile 0).
#   map words 0x1000-0x103F (bytes 0x2000-0x207F): the $10 map base, rows 0 and 1, naming tile B (tile 1).
#   BG4 char base 0x8000 (BG34NBA high nibble 4), bytes 0x8000-0x801F: tile A at 0x8000-0x800F and tile B at
#     0x8010-0x801F. The character base is deliberately distinct from BG12NBA's high nibble, so a substitution that
#     reads BG12NBA for BG4 fetches empty VRAM.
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
# Tile A (tile 0 at 0x8000): solid pixel 1, palette 0 -> CGRAM 1 red.
solid 0x8000 0x000 2 1
# Tile B (tile 1 at 0x8010): solid pixel 2, palette 0 -> CGRAM 2 green.
solid 0x8000 0x001 2 2
#
# The $0C map base (words 0x0C00-0x0C3F, rows 0 and 1) names tile A.
map 0x0C00 0x0000 32
map 0x0C20 0x0000 32
#
# The $10 map base (words 0x1000-0x103F, rows 0 and 1) names tile B.
map 0x1000 0x0001 32
map 0x1020 0x0001 32
