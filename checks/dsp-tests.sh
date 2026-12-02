#!/bin/bash
# checks/dsp-tests.sh - sample-level tests of the standalone S-DSP model (plans 07-04, 07-05; APU-03): BRR ranges and
# filters, the interpolation kernel, voice output, ADSR, GAIN, release, ENDX and loops, pitch, pitch modulation, noise,
# echo write, FIR and feedback, master volume and FLG, registers, determinism. Every oracle is hand-derived in
# tests/apu/dsp_tests.c from docs/apu/dsp-model.md; no output of another emulator is used. Builds the test with
# c/apu/dsp.c sanitized (ASan + UBSan); the `CASE name` lines must equal checks/dsp-tests.expected (`dsp.inventory`),
# any `FAIL` line or non-zero exit is `dsp.test-failed`.
# Usage: dsp-tests.sh [--control]. Exit 0 pass, 1 failure, 2 environment.
#   --control  two planted failures, each caught with its own token (first printed, exit 1):
#              1. the test built with -DXKQ_DSP_PLANT_FAILURE (one oracle flipped)   -> dsp.test-failed
#              2. one case removed from a temp copy of the expected list              -> dsp.inventory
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
D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-dsp-tests.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# build OUT [extra flags]: every c/apu/dsp.c is one translation unit of the test binary
build() {
  local out=$1; shift
  clang -std=c17 -Wall -Wextra -Werror -fwrapv -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -Ic/apu "$@" tests/apu/dsp_tests.c c/apu/dsp.c -o "$out" > "$D/build.log" 2>&1 || {
      cat "$D/build.log"; echo "FAIL-REASON: dsp.build the test binary did not compile"; return 1; }
}
# run BIN EXPECTED: output in $D/out; sets RC and REASON
run() {
  ASAN_OPTIONS=abort_on_error=1 "$1" > "$D/out" 2> "$D/err"
  RC=$?
  REASON=""
  grep '^CASE ' "$D/out" | sed 's/^CASE //' > "$D/cases"
  if [ "$RC" != 0 ] || grep -q '^FAIL' "$D/out"; then REASON=dsp.test-failed; return; fi
  if ! cmp -s "$D/cases" "$2"; then REASON=dsp.inventory; fi
}
strip_expected() { awk '/^#/ || NF == 0 { next } { print }' "$EXPECTED" > "$1"; }

BIN=$CHECK_OUT/dsp-tests/dsp-tests
build "$BIN" || exit 1
strip_expected "$D/expected"

if [ "$CONTROL" = 0 ]; then
  run "$BIN" "$D/expected"
  cat "$D/out"
  case "$REASON" in
    "") echo "dsp-tests: $(wc -l < "$D/cases" | tr -d ' ') cases, all as inventoried"; exit 0 ;;
    dsp.test-failed) cat "$D/err" >&2; echo "FAIL-REASON: dsp.test-failed"; exit 1 ;;
    *) diff "$D/expected" "$D/cases" | head -n 6; echo "FAIL-REASON: $REASON a case is missing, extra, duplicated or renamed"; exit 1 ;;
  esac
fi

FIRST=""
want() {  # NAME TOKEN
  if [ "$REASON" = "$2" ]; then
    [ -n "$FIRST" ] || FIRST="FAIL-REASON: $2"
    echo "control $1: caught ($2)"
    return 0
  fi
  echo "FAIL-REASON: dsp.control-misfire $1 expected $2, observed '${REASON:-pass}' rc=$RC"
  exit 1
}
build "$D/planted" -DXKQ_DSP_PLANT_FAILURE || exit 1
run "$D/planted" "$D/expected"
want planted-oracle dsp.test-failed
awk 'NR == 1 { next } { print }' "$D/expected" > "$D/short"
run "$BIN" "$D/short"
want dropped-case dsp.inventory
echo "$FIRST"
exit 1
