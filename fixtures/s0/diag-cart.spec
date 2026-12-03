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

# ---- SRAM guest (plan 12-05): a 32 KiB LoROM image, map byte $20, type $02 (ROM, RAM, battery), size code 5, RAM size byte 1
# (1024 << 1 = 2048 bytes), header at file 0x7FC0, reset vector 0x8000 at file 0x7FFC, constant non-zero fill. The guest reads
# byte 0 of $70:0000 (0 means blank, the written tag means a saved boot, anything else is failure bit 0x0010), on a blank
# boot checks that cells 0..2047 are zero (bit 0x0001) and writes p(i) = (i & 0xFF) xor 0xA5, then on both boots reads every
# cell back, compares each byte with p(i) (bit 0x0004), sums the bytes as a 16-bit value (bit 0x0002 when it differs from the
# literal below), compares the mirror cells (bit 0x0008) and stores the versioned report at $7E:1F00 with the boot kind word
# at report offset 5 and the sum word at offset 7. The verdict word is written last.
#
# Hand derivation: p(i) over one 256-cell block is a permutation of 0..255 (xor with a constant), so a block sums to
# 255 * 256 / 2 = 32640; eight blocks (2048 cells) sum to 261120 = 0x3FC00; the low 16 bits are 0xFC00. The fail twin
# expects 0xFC01 and so reports 0xdead with bit 0x0002. p(0) = 0xA5 (non-zero, so a written cell 0 differs from blank),
# p(1) = 0xA4, p(255) = 0x5A; the mirror cells k = 0x000, 0x001, 0x07F, 0x123, 0x7FF hold 0xA5, 0xA4, 0xDA, 0x86, 0x5A (all
# non-zero and none equals the ROM fill). Mirror bases $70:0800, $7D:0000, $F0:0000, $FF:0000 reach the 2 KiB array through
# the model's window convention (docs/cart-map-sources.md rows 14, 15, 17: weakly sourced, community-sourced convention, not
# tested against hardware).

[sram-guest]
sg_image_bytes=0x8000
sg_header_offset=0x7fc0
sg_map_mode=0x20
sg_cartridge_type=0x02
sg_rom_size=5
sg_ram_size=1
sg_region=1
sg_reset_address=0x8000
sg_fill_byte=0x55
sg_cell_base=0x700000
sg_cells=0x800
sg_pattern_xor=0xa5
sg_blank_byte=0x00
sg_written_tag=0xa5
sg_sum_pass=0xfc00
sg_sum_fail=0xfc01
sg_kind_blank=1
sg_kind_written=2
sg_kind_offset=5
sg_sum_offset=7
sg_bit_blank=0x0001
sg_bit_sum=0x0002
sg_bit_pattern=0x0004
sg_bit_mirror=0x0008
sg_bit_disc=0x0010
sg_mirror_k_1=0x000
sg_mirror_k_2=0x001
sg_mirror_k_3=0x07f
sg_mirror_k_4=0x123
sg_mirror_k_5=0x7ff
sg_mirror_base_1=0x700800
sg_mirror_base_2=0x7d0000
sg_mirror_base_3=0xf00000
sg_mirror_base_4=0xff0000
