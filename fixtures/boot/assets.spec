# fixtures/boot/assets.spec - original palette data for the boot-envelope guest (23-01).
# Every colour below was authored for this repository. No third-party art, tile set, font, sprite,
# palette or level file was used, copied, traced or converted. The scene is an original diagnostic
# backdrop, not a reproduction of any commercial screen.
#
# Grammar (ASCII, LF only; consumed by tools/gen-boot-assets.c):
#   # comment | blank line
#   pal bg INDEX R G B        colour INDEX 0..15, components 0..31 (15-bit BGR is built by the tool)
# The generated blob (bg_pal.bin, 32 bytes) is the 16-entry CGRAM palette; entry 0 is the backdrop.

# ---- BG palette 0: entry 0 is the solid backdrop (R=8 G=16 B=24 -> $6208)
pal bg 0 8 16 24
