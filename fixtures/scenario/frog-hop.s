; fixtures/scenario/frog-hop.s - "Frog Hop": an original side-scrolling platformer scenario (06-05c).
;
; Provenance: written for this repository from the SNES hardware register documentation and the project's own
; game rules (fixtures/scenario/consts.inc). It contains no third-party code, art, data or tables. It is
; NOT Castle Platformer, is not derived from it, and implies no compatibility with it or any other title.
; Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
;
; What it exercises (so a replay can assert behaviour, not only a hash): mode 1 BG1 (64x32 map, 4bpp tiles),
; one 16x16 OBJ, horizontal BG1 scroll, hardware multiply ($4202/$4203/$4216), hardware divide
; ($4204/$4206/$4214), general DMA to VRAM/CGRAM/OAM, NMI, auto-joypad read, VRAM writes from NMI, WRAM
; state. It touches no IRQ timer, no HDMA and no APU port ($2140-$2143), and no cartridge RAM.
;
; Frame order inside the NMI handler (all logic is in the handler; the main loop only waits):
;   1 wait for auto-joypad completion, read $4218     5 coin check with the hardware divider, then multiplier
;   2 count the frame                                  6 BG1 scroll write
;   3 horizontal move (speed from the multiplier)     7 sprite 0 write to OAM
;   4 jump and gravity
; The same rules are restated in tools/scenario-model.c; the expected values come from that model.

.p816
.smart -
.include "consts.inc"

; ---- hardware registers
INIDISP  = $2100
OBSEL    = $2101
OAMADDL  = $2102
OAMADDH  = $2103
OAMDATA  = $2104
BGMODE   = $2105
MOSAIC   = $2106
BG1SC    = $2107
BG2SC    = $2108
BG3SC    = $2109
BG4SC    = $210A
BG12NBA  = $210B
BG34NBA  = $210C
BG1HOFS  = $210D
BG1VOFS  = $210E
VMAIN    = $2115
VMADDL   = $2116
VMDATAL  = $2118
CGADD    = $2121
TM       = $212C
TS       = $212D
TMW      = $212E
TSW      = $212F
CGWSEL   = $2130
CGADSUB  = $2131
SETINI   = $2133
NMITIMEN = $4200
WRMPYA   = $4202
WRMPYB   = $4203
WRDIVL   = $4204
WRDIVB   = $4206
MDMAEN   = $420B
HDMAEN   = $420C
MEMSEL   = $420D
RDNMI    = $4210
HVBJOY   = $4212
RDDIVL   = $4214
RDMPYL   = $4216
JOY1L    = $4218
DMAP0    = $4300
BBAD0    = $4301
A1T0L    = $4302
A1B0     = $4304
DAS0L    = $4305

.macro ACC8
  sep #$20
  .a8
.endmacro
.macro ACC16
  rep #$20
  .a16
.endmacro

; DMA channel 0, immediate parameters: mode, B-bus register, source address, byte count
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

  ; clear the report/state area and the coin flags, $1E00-$1FFF
  ACC16
  ldx #$01FE
@clear_state:
  stz $1E00,x
  dex
  dex
  bpl @clear_state
  ; clear the OAM shadow, $0200-$041F, then hide all 128 sprites and mark sprite 0 large
  ldx #$021E
@clear_oam:
  stz OAM_SHADOW,x
  dex
  dex
  bpl @clear_oam
  ACC8
  lda #$F0
  ldx #$0000
  ldy #128
@hide:
  sta OAM_SHADOW+1,x
  inx
  inx
  inx
  inx
  dey
  bne @hide
  lda #$02
  sta OAM_SHADOW+512        ; high table byte 0: sprite 0 size bit (16x16), x bit 8 clear

  ; PPU registers: mode 1, BG1 map $0000 (64x32), BG1 tiles $2000, OBJ tiles $4000, BG1 + OBJ on the main screen
  lda #$02
  sta OBSEL                 ; 8x8/16x16 objects, name base word $4000
  lda #$01
  sta BGMODE
  stz MOSAIC
  lda #$01
  sta BG1SC                 ; word address $0000, size 64x32
  stz BG2SC
  stz BG3SC
  stz BG4SC
  lda #$02
  sta BG12NBA               ; BG1 characters at word $2000
  stz BG34NBA
  stz BG1HOFS
  stz BG1HOFS
  stz BG1VOFS
  stz BG1VOFS
  stz CGWSEL
  stz CGADSUB
  stz SETINI
  stz TS
  stz TMW
  stz TSW
  lda #$11
  sta TM
  lda #$80
  sta VMAIN                 ; word increments after the high byte

  ; palettes
  stz CGADD
  DMA0 $00, $22, Assets+ASSET_BG_PAL, 32
  lda #128
  sta CGADD
  DMA0 $00, $22, Assets+ASSET_OBJ_PAL, 32
  ; VRAM: tilemap, BG tiles, object tiles (two object rows)
  ldx #$0000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_MAP, 4096
  ldx #$2000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_BG_TILES, 192
  ldx #$4000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_OBJ_ROW0, 128
  ldx #$4100
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_OBJ_ROW1, 128
  ; OAM from the shadow
  stz OAMADDL
  stz OAMADDH
  DMA0 $00, $04, OAM_SHADOW, 544

  ; game state (everything else is already zero)
  ACC16
  lda #STATE_MAGIC
  sta ST_MAGIC
  lda #PX_START
  sta ST_PX
  lda #GROUND_FIX
  sta ST_YFIX
  lda #1
  sta ST_ONGROUND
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
  inc ST_FRAME
  lda ST_FRAME
  sta RPT_NMI_COUNT

  ; speed = WALK_BASE * (RUN_MULT if Y held else 1), from the hardware multiplier
  ACC8
  lda #WALK_BASE
  sta WRMPYA
  lda ST_PAD+1
  and #.hibyte(PAD_Y)
  beq @walk
  lda #RUN_MULT
  bra @set_mult
@walk:
  lda #1
@set_mult:
  sta WRMPYB
  nop
  nop
  nop
  nop
  nop
  nop
  ACC16
  lda RDMPYL
  sta ST_SPEED

  ; horizontal move: exactly one of Left/Right moves, clamped to 0..PX_MAX
  lda ST_PAD
  and #(PAD_LEFT | PAD_RIGHT)
  cmp #PAD_RIGHT
  beq @right
  cmp #PAD_LEFT
  beq @left
  bra @hdone
@right:
  stz ST_FACE
  lda ST_PX
  clc
  adc ST_SPEED
  cmp #(PX_MAX + 1)
  bcc @store_px
  lda #PX_MAX
  bra @store_px
@left:
  lda #1
  sta ST_FACE
  lda ST_PX
  sec
  sbc ST_SPEED
  bcs @store_px
  lda #0
@store_px:
  sta ST_PX
@hdone:

  ; jump (B held while standing) and gravity
  lda ST_PAD
  and #PAD_B
  beq @nojump
  lda ST_ONGROUND
  beq @nojump
  lda #JUMP_VY
  sta ST_VY
  stz ST_ONGROUND
@nojump:
  lda ST_ONGROUND
  bne @vdone
  lda ST_VY
  clc
  adc #GRAVITY
  sta ST_VY
  clc
  adc ST_YFIX
  sta ST_YFIX
  cmp #GROUND_FIX
  bcc @vdone                ; still above the ground
  lda #GROUND_FIX
  sta ST_YFIX
  stz ST_VY
  lda #1
  sta ST_ONGROUND
@vdone:

  ; column = (px + 8) / 8 from the hardware divider
  lda ST_PX
  clc
  adc #8
  sta WRDIVL
  ACC8
  lda #8
  sta WRDIVB
  nop
  nop
  nop
  nop
  nop
  nop
  nop
  nop
  nop
  nop
  ACC16
  lda RDDIVL
  sta ST_COLUMN
  tax
  ACC8
  lda Assets+ASSET_COINS,x
  beq @nocoin
  lda COLLECTED,x
  bne @nocoin
  lda ST_YFIX+1
  cmp #.hibyte(GROUND_FIX - COIN_REACH_FIX)
  bcc @nocoin               ; too high above the ground to pick it up
  lda #1
  sta COLLECTED,x
  lda Assets+ASSET_COINS,x
  sta WRMPYA
  lda #COIN_BASE_SCORE
  sta WRMPYB
  nop
  nop
  nop
  nop
  nop
  nop
  ACC16
  lda RDMPYL
  clc
  adc ST_SCORE
  sta ST_SCORE
  inc ST_COINS
  txa
  cmp #32
  bcs @right_screen
  clc
  adc #(COIN_ROW * 32)
  bra @erase
@right_screen:
  clc
  adc #(32 * 32 + COIN_ROW * 32 - 32)
@erase:
  sta VMADDL                ; erase the coin tile (tile 0, palette 0)
  stz VMDATAL
  ACC8
@nocoin:

  ; scroll x = clamp(px - SCROLL_BIAS, 0, SCROLL_MAX)
  ACC16
  lda ST_PX
  sec
  sbc #SCROLL_BIAS
  bcs @scroll_pos
  lda #0
@scroll_pos:
  cmp #(SCROLL_MAX + 1)
  bcc @scroll_ok
  lda #SCROLL_MAX
@scroll_ok:
  sta ST_SCX
  ACC8
  sta BG1HOFS
  xba
  sta BG1HOFS

  ; sprite 0: x, y, tile, attributes
  ACC16
  lda ST_PX
  sec
  sbc ST_SCX
  ACC8
  stz OAMADDL
  stz OAMADDH
  sta OAMDATA
  lda ST_YFIX+1
  sec
  sbc #1
  sta OAMDATA
  lda ST_ONGROUND
  beq @air
  lda #0
  bra @tile
@air:
  lda #2
@tile:
  sta OAMDATA
  lda ST_FACE
  beq @attr_right
  lda #$60
  bra @attr
@attr_right:
  lda #$20
@attr:
  sta OAMDATA

  ACC16
  ply
  plx
  pla
  rti

Stub:
  rti

.segment "RODATA"
Assets:
  .incbin "scenario-assets.bin"

.segment "HEADER"
  .byte "FROG HOP ORIGINAL SCN"   ; 21 bytes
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
