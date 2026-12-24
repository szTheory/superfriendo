#!/bin/bash
# checks/core-tests.sh - the white-box core test cases run completely (plan 02-01; D-05, COR-06).
# Builds superfriendo-core-tests sanitized through scripts/lib/coretests.sh, lists its cases, runs every listed
# case on its own with ASAN_OPTIONS=abort_on_error=1 (never detect_leaks), stops at the first failing
# case and passes its `FAIL-REASON: coretest.CASE detail` through, then diffs the sorted executed case
# names against the checked-in checks/core-tests.expected (no auto-bless): a case that silently stops
# running, is not listed, or is added without being inventoried fails with coretest.inventory. Any
# output line matching Skipped, Not Run or Disabled fails with the same token.
# Structural rules over tests/core (run before the build):
#   (a) coretest.core-recompiled   tests/core/CMakeLists.txt or a tests/core source names a c/core .c
#                                  source or includes a core .inc file: the tests must link the shipped
#                                  library, never recompile the core;
#   (b) coretest.unchecked-read    a line of tests/core/*.c calls the bus read outside the body of the
#                                  checked-read helper rd() (from the line carrying its marker to the
#                                  next line that starts with a closing brace) and is not a comment line.
# `--expected PATH` overrides the inventory file. `--control` plants one violation of each structural
# rule in temp copies of tests/core (each must be detected with its token, else coretest.plant-undetected)
# and then diffs the case list against the expected names plus one extra name, which must fail with
# coretest.inventory (exit 1). Exit 0 pass, 1 failure, 2 environment or usage.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
EXPECTED=checks/core-tests.expected
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1; shift ;;
    --expected) [ $# -ge 2 ] || { echo "usage: core-tests.sh [--control] [--expected PATH]" >&2; exit 2; }
                EXPECTED=$2; shift 2 ;;
    *) echo "usage: core-tests.sh [--control] [--expected PATH]" >&2; exit 2 ;;
  esac
done
[ -f "$EXPECTED" ] || { echo "ENV: $EXPECTED is missing" >&2; exit 2; }
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/core-tests"
mkdir -p "$W" || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-coretests.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

if [ "$CONTROL" = 0 ]; then
  # This suite includes guest cases whose original generated images live in CHECK_OUT.
  . "$ROOT/scripts/lib/ensure-s0-fixtures.sh" || exit 2
  . "$ROOT/scripts/lib/ensure-size-fixtures.sh" || exit 2
  . "$ROOT/scripts/lib/ensure-ppu-fixtures.sh" || exit 2
  . "$ROOT/scripts/lib/ensure-dma-fixtures.sh" || exit 2
  . "$ROOT/scripts/lib/ensure-firstframe-fixtures.sh" || exit 2
  . "$ROOT/scripts/lib/ensure-apumix-fixtures.sh" || exit 2
  ensure_s0_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: coretest.s0-fixtures'; exit 2; }
  ensure_cart_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: coretest.cart-fixtures'; exit 2; }
  ensure_size_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: coretest.size-fixtures'; exit 2; }
  ensure_ppu_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: coretest.ppu-fixtures'; exit 2; }
  ensure_dma_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: coretest.dma-fixtures'; exit 2; }
  ensure_firstframe_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: coretest.firstframe-fixtures'; exit 2; }
  ensure_apumix_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: coretest.apumix-fixtures'; exit 2; }
fi

# shellcheck source=../scripts/lib/coretests.sh
. "$ROOT/scripts/lib/coretests.sh" || exit 2

# rule_recompiled DIR: prints FAIL-REASON and returns 1 when the tests would recompile core sources.
rule_recompiled() {
  local dir=$1 hit
  hit=$(grep -nE 'c/core/[A-Za-z0-9_./-]*[.]c([^A-Za-z0-9_]|$)' "$dir"/CMakeLists.txt "$dir"/*.c "$dir"/*.h 2>/dev/null | head -n 1)
  if [ -z "$hit" ]; then
    hit=$(grep -nE '#[[:space:]]*include[[:space:]]*"[^"]*[.]inc"' "$dir"/*.c "$dir"/*.h 2>/dev/null | head -n 1)
  fi
  if [ -n "$hit" ]; then
    echo "FAIL-REASON: coretest.core-recompiled tests/core names a core source or includes a core part: $hit"
    return 1
  fi
  return 0
}

# rule_unchecked DIR: prints FAIL-REASON and returns 1 on a bus read outside the checking helper.
rule_unchecked() {
  local dir=$1 hit
  hit=$(awk '
    FNR == 1 { inrd = 0 }
    /checked-read helper/ { inrd = 1 }
    !inrd && /superfriendo_core_bus_read[(]/ && $0 !~ /^[ \t]*(\/\/|\/\*|\*)/ { print FILENAME ":" FNR; exit }
    inrd && /^}/ { inrd = 0 }
  ' "$dir"/*.c "$dir"/*.h 2>/dev/null | head -n 1)
  if [ -n "$hit" ]; then
    echo "FAIL-REASON: coretest.unchecked-read $hit"
    return 1
  fi
  return 0
}

# inventory_diff ACTUAL_NAMES_FILE EXPECTED_FILE: sorted diff, prints FAIL-REASON on a difference.
inventory_diff() {
  grep -v -e '^#' -e '^[[:space:]]*$' "$2" | sort > "$D/expected.names"
  sort "$1" > "$D/actual.names"
  if ! diff "$D/expected.names" "$D/actual.names" > "$D/inventory.diff"; then
    echo "inventory diff (< expected, > executed):"
    cat "$D/inventory.diff"
    echo "FAIL-REASON: coretest.inventory the case names differ from $EXPECTED"
    return 1
  fi
  return 0
}

if [ "$CONTROL" = 0 ]; then
  rule_recompiled tests/core || exit 1
  rule_unchecked tests/core || exit 1
fi

coretests_build
RC=$?
[ "$RC" = 0 ] || exit "$RC"
BIN=$CORETESTS_BIN

"$BIN" list > "$W/list.out" 2> "$W/list.err" || { cat "$W/list.err"; echo "FAIL-REASON: coretest.list the list subcommand failed"; exit 1; }

if [ "$CONTROL" = 1 ]; then
  cp -R tests/core "$D/plant-a" || exit 2
  chmod -R u+w "$D/plant-a" || exit 2
  printf '%s\n' 'add_executable(superfriendo-plant core_tests.c ${CMAKE_SOURCE_DIR}/c/core/sys.c)' >> "$D/plant-a/CMakeLists.txt"
  rule_recompiled "$D/plant-a" > "$D/plant-a.out"
  if [ $? -eq 0 ] || ! grep -q 'FAIL-REASON: coretest.core-recompiled' "$D/plant-a.out"; then
    echo "FAIL-REASON: coretest.plant-undetected core-recompiled"
    exit 1
  fi
  cp -R tests/core "$D/plant-b" || exit 2
  chmod -R u+w "$D/plant-b" || exit 2
  printf '%s\n' 'static void plant(superfriendo_core_sys *s) { (void)superfriendo_core_bus_read(s, 0u, 1u); }' >> "$D/plant-b/core_tests.c"
  rule_unchecked "$D/plant-b" > "$D/plant-b.out"
  if [ $? -eq 0 ] || ! grep -q 'FAIL-REASON: coretest.unchecked-read' "$D/plant-b.out"; then
    echo "FAIL-REASON: coretest.plant-undetected unchecked-read"
    exit 1
  fi
  { cat "$EXPECTED"; echo bus.control-extra-case; } > "$D/expected.plus" || exit 2
  inventory_diff "$W/list.out" "$D/expected.plus"
  exit $?
fi

: > "$W/executed.names"
N=0
while IFS= read -r name; do
  [ -n "$name" ] || continue
  ASAN_OPTIONS=abort_on_error=1 "$BIN" case "$name" --root "$ROOT" > "$W/case.out" 2>&1
  CRC=$?
  # Forward the case output unchanged, including every RUN record from equivalence cases.
  cat "$W/case.out"
  if [ "$CRC" != 0 ]; then
    grep -q '^FAIL-REASON: ' "$W/case.out" || echo "FAIL-REASON: coretest.crash $name exited $CRC"
    exit 1
  fi
  if grep -Eq 'Skipped|Not Run|Disabled' "$W/case.out"; then
    echo "FAIL-REASON: coretest.inventory case $name output reports a skipped, not-run or disabled case"
    exit 1
  fi
  sed -n 's/^CASE \(.*\) ok$/\1/p' "$W/case.out" >> "$W/executed.names"
  N=$((N + 1))
done < "$W/list.out"

inventory_diff "$W/executed.names" "$EXPECTED" || exit 1
# The white-box run record (D-28): plain key=value lines, no prefix, read into the identity record by
# scripts/lib/identity.sh (core.* keys). Printed once, after every case passed.
"$BIN" record > "$W/record.out" 2> "$W/record.err" || { cat "$W/record.err"; echo "FAIL-REASON: coretest.record the record subcommand failed"; exit 1; }
cat "$W/record.out"
echo "core-tests: $N cases match $EXPECTED; none skipped"
