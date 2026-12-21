#!/bin/bash
# consumer/tests/cap-recordings.sh OUTDIR GOOD.xkqr
# Writes OUTDIR/cap-max.xkqr (the good recording with end=600000000, exactly REC_MAX_END, so the
# parser accepts it while a real run would need about 1,678 NTSC frames). The required-lane test
# parses it with --parse-only and never creates a machine; the refused twin is bad/limit.xkqr
# (end=600000001) in the existing recording_refuse_limit case.
# CMake runs this at configure time. The file lives in its own directory because consumer-ctest.sh
# requires every file under bad/ to be a refusal. Line 7 of fixtures/l0/good.xkqr is `end=64`; the
# four events all have at < 64.
set -u
LC_ALL=C; export LC_ALL
[ $# -eq 2 ] || { echo "usage: cap-recordings.sh OUTDIR GOOD.xkqr" >&2; exit 2; }
OUT=$1
GOOD=$2
[ -f "$GOOD" ] || { echo "cap-recordings.sh: $GOOD not found" >&2; exit 2; }
[ "$(sed -n 7p "$GOOD")" = "end=64" ] || { echo "cap-recordings.sh: $GOOD line 7 is no longer end=64" >&2; exit 2; }
mkdir -p "$OUT" || exit 2
awk 'NR == 7 { print "end=600000000"; next } { print }' "$GOOD" > "$OUT/cap-max.xkqr" || exit 2
echo "cap-recordings.sh: wrote cap-max.xkqr to $OUT"
