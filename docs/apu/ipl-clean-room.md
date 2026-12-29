# Clean-room boot routine (plan 07-03; owner decision G9 option (a))

IPL fidelity: original clean-room boot routine implementing the documented upload protocol only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent.

## Provenance

The 64-byte routine in `spc_boot_rom` (`c/apu/spc700.c`) was written for this project from the publicly
documented upload protocol alone, and hand-assembled with the SPC700 opcode set this repository's core
implements. No Nintendo IPL byte was consulted, compared or embedded, and none may be (`docs/decisions/
phase6-7-owner-batch-2026-12-02.md`, G9 (a)). No disassembly or listing of the boot ROM was consulted either:
the statements below come from prose descriptions of the protocol. Behaviour that the statements do not give,
such as the exact cycle count of the boot or the register values after boot, is not reproduced and not claimed.
Any claim that touches audio must carry the line above (`checks/audio-claim-ipl.sh` enforces it).

## The protocol it implements

1. On entry at `$FFC0`, after reset or by a jump, the routine sets the stack pointer to `$EF` and zeroes zero
   page up to `$EF` before it signals ready. `$00-$01` hold the entry pointer, which every header writes, and
   the routine keeps nothing else in zero page, so a block may be uploaded from `$0002` up. RAM above `$EF` is
   kept. (SNESdev "S-SMP" and fullsnes prose; secondary sources only.)
2. It then writes `$AA` to port 0 and `$BB` to port 1 (what the main CPU reads at `$2140`/`$2141`).
3. The main CPU writes the destination address to ports 2 and 3, a non-zero value to port 1 (transfer) or 0
   (execute at that address), then a command byte to port 0 (first `$CC`). The main CPU may change port 1 as soon
   as it sees the echo (it writes the first data byte there), so the routine takes ports 1, 2 and 3 before it
   echoes the command byte on port 0, and stores the address. (Development manual, data transfer procedure
   D.2, steps 7 and 8; primary. SNESdev "Booting the SPC700" gives the same order.)
4. With port 1 equal to 0 the routine jumps to the stored address.
5. For each data byte the main CPU writes the byte to port 1 and then the running index (0, 1, ...) to port 0. The
   routine stores the byte at destination+index and echoes the index on port 0. The destination high byte advances
   when the index wraps at 256.
6. A port 0 value that is neither the expected index nor the last echoed value is a new header (the main CPU must
   pick a command byte different from the next expected index and from the last echo, for example last index + 2).

## Listing (SPC700, ROM at `$FFC0`; zero page `$00/$01` destination, `$02` last echo)

```
FFC0 CD EF     MOV X,#$EF         FFE0 8D 00     xfer: MOV Y,#0
FFC2 BD        MOV SP,X           FFE2 E4 F4     w2:   MOV A,$F4
FFC3 E8 AA     MOV A,#$AA         FFE4 64 02           CMP A,$02
FFC5 C4 F4     MOV $F4,A          FFE6 F0 FA           BEQ w2
FFC7 E8 BB     MOV A,#$BB         FFE8 7E F4           CMP Y,$F4
FFC9 C4 F5     MOV $F5,A          FFEA D0 E5           BNE cmd
FFCB E4 F4  w1: MOV A,$F4         FFEC E4 F5           MOV A,$F5
FFCD 68 CC     CMP A,#$CC         FFEE D7 00           MOV [$00]+Y,A
FFCF D0 FA     BNE w1             FFF0 DD              MOV A,Y
FFD1 C4 F4  cmd: MOV $F4,A        FFF1 C4 F4           MOV $F4,A
FFD3 C4 02     MOV $02,A          FFF3 C4 02           MOV $02,A
FFD5 BA F6     MOVW YA,$F6        FFF5 FC              INC Y
FFD7 DA 00     MOVW $00,YA        FFF6 D0 EA           BNE w2
FFD9 F8 F5     MOV X,$F5          FFF8 AB 01           INC $01
FFDB D0 03     BNE xfer           FFFA 2F E6           BRA w2
FFDD 1F 00 00  JMP [$0000+X]      FFFE C0 FF           reset vector -> $FFC0
```

## Evidence and limits

`checks/apu-tests.sh` (row `apu-tests`) drives the routine from a model main-CPU side in
`tests/apu/apu_tests.c`: ready signature, upload and execute, two blocks, a 300-byte block (index wrap), and the
ports, timers (hand-derived periods and targets), ROM overlay, ARAM map and DSP register passthrough. This shows
that the routine and the model main-CPU side agree with each other and with the protocol text above. It shows
nothing about a real main-CPU upload routine's timing, about boot cycle counts, or about any commercial program's
use of the boot ROM. Reads of the write-only registers `$F0`, `$F1`, `$FA`-`$FC` return 0 and the timer stage
granularity is one instruction; these are modelling choices, not claims.
