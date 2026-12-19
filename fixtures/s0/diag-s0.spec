# diag-s0.spec — original source for the generated, build-only S0 guest images.
# The C17 emitter consumes every key below; no ROM bytes, SRAM data, third-party
# code, commercial game content, or protected IPL are part of this source.
#
# The guest starts at $00:8000 and clears its versioned WRAM report ($7E:1F00).
# It configures a V-time compare at line 224, enables NMI and V-timer IRQ, and
# polls $4212 within a finite watchdog. The original NMI/IRQ vectors read their
# status registers and update the report. The main program requires one of each
# and event_flags=2 (NMI then IRQ) before its arithmetic check. diag-s0-pass
# compares 2+3 with 5 and writes PASS=0x600d. diag-s0-fail compares with 6 and
# writes FAIL=0xdead with failure bit 0. The host never writes the verdict.
# The guest also draws one repository-original 4-letter 8x8-tile label: PASS
# in palette group 1 with green CGRAM entry 5, or FAIL in palette group 2 with
# red entry 9. Readable 8-row bitmaps are held as ASCII in tools/gen-s0.c; the
# guest uploads 2bpp tile bytes and the selected palette color through basic
# DMA; it keeps a small CPU-written glyph as an independent upload oracle.
# Raw pixels are checked separately from the WRAM verdict.
#
# Report bytes at $7E:1F00: version:u8, verdict:u16le, failure_bits:u16le,
# manual_input:u16le and auto_input:u16le hold the canonical twelve-button
# mask independently read through manual serial and auto-poll paths. Expected
# values live in the [pad] section below. event_flags stores handler order (NMI
# writes 1; IRQ increments to 2), nmi_count and irq_count record entries, and
# ppu_tile_result bit 0 means the DMA source, count, checksum and completion
# transcript at report_base+16 was checked by the guest after VRAM readback.
# failure_bits bit 0 reports watchdog, event-sequence, pad, DMA, or arithmetic
# failure. The diagnostic does not use SRAM; its report is not a host overlay.

[image]
image_bytes=32768
header_offset=0x7fc0
reset_address=0x8000
map_mode=0x20
cartridge_type=0
rom_size=5
sram_size=0
region=1
copier_header_bytes=512
nonpow2_extra_byte=0xa5

[report]
report_base=0x1f00
report_bytes=32
report_version=1
report_pass_verdict=0x600d
report_fail_verdict=0xdead
report_version_offset=0
report_verdict_offset=1
report_failure_offset=3
report_manual_input_offset=5
report_auto_input_offset=7
report_event_flags_offset=9
report_nmi_count_offset=11
report_irq_count_offset=13
report_ppu_result_offset=15

[pad]
# Asymmetric Y/Up/Left/X/R bits expose host, serial and $4218/$4219 bit reversal.
pad_manual_expected=0x0a52
pad_auto_expected=0x0a52

[dma]
# This incrementing bus transfer (control $40: mode 0,
# address-adjust bits 4-3 = 00; bit 6 is set and is HDMA-indirect only, so
# general DMA ignores it) crosses the first V-Blank event while the CPU is held.
# The later tile upload uses incrementing WRAM data and validates each
# destination byte through the PPU read ports before setting the result bit.
dma_event_bytes=0x1800
dma_expected_event_bytes=0x1800
dma_tile_source=0x0200
dma_tile_bytes=64
dma_expected_tile_bytes=64

[self-test]
arithmetic_lhs=2
arithmetic_addend=3
arithmetic_pass_expected=5
arithmetic_fail_expected=6
