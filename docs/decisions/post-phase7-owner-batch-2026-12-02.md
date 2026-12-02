status: confirmed
decision: approve-post-phase7-steps-1-and-2
owner_reply_date: 2026-12-02
owner_reply: follow ur recs
owner_reply_attribution: owner-direct
scope: post-phase-7-next-step-batch
windows_granted: none-in-this-record

# Post-Phase-7 owner batch (2026-12-02)

The owner replied "follow ur recs" to the next-step recommendations in `.planning/m2-MILESTONE-AUDIT.md`. That is read as approval of
exactly steps 1 and 2 below and of nothing else. This file records the reply; the owner's words are the only authority for it.

## Approved

1. **Phase 8, hardening slice** (audit recommendation 2): a scheduled-lane full-set spc700 core row with a control (256,000 pinned
   vectors, fetched by `scripts/ssts-spc700-fetch.sh`); retention of the passing scheduled-lane log as evidence; Phase 6-7 rows in
   `checks/lane-budget.tsv` with measured times; native-vs-WASM scenario replay and the `wasm-replay` run. The WASM item needs the wasm
   toolchain, which is a runtime window; if it needs more than the standing local lane approval
   (`docs/decisions/standing-local-lane-approval-2026-12-02.md`, local lane runs only), everything else is done and the work stops at that
   item with the exact frozen candidate for a one-line owner yes.
2. **Phase 9, more PPU coverage** (audit recommendation 3): windows, colour math, mode 7 and mid-line effects, driven by a second
   original-asset scenario built with the pinned cc65 and in-repo generators (same pattern as Frog Hop; no third-party assets, no
   commercial ROMs). If a part needs a new fixture, ROM or toolchain authority decision (a G3/G8-class item), everything else is done and
   the work stops there with a recommendation.

## Not covered

- Audit recommendations 1 (DSP accuracy, a G3-class fixture decision), 4 (timing fidelity, profile breadth) and 5 (LFU-04, release).
- G6, G7, G10, G11 stay open. No push, tag, Actions, hosted run, throughput window (`scripts/phase4-runtime.sh` run modes), GUI app,
  or change to libfuturo or sibling repos. No hardware, accuracy or compatibility claim is approved.
- The standing local lane approval is unchanged: local required, owner-local and scheduled-lane runs on candidate commits only.
