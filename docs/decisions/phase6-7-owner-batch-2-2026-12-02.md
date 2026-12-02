status: confirmed
decision: approve-batch-2-cc65-original-assets-spc700-sample
owner_reply_date: 2026-12-02
owner_reply: follow ur recs
owner_reply_attribution: owner-direct
scope: phase-6-7-second-unblock-batch
windows_granted: none-in-this-record

# Phase 6/7 owner batch 2 (2026-12-02)

The owner replied "follow ur recs" to three presented recommendations. That is
read as approval of exactly the three items below and of nothing else. This
file records the reply; the owner's words are the only authority for it.

## Approved

1. **cc65 as a pinned external scenario-build tool.** Pin `ca65`/`ld65` at an
   exact version and source hash, record the licence check, add a ledger or
   provenance entry, and use the repo's toolchain pin pattern (as for the
   wasi-sdk/WASM tools). `pcx2snes` and `python3-tmx` are replaced by small
   in-repo tools.
2. **Original placeholder art and tables replace every third-party visual
   asset.** The scenario is an original-asset variant and is honestly NOT
   labelled "Castle Platformer" as a compatibility claim. The agent authors the
   art and tables as small deterministic generators with provenance. No
   unclear-licence asset enters the repo.
3. **Exactly the spc700 sample from the previous proposal:** first 8 tests per
   opcode, 2,048 tests, about 671 KB, from SingleStepTests/spc700 at upstream
   HEAD `67d15f492b2740964abd4efd1229e0ec9c342228` (MIT, licence sha256
   `9b9e332ee11019f131e945d40e20ab0c48b52921754dc03fe62cc85b579e6c61`). The
   exact count and bytes are verified when vendoring and recorded; if they
   differ, work stops and is reported. The sample is not silently changed.

## Not covered

- G6, G7 (LFU-04), G10, G11 stay open.
- Every lane or throughput window still needs a one-line owner yes bound to
  the exact frozen candidate.
- No push, tag, hosted run, sibling-repo change or compatibility/accuracy claim.
