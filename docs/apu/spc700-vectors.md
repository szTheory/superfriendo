# SPC700 instruction core and its vector evidence (plan 07-02)

`c/apu/spc700.[ch]` is a standalone, host-free SPC700 instruction core: all 256 opcodes, the eight PSW
flags, direct page selection by PSW.P with in-page wrap of indexes and 16-bit pointers, bit and carry
operations on 13-bit absolute bit addresses, MUL, DIV, DAA, DAS, XCN, TCALL, PCALL, BRK and RETI. It follows
the purity rules at the top of `c/apu/spc700.h`, which `checks/apu-purity.sh` enforces on the compiled
objects with the same rules as `checks/core-purity.sh`. Plan 07-07 includes it in the machine (docs/apu/integration.md).

## Evidence

`checks/spc700-vectors.sh` (row `spc700-vectors`, rung L1) runs the 2,048 vendored SingleStepTests
spc700 tests (first 8 tests per opcode, `fixtures/third-party/ssts-spc700/sample.jsonl`, pin
`67d15f492b2740964abd4efd1229e0ec9c342228`, approval `docs/decisions/G3-ssts-spc700.md`). For each test
RAM is filled with a deterministic background pattern, the initial pairs are applied, one instruction
runs, and registers plus all 65,536 RAM bytes are compared with the final state, so a stray write fails.
`checks/spc700-ratchet.txt` lists all 256 opcodes; `checks/spc700-waivers.tsv` is the named-waiver table
(no rows: nothing is waived). The control mode corrupts one expectation, mutates one comparison in a copy
of the core, and plants an unused waiver; each must be caught with its own token.

## Independence and limits

- The vectors are JSMoo-based single-model vectors on flat 64 KB RAM. They are not hardware captures; a
  match is agreement with that model only.
- No timing evidence: the per-cycle bus activity of a vector is not compared. The runner prints the
  documented instruction cycle table against the vector cycle-list length on an informational line only
  (the only differences today are SLEEP and STOP, 16 tests).
- No evidence about the I/O ports, timers, the DSP or the IPL overlay.
- SLEEP and STOP carry no halt semantics in the vectors; the core only advances PC by one.
