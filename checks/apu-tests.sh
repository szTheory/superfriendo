#!/bin/bash
# checks/apu-tests.sh - white-box tests of the standalone APU units (plan 07-03: boot ROM upload protocol, ports,
# timers, ARAM map, ROM overlay, DSP register passthrough; later plans add S-DSP cases to the same inventory).
# Builds tests/apu/apu_tests.c with c/apu/*.c sanitized (ASan + UBSan) into $CHECK_OUT/apu-tests and runs it. The
# `CASE name` lines must equal checks/apu-tests.expected exactly (a missing, extra, duplicated or renamed case is
# `apu.inventory`); any `FAIL` line or a non-zero exit is `apu.test-failed`.
# Usage: apu-tests.sh [--control]. Exit 0 pass, 1 failure, 2 environment.
#   --control  two planted failures, each caught with its own token (printed first inner reason, exit 1):
#              1. the test source built with -DXKQ_APU_PLANT_FAILURE (one oracle flipped)   -> apu.test-failed
#              2. one case removed from a temp copy of the expected list                     -> apu.inventory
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
D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-apu-tests.XXXXXX") || exit 2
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
  REASON=""
  grep '^CASE ' "$D/out" | sed 's/^CASE //' > "$D/cases"
  if [ "$RC" != 0 ] || grep -q '^FAIL' "$D/out"; then REASON=apu.test-failed; return; fi
  if ! cmp -s "$D/cases" "$2"; then REASON=apu.inventory; fi
}
strip_expected() { awk '/^#/ || NF == 0 { next } { print }' "$EXPECTED" > "$1"; }

BIN=$CHECK_OUT/apu-tests/apu-tests
build "$BIN" || exit 1
strip_expected "$D/expected"

if [ "$CONTROL" = 0 ]; then
  run "$BIN" "$D/expected"
  cat "$D/out"
  case "$REASON" in
    "") echo "apu-tests: $(wc -l < "$D/cases" | tr -d ' ') cases, all as inventoried"; exit 0 ;;
    apu.test-failed) cat "$D/err" >&2; echo "FAIL-REASON: apu.test-failed"; exit 1 ;;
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
  echo "FAIL-REASON: apu.control-misfire $1 expected $2, observed '${REASON:-pass}' rc=$RC"
  exit 1
}
build "$D/planted" -DXKQ_APU_PLANT_FAILURE || exit 1
run "$D/planted" "$D/expected"
want planted-oracle apu.test-failed
awk 'NR == 1 { next } { print }' "$D/expected" > "$D/short"
run "$BIN" "$D/short"
want dropped-case apu.inventory
echo "$FIRST"
exit 1
