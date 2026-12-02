# fixtures/prism-pad/assets.spec - original palette, tile and map-rule spec for the "Prism Pad" scenario (09-04).
# Every colour, tile and rule below was authored for this repository. No third-party art, tile set, font,
# palette or map data was used, copied, traced or converted, and no commercial ROM was consulted. The scenario
# is a diagnostic colour-effects pad, not a game port, and implies no compatibility with anything.
#
# Grammar (ASCII, LF only; consumed by tools/gen-prism-art.c and tools/gen-prism-tables.c; each tool ignores
# the lines that belong to the other):
#   # comment | blank line
#   pal INDEX R G B          CGRAM colour INDEX 0..15, components 0..31 (15-bit BGR is built by the tool)
#   tile bg N                BG tile N 0..4, followed by exactly 8 rows of 8 chars from [0-9a-f.] ('.' is 0)
#   m7tile N                 mode 7 character N 0..4, followed by exactly 8 rows of 8 chars from [0-9a-f.]
#   bg1stripe BASE PERIOD    BG1 32x32 map, entry(row, col) = BASE + (col mod PERIOD), palette 0, no flips
#   bg2fill TILE             BG2 32x32 map, every entry TILE
#   m7map BASE YCOEF MASK ROWS
#                            mode 7 map, ROWS rows (<= 34) of 128 bytes, entry(tx, ty) = BASE + ((tx + YCOEF*ty) & MASK)
#   hdma LINES BANDS BASE    HDMA table for $2132: BANDS bands of (count LINES, data BASE + k), then 0x00
# Layout (see fixtures/prism-pad/consts.inc): palette 32 B, bg tiles 160 B, bg1 map 2048 B, bg2 map 2048 B,
# mode 7 characters 320 B, mode 7 map 4352 B, hdma table 49 B = 9009 B.

# ---- palette (CGRAM 0..15): backdrop, three stripe colours, grey, white, black, extras, near-black greys
pal 0 4 8 12
pal 1 30 10 2
pal 2 6 24 8
pal 3 8 12 28
pal 4 20 20 20
pal 5 31 31 31
pal 6 0 0 0
pal 7 12 4 18
pal 8 28 28 4
pal 9 31 20 20
pal 10 20 31 20
pal 11 20 20 31
pal 12 31 31 20
pal 13 1 1 1
pal 14 2 2 2
pal 15 3 3 3

# ---- BG tiles: 0 blank, 1..3 solid index 1..3, 4 solid index 4
tile bg 0
........
........
........
........
........
........
........
........
tile bg 1
11111111
11111111
11111111
11111111
11111111
11111111
11111111
11111111
tile bg 2
22222222
22222222
22222222
22222222
22222222
22222222
22222222
22222222
tile bg 3
33333333
33333333
33333333
33333333
33333333
33333333
33333333
33333333
tile bg 4
44444444
44444444
44444444
44444444
44444444
44444444
44444444
44444444

# ---- mode 7 characters: index n everywhere except the diagonal, which holds 8 + n (9 a b c)
m7tile 0
........
........
........
........
........
........
........
........
m7tile 1
91111111
19111111
11911111
11191111
11119111
11111911
11111191
11111119
m7tile 2
a2222222
2a222222
22a22222
222a2222
2222a222
22222a22
222222a2
2222222a
m7tile 3
b3333333
3b333333
33b33333
333b3333
3333b333
33333b33
333333b3
3333333b
m7tile 4
c4444444
4c444444
44c44444
444c4444
4444c444
44444c44
444444c4
4444444c

# ---- map rules
bg1stripe 1 3
bg2fill 4
m7map 1 2 3 34
hdma 9 24 128
