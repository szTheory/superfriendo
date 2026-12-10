; fixtures/boot/boot-guest.s - original boot-envelope guest (23-01/23-02): SPC700 upload handshake and
; the full first-screen-shaped Mode 1 frame.
;
; Provenance: written for this repository from the documented clean-room upload protocol
; (docs/apu/ipl-clean-room.md) and the SNES hardware register documentation, plus the project's own
; constants (fixtures/boot/consts.inc) and generated scene (fixtures/boot/assets.spec). It contains no
; third-party code, art, data or tables. It is not derived from any commercial title and implies no
; compatibility with one. Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any
; public step).
;
; What it exercises (so a case can assert behaviour, not only a hash): the main-CPU side of the
; documented SPC700 upload protocol through $2140-$2143 (ready signature, destination, first command
; $CC, per-byte index echo, execute at destination, program ack); forced blank; a CGRAM palette upload,
; VRAM map/tile uploads and an OAM upload through general DMA; Mode 1 BG1/BG2 4bpp, BG3 2bpp and one
; 16x16 OBJ; a per-line HDMA COLDATA gradient used as the BG1 colour-math add operand; a colour window
; that confines the math to the left of the BG1 bar; INIDISP brightness; and a semantic pass/fail report
; in WRAM. It touches no NMI, no IRQ, no cartridge RAM and no DSP voice: the uploaded SPC700 program only
; writes the four output ports (silent, no audio claim).
;
; Model timing (stated, not claimed as hardware): the CPU polls the ports; the core runs the SPC700
; instruction-atomically in catch-up to the cumulative sample clock. Boot cycle counts and post-boot
; register values are NOT claimed. Every poll is bounded and sets a distinct failure bit; a stalled
; handshake still writes the report so a case sees a verdict instead of hanging.
;
; Variant controls (selected by a ca65 -D define, so a second ROM is built from this same source):
;   VARIANT_WRONG_HANDSHAKE  expect signature byte $AB instead of $AA -> signature poll times out (bit 0)
;   VARIANT_WRONG_UPLOAD     write running index + 1 -> the index-echo poll never matches (bit 2)
;   VARIANT_FRAME_CONTROL    write TM with the BG2 and OBJ bits cleared -> those pixels become the backdrop
;   VARIANT_WRONG_REGISTER   write CGWSEL/CGADSUB = 0 -> the normally blended band pixel is plain
;   VARIANT_LIVE             keep the base scene but move one 16x16 OBJ through a bounded $4212 frame loop
;                            and step CGRAM 129 through four colours; write the 24-byte shadow at $1F40 and
;                            suppress the base extended block/scene shadows (they share that region)
;   VARIANT_LIVE_CONTROL     same scene, static and muted: the loop waits on $4212 but writes nothing

.p816
.smart -
.include "consts.inc"

; The live variant uploads the 137-byte DSP driver; the live control keeps the base silent payload.
.ifdef VARIANT_LIVE
.ifndef VARIANT_LIVE_CONTROL
LIVE_SOUND = 1
.endif
.endif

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
BG12NBA  = $210B
BG34NBA  = $210C
BG1HOFS  = $210D
BG1VOFS  = $210E
BG2HOFS  = $210F
BG2VOFS  = $2110
BG3HOFS  = $2111
BG3VOFS  = $2112
VMAIN    = $2115
VMADDL   = $2116
VMADDH   = $2117
VMDATAL  = $2118
VMDATAH  = $2119
CGADD    = $2121
CGDATA   = $2122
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
HVBJOY   = $4212
DMAP0    = $4300
BBAD0    = $4301
A1T0L    = $4302
A1B0     = $4304
DAS0L    = $4305

; direct-page scratch (D = $0000): $00/$01 failure bits, $02/$03 CGRAM readback,
; $10-$13 live 32-bit frame counter, $14-$18 live loop scratch
FAIL     = $00
LIVE_XVAL      = $14     ; live loop: current object x (u8)
LIVE_PHASEVAL  = $15     ; live loop: current palette phase (u16 at $15/$16)
LIVE_CGLO      = $17     ; live loop: selected colour low/high byte
LIVE_CGHI      = $18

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

; write an 8-bit scene shadow
.macro SHADOW8 dst, val
  lda #val
  sta dst
.endmacro

; write the live shadow's sound fields (FLG/DIR/MVOL/pitch/note/KON/KOFF). The control keeps the muted
; LIVE_CONTROL_* values; Plan 04 replaces the live LIVE_* values with the DSP program values.
.macro LIVE_SOUND_FIELDS
.ifdef VARIANT_LIVE_CONTROL
  lda #LIVE_CONTROL_FLG
  sta LIVE_SH_FLG
  lda #LIVE_CONTROL_DIR
  sta LIVE_SH_DIR
  lda #LIVE_CONTROL_MVOL
  sta LIVE_SH_MVOL
  lda #<LIVE_CONTROL_PITCH
  sta LIVE_SH_PITCH
  lda #>LIVE_CONTROL_PITCH
  sta LIVE_SH_PITCH+1
  lda #LIVE_CONTROL_NOTE
  sta LIVE_SH_NOTE
  lda #<LIVE_CONTROL_KON_COUNT
  sta LIVE_SH_KON
  lda #>LIVE_CONTROL_KON_COUNT
  sta LIVE_SH_KON+1
  lda #<LIVE_CONTROL_KOFF_COUNT
  sta LIVE_SH_KOFF
  lda #>LIVE_CONTROL_KOFF_COUNT
  sta LIVE_SH_KOFF+1
.else
  lda #LIVE_FLG
  sta LIVE_SH_FLG
  lda #LIVE_DIR
  sta LIVE_SH_DIR
  lda #LIVE_MVOL
  sta LIVE_SH_MVOL
  lda #<LIVE_PITCH
  sta LIVE_SH_PITCH
  lda #>LIVE_PITCH
  sta LIVE_SH_PITCH+1
  lda #LIVE_NOTE
  sta LIVE_SH_NOTE
  lda #<LIVE_KON_COUNT
  sta LIVE_SH_KON
  lda #>LIVE_KON_COUNT
  sta LIVE_SH_KON+1
  lda #<LIVE_KOFF_COUNT
  sta LIVE_SH_KOFF
  lda #>LIVE_KOFF_COUNT
  sta LIVE_SH_KOFF+1
.endif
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

  ; clear the report/extended block $1F00-$1FFF and the failure accumulator
  ACC16
  lda #$0000
  sta FAIL
  ldx #$00FE
@clear:
  stz $1F00,x
  dex
  dex
  bpl @clear
  ACC8

  ; ============================ SPC700 upload handshake (BOOT-03) ============================
  ; wait for the ready signature: $2140 = $AA (or $AB for the wrong-handshake control), $2141 = $BB
  ldy #POLL_TIMEOUT
@wsig:
  lda APU_PORT0
.ifdef VARIANT_WRONG_HANDSHAKE
  cmp #$AB
.else
  cmp #SIG0
.endif
  bne @wsig_miss
  lda APU_PORT1
  cmp #SIG1
  beq @sig_ok
@wsig_miss:
  dey
  bne @wsig
  ACC16
  lda FAIL
  ora #FAIL_SIG
  sta FAIL
  ACC8
  jmp @hs_done
@sig_ok:
  ; header: destination $0200 to ports 2/3, transfer selector 1 to port 1, first command $CC to port 0
.ifndef VARIANT_LIVE
  ACC16
  lda #$BBAA
  sta EXT_SIGNATURE         ; observed signature $BBAA (low $AA, high $BB)
  ACC8
.endif
  lda #(SPC_DEST & $FF)
  sta APU_PORT2
  lda #(SPC_DEST >> 8)
  sta APU_PORT3
  lda #1
  sta APU_PORT1
  lda #CMD_FIRST
  sta APU_PORT0
  ; poll $2140 for the echoed command
  ldy #POLL_TIMEOUT
@wcmd:
  lda APU_PORT0
  cmp #CMD_FIRST
  beq @cmd_ok
  dey
  bne @wcmd
  ACC16
  lda FAIL
  ora #FAIL_CMD
  sta FAIL
  ACC8
  jmp @hs_done
@cmd_ok:
.ifndef VARIANT_LIVE
  lda #CMD_FIRST
  sta EXT_CMD              ; observed first command echo
.endif
  ; per byte: data byte to $2141, running index to $2140, poll $2140 for the echoed index
  ldx #0
@byte:
.ifdef LIVE_SOUND
  lda SpcPayloadLive,x
.else
  lda SpcPayload,x
.endif
  sta APU_PORT1
  txa
.ifdef VARIANT_WRONG_UPLOAD
  clc
  adc #1                   ; wrong-upload control: the routine echoes this, never the expected index
.endif
  sta APU_PORT0
  ldy #POLL_TIMEOUT
@widx:
  txa
  cmp APU_PORT0
  beq @idx_ok
  dey
  bne @widx
  ACC16
  lda FAIL
  ora #FAIL_INDEX
  sta FAIL
  ACC8
  jmp @hs_done
@idx_ok:
  inx
.ifdef LIVE_SOUND
  cpx #SPC_PAYLOAD_LEN_LIVE
.else
  cpx #SPC_PAYLOAD_LEN
.endif
  bne @byte
.ifndef VARIANT_LIVE
.ifdef LIVE_SOUND
  lda #SPC_PAYLOAD_LEN_LIVE
.else
  lda #SPC_PAYLOAD_LEN
.endif
  sta EXT_INDEX            ; 18 bytes (base) or 137 bytes (live DSP driver)
.endif
  ; execute: destination again, selector 0 (execute at destination), command = last index + 2
  lda #(SPC_DEST & $FF)
  sta APU_PORT2
  lda #(SPC_DEST >> 8)
  sta APU_PORT3
  stz APU_PORT1
.ifdef LIVE_SOUND
  lda #SPC_EXEC_CMD_LIVE
.else
  lda #SPC_EXEC_CMD
.endif
  sta APU_PORT0
  ; poll $2140 for the execute echo; the uploaded program may already have overwritten port 0 with the
  ; first ack byte, so on $5A fall through to the full four-port ack poll, never to a constants-only
  ; success: the program ack reported in WRAM must be observed, not assumed
  ldy #POLL_TIMEOUT
@wexec:
  lda APU_PORT0
  cmp #SPC_EXEC_CMD
  beq @exec_ok
  cmp #SPC_ACK_0
  beq @wack
  dey
  bne @wexec
  ACC16
  lda FAIL
  ora #FAIL_EXEC
  sta FAIL
  ACC8
  jmp @hs_done
@exec_ok:
  ; poll $2140-$2143 for the authored program ack $5A $A5 $C3 $3C
  ldy #POLL_TIMEOUT
@wack:
  lda APU_PORT0
  cmp #SPC_ACK_0
  bne @ack_miss
  lda APU_PORT1
  cmp #SPC_ACK_1
  bne @ack_miss
  lda APU_PORT2
  cmp #SPC_ACK_2
  bne @ack_miss
  lda APU_PORT3
  cmp #SPC_ACK_3
  beq @ack_ok
@ack_miss:
  dey
  bne @wack
  ACC16
  lda FAIL
  ora #FAIL_ACK
  sta FAIL
  ACC8
  jmp @hs_done
@ack_ok:
.ifndef VARIANT_LIVE
  lda #SPC_ACK_0
  sta EXT_ACK
  lda #SPC_ACK_1
  sta EXT_ACK+1
  lda #SPC_ACK_2
  sta EXT_ACK+2
  lda #SPC_ACK_3
  sta EXT_ACK+3
.endif
@hs_done:

  ; ============================ full Mode 1 scene setup (BOOT-04) ============================
  ; PPU registers under forced blank: Mode 1, 8x8 BG tiles, three disjoint bars plus one 16x16 OBJ
  lda #BGMODE_VAL
  sta BGMODE
  lda #BG1SC_VAL
  sta BG1SC
  lda #BG2SC_VAL
  sta BG2SC
  lda #BG3SC_VAL
  sta BG3SC
  lda #BG12NBA_VAL
  sta BG12NBA
  lda #BG34NBA_VAL
  sta BG34NBA
  lda #OBSEL_VAL
  sta OBSEL
  ; all scrolls are zero (write twice: low byte, then high byte)
  stz BG1HOFS
  stz BG1HOFS
  stz BG1VOFS
  stz BG1VOFS
  stz BG2HOFS
  stz BG2HOFS
  stz BG2VOFS
  stz BG2VOFS
  stz BG3HOFS
  stz BG3HOFS
  stz BG3VOFS
  stz BG3VOFS
  ; windows and colour math (the wrong-register control writes an authored no-math pair)
  lda #W12SEL_VAL
  sta W12SEL
  lda #W34SEL_VAL
  sta W34SEL
  lda #WOBJSEL_VAL
  sta WOBJSEL
  lda #WH0_VAL
  sta WH0
  lda #WH1_VAL
  sta WH1
  lda #WH2_VAL
  sta WH2
  lda #WH3_VAL
  sta WH3
  lda #WBGLOG_VAL
  sta WBGLOG
  lda #WOBJLOG_VAL
  sta WOBJLOG
.ifdef VARIANT_WRONG_REGISTER
  lda #CGWSEL_WRONG
  sta CGWSEL
  lda #CGADSUB_WRONG
  sta CGADSUB
.else
  lda #CGWSEL_VAL
  sta CGWSEL
  lda #CGADSUB_VAL
  sta CGADSUB
.endif
  lda #TS_VAL
  sta TS
  lda #TMW_VAL
  sta TMW
  lda #TSW_VAL
  sta TSW
.ifdef VARIANT_FRAME_CONTROL
  lda #TM_FRAME_CONTROL     ; frame control: BG2 (bit 1) and OBJ (bit 4) removed from the main screen
.else
  lda #TM_VAL
.endif
  sta TM
  lda #$80
  sta VMAIN                 ; word increments after the high byte

  ; palettes: BG palette at CGRAM 0, OBJ palette at CGRAM 128 (general DMA mode 0)
  stz CGADD
  DMA0 $00, $22, Assets+ASSET_BG_PAL, ASSET_BG_PAL_SIZE
  lda #128
  sta CGADD
  DMA0 $00, $22, Assets+ASSET_OBJ_PAL, ASSET_OBJ_PAL_SIZE

  ; CGRAM readback oracle: read entry 0 through $213B (low, then high 7 bits) and compare
  stz CGADD
  lda $213B
  sta $02
  lda $213B
  and #$7F
  sta $03
  ACC16
  lda $02
  cmp #SCENE_BACKDROP
  bne @ppu_bad
  ACC8
  lda #1
  sta RPT_PPU              ; bit 0: the DMA-backed upload read back correctly
  bra @ppu_done
@ppu_bad:
  ACC16
  lda $00
  ora #FAIL_PPU
  sta $00
  ACC8
  stz RPT_PPU
@ppu_done:

  ; BG maps at word $0000/$0400/$0800 (2048 bytes each; general DMA mode 1)
  ldx #$0000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_MAP1, ASSET_MAP1_SIZE
  ldx #$0400
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_MAP2, ASSET_MAP2_SIZE
  ldx #$0800
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_MAP3, ASSET_MAP3_SIZE

  ; BG1/BG2 4bpp characters at byte $4000/$6000 (word $2000/$3000)
  ldx #$2000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_BG_TILES, ASSET_BG_TILES_SIZE
  ldx #$3000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_BG_TILES, ASSET_BG_TILES_SIZE
  ; BG3 2bpp characters at byte $8000 (word $4000)
  ldx #$4000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_BG3_TILES, ASSET_BG3_TILES_SIZE
  ; OBJ characters at byte $C000 (word $6000); the bottom row is 16 tiles later (word $6100)
  ldx #$6000
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_OBJ_ROW0, ASSET_OBJ_ROW0_SIZE
  ldx #$6100
  stx VMADDL
  DMA0 $01, $18, Assets+ASSET_OBJ_ROW1, ASSET_OBJ_ROW1_SIZE

  ; OAM from the authored shadow (544 bytes; general DMA mode 0 to $2104)
  stz OAMADDL
  stz OAMADDH
  DMA0 $00, $04, Assets+ASSET_OAM, ASSET_OAM_SIZE

.ifdef VARIANT_MOSAIC
  ; ============================ $2106 mosaic scene (BOOT-02) ============================
  ; Purely additive: the base build assembles none of this block. BG1 keeps the base map/character bases
  ; and the base bar; only its tile 1 is overwritten with a vertical stripe pattern so the screen-anchored
  ; block origin fetch is visible. A nonzero BG1 scroll moves the fetched pixel without moving the block
  ; boundary. $2106 = $51 (6x6, BG1 only). The base colour window [0,63]/colour math (CGWSEL $10, CGADSUB
  ; $01, HDMA blue add) is kept, so the fetch is at the block origin while the window/math decision is at
  ; the actual pixel. TM stays the base $17 (BG1-BG3 + OBJ). This block sits before the base HDMA channel-0
  ; setup: its channel-0 DMA uploads reuse DMAP0/BBAD0/A1T0L/A1B0, and the base setup that follows
  ; re-initialises channel 0 for the COLDATA gradient (otherwise the HDMA table would be clobbered).
  ; overwrite BG1 tile 1 (char base byte $4000 -> word $2000; tile 1 = byte $4020 = word $2010)
  ldx #$2010
  stx VMADDL
  DMA0 $01, $18, MosaicTile1, MOSAIC_TILE_SIZE
  ; nonzero BG1 scroll (write-twice latch: low byte then high byte)
  lda #BG1HOFS_MOSAIC_VAL
  sta BG1HOFS
  stz BG1HOFS
  lda #BG1VOFS_MOSAIC_VAL
  sta BG1VOFS
  stz BG1VOFS
  ; 6x6 block, BG1 enabled only (BG2/BG3 stay unmosaicked on the main screen)
.ifdef VARIANT_MOSAIC_CONTROL
  lda #MOSAIC_CONTROL_VAL          ; control: $00 = 1x1 identity, no layer enabled -> no mosaicking
.else
  lda #MOSAIC_VAL
.endif
  sta MOSAIC
  ; move the 16x16 OBJ over the mosaicked BG1 bar: OAM slot 0 = x, y, tile, attr (priority 3, palette 0)
  stz OAMADDL
  stz OAMADDH
  lda #OBJ_MOSAIC_X
  sta OAMDATA
  lda #OBJ_MOSAIC_Y
  sta OAMDATA
  stz OAMDATA
  lda #OBJ_MOSAIC_ATTR
  sta OAMDATA
.endif

  ; HDMA channel 0: direct, one byte per line to COLDATA ($2132), table in the ROM bank
  stz DMAP0
  lda #$32
  sta BBAD0
  ldx #.loword(Assets+ASSET_HDMA)
  stx A1T0L
  lda #.bankbyte(Assets+ASSET_HDMA)
  sta A1B0
  lda #HDMAEN_VAL
  sta HDMAEN

.ifdef VARIANT_TILE16
  ; ============================ 16x16 BG1-BG3 sparse quadrant-probe scene (BOOT-01) ============================
  ; Purely additive: the base build assembles none of this block. Mode 1 with BG1/BG2/BG3 16x16, fresh map
  ; and character bases, colour math and HDMA off. Every non-probe map cell stays entry 0 -> tile 0 (blank)
  ; -> transparent, so each layer shows exactly one probe cell: BG1 at (0,0), BG2 at (0,2), BG3 at (0,4).
.ifdef VARIANT_TILE16_CONTROL
  lda #BGMODE_TILE16_CONTROL_VAL   ; control: clear BG2's 16x16 bit ($71 -> $51); BG1/BG3 stay 16x16
.else
  lda #BGMODE_TILE16_VAL
.endif
  sta BGMODE
  lda #BG1SC_TILE16_VAL
  sta BG1SC
  lda #BG2SC_TILE16_VAL
  sta BG2SC
  lda #BG3SC_TILE16_VAL
  sta BG3SC
  lda #BG12NBA_TILE16_VAL
  sta BG12NBA
  lda #BG34NBA_TILE16_VAL
  sta BG34NBA
  lda #OBSEL_VAL
  sta OBSEL
  ; all scrolls zero (write twice: low byte, then high byte)
  stz BG1HOFS
  stz BG1HOFS
  stz BG1VOFS
  stz BG1VOFS
  stz BG2HOFS
  stz BG2HOFS
  stz BG2VOFS
  stz BG2VOFS
  stz BG3HOFS
  stz BG3HOFS
  stz BG3VOFS
  stz BG3VOFS
  ; no colour math and no HDMA, so the quadrants are plain CGRAM colours
  lda #CGWSEL_OFF
  sta CGWSEL
  lda #CGADSUB_OFF
  sta CGADSUB
  lda #TM_TILE16_VAL
  sta TM
  lda #HDMAEN_OFF
  sta HDMAEN
  ; BG1/BG2 4bpp characters at byte $A000/$C000 (word $5000/$6000): tiles 0..19
  ldx #$5000
  stx VMADDL
  DMA0 $01, $18, Tile16Bg12, TILE16_BG12_SIZE
  ldx #$6000
  stx VMADDL
  DMA0 $01, $18, Tile16Bg12, TILE16_BG12_SIZE
  ; BG3 2bpp characters at byte $E000 (word $7000): tiles 0..19
  ldx #$7000
  stx VMADDL
  DMA0 $01, $18, Tile16Bg3, TILE16_BG3_SIZE
  ; one probe map cell per layer: entry 1 | palette<<10 (BG1 palette 0, BG2 palette 1, BG3 palette 2)
  ldx #$1000
  stx VMADDL
  DMA0 $01, $18, Tile16MapBg1, 2
  ldx #$1402
  stx VMADDL
  DMA0 $01, $18, Tile16MapBg2, 2
  ldx #$1804
  stx VMADDL
  DMA0 $01, $18, Tile16MapBg3, 2
  ; CGRAM entries the base palette does not author: BG1 palette 0 entries 1..4, BG3 palette 2 entries
  ; 9..11 (a 2bpp tile has only indices 0..3, so entry 12/pixel 4 cannot exist), BG2 palette 1 entries 17..20
  lda #$01
  sta CGADD
  DMA0 $00, $22, Tile16CgBg1, 8
  lda #$09
  sta CGADD
  DMA0 $00, $22, Tile16CgBg3, 6
  lda #$11
  sta CGADD
  DMA0 $00, $22, Tile16CgBg2, 8
.endif

  ; clear forced blank during vblank: poll $4212 bit 7, then INIDISP = $0F (display on, full brightness)
  ldy #POLL_TIMEOUT
@wvbl:
  lda HVBJOY
  and #$80
  bne @vbl_ok
  dey
  bne @wvbl
@vbl_ok:
  lda #INIDISP_VAL
  sta INIDISP
.ifndef VARIANT_LIVE
  lda #FRAME_READY
  sta EXT_FRAME
.else
  ; ============================ live variant setup (GUEST-01/02/04) ============================
  ; The base extended block and scene shadows are suppressed for this variant: the 24-byte live shadow
  ; at $1F40 overlaps them (EXT_FRAME at $1F4C is the shadow's MVOL byte). Only the 16-byte $1F00
  ; report is shared. Start OAM slot 0 at x 0 with colour 0, zero the guest frame counter and write the
  ; initial shadow (frame 0, x 0, phase 0) so the first displayed frame is the loop's frame 0.
  stz OAMADDL
  stz OAMADDH
  stz OAMDATA               ; x
  lda #LIVE_OBJ_Y
  sta OAMDATA               ; y (top - 1)
  lda #LIVE_OBJ_TILE
  sta OAMDATA               ; tile
  lda #LIVE_OBJ_ATTR
  sta OAMDATA               ; attr: priority 3, palette 0
  lda #LIVE_CG_INDEX
  sta CGADD
  lda #<LIVE_COLOUR_0
  sta CGDATA
  lda #>LIVE_COLOUR_0
  sta CGDATA
  stz LIVE_FRAME_LO
  stz LIVE_FRAME_LO+1
  stz LIVE_FRAME_HI
  stz LIVE_FRAME_HI+1
  stz LIVE_SH_FRAME
  stz LIVE_SH_FRAME+1
  stz LIVE_SH_FRAME+2
  stz LIVE_SH_FRAME+3
  stz LIVE_SH_X
  stz LIVE_SH_X+1
  lda #LIVE_OBJ_Y
  sta LIVE_SH_Y
  stz LIVE_SH_Y+1
  stz LIVE_SH_PHASE
  stz LIVE_SH_PHASE+1
  LIVE_SOUND_FIELDS
  stz LIVE_SH_PAD
  stz LIVE_SH_PAD+1
  stz LIVE_SH_PAD+2
  stz LIVE_SH_PAD+3
.endif

.ifndef VARIANT_LIVE
  ; ---- scene shadows at $1F50 (the values the guest wrote; the model re-derives each from consts.inc)
  SHADOW8 EXT_BGMODE, BGMODE_VAL
  SHADOW8 EXT_BG1SC, BG1SC_VAL
  SHADOW8 EXT_BG2SC, BG2SC_VAL
  SHADOW8 EXT_BG3SC, BG3SC_VAL
  SHADOW8 EXT_BG12NBA, BG12NBA_VAL
  SHADOW8 EXT_BG34NBA, BG34NBA_VAL
  SHADOW8 EXT_OBSEL, OBSEL_VAL
  ACC16
  lda #BG1HOFS_VAL
  sta EXT_BG1HOFS
  lda #BG1VOFS_VAL
  sta EXT_BG1VOFS
  lda #BG2HOFS_VAL
  sta EXT_BG2HOFS
  lda #BG2VOFS_VAL
  sta EXT_BG2VOFS
  lda #BG3HOFS_VAL
  sta EXT_BG3HOFS
  lda #BG3VOFS_VAL
  sta EXT_BG3VOFS
  ACC8
.ifdef VARIANT_WRONG_REGISTER
  SHADOW8 EXT_CGWSEL, CGWSEL_WRONG
  SHADOW8 EXT_CGADSUB, CGADSUB_WRONG
.else
  SHADOW8 EXT_CGWSEL, CGWSEL_VAL
  SHADOW8 EXT_CGADSUB, CGADSUB_VAL
.endif
  SHADOW8 EXT_W12SEL, W12SEL_VAL
  SHADOW8 EXT_W34SEL, W34SEL_VAL
  SHADOW8 EXT_WOBJSEL, WOBJSEL_VAL
  SHADOW8 EXT_WH0, WH0_VAL
  SHADOW8 EXT_WH1, WH1_VAL
  SHADOW8 EXT_WH2, WH2_VAL
  SHADOW8 EXT_WH3, WH3_VAL
  SHADOW8 EXT_WBGLOG, WBGLOG_VAL
  SHADOW8 EXT_WOBJLOG, WOBJLOG_VAL
.ifdef VARIANT_FRAME_CONTROL
  SHADOW8 EXT_TM, TM_FRAME_CONTROL
.else
  SHADOW8 EXT_TM, TM_VAL
.endif
  SHADOW8 EXT_TS, TS_VAL
  SHADOW8 EXT_TMW, TMW_VAL
  SHADOW8 EXT_TSW, TSW_VAL
  SHADOW8 EXT_INIDISP, INIDISP_VAL
  SHADOW8 EXT_HDMAEN, HDMAEN_VAL
.ifdef VARIANT_MOSAIC
  ; the mosaic variant overwrites the base scene shadows it changed: the nonzero BG1 scroll and the raw $2106
  ACC16
  lda #BG1HOFS_MOSAIC_VAL
  sta EXT_BG1HOFS
  lda #BG1VOFS_MOSAIC_VAL
  sta EXT_BG1VOFS
  ACC8
.ifdef VARIANT_MOSAIC_CONTROL
  SHADOW8 EXT_MOSAIC, MOSAIC_CONTROL_VAL   ; control: the shadow is the value the guest wrote ($00)
.else
  SHADOW8 EXT_MOSAIC, MOSAIC_VAL
.endif
.endif
.ifdef VARIANT_TILE16
  ; the 16x16 variant overwrites the base scene shadows it changed (OBSEL, scrolls, windows, TS/TMW/TSW
  ; and INIDISP keep their base values)
.ifdef VARIANT_TILE16_CONTROL
  SHADOW8 EXT_BGMODE, BGMODE_TILE16_CONTROL_VAL   ; control: the shadow is the value the guest wrote ($51)
.else
  SHADOW8 EXT_BGMODE, BGMODE_TILE16_VAL
.endif
  SHADOW8 EXT_BG1SC, BG1SC_TILE16_VAL
  SHADOW8 EXT_BG2SC, BG2SC_TILE16_VAL
  SHADOW8 EXT_BG3SC, BG3SC_TILE16_VAL
  SHADOW8 EXT_BG12NBA, BG12NBA_TILE16_VAL
  SHADOW8 EXT_BG34NBA, BG34NBA_TILE16_VAL
  SHADOW8 EXT_TM, TM_TILE16_VAL
  SHADOW8 EXT_CGWSEL, CGWSEL_OFF
  SHADOW8 EXT_CGADSUB, CGADSUB_OFF
  SHADOW8 EXT_HDMAEN, HDMAEN_OFF
.endif
.endif                          ; VARIANT_LIVE: no base scene shadows

  ; ============================ semantic report ============================
  ; Write every report field before the verdict: boot_run_to_verdict() stops as soon as RPT_VERDICT
  ; becomes visible, so the verdict must be the last write for the observed report to be complete.
  ACC8
  lda #RPT_VERSION_VAL
  sta RPT_VERSION
.ifndef VARIANT_LIVE
  ACC16
  lda #EXT_MAGIC_VAL
  sta EXT_MAGIC
  lda #SCENE_BACKDROP
  sta EXT_SCENE            ; scene shadow: the authored backdrop colour
.else
  ACC16
.endif
  lda FAIL
  sta RPT_FAILURE
.ifndef VARIANT_LIVE
  sta EXT_FAILURE
.endif
  ; verdict: PASS ($600D) iff no failure bit was set
  lda FAIL
  bne @fail_v
  lda #VERDICT_PASS
  bra @sv
@fail_v:
  lda #VERDICT_FAIL
@sv:
  sta RPT_VERDICT
  ACC8

.ifndef VARIANT_LIVE
  ; idle: the PPU renders every frame from the static register/VRAM/CGRAM/OAM state
@idle:
  bra @idle
.else
  ; ============================ live frame loop (GUEST-02/04) ============================
  ; One bounded work block per $4212 clear->set vblank edge, driven by the guest frame counter only
  ; (never host time). The control variant waits on the same edge but writes nothing, so its initial
  ; shadow (frame 0, x 0, phase 0, muted) is the final state.
  jmp @live_loop
@live_loop:
@lwait_clear:
  lda HVBJOY
  and #$80
  bne @lwait_clear
@lwait_set:
  lda HVBJOY
  and #$80
  beq @lwait_set
.ifndef VARIANT_LIVE_CONTROL
  ; increment the 32-bit guest frame counter (direct page $10-$13)
  inc LIVE_FRAME_LO
  bne @lcnt_done
  inc LIVE_FRAME_LO+1
  bne @lcnt_done
  inc LIVE_FRAME_HI
  bne @lcnt_done
  inc LIVE_FRAME_HI+1
@lcnt_done:
  ; x = (frame_low & LIVE_X_MASK) << 2
  lda LIVE_FRAME_LO
  and #LIVE_X_MASK
  asl
  asl
  sta LIVE_XVAL
  ; phase = frame >> LIVE_PHASE_SHIFT (16-bit low word; the bounded run stays below 65536)
  ACC16
  lda LIVE_FRAME_LO
  .repeat LIVE_PHASE_SHIFT
  lsr
  .endrepeat
  sta LIVE_PHASEVAL
  ACC8
  ; colour = LiveColours[(phase & 3) * 2]
  lda LIVE_PHASEVAL
  and #$03
  asl
  tax
  lda LiveColours,x
  sta LIVE_CGLO
  lda LiveColours+1,x
  sta LIVE_CGHI
  ; OAM slot 0: rewrite x, y, tile, attr only (the high table and the 16x16 size bit stay as authored)
  stz OAMADDL
  stz OAMADDH
  lda LIVE_XVAL
  sta OAMDATA
  lda #LIVE_OBJ_Y
  sta OAMDATA
  lda #LIVE_OBJ_TILE
  sta OAMDATA
  lda #LIVE_OBJ_ATTR
  sta OAMDATA
  ; CGRAM 129 low/high
  lda #LIVE_CG_INDEX
  sta CGADD
  lda LIVE_CGLO
  sta CGDATA
  lda LIVE_CGHI
  sta CGDATA
  ; rewrite the 24-byte shadow: frame, x, y, phase, pre-sound fields, zero pad
  lda LIVE_FRAME_LO
  sta LIVE_SH_FRAME
  lda LIVE_FRAME_LO+1
  sta LIVE_SH_FRAME+1
  lda LIVE_FRAME_HI
  sta LIVE_SH_FRAME+2
  lda LIVE_FRAME_HI+1
  sta LIVE_SH_FRAME+3
  lda LIVE_XVAL
  sta LIVE_SH_X
  stz LIVE_SH_X+1
  lda #LIVE_OBJ_Y
  sta LIVE_SH_Y
  stz LIVE_SH_Y+1
  lda LIVE_PHASEVAL
  sta LIVE_SH_PHASE
  lda LIVE_PHASEVAL+1
  sta LIVE_SH_PHASE+1
  LIVE_SOUND_FIELDS
  stz LIVE_SH_PAD
  stz LIVE_SH_PAD+1
  stz LIVE_SH_PAD+2
  stz LIVE_SH_PAD+3
.endif
  jmp @live_loop
.endif

Stub:
  rti

.segment "RODATA"
SpcPayload:
  .byte SPC_PAYLOAD_0, SPC_PAYLOAD_1, SPC_PAYLOAD_2, SPC_PAYLOAD_3, SPC_PAYLOAD_4, SPC_PAYLOAD_5
  .byte SPC_PAYLOAD_6, SPC_PAYLOAD_7, SPC_PAYLOAD_8, SPC_PAYLOAD_9, SPC_PAYLOAD_10, SPC_PAYLOAD_11
  .byte SPC_PAYLOAD_12, SPC_PAYLOAD_13, SPC_PAYLOAD_14, SPC_PAYLOAD_15, SPC_PAYLOAD_16, SPC_PAYLOAD_17
Assets:
  .incbin "boot-assets.bin"

.ifdef VARIANT_LIVE
; ---- live DSP driver payload (original, authored here; plan 32-04): 137 bytes = 128 explicit + boot-brr.bin.
; 13 S-DSP register writes through $F2/$F3 (FLG $20, DIR $02, MVOL L/R $40, VOLL/VORL $7F, SRCN $1F,
; pitch $0385, ADSR1 $FF, ADSR2 $E0, GAIN $00, KON $01), the four ack bytes to $F4-$F7, BRA self, two pad
; bytes, the voice-0 DIR entry ($0280 twice), then the 9-byte looped BRR block generated from assets.spec.
; The live control uploads the base silent SpcPayload instead, so its DSP stays muted.
SpcPayloadLive:
  .byte $E8, $6C, $C4, $F2, $E8, $20, $C4, $F3
  .byte $E8, $5D, $C4, $F2, $E8, $02, $C4, $F3
  .byte $E8, $0C, $C4, $F2, $E8, $40, $C4, $F3
  .byte $E8, $1C, $C4, $F2, $E8, $40, $C4, $F3
  .byte $E8, $00, $C4, $F2, $E8, $7F, $C4, $F3
  .byte $E8, $01, $C4, $F2, $E8, $7F, $C4, $F3
  .byte $E8, $04, $C4, $F2, $E8, $1F, $C4, $F3
  .byte $E8, $02, $C4, $F2, $E8, $85, $C4, $F3
  .byte $E8, $03, $C4, $F2, $E8, $03, $C4, $F3
  .byte $E8, $05, $C4, $F2, $E8, $FF, $C4, $F3
  .byte $E8, $06, $C4, $F2, $E8, $E0, $C4, $F3
  .byte $E8, $07, $C4, $F2, $E8, $00, $C4, $F3
  .byte $E8, $4C, $C4, $F2, $E8, $01, $C4, $F3
  .byte $E8, $5A, $C4, $F4, $E8, $A5, $C4, $F5
  .byte $E8, $C3, $C4, $F6, $E8, $3C, $C4, $F7
  .byte $2F, $FE, $00, $00, $80, $02, $80, $02
  .incbin "boot-brr.bin"
.endif

.ifdef VARIANT_LIVE
; ---- live variant colour table (original, authored here; four 15-bit BGR words, little-endian) ----
LiveColours:
  .word LIVE_COLOUR_0, LIVE_COLOUR_1, LIVE_COLOUR_2, LIVE_COLOUR_3
.endif

.ifdef VARIANT_TILE16
; ---- 16x16 variant art (original, authored here; never part of the shared assets blob) ----
; 4bpp tile layout: bytes 0..15 are planes 0/1 for rows 0..7, bytes 16..31 are planes 2/3.
; A blank map cell (entry 0) fetches tiles 0/1/16/17 (the +qx/+qy*16 rule), so those four are blank;
; the probe base is T=2: tiles 2/3/18/19 are solid indices 1/2/3/4. Solid index v sets bit v of each
; pixel: plane0=bit0, plane1=bit1, plane2=bit2, plane3=bit3 (a set plane is $FF across all columns).
Tile16Bg12:
  ; tile 0: blank (fetched by a blank cell's TL quadrant)
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  ; tile 1: blank (fetched by a blank cell's TR quadrant)
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  ; tile 2: solid index 1 (plane 0 set) - probe TL
  .byte $FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  ; tile 3: solid index 2 (plane 1 set) - probe TR
  .byte $00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  ; tiles 4..17: blank (14 tiles * 32 bytes; includes 16/17, fetched by a blank cell's bottom row)
  .repeat 448
  .byte $00
  .endrepeat
  ; tile 18: solid index 3 (planes 0 and 1 set) - probe BL
  .byte $FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  ; tile 19: solid index 4 (plane 2 set) - probe BR
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  .byte $FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00
; 2bpp tile layout: bytes 0..15 are planes 0/1 for rows 0..7. Tiles 0/1/16/17 blank (blank-cell
; quadrants); tiles 2/3/18 solid indices 1/2/3; tile 19 blank (index 0, the +17 quadrant falls through
; to the backdrop because a 2bpp tile has no index 4).
Tile16Bg3:
  ; tile 0: blank
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  ; tile 1: blank
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  ; tile 2: solid index 1 (plane 0 set) - probe TL
  .byte $FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00
  ; tile 3: solid index 2 (plane 1 set) - probe TR
  .byte $00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF,$00,$FF
  ; tiles 4..17: blank (14 tiles * 16 bytes)
  .repeat 224
  .byte $00
  .endrepeat
  ; tile 18: solid index 3 (planes 0 and 1 set) - probe BL
  .byte $FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF
  ; tile 19: blank (index 0 -> transparent -> backdrop)
  .byte $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
; one probe map entry per layer (little-endian word: low byte then high byte)
Tile16MapBg1:
  .word $0002                       ; tile 2, palette 0
Tile16MapBg2:
  .word $0402                       ; tile 2, palette 1
Tile16MapBg3:
  .word $0802                       ; tile 2, palette 2
; CGRAM entries as 15-bit BGR (low byte, then high byte): R + 32*G + 1024*B
Tile16CgBg1:
  .byte $1f,$00,$e0,$03,$00,$7c,$ff,$03   ; entries 1..4: 0x001f 0x03e0 0x7c00 0x03ff
Tile16CgBg3:
  .byte $18,$00,$00,$03,$00,$60           ; entries 9..11: 0x0018 0x0300 0x6000
Tile16CgBg2:
  .byte $10,$01,$00,$22,$08,$40,$10,$42   ; entries 17..20: 0x0110 0x2200 0x4008 0x4210
.endif

.ifdef VARIANT_MOSAIC
; ---- mosaic variant art (original, authored here; never part of the shared assets blob) ----
; BG1 tile 1 overwritten with a vertical stripe pattern: column c -> pixel index [1,2,5][c % 3]
;   index 1 -> CGRAM 1 = 0x168a, index 2 -> CGRAM 2 = 0x20c4, index 5 -> CGRAM 5 = 0x03ff.
; 4bpp layout: bytes 0..15 are planes 0/1 for rows 0..7, bytes 16..31 are planes 2/3. Per row:
;   plane0 (index bit 0, columns 0/2/3/5/6) = $b6
;   plane1 (index bit 1, columns 1/4/7)     = $49
;   plane2 (index bit 2, columns 2/5)       = $24
;   plane3 (index bit 3, no column)         = $00
MosaicTile1:
  .byte $b6,$49,$b6,$49,$b6,$49,$b6,$49,$b6,$49,$b6,$49,$b6,$49,$b6,$49
  .byte $24,$00,$24,$00,$24,$00,$24,$00,$24,$00,$24,$00,$24,$00,$24,$00
.endif

.segment "HEADER"
  .byte "ORIGINAL BOOT DIAGNST"    ; 21 bytes, neutral title (no working name)
  .byte $20                        ; LoROM, slow
  .byte $00                        ; ROM only
  .byte $05                        ; 32 KiB
  .byte $00                        ; no cartridge RAM
  .byte $01                        ; region byte (accepted by the S0 profile)
  .byte $33                        ; extended header marker
  .byte $00                        ; version
  .word $FFFF                      ; complement (patched by tools/sfc-header-fix.c)
  .word $0000                      ; checksum (patched)

.segment "VECTORS"
  .word 0, 0
  .word Stub                       ; COP (native)
  .word Stub                       ; BRK (native)
  .word Stub                       ; ABORT (native)
  .word Stub                       ; NMI (native)
  .word 0
  .word Stub                       ; IRQ (native)
  .word 0, 0
  .word Stub                       ; COP (emulation)
  .word 0
  .word Stub                       ; ABORT (emulation)
  .word Stub                       ; NMI (emulation)
  .word Reset                      ; RESET
  .word Stub                       ; IRQ/BRK (emulation)
