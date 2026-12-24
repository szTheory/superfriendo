#!/bin/bash
# Format vectors and wrong-header control for the build-tree superfriendo-stream-export helper.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
BIN=${SUPERFRIENDO_STREAM_EXPORT:-$CHECK_OUT/consumer-build/superfriendo-stream-export}
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run checks/build-relocate.sh first" >&2; exit 2; }

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: stream-export.sh [--control]" >&2; exit 2 ;;
esac

D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-stream-export.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT
mkdir -p "$D/input" || exit 2

printf 'stream\tindex\toffset\tbytes\tmaster_clock\twidth\theight\tstride\tformat\tfield\tregion\trate\tchannels\tsamples\tprogress_frames\tevents_applied\tlatch_xor\tscratch_lo\tscratch_hi\taudio_samples_total\ttime_consumed\n' > "$D/input/streams.tsv" || exit 2
printf 'video\t0\t0\t8\t1\t4\t1\t8\t1\t0\t1\t-\t-\t-\t1\t0\t0000000000000000\t0000000000000000\t0000000000000000\t1\t1\n' >> "$D/input/streams.tsv" || exit 2
printf 'video\t1\t8\t8\t2\t4\t1\t8\t1\t0\t1\t-\t-\t-\t2\t0\t0000000000000000\t0000000000000000\t0000000000000000\t2\t1\n' >> "$D/input/streams.tsv" || exit 2
printf 'audio\t0\t0\t4\t1\t-\t-\t-\t1\t-\t-\t32000\t2\t1\t1\t0\t0000000000000000\t0000000000000000\t0000000000000000\t1\t1\n' >> "$D/input/streams.tsv" || exit 2
printf 'audio\t1\t4\t4\t2\t-\t-\t-\t1\t-\t-\t32000\t2\t1\t2\t0\t0000000000000000\t0000000000000000\t0000000000000000\t2\t1\n' >> "$D/input/streams.tsv" || exit 2

# Two synthetic 4x1 little-endian 15-bit frames; frame 1 is red, green, blue, white.
printf '\000\000\377\177\000\000\000\000\037\000\340\003\000\174\377\177' > "$D/input/video.raw" || exit 2
# Two interleaved stereo S16LE sample frames.
printf '\000\200\377\177\064\022\314\355' > "$D/input/audio.s16le" || exit 2

if [ "$CONTROL" = 1 ]; then
  awk 'NR == 1 { sub(/^stream/, "wrong"); } { print; }' "$D/input/streams.tsv" > "$D/bad.tsv" || exit 2
  cp "$D/input/video.raw" "$D/video.raw" || exit 2
  cp "$D/input/audio.s16le" "$D/audio.s16le" || exit 2
  mkdir "$D/bad" || exit 2
  cp "$D/bad.tsv" "$D/bad/streams.tsv" || exit 2
  cp "$D/video.raw" "$D/bad/video.raw" || exit 2
  cp "$D/audio.s16le" "$D/bad/audio.s16le" || exit 2
  ASAN_OPTIONS=abort_on_error=1 "$BIN" ppm "$D/bad" 1 "$D/rejected.ppm" > /dev/null 2> "$D/rejected.err"
  RC=$?
  if [ "$RC" = 1 ] && grep -Fqx 'FAIL-REASON: stream-export.header' "$D/rejected.err" && [ ! -e "$D/rejected.ppm" ]; then
    echo 'FAIL-REASON: stream-export.control-refused'
    exit 1
  fi
  echo "FAIL-REASON: stream-export.control-misapplied (exit $RC)"
  exit 1
fi

printf 'P6\n4 1\n255\n\377\000\000\000\377\000\000\000\377\377\377\377' > "$D/expected.ppm" || exit 2
printf 'RIFF\054\000\000\000WAVEfmt \020\000\000\000\001\000\002\000\000\175\000\000\000\364\001\000\004\000\020\000data\010\000\000\000\000\200\377\177\064\022\314\355' > "$D/expected.wav" || exit 2

ASAN_OPTIONS=abort_on_error=1 "$BIN" ppm "$D/input" 1 "$D/frame.ppm" || exit 1
ASAN_OPTIONS=abort_on_error=1 "$BIN" wav "$D/input" "$D/audio.wav" || exit 1
cmp "$D/expected.ppm" "$D/frame.ppm" || { echo 'FAIL-REASON: stream-export.ppm-vector'; exit 1; }
cmp "$D/expected.wav" "$D/audio.wav" || { echo 'FAIL-REASON: stream-export.wav-vector'; exit 1; }

# Two stereo frames: L=-32768,R=+32767 then L=+4660,R=-4660 (both rails, a sign change, three unequal pairs).
STATS_LINE=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" stats "$D/input" 2>&1) || {
  echo 'FAIL-REASON: stream-export.stats-vector'; exit 1; }
if [ "$STATS_LINE" != 'AUDIO-STATS frames=2 dc_offset_milli=-250 clip_fraction_ppm=500000 nonuniform=3 rms=23403 peak=32768' ]; then
  printf 'stream-export stats: %s\n' "$STATS_LINE" >&2
  echo 'FAIL-REASON: stream-export.stats-vector'
  exit 1
fi

# WR-01/IN-03 pin: stats and wav read only the audio stream, so a run directory with no video.raw
# must still produce the same line. A re-added unconditional video length check fails here.
mkdir "$D/audio-only" || exit 2
cp "$D/input/streams.tsv" "$D/audio-only/streams.tsv" || exit 2
cp "$D/input/audio.s16le" "$D/audio-only/audio.s16le" || exit 2
STATS_AUDIO_ONLY=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" stats "$D/audio-only" 2>&1) || {
  echo 'FAIL-REASON: stream-export.stats-audio-only'; exit 1; }
if [ "$STATS_AUDIO_ONLY" != "$STATS_LINE" ]; then
  printf 'stream-export stats (audio only): %s\n' "$STATS_AUDIO_ONLY" >&2
  echo 'FAIL-REASON: stream-export.stats-audio-only'
  exit 1
fi
echo 'stream-export: PPM selection/conversion, WAV PCM and audio-only stats vectors pass'
