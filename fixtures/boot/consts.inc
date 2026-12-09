; fixtures/boot/consts.inc - authored constants of the original boot-envelope guest (23-01).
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

; ---- asset blob layout (scripts/gen-boot-assets.sh -> boot-assets.bin)
ASSET_BG_PAL     = 0       ; 32-byte CGRAM palette, entry 0 is the backdrop
ASSET_SIZE       = 32

; ---- backdrop colour: 15-bit BGR entry 0 = R | G<<5 | B<<10 (R=8 G=16 B=24 -> $6208)
SCENE_BACKDROP   = $6208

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

; ---- S0 report block at $7E:1F00 (include/xkq/xkq.h layout) and the extended boot block at $7E:1F40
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

; ---- report values
RPT_VERSION_VAL  = 1
VERDICT_PASS     = $600D
VERDICT_FAIL     = $DEAD
EXT_MAGIC_VAL    = $424F
FRAME_READY      = 1

; ---- stack
STACK_TOP        = $1DFF
