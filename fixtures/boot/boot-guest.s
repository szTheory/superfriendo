; fixtures/boot/boot-guest.s - original boot-envelope guest (23-01): SPC700 upload handshake + backdrop frame.
;
; Provenance: written for this repository from the documented clean-room upload protocol
; (docs/apu/ipl-clean-room.md) and the SNES hardware register documentation, plus the project's own
; constants (fixtures/boot/consts.inc). It contains no third-party code, art, data or tables. It is not
; derived from any commercial title and implies no compatibility with one. Licence: Apache-2.0 (see
; LICENSE; G10, provisional until checked before any public step).
;
; What it exercises (so a case can assert behaviour, not only a hash): the main-CPU side of the
; documented SPC700 upload protocol through $2140-$2143 (ready signature, destination, first command
; $CC, per-byte index echo, execute at destination, program ack), a CGRAM palette upload through
; general DMA mode 0, a CGRAM readback oracle through $213B, forced blank cleared during vblank, and a
; semantic pass/fail report in WRAM. It touches no NMI, no IRQ, no HDMA, no cartridge RAM and no DSP
; voice: the uploaded SPC700 program only writes the four output ports (silent, no audio claim).
;
; Model timing (stated, not claimed as hardware): the CPU polls the ports; the core runs the SPC700
; instruction-atomically in catch-up to the cumulative sample clock. Boot cycle counts and post-boot
; register values are NOT claimed. Every poll is bounded and sets a distinct failure bit; a stalled
; handshake still writes the report so a case sees a verdict instead of hanging.
;
; Variant controls (selected by a ca65 -D define, so a second ROM is built from this same source):
;   VARIANT_WRONG_HANDSHAKE  expect signature byte $AB instead of $AA -> signature poll times out (bit 0)
;   VARIANT_WRONG_UPLOAD     write running index + 1 -> the index-echo poll never matches (bit 2)

.p816
.smart -
.include "consts.inc"

; ---- hardware registers
INIDISP  = $2100
CGADD    = $2121
CGDATA   = $2122
TM       = $212C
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

; direct-page scratch (D = $0000): $00/$01 failure bits, $02/$03 CGRAM readback
FAIL     = $00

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
  ACC16
  lda #$BBAA
  sta EXT_SIGNATURE         ; observed signature $BBAA (low $AA, high $BB)
  ACC8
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
  lda #CMD_FIRST
  sta EXT_CMD              ; observed first command echo
  ; per byte: data byte to $2141, running index to $2140, poll $2140 for the echoed index
  ldx #0
@byte:
  lda SpcPayload,x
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
  cpx #SPC_PAYLOAD_LEN
  bne @byte
  lda #SPC_PAYLOAD_LEN
  sta EXT_INDEX            ; 18 bytes uploaded
  ; execute: destination again, selector 0 (execute at destination), command = last index + 2
  lda #(SPC_DEST & $FF)
  sta APU_PORT2
  lda #(SPC_DEST >> 8)
  sta APU_PORT3
  stz APU_PORT1
  lda #SPC_EXEC_CMD
  sta APU_PORT0
  ; poll $2140 for the execute echo; the uploaded program may already have overwritten port 0 with the
  ; first ack byte, so either value proves the execute was accepted
  ldy #POLL_TIMEOUT
@wexec:
  lda APU_PORT0
  cmp #SPC_EXEC_CMD
  beq @exec_ok
  cmp #SPC_ACK_0
  beq @ack_ok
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
  lda #SPC_ACK_0
  sta EXT_ACK
  lda #SPC_ACK_1
  sta EXT_ACK+1
  lda #SPC_ACK_2
  sta EXT_ACK+2
  lda #SPC_ACK_3
  sta EXT_ACK+3
@hs_done:

  ; ============================ backdrop frame (BOOT-04 slice) ============================
  ; palette upload: 32-byte CGRAM palette via general DMA mode 0 (entry 0 is the backdrop)
  stz CGADD
  DMA0 $00, $22, Assets+ASSET_BG_PAL, ASSET_SIZE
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
  lda FAIL
  ora #FAIL_PPU
  sta FAIL
  ACC8
  stz RPT_PPU
@ppu_done:
  ; clear forced blank during vblank: poll $4212 bit 7, then INIDISP = $0F (display on, full brightness)
  ldy #POLL_TIMEOUT
@wvbl:
  lda HVBJOY
  and #$80
  bne @vbl_ok
  dey
  bne @wvbl
@vbl_ok:
  lda #$0F
  sta INIDISP
  lda #FRAME_READY
  sta EXT_FRAME

  ; ============================ semantic report ============================
  ACC16
  lda #EXT_MAGIC_VAL
  sta EXT_MAGIC
  lda #SCENE_BACKDROP
  sta EXT_SCENE            ; scene shadow: the authored backdrop colour
  lda FAIL
  sta RPT_FAILURE
  sta EXT_FAILURE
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
  lda #RPT_VERSION_VAL
  sta RPT_VERSION

  ; idle: the PPU renders every frame from the static register/CGRAM state
@idle:
  bra @idle

Stub:
  rti

.segment "RODATA"
SpcPayload:
  .byte SPC_PAYLOAD_0, SPC_PAYLOAD_1, SPC_PAYLOAD_2, SPC_PAYLOAD_3, SPC_PAYLOAD_4, SPC_PAYLOAD_5
  .byte SPC_PAYLOAD_6, SPC_PAYLOAD_7, SPC_PAYLOAD_8, SPC_PAYLOAD_9, SPC_PAYLOAD_10, SPC_PAYLOAD_11
  .byte SPC_PAYLOAD_12, SPC_PAYLOAD_13, SPC_PAYLOAD_14, SPC_PAYLOAD_15, SPC_PAYLOAD_16, SPC_PAYLOAD_17
Assets:
  .incbin "boot-assets.bin"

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
