#!/bin/bash
# consumer/tests/long-run.sh OUTDIR GOOD.xkqr
# Writes OUTDIR/long.xkqr (the good recording with end=300, so 300 / 4 = 75 frames, more than the
# 64 per-frame slots of the expectation engine) and two hand-derived expectation files:
# OUTDIR/long.expect (the totals are exactly 75 / 75 / 300) and OUTDIR/long-wrong.expect (the same
# with video.frames 74, which a correct engine must fail while reporting the true count 75).
# CMake runs this at configure time (WR-01: the totals must keep counting past the capture cap).
# The file lives in its own directory because consumer-ctest.sh requires every file under bad/ to
# be a refusal. Line 7 of fixtures/l0/good.xkqr is `end=64`; the four events all have at < 64.
set -u
LC_ALL=C; export LC_ALL
[ $# -eq 2 ] || { echo "usage: long-run.sh OUTDIR GOOD.xkqr" >&2; exit 2; }
OUT=$1
GOOD=$2
[ -f "$GOOD" ] || { echo "long-run.sh: $GOOD not found" >&2; exit 2; }
[ "$(sed -n 7p "$GOOD")" = "end=64" ] || { echo "long-run.sh: $GOOD line 7 is no longer end=64" >&2; exit 2; }
mkdir -p "$OUT" || exit 2
awk 'NR == 7 { print "end=300"; next } { print }' "$GOOD" > "$OUT/long.xkqr" || exit 2

# 300 ticks / ticks_per_frame 4 = 75 frames and 75 advances (one video read and one audio chunk each).
write_expect() {  # write_expect FILE VIDEO_FRAMES
  {
    echo "# hand-derived: end=300 ticks at 4 ticks per frame = 75 frames, one video read and one audio chunk each"
    echo "assert ticks progress.ticks == 300"
    echo "assert frames progress.frames == 75"
    echo "assert vf video.frames == $2"
    echo "assert ac audio.chunks == 75"
  } > "$1" || exit 2
}
write_expect "$OUT/long.expect" 75
write_expect "$OUT/long-wrong.expect" 74
echo "long-run.sh: wrote long.xkqr, long.expect and long-wrong.expect to $OUT"
