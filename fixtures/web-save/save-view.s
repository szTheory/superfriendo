; SPDX-License-Identifier: Apache-2.0
; fixtures/web-save/save-view.s - "save view": the backdrop colour shows what battery RAM held at boot.
;
; Provenance: written for this repository from the SNES hardware register documentation. It contains no
; third-party code, art, data or tables and implies no compatibility with any title.
; Licence: Apache-2.0 (see LICENSE; G10, provisional until checked before any public step).
;
; At boot it reads one battery RAM byte, stores it plus one, and paints the backdrop: blue when the byte it read
; was zero (a blank save), green otherwise. Main screen, sub screen and colour math are off, so only the backdrop
; shows, whatever the power-on seed left in the other picture registers.
; scripts/build-web-save.sh builds it (one 32 KiB LoROM bank, layout fixtures/scenario/link.cfg).

.p816
.smart -

.segment "CODE"

Reset:
  sei
  clc
  xce                             ; native mode
  sep #$30                        ; 8-bit accumulator and index registers
  .a8
  .i8
  lda #$8F
  sta $2100                       ; forced blank
  stz $4200                       ; no NMI, no IRQ
  stz $212C                       ; main screen empty
  stz $212D                       ; sub screen empty
  stz $2130                       ; colour math off
  stz $2131

  lda f:$700000                   ; the boot count kept in battery RAM
  tax                             ; keep the value read
  inc a
  sta f:$700000

  stz $2121                       ; palette entry 0 is the backdrop
  cpx #$00
  bne @used
  lda #<$7C00                     ; blank save: blue
  sta $2122
  lda #>$7C00
  sta $2122
  bra @show
@used:
  lda #<$03E0                     ; loaded save: green
  sta $2122
  lda #>$03E0
  sta $2122
@show:
  lda #$0F
  sta $2100                       ; display on, full brightness
@spin:
  bra @spin

Stub:
  rti

.segment "HEADER"
  .byte "SUPERFRIENDO SAVEVIEW"   ; title, 21 bytes
  .byte $20                       ; LoROM
  .byte $02                       ; ROM, RAM and battery
  .byte $05                       ; 32 KiB ROM
  .byte $01                       ; 2 KiB RAM
  .byte $01                       ; NTSC destination
  .byte $33, $00                  ; developer id, version
  .word $FFFF, $0000              ; complement and checksum, filled by tools/sfc-header-fix.c

.segment "VECTORS"
  .word 0, 0                      ; $FFE0 unused
  .word Stub, Stub, Stub, Stub    ; COP, BRK, ABORT, NMI (native)
  .word 0, Stub                   ; unused, IRQ (native)
  .word 0, 0                      ; $FFF0 unused
  .word Stub, 0, Stub, Stub       ; COP, unused, ABORT, NMI (emulation)
  .word Reset, Stub               ; RESET, IRQ and BRK (emulation)
