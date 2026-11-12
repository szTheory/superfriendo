#!/bin/bash
# Standalone synthetic controls for the production audio expectation observer.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

MODE=${1:---selftest}
[ "$#" -le 1 ] || { echo 'usage: audio-observer.sh --selftest' >&2; exit 2; }
[ "$MODE" = --selftest ] || { echo 'usage: audio-observer.sh --selftest' >&2; exit 2; }

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BUILD="$CHECK_OUT/consumer-build"
BIN="$BUILD/xkq-audio-observer"
REUSE_CURRENT_PREREQUISITES=0

current_row_pass() {
  [ -n "${CHECK_RUN_ID:-}" ] && [ -f "${CHECK_RESULTS:-}" ] && \
    awk -F '\t' -v run="$CHECK_RUN_ID" -v id="$1" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"
}

if [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ] && current_row_pass build-relocate; then
  TREE=$(/bin/bash scripts/tree-hash.sh) || exit 2
  if [ "${TREE%% *}" = "$CHECK_TREE_SHA256" ] && [ -d "$CHECK_OUT/prefix-moved" ] && \
     [ -f "$BUILD/CMakeCache.txt" ] && [ -f "$BUILD/imported-location.txt" ] && \
     [ "$(cat "$BUILD/imported-location.txt")" = "$CHECK_OUT/prefix-moved/lib/libxkq.a" ]; then
    REUSE_CURRENT_PREREQUISITES=1
  fi
fi

if [ "$REUSE_CURRENT_PREREQUISITES" = 0 ]; then
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh || exit $?
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/build-relocate.sh || exit $?
fi

[ -x "$BIN" ] || { echo "ENV: $BIN is missing after moved-consumer configuration" >&2; exit 2; }
if ! cmake --build "$BUILD" --target xkq-audio-observer > "$CHECK_OUT/audio-observer-build.log" 2>&1; then
  tail -n 25 "$CHECK_OUT/audio-observer-build.log" >&2
  echo 'FAIL-REASON: audio.observer the observer test target did not build' >&2
  exit 1
fi

out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --selftest 2>&1)
rc=$?
printf '%s\n' "$out"
[ "$rc" = 0 ] || { echo 'FAIL-REASON: audio.observer synthetic observer cases failed' >&2; exit 1; }

actual_cases=$(printf '%s\n' "$out" | awk '/^(ok|not ok) [0-9]+ - / {
  sub(/^(ok|not ok) [0-9]+ - /, "")
  print
}')
expected_cases=$(printf '%s\n' \
  'audio-observer.clean-signal' \
  'audio-observer.equal-count-silence' \
  'audio-observer.constant-nonzero-stuck' \
  'audio-observer.missing-chunk')
[ "$actual_cases" = "$expected_cases" ] || {
  echo 'FAIL-REASON: audio.observer missing, extra or reordered named signal case' >&2
  exit 1
}
printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK signal-nonzero' || {
  echo 'FAIL-REASON: audio.observer clean signal assertion was not evaluated' >&2
  exit 1
}
echo 'audio-observer: original synthetic signal and observer-only negative controls passed'
