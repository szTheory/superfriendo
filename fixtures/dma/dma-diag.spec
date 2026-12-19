# dma-diag.spec — original source for the generated, build-only DMA address-adjust guest images.
# The C17 emitter (tools/gen-dma.c) consumes every key below; no ROM bytes, SRAM data, third-party
# code, commercial game content, or protected IPL are part of this source.
#
# The DMA family is separate from the pinned S0 and size families (the Phase 55 size family is the
# precedent): its generator, spec and ledger rows never move the S0 generator or its seven hashes.
#
# Each image is a 32 KiB LoROM cartridge with the header at $7FC0, map mode 0x20, cart type 0,
# ROM size code 5, SRAM size 0, region 1 and reset vector $8000. The guest is a short 65816 program
# at file 0x0000 (the LoROM reset target: $00:8000 maps to file 0x0000) that programs one general-DMA
# channel from $7E:0200 and ends in STP. It never writes $7E:0200..$020F: the white-box case owns that
# 16-byte source block (11 22 33 44 55 66 77 88 99 AA BB CC DD EE FF 01) and writes it after power-on,
# because power-on fills WRAM from the seed. Distinct source bytes are what make fixed and increment
# distinguishable.
#
# Every image writes its $4300 control byte as the first instruction (`LDA #control`), so the declared
# control offset is file 0x0001 — the immediate operand. checks/dma-source.sh reads that byte back and
# compares it to the declared value; checks/dma-controls.sh and the white-box cases patch it in place.
# The adjust field is $43n0 bits 4-3: 00 increment, 01 fixed, 10 decrement, 11 fixed; bit 5 is unused
# and bit 6 is HDMA-indirect only. The three authored controls exercise fixed (0x09, mode 1),
# fixed OAM (0x08, mode 0) and decrement (0x11, mode 1).
#
# Hand-derived outcomes (the case comments carry the full derivation):
#   diag-dma-fixed-vram.sfc  control 0x09: eight fixed reads of $7E0200 = 0x11 -> VRAM words $0000..$0003
#                            = 0x1111; A1T stays $0200.
#   diag-dma-fixed-oam.sfc   control 0x08: eight fixed reads of $7E0200 = 0x11 -> OAM[0..7] = 0x11
#                            (even writes latch, odd writes store the pair); A1T stays $0200.
#   diag-dma-decrement.sfc   control 0x11: A reads descend $0207..$0200 = 88 77 66 55 44 33 22 11 ->
#                            VRAM words $0100..$0103 = 0x7788,0x5566,0x3344,0x1122; A1T ends $01FF.
#                            The $FFFF-wrap decrement is not exercised (recorded not_tested).

[image]
image_bytes=32768
header_offset=0x7fc0
reset_address=0x8000
map_mode=0x20
cartridge_type=0
rom_size=5
sram_size=0
region=1
fixed_vram_control_offset=0x0001
fixed_vram_control_value=0x09
fixed_oam_control_offset=0x0001
fixed_oam_control_value=0x08
decrement_control_offset=0x0001
decrement_control_value=0x11
