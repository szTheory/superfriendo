status: confirmed
decision: approval-rule-and-phase10-12
owner_reply_date: 2026-12-02
owner_reply: follow your recs
owner_reply_attribution: owner-direct
context: reply to the agent message listing the items below; it approves exactly the items quoted here and nothing else

# Approval rule and Phases 10-12 (2026-12-02)

## (1) Approval rule adopted
A reply of "follow ur recs" approves only items quoted in the preceding agent message. Any extension of a
standing approval's scope or end date needs its own owner line, or it lapses. Every runtime/lane window or
fixture/toolchain request must quote the exact frozen commit hash and ask for a one-line yes.

## (2) Re-confirmation of three earlier stretched items
- The WASM window consumed on `3c063a6` (`docs/decisions/phase8-9-owner-batch-2026-12-02.md`).
- The standing local-lane approval (`docs/decisions/standing-local-lane-approval-2026-12-02.md`) continuing through Phase 9.
- The cc65 pin reused for the second scenario, Prism Pad.

The standing local-lane approval (local required, owner-local and scheduled lane runs on candidate commits of
`main`) now runs through the close of Phase 12 and then lapses unless renewed.

## (3) Phases 10, 11, 12 as recommended
- Phase 10, evidence hardening: parser fuzzing in a scheduled lane for the ROM header, replay and snapshot
  parsers; a generated claims report; mutants for the Phase 8-9 core code, including the pending mode-7
  floor-vs-trunc case/mutant `sys-m7-floor-trunc` and a DEV2-M6 ruling for the mutant cap; a fresh-context
  independent verifier on Phases 8 and 9; a decision-index note that L4 means replay reproducibility only.
- Phase 11, save states (STA-01: deterministic versioned snapshot, round-trip check snapshot+replay ==
  straight-through, native and WASI) plus trace/diff tooling (DBG-01).
- Phase 12, cartridge and region breadth with original fixtures: HiROM (CRT-01), battery SRAM (CRT-02), then PAL
  (REG-01) only if the timing constants have a primary source; otherwise record why and stop PAL.

## Not covered
G6, G7, G10, G11, LFU-04, release/tags, hosted runs, throughput windows, the G3-class DSP fixture decision,
any third-party fixture, any new toolchain pin, WASM windows (ask separately with the exact hash).
