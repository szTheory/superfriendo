# diag-s0.spec — original source for the generated, build-only S0 guest images.
# The C17 emitter consumes every key below; no ROM bytes, SRAM data, third-party
# code, commercial game content, or protected IPL are part of this source.
#
# The guest starts at $00:8000, clears its versioned report in WRAM ($7E:1F00),
# computes 2 + 3, and compares the result against the authored expectation.
# diag-s0-pass compares with 5 and writes PASS=0x600d. diag-s0-fail deliberately
# compares with 6; that guest branch writes FAIL=0xdead and failure bit 0. The
# expected operand changes in guest code; the host does not alter its verdict.
#
# Report bytes at $7E:1F00: version:u8, verdict:u16le, failure_bits:u16le,
# manual_input:u16le, auto_input:u16le, event_flags:u16le, nmi_count:u16le,
# irq_count:u16le, ppu_tile_result:u8. The final fields are reserved for later
# guest-authored input/event/PPU observations and are zeroed now. The diagnostic
# does not use SRAM and its report is not a host overlay.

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
report_bytes=16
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

[self-test]
arithmetic_lhs=2
arithmetic_addend=3
arithmetic_pass_expected=5
arithmetic_fail_expected=6
