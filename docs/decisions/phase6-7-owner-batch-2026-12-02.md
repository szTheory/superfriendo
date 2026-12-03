status: confirmed
decision: approve-batch-g8-g9-g3spc700
owner_reply_date: 2026-12-02
owner_reply: All right, so let's follow your recommendations here.
owner_reply_attribution: owner-direct
scope: phase-6-7-unblock-batch
windows_granted: none-in-this-record

# Phase 6/7 owner batch decision (2026-12-02)

The owner replied to the agent's batch of recommendations with the quoted words
above. The agent reads that as approval of exactly the items below and of
nothing else. This file records the owner's reply; the owner's words are the
only authority for it.

## Approved

> Refined 2026-12-03 (record-keeping note, no new approval): the G8 Castle Platformer rebuild described below was not built; `docs/decisions/phase6-7-owner-batch-2-2026-12-02.md` (status confirmed) replaces every third-party asset with original assets, labels the scenario as original (not Castle Platformer) and fixes the exact spc700 sample. Read the two together; batch 2 governs where they differ.

**G8 (scenario fixture, in principle).** Approve the Castle Platformer NTSC
rebuild at one pinned commit: `castle_platformer`
`79e2eb4e74702693b4248e15e00c7e6beebd271f` (shared library `snesdev-common`
`aeefd05495cbe78910c1f402cdb0a132d4c169ac`), as read in
`docs/decisions/PPU-03-apu-handshake.md`, unless the ledger work shows a
different pin is needed (a different pin then needs a new approval record).
- Unclear-provenance OpenGameArt assets are excluded and replaced by original
  assets.
- Source is vendored only after the ledger entry and the asset audit exist.
- The undisbeliever test ROMs are deferred until a specific test needs them
  (the licence of their `bass` assembler is unknown).

**G9 (IPL stance).** Option (a): a clean-room IPL routine, with an explicit
"IPL fidelity" line in every audio claim. Options (b) and (c) are not chosen.

**G3 for spc700.** Approve the pinned SingleStepTests spc700 vectors per
fixture, as was done for the 65816 (`G3-ssts65816.md`). `spctest` is deferred.

## Left unresolved (not decided here)

- **G6, G7 (LFU-04):** no libfuturo commit; the repository stays private.
- **G10 (licence), G11 (name and trademark):** deferred. No third-party code is
  copied; no public repository, release, domain or package name.

## What this approval does not waive

Approving a fixture is not a ledger entry. Before any byte of a fixture enters
the repository, it still needs:

1. a `fixtures/LEDGER.tsv` row with the exact pin (commit and sha256), source,
   build steps, licence and redistribution finding, bound to a decision file;
2. the asset audit (for the scenario: every asset traced to an original or a
   licensed source, unclear-provenance assets excluded);
3. the rights checks (`checks/check-rights.sh`, including `--history`) and the
   claim lint passing on the exact payload.

For spc700 the pin, licence text hash and sample selection must be recorded in
a per-fixture record like `G3-ssts65816.md` before vendoring. A matching hash
proves identity, not permission.

## Not covered

- the one local required-lane window and any throughput window: each still
  needs a one-line owner yes bound to the exact frozen candidate;
- any hosted run, push, tag or Actions change;
- any change to libfuturo or a sibling repository;
- any accuracy, compatibility or hardware claim beyond the evidence.
