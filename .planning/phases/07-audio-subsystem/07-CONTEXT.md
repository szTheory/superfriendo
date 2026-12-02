# Phase 7 context and plan outline (2026-12-02)

Decisions: G9 option (a) clean-room IPL with an "IPL fidelity" line; G3 spc700 pinned vectors in principle; spctest deferred (`docs/decisions/phase6-7-owner-batch-2026-12-02.md`).

## Research facts (read-only, scratch clone)
- SingleStepTests/spc700 HEAD `67d15f492b2740964abd4efd1229e0ec9c342228` (2024-05-10), 256 files x 1,000 tests, 83,787,493 bytes, MIT "Copyright (c) 2024 SingleStepTests", LICENSE sha256 `9b9e332ee11019f131e945d40e20ab0c48b52921754dc03fe62cc85b579e6c61`. One JSON array per line-less file, so the 65816 selector cannot be reused; JSMoo-based single-model vectors on flat 64 KB RAM. SLEEP/STOP carry no halt semantics.
- Proposed sample (needs owner confirmation of exact count/bytes): first 8 tests per opcode = 2,048 tests, about 671 KB, position-based selection.
- Repo has no SPC700, DSP, IPL or ARAM; only the silent S0 sample-count model and a port open-bus shortcut. Raw 32 kHz S16 stereo interface already exists (APU-04).
- IPL: original routine from the documented upload protocol only; never consult or embed Nintendo IPL bytes. Proposed claim line: "IPL fidelity: original clean-room boot routine implementing the documented upload protocol only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent."

## Plan outline
- 07-01 G3 spc700 record, MANIFEST, fetch/select scripts, upstream-pin check, ledger rows (GATED: one-line owner confirmation of the exact sample; the batch approved "pinned vectors per fixture" and the 65816 precedent bound the exact sample).
- 07-02 SPC700 core and vector runner with ratchet and negative control.
- 07-03 IPL routine, ports/timers/ARAM, IPL-fidelity line enforced in claims.
- 07-04 S-DSP voices, BRR, envelopes. 07-05 echo/FIR, noise, PMON, quirks with sample-level oracles.
- 07-06 APU-04 no-resampling check and claims.
- 07-07 machine integration (ports, SMP scheduling, DSP stream, serialized state, guest-driven tests); executed 2026-12-02, see 07-VERIFICATION.md.

## Status
Status update 2026-12-02: 07-01..07-07 executed locally (07-SUMMARY-apu.md, 07-VERIFICATION.md). The lane window is pending.
