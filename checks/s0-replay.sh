#!/bin/bash
# checks/s0-replay.sh - installed, relocated consumer proof for the S0 guest report.
# The default guest stage reuses the established generated L0 prerequisite, builds original
# S0 images from source and installs/moves the library before invoking only xkq-contract.
# --control requires the deliberately failing guest to be rejected when PASS is expected.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
START_SECONDS=$SECONDS
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: s0-replay.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/xkq-contract"
L0="$CHECK_OUT/fixtures/diag-l0.bin"
S0_DIR="$CHECK_OUT/fixtures/s0"
PASS="$S0_DIR/diag-s0-pass.sfc"
FAIL="$S0_DIR/diag-s0-fail.sfc"
COPIER="$S0_DIR/diag-s0-copier.sfc"
NONPOW2="$S0_DIR/diag-s0-nonpow2.sfc"
AMBIG="$S0_DIR/diag-s0-region-ambiguous.sfc"

if [ "$CONTROL" = 0 ]; then
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh || exit $?
  /bin/bash scripts/gen-s0.sh "$S0_DIR" || exit 2
  CHECK_OUT="$CHECK_OUT" CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/build-relocate.sh || exit $?
fi

[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run checks/s0-replay.sh first" >&2; exit 2; }
[ -f "$L0" ] || { echo "ENV: $L0 is missing; run checks/s0-replay.sh first" >&2; exit 2; }
[ -f "$PASS" ] && [ -f "$FAIL" ] || { echo "ENV: generated S0 guests are missing; run checks/s0-replay.sh first" >&2; exit 2; }

if [ "$CONTROL" = 1 ]; then
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-guest --content "$FAIL" --expect pass 2>&1)
  RC=$?
  printf '%s\n' "$OUT"
  if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: s0.assertions '; then
    echo "FAIL-REASON: s0.assertions impossible PASS expectation was rejected for the failing guest"
    exit 1
  fi
  echo "FAIL-REASON: s0.assertions impossible PASS expectation was accepted or failed for the wrong reason"
  exit 1
fi

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" smoke --content "$L0" 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -qx 'SMOKE ticks=64 frames=16 events=0 video_frames=16 live_bytes=0'; then
  echo "FAIL-REASON: s0.assertions the retained L0 consumer smoke failed"
  exit 1
fi

for CASE in s0_profile read_report_unsupported_l0; do
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" case "$CASE" --content "$L0" 2>&1)
  RC=$?
  printf '%s\n' "$OUT"
  if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -qx "CASE $CASE ok"; then
    echo "FAIL-REASON: s0.assertions installed contract case $CASE did not pass"
    exit 1
  fi
done

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-guest --content "$PASS" --expect pass 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -Eq '^GUEST-RESULT=PASS version=1 verdict=600d failure_bits=0000 master_clocks=[0-9]+$'; then
  echo "FAIL-REASON: s0.assertions the good guest did not report its actual PASS word"
  exit 1
fi

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-guest --content "$FAIL" --expect fail 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -Eq '^GUEST-RESULT=FAIL version=1 verdict=dead failure_bits=0001 master_clocks=[0-9]+$' ||
   printf '%s\n' "$OUT" | grep -q '^GUEST-RESULT=PASS'; then
  echo "FAIL-REASON: s0.assertions the failing guest did not report its actual FAIL word"
  exit 1
fi

run_s0_case() {
  CASE_NAME=$1
  OTHER_CONTENT=$2
  if [ -n "$OTHER_CONTENT" ]; then
    OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$CASE_NAME" --content "$PASS" --other-content "$OTHER_CONTENT" 2>&1)
  else
    OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$CASE_NAME" --content "$PASS" 2>&1)
  fi
  RC=$?
  printf '%s\n' "$OUT"
  if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -qx "CASE s0-$CASE_NAME ok"; then
    echo "FAIL-REASON: s0.assertions installed S0 contract case $CASE_NAME did not pass"
    exit 1
  fi
}

for CASE_NAME in report-before-load report-size-query report-null-capacity report-undersized report-idempotent copy-immutability allocation-create; do
  run_s0_case "$CASE_NAME" ""
done
run_s0_case refusal-copier "$COPIER"
run_s0_case refusal-nonpow2 "$NONPOW2"
run_s0_case refusal-region-ambiguous "$AMBIG"
run_s0_case allocation-load "$FAIL"
run_s0_case reload-success "$FAIL"

ELAPSED_SECONDS=$((SECONDS - START_SECONDS))
echo "s0-replay: moved-prefix consumer read guest-owned PASS/FAIL and transactional reload reports; L0 smoke remains green elapsed=${ELAPSED_SECONDS}s"
