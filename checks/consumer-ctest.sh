#!/bin/bash
# checks/consumer-ctest.sh - the consumer's CTest suite runs completely (D-10, research flag 6).
# Wrapper around CTest for the relocated consumer build left by checks/build-relocate.sh:
#   1. in the canonical runner, verify build-relocate configured the same-run L0/S0 fixtures;
#      standalone calls retain their independent configure/build setup;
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
# Needs the current consumer build, L0 content, and S0 PASS/FAIL fixtures (exit 2 otherwise).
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
S0_BASE="$CHECK_OUT/fixtures/s0"
if [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-pass.sfc" ] && \
   [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-fail.sfc" ]; then
  S0_BASE="$CHECK_OUT/fixtures/s0-source/run-a"
fi
S0_CONTENT="$S0_BASE/diag-s0-pass.sfc"
S0_OTHER_CONTENT="$S0_BASE/diag-s0-fail.sfc"
[ -f "$DIR/CMakeCache.txt" ] || { echo "ENV: $DIR is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }
[ -s "$S0_CONTENT" ] && [ -s "$S0_OTHER_CONTENT" ] || { echo "ENV: current S0 PASS/FAIL fixtures are missing under $S0_BASE; run checks/installed-runner.sh --selftest first" >&2; exit 2; }
[ -f "$EXPECTED" ] || { echo "ENV: $EXPECTED is missing" >&2; exit 2; }

W="$CHECK_OUT/consumer-ctest"
mkdir -p "$W" || exit 2
if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ctest.XXXXXX") || exit 2
  trap 'rm -rf "$D"' EXIT
  { cat "$EXPECTED"; echo recording_refuse_missing_case; } | sort > "$D/expected" || exit 2
  EXPECTED="$D/expected"
fi

validate_same_run_producer() {
  local receipt=$1 cache=${2:-$DIR/CMakeCache.txt} actual current_tree
  [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ] && \
    [ -n "${CHECK_BUILD_ID:-}" ] && [ -f "${CHECK_RESULTS:-}" ] && [ -f "$receipt" ] || {
      echo 'FAIL-REASON: ctest.producer missing canonical run identity or relocation receipt'
      return 1
    }
  for row in gen-l0-repro s0-source build-relocate; do
    if ! awk -F'\t' -v run="$CHECK_RUN_ID" -v id="$row" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"; then
      echo "FAIL-REASON: ctest.producer same-run prerequisite $row is not passing"
      return 1
    fi
  done
  [ "$(cat "$receipt" 2>/dev/null)" = "$CHECK_RUN_ID $CHECK_TREE_SHA256" ] || {
    echo 'FAIL-REASON: ctest.producer relocation receipt belongs to another run or tree'
    return 1
  }
  current_tree=$(/bin/bash scripts/tree-hash.sh) || {
    echo 'FAIL-REASON: ctest.producer cannot verify the current source tree'
    return 1
  }
  [ "${current_tree%% *}" = "$CHECK_TREE_SHA256" ] || {
    echo 'FAIL-REASON: ctest.producer source tree changed after the relocation build'
    return 1
  }
  [ -f "$cache" ] || {
    echo 'FAIL-REASON: ctest.producer relocated consumer cache is missing'
    return 1
  }
  cache_matches() {
    local key=$1 expected=$2 count value
    count=$(awk -F= -v prefix="$key:" 'index($1, prefix) == 1 { n++ } END { print n+0 }' "$cache")
    [ "$count" = 1 ] || return 1
    value=$(awk -F= -v prefix="$key:" 'index($1, prefix) == 1 { print substr($0, index($0, "=") + 1); exit }' "$cache")
    [ "$value" = "$expected" ]
  }
  cache_matches SUPERFRIENDO_PREFIX "$CHECK_OUT/prefix-moved" && \
    cache_matches SUPERFRIENDO_BUILD_ID "$CHECK_BUILD_ID" && \
    cache_matches SUPERFRIENDO_CONTENT "$FIX" && \
    cache_matches SUPERFRIENDO_S0_CONTENT "$S0_CONTENT" && \
    cache_matches SUPERFRIENDO_S0_OTHER_CONTENT "$S0_OTHER_CONTENT" || {
      echo 'FAIL-REASON: ctest.producer relocated consumer cache does not bind the expected prefix, build, L0 and S0 inputs'
      return 1
    }
  [ -x "$DIR/superfriendo-contract" ] && [ -x "$DIR/superfriendo-replay" ] && \
    [ -s "$DIR/compile_commands.json" ] && [ -s "$DIR/imported-location.txt" ] || {
      echo 'FAIL-REASON: ctest.producer relocated consumer build outputs are incomplete'
      return 1
    }
  actual=$(cat "$DIR/imported-location.txt" 2>/dev/null)
  case "$actual" in
    "$CHECK_OUT/prefix-moved"/*) ;;
    *) echo 'FAIL-REASON: ctest.producer consumer import no longer resolves under the moved prefix'; return 1 ;;
  esac
}

REUSE_RELOCATED_BUILD=0
if [ -n "${CHECK_RUN_ID:-}" ] || [ -n "${CHECK_TREE_SHA256:-}" ]; then
  if ! validate_same_run_producer "$CHECK_OUT/.superfriendo-relocate-receipt" > "$W/producer.log" 2>&1; then
    cat "$W/producer.log" >&2
    exit 1
  fi
  REUSE_RELOCATED_BUILD=1
  if [ "$CONTROL" = 1 ]; then
    printf '%s %s\n' stale-run "$CHECK_TREE_SHA256" > "$W/stale-relocate-receipt" || exit 2
    if validate_same_run_producer "$W/stale-relocate-receipt" > "$W/stale-producer-control.out" 2>&1; then
      echo 'FAIL-REASON: ctest.producer-control stale relocation receipt was accepted'
      exit 1
    fi
    grep -Fq 'FAIL-REASON: ctest.producer' "$W/stale-producer-control.out" || {
      echo 'FAIL-REASON: ctest.producer-control stale receipt failed for the wrong reason'
      cat "$W/stale-producer-control.out" >&2
      exit 1
    }
    echo 'CONTROL ctest.producer-control rejected a stale relocation receipt'
    awk -F= -v wrong="$W/stale-s0-content.sfc" \
      '$1 == "SUPERFRIENDO_S0_CONTENT:FILEPATH" { print $1 "=" wrong; next } { print }' \
      "$DIR/CMakeCache.txt" > "$W/stale-consumer-cache.txt" || exit 2
    if validate_same_run_producer "$CHECK_OUT/.superfriendo-relocate-receipt" "$W/stale-consumer-cache.txt" \
      > "$W/stale-cache-control.out" 2>&1; then
      echo 'FAIL-REASON: ctest.producer-control stale consumer cache was accepted'
      exit 1
    fi
    grep -Fq 'FAIL-REASON: ctest.producer relocated consumer cache' "$W/stale-cache-control.out" || {
      echo 'FAIL-REASON: ctest.producer-control stale cache failed for the wrong reason'
      cat "$W/stale-cache-control.out" >&2
      exit 1
    }
    echo 'CONTROL ctest.producer-control rejected a consumer cache bound to a different S0 image'
  fi
fi

if [ "$REUSE_RELOCATED_BUILD" = 0 ]; then
  if ! cmake -S "$ROOT/consumer" -B "$DIR" -DSUPERFRIENDO_CONTENT="$FIX" \
      -DSUPERFRIENDO_S0_CONTENT="$S0_CONTENT" -DSUPERFRIENDO_S0_OTHER_CONTENT="$S0_OTHER_CONTENT" > "$W/configure.log" 2>&1; then
    tail -n 15 "$W/configure.log" >&2
    echo "FAIL-REASON: ctest.failed reconfigure failed, log $W/configure.log"
    exit 1
  fi
  if ! cmake --build "$DIR" > "$W/build.log" 2>&1; then
    tail -n 15 "$W/build.log" >&2
    echo "FAIL-REASON: ctest.failed rebuild failed, log $W/build.log"
    exit 1
  fi
else
  echo 'consumer-ctest: reusing verified same-run relocated consumer build'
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

# Applied state-change control: load the distinct generated FAIL image into one already-active
# peer, then require the installed-header observer comparison to reject the real divergence.
ASAN_OPTIONS=abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$DIR/superfriendo-contract" s0-case state-change-control \
  --content "$S0_CONTENT" --other-content "$S0_OTHER_CONTENT" > "$W/state-change-control.out" 2>&1
RC=$?
if [ "$RC" = 0 ] || [ ! -f "$W/state-change-control.out" ] || \
   ! grep -Fq 'FAIL-REASON: s0.assertions state-change-control:' "$W/state-change-control.out"; then
  echo "FAIL-REASON: ctest.state-change-control expected the public S0 peer comparison to reject an applied active-session change (exit $RC)"
  cat "$W/state-change-control.out" >&2
  exit 1
fi
echo 'CONTROL ctest.state-change-control detected the applied active-session divergence'

# Plant an actual CTest skip and pass its output through the same predicate used above. This
# proves the positive inventory cannot silently accept CTest's successful exit for skipped work.
SKIP_DIR="$W/skip-control"
mkdir -p "$SKIP_DIR" || exit 2
printf '%s\n' '#!/bin/sh' 'exit 77' > "$SKIP_DIR/exit-77.sh" || exit 2
chmod +x "$SKIP_DIR/exit-77.sh" || exit 2
printf '%s\n' \
  "add_test(phase04_skip_control /bin/sh \"$SKIP_DIR/exit-77.sh\")" \
  'set_tests_properties(phase04_skip_control PROPERTIES SKIP_RETURN_CODE 77)' > "$SKIP_DIR/CTestTestfile.cmake" || exit 2
ctest --test-dir "$SKIP_DIR" --no-tests=error --output-on-failure > "$W/skip-control.out" 2>&1
RC=$?
if [ "$RC" != 0 ] || ! grep -Eq 'Skipped|Not Run|Disabled' "$W/skip-control.out"; then
  echo "FAIL-REASON: ctest.skip-control the applied return-77 test was not reported as skipped (exit $RC)"
  cat "$W/skip-control.out" >&2
  exit 1
fi
echo 'CONTROL ctest.skip-control detected the applied CTest skip'

# Real exit status of each refusal: 2, one line, exactly the id.
BAD="$DIR/bad"
for f in "$BAD"/*.xkqr; do
  id=$(basename "$f" .xkqr); id=${id%%.*}   # ID.SUFFIX.xkqr is a second case for refusal ID
  ASAN_OPTIONS=abort_on_error=1 "$DIR/superfriendo-replay" --content "$FIX" --recording "$f" > "$W/refusal.out" 2>&1
  RC=$?
  if [ "$RC" != 2 ] || [ "$(cat "$W/refusal.out")" != "REFUSED: recording.$id" ]; then
    echo "FAIL-REASON: ctest.refusal-exit $id exited $RC with '$(head -n 3 "$W/refusal.out" | tr '\n' '|')'"
    exit 1
  fi
done
echo "consumer-ctest: $(wc -l < "$W/actual.names" | tr -d ' ') tests match $EXPECTED; none skipped; state-change and skip controls detected; every refusal exits 2"
