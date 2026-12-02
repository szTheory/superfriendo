status: recommendation-pending-owner
decision: none-yet
scope: profiles/s0-ntsc-lorom.profile APU labels only
prepared: 2026-12-02
authority: none; this memo changes nothing and approves nothing

# Recommendation: revise the S0 profile APU labels (owner decision)

## Problem

`profiles/s0-ntsc-lorom.profile` (sha256 `5271a745e58230037dfea980dfc0ea0dbaa31bebacc0d5b8d48aee969f359522`, G4-confirmed 2026-11-11) says

    ipl_source=not-executed;later-gate
    apu_shortcut=labelled-silence;port-shortcut;no-audio-claim

Since Phase 7 the integrated model runs a clean-room original IPL (G9 option a), drives `$2140-$217F` from the SMP ports, and emits
the DSP's raw 32 kHz S16 stereo. The runner already prints the truthful labels (`ipl=clean-room-original`,
`audio=dsp-model-native-32khz`, `apu-port-shortcut=none`), so the profile file and the runner now disagree. Nothing wrong is claimed
(`profile_scoped_claims=none`, `hardware_revision=model-not-qualified`), but a reader of the profile alone is told the IPL is not
executed and audio is silence, which is no longer what the model does.

I did not edit the profile: its hash is anchored in G4 records, so a revision is an owner-confirmed change (the owner's G4 and
the audio-scope reply are bound to that exact hash and to the exact lines above).

## Exact proposed change (two lines; every other line unchanged)

    ipl_source=clean-room-original;g9-option-a;ipl-fidelity-not-hardware;no-nintendo-bytes
    apu_shortcut=none;spc700-dsp-model-native-32khz;no-hardware-audio-claim

`hardware_revision=model-not-qualified`, `profile_scoped_claims=none` and the SMP/DSP ratio lines (a stated MODEL-ASSUMPTION) stay
as they are. The change should be made as a new profile revision recorded in a new owner record (for example
`docs/decisions/G4-profile-revision-apu-labels.md` with `owner_reply_attribution: owner-direct` and the new `profile_sha256`),
not as a silent edit, so G4's historical hash stays attributable.

## Files affected if the owner accepts

Must change in the same commit:
- `profiles/s0-ntsc-lorom.profile` (the two lines).
- `checks/audio-observer.sh` lines 52-53 assert the old lines with `grep -Fxq`, and line 75 compares the scope record's `profile_sha256`
  with the live profile. The Phase 4 record `docs/decisions/phase4-audio-scope.md` (`profile_sha256: 5271a745...`) would fail that
  check. Needs a successor scope record (machine audio scope no longer `counted-silence-no-audio-claim`) and a rewritten check, or the
  old record marked superseded with the check pinned to the successor.
- `checks/s0-replay.sh` (lines ~771 emit `s0.profile_apu_shortcut` and `s0.profile_ipl_source` into the evidence) and
  `scripts/lib/identity.sh` (line ~261 compares them): they read the profile dynamically, so they follow the new values, but the
  identity record `s0.profile_sha256` changes and any stored expectation of the old value must be refreshed.
- `docs/decisions/G4-first-profile.md` (line 12 `profile_sha256=`): add a "revised by" pointer; do not rewrite the original hash.
- `checks/package-manifest.sh` / installed `share/xkq/profiles/s0-ntsc-lorom.profile`: the package manifest `profile_sha256` changes.

Historical records that quote the old hash and should get a one-line "superseded for APU labels by <new record>" note, not a rewrite:
`.planning/phases/03-s0-vertical-slice/03-EVIDENCE.md`, `03-VALIDATION.md`, `03-VERIFICATION.md`,
`.planning/phases/04-headless-runner-and-installed-artifact-proof/04-HANDOFF.md` (lines 30 and 52) and `04-RUNTIME.md` (line 15).
Note that 04-HANDOFF and 04-RUNTIME describe a sealed Phase 4 package that was hosted-verified at the old hash; that package stays
valid for what it was.

Re-run needed after the change: the required lane (`scripts/check.sh --lane required`); the hosted Phase 4 evidence is not
re-run and stays tied to the old hash.

## Alternatives

1. Do nothing (current state). The runner and claims carry the truthful labels; the profile is stale but harmless. Cost: a
   documented mismatch (Phase 7 verification gap) that a future reader can trip on.
2. Revise as above (recommended once, in one commit, with a new owner record).
3. Add a separate `profiles/s0-ntsc-lorom-apu.profile` for the integrated APU model and leave the G4 profile frozen. Cheaper in
   anchors, but creates two profiles for one machine model; I do not recommend it.

## Owner decision requested

Reply yes (or "follow your recs") to option 2, or choose 1 or 3. Until then nothing is changed.
