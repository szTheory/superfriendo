; fixtures/prism-pad/prism-pad.s - "Prism Pad": an original colour-effects diagnostic scenario (09-06).
;
; Provenance: written for this repository from the SNES hardware register documentation and the project's own
; stage rules (fixtures/prism-pad/consts.inc, authored in plan 09-04). It contains no third-party code, art,
; data or tables, implies no compatibility with any title, and does not use the working project name.
; Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
;
; What it exercises (so a replay can assert behaviour, not only a hash): BG window masking (window 1 and 2,
; XOR logic), colour math against the subscreen with a colour window, an HDMA per-line fixed-colour gradient,
; and mode 7 with four matrix/flip/offset presets, all driven by Start (next stage) and A (next preset in
; stage 4) edges. General DMA is used only with an incrementing source and never to fill. The game never
; writes the display-control extension register, never reads the multiplier result registers, never touches an
; audio port and uses no IRQ timer.
;
; Frame order inside the NMI handler (all logic is in the handler; the main loop only waits):
;   1 wait for auto-joypad completion, read the pad word     4 per-frame update of the current stage
;   2 rising edges = pad AND NOT previous pad                5 frame counter and report block
;   3 Start edge: stage + 1 (saturating at 4) and its entry; in stage 4 an A edge: next preset
; The same rules are restated in tools/prism-model.c; the expected values come from that model.

.p816
.smart -
.include "consts.inc"

; ---- hardware registers (the game uses only the ones named here)
INIDISP  = $2100
BGMODE   = $2105
BG1SC    = $2107
BG2SC    = $2108
BG12NBA  = $210B
BG1HOFS  = $210D
BG1VOFS  = $210E
BG2HOFS  = $210F
BG2VOFS  = $2110
VMAIN    = $2115
VMADDL   = $2116
VMDATAL  = $2118
M7SEL    = $211A
M7A      = $211B
M7B      = $211C
M7C      = $211D
M7D      = $211E
M7X      = $211F
M7Y      = $2120
CGADD    = $2121
W12SEL   = $2123
W34SEL   = $2124
WOBJSEL  = $2125
WH0      = $2126
WH1      = $2127
WH2      = $2128
WH3      = $2129
WBGLOG   = $212A
WOBJLOG  = $212B
TM       = $212C
TS       = $212D
TMW      = $212E
TSW      = $212F
CGWSEL   = $2130
CGADSUB  = $2131
COLDATA  = $2132
NMITIMEN = $4200
MDMAEN   = $420B
HDMAEN   = $420C
MEMSEL   = $420D
RDNMI    = $4210
HVBJOY   = $4212
JOY1L    = $4218
DMAP0    = $4300
BBAD0    = $4301
A1T0L    = $4302
A1B0     = $4304
DAS0L    = $4305

STACK_TOP = $1EFF         ; below the report and state block at $1F00
TMP0      = $00           ; direct page scratch (the direct page is $0000)
TMP2      = $02

.macro ACC8
  sep #$20
  .a8
.endmacro
.macro ACC16
  rep #$20
  .a16
.endmacro

; DMA channel 0, immediate parameters: mode, B-bus register, source address, byte count (incrementing source)
.macro DMA0 mode, breg, src, count
  lda #mode
  sta DMAP0
  lda #breg
  sta BBAD0
  ldx #.loword(src)
  stx A1T0L
  lda #.bankbyte(src)
  sta A1B0
  ldx #count
  stx DAS0L
  lda #$01
  sta MDMAEN
.endmacro

; write a register and its shadow word (the shadow high byte stays 0), 8-bit accumulator
.macro WR reg, sh, val
  lda #val
  sta reg
  sta sh
.endmacro
; write a register only
.macro WRN reg, val
  lda #val
  sta reg
.endmacro
; write the 16-bit shadow SH to a write-twice register, low byte first, 8-bit accumulator
.macro W2 sh, reg
  lda sh
  sta reg
  lda sh+1
  sta reg
.endmacro

.segment "CODE"

Reset:
  sei
  clc
  xce                       ; native mode
  rep #$10
  .i16
  sep #$20
  .a8
  ldx #STACK_TOP
  txs
  phk
  plb                       ; data bank 0: WRAM mirror, PPU and CPU registers by absolute address
  ACC16
  lda #$0000
  tcd
  ACC8
  lda #$8F
  sta INIDISP               ; forced blank
  stz NMITIMEN
  stz HDMAEN
  stz MDMAEN
  stz MEMSEL

  ; clear the report and state area, $1F00-$1FFF
  ACC16
  ldx #$00FE
@clear_state:
  stz $1F00,x
  dex
  dex
  bpl @clear_state
  ACC8

  ; PPU registers: mode 1, BG1 map word $0000, BG2 map word $0400 (both 32x32), characters at word $1000,
  ; BG1 on the main screen, windows and colour math off, scroll 0
  lda #S0_BGMODE
  sta BGMODE
  stz BG1SC
  lda #$04
  sta BG2SC
  lda #$11
  sta BG12NBA
  stz BG1HOFS
  stz BG1HOFS
  stz BG1VOFS
  stz BG1VOFS
  stz BG2HOFS
  stz BG2HOFS
  stz BG2VOFS
  stz BG2VOFS
  stz W12SEL
  stz W34SEL
  stz WOBJSEL
  stz WBGLOG
  stz WOBJLOG
  stz TMW
  stz TSW
  stz CGWSEL
  stz CGADSUB
  stz TS
  lda #S0_TM
  sta TM
  lda #$80
  sta VMAIN                 ; word increments after the high byte

  ; palette, then BG maps and BG characters, all general DMA with an incrementing source
  stz CGADD
  DMA0 $00, $22, Assets+ASSET_PAL, ASSET_PAL_SIZE
  ldx #$0000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_BG1_MAP, ASSET_BG1_MAP_SIZE
  ldx #$0400
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_BG2_MAP, ASSET_BG2_MAP_SIZE
  ldx #$1000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_BG_TILES, ASSET_BG_TILES_SIZE

  ; game state (everything else is already zero)
  ACC16
  lda #STATE_MAGIC
  sta ST_MAGIC
  ACC8
  lda #1
  sta RPT_VERSION

  lda #$0F
  sta INIDISP               ; display on, full brightness
  lda #$81
  sta NMITIMEN              ; NMI and auto-joypad read
  cli
@idle:
  wai
  bra @idle

Nmi:
  rep #$30
  .a16
  .i16
  pha
  phx
  phy
  ACC8
  lda RDNMI                 ; acknowledge
@wait_start:
  lda HVBJOY
  and #$01
  beq @wait_start           ; the auto-read starts a few hundred clocks after V-Blank begins
@wait_done:
  lda HVBJOY
  and #$01
  bne @wait_done            ; auto-joypad read still busy
  ACC16
  lda JOY1L
  sta ST_PAD
  ; rising edges = pad AND NOT previous pad; previous = pad
  lda ST_PREV
  eor #$FFFF
  and ST_PAD
  sta TMP2
  lda ST_PAD
  sta ST_PREV

  ; Start edge: next stage, saturating at STAGE_MAX
  lda TMP2
  and #PAD_START
  beq @no_start
  lda ST_STAGE
  cmp #STAGE_MAX
  bcs @no_start
  inc a
  sta ST_STAGE
  cmp #1
  bne @not_e1
  jsr EnterStage1
  bra @no_start
@not_e1:
  cmp #2
  bne @not_e2
  jsr EnterStage2
  bra @no_start
@not_e2:
  cmp #3
  bne @not_e3
  jsr EnterStage3
  bra @no_start
@not_e3:
  jsr EnterStage4
@no_start:

  ; stage 4: an A edge selects the next preset
  lda ST_STAGE
  cmp #STAGE_MAX
  bne @no_a
  lda TMP2
  and #PAD_A
  beq @no_a
  lda ST_PRESET
  inc a
  and #PRESET_MASK
  sta ST_PRESET
  jsr ApplyPreset
@no_a:

  ; per-frame update: only stage 1 moves (the window wipe)
  lda ST_STAGE
  cmp #1
  bne @no_update
  lda ST_WIPE
  clc
  adc #WIPE_STEP
  cmp #(WIPE_MAX + 1)
  bcc @wipe_ok
  lda #WIPE_MAX
@wipe_ok:
  sta ST_WIPE
  ACC8
  stz WH0
  lda ST_WIPE
  sta WH1
  lda #255
  sec
  sbc ST_WIPE
  sta WH2
  lda #255
  sta WH3
  ACC16
@no_update:

  ; frame counter and report block
  inc ST_FRAME
  lda ST_FRAME
  sta RPT_NMI_COUNT

  ply
  plx
  pla
  rti

; ---- stage entries: called and returning with a 16-bit accumulator
EnterStage1:
  ACC16
  stz ST_WIPE
  ACC8
  WR BGMODE, SH_BGMODE, S0_BGMODE
  WR TM, SH_TM, S1_TM
  WR TMW, SH_TMW, S1_TMW
  WRN W12SEL, S1_W12SEL
  WRN WBGLOG, S1_WBGLOG
  ACC16
  rts

EnterStage2:
  ACC8
  WR TMW, SH_TMW, S2_TMW
  WRN W12SEL, S2_W12SEL
  WR TM, SH_TM, S2_TM
  WR TS, SH_TS, S2_TS
  WRN TSW, S2_TSW
  WRN WH0, WIN_COLOR_LEFT
  WRN WH1, WIN_COLOR_RIGHT
  WRN WOBJSEL, S2_WOBJSEL
  WR CGWSEL, SH_CGWSEL, S2_CGWSEL
  WR CGADSUB, SH_CGADSUB, S2_CGADSUB
  ACC16
  rts

EnterStage3:
  ACC8
  WR TM, SH_TM, S3_TM
  WR TS, SH_TS, S3_TS
  WR CGWSEL, SH_CGWSEL, S3_CGWSEL
  WR CGADSUB, SH_CGADSUB, S3_CGADSUB
  WRN COLDATA, S3_COLDATA_R
  WRN COLDATA, S3_COLDATA_G
  ; HDMA channel 0: direct addressing, one register ($2132) per line, table in the ROM bank
  WRN DMAP0, S3_DMAP
  WRN BBAD0, S3_BBUS
  ldx #.loword(Assets+ASSET_HDMA)
  stx A1T0L
  lda #.bankbyte(Assets+ASSET_HDMA)
  sta A1B0
  WR HDMAEN, SH_HDMA, S3_HDMAEN
  ACC16
  rts

EnterStage4:
  ACC8
  WRN INIDISP, $8F          ; forced blank guards the map and character copies
  stz HDMAEN
  stz SH_HDMA
  ; mode 7 map (low bytes) then characters (high bytes), both general DMA, incrementing source
  WRN VMAIN, S4_VMAIN_MAP
  ldx #$0000
  stx VMADDL
  DMA0 $00, $18, Assets+ASSET_M7_MAP, ASSET_M7_MAP_SIZE
  WRN VMAIN, S4_VMAIN_PIX
  ldx #$0000
  stx VMADDL
  DMA0 $00, $19, Assets+ASSET_M7_PIX, ASSET_M7_PIX_SIZE
  WR BGMODE, SH_BGMODE, S4_BGMODE
  WR TM, SH_TM, S4_TM
  WR TS, SH_TS, S4_TS
  WR TMW, SH_TMW, 0
  WR CGWSEL, SH_CGWSEL, 0
  WR CGADSUB, SH_CGADSUB, 0
  WRN INIDISP, $0F
  ACC16
  stz ST_PRESET
  jsr ApplyPreset
  rts

; apply preset ST_PRESET: copy its nine words to the shadows SH_M7SEL..SH_VOFS (contiguous, same order as the
; table), then write the registers from the shadows, low byte first
ApplyPreset:
  ACC16
  lda ST_PRESET
  asl a
  sta TMP0                  ; 2p
  asl a
  asl a
  asl a                     ; 16p
  clc
  adc TMP0                  ; 18p = table offset
  tax
  ldy #0
@copy:
  lda PresetTbl,x
  sta SH_M7SEL,y
  inx
  inx
  iny
  iny
  cpy #18
  bne @copy
  ACC8
  lda SH_M7SEL
  sta M7SEL
  W2 SH_M7A, M7A
  W2 SH_M7B, M7B
  W2 SH_M7C, M7C
  W2 SH_M7D, M7D
  W2 SH_M7X, M7X
  W2 SH_M7Y, M7Y
  W2 SH_HOFS, BG1HOFS       ; the same address as the mode 7 horizontal scroll register
  W2 SH_VOFS, BG1VOFS
  ACC16
  rts

Stub:
  rti

.segment "RODATA"
PresetTbl:
  .word P0_M7SEL, P0_A, P0_B, P0_C, P0_D, P0_CX, P0_CY, P0_HOFS, P0_VOFS
  .word P1_M7SEL, P1_A, P1_B, P1_C, P1_D, P1_CX, P1_CY, P1_HOFS, P1_VOFS
  .word P2_M7SEL, P2_A, P2_B, P2_C, P2_D, P2_CX, P2_CY, P2_HOFS, P2_VOFS
  .word P3_M7SEL, P3_A, P3_B, P3_C, P3_D, P3_CX, P3_CY, P3_HOFS, P3_VOFS
Assets:
  .incbin "prism-assets.bin"

.segment "HEADER"
  .byte "PRISM PAD DIAGNOSTIC "  ; 21 bytes
  .byte $20                       ; LoROM, slow
  .byte $00                       ; ROM only
  .byte $05                       ; 32 KiB
  .byte $00                       ; no cartridge RAM
  .byte $01                       ; region byte (accepted by the S0 profile)
  .byte $33                       ; extended header marker
  .byte $00                       ; version
  .word $FFFF                     ; complement (patched by tools/sfc-header-fix.c)
  .word $0000                     ; checksum (patched)

.segment "VECTORS"
  .word 0, 0
  .word Stub                       ; COP (native)
  .word Stub                       ; BRK (native)
  .word Stub                       ; ABORT (native)
  .word Nmi                       ; NMI (native)
  .word 0
  .word Stub                       ; IRQ (native)
  .word 0, 0
  .word Stub                       ; COP (emulation)
  .word 0
  .word Stub                       ; ABORT (emulation)
  .word Stub                       ; NMI (emulation)
  .word Reset                     ; RESET
  .word Stub                       ; IRQ/BRK (emulation)
