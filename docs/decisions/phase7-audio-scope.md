status: confirmed
decision: observer-only
owner_reply_date: 2026-12-02
owner_reply: follow ur recs
owner_reply_attribution: owner-direct
profile_id: s0-ntsc-lorom
profile_sha256: 3f445aa54f396bc9ae544376d7ec488d5edc167827c2ef5b47f7fa4a7beb5a17
machine_audio_scope: dsp-model-native-32khz-no-hardware-audio-claim
observer_evidence: checks/audio-observer.sh --selftest; docs/decisions/G4-profile-revision-apu-labels.md; claims/apu-integrated-001.claim
supersedes: docs/decisions/phase4-audio-scope.md

# Phase 7 audio scope (successor to the Phase 4 scope record)

The owner's "follow ur recs" (2026-12-02) approved the S0 profile APU-label revision. The machine audio scope is now the integrated
SPC700/S-DSP model with a clean-room original IPL (G9 option a), native 32 kHz stereo output and no APU port shortcut. It is still
a model: no hardware, accuracy or compatibility audio claim is made, IPL fidelity to hardware is not claimed, and the S0 diagnostic
guest sends no APU traffic so its stream stays zero. The Phase 4 record keeps its original hash binding for history only.
