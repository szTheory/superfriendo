#!/bin/bash
# checks/consumer-ctest.sh - the consumer's CTest suite runs completely (D-10, research flag 6).
# Wrapper around CTest for the relocated consumer build left by checks/build-relocate.sh:
#   1. reconfigure it with -DXKQ_CONTENT=CHECK_OUT/fixtures/diag-l0.bin so the recording tests exist;
#   2. diff the names `ctest -N` lists against the checked-in checks/tests.expected (sorted,
#      no auto-bless); any difference fails with ctest.inventory;
#   3. run ctest with --no-tests=error; a non-zero exit fails with ctest.failed, and any
#      Skipped, Not Run or Disabled line in its output fails with ctest.skipped (CTest exits 0
#      for a skipped test, research Pitfall 4);
#   4. replay every bad recording WITHOUT --expect-refusal and require exit 2 with exactly
#      `REFUSED: recording.ID` and no other output (ctest.refusal-exit): the CTest hook exits 0
#      on a refusal, so the real exit status is asserted here.
# `--expected PATH` overrides the inventory file. `--control` diffs against a temp copy with an
# extra name `recording_refuse_missing_case` and must fail with ctest.inventory.
# Needs CHECK_OUT/consumer-build and CHECK_OUT/fixtures/diag-l0.bin (exit 2 otherwise).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
EXPECTED=checks/tests.expected
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1; shift ;;
    --expected) [ $# -ge 2 ] || { echo "usage: consumer-ctest.sh [--control] [--expected PATH]" >&2; exit 2; }
                EXPECTED=$2; shift 2 ;;
    *) echo "usage: consumer-ctest.sh [--control] [--expected PATH]" >&2; exit 2 ;;
  esac
done

command -v ctest >/dev/null 2>&1 || { echo "ENV: ctest not found; install CMake 3.25 or newer" >&2; exit 2; }
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
DIR="$CHECK_OUT/consumer-build"
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
[ -f "$DIR/CMakeCache.txt" ] || { echo "ENV: $DIR is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }
[ -f "$EXPECTED" ] || { echo "ENV: $EXPECTED is missing" >&2; exit 2; }

W="$CHECK_OUT/consumer-ctest"
mkdir -p "$W" || exit 2
if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-ctest.XXXXXX") || exit 2
  trap 'rm -rf "$D"' EXIT
  { cat "$EXPECTED"; echo recording_refuse_missing_case; } | sort > "$D/expected" || exit 2
  EXPECTED="$D/expected"
fi

if ! cmake -S "$ROOT/consumer" -B "$DIR" -DXKQ_CONTENT="$FIX" > "$W/configure.log" 2>&1; then
  tail -n 15 "$W/configure.log" >&2
  echo "FAIL-REASON: ctest.failed reconfigure failed, log $W/configure.log"
  exit 1
fi
if ! cmake --build "$DIR" > "$W/build.log" 2>&1; then
  tail -n 15 "$W/build.log" >&2
  echo "FAIL-REASON: ctest.failed rebuild failed, log $W/build.log"
  exit 1
fi

ctest --test-dir "$DIR" -N > "$W/list.out" 2>&1
awk '$1 == "Test" && $2 ~ /^#[0-9]+:$/ { print $3 }' "$W/list.out" | sort > "$W/actual.names"
sort "$EXPECTED" > "$W/expected.names"
if ! diff "$W/expected.names" "$W/actual.names" > "$W/inventory.diff"; then
  echo "inventory diff (< expected, > ctest -N):"
  cat "$W/inventory.diff"
  echo "FAIL-REASON: ctest.inventory the CTest names differ from $EXPECTED"
  exit 1
fi

ASAN_OPTIONS=abort_on_error=1 ctest --test-dir "$DIR" --no-tests=error --output-on-failure > "$W/ctest.out" 2>&1
RC=$?
cat "$W/ctest.out"
if [ "$RC" != 0 ]; then
  echo "FAIL-REASON: ctest.failed ctest exited $RC"
  exit 1
fi
if grep -Eq 'Skipped|Not Run|Disabled' "$W/ctest.out"; then
  echo "FAIL-REASON: ctest.skipped ctest output reports a skipped, not-run or disabled test"
  exit 1
fi

# Real exit status of each refusal: 2, one line, exactly the id.
BAD="$DIR/bad"
for f in "$BAD"/*.xkqr; do
  id=$(basename "$f" .xkqr); id=${id%%.*}   # ID.SUFFIX.xkqr is a second case for refusal ID
  ASAN_OPTIONS=abort_on_error=1 "$DIR/xkq-replay" --content "$FIX" --recording "$f" > "$W/refusal.out" 2>&1
  RC=$?
  if [ "$RC" != 2 ] || [ "$(cat "$W/refusal.out")" != "REFUSED: recording.$id" ]; then
    echo "FAIL-REASON: ctest.refusal-exit $id exited $RC with '$(head -n 3 "$W/refusal.out" | tr '\n' '|')'"
    exit 1
  fi
done
echo "consumer-ctest: $(wc -l < "$W/actual.names" | tr -d ' ') tests match $EXPECTED; none skipped; every refusal exits 2"
