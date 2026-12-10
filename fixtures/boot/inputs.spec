# fixtures/boot/inputs.spec - the authored recording parameters of the boot-envelope guest (23-01).
# Original to this repository. Consumed by tools/boot-model.c (recording end, frame count) and
# scripts/build-boot.sh (the committed replay recording in the repo replay format, XKQR 1,
# profile s0-ntsc-lorom). The boot recording has NO input events: the guest is self-contained.
#
# Timing model (master clocks, seed 0123456789abcdef; taken from checks/s0-replay.sh and c/core/sys.h,
# not from a run):
#   V0        first vblank (checks/s0-replay.sh S0_VBLANK_CLOCK)
#   FRAME     262 lines * 1364 clocks
#   EVOFF     mid-frame offset (unused for events here; part of the shared grammar)
#   CAPTURE   auto-joypad capture offset after vblank start
#   FIRST_NMI the first vblank the guest's setup is assumed to finish after
# `run NAME NMIS END` : counts NMIS vblanks starting at FIRST_NMI; END is the recording's end clock,
#   or 0 for V_(last)+EVOFF (the model derives it).

set V0 46969
set FRAME 357368
set EVOFF 180000
set CAPTURE 384
set FIRST_NMI 1

# boot: six vblanks (the guest completes the handshake and displays well within the first two); no events.
run boot 6 0

# boot-live / boot-live-control (GUEST-02/04): 121 vblanks (run 120 from FIRST_NMI 1). The guest frame loop
# runs one work block per $4212 clear->set edge, so the recording ends after 121 video frames; no events.
run boot-live 120 0
run boot-live-control 120 0

# The live setup (handshake + scene DMA + display enable) runs inside the initial partial fields. Plan 01
# measured the first table-colour field at snes_frame_id 1 on the 18-byte silent payload; Plan 04's 137-byte
# DSP-driver upload adds ~119 handshake bytes, moving it to snes_frame_id 3 (re-measured on the built ROM).
# The replay's 0-based video.f index is this value minus 1. boot.live-frame proves N-1 has no table colour and
# N has colour 0. Changing the setup timing shifts N.
set LIVE_FIRST_VIDEO_FRAME 3
