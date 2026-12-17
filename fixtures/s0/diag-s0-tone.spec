# diag-s0-tone.spec - original source for the generated, build-only non-silent S0 APU guest image.
#
# Authored reference: tests/core/core_tests.c (the arrays k_apu_guest and k_apu_blob and the case
# apu.ipl-upload-note). Those bytes are this repository's own original clean-room work, copied here
# byte for byte as the authored fixture; they are Apache-2.0, contain no third-party bytes and no
# protected IPL. The C17 emitter (tools/gen-s0-tone.c) consumes every key below.
#
# The guest runs at $00:8000 (file offset 0) and drives the clean-room IPL through $2140-$2143:
# it waits for the IPL's $AA/$BB handshake, uploads the SPC700 program below to ARAM $0200 in the
# same execute protocol the core case uses, then records the port handshake in WRAM $10-$16. The
# SPC700 program key-ons DSP voice 0 (a looping BRR block, GAIN mode) so the integrated S-DSP
# model produces a non-silent note within three frames. The three apu_len_patch_offsets are the
# guest operands the core case patches with the blob length (first) and blob length + 1 (second and
# third). The image is a plain 32 KiB LoROM with the standard checksum/complement header.
#
# No ROM, SRAM data, commercial game content or protected firmware is part of this source.

[image]
image_bytes=32768
header_offset=0x7fc0
reset_address=0x8000
map_mode=0x20
cartridge_type=0
rom_size=5
sram_size=0
region=1

[apu]
apu_guest_hex=78ad4021c9aad0f98d1000ad4121c9bbd0f98d1100a9008d4221a9028d4321a9018d4121a9cc8d4021ad4021c9ccd0f98d1200a200bd00908d41218a8d4021cd4021d0fbe8e000d0eca9108d4221a9028d4321a9008d4121a9008d4021ad4021c900d0f98d1300ad4021c95ad0f98d1400ad41218d1500a9018d160080fe
apu_blob_hex=04020402b344444444444444440000008f6cf28f20f38f5df28f02f38f00f28f40f38f01f28f20f38f03f28f10f38f04f28f00f38f05f28f00f38f07f28f7ff38f0cf28f40f38f1cf28f40f38f4cf28f01f3e85ac4f4e8a5c4f52ffe
apu_len_patch_offsets=0x46,0x59,0x61
