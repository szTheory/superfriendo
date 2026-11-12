#!/bin/bash
# checks/runner-output.sh - installed xkq-run raw-output proof (Phase 4, plan 01).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/phase04-runner}
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL
MODE=${1:---selftest}
case "$MODE" in
  --happy-path|--selftest|--control|--tdd) ;;
  *) echo 'usage: runner-output.sh [--happy-path|--selftest|--control|--tdd]' >&2; exit 2 ;;
esac

TARGET_TEST='installed S0 replay publishes separate progress, raw video, and raw audio after guest PASS'
WORK="$CHECK_OUT/runner-output"
LOG="$WORK/setup.log"
PASS="$CHECK_OUT/fixtures/s0/frame-red-content.sfc"
S0_DIR="$CHECK_OUT/fixtures/s0"
REPLAY="$CHECK_OUT/consumer-build/xkq-replay"
RUNNER="$CHECK_OUT/prefix-moved/bin/xkq-run"

mkdir -p "$WORK" "$S0_DIR" || exit 2
RUN_BASE=$(mktemp -d "$WORK/run.XXXXXX") || exit 2
OUT="$RUN_BASE/happy-output"
CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh >"$LOG" 2>&1 || {
  cat "$LOG" >&2
  echo 'FAIL-REASON: runner.output prerequisite gen-l0-repro failed'
  exit 2
}
CHECK_OUT="$CHECK_OUT" /bin/bash checks/s0-source.sh >>"$LOG" 2>&1 || {
  cat "$LOG" >&2
  echo 'FAIL-REASON: runner.output prerequisite s0-source failed'
  exit 2
}
/bin/bash scripts/gen-s0.sh "$S0_DIR" >>"$LOG" 2>&1 || {
  cat "$LOG" >&2
  echo 'FAIL-REASON: runner.output original S0 generator failed'
  exit 2
}
CHECK_OUT="$CHECK_OUT" /bin/bash checks/build-relocate.sh >>"$LOG" 2>&1 || {
  cat "$LOG" >&2
  echo 'FAIL-REASON: runner.output moved-prefix build failed'
  exit 2
}
CHECK_OUT="$CHECK_OUT" /bin/bash checks/s0-replay.sh --frame-tap >"$WORK/frame-tap.tap" 2>&1 || {
  cat "$WORK/frame-tap.tap" >&2
  echo 'FAIL-REASON: runner.output established S0 frame-tap did not pass'
  exit 2
}

CONTENT="$S0_DIR/diag-s0-pass.sfc"
RECORDING="$S0_DIR/frame-red.xkqr"
EXPECTATION="$S0_DIR/frame-red.expect"
INSTALLED_PROFILE="$CHECK_OUT/prefix-moved/share/xkq/profiles/s0-ntsc-lorom.profile"
[ -s "$CONTENT" ] && [ -s "$RECORDING" ] && [ -s "$EXPECTATION" ] || {
  echo 'FAIL-REASON: runner.output frame-tap source artifacts are missing' >&2
  exit 2
}

if [ -x "$RUNNER" ]; then
  run_out=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --output-dir "$OUT" 2>&1)
  run_rc=$?
else
  # RED-phase baseline: the existing replay reaches the real guest assertion but has no raw-output path.
  run_out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$CONTENT" --recording "$RECORDING" \
    --profile s0-ntsc-lorom --expect "$EXPECTATION" 2>&1)
  run_rc=$?
fi

guest_pass=0
if [ "$run_rc" = 0 ] && printf '%s\n' "$run_out" | grep -Fqx 'ASSERT-OK guest-verdict'; then
  guest_pass=1
fi
missing=''
for name in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
  [ -s "$OUT/$name" ] || missing="$missing $name"
done

if [ "$MODE" = --tdd ]; then
  printf 'TAP version 13\n1..1\n'
  if [ "$guest_pass" = 1 ] && [ -z "$missing" ]; then
    printf 'ok 1 - %s\n' "$TARGET_TEST"
    exit 0
  fi
  printf 'not ok 1 - %s\n' "$TARGET_TEST"
  printf '# expected: guest PASS and nonempty progress.tsv, video.raw, audio.s16le, streams.tsv, run.manifest\n'
  printf '# actual: installed-runner=%s exit=%s guest-pass=%s missing:%s\n' \
    "$([ -x "$RUNNER" ] && echo yes || echo no)" "$run_rc" "$guest_pass" "$missing"
  while IFS= read -r line; do printf '# %s\n' "$line"; done <<< "$run_out"
  exit 1
fi

printf '%s\n' "$run_out"
if [ "$guest_pass" != 1 ]; then
  echo 'FAIL-REASON: runner.output guest PASS assertion was not observed'
  exit 1
fi
if [ -n "$missing" ]; then
  echo "FAIL-REASON: runner.output completed replay is missing raw observations:$missing"
  exit 1
fi
echo 'runner-output: installed S0 frame-tap produced separate completed observations'
