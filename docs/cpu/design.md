# 65C816 CPU tables and recipes

This document explains where the opcode and cycle tables of the core come from, what each column and condition
means, and what the tables can and cannot prove. The tables are `docs/cpu/opcodes.tsv` (256 rows) and
`docs/cpu/recipes.tsv` (Table 5-7 cycle lists). `scripts/gen-cpu-tables.sh` turns the first into
`c/core/cpu_tables.inc`; regenerate it with `scripts/gen-cpu-tables.sh c/core/cpu_tables.inc`. The rows
`cpu-optable` and `cpu-tables-repro` guard them (see `docs/checks.md`, Phase 2 rows).

## Source

- Datasheet: WDC W65C816S, edition dated March 13, 2024 (the PDF creation date and every page header agree),
  `https://www.westerndesigncenter.com/wdc/documentation/w65c816s.pdf`, 55 pages.
- Observed sha256 of the downloaded file: `b9177e1b045d2c8a801d1b23619abb4e5b29b88868fa491df7296dbc0b13447e`, equal
  to the expected value. The PDF is not committed (facts only; the redistribution question is open, gate G10).
- Pages used: Table 5-1 (92 mnemonics, page 29), Table 5-4 (opcode matrix, page 31), Table 5-5 (flag effects, pages
  32 to 34), Table 5-6 (mode symbols, page 35), Table 5-7 and its notes 1 to 17 (cycle lists, pages 36 to 43).
- Facts only: no other emulator's table, timing or source was read or copied. Both tables were typed from the
  datasheet; the Table 5-7 rows were entered exactly as printed (VPB, MLB, VDA, VPA, RWB as electrical levels) and
  converted by a scratch script that is not committed, so the polarity conversion is mechanical.
- Typos and overrides. A datasheet value is overridden only by a vector-backed note in the TSV `note` column
  (decision D-18). The printed errors found so far are recorded in the `note` column of the row they affect:
  `6.2`, `2.2`, `4.3`, `7.3` printed with a point instead of a comma (opcodes 47, B0, AD, FE: the value read as
  cycles, bytes), mode symbols `R`, `Al`, `[d].y` (opcodes 30, 4F, 57), and in the recipes `PBR-PC+1`, `PBR-PC+2`,
  `New BR`, `Date High`, `DBR,AAH.AAL+YL`, `0.S-3`. Two entries are different in kind and are the first things a
  vector run must confirm: opcode 87 (STA [d]) prints cycles `2,2` while Table 5-7 group 15 and every sibling
  opcode give 6 (recorded as `typo: printed 2,2; Table 5-7 group 15 gives 6`, supported by the datasheet's own
  table, not yet by a vector), and opcode 9A (TXS) prints a comma in the N and Z columns of Table 5-5 (recorded as
  no flag effect). A recorded note is not a vector confirmation.
- Gaps the datasheet leaves. Table 5-7 has no row for WDM (opcode 42); Table 5-4 gives it 2 bytes and 2 cycles, so
  it is assigned recipe group `19a` with the note `gap: no Table 5-7 row; group 19a assumed`. The STP and WAI
  continuation rows (RESB, RDY, IRQB wake-up) and the repeated iterations printed for MVN and MVP are not copied:
  only the first iteration of the block move (7 cycles) is a recipe row; the repeat shape is described under
  Dispatch.
- Recipe groups. Group ids are the Table 5-7 ids (`1a`, `22j`). Where one printed group mixes opcodes whose base
  cycle count differs, the group is split so that the rule "cycles equals the number of distinct seq values whose cond
  is `-` or `e0`" holds for every opcode: `6aw`, `7w`, `13w` (the write forms of 6a, 7, 13, whose indexing internal
  cycle is unconditional), `22b8` and `22b16` (PLB and PLP always 8 bit, PLD always 16 bit), `22c8` and `22c16` (the
  same for pushes), and `18s` (REP and SEP, always three cycles, derived from notes 1 and 8). Group `22a` (the four
  hardware interrupts) has no opcode.
- Column meanings of `opcodes.tsv`: `bytes` and `cycles` come from Table 5-4 at M = X = 1, no page cross, branch not
  taken, BRK and COP in emulation mode (`base=e1`), RTI in native mode; `width` is the register flag whose value
  selects an 8 or 16 bit operation (`m`, `x`, or `-` for none); `class` is `R` (reads its operand), `W` (writes it),
  `RMW`, `A` (the operand address is consumed as a value or jump target: PEA, PEI, PER, JMP, JML, JSR, JSL) or `S`
  (everything else: stack, flow, interrupt, block move, implied and accumulator forms); `flags` is the Table 5-5
  affected set in the order NVMXDIZCE, read as follows where the print is not a plain letter: BRK and COP show a
  bullet in the B position and 0 and 1 for D and I, recorded as `DI`; XCE shows E in the carry column, recorded as
  `CE` (entering emulation mode also forces M and X, which the table does not print); LSR shows 0 for N, recorded
  as affecting N; BIT immediate affects Z only (Table 5-5 note 2); `page` is the datasheet page of the opcode's
  Table 5-7 group (the matrix itself is page 31).

## Mode symbols

The closed set is the 24 symbols of Table 5-6 (the matrix prints `i` where Table 5-6 prints `I`; the table uses `I`).
The `SUPERFRIENDO_MODE_` token and the operand byte count of each, in generator (id) order. `checks/cpu-optable.sh` embeds
the same set.

| id | symbol | token | operand bytes |
|----|--------|-------|---------------|
| 0 | `#` | IMM | 1 (2 when the width flag is 16 bit) |
| 1 | `A` | ACC | 0 |
| 2 | `r` | REL | 1 |
| 3 | `rl` | RELL | 2 |
| 4 | `I` | IMP | 0 |
| 5 | `s` | STK | 0 |
| 6 | `d` | DP | 1 |
| 7 | `d,x` | DPX | 1 |
| 8 | `d,y` | DPY | 1 |
| 9 | `(d)` | DPI | 1 |
| 10 | `(d,x)` | DPXI | 1 |
| 11 | `(d),y` | DPIY | 1 |
| 12 | `[d]` | DPIL | 1 |
| 13 | `[d],y` | DPILY | 1 |
| 14 | `a` | ABS | 2 |
| 15 | `a,x` | ABSX | 2 |
| 16 | `a,y` | ABSY | 2 |
| 17 | `al` | LONG | 3 |
| 18 | `al,x` | LONGX | 3 |
| 19 | `d,s` | SR | 1 |
| 20 | `(d,s),y` | SRIY | 1 |
| 21 | `(a)` | ABSI | 2 |
| 22 | `(a,x)` | ABSXI | 2 |
| 23 | `xyc` | BLK | 2 |

Byte counts follow 1 plus the operand bytes, except the opcodes in the exception list of `checks/cpu-optable.sh`:
PEA, PEI and PER (stack mode with an operand), BRK and COP (signature byte), WDM (Table 5-4 page 31). JML [a]
(opcode DC) is printed `(a)` in Table 5-4 and Table 5-6 has no long-indirect symbol, so the table keeps `(a)` and
the recipe group (`3a`, new PBR read) distinguishes it from JMP (a) (`3b`).

## Mnemonics

The 92 mnemonics of Table 5-1, in `SUPERFRIENDO_MN_` id order (0 to 91):
ADC AND ASL BCC BCS BEQ BIT BMI BNE BPL BRA BRK BRL BVC BVS CLC CLD CLI CLV CMP COP CPX CPY DEC DEX DEY EOR INC INX INY
JML JMP JSL JSR LDA LDX LDY LSR MVN MVP NOP ORA PEA PEI PER PHA PHB PHD PHK PHP PHX PHY PLA PLB PLD PLP PLX PLY REP ROL
ROR RTI RTL RTS SBC SEC SED SEI SEP STA STP STX STY STZ TAX TAY TCD TCS TDC TRB TSB TSC TSX TXA TXS TXY TYA TYX WAI WDM
XBA XCE.

## Conditions

The `cond` column of `recipes.tsv`. Rows that share a seq are alternatives for one cycle: the cycle is present when at
least one of its rows applies, and when two rows apply their pins are identical unless they are told apart by `e0` and
`e1`.

| cond | meaning (Table 5-7 note) |
|------|---------------------------|
| `-` | always present |
| `m16` | 16-bit data: the opcode's `width` flag is 0 (M = 0 for width `m`, X = 0 for width `x`); note 1 |
| `x16` | X = 0, 16-bit index registers: with `px` it covers the read forms of the indexing internal cycle; note 4 |
| `dl` | the low byte of the direct register is not zero: one extra internal cycle; note 2 |
| `px` | the indexed address crossed a page boundary (read forms only; write and read-modify-write forms are unconditional and sit in their own groups); note 4 |
| `e0` | native mode (E = 0) only; note 7 for the bank push and pull, and the alternative of the modify cycle |
| `e1` | emulation mode (E = 1) only; the alternative of the modify cycle (note 17) |
| `taken` | the branch is taken: one extra cycle; note 5 |
| `taken-px-e1` | the branch is taken across a page boundary in emulation mode: one more cycle; note 6 |

## Pin conventions

Pins are five characters in vector letter order: VDA `d`, VPA `p`, VPB `v`, direction `r` or `w`, MLB `l`, with `-` for
an inactive pin. The vector files add three letters after these, `e`, `m`, `x`, taken from the machine state before the
instruction (the boundary appends them from a snapshot, plan 02-04 onward), so the full pin string of a cycle is
`d p v r/w e m x l`.

Table 5-7 prints electrical levels: VPB and MLB are active low, RWB 1 means read, VDA and VPA are active high. The
conversion in `recipes.tsv` is: VDA 1 is `d`; VPA 1 is `p`; VPB 0 is `v`; RWB 1 is `r` and 0 is `w`; MLB 0 is `l`. Two
examples from the printed table: the read-modify-write data cycle prints VPB 1, MLB 0, VDA 1, VPA 0, RWB 1 and becomes
`d--rl`; the interrupt vector cycle prints VPB 0, MLB 1, VDA 1, VPA 0, RWB 1 and becomes `d-vr-`.

Rows whose printed RWB is `1/0` (loads and stores sharing one group) carry the note `rwb=1/0`. In the mixed groups
(1a, 4a, 5, 10a, 11, 12, 14, 15, 16a, 17, 23, 24) the recorded direction is `r` and a write opcode (class `W`) writes
at that cycle; in the split write groups (`6aw`, `7w`, `13w`) the direction is already `w`.

Seq numbers count the cycles of the fullest form in time order, so a skipped optional cycle leaves a gap (for example
PHA is seq 1, 2, 4 and PHD is 1, 2, 3, 4). The cycle that follows the instruction (the next opcode fetch printed as a
last row of most groups) is not part of its recipe and is not copied. The `addr` and `data` columns keep the Table 5-7
text; the printed address of a one-byte push is the 16-bit case, the single write goes to `0,S` (noted in the rows).

## Dispatch

The executor (plans 02-06 onward) is two level and data driven (D-18): a `switch` over the mode resolves the effective
address, a `switch` over the mnemonic executes, and the tables above are `static const uint8_t` arrays (no pointers, so
the object has no relocations and the wasm32 object has no imports). The data width is a runtime `m` or `x` value; the
retrofit of including the executor four times with constant M and X is taken only if a measured workload needs it.
MVN and MVP execute one byte per step: three opcode-fetch cycles, source read, destination write and two internal
cycles at the destination address (7 cycles), the program counter stays on the opcode until the 16-bit count wraps
from 0 to FFFF, and the data bank register takes the destination bank.

## Access classes and IO-cycle rules

The class column selects the indexing rules of Table 5-7 note 4: a read form adds the internal cycle only when the
indexed address crosses a page or X = 0; a write or read-modify-write form always has it. The address of that internal
cycle is the uncorrected one (base high byte with the low byte plus the index low byte); with X = 1 or in emulation mode
it carries an invalid address. A direct-page mode adds one cycle when DL is not zero (note 2); REP and SEP always take
three cycles (note 1). Internal cycles have VDA and VPA low and are not bus accesses: on the S-CPU they must not trigger
read side effects of mapped registers, so the bus boundary treats them as cost only.

## Wrap rules

In emulation mode with DL = 0, direct-page addressing wraps inside the page for `d,x`, `d,y`, `(d,x)`, `(d)` and
`(d),y`, but `[d]`, `[d],y` and PEI continue into the next page (datasheet section 7.2). The pointer high byte of
`(d,x)` wraps inside the page. With E = 0 or DL not zero, direct addresses wrap at 16 bits in bank 0. Absolute data
modes wrap at 24 bits, so an indexed sum with a carry out of the bank lands in bank 00. Old-style stack operations
(PHA, PLA, JSR, RTS, BRK, RTI, PHP, PLP, PHX and the rest) wrap inside page 1 in emulation mode. PLB is a 65816
single-byte pull whose Table 5-7 group 22b bus cycle uses `0,S+1`; with S=$01FF, that cycle reads $0200, and the
emulation-mode stack-high invariant is restored at the step boundary. JSL, JSR (a,x), PEA, PEI, PER, PHD, PLD and RTL
step outside page 1 for their multi-byte operations and then force the high byte of S to 1. JMP (a) and JML [a] read
their pointer from bank 0, while JMP and JSR (a,x) read from the program bank (section 7.9); the program counter wraps inside
its bank. Coverage hole: the page-wrap edge of the pointer fetch (DL = 0, pointer low byte FF) is absent from the pinned
vector sample and nearly absent from the full set (counted at one hit for `[d],y` and one for `(d,x)`, none for `(d)`
and `(d),y`), so hand-derived cases must cover it and the claim's `not_tested` list must name it.

## Emulation-mode read-modify-write

In emulation mode the modify cycle of a read-modify-write instruction is a write of the unmodified value with MLB
active and VDA low (`---wl`), where in native mode it is an internal read (`---rl`); datasheet note 17 says RWB is low
during both the write and the modify cycles. `recipes.tsv` records both alternatives under one seq (cond `e1` and `e0`).
The write is a bus write that stores the old value; under the NOMEM rule of ADR 0002 an internal cycle without VDA, VPA
or VPB touches no device, but a cycle with RWB low is a write and still performs it (cost 8 in flat mode).

## Interrupt entry shape

Hand-derived from Table 5-7 group 22a and the notes (the vectors contain no hardware interrupt, so this has no
independent oracle; flagged as an assumption). Cycle 1 is an opcode-fetch-shaped read (VDA and VPA) at PBR:PC whose data
is discarded and whose PC is not advanced; cycle 2 is an internal cycle; then PBR is pushed only in native mode, then PCH,
PCL and P (the pushed B bit is 0 for IRQ and NMI in emulation mode; BRK and COP push it as 1); the two vector cycles read
the vector with VPB active at `0,VA` and `0,VA+1`. Native entry takes 8 cycles and emulation entry 7. During RESET the
printed notes keep RWB high in the stack cycles, so reset reads where an interrupt would write. D is cleared and I is set
on entry. PBR is cleared. The datasheet prints note 7 beside cycle 2 of group 22a, one row away from the PBR push it
applies to (group 22j prints it correctly at cycle 3); the recipe attaches it to the push.

## Oracles and their limits

- This table pair is a transcription of one document and is checked only for internal consistency
  (`cpu-optable`): row counts, byte counts, base cycle counts against recipe lengths, pin shapes, opcode-fetch first
  cycles. It cannot find a value that is wrong in the same way in both places.
- Mini vectors (original, rights-cleared), the recipe-shape cases (opcode against recipe, plan 02-13 onward) and the
  hand-derived semantic cases are L0 evidence from our own oracles. The recipe-shape cases share a source with the
  executor: the transcriber of `recipes.tsv` and the author of the executor are the same, so agreement proves the
  executor follows the table, not that the table is right.
- The pinned sample of third-party single-step vectors (gate G3, plans 02-08 onward) is the only independent check of
  the tables and carries the rights and identity limits recorded with it. It covers all 256 ratcheted opcodes, with at
  most 12 tests per opcode; all 3,060 sample rows and all 24 original mini rows pass. The scheduled full set is a later
  lane. Plan 02-16 ran the full set locally twice, with one CPU fix between runs; after this plan it runs only in the
  scheduled lane and is never cited by a claim. The vectors, not the datasheet, win a disagreement, with a recorded
  note in the TSV.
- Decimal ADC/SBC follows research assumption A2: the literature source is cited from memory, and the per-nibble rule is
  vector-verified for immediate modes, including the selected invalid-digit cases. This is not a hardware capture. The
  sample has no 16-bit ADC/SBC zero-result case, so `cpu.hand-adc-16bit-zero` supplies the missing binary `$FFFF + 1`
  check for A, Z and C.
- Hardware interrupt entry, I-flag visibility and WAI wake use the hand-derived cases recorded in ADR 0003 and
  assumptions A3/A4; no Phase 2 hardware oracle independently confirms them. ABORT is reserved and not implemented.
- Remaining coverage holes include pointer page wrap when the pointer offset is `$FF`, absolute bank edges at `$xxFFFF`,
  and 16-bit zero-result paths beyond the cases named above. No 5A22 interrupt delays, speed classes beyond the bus
  contract, real memory mapping, DMA or refresh behaviour are established; none of this claims hardware accuracy.
