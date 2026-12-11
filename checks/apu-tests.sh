#!/bin/bash
# checks/apu-tests.sh - white-box tests of the standalone APU units (plan 07-03: boot ROM upload protocol, ports,
# timers, ARAM map, ROM overlay, DSP register passthrough; later plans add S-DSP cases to the same inventory).
# Builds tests/apu/apu_tests.c with c/apu/*.c sanitized (ASan + UBSan) into $CHECK_OUT/apu-tests and runs it. The
# `CASE name` lines must equal checks/apu-tests.expected exactly (a missing, extra, duplicated or renamed case is
# `apu.inventory`); any `FAIL` line or a non-zero exit is `apu.test-failed`.
# Usage: apu-tests.sh [--control]. Exit 0 pass, 1 failure, 2 environment.
#   --control  isolated timer and DSP-register assertion failures plus an inventory removal; aggregate reason is
#              apu.test-failed only when every control is recognized (exit 1).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: apu-tests.sh [--control]" >&2; exit 2 ;;
esac
EXPECTED=checks/apu-tests.expected
for f in "$EXPECTED" tests/apu/apu_tests.c c/apu/spc700.c; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
mkdir -p "$CHECK_OUT/apu-tests" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-apu-tests.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# build OUT [extra flags]: every c/apu/*.c is one translation unit of the test binary
build() {
  local out=$1; shift
  clang -std=c17 -Wall -Wextra -Werror -fwrapv -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -Ic/apu "$@" tests/apu/apu_tests.c c/apu/*.c -o "$out" > "$D/build.log" 2>&1 || {
      cat "$D/build.log"; echo "FAIL-REASON: apu.build the test binary did not compile"; return 1; }
}
# run BIN EXPECTED: output in $D/out; sets RC and REASON
run() {
  ASAN_OPTIONS=abort_on_error=1 "$1" > "$D/out" 2> "$D/err"
  RC=$?
  reason=""
  grep '^CASE ' "$D/out" | sed 's/^CASE //' > "$D/cases"
  if [ "$RC" != 0 ] || grep -q '^FAIL' "$D/out"; then reason=apu.test-failed; return; fi
  if ! cmp -s "$D/cases" "$2"; then reason=apu.inventory; fi
}
strip_expected() { awk '/^#/ || NF == 0 { next } { print }' "$EXPECTED" > "$1"; }

BIN=$CHECK_OUT/apu-tests/apu-tests
build "$BIN" || exit 1
strip_expected "$D/expected"

if [ "$CONTROL" = 0 ]; then
  run "$BIN" "$D/expected"
  cat "$D/out"
  case "$reason" in
    "") echo "apu-tests: $(wc -l < "$D/cases" | tr -d ' ') cases, all as inventoried"; exit 0 ;;
    apu.test-failed) cat "$D/err" >&2; echo "FAIL-REASON: apu.test-failed"; exit 1 ;;
    *) diff "$D/expected" "$D/cases" | head -n 6; echo "FAIL-REASON: $reason a case is missing, extra, duplicated or renamed"; exit 1 ;;
  esac
fi

control_misfire() {
  echo "FAIL-REASON: apu.control-misfire $*"
  exit 1
}
expect_reason() {
  local name=$1 expected_reason=$2
  [ "$reason" = "$expected_reason" ] || control_misfire "$name expected $expected_reason, observed ${reason:-pass} rc=$RC"
  echo "control $name: caught ($expected_reason)"
}
expect_plant() {  # name binary expected-case exact-diagnostic
  local name=$1 binary=$2 expected_case=$3 expected_diagnostic=$4
  run "$binary" "$D/expected"
  [ "$RC" = 1 ] || control_misfire "$name expected exit 1, observed $RC"
  [ "$reason" = apu.test-failed ] || control_misfire "$name expected apu.test-failed, observed ${reason:-pass}"
  printf '%s\n' "$expected_diagnostic" > "$D/expected-failures"
  grep '^FAIL ' "$D/out" > "$D/failures"
  cmp -s "$D/expected-failures" "$D/failures" || control_misfire "$name emitted unexpected assertion failures"
  if grep -Eq 'AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:' "$D/err"; then
    control_misfire "$name emitted a sanitizer diagnostic"
  fi
  awk -v missing="$expected_case" '/^#/ || NF == 0 { next } $0 != missing { print }' "$D/expected" > "$D/expected-minus-case"
  cmp -s "$D/cases" "$D/expected-minus-case" || control_misfire "$name changed the inventory by more than its failing case"
  echo "control $name: caught (apu.test-failed)"
}
if ! build "$D/planted-timer" -DSUPERFRIENDO_APU_PLANT_FAILURE > "$D/timer-build-control.log" 2>&1; then
  cat "$D/timer-build-control.log" >&2
  control_misfire timer-plant-build
fi
expect_plant timer-oracle "$D/planted-timer" timers 'FAIL timers: planted wrong oracle (1 vs 2)'
if ! build "$D/planted-register" -DSUPERFRIENDO_APU_PLANT_DSP_REGISTER_FAILURE > "$D/register-build-control.log" 2>&1; then
  cat "$D/register-build-control.log" >&2
  control_misfire dsp-register-plant-build
fi
expect_plant dsp-register-oracle "$D/planted-register" dsp-source-register-access 'FAIL dsp-source-register-access: reselected $00 reads $20 (32 vs 33)'
awk 'NR == 1 { next } { print }' "$D/expected" > "$D/short"
run "$BIN" "$D/short"
expect_reason dropped-case apu.inventory
echo "FAIL-REASON: apu.test-failed"
exit 1
