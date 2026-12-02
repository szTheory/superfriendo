status: confirmed
decision: observer-only
owner_reply_date: 2026-11-12
owner_reply: Yes, we can follow your recommendations. What's the next command I would run after clearing context?
owner_reply_attribution: owner-direct
profile_id: s0-ntsc-lorom
profile_sha256: 5271a745e58230037dfea980dfc0ea0dbaa31bebacc0d5b8d48aee969f359522
machine_audio_scope: counted-silence-no-audio-claim
observer_evidence: checks/audio-observer.sh --selftest; Phase4 04-VALIDATION.md Tasks04-04-01/02; production expect.c observer with original signals

# Phase 4 audio scope decision

The owner approved both recommendations presented in the prior response: bounded
observer-only Phase 4 coverage and the exact isolated SDK acquisition. This
record resolves the former. Original synthetic nonzero stereo signals prove
observer detection; unchanged S0 output remains counted silence. Machine waveform
implementation and evidence remain Phase 7. No SPC700/DSP implementation,
protected IPL execution, profile change or audio/hardware accuracy claim is
approved or established by this decision.

The owner's request for the next command after clearing context is a handoff.
Resume checkpoint bookkeeping and approved local work without asking again.

Superseded (2026-12-02) for the machine audio scope and the profile binding by `docs/decisions/phase7-audio-scope.md`; the profile
revision is recorded in `docs/decisions/G4-profile-revision-apu-labels.md`. This record is historical and is no longer checked
against the live profile.
