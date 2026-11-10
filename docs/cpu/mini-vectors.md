# Mini vectors: original, hand-derived

Original vectors, hand-derived; L0 evidence only; the author of these vectors also writes the executor (shared-source limit). Every value below was derived from `docs/cpu/recipes.tsv`, `docs/cpu/opcodes.tsv`, the datasheet rules recorded in `docs/cpu/design.md` and the vector facts of the phase research, never from a run of the core and never from a third-party vector. The file is `fixtures/cpu/mini-vectors.jsonl` (24 tests, one per line, the upstream line layout) and it is run by the row `cpu-mini-vectors` (`checks/cpu-vectors.sh --set mini`).

Names are `OP M 90NN`: lowercase hex opcode, mode letter (`e` emulation, `n` native), a four-digit number that does not collide with any third-party test name. Cycle tables list, per cycle, the 24-bit address, the value (`null` when no device is accessed: NOMEM) and the pin string `d p v r/w e m x l` (a letter when active, `-` when not; `e`, `m`, `x` are the machine state before the instruction).

Rule for later plans: when an opcode's implementation disagrees with a mini vector, the vector is re-derived from the datasheet and checked against the pinned sample tests of the same opcode; whichever is wrong is fixed and the fix is noted in its section below. Until an opcode is implemented its vector is ratchet-expected: the runner requires it to fault after the opcode fetch (`checks/cpu-implemented.txt`).

## ea e 9001

- Initial: PC $1234, S $01FD, P $34, A $ABCD, X $0012, Y $0034, DBR $02, D $0300, PBR $03, E 1.
- Recipe group: 19a; conditions: none.
- Source: Table 5-7 group 19a (NOP shape taken from the recipes table).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $03:1234 | $EA | `dp-remx-` | opcode fetch at PBR:PC = $03:1234, value EA |
| 2 | $03:1235 | null | `---remx-` | internal cycle at PBR:PC+1 = $03:1235, no VDA/VPA: NOMEM |

- Final: PC $1235, S $01FD, P $34, A $ABCD, X $0012, Y $0034, DBR $02, D $0300, PBR $03, E 1.
- Nothing but PC changes: PC = $1234 + 1 = $1235. E = 1 so every pin string carries e, and P = $34 gives m and x.

## ea n 9002

- Initial: PC $FFFF, S $0FFE, P $20, A $1357, X $1234, Y $ABCD, DBR $01, D $2000, PBR $80, E 0.
- Recipe group: 19a; conditions: none.
- Source: Table 5-7 group 19a; wrap rule: design.md Wrap rules (the program counter wraps inside its bank).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $80:FFFF | $EA | `dp-r-m--` | opcode fetch at $80:FFFF |
| 2 | $80:0000 | null | `---r-m--` | internal cycle at PBR:(PC+1) = $80:0000: the program counter wraps inside the program bank |

- Final: PC $0000, S $0FFE, P $20, A $1357, X $1234, Y $ABCD, DBR $01, D $2000, PBR $80, E 0.
- Native mode with P = $20 (M = 1, X = 0): pins show m only. PC = $FFFF + 1 wraps to $0000 and the bank stays $80.

## 42 e 9003

- Initial: PC $C000, S $01A0, P $35, A $0001, X $0002, Y $0003, DBR $00, D $0000, PBR $00, E 1.
- Recipe group: 19a (assumed); conditions: none.
- Source: Table 5-4 gives WDM 2 bytes and 2 cycles; Table 5-7 has no row, group 19a is assumed (opcodes.tsv note).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:C000 | $42 | `dp-remx-` | opcode fetch, value 42 (WDM) |
| 2 | $00:C001 | null | `---remx-` | internal cycle at PC+1; the signature byte $99 is not read as data (value null) |

- Final: PC $C002, S $01A0, P $35, A $0001, X $0002, Y $0003, DBR $00, D $0000, PBR $00, E 1.
- PC = $C000 + 2. Uncertainty: the WDM shape is a recipes-table assumption that the pinned sample must confirm.

## 42 n 9004

- Initial: PC $00FE, S $1FFF, P $00, A $8000, X $8001, Y $8002, DBR $7E, D $0100, PBR $7E, E 0.
- Recipe group: 19a (assumed); conditions: none.
- Source: as 42 e 9003.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $7E:00FE | $42 | `dp-r----` | opcode fetch at $7E:00FE |
| 2 | $7E:00FF | null | `---r----` | internal cycle at $7E:00FF; the signature byte $07 is not read as data |

- Final: PC $0100, S $1FFF, P $00, A $8000, X $8001, Y $8002, DBR $7E, D $0100, PBR $7E, E 0.
- Native with M = X = 0 (pins show neither m nor x). PC = $00FE + 2 = $0100.

## 18 e 9005

- Initial: PC $2000, S $01F0, P $37, A $1234, X $0056, Y $0078, DBR $00, D $0000, PBR $00, E 1.
- Recipe group: 19a; conditions: none.
- Source: Table 5-7 group 19a; Table 5-5 (CLC affects C only).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:2000 | $18 | `dp-remx-` | opcode fetch |
| 2 | $00:2001 | null | `---remx-` | internal cycle at PC+1 |

- Final: PC $2001, S $01F0, P $36, A $1234, X $0056, Y $0078, DBR $00, D $0000, PBR $00, E 1.
- P = $37 (C, Z, I, M, X) loses C: $36.

## 38 n 9006

- Initial: PC $3000, S $1000, P $80, A $0F0F, X $1234, Y $5678, DBR $00, D $0000, PBR $12, E 0.
- Recipe group: 19a; conditions: none.
- Source: Table 5-7 group 19a; Table 5-5 (SEC affects C only).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $12:3000 | $38 | `dp-r----` | opcode fetch at $12:3000 |
| 2 | $12:3001 | null | `---r----` | internal cycle at $12:3001 |

- Final: PC $3001, S $1000, P $81, A $0F0F, X $1234, Y $5678, DBR $00, D $0000, PBR $12, E 0.
- Native, P = $80 (N only) gains C: $81; index registers are untouched.

## c2 n 9007

- Initial: PC $4000, S $1FF0, P $35, A $FFEE, X $00AB, Y $00CD, DBR $00, D $0000, PBR $00, E 0.
- Recipe group: 18s; conditions: none (REP always has three cycles).
- Source: Table 5-7 group 18s (derived from notes 1 and 8); Table 5-5.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:4000 | $C2 | `dp-r-mx-` | opcode fetch |
| 2 | $00:4001 | $30 | `-p-r-mx-` | operand (IDL) at PC+1, value $30 |
| 3 | $00:4001 | null | `---r-mx-` | third cycle: internal, VPA low, address PC+1 (opcodes.tsv note derived from notes 1 and 8) |

- Final: PC $4002, S $1FF0, P $05, A $FFEE, X $00AB, Y $00CD, DBR $00, D $0000, PBR $00, E 0.
- P = $35 AND NOT $30 = $05: M and X become 0. Index high bytes stay 0 ($00AB, $00CD): clearing X widens the registers, it does not change their value. Pins show the pre-instruction m and x.

## e2 n 9008

- Initial: PC $5000, S $2000, P $22, A $0001, X $1234, Y $ABCD, DBR $00, D $0000, PBR $01, E 0.
- Recipe group: 18s; conditions: none.
- Source: Table 5-7 group 18s; datasheet (setting X forces the index high bytes to 0).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $01:5000 | $E2 | `dp-r-m--` | opcode fetch at $01:5000 |
| 2 | $01:5001 | $10 | `-p-r-m--` | operand at PC+1, value $10 |
| 3 | $01:5001 | null | `---r-m--` | internal cycle at PC+1 |

- Final: PC $5002, S $2000, P $32, A $0001, X $0034, Y $00CD, DBR $00, D $0000, PBR $01, E 0.
- P = $22 OR $10 = $32. X was clear, so the index high bytes are cleared: X = $1234 becomes $0034 and Y = $ABCD becomes $00CD. Pins show the pre-instruction state (m only).

## fb n 9009

- Initial: PC $6000, S $0A77, P $41, A $BEEF, X $1234, Y $5678, DBR $00, D $0000, PBR $00, E 0.
- Recipe group: 19a; conditions: none.
- Source: Table 5-7 group 19a; Table 5-5 (XCE exchanges C and E); datasheet (emulation mode forces M = X = 1, XH = YH = 0, SH = $01).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:6000 | $FB | `dp-r----` | opcode fetch; the pin string still shows the pre-instruction E = 0, M = 0, X = 0 |
| 2 | $00:6001 | null | `---r----` | internal cycle at PC+1 |

- Final: PC $6001, S $0177, P $70, A $BEEF, X $0034, Y $0078, DBR $00, D $0000, PBR $00, E 1.
- E and C exchange: C = 1 gives E = 1, and the old E = 0 becomes C = 0. Entering emulation sets M and X: P = $41 becomes $70 (V kept, C = 0). X = $1234 becomes $0034, Y = $5678 becomes $0078, S = $0A77 becomes $0177. The accumulator is untouched.

## fb e 9010

- Initial: PC $7000, S $01F8, P $34, A $0102, X $0012, Y $0034, DBR $00, D $0000, PBR $00, E 1.
- Recipe group: 19a; conditions: none.
- Source: as fb n 9009.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:7000 | $FB | `dp-remx-` | opcode fetch; pins show the pre-instruction E = 1, M = 1, X = 1 |
| 2 | $00:7001 | null | `---remx-` | internal cycle at PC+1 |

- Final: PC $7001, S $01F8, P $35, A $0102, X $0012, Y $0034, DBR $00, D $0000, PBR $00, E 0.
- C = 0 gives E = 0, and the old E = 1 becomes C = 1: P = $34 becomes $35. M and X stay 1 (leaving emulation mode does not change them); registers are untouched.

## b2 e 9011

- Initial: PC $8000, S $01F0, P $34, A $3300, X $0000, Y $0000, DBR $05, D $0200, PBR $00, E 1.
- Recipe group: 12; conditions: dl skipped (DL = 0); m16 skipped (M = 1).
- Source: Table 5-7 group 12; design.md Wrap rules (datasheet section 7.2).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:8000 | $B2 | `dp-remx-` | opcode fetch |
| 2 | $00:8001 | $FF | `-p-remx-` | direct offset DO = $FF |
| 3 | $00:02FF | $34 | `d--remx-` | pointer low byte at 0:(D + DO) = $0200 + $FF = $02FF, value $34 |
| 4 | $00:0200 | $12 | `d--remx-` | pointer high byte: E = 1 and DL = 0, so the address wraps inside the direct page: $0200 + (($FF + 1) AND $FF) = $0200, value $12 |
| 5 | $05:1234 | $A5 | `d--remx-` | data at DBR:AA = $05:1234, value $A5 |

- Final: PC $8002, S $01F0, P $B4, A $33A5, X $0000, Y $0000, DBR $05, D $0200, PBR $00, E 1.
- Pointer = $1234. LDA 8-bit replaces the low byte of the accumulator and keeps the high byte: $3300 becomes $33A5. $A5 has bit 7 set: N = 1 (P $34 becomes $B4).

## b1 e 9012

- Initial: PC $8100, S $01F0, P $34, A $7788, X $0000, Y $0010, DBR $06, D $0300, PBR $00, E 1.
- Recipe group: 13; conditions: dl skipped (DL = 0); px applies (page crossed); m16 skipped.
- Source: Table 5-7 group 13 and note 4; design.md Wrap rules and Access classes.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:8100 | $B1 | `dp-remx-` | opcode fetch |
| 2 | $00:8101 | $FF | `-p-remx-` | DO = $FF |
| 3 | $00:03FF | $F8 | `d--remx-` | pointer low byte at $0300 + $FF = $03FF, value $F8 |
| 4 | $00:0300 | $40 | `d--remx-` | pointer high byte wraps inside the page: $0300, value $40 |
| 5 | $06:4008 | null | `---remx-` | indexing internal cycle (page crossed: $40F8 + $10 = $4108): address DBR:AAH,(AAL + YL) AND $FF = $06:4008 (the uncorrected address), no VDA/VPA |
| 6 | $06:4108 | $00 | `d--remx-` | data at DBR:AA+Y = $06:4108, value $00 |

- Final: PC $8102, S $01F0, P $36, A $7700, X $0000, Y $0010, DBR $06, D $0300, PBR $00, E 1.
- Pointer = $40F8, Y = $0010, effective address $06:4108. LDA 8-bit: $7788 becomes $7700; the value is zero: Z = 1 (P $34 becomes $36). Uncertainty: the address of the indexing cycle is the table's uncorrected address.

## a1 e 9013

- Initial: PC $9000, S $01F0, P $34, A $0099, X $0010, Y $0000, DBR $07, D $0400, PBR $00, E 1.
- Recipe group: 11; conditions: dl skipped (DL = 0); m16 skipped.
- Source: Table 5-7 group 11; design.md Wrap rules (the pointer high byte of (d,x) wraps inside the page).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:9000 | $A1 | `dp-remx-` | opcode fetch |
| 2 | $00:9001 | $EF | `-p-remx-` | DO = $EF |
| 3 | $00:9001 | null | `---remx-` | internal cycle at PC+1 (group 11 cycle 4, always present) |
| 4 | $00:04FF | $22 | `d--remx-` | pointer low byte at 0:(D + DO + X) with offset $EF + $10 = $FF: $0400 + $FF = $04FF, value $22 |
| 5 | $00:0400 | $11 | `d--remx-` | pointer high byte: the offset wraps inside the page ($FF + 1 AND $FF = $00): $0400, value $11 |
| 6 | $07:1122 | $5A | `d--remx-` | data at DBR:AA = $07:1122, value $5A |

- Final: PC $9002, S $01F0, P $34, A $005A, X $0010, Y $0000, DBR $07, D $0400, PBR $00, E 1.
- Pointer = $1122. $0099 becomes $005A. N = 0 and Z = 0, P stays $34.

## a7 e 9014

- Initial: PC $A000, S $01F0, P $34, A $1234, X $0000, Y $0000, DBR $00, D $0500, PBR $00, E 1.
- Recipe group: 15; conditions: dl skipped; m16 skipped.
- Source: Table 5-7 group 15; design.md Wrap rules (section 7.2: [d] continues into the next page).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:A000 | $A7 | `dp-remx-` | opcode fetch |
| 2 | $00:A001 | $FF | `-p-remx-` | DO = $FF |
| 3 | $00:05FF | $00 | `d--remx-` | AAL at $0500 + $FF = $05FF, value $00 |
| 4 | $00:0600 | $80 | `d--remx-` | AAH at $0600: a long pointer does NOT wrap inside the page, it continues, value $80 |
| 5 | $00:0601 | $7E | `d--remx-` | AAB at $0601, value $7E |
| 6 | $7E:8000 | $C3 | `d--remx-` | data at AAB:AA = $7E:8000, value $C3 |

- Final: PC $A002, S $01F0, P $B4, A $12C3, X $0000, Y $0000, DBR $00, D $0500, PBR $00, E 1.
- $12C3: N = 1, P $34 becomes $B4.

## b7 e 9015

- Initial: PC $A100, S $01F0, P $34, A $FF00, X $0000, Y $0020, DBR $00, D $0700, PBR $00, E 1.
- Recipe group: 14; conditions: dl skipped; m16 skipped (group 14 has no page-cross cycle).
- Source: Table 5-7 group 14; design.md Wrap rules.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:A100 | $B7 | `dp-remx-` | opcode fetch |
| 2 | $00:A101 | $FF | `-p-remx-` | DO = $FF |
| 3 | $00:07FF | $F0 | `d--remx-` | AAL at $07FF, value $F0 |
| 4 | $00:0800 | $20 | `d--remx-` | AAH at $0800 (continues into the next page), value $20 |
| 5 | $00:0801 | $40 | `d--remx-` | AAB at $0801, value $40 |
| 6 | $40:2110 | $7F | `d--remx-` | data at AAB:AA+Y = $40:(20F0 + 0020) = $40:2110, value $7F |

- Final: PC $A102, S $01F0, P $34, A $FF7F, X $0000, Y $0020, DBR $00, D $0700, PBR $00, E 1.
- $FF00 becomes $FF7F; N = 0 and Z = 0, P stays $34.

Reconciliation (plan 02-07, vectors 9011 to 9015): the five loads of this group (B2, B1, A1, A7, B7) were re-derived from Table 5-7 groups 12, 13, 11, 15 and 14 and the Wrap rules of design.md, then compared with the pinned sample tests of the same opcodes and with the full set (all tests of these five opcodes pass, 1,580,000 tests pass over the 79 opcodes listed by plan 02-07). Nothing was wrong on either side: the page wrap of the `(d)`, `(d),y` and `(d,x)` pointer high byte (9011 to 9013), the continuation of the `[d]` and `[d],y` pointer into the next page (9014, 9015) and the uncorrected address of the `(d),y` indexing internal cycle (9012) are confirmed. Independent hand cases for the same edges with other values are in `tests/core/core_tests.c` (`cpu.hand-dp-wrap-ind`, `cpu.hand-dp-wrap-ind-y`, `cpu.hand-dp-wrap-x-ind`, `cpu.hand-dp-nowrap-long`, `cpu.hand-dp-nowrap-long-y`). The vector file is unchanged, so its ledger row is unchanged.

## d4 e 9016

- Initial: PC $A200, S $01F0, P $34, A $1111, X $0000, Y $0000, DBR $00, D $0A00, PBR $00, E 1.
- Recipe group: 22e; conditions: dl skipped.
- Source: Table 5-7 group 22e; design.md Wrap rules (PEI continues across the page).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:A200 | $D4 | `dp-remx-` | opcode fetch |
| 2 | $00:A201 | $FF | `-p-remx-` | DO = $FF |
| 3 | $00:0AFF | $CD | `d--remx-` | AAL at $0A00 + $FF = $0AFF, value $CD |
| 4 | $00:0B00 | $AB | `d--remx-` | AAH at $0B00: PEI continues across the page, value $AB |
| 5 | $00:01F0 | $AB | `d--wemx-` | push AAH at 0,S = $01F0 |
| 6 | $00:01EF | $CD | `d--wemx-` | push AAL at 0,S-1 = $01EF |

- Final: PC $A202, S $01EE, P $34, A $1111, X $0000, Y $0000, DBR $00, D $0A00, PBR $00, E 1.
- Pushed word $ABCD. S = $01F0 - 2 = $01EE. Final RAM lists the two pushed bytes. Uncertainty: group 22e prints the pushes at 0,S and 0,S-1.

## 06 e 9017

- Initial: PC $B000, S $01F0, P $35, A $1111, X $0000, Y $0000, DBR $00, D $0200, PBR $00, E 1.
- Recipe group: 10b; conditions: dl skipped; m16 skipped; the e1 alternative of seq 6 applies.
- Source: Table 5-7 group 10b and note 17; design.md Emulation-mode read-modify-write.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:B000 | $06 | `dp-remx-` | opcode fetch |
| 2 | $00:B001 | $40 | `-p-remx-` | DO = $40 |
| 3 | $00:0240 | $41 | `d--remxl` | data read at 0:(D + DO) = $0240, value $41, pins d, MLB |
| 4 | $00:0240 | $41 | `---wemxl` | modify cycle: E = 1, so it is a WRITE of the old value $41 (datasheet note 17, design.md Emulation-mode RMW), MLB, no VDA |
| 5 | $00:0240 | $82 | `d--wemxl` | write of the new value $82, VDA, MLB |

- Final: PC $B002, S $01F0, P $B4, A $1111, X $0000, Y $0000, DBR $00, D $0200, PBR $00, E 1.
- ASL: $41 shifted left is $82, C = old bit 7 = 0, N = 1, Z = 0: P $35 becomes $B4. Uncertainty: in 8-bit mode the modify cycle is at the data address (the table prints D+DO+1, which is the 16-bit case); the pinned sample is the check.

## ee e 9018

- Initial: PC $C000, S $01F0, P $35, A $1111, X $0000, Y $0000, DBR $08, D $0000, PBR $00, E 1.
- Recipe group: 1d; conditions: m16 skipped; the e1 alternative of seq 6 applies.
- Source: Table 5-7 group 1d and note 17.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:C000 | $EE | `dp-remx-` | opcode fetch |
| 2 | $00:C001 | $23 | `-p-remx-` | AAL = $23 |
| 3 | $00:C002 | $C1 | `-p-remx-` | AAH = $C1 |
| 4 | $08:C123 | $FF | `d--remxl` | data read at DBR:AA = $08:C123, value $FF, d and MLB |
| 5 | $08:C123 | $FF | `---wemxl` | modify cycle in emulation mode: a write of the old value $FF, MLB, no VDA |
| 6 | $08:C123 | $00 | `d--wemxl` | write of the new value $00, VDA, MLB |

- Final: PC $C003, S $01F0, P $37, A $1111, X $0000, Y $0000, DBR $08, D $0000, PBR $00, E 1.
- INC: $FF + 1 = $00 (8-bit): Z = 1, N = 0, C unchanged: P $35 becomes $37.

## 22 e 9019

- Initial: PC $1234, S $0101, P $34, A $1111, X $0000, Y $0000, DBR $00, D $0000, PBR $02, E 1.
- Recipe group: 4c; conditions: none.
- Source: Table 5-7 group 4c; design.md Wrap rules (JSL steps outside page 1 and then forces SH = $01).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $02:1234 | $22 | `dp-remx-` | opcode fetch at $02:1234 |
| 2 | $02:1235 | $CD | `-p-remx-` | new PCL = $CD |
| 3 | $02:1236 | $AB | `-p-remx-` | new PCH = $AB |
| 4 | $00:0101 | $02 | `d--wemx-` | push PBR ($02) at 0,S = $0101 |
| 5 | $00:0101 | null | `---remx-` | internal cycle at 0,S as printed (S as at the start of the instruction), no VDA/VPA |
| 6 | $02:1237 | $55 | `-p-remx-` | new PBR = $55 at PBR,PC+3 = $02:1237 |
| 7 | $00:0100 | $12 | `d--wemx-` | push PCH of the return address PC+3 = $1237: $12 at 0,S-1 = $0100 |
| 8 | $00:00FF | $37 | `d--wemx-` | push PCL $37 at 0,S-2 = $00FF |

- Final: PC $ABCD, S $01FE, P $34, A $1111, X $0000, Y $0000, DBR $00, D $0000, PBR $55, E 1.
- Three pushes, S = $0101 - 3 = $00FE, forced to $01FE in emulation mode. Final PBR = $55, PC = $ABCD. Uncertainty: the table prints the internal cycle at 0,S, the same address as the PBR push; the pinned sample is the check.

## f4 e 9020

- Initial: PC $D000, S $0100, P $34, A $1111, X $0000, Y $0000, DBR $00, D $0000, PBR $00, E 1.
- Recipe group: 22d; conditions: none.
- Source: Table 5-7 group 22d; design.md Wrap rules (PEA steps outside page 1 and then forces SH = $01).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:D000 | $F4 | `dp-remx-` | opcode fetch |
| 2 | $00:D001 | $34 | `-p-remx-` | AAL = $34 |
| 3 | $00:D002 | $12 | `-p-remx-` | AAH = $12 |
| 4 | $00:0100 | $12 | `d--wemx-` | push AAH at 0,S = $0100 |
| 5 | $00:00FF | $34 | `d--wemx-` | push AAL at 0,S-1 = $00FF (below page 1) |

- Final: PC $D003, S $01FE, P $34, A $1111, X $0000, Y $0000, DBR $00, D $0000, PBR $00, E 1.
- S = $0100 - 2 = $00FE, forced to $01FE.

Reconciliation (plan 02-09, vectors 9016, 9019 and 9020): re-derived PEI's pointer continuation and high-first stack writes, JSL's pushed return address, and PEA's E=1 below-page write. All three existing vectors agree with the rules and the pinned sample checks, so `fixtures/cpu/mini-vectors.jsonl` and its ledger row remain unchanged. For JSL, use PC+3 as the pushed return address (the final instruction byte), then RTL adds one to resume at PC+4; this is the value shown by WDC Table 5-7 group 4c and both the mini and sample JSL vectors. This resolves the plan's `PC+3-1` shorthand, which would return to an operand byte.

## 54 n 9021

- Initial: PC $E000, S $1FF0, P $00, A $0001, X $0100, Y $0200, DBR $77, D $0000, PBR $00, E 0.
- Recipe group: 9a; conditions: none.
- Source: Table 5-7 group 9a; design.md Dispatch (one byte per step, the program counter stays on the opcode until C wraps from 0 to $FFFF); research verified fact 7.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:E000 | $54 | `dp-r----` | byte 1: opcode fetch at $00:E000 (the opcode is fetched again for every byte) |
| 2 | $00:E001 | $12 | `-p-r----` | DBA = $12 at PC+1 |
| 3 | $00:E002 | $34 | `-p-r----` | SBA = $34 at PC+2 |
| 4 | $34:0100 | $AA | `d--r----` | source read at SBA:X = $34:0100, value $AA |
| 5 | $12:0200 | $AA | `d--w----` | destination write at DBA:Y = $12:0200, value $AA |
| 6 | $12:0200 | null | `---r----` | internal cycle at DBA:Y |
| 7 | $12:0200 | null | `---r----` | internal cycle at DBA:Y |
| 8 | $00:E000 | $54 | `dp-r----` | byte 2: opcode fetch at $00:E000 (the opcode is fetched again for every byte) |
| 9 | $00:E001 | $12 | `-p-r----` | DBA = $12 at PC+1 |
| 10 | $00:E002 | $34 | `-p-r----` | SBA = $34 at PC+2 |
| 11 | $34:0101 | $BB | `d--r----` | source read at SBA:X = $34:0101, value $BB |
| 12 | $12:0201 | $BB | `d--w----` | destination write at DBA:Y = $12:0201, value $BB |
| 13 | $12:0201 | null | `---r----` | internal cycle at DBA:Y |
| 14 | $12:0201 | null | `---r----` | internal cycle at DBA:Y |

- Final: PC $E003, S $1FF0, P $00, A $FFFF, X $0102, Y $0202, DBR $12, D $0000, PBR $00, E 0.
- C = 1 moves two bytes (C + 1). After each byte X, Y increment and C decrements: after the second byte C = $FFFF, X = $0102, Y = $0202, PC = $E000 + 3, and DBR takes the destination bank $12. 14 cycles.

## 00 e 9022

- Initial: PC $F000, S $01FF, P $39, A $1111, X $0000, Y $0000, DBR $00, D $0000, PBR $00, E 1.
- Recipe group: 22j; conditions: e0 skipped: no PBR push in emulation mode.
- Source: Table 5-7 group 22j and note 16; research verified fact 9; design.md Interrupt entry shape.

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:F000 | $00 | `dp-remx-` | opcode fetch |
| 2 | $00:F001 | $A7 | `-p-remx-` | signature byte at PC+1, value $A7 |
| 3 | $00:01FF | $F0 | `d--wemx-` | push PCH of the return address PC+2 = $F002: $F0 at 0,S = $01FF |
| 4 | $00:01FE | $02 | `d--wemx-` | push PCL $02 at 0,S-1 = $01FE |
| 5 | $00:01FD | $39 | `d--wemx-` | push P at 0,S-2 = $01FD: $39 (bit 4 is 1, the break flag, in emulation mode) |
| 6 | $00:FFFE | $34 | `d-vremx-` | vector low at 0,$FFFE with VPB, value $34 |
| 7 | $00:FFFF | $12 | `d-vremx-` | vector high at 0,$FFFF with VPB, value $12 |

- Final: PC $1234, S $01FC, P $35, A $1111, X $0000, Y $0000, DBR $00, D $0000, PBR $00, E 1.
- 7 cycles. S = $01FF - 3 = $01FC. P = $39 loses D and gains I: $35. New PC = $1234. Uncertainty: the interrupt entry shape is hand-derived and has only the sample's BRK vectors as oracle.

## 69 n 9023

- Initial: PC $8123, S $1FF0, P $38, A $FF19, X $0011, Y $0022, DBR $00, D $0000, PBR $00, E 0.
- Recipe group: 18; conditions: m16 skipped (M = 1).
- Source: Table 5-7 group 18; research verified fact 10 (per-digit decimal rule).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:8123 | $69 | `dp-r-mx-` | opcode fetch |
| 2 | $00:8124 | $01 | `-p-r-mx-` | operand IDL = $01 (IDH only for 16-bit data) |

- Final: PC $8125, S $1FF0, P $38, A $FF20, X $0011, Y $0022, DBR $00, D $0000, PBR $00, E 0.
- D = 1, C = 0. Low digit: 9 + 1 = 10 >= 10, so (10 + 6) AND 15 = 0 and a carry; high digit: 1 + 0 + 1 = 2. Result $20, no carry out: C = 0; N = 0, Z = 0, V = 0 (binary $19 + $01 = $1A). P stays $38; the accumulator high byte is kept: $FF19 becomes $FF20.

## e9 n 9024

- Initial: PC $9000, S $1FF0, P $39, A $4200, X $0011, Y $0022, DBR $00, D $0000, PBR $00, E 0.
- Recipe group: 18; conditions: m16 skipped (M = 1).
- Source: Table 5-7 group 18; research verified fact 10 (per-digit decimal rule).

| Cycle | Address | Value | Pins | Arithmetic |
|-------|---------|-------|------|------------|
| 1 | $00:9000 | $E9 | `dp-r-mx-` | opcode fetch |
| 2 | $00:9001 | $0B | `-p-r-mx-` | operand IDL = $0B, an invalid BCD digit |

- Final: PC $9002, S $1FF0, P $B8, A $429F, X $0011, Y $0022, DBR $00, D $0000, PBR $00, E 0.
- D = 1, C = 1 (no borrow). Low digit: 0 - 11 - 0 = -11 < 0, so (-11 - 6) AND 15 = 15 ($F) with a borrow; high digit: 0 - 0 - 1 = -1 < 0, so (-1 - 6) AND 15 = 9 with a borrow. Result $9F. C and V come from the binary subtraction $00 - $0B (a borrow: C = 0; no signed overflow: V = 0); N and Z from the final result: N = 1, Z = 0. P $39 becomes $B8. Uncertainty: the rule is the one verified on valid and invalid digits of the sample; the per-digit result for an invalid digit is the check of this vector.

### Plan 02-08 reconciliation

Vectors 9017 and 9018 confirm the emulation-mode RMW sequence: the modify cycle writes the original byte with write and
MLB asserted and VDA clear, then the final cycle writes the changed byte with VDA. 9023 confirms decimal ADC `$19 + $01`
produces `$20` with no carry; 9024 confirms decimal SBC `$00 - $0B` produces `$9F`, with C and V taken from the binary
subtraction and N/Z from the adjusted result. These four JSONL records and their ledger hash are unchanged.
