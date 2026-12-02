# fixtures/scenario/assets.spec - original art and level data for the "Frog Hop" scenario (06-05b).
# Every pixel, colour and level cell below was authored for this repository. No third-party art,
# tile set, font, sprite, palette or level file was used, copied, traced or converted. This replaces
# pcx2snes and the python tmx module of the G8 audit. The scenario is NOT Castle Platformer and
# implies no compatibility with it.
#
# Grammar (ASCII, LF only; consumed by tools/gen-scenario-art.c and tools/gen-scenario-tables.c;
# each tool ignores the lines that belong to the other):
#   # comment | blank line
#   pal bg|obj INDEX R G B        colour INDEX 0..15, components 0..31 (15-bit BGR is built by the tool)
#   tile bg N                     followed by exactly 8 rows of 8 chars from [0-9a-f.] ('.' is index 0)
#   sprite16 SLOT mirror          followed by exactly 16 rows of 8 chars: the LEFT half of a 16x16 sprite;
#                                 the right half is the mirror image. SLOT 0 or 2 (tile numbers
#                                 SLOT, SLOT+1 on object row 0 and SLOT+16, SLOT+17 on row 1)
#   maprow ROW TILE               fill all 64 cells of tilemap row ROW (0..31) with BG tile TILE
#   mapat ROW COL TILE            set one cell
#   coin COL VALUE                a coin on tilemap row 22 at column COL (0..63), VALUE 1 (silver, tile 3)
#                                 or 2 (gold, tile 4); also the coin value table entry for COL
# Layout: 64x32 tilemap (two 32x32 screens side by side), BG tile 0 is blank, rows 24..27 are ground.

# ---- BG palette 0 (CGRAM 0..15): sky, grass, dirt, cloud, coins
pal bg 0 12 22 31
pal bg 1 8 24 6
pal bg 2 3 14 3
pal bg 3 20 13 6
pal bg 4 14 8 3
pal bg 5 31 31 31
pal bg 6 24 26 30
pal bg 7 31 28 4
pal bg 8 30 18 2
pal bg 9 26 26 28
pal bg 10 12 12 14

# ---- OBJ palette 0 (CGRAM 128..143): the frog
pal obj 0 0 0 0
pal obj 1 6 24 8
pal obj 2 2 10 3
pal obj 3 28 28 10
pal obj 4 31 31 31
pal obj 5 1 1 1
pal obj 6 30 8 8

# ---- BG tiles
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
12111211
22222222
33333333
33343333
33333433
33333333
34333333
tile bg 2
33333333
33343333
33333333
34333433
33333333
33333343
33433333
33333333
tile bg 3
..9999..
.99aa99.
.9a99a9.
.9a99a9.
.9a99a9.
.99aa99.
..9999..
........
tile bg 4
..7777..
.77887..
.7877877
.7877877
.7877877
.77887..
..7777..
........
tile bg 5
........
..5555..
.556655.
55555555
66655566
.666666.
........
........

# ---- OBJ 16x16 frog, frame A (standing) and frame B (jumping), left halves
sprite16 0 mirror
........
........
..2222..
.244442.
.245542.
.244442.
.2111112
21111111
21111111
21133333
21133333
.2113333
..221111
.2211122
.2221.22
........
sprite16 2 mirror
........
..2222..
.244442.
.245542.
.244442.
.2111112
21111111
21133333
21133333
.2113333
..221111
..221111
..22111.
...2211.
....222.
........

# ---- level: sky above, four ground rows, clouds, coins
maprow 24 1
maprow 25 2
maprow 26 2
maprow 27 2
mapat 4 6 5
mapat 3 20 5
mapat 5 33 5
mapat 4 47 5
mapat 6 58 5
coin 6 1
coin 10 2
coin 15 1
coin 21 1
coin 27 2
coin 33 1
coin 40 2
coin 47 1
coin 52 1
coin 59 2
