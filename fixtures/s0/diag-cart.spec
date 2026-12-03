# diag-cart.spec - original source for the generated, build-only cartridge guest images (Phase 12, plan 12-03).
# The C17 emitter tools/gen-cart.c consumes every key below; no ROM bytes, SRAM data, third-party code, commercial
# game content, assembler output or protected firmware are part of this source.
#
# HiROM guest (this section): a 128 KiB image, map byte $21, header at file 0xFFC0, reset vector 0x8000 at file 0xFFFC.
# The guest uses no PPU, NMI, IRQ or DMA. It runs only when the reset vector at $00:FFFC resolved to file 0xFFFC, reads
# twelve cells through the HiROM map, sets failure bit i when read i differed from its expected tag, and stores a versioned
# report at $7E:1F00 (version, then failure word, then the verdict word last). Every value below is a literal derived by
# hand from the map rows of docs/cart-map-sources.md; no key is computed from another, so the expectations stay
# independent of the machine and of each other.
#
# Hand derivation (index = ((bank & 0x3F) << 16 | off16) & 0x1FFFF): reads 0,1 -> 0x000100; reads 2..5 -> 0x008F00;
# reads 6,7 -> 0x010100; reads 8,9 -> 0x018100; read 10 -> 0x020100 & 0x1FFFF = 0x000100; read 11 -> 0x038100 & 0x1FFFF
# = 0x018100.
#
# Evidence labels (docs/cart-map-sources.md): reads 0, 2, 3, 4, 6, 8 and 9 use the $C0-$FF linear view and the upper
# half of banks $00-$3F and $80-$BF, which the Nintendo manual and both community sources state. Reads 1, 5 and 7 use the
# $40-$7D mirror of $C0-$FD, which only two community statements carry (the manual's Mode 21 figure is silent):
# community-sourced convention, not tested against hardware. Reads 10 and 11 use the image-size mirror (index masked by
# size minus one), also a two-source convention: community-sourced, not tested against hardware.
#
# The fail twin is the same program with one expectation changed: read 3 expects marker 3 (tag 0xa3) while the image holds
# marker 2 (tag 0xa2) there, so it reports 0xdead with failure bits 0x0008. The twin's expectation is a literal below.

[image]
image_bytes=0x20000
header_offset=0xffc0
map_mode=0x21
cartridge_type=0
rom_size=7
sram_size=0
region=1
reset_address=0x8000
fill_byte=0x55

[markers]
# file offset and one-byte tag; tags are unique and none equals the fill byte
marker_1_offset=0x000100
marker_1_tag=0xa1
marker_2_offset=0x008f00
marker_2_tag=0xa2
marker_3_offset=0x010100
marker_3_tag=0xa3
marker_4_offset=0x018100
marker_4_tag=0xa4

[reads]
# CPU address and the marker (1..4) whose tag the read must return
read_00_addr=0xc00100
read_00_marker=1
read_01_addr=0x400100
read_01_marker=1
read_02_addr=0xc08f00
read_02_marker=2
read_03_addr=0x008f00
read_03_marker=2
read_04_addr=0x808f00
read_04_marker=2
read_05_addr=0x408f00
read_05_marker=2
read_06_addr=0xc10100
read_06_marker=3
read_07_addr=0x410100
read_07_marker=3
read_08_addr=0xc18100
read_08_marker=4
read_09_addr=0x018100
read_09_marker=4
read_10_addr=0xc20100
read_10_marker=1
read_11_addr=0xc38100
read_11_marker=4

[twin]
fail_override_read=3
fail_override_marker=3

[report]
report_base=0x1f00
report_version=1
report_pass_verdict=0x600d
report_fail_verdict=0xdead
report_version_offset=0
report_verdict_offset=1
report_failure_offset=3
report_scratch_offset=0x40
