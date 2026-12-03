---
status: confirmed
decision: phase11-wasm-window
owner_reply_date: 2026-12-03
owner_reply: follow ur recs
owner_reply_attribution: owner-direct
context: reply to the agent message asking `yes, run the WASM window on 37678e6`; under docs/decisions/approval-rule-and-phase10-12-2026-12-02.md it approves exactly the quoted items
---

# Phase 11 WASM window (2026-12-03): CONSUMED

## Approved items (exactly the quoted ask)
- One local WASI snapshot-and-tail window on frozen candidate `37678e6f80551717d3764093532035bbe7a64ccf`,
  tree sha256 `88561b3068cb5a3fbf021708af9e9935fbf5be0caf4e03b124a0bdca55f65a8d`.
- Command: `/bin/bash checks/wasm-replay.sh --snapshot-selftest --expect-tree 88561b3068cb5a3fbf021708af9e9935fbf5be0caf4e03b124a0bdca55f65a8d`.
- Same reply: the optional PAL slice stays stopped (default); G6, G7, G10, G11 are not touched.

## Outcome
Run once, no retry, locally, 19.79 s wall, exit 0, PASS. WASI chunk-60 and final snapshots equal the native snapshots byte
for byte; the WASI resume from the native snapshot reproduces them; the planted controls `wasm.snapshot-mismatch`,
`wasm.resume-identity`, `wasm.evidence-format` and the flipped-byte refusal `resume.snapshot-sha256` failed as designed.
Final line: `RUN-05=verified snapshot-and-tail-single-recording determinism_control_only`. Hashes and key lines:
`docs/evidence/phase11-wasm-window-digest.md`.

## Status of the window
CONSUMED. It must not be retried or reused; a repeat needs a new owner yes quoting a new frozen hash.

## Scope of what it shows
A determinism control for snapshot-and-tail of ONE recording (the S0 PASS guest with `mid120`) under WASI. Not
portability to other recordings, not a browser, hosted CI, throughput, full-lane or hardware-accuracy claim; a trace under
WASM stays not tested. STA-01 is Complete with exactly this scope.
