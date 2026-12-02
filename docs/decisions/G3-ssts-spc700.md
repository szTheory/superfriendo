gate=G3-spc700
decision=approved
date=2026-12-02
owner_reply=All right, so let's follow your recommendations here.
owner_reply_attribution=owner-direct
pin=67d15f492b2740964abd4efd1229e0ec9c342228
licence_sha256=9b9e332ee11019f131e945d40e20ab0c48b52921754dc03fe62cc85b579e6c61
permission=vendor-sample
permission=local-fetch
permission=scheduled-fetch

# G3 (spc700): SingleStepTests spc700 vectors

## Decision

The owner approved the batch of agent recommendations for Phase 6/7 in one reply
(`docs/decisions/phase6-7-owner-batch-2026-12-02.md`, decision
`approve-batch-g8-g9-g3spc700`). That batch said, for this gate: "G3 for spc700.
Approve the pinned SingleStepTests spc700 vectors per fixture, as was done for the 65816
(`G3-ssts65816.md`). `spctest` is deferred." The owner's words were:

> All right, so let's follow your recommendations here.

(attribution `owner-direct`, 2026-12-02). The agent reads that as the same three permissions
the 65816 gate carried, for exactly the pin below and nothing wider:

1. Vendor a verbatim sample in the repository, with a per-file sha256 manifest and the MIT
   licence text, as the fast required check. Sample: the first 8 tests of each of the 256
   opcode files (`v1/00.json` .. `v1/ff.json`), 2,048 tests, 670,595 bytes (the 2,048 tests /
   about 671 KB proposed in `07-CONTEXT.md`; verified before vendoring, not changed).
2. Fetch the full set on demand into a git-ignored local folder (84 MB unpacked).
3. Fetch the full set in a scheduled lane.

Everything is pinned to commit `67d15f492b2740964abd4efd1229e0ec9c342228` (2024-05-10).
Selection is by position, not by outcome: the selector never reads a result field.

## Provenance and limits (read before relying on the vectors)

- Licence: MIT, "Copyright (c) 2024 SingleStepTests", text sha256
  `9b9e332ee11019f131e945d40e20ab0c48b52921754dc03fe62cc85b579e6c61`. It does not select gate
  G10 (this project's licence). The text travels as data in
  `fixtures/licenses/MIT-SingleStepTests.txt` and `fixtures/third-party/ssts-spc700/LICENSE`.
  No third-party code is copied.
- The vectors are JSMoo-based single-model vectors on a flat 64 KB RAM, not hardware captures.
  They exercise instruction semantics only. They say nothing about SNES timing, the I/O ports
  $F4-$F7, timers, the DSP, the IPL ROM overlay or open bus. SLEEP and STOP carry no halt
  semantics in them.
- A re-pin, a different sample or a wider selection needs a new approval. `spctest` is
  deferred and not covered.
- Each fixture needs its own ledger row bound to this file by id, source_rev and sha256
  (`fixtures/LEDGER.tsv`); a matching hash is identity, not permission.

## Fixture bindings

The `fixture=` lines are agent-computed bindings of this approval to exact bytes; they carry
no authority of their own. They are appended in the commit that vendors the files.

fixture=ssts-spc700-sample source_rev=67d15f492b2740964abd4efd1229e0ec9c342228 sha256=cf30322d0e9fef59d276a6e78250e58b42b350af26e9266af3b687320a625074
fixture=ssts-spc700-manifest source_rev=67d15f492b2740964abd4efd1229e0ec9c342228 sha256=2dd20e9fae56ea9c30b9ed28d0660abcf31cfd4e7b5292dedaad12c66f10a948
fixture=ssts-spc700-licence source_rev=67d15f492b2740964abd4efd1229e0ec9c342228 sha256=9b9e332ee11019f131e945d40e20ab0c48b52921754dc03fe62cc85b579e6c61
