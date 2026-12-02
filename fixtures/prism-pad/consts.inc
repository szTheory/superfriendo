; fixtures/prism-pad/consts.inc - game constants and the documented WRAM map of the "Prism Pad" scenario.
; Original to this repository (09-04). This file is the authored game specification: the Prism Pad game source
; uses it as ca65 source, and tools/prism-model.c reads the same `NAME = value` lines to derive the expected
; semantic values from the input recording. Format: `NAME = decimal|$hex` at line start, then optional
; `; comment`. Keep one definition per line.

; ---- asset blob layout (scripts/gen-prism-assets.sh)
; sum check: 32 + 160 + 2048 + 2048 + 320 + 4352 + 49 = 9009 (the generator enforces the size)
ASSET_PAL        = 0
ASSET_PAL_SIZE   = 32
ASSET_BG_TILES   = 32
ASSET_BG_TILES_SIZE = 160
ASSET_BG1_MAP    = 192
ASSET_BG1_MAP_SIZE = 2048
ASSET_BG2_MAP    = 2240
ASSET_BG2_MAP_SIZE = 2048
ASSET_M7_PIX     = 4288
ASSET_M7_PIX_SIZE = 320
ASSET_M7_MAP     = 4608
ASSET_M7_MAP_SIZE = 4352
ASSET_HDMA       = 8960
ASSET_HDMA_SIZE  = 49
ASSET_SIZE       = 9009

; ---- game rules
STAGE_MAX        = 4       ; stage 0..4, saturating at 4
PRESET_MASK      = 3       ; preset = (preset + 1) AND 3 on an A rising edge in stage 4
WIPE_STEP        = 4       ; stage 1: wipe = min(WIPE_MAX, wipe + WIPE_STEP) every NMI
WIPE_MAX         = 252
WIN_COLOR_LEFT   = 96      ; stage 2 colour window W1 = [96, 159]
WIN_COLOR_RIGHT  = 159
BAND_LINES       = 9       ; stage 3 HDMA: 24 bands of 9 lines
BAND_COUNT       = 24
BAND_DATA_BASE   = $80     ; $2132 data byte of band k is $80 + k (blue intensity k)

; ---- stage register values (register values written by each stage entry)
S0_BGMODE        = 1
S0_TM            = $01
S1_TM            = $03
S1_TMW           = $01
S1_W12SEL        = $0A
S1_WBGLOG        = $02     ; XOR
S2_TM            = $01
S2_TS            = $02
S2_TMW           = 0
S2_W12SEL        = 0
S2_TSW           = 0
S2_WOBJSEL       = $20
S2_CGWSEL        = $22     ; subscreen operand, prevent inside the colour window
S2_CGADSUB       = $41     ; add, half, BG1
S3_TM            = 0
S3_TS            = 0
S3_CGWSEL        = $00
S3_CGADSUB       = $20     ; add, backdrop
S3_COLDATA_R     = $20     ; red 0
S3_COLDATA_G     = $40     ; green 0
S3_HDMAEN        = $01
S3_DMAP          = $00
S3_BBUS          = $32
S4_BGMODE        = 7
S4_TM            = $01
S4_TS            = 0
S4_VMAIN_MAP     = $00     ; map to $2118, increment after low byte
S4_VMAIN_PIX     = $80     ; characters to $2119, increment after high byte

; ---- mode 7 presets (A, B, C, D, CX, CY, HOFS, VOFS are 16-bit; M7SEL is 8-bit)
P0_M7SEL         = $00     ; identity
P0_A             = $0100
P0_B             = $0000
P0_C             = $0000
P0_D             = $0100
P0_CX            = 0
P0_CY            = 0
P0_HOFS          = 0
P0_VOFS          = 0
P1_M7SEL         = $00     ; rotate by 90 degrees: px = Sy, py = 256 - Sx
P1_A             = $0000
P1_B             = $0100
P1_C             = $FF00
P1_D             = $0000
P1_CX            = 128
P1_CY            = 128
P1_HOFS          = 0
P1_VOFS          = 0
P2_M7SEL         = $01     ; identity with horizontal flip
P2_A             = $0100
P2_B             = $0000
P2_C             = $0000
P2_D             = $0100
P2_CX            = 0
P2_CY            = 0
P2_HOFS          = 0
P2_VOFS          = 0
P3_M7SEL         = $80     ; transparent outside, offset -64 (columns x < 64 transparent)
P3_A             = $0100
P3_B             = $0000
P3_C             = $0000
P3_D             = $0100
P3_CX            = 0
P3_CY            = 0
P3_HOFS          = $1FC0
P3_VOFS          = 0

; ---- joypad bits as read from $4218 (auto-read word)
PAD_START        = $1000
PAD_A            = $0080

; ---- WRAM map (bank $7E, mirrored at $0000-$1FFF of every system bank)
; Report block, a subset compatible with the S0 report layout (harness reads 16 bytes at $7E:1F00):
RPT_VERSION      = $1F00   ; u8  = 1 once the game has initialised
RPT_NMI_COUNT    = $1F0B   ; u16 NMIs handled since the game started (S0 report nmi_count offset)
; Scenario state block at $7E:1F40 (all u16 little-endian):
ST_BASE          = $1F40
ST_MAGIC         = $1F40   ; = $5050 once initialised
ST_FRAME         = $1F42   ; frames processed (equals RPT_NMI_COUNT)
ST_STAGE         = $1F44   ; 0..4
ST_WIPE          = $1F46   ; stage 1 wipe extent
ST_PRESET        = $1F48   ; stage 4 preset 0..3
ST_PAD           = $1F4A   ; last auto-read joypad word
ST_PREV          = $1F4C   ; pad word of the previous NMI
; shadows of the last value the game wrote (0 until written):
SH_TM            = $1F4E
SH_TS            = $1F50
SH_TMW           = $1F52
SH_CGWSEL        = $1F54
SH_CGADSUB       = $1F56
SH_BGMODE        = $1F58
SH_M7SEL         = $1F5A
SH_M7A           = $1F5C
SH_M7B           = $1F5E
SH_M7C           = $1F60
SH_M7D           = $1F62
SH_M7X           = $1F64
SH_M7Y           = $1F66
SH_HOFS          = $1F68
SH_VOFS          = $1F6A
SH_HDMA          = $1F6C
STATE_MAGIC      = $5050
