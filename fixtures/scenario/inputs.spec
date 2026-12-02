# fixtures/scenario/inputs.spec - the authored input script of the "Frog Hop" scenario (06-05c).
# Original to this repository. Consumed by tools/scenario-model.c (expected values, recording events) and
# scripts/build-scenario.sh (recording files in the repo replay format, XKQR 1, profile s0-ntsc-lorom).
#
# Timing model (master clocks, seed 0123456789abcdef; see tools/scenario-model.c for its basis):
#   V0        first vblank (checks/s0-replay.sh S0_VBLANK_CLOCK)
#   FRAME     262 lines * 1364 clocks
#   EVOFF     input events sit this far after vblank m, mid-frame, so they are unambiguous
#   CAPTURE   auto-joypad capture offset after vblank start
#   FIRST_NMI the first vblank the game counts (init is assumed to finish after vblank FIRST_NMI-1)
# `ev RUN M STATE` : STATE (12 wire-order bits, 0 = B, 1 = Y, 2 = Select, 3 = Start, 4 = Up, 5 = Down,
#   6 = Left, 7 = Right, 8 = A, 9 = X, 10 = L, 11 = R) takes effect at V_M + EVOFF, first seen by NMI M+1.
# `run NAME NMIS END` : the recording counts NMIS vblanks starting at FIRST_NMI; END is the recording's end
#   clock, or 0 for V_(last)+EVOFF.
#
#   Right = 0x0080  Left = 0x0040  B = 0x0001  Y = 0x0002

set V0 46969
set FRAME 357368
set EVOFF 180000
set CAPTURE 384
set FIRST_NMI 1

# short: fits the consumer recording limit (end <= 1,000,000 clocks, about 2.8 frames): idle, then Right.
run short 2 990000
ev short 1 0080

# full: 210 frames. Walk right, run (Y), one jump while running (skips airborne coins), walk, run back left
# collecting a coin on the way, jump while running left, stop in mid-air and land.
# Needs the consumer limit REC_MAX_END (consumer/recording.h) raised; see HANDOFF-scenario.md.
run full 210 0
ev full 3 0080
ev full 40 0082
ev full 60 0083
ev full 62 0082
ev full 100 0080
ev full 130 0042
ev full 155 0043
ev full 157 0042
ev full 175 0000
