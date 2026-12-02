# fixtures/prism-pad/inputs.spec - the authored input script of the "Prism Pad" scenario (09-04).
# Original to this repository. Consumed by tools/prism-model.c (expected values, recording events) and the
# Prism Pad build script (recording files in the repo replay format, XKQR 1, profile s0-ntsc-lorom).
# Same grammar and timing model as fixtures/scenario/inputs.spec (V0, FRAME, EVOFF, CAPTURE, FIRST_NMI;
# `ev RUN M STATE` takes effect at V_M + EVOFF, first seen by NMI M+1; `run NAME NMIS END`).
#
#   Wire-order STATE bits: Start = 0x0008  A = 0x0100
# Runs: short (idle, fits the 1,000,000-clock recording limit), wm (window wipe then blend), hd (HDMA
# gradient), m7 (mode 7 with every preset). Each run is at most 279 NMIs and 4096 events.

set V0 46969
set FRAME 357368
set EVOFF 180000
set CAPTURE 384
set FIRST_NMI 1

run short 2 990000

# wm: Start at 5 (stage 1, wipe grows), Start at 70 (stage 2, blend).
run wm 80 0
ev wm 5 0008
ev wm 6 0000
ev wm 70 0008
ev wm 71 0000

# hd: Start at 3, 6, 9 (stages 1, 2, 3).
run hd 18 0
ev hd 3 0008
ev hd 4 0000
ev hd 6 0008
ev hd 7 0000
ev hd 9 0008
ev hd 10 0000

# m7: Start at 3, 6, 9, 12 (stage 4), then A at 20, 30, 40 (presets 1, 2, 3).
run m7 50 0
ev m7 3 0008
ev m7 4 0000
ev m7 6 0008
ev m7 7 0000
ev m7 9 0008
ev m7 10 0000
ev m7 12 0008
ev m7 13 0000
ev m7 20 0100
ev m7 21 0000
ev m7 30 0100
ev m7 31 0000
ev m7 40 0100
ev m7 41 0000
