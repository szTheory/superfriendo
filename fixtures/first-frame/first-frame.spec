# first-frame.spec - original source for the generated, build-only first-frame guest images.
# The C17 emitter (tools/gen-firstframe.c) consumes every key below; no ROM bytes, SRAM data,
# third-party code, commercial game content, or protected IPL are part of this source.
#
# The first-frame family is separate from the pinned S0, size and DMA families (the Phase 55 size
# and Phase 63 DMA families are the precedents): its generator, spec and ledger rows never move the
# S0, size or DMA generators or their hashes.
#
# Each image is a 32 KiB LoROM cartridge with the header at $7FC0, map mode 0x20, cart type 0,
# ROM size code 5, SRAM size 0, region 1 and reset vector $8000. The guest is a 65816 program at
# file 0x0000 (the LoROM reset target: $00:8000 maps to file 0x0000) with its NMI handler at file
# 0x0100 ($00:8100). The reset vector at file 0x7FFC is 0x8000 and the native and emulation NMI
# vectors at file 0x7FEA and file 0x7FFA are both 0x8100; the IRQ and BRK vectors stay zero.
#
# The visibility basis (Phase 70 CONTEXT, corrected 2026-12-20): the guest enables no layer and
# paints CGRAM[0] red would make every pixel equal the frame-boundary backdrop, which the locked
# v1.16 definition declares not visible. The guest instead uses backdrop CGRAM[0]=0x0000 (black),
# red in CGRAM[1]=0x001F, and BG1 enabled in Mode 1 with tile 0 filled colour 1, so the third
# completed frame is a solid non-backdrop red screen. Do not restore a no-layer prologue.
#
# The NMI handler acknowledges $4210, increments the count at $00:0300, and on count 2 writes
# $2100=0x0F (clear forced blank) and sets the cleared flag at $00:0301.
#
# Six images share one prologue and handler and differ only in three authored parameters: the
# `$4200` NMI-enable immediate at file 0x0076, the main-loop opcode at file 0x007A, and the
# handler clear-value immediate at file 0x010E. Each image declares its own witness pair, which
# the emitter verifies at emit time and checks/firstframe-source.sh re-reads independently:
#   firstframe-nmi        0x010E=0x0F  (positive; handler clear value 0x0F)
#   firstframe-wai        0x007A=0xCB  (positive; WAI opcode in the main loop)
#   firstframe-nmi-bright0 0x010E=0x00 (control; handler clears to brightness 0)
#   firstframe-nmi-never  0x0076=0x00  (control; NMI disabled, forced blank never cleared)
#   firstframe-nmi-stp    0x007A=0xDB  (control; STP halts the CPU before NMI #1)
#   firstframe-wai-control 0x0076=0x00 (control; WAI with NMI disabled never wakes)
#
# Hand-derived outcomes (the case comments in tests/core/firstframe_cases.h carry the derivation):
#   phase0 = 258567; frame boundaries 98,801 / 456,169 / 813,537; NMI #1 46,969, NMI #2 404,337,
#   NMI #3 761,705. Frames 1 and 2 are black; frame 3 is red 0x001F at (0,0); counts 1/2/3; flags
#   0/1/1; INIDISP 0x8F/0x0F/0x0F. The first visible frame is the third completed frame (1-based),
#   which the Phase 69 observe tool reports as the 0-based ordinal 2.

[image]
image_bytes=32768
header_offset=0x7fc0
reset_address=0x8000
map_mode=0x20
cartridge_type=0
rom_size=5
sram_size=0
region=1
nmi_witness_offset=0x010e
nmi_witness_value=0x0f
wai_witness_offset=0x007a
wai_witness_value=0xcb
bright0_witness_offset=0x010e
bright0_witness_value=0x00
never_witness_offset=0x0076
never_witness_value=0x00
stp_witness_offset=0x007a
stp_witness_value=0xdb
wai_control_witness_offset=0x0076
wai_control_witness_value=0x00
