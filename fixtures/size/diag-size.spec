# diag-size.spec — original source for the generated, build-only size-and-mapping guest images.
# The C17 emitter consumes every key below; no ROM bytes, SRAM data, third-party code,
# commercial game content, or protected IPL are part of this source.
#
# The guest is a minimal native-mode program at file 0x0000, the LoROM reset target: the
# reset vector 0x8000 selects $00:8000, which maps to file 0x0000. It clears its versioned
# 16-byte WRAM report at $7E:1F00, reads file 0x108000 through $21:8000 and file 0x208000
# through $61:8000 (the LoROM index is ((bank & 0x7f) << 15) | (off & 0x7fff)), compares
# each byte against its tag, accumulates failure bits, writes version 1, the failure bits,
# and verdict 0x600d (pass) or 0xdead (any tag mismatch), then idles. It has no PPU, DMA,
# NMI, IRQ, input or APU path, so it must never be pointed at `s0-guest --expect pass`;
# the semantic proof is the core case reading the report and the tag peeks through the bus.
#
# The base image is 0x300000 bytes = 0x200000 + 0x100000, the sum of exactly two distinct
# powers of two. The larger block sits low; the smaller block (file 0x200000-0x2fffff)
# repeats into mapped 0x300000-0x3fffff. A naive index & (byte_count - 1) mask would read
# file 0x008000 for the discriminator read at $21:8000, so that byte is the fill, not the
# tag. The top-mirror read at $61:8000 (index 0x308000) maps to file 0x208000; the naive
# mask lands on that same byte, so that tag proves the second half of the mapped view
# returns a real source byte rather than fill or open bus. The generator's alias audit
# fails the build unless every wrong formula reads a different byte or leaves the source.
#
# The copier image is a 512-byte fill prefix followed by the exact base image: the
# (size & 0x7fff) == 0x200 strip must recover the base before any size or header gate.
# The shape image is the base image zero-padded to 0x380000 (three powers of two); the
# shape gate refuses it before any header read. The checksum/complement pair is computed
# over the normalized next_pow2 (0x400000) view, so Phase 56's folded sum does not start
# from a false mismatch. The diagnostic does not use SRAM.

[image]
image_bytes=0x300000
header_offset=0x7fc0
reset_address=0x8000
map_mode=0x20
cartridge_type=0
rom_size=12
sram_size=0
region=1
fill_byte=0x5a
tag_108000=0xa7
tag_208000=0xb3
tag_108000_offset=0x108000
tag_208000_offset=0x208000
read_108000_addr=0x218000
read_208000_addr=0x618000
copier_prefix_bytes=512
shape_image_bytes=0x380000

[report]
report_base=0x1f00
report_version=1
report_pass_verdict=0x600d
report_fail_verdict=0xdead
report_version_offset=0
report_verdict_offset=1
report_failure_offset=3
report_scratch_offset=0x10
