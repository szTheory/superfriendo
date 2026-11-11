# Phase 3 initial target proposal

status=accepted-initial-target
owner_decision=follow ur recs

Phase 2 is complete and verified. The next slice runs an original, source-built
LoROM diagnostic on the integrated machine and checks its guest-visible verdict,
raw video, progress and audio sample counts headlessly.

## Recommended first implementation target

| Area | Proposed target |
|---|---|
| Region | NTSC timing model |
| Cartridge | LoROM mapping; no enhancement chip or SRAM |
| Input | One standard controller on port 1 |
| Display | 256×224 non-interlaced initial output, still self-describing per frame |
| Audio | Silent samples with correct counts; the APU-port shortcut is explicitly labelled |
| Content | Original in-repository diagnostic source; no protected IPL is executed by this silent slice |

This keeps the first integration target bounded while preserving the longer-term
emulator scope. It is not a game-compatibility or hardware-accuracy claim. Exact
timing values, frame boundary and input expansion are derived and tested during
the phase, as already assigned by the roadmap.

The choice here selects the implementation target. G4 confirmation of the concrete
tested profile record remains required before profile-scoped claims or Phase 3
exit. Existing fixture, hosting, license and release gates are unchanged.

## Required inherited work

Before any facade expansion, implement the transferred core/debug import guard
and its planted-reference control. Reuse the canonical C17 core, deterministic
seed policy, bus/stall seam, separate output observations and existing consumer
contracts. Automated builds/tests remain in the background with the four-job cap.

The owner accepted this target with the verbatim reply `follow ur recs`. Research and planning may proceed within the recorded scope. G4 remains pending for the concrete tested profile as described above.
