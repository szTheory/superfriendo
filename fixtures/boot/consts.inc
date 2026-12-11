; fixtures/boot/consts.inc - authored constants of the original boot-envelope guest (23-01/23-02).
; Original to this repository. This file is the authored specification: fixtures/boot/boot-guest.s uses
; it as ca65 source, and tools/boot-model.c reads the same `NAME = value` lines to derive the expected
; semantic values from the authored files. Format: `NAME = decimal|$hex` at line start, then optional
; `; comment`. Keep one definition per line; the model rejects a name it needs and cannot find.
; Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).

; ---- APU port path ($2140-$2143 mirror the four SPC700 ports)
APU_PORT0        = $2140
APU_PORT1        = $2141
APU_PORT2        = $2142
APU_PORT3        = $2143

; ---- clean-room upload protocol (docs/apu/ipl-clean-room.md)
SIG0             = $AA     ; port 0 ready signature, written by the boot routine
SIG1             = $BB     ; port 1 ready signature
CMD_FIRST        = $CC     ; first header command byte (the routine waits for it after reset)
SPC_DEST         = $0200   ; upload destination (low byte to port 2, high byte to port 3)
SPC_PAYLOAD_LEN  = 18      ; bytes of the original silent acknowledgement program
SPC_EXEC_CMD     = 19      ; execute command = last index + 2 = 18 + 1 (a value that is neither the next
                           ; expected index nor the last echo, per the documented protocol)

; ---- original 18-byte SPC700 program: MOV A,#imm ; MOV $F4+imm,A ... ; BRA self (silent, no DSP voice)
;   E8 5A  C4 F4   MOV A,#$5A ; MOV $F4,A
;   E8 A5  C4 F5   MOV A,#$A5 ; MOV $F5,A
;   E8 C3  C4 F6   MOV A,#$C3 ; MOV $F6,A
;   E8 3C  C4 F7   MOV A,#$3C ; MOV $F7,A
;   2F FE          BRA self
SPC_PAYLOAD_0    = $E8
SPC_PAYLOAD_1    = $5A
SPC_PAYLOAD_2    = $C4
SPC_PAYLOAD_3    = $F4
SPC_PAYLOAD_4    = $E8
SPC_PAYLOAD_5    = $A5
SPC_PAYLOAD_6    = $C4
SPC_PAYLOAD_7    = $F5
SPC_PAYLOAD_8    = $E8
SPC_PAYLOAD_9    = $C3
SPC_PAYLOAD_10   = $C4
SPC_PAYLOAD_11   = $F6
SPC_PAYLOAD_12   = $E8
SPC_PAYLOAD_13   = $3C
SPC_PAYLOAD_14   = $C4
SPC_PAYLOAD_15   = $F7
SPC_PAYLOAD_16   = $2F
SPC_PAYLOAD_17   = $FE

; ---- the four ack bytes the uploaded program writes to $F4-$F7 (the model re-derives these from the payload)
SPC_ACK_0        = $5A
SPC_ACK_1        = $A5
SPC_ACK_2        = $C3
SPC_ACK_3        = $3C

; ---- original 137-byte SPC700 DSP driver (plan 32-04): 13 register writes through $F2 (address) and $F3
; (data), each `MOV A,#imm ; MOV $F2,A ; MOV A,#imm ; MOV $F3,A`; the four ack bytes to $F4-$F7; `BRA self`;
; two pad bytes; the voice-0 DIR entry ($0280, twice); then the 9-byte looped BRR block from boot-brr.bin.
; Register order: FLG $20 (mute and soft reset clear), DIR $02 ($0200), MVOL L/R $40, VOLL/VORL $7F,
; SRCN $1F (DIR entry $0200 + 4*$1F = $027C), pitch $0385 (901), ADSR1 $FF, ADSR2 $E0, GAIN $00, KON $01.
; Total 137 bytes: 104 register writes + 16 ack + 2 BRA + 2 pad + 4 DIR entry + 9 BRR.
SPC_PAYLOAD_LIVE_0   = $E8
SPC_PAYLOAD_LIVE_1   = $6C
SPC_PAYLOAD_LIVE_2   = $C4
SPC_PAYLOAD_LIVE_3   = $F2
SPC_PAYLOAD_LIVE_4   = $E8
SPC_PAYLOAD_LIVE_5   = $20
SPC_PAYLOAD_LIVE_6   = $C4
SPC_PAYLOAD_LIVE_7   = $F3
SPC_PAYLOAD_LIVE_8   = $E8
SPC_PAYLOAD_LIVE_9   = $5D
SPC_PAYLOAD_LIVE_10  = $C4
SPC_PAYLOAD_LIVE_11  = $F2
SPC_PAYLOAD_LIVE_12  = $E8
SPC_PAYLOAD_LIVE_13  = $02
SPC_PAYLOAD_LIVE_14  = $C4
SPC_PAYLOAD_LIVE_15  = $F3
SPC_PAYLOAD_LIVE_16  = $E8
SPC_PAYLOAD_LIVE_17  = $0C
SPC_PAYLOAD_LIVE_18  = $C4
SPC_PAYLOAD_LIVE_19  = $F2
SPC_PAYLOAD_LIVE_20  = $E8
SPC_PAYLOAD_LIVE_21  = $40
SPC_PAYLOAD_LIVE_22  = $C4
SPC_PAYLOAD_LIVE_23  = $F3
SPC_PAYLOAD_LIVE_24  = $E8
SPC_PAYLOAD_LIVE_25  = $1C
SPC_PAYLOAD_LIVE_26  = $C4
SPC_PAYLOAD_LIVE_27  = $F2
SPC_PAYLOAD_LIVE_28  = $E8
SPC_PAYLOAD_LIVE_29  = $40
SPC_PAYLOAD_LIVE_30  = $C4
SPC_PAYLOAD_LIVE_31  = $F3
SPC_PAYLOAD_LIVE_32  = $E8
SPC_PAYLOAD_LIVE_33  = $00
SPC_PAYLOAD_LIVE_34  = $C4
SPC_PAYLOAD_LIVE_35  = $F2
SPC_PAYLOAD_LIVE_36  = $E8
SPC_PAYLOAD_LIVE_37  = $7F
SPC_PAYLOAD_LIVE_38  = $C4
SPC_PAYLOAD_LIVE_39  = $F3
SPC_PAYLOAD_LIVE_40  = $E8
SPC_PAYLOAD_LIVE_41  = $01
SPC_PAYLOAD_LIVE_42  = $C4
SPC_PAYLOAD_LIVE_43  = $F2
SPC_PAYLOAD_LIVE_44  = $E8
SPC_PAYLOAD_LIVE_45  = $7F
SPC_PAYLOAD_LIVE_46  = $C4
SPC_PAYLOAD_LIVE_47  = $F3
SPC_PAYLOAD_LIVE_48  = $E8
SPC_PAYLOAD_LIVE_49  = $04
SPC_PAYLOAD_LIVE_50  = $C4
SPC_PAYLOAD_LIVE_51  = $F2
SPC_PAYLOAD_LIVE_52  = $E8
SPC_PAYLOAD_LIVE_53  = $1F
SPC_PAYLOAD_LIVE_54  = $C4
SPC_PAYLOAD_LIVE_55  = $F3
SPC_PAYLOAD_LIVE_56  = $E8
SPC_PAYLOAD_LIVE_57  = $02
SPC_PAYLOAD_LIVE_58  = $C4
SPC_PAYLOAD_LIVE_59  = $F2
SPC_PAYLOAD_LIVE_60  = $E8
SPC_PAYLOAD_LIVE_61  = $85
SPC_PAYLOAD_LIVE_62  = $C4
SPC_PAYLOAD_LIVE_63  = $F3
SPC_PAYLOAD_LIVE_64  = $E8
SPC_PAYLOAD_LIVE_65  = $03
SPC_PAYLOAD_LIVE_66  = $C4
SPC_PAYLOAD_LIVE_67  = $F2
SPC_PAYLOAD_LIVE_68  = $E8
SPC_PAYLOAD_LIVE_69  = $03
SPC_PAYLOAD_LIVE_70  = $C4
SPC_PAYLOAD_LIVE_71  = $F3
SPC_PAYLOAD_LIVE_72  = $E8
SPC_PAYLOAD_LIVE_73  = $05
SPC_PAYLOAD_LIVE_74  = $C4
SPC_PAYLOAD_LIVE_75  = $F2
SPC_PAYLOAD_LIVE_76  = $E8
SPC_PAYLOAD_LIVE_77  = $FF
SPC_PAYLOAD_LIVE_78  = $C4
SPC_PAYLOAD_LIVE_79  = $F3
SPC_PAYLOAD_LIVE_80  = $E8
SPC_PAYLOAD_LIVE_81  = $06
SPC_PAYLOAD_LIVE_82  = $C4
SPC_PAYLOAD_LIVE_83  = $F2
SPC_PAYLOAD_LIVE_84  = $E8
SPC_PAYLOAD_LIVE_85  = $E0
SPC_PAYLOAD_LIVE_86  = $C4
SPC_PAYLOAD_LIVE_87  = $F3
SPC_PAYLOAD_LIVE_88  = $E8
SPC_PAYLOAD_LIVE_89  = $07
SPC_PAYLOAD_LIVE_90  = $C4
SPC_PAYLOAD_LIVE_91  = $F2
SPC_PAYLOAD_LIVE_92  = $E8
SPC_PAYLOAD_LIVE_93  = $00
SPC_PAYLOAD_LIVE_94  = $C4
SPC_PAYLOAD_LIVE_95  = $F3
SPC_PAYLOAD_LIVE_96  = $E8
SPC_PAYLOAD_LIVE_97  = $4C
SPC_PAYLOAD_LIVE_98  = $C4
SPC_PAYLOAD_LIVE_99  = $F2
SPC_PAYLOAD_LIVE_100 = $E8
SPC_PAYLOAD_LIVE_101 = $01
SPC_PAYLOAD_LIVE_102 = $C4
SPC_PAYLOAD_LIVE_103 = $F3
SPC_PAYLOAD_LIVE_104 = $E8
SPC_PAYLOAD_LIVE_105 = $5A
SPC_PAYLOAD_LIVE_106 = $C4
SPC_PAYLOAD_LIVE_107 = $F4
SPC_PAYLOAD_LIVE_108 = $E8
SPC_PAYLOAD_LIVE_109 = $A5
SPC_PAYLOAD_LIVE_110 = $C4
SPC_PAYLOAD_LIVE_111 = $F5
SPC_PAYLOAD_LIVE_112 = $E8
SPC_PAYLOAD_LIVE_113 = $C3
SPC_PAYLOAD_LIVE_114 = $C4
SPC_PAYLOAD_LIVE_115 = $F6
SPC_PAYLOAD_LIVE_116 = $E8
SPC_PAYLOAD_LIVE_117 = $3C
SPC_PAYLOAD_LIVE_118 = $C4
SPC_PAYLOAD_LIVE_119 = $F7
SPC_PAYLOAD_LIVE_120 = $2F
SPC_PAYLOAD_LIVE_121 = $FE
SPC_PAYLOAD_LIVE_122 = $00
SPC_PAYLOAD_LIVE_123 = $00
SPC_PAYLOAD_LIVE_124 = $80
SPC_PAYLOAD_LIVE_125 = $02
SPC_PAYLOAD_LIVE_126 = $80
SPC_PAYLOAD_LIVE_127 = $02
SPC_PAYLOAD_LIVE_128 = $C3
SPC_PAYLOAD_LIVE_129 = $77
SPC_PAYLOAD_LIVE_130 = $77
SPC_PAYLOAD_LIVE_131 = $77
SPC_PAYLOAD_LIVE_132 = $77
SPC_PAYLOAD_LIVE_133 = $99
SPC_PAYLOAD_LIVE_134 = $99
SPC_PAYLOAD_LIVE_135 = $99
SPC_PAYLOAD_LIVE_136 = $99
SPC_PAYLOAD_LEN_LIVE = 137   ; bytes uploaded for the live DSP driver
SPC_EXEC_CMD_LIVE    = 138   ; execute command = last index + 2 = 136 + 2 (neither 137 nor the last echo 136)

; ---- asset blob layout (scripts/gen-boot-assets.sh -> boot-assets.bin)
; sum check: 32 + 32 + 256 + 64 + 128 + 128 + 2048 + 2048 + 2048 + 544 + 27 = 7355
ASSET_BG_PAL         = 0
ASSET_BG_PAL_SIZE    = 32
ASSET_OBJ_PAL        = 32
ASSET_OBJ_PAL_SIZE   = 32
ASSET_BG_TILES       = 64
ASSET_BG_TILES_SIZE  = 256
ASSET_BG3_TILES      = 320
ASSET_BG3_TILES_SIZE = 64
ASSET_OBJ_ROW0       = 384
ASSET_OBJ_ROW0_SIZE  = 128
ASSET_OBJ_ROW1       = 512
ASSET_OBJ_ROW1_SIZE  = 128
ASSET_MAP1           = 640
ASSET_MAP1_SIZE      = 2048
ASSET_MAP2           = 2688
ASSET_MAP2_SIZE      = 2048
ASSET_MAP3           = 4736
ASSET_MAP3_SIZE      = 2048
ASSET_OAM            = 6784
ASSET_OAM_SIZE       = 544
ASSET_HDMA           = 7328
ASSET_HDMA_SIZE      = 27
ASSET_SIZE           = 7355

; ---- backdrop colour: 15-bit BGR entry 0 = R | G<<5 | B<<10 (R=8 G=16 B=24 -> $6208)
SCENE_BACKDROP   = $6208

; ---- PPU scene registers (Mode 1, 8x8 BG tiles; three vertical colour bars plus one 16x16 OBJ)
; The three bars are disjoint: BG1 at x 0..95, BG2 at x 96..159, BG3 at x 160..223, OBJ at x 224..239,
; backdrop at x 240..255. BG1 is colour-math enabled; the HDMA COLDATA gradient is its add operand.
BGMODE_VAL       = $01     ; mode 1, all BG 8x8, priority bit 3 clear
BG1SC_VAL        = $00     ; BG1 map word $0000, 32x32
BG2SC_VAL        = $04     ; BG2 map word $0400, 32x32
BG3SC_VAL        = $08     ; BG3 map word $0800, 32x32
BG12NBA_VAL      = $32     ; BG1 characters byte $4000, BG2 characters byte $6000
BG34NBA_VAL      = $04     ; BG3 characters byte $8000
OBSEL_VAL        = $03     ; 8x8/16x16 objects, name base byte $C000
BG1HOFS_VAL      = 0
BG1VOFS_VAL      = 0
BG2HOFS_VAL      = 0
BG2VOFS_VAL      = 0
BG3HOFS_VAL      = 0
BG3VOFS_VAL      = 0
CGWSEL_VAL       = $10     ; colour math prevented outside the colour window (math inside only)
CGADSUB_VAL      = $01     ; add, BG1 enabled, no half
W12SEL_VAL       = $00
W34SEL_VAL       = $00
WOBJSEL_VAL      = $20     ; colour window: W1 enabled, not inverted
WH0_VAL          = 0       ; W1 left edge = 0
WH1_VAL          = 63      ; W1 right edge = 63 (inclusive)
WH2_VAL          = 0
WH3_VAL          = 0
WBGLOG_VAL       = $00
WOBJLOG_VAL      = $00
TM_VAL           = $17     ; BG1, BG2, BG3 and OBJ on the main screen
TS_VAL           = $00
TMW_VAL          = $00
TSW_VAL          = $00
INIDISP_VAL      = $0F     ; display on, full brightness
HDMAEN_VAL       = $01     ; channel 0 enabled
; wrong-register control: no colour math at all, so the normally blended band pixel is plain
CGWSEL_WRONG     = $00
CGADSUB_WRONG    = $00
; frame-control: TM with the BG2 (bit 1) and OBJ (bit 4) layers removed ($17 & $ED = $05)
TM_FRAME_CONTROL = $05

; ---- 16x16 BG1-BG3 variant (BOOT-01): mode 1 with all three BG layers 16x16, fresh map and
; character bases, and colour math and HDMA off so each quadrant is a plain CGRAM colour. Additive
; only: the base variant assembles none of this, so the base ROM stays byte-identical.
BGMODE_TILE16_VAL  = $71     ; mode 1 | BG1 bit 4 | BG2 bit 5 | BG3 bit 6 (BG1/BG2/BG3 all 16x16)
; tile16 changed-register control: clear BG2's BGMODE bit 5 ($71 & ~$20 = $51), so BG2 falls back to 8x8
; while BG1 (bit 4) and BG3 (bit 6) stay 16x16. Additive only; the positive variant keeps $71.
BGMODE_TILE16_CONTROL_VAL = $51
BG1SC_TILE16_VAL   = $10     ; BG1 map word $1000, 32x32
BG2SC_TILE16_VAL   = $14     ; BG2 map word $1400, 32x32
BG3SC_TILE16_VAL   = $18     ; BG3 map word $1800, 32x32
BG12NBA_TILE16_VAL = $65     ; BG1 characters byte $A000 (nibble 5), BG2 byte $C000 (nibble 6)
BG34NBA_TILE16_VAL = $07     ; BG3 characters byte $E000 (nibble 7)
TM_TILE16_VAL      = $07     ; BG1, BG2, BG3 on the main screen (no OBJ)
CGWSEL_OFF         = $00     ; colour math applies everywhere (nothing is clipped)
CGADSUB_OFF        = $00     ; no layer is enabled for colour math, so no math runs
HDMAEN_OFF         = $00     ; no HDMA channel
; inline variant art sizes (boot-guest.s): 20 tiles of 32 bytes (4bpp) and 20 of 16 bytes (2bpp).
; The probe base is T=2: a blank map cell (entry 0) fetches tiles 0/1/16/17, so those four must stay
; blank; the probe tiles are 2/3/18/19.
TILE16_BG12_SIZE   = 640     ; 20 * 32
TILE16_BG3_SIZE    = 320     ; 20 * 16

; ---- $2106 mosaic variant (BOOT-02): a non-power-of-two 6x6 block over a scrolled BG1 stripe, with the
; base colour window/math kept so the fetch is at the block origin while the window/math decision is at
; the actual pixel. Additive only: the base variant assembles none of this, so the base ROM stays
; byte-identical. $51 = nibble 5 (size 6) | bit 0 (BG1 mosaicked; BG2/BG3 unmosaicked).
MOSAIC_VAL         = $51     ; $2106: size nibble 5 -> 6x6; enable bit 0 -> BG1 only
; mosaic changed-register control: $2106 = $00 (size nibble 0 -> 1x1 identity, no enable bit), so every BG
; pixel reads the actual-pixel stripe colour instead of the block origin. Additive only.
MOSAIC_CONTROL_VAL = $00
BG1HOFS_MOSAIC_VAL = 3       ; nonzero BG1 horizontal scroll (the origin fetch moves, the block boundary does not)
BG1VOFS_MOSAIC_VAL = 2       ; nonzero BG1 vertical scroll (the shadow must not stay zero)
MOSAIC_TILE_SIZE   = 32      ; one 4bpp tile (the overwritten BG1 tile 1)
; variant OAM: one 16x16 OBJ over the mosaicked BG1 bar (slot 0). attr $30 = priority 3 (rank 10 beats
; BG1 low rank 6), palette 0 (pixel 1 -> CGRAM 129 = 0x7c1f). OAM y is top - 1, so it covers lines 96..111.
OBJ_MOSAIC_X       = 62
OBJ_MOSAIC_Y       = 95
OBJ_MOSAIC_ATTR    = $30

; ---- HDMA gradient (COLDATA blue channel): 13 bands of 16 lines = 208 lines, then the last value holds
HDMA_LINES       = 16
HDMA_BANDS       = 13
HDMA_BASE        = $80     ; blue enable bit + value 0; band k writes $80 + k (blue = k, 0..12)
HDMA_LAST_BLUE   = 12      ; last band (lines 192..207) and the held lines 208..223

; ---- boot-live variant (GUEST-01/02/04): a bounded $4212 clear->set frame loop with one moving 16x16
; OBJ, a four-entry CGRAM-129 colour cycle and a 24-byte semantic shadow at $7E:1F40. Additive only:
; the base/tile16/mosaic builds assemble none of this, so their ROMs stay byte-identical.
LIVE_FRAME_LO    = $10     ; 32-bit guest frame counter, direct page bytes $10-$13
LIVE_FRAME_HI    = $12
LIVE_X_MASK      = 63      ; x = (frame & 63) * 4 -> a 64-frame horizontal period with wraparound
LIVE_PIXEL_STEP  = 4
LIVE_PHASE_SHIFT = 4       ; palette phase = frame >> 4
LIVE_PERIOD      = 64      ; four colours x 16 frames
; The guest frame counter is 0 at snes_frame_id LIVE_GUEST_ORIGIN: the measured shadow at snes_frame_id N is
; N - LIVE_GUEST_ORIGIN. This is independent of LIVE_FIRST_VIDEO_FRAME (the first field whose pixels show an
; object), which the 137-byte Plan 04 handshake moved to snes_frame_id 3 while the counter still starts at 1.
LIVE_GUEST_ORIGIN = 1
; observation formats of the --output-dir capture the dense analysis tool reads (plan 32-03):
; video.raw is 15-bit LE, one word per pixel (SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE); audio.s16le is signed 16-bit
; little-endian interleaved stereo (SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO) at LIVE_AUDIO_RATE.
LIVE_VIDEO_WIDTH  = 256
LIVE_VIDEO_HEIGHT = 224
LIVE_AUDIO_RATE   = 32000
; audio assertion window and fixed design bounds (plan 32-04). The derived thresholds
; LIVE_AUDIO_NONZERO_MIN, LIVE_AUDIO_RMS_FLOOR, LIVE_AUDIO_GOERTZEL_MIN and LIVE_AUDIO_GOERTZEL_RATIO are
; set from the spike's own capture with a stated margin (see the comment beside each).
LIVE_AUDIO_WINDOW_START      = 4096
LIVE_AUDIO_WINDOW_SAMPLES    = 16384
LIVE_AUDIO_EXPECTED_HZ       = 440
LIVE_AUDIO_TOLERANCE_HZ      = 5
LIVE_AUDIO_FIRST_NONZERO_MAX = 4096
; Derived from the spike's own generated samples (the built ROM's DSP stream, 65639 frames; window
; 4096..20479): nonzero=65407, rms=13114.8, mag_f0=8828.5, mag_lo(435)=1108.9, mag_hi(445)=1043.0
; (ratio 7.96). Each threshold is set below the measured value with a stated margin so a good run passes and
; a silent or wrong-tone buffer still fails.
LIVE_AUDIO_NONZERO_MIN       = 60000   ; measured 65407 (8% margin)
LIVE_AUDIO_RMS_FLOOR         = 10000   ; measured 13114.8 (24% margin)
LIVE_AUDIO_GOERTZEL_MIN      = 6000    ; measured mag_f0 8828.5 (32% margin)
LIVE_AUDIO_GOERTZEL_RATIO    = 5       ; measured fundamental/neighbour ratio 7.96 (37% margin)
LIVE_OBJ_Y       = 63      ; OAM y byte (top - 1); the 16x16 OBJ covers lines 64..79
LIVE_OBJ_TILE    = 0
LIVE_OBJ_ATTR    = $30     ; priority 3, palette 0 (the rank the mosaic variant already proves)
LIVE_CG_INDEX    = 129     ; OBJ palette 0, pixel 1
LIVE_COLOUR_0    = $7c1f   ; 15-bit BGR magenta (31,0,31)
LIVE_COLOUR_1    = $7fe0   ; cyan (0,31,31)
LIVE_COLOUR_2    = $7fff   ; white (31,31,31)
LIVE_COLOUR_3    = $001f   ; red (31,0,0)
; live shadow at $7E:1F40 (24 bytes, little-endian). The base extended block and scene shadows are
; suppressed for VARIANT_LIVE because this record overlaps $1F40-$1F57; only the $1F00 report is shared.
LIVE_SH_FRAME    = $1F40   ; u32 guest frame index
LIVE_SH_X        = $1F44   ; u16 object x
LIVE_SH_Y        = $1F46   ; u16 OAM y byte
LIVE_SH_PHASE    = $1F48   ; u16 palette phase (frame >> 4)
LIVE_SH_FLG      = $1F4A   ; u8
LIVE_SH_DIR      = $1F4B   ; u8
LIVE_SH_MVOL     = $1F4C   ; u8
LIVE_SH_PITCH    = $1F4D   ; u16
LIVE_SH_NOTE     = $1F4F   ; u8
LIVE_SH_KON      = $1F50   ; u16 key-on count
LIVE_SH_KOFF     = $1F52   ; u16 key-off count
LIVE_SH_PAD      = $1F54   ; u32 explicit zero pad
LIVE_SHADOW_SIZE = 24
; live shadow sound fields (plan 32-04): the values the original SPC700 DSP driver writes. The control keeps
; the muted LIVE_CONTROL_* values so its shadow never moves.
LIVE_FLG         = $20     ; FLG: mute (bit 6) and soft reset (bit 7) clear, echo write disabled (bit 5)
LIVE_DIR         = $02     ; DIR page $0200 (the payload's own DIR entry sits at $027C)
LIVE_MVOL        = $40     ; master volume L/R (half)
LIVE_PITCH       = 901     ; $0385 -> 32000 * 901 / 4096 = 7039 Hz BRR rate -> 439.94 Hz per 16-sample loop
LIVE_NOTE        = 69      ; MIDI A4
LIVE_KON_COUNT   = 1       ; one key-on
LIVE_KOFF_COUNT  = 0
LIVE_CONTROL_FLG         = $E0
LIVE_CONTROL_DIR         = 0
LIVE_CONTROL_MVOL        = 0
LIVE_CONTROL_PITCH       = 0
LIVE_CONTROL_NOTE        = 0
LIVE_CONTROL_KON_COUNT   = 0
LIVE_CONTROL_KOFF_COUNT  = 0

; ---- failure bits (bit 0 signature, bit 1 command echo, bit 2 index echo, bit 3 execute echo,
;      bit 4 program ack, bit 5 PPU readback)
FAIL_SIG         = $0001
FAIL_CMD         = $0002
FAIL_INDEX       = $0004
FAIL_EXEC        = $0008
FAIL_ACK         = $0010
FAIL_PPU         = $0020

; ---- bounded poll length. One poll iteration is ~5 CPU instructions (~14 CPU cycles, ~115 master clocks
;      at 8 master clocks per CPU cycle); the SPC700 answers one port step in ~11 iterations, so 1024
;      iterations (~0.33 frame) leaves a wide margin and still finishes a stalled handshake quickly.
POLL_TIMEOUT     = 1024

; ---- S0 report block at $7E:1F00 (include/superfriendo/superfriendo.h layout) and the extended boot block at $7E:1F40
RPT_VERSION      = $1F00   ; u8  = 1
RPT_VERDICT      = $1F01   ; u16 = $600D pass / $DEAD fail
RPT_FAILURE      = $1F03   ; u16 failure bits
RPT_MANUAL       = $1F05   ; u16 = 0
RPT_AUTO         = $1F07   ; u16 = 0
RPT_EVENTS       = $1F09   ; u16 = 0
RPT_NMI          = $1F0B   ; u16 = 0
RPT_IRQ          = $1F0D   ; u16 = 0
RPT_PPU          = $1F0F   ; u8  bit 0 = the CGRAM readback matched the authored backdrop
EXT_MAGIC        = $1F40   ; u16 = $424F
EXT_SIGNATURE    = $1F42   ; u16 = $BBAA (observed signature)
EXT_CMD          = $1F44   ; u8  = $CC (observed first command echo)
EXT_INDEX        = $1F45   ; u8  = 18 (payload bytes uploaded)
EXT_ACK          = $1F46   ; 4 bytes = $5A $A5 $C3 $3C (observed program ack)
EXT_SCENE        = $1F4A   ; u16 = SCENE_BACKDROP (scene shadow)
EXT_FRAME        = $1F4C   ; u8  = 1 once display is on
EXT_FAILURE      = $1F4D   ; u16 = failure bits (mirror)
; scene shadows at $1F50 (the values the guest wrote; the model re-derives each from this file)
EXT_BGMODE       = $1F50   ; u8
EXT_BG1SC        = $1F51   ; u8
EXT_BG2SC        = $1F52   ; u8
EXT_BG3SC        = $1F53   ; u8
EXT_BG12NBA      = $1F54   ; u8
EXT_BG34NBA      = $1F55   ; u8
EXT_OBSEL        = $1F56   ; u8
EXT_BG1HOFS      = $1F58   ; u16
EXT_BG1VOFS      = $1F5A   ; u16
EXT_BG2HOFS      = $1F5C   ; u16
EXT_BG2VOFS      = $1F5E   ; u16
EXT_BG3HOFS      = $1F60   ; u16
EXT_BG3VOFS      = $1F62   ; u16
EXT_CGWSEL       = $1F64   ; u8
EXT_CGADSUB      = $1F65   ; u8
EXT_W12SEL       = $1F66   ; u8
EXT_W34SEL       = $1F67   ; u8
EXT_WOBJSEL      = $1F68   ; u8
EXT_WH0          = $1F69   ; u8
EXT_WH1          = $1F6A   ; u8
EXT_WH2          = $1F6B   ; u8
EXT_WH3          = $1F6C   ; u8
EXT_WBGLOG       = $1F6D   ; u8
EXT_WOBJLOG      = $1F6E   ; u8
EXT_TM           = $1F6F   ; u8
EXT_TS           = $1F70   ; u8
EXT_TMW          = $1F71   ; u8
EXT_TSW          = $1F72   ; u8
EXT_INIDISP      = $1F73   ; u8
EXT_HDMAEN       = $1F74   ; u8
EXT_MOSAIC       = $1F75   ; u8  (mosaic variant only: the raw $2106 value)

; ---- report values
RPT_VERSION_VAL  = 1
VERDICT_PASS     = $600D
VERDICT_FAIL     = $DEAD
EXT_MAGIC_VAL    = $424F
FRAME_READY      = 1

; ---- stack
STACK_TOP        = $1DFF
