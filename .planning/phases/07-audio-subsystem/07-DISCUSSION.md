# Phase 7 discussion record (2026-12-02, auto-follow of synthesized recommendations)

Owner inputs: batch 1 (G9 option a, G3 spc700 in principle) and batch 2 (exact spc700 sample:
first 8 tests per opcode, 2,048 tests, ~671 KB, pin 67d15f49, licence sha256 9b9e332e). Syntheses are
autonomous defaults.

## D7-01 Standalone-first
The SPC700 (and later DSP) are developed as self-contained, host-free units with their own state
blocks and a flat-RAM test mode, so the vectors can run without the machine integration. Integration
into the machine state (replacing the Phase 3 silent model and the port shortcut) is a later,
sequential step because it changes the serialized layout and goldens.

## D7-02 Vectors (APU-03)
Vendor exactly the owner-approved sample; verify count and bytes at vendoring; stop and report on any
difference. Selection by position (first 8 per opcode). The runner reports pass count, a ratchet of
known failures with named waivers (as for 65816), and a negative control. Claim states: JSMoo-based
single-model vectors on flat 64 KB RAM, no timing/port/DSP/IPL evidence, SLEEP/STOP without halt semantics.

## D7-03 IPL (APU-02)
Option (a): original routine implementing the documented upload protocol only. Mandatory line in every
audio claim: "IPL fidelity: original clean-room boot routine implementing the documented upload protocol
only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent."
A check rejects an audio claim without the line. No Nintendo IPL bytes consulted or embedded.

## D7-04 DSP (APU-01)
Voices, BRR decode, ADSR/GAIN, echo/FIR, noise, pitch modulation, built from documented behaviour with
original SPC programs and sample-level oracles that are hand-derived, not copied from another
emulator's output. Quirks beyond the oracles are listed as not tested.

## D7-05 APU-04
A check fails if the core source contains resampling or drift correction (a pattern scan with a planted
negative control); the core emits raw 32 kHz S16 stereo.

## Not decided here
G6, G7, G10, G11. Windows need an owner yes.
