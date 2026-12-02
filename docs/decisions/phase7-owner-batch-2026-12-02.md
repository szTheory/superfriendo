status: confirmed
decision: approve-phase7-apu01-amendment-and-s0-profile-apu-labels
owner_reply_date: 2026-12-02
owner_reply: follow ur recs
owner_reply_attribution: owner-direct
scope: phase-7-close-batch
windows_granted: none-in-this-record

# Phase 7 owner batch (2026-12-02)

The owner replied "follow ur recs" to two presented recommendations. That is read as approval of exactly the two items below and
of nothing else. This file records the reply; the owner's words are the only authority for it.

## Approved

1. **Amend Phase 7 success criterion 2 and APU-01 to the modelled scope (B1).** The requirement no longer says "DSP quirks at
   sample level". Quirks that match hardware (the gaussian table, 32-slot timing, key-on and counter-phase quirks) are a later phase
   and need a G3-class fixture decision first. The claims keep their not-tested lines unchanged.
2. **Revise the S0 profile APU labels exactly as proposed** in `docs/decisions/s0-profile-apu-labels-revision-recommendation.md`
   (option 2), recorded as a new owner record `docs/decisions/G4-profile-revision-apu-labels.md` so the original G4 hash stays
   traceable, with the successor audio scope record `docs/decisions/phase7-audio-scope.md`.

## Original wording (preserved)

- ROADMAP Phase 7 success criterion 2 (before): "Original or approved SPC/DSP programs assert voices, BRR, envelopes, echo/FIR,
  noise, pitch modulation and DSP quirks at sample level. The Phase 3 port shortcut is gone."
- REQUIREMENTS APU-01 (before): "The SPC700 and S-DSP produce 32 kHz stereo output covering voices, BRR, envelopes, echo/FIR,
  noise and pitch modulation as required by the chosen programs, with DSP quirk programs asserted at sample level"
- Amended wording: "...as modelled formulas, lane-verified with hand-derived oracles; hardware-accurate quirks (gaussian table, 32-slot timing, key-on/counter-phase quirks) are a later phase and need a G3-class fixture decision first."
- S0 profile before: `ipl_source=not-executed;later-gate`, `apu_shortcut=labelled-silence;port-shortcut;no-audio-claim`
  (sha256 `5271a745e58230037dfea980dfc0ea0dbaa31bebacc0d5b8d48aee969f359522`).
- S0 profile after: `ipl_source=clean-room-original;g9-option-a;ipl-fidelity-not-hardware;no-nintendo-bytes`,
  `apu_shortcut=none;spc700-dsp-model-native-32khz;no-hardware-audio-claim` (hash in `G4-profile-revision-apu-labels.md`).

## Not covered

- G6, G7 (LFU-04), G10, G11 stay open. No hardware, accuracy or compatibility claim is approved.
- Every lane or throughput window still needs its authority (the standing local lane approval covers local lane runs only).
- No push, tag, hosted run, sibling-repo change. The hosted Phase 4 evidence stays tied to the old profile hash and is not re-run.
