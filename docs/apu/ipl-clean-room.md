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

## Derivation (SPC700, ROM at `$FFC0`; zero page `$00/$01` destination, register A the last echo)

Every one of the 64 bytes appears once, with the protocol statement above that it serves. The cycle column is the
SPC700 instruction time; a branch shows not taken / taken.

| Address | Bytes | Instruction | Cycles | Statement |
|---------|-------|-------------|--------|-----------|
| $FFC0 | E8 00 | MOV A,#$00 | 2 | 1 |
| $FFC2 | CD 00 | MOV X,#$00 | 2 | 1 |
| $FFC4 | 8D F0 | MOV Y,#$F0 | 2 | 1 |
| $FFC6 | AF | zero: MOV (X)+,A | 4 | 1 |
| $FFC7 | FE FD | DBNZ Y,zero | 4/6 | 1 |
| $FFC9 | CD EF | MOV X,#$EF | 2 | 1 |
| $FFCB | BD | MOV SP,X | 2 | 1 |
| $FFCC | E8 AA | MOV A,#$AA | 2 | 2 |
| $FFCE | 8D BB | MOV Y,#$BB | 2 | 2 |
| $FFD0 | DA F4 | MOVW $F4,YA | 5 | 2 |
| $FFD2 | E8 CC | MOV A,#$CC | 2 | 3 |
| $FFD4 | 2E F4 FD | w1: CBNE $F4,w1 | 5/7 | 3 |
| $FFD7 | BA F6 | cmd: MOVW YA,$F6 | 5 | 3 |
| $FFD9 | DA 00 | MOVW $00,YA | 5 | 3 |
| $FFDB | E4 F4 | MOV A,$F4 | 3 | 3 |
| $FFDD | F8 F5 | MOV X,$F5 | 3 | 3 |
| $FFDF | C4 F4 | MOV $F4,A | 4 | 3 |
| $FFE1 | D0 03 | BNE xfer | 2/4 | 4 |
| $FFE3 | 1F 00 00 | JMP [$0000+X] | 6 | 4 |
| $FFE6 | 8D 00 | xfer: MOV Y,#$00 | 2 | 5 |
| $FFE8 | 64 F4 | w2: CMP A,$F4 | 3 | 5 |
| $FFEA | F0 FC | BEQ w2 | 2/4 | 5 |
| $FFEC | 7E F4 | CMP Y,$F4 | 3 | 6 |
| $FFEE | D0 E7 | BNE cmd | 2/4 | 6 |
| $FFF0 | E4 F5 | MOV A,$F5 | 3 | 5 |
| $FFF2 | D7 00 | MOV [$00]+Y,A | 7 | 5 |
| $FFF4 | DD | MOV A,Y | 2 | 5 |
| $FFF5 | C4 F4 | MOV $F4,A | 4 | 5 |
| $FFF7 | FC | INC Y | 2 | 5 |
| $FFF8 | D0 EE | BNE w2 | 2/4 | 5 |
| $FFFA | AB 01 | INC $01 | 4 | 5 |
| $FFFC | 2F EA | BRA w2 | 4 | 5 |
| $FFFE | C0 FF | reset vector to $FFC0 | - | reset vector |

The ready signal appears 2417 cycles after entry, nearly all of it the zero fill of statement 1. The fill runs
upward over `$00-$EF`, then the stack pointer is set, then both signature bytes go out in one word store. An entry at
any address inside the routine other than `$FFC0` is not part of the statements above and its behaviour is not
claimed. (`$FFC9` is an instruction boundary; from there the routine writes no RAM and goes on to the ready signal.)

The opening was rewritten in Phase 80 after a verifier suspected, without confirming it, that the order of its
instructions coincided with the vendor's. The present order was chosen from the statements above. It has not been
compared with any vendor byte or listing, so this file claims nothing about resemblance either way.

## Evidence and limits

`checks/apu-tests.sh` (row `apu-tests`) drives the routine from a model main-CPU side in
`tests/apu/apu_tests.c`: ready signature, upload and execute, two blocks, a 300-byte block (index wrap), a block at
`$0002`, a re-entry at `$FFC0`, a first data byte written on the instruction that shows the command echo (with a
delayed control), and the ports, timers (hand-derived periods and targets), ROM overlay, ARAM map and DSP register
passthrough. The installed-package cases `ports_upload_first_byte_at_once` and
`ports_upload_first_byte_late_control` run one upload from a 65816 guest, with the first data byte sent at once and
after a delay. This shows that the routine and the model main-CPU side agree with each other and with the protocol
text above. It shows nothing about a real main-CPU upload routine's timing, about boot cycle counts, or about any
commercial program's use of the boot ROM. Reads of the write-only registers `$F0`, `$F1`, `$FA`-`$FC` return 0 and
the timer stage granularity is one instruction; these are modelling choices, not claims.
