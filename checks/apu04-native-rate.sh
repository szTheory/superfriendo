#!/bin/bash
# checks/apu04-native-rate.sh - APU-04: the core produces raw native-rate S16 stereo only (plan 07-06). Stock bash 3.2
# and grep only. Two parts:
#  1. pattern scan: no file under c/ or include/ (any .c .h .inc, comments included) matches a resampling or drift
#     correction pattern, case-insensitive: resampl, drift, rate conversion or convert/adjust/ratio after "sample rate",
#     dynamic rate, rate control, time stretch, audio sync, lanczos, whole-word sinc, and the host rates 44100, 48000,
#     44.1, 88200, 96000. A hit is `FINDING apu04.resampling FILE:LINE text`.
#  2. positive anchor: c/apu/dsp.h still says the stream is produced "at the native 32 kHz rate" and "one stereo S16
#     pair per call" (`apu04.anchor` when either sentence goes missing). The sentences are the contract text the
#     facade and any host adaptor are held to: rate conversion, if a host ever wants it, lives outside c/.
# The scan is a tripwire, not a proof: it cannot see a resampler written without those words. A hit needs a review.
# Usage: apu04-native-rate.sh [--root DIR] [--control]. Exit 0 clean, 1 finding, 2 environment.
#   --control  copies c/ and include/ to a temp root, plants a file with a resampling comment and requires the scan to
#              report `apu04.resampling`; prints that reason and exits 1.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

SRCROOT=$ROOT
CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --root) [ $# -ge 2 ] || { echo "usage: apu04-native-rate.sh [--root DIR] [--control]" >&2; exit 2; }; SRCROOT=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: apu04-native-rate.sh [--root DIR] [--control]" >&2; exit 2 ;;
  esac
done

PATTERN='resampl|drift|rate[ _-]?conversion|sample[ _-]?rate[ _-]?(convert|adjust|ratio)|dynamic[ _-]?rate|rate[ _-]?control|time[ _-]?stretch|audio[ _-]?sync|lanczos|(^|[^a-z0-9])sinc([^a-z0-9]|$)|(^|[^0-9])(44100|48000|88200|96000)([^0-9]|$)|44\.1'

scan() {  # ROOT : prints findings, returns 1 when any
  local r=$1 n=0 f
  for d in c include; do
    [ -d "$r/$d" ] || continue
    for f in $(find "$r/$d" -type f \( -name '*.c' -o -name '*.h' -o -name '*.inc' \) | sort); do
      grep -n -i -E -- "$PATTERN" "$f" | while IFS= read -r hit; do
        echo "FINDING apu04.resampling ${f#"$r"/}:${hit}"
      done
    done
  done > "$T/scan.out"
  n=$(wc -l < "$T/scan.out" | tr -d ' ')
  cat "$T/scan.out"
  [ "$n" = 0 ]
}

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-apu04.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

if [ "$CONTROL" = 1 ]; then
  mkdir -p "$T/root" || exit 2
  cp -R c "$T/root/c" || exit 2
  [ ! -d include ] || cp -R include "$T/root/include" || exit 2
  chmod -R u+w "$T/root" || exit 2
  printf '/* planted: a linear resampler to 48000 Hz with drift correction */\nint planted_control(void) { return 0; }\n' > "$T/root/c/apu/planted_control.c"
  if scan "$T/root" > "$T/ctl.out" 2>&1; then
    echo "FAIL-REASON: apu04.control-misfire the planted resampling comment was not found"
    exit 1
  fi
  sed -n '1,3p' "$T/ctl.out"
  echo "FAIL-REASON: apu04.resampling"
  exit 1
fi

[ -d "$SRCROOT/c" ] || { echo "ENV: $SRCROOT/c is not a directory" >&2; exit 2; }
BAD=0
scan "$SRCROOT" || BAD=1
H=$SRCROOT/c/apu/dsp.h
[ -f "$H" ] || { echo "ENV: $H is missing" >&2; exit 2; }
if ! grep -q 'at the native 32 kHz rate' "$H" || ! grep -q 'one stereo S16 pair per call' "$H"; then
  echo "FINDING apu04.anchor c/apu/dsp.h lost the native-rate contract sentences"
  BAD=1
fi
if [ "$BAD" = 1 ]; then
  echo "FAIL-REASON: apu04.resampling"
  exit 1
fi
echo "apu04-native-rate: no resampling or drift-correction pattern in c/ or include/; dsp.h keeps the native-rate contract"
exit 0
