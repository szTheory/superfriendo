# apu-mix.spec — original source for the generated, build-only APU mix-characterization images.
# The C17 emitter (tools/gen-apumix.c) consumes every key below; no ROM bytes, SRAM data, third-party
# code, commercial game content, or protected IPL are part of this source.
#
# The apu-mix family is separate from the pinned S0, size, DMA and first-frame families: its generator,
# spec and ledger rows never move the S0 generator or its hashes, and its emitter writes only its own
# output directory.
#
# Each image is a 32 KiB LoROM cartridge with the header at $7FC0, map mode 0x20, cart type 0, ROM size
# code 5, SRAM size 0, region 1 and reset vector $8000. The guest is a 65816 program at file 0x0000
# (the LoROM reset target: $00:8000 maps to file 0x0000) that drives the clean-room IPL through
# $2140-$2143: it waits for the $AA/$BB handshake, writes destination $0200 and the $CC transfer
# command, enters native mode (CLC; XCE; REP #$10) so its upload index is a 16-bit register, uploads the
# blob below with the documented index-echo protocol, then writes the $0010-$0016 WRAM handshake
# ($AA, $BB, the $CC echo, the execute echo, the program's $5A and $A5, done=1) before a branch-to-self.
# REP #$20 is never emitted: a 16-bit STA $2140 would clobber port 1. The CPX immediate is 16-bit, so
# its low and high bytes are patched at guest_cpx_immediate_offset; the execute command writes
# port1=0 and port0=(blob_bytes+1) & 0xFF, so both 8-bit operands at guest_execute_immediate_offsets are
# patched with that low byte.
#
# The SPC700 program (blob) lays an 8-entry directory at $0200 (each entry start=loop=$0220+9v), eight
# 9-byte BRR blocks at $0220 (header $C3 = range 12, filter 0, loop+end; every data byte of voice v
# carries one constant nibble repeated in both halves), eight pad bytes, then the program at $0270. The
# program sets FLG $6C=$20 (echo writes off), DIR $5D=$02, MVOL L/R $7F, EVOL L/R 0, EFB 0, EON 0,
# EDL 0, ESA 0, FIR0..7 0, and per voice VOL L/R $7F, pitch $1000, SRCN v, ADSR1 0 (GAIN mode), GAIN
# $7F; KON is the last voice write, then the $5A/$A5 port reply and BRA self.
#
# Hand-derived outcomes (the check comments carry the full derivation):
#   A range-12 BRR nibble n decodes to n*2048; GAIN $7F gives envelope 2032; the f=0 B-spline weights
#   (341, 1365, 342, 0, sum 2048) applied to a constant block give floor(sum/2048)*2 = 2*n*2048, so
#   out = floor(4096n*2032/2048) = 4064n and each voice contributes floor(4064n*127/128).
#   apumix-dense.sfc  nibbles 7,6,5,4,3,2,1,1 contribute 28,225/24,193/20,161/16,129/12,096/8,064/
#                     4,032/4,032; the unclamped sum is 116,932, so the per-add 16-bit clamp saturates
#                     the second add at 32,767 and MVOL 127/128 gives floor(32767*127/128) = 32,511.
#   apumix-sparse.sfc KON $50 keys voices 4 and 6 only: 12,096 + 4,032 = 16,128, below the clamp;
#                     MVOL 127/128 gives floor(16128*127/128) = 16,002.
#   apumix-muted.sfc  KON stays $FF (every voice runs) and MVOL L/R = 0 mutes the master stage, so the
#                     stream is exactly zero.
# The three images differ only in the declared byte deltas: sparse changes KON to sparse_kon, muted sets
# MVOL L and R to muted_mvol. The check diffs the blob region and asserts those exact offsets.

[image]
image_bytes=32768
header_offset=0x7fc0
reset_address=0x8000
map_mode=0x20
cartridge_type=0
rom_size=5
sram_size=0
region=1
apu_guest_hex=78ad4021c9aad0f98d1000ad4121c9bbd0f98d1100a9008d4221a9028d4321a9018d4121a9cc8d4021ad4021c9ccd0f98d120018fbc210a20000bd00908d41218a8d4021cd4021d0fbe8e00000d0eba9708d4221a9028d4321a9008d4121a9008d4021ad4021c900d0f98d1300ad4021c95ad0f98d1400ad4121c9a5d0f98d1500a9018d160080fe
apu_blob_hex=2002200229022902320232023b023b02440244024d024d02560256025f025f02c37777777777777777c36666666666666666c35555555555555555c34444444444444444c33333333333333333c32222222222222222c31111111111111111c3111111111111111100000000000000008f6cf28f20f38f5df28f02f38f0cf28f7ff38f1cf28f7ff38f2cf28f00f38f3cf28f00f38f0df28f00f38f4df28f00f38f7df28f00f38f6df28f00f38f0ff28f00f38f1ff28f00f38f2ff28f00f38f3ff28f00f38f4ff28f00f38f5ff28f00f38f6ff28f00f38f7ff28f00f38f00f28f7ff38f01f28f7ff38f02f28f00f38f03f28f10f38f04f28f00f38f05f28f00f38f07f28f7ff38f10f28f7ff38f11f28f7ff38f12f28f00f38f13f28f10f38f14f28f01f38f15f28f00f38f17f28f7ff38f20f28f7ff38f21f28f7ff38f22f28f00f38f23f28f10f38f24f28f02f38f25f28f00f38f27f28f7ff38f30f28f7ff38f31f28f7ff38f32f28f00f38f33f28f10f38f34f28f03f38f35f28f00f38f37f28f7ff38f40f28f7ff38f41f28f7ff38f42f28f00f38f43f28f10f38f44f28f04f38f45f28f00f38f47f28f7ff38f50f28f7ff38f51f28f7ff38f52f28f00f38f53f28f10f38f54f28f05f38f55f28f00f38f57f28f7ff38f60f28f7ff38f61f28f7ff38f62f28f00f38f63f28f10f38f64f28f06f38f65f28f00f38f67f28f7ff38f70f28f7ff38f71f28f7ff38f72f28f00f38f73f28f10f38f74f28f07f38f75f28f00f38f77f28f7ff38f4cf28ffff3e85ac4f4e8a5c4f52ffe
blob_bytes=572
blob_file_offset=0x1000
guest_cpx_immediate_offset=0x4b
guest_execute_immediate_offsets=0x5f,0x67
brr_block_offset=0x20
brr_data_offset=0x21
brr_block_bytes=9
kon_offset=0x230
mvol_l_offset=0x80
mvol_r_offset=0x86
dense_kon=0xff
sparse_kon=0x50
muted_kon=0xff
dense_mvol=0x7f
muted_mvol=0x00
