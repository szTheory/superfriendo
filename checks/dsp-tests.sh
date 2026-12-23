#!/bin/bash
# checks/dsp-tests.sh - sample-level tests of the standalone S-DSP model (plans 07-04, 07-05; APU-03): BRR ranges and
# filters, the interpolation kernel, voice output, ADSR, GAIN, release, ENDX and loops, pitch, pitch modulation, noise,
# echo write, FIR and feedback, master volume and FLG, registers, determinism. Phase 14 source cases are derived
# independently from docs/apu/source-map.md; older model regressions use docs/apu/dsp-model.md. No other emulator
# output is used. Builds c/apu/dsp.c sanitized (ASan + UBSan), checks exact CASE inventory, and classifies failures.
# Usage: dsp-tests.sh [--control]. Exit 0 pass, 1 failure, 2 environment.
#   --control  isolated BRR, envelope, signed-voice and interp-hf assertion plants plus the dropped-case inventory control are checked separately.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: dsp-tests.sh [--control]" >&2; exit 2 ;;
esac
EXPECTED=checks/dsp-tests.expected
for f in "$EXPECTED" tests/apu/dsp_tests.c c/apu/dsp.c; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
mkdir -p "$CHECK_OUT/dsp-tests" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-dsp-tests.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# build OUT [extra flags]: every c/apu/dsp.c is one translation unit of the test binary
build() {
  local out=$1; shift
  clang -std=c17 -Wall -Wextra -Werror -fwrapv -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -Ic/apu "$@" tests/apu/dsp_tests.c c/apu/dsp.c -o "$out" > "$D/build.log" 2>&1 || {
      cat "$D/build.log"; echo "FAIL-REASON: dsp.build the test binary did not compile"; return 1; }
}
# run BIN EXPECTED: output in $D/out; sets RC and reason
run() {
  ASAN_OPTIONS=abort_on_error=1 "$1" > "$D/out" 2> "$D/err"
  RC=$?
  reason=""
  grep '^CASE ' "$D/out" | sed 's/^CASE //' > "$D/cases"
  if [ "$RC" != 0 ] || grep -q '^FAIL' "$D/out"; then reason=dsp.test-failed; return; fi
  if ! cmp -s "$D/cases" "$2"; then reason=dsp.inventory; fi
}
strip_expected() { awk '/^#/ || NF == 0 { next } { print }' "$EXPECTED" > "$1"; }

BIN=$CHECK_OUT/dsp-tests/dsp-tests
build "$BIN" || exit 1
strip_expected "$D/expected"

if [ "$CONTROL" = 0 ]; then
  run "$BIN" "$D/expected"
  cat "$D/out"
  case "$reason" in
    "") echo "dsp-tests: $(wc -l < "$D/cases" | tr -d ' ') cases, all as inventoried"; exit 0 ;;
    dsp.test-failed) cat "$D/err" >&2; echo "FAIL-REASON: dsp.test-failed"; exit 1 ;;
    *) diff "$D/expected" "$D/cases" | head -n 6; echo "FAIL-REASON: $reason a case is missing, extra, duplicated or renamed"; exit 1 ;;
  esac
fi

want() {  # NAME REASON
  if [ "$reason" = "$2" ]; then
    echo "control $1: caught ($2)"
    return 0
  fi
  echo "FAIL-REASON: dsp.control-misfire $1 expected $2, observed '${reason:-pass}' rc=$RC"
  exit 1
}
named_failure_control() {  # NAME CASE EXACT_FAILURE_LINE
  local name=$1 case_name=$2 exact_failure=$3
  if [ "$RC" != 1 ] || [ "$reason" != dsp.test-failed ]; then
    echo "FAIL-REASON: dsp.control-misfire $name expected dsp.test-failed exit 1, observed '${reason:-pass}' rc=$RC"
    exit 1
  fi
  printf '%s\n' "$exact_failure" > "$D/expected-failure"
  grep '^FAIL ' "$D/out" > "$D/failures"
  if ! cmp -s "$D/expected-failure" "$D/failures"; then
    echo "FAIL-REASON: dsp.control-misfire $name assertion did not match its exact expected failure"
    cat "$D/failures"
    exit 1
  fi
  if grep -Eq 'AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:' "$D/err" "$D/out"; then
    echo "FAIL-REASON: dsp.control-misfire $name reported a sanitizer diagnostic"
    exit 1
  fi
  awk -v target="$case_name" '$0 != target { print }' "$D/expected" > "$D/expected-without-case"
  if [ "$(grep -Fxc "$case_name" "$D/expected")" -ne 1 ] || ! cmp -s "$D/expected-without-case" "$D/cases"; then
    echo "FAIL-REASON: dsp.control-misfire $name changed CASE inventory beyond the target case"
    exit 1
  fi
  echo "control $name: caught (dsp.test-failed)"
}
build "$D/brr-planted" -DSUPERFRIENDO_DSP_PLANT_BRR_SOURCE || exit 1
run "$D/brr-planted" "$D/expected"
named_failure_control brr-source-oracle brr-source-range-edges 'FAIL brr-source-range-edges: range 0 low $F: scaled -1/2 uses signed floor (-1 vs 0)'
build "$D/envelope-planted" -DSUPERFRIENDO_DSP_PLANT_ENV_SOURCE || exit 1
run "$D/envelope-planted" "$D/expected"
named_failure_control envelope-source-oracle gain-source-events 'FAIL gain-source-events: bent increase at normalized 3/4 uses model equality branch (1544 vs 1545)'
build "$D/signed-voice-planted" -DSUPERFRIENDO_DSP_PLANT_SIGNED_VOICE || exit 1
run "$D/signed-voice-planted" "$D/expected"
named_failure_control signed-voice-oracle signed-voice-output 'FAIL signed-voice-output: negative OUTX byte (255 vs 254)'
build "$D/interp-hf-planted" -DSUPERFRIENDO_DSP_PLANT_INTERP_HF || exit 1
run "$D/interp-hf-planted" "$D/expected"
named_failure_control interp-hf-oracle interp-hf-response 'FAIL interp-hf-response: k=8 magnitude (21840 vs 21841)'
awk 'NR == 1 { next } { print }' "$D/expected" > "$D/short"
run "$BIN" "$D/short"
want dropped-case dsp.inventory
reason=dsp.test-failed
echo "FAIL-REASON: $reason"
exit 1
