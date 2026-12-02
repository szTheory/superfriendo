status: confirmed
decision: phase8-9-owner-batch
owner_reply_date: 2026-12-02
owner_reply: just follow ur recs for everything keep going until done with milestone dont bother me
owner_reply_attribution: owner-direct
context: given after the owner was told a WASM toolchain window and fixture/toolchain authority decisions were the only stops

# Phase 8 and 9 owner batch (2026-12-02)

The owner's words above approve exactly these recommendations, and nothing else. The owner approved them
ahead of seeing the exact window proposal (the frozen candidate commit hash was not yet known when the
owner replied); the hash is recorded below at the time of use.

## (a) One local native-vs-WASI Frog Hop short-replay window
- Scenario: `short.xkqr` (2 NMIs) of the original "Frog Hop" scenario, ROM built by the pinned cc65 and the in-repo generators.
- Frozen candidate: HEAD of `main` at the time of the run (recorded in the window record below), pinned `.tools/wasi-sdk-27.0` and wasmtime 50.0.1.
- Exactly one digest compare, local only, no hosted run, no retry.
- Window-consumption bookkeeping follows `docs/decisions/phase4-second-target.md` (`replay_status`, `replay_evidence`, `execution_window`, retention note); the result, including a failure, is recorded honestly below.
- `target_execution_authority` stays `not-granted` for anything else.

## (b) Standing local lane approval, continued
`docs/decisions/standing-local-lane-approval-2026-12-02.md` is read as continuing for local required, owner-local and scheduled lane runs through Phase 9.
Not covered: hosted runs, throughput windows, tags, release, Actions, G6, G7, G10, G11, and the G3-class DSP fixture decision.

## Also recorded
- `docs/decisions/G-cc65-toolchain.md` ("original scenario source only") is read as covering two original scenarios (Frog Hop and Prism Pad); no other assembler, coprocessor, imported tile or map data, or committed binary above 32 KiB is covered.

## Window record
(appended after the window)
