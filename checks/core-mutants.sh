#!/bin/bash
# checks/core-mutants.sh - the core contract tests must fail when the core is deliberately broken (plan 02-15; D-25,
# COR-06, CPU-03 primitive). Every row of checks/mutants.tsv except `none` is applied exactly once to a temp copy of
# c/core and tests/core (never to the tree), the copy is rebuilt unsanitized at -O0 (the core object with the purity
# flags of scripts/lib/purity.sh, the hosted xkq-core-tests binary from every tests/core/*.c except the vector-runner
# files cpu_vectors.c and vecjson.c, so cases added by later plans are picked up without editing this script), and
# every listed case is run on its own. The failing case names must be non-empty and equal to the hand-derived
# `core=` set of the row.
#   MUTANT ID detected failing=A,B        the observed failing set equals the declared set
#   MUTANT ID survived                    no case failed:                 FAIL-REASON: mutants.survived
#   MUTANT ID mismatch declared=.. observed=..   a different set failed: FAIL-REASON: mutants.mismatch
#   a row whose old text is not found exactly once, that changes nothing, or whose copy does not build:
#                                                                         FAIL-REASON: mutants.not-applied
# Mutants are built and run concurrently (bounded job count min(4, hw.ncpu), each in its own temp root); their
# results are printed afterwards in checks/mutants.tsv order, so the output is deterministic.
# `--control` runs only the `none` row (it changes a comment) as if a detection was required: it must print
# `MUTANT none survived` and `FAIL-REASON: mutants.survived` and exit 1.
# Exit 0 pass, 1 failure, 2 environment or usage (`ENV:` when clang is missing).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

CONTROL=0
TABLE=checks/mutants.tsv
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: core-mutants.sh [--control]" >&2; exit 2 ;;
esac
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
[ -f "$TABLE" ] || { echo "ENV: $TABLE is missing" >&2; exit 2; }
RD=$(clang -print-resource-dir 2>/dev/null) || { echo "ENV: clang -print-resource-dir failed" >&2; exit 2; }
JOBS=$(sysctl -n hw.ncpu 2>/dev/null)
case "$JOBS" in ''|*[!0-9]*) JOBS=1 ;; esac
[ "$JOBS" -gt 4 ] && JOBS=4
[ "$JOBS" -lt 1 ] && JOBS=1

T=$(mktemp -d "${TMPDIR:-/tmp}/xkq-mutants.XXXXXX") || exit 2
trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/res" || exit 2

# count_occurrences FILE OLD: number of occurrences of the exact single-line text OLD in FILE.
count_occurrences() {
  OLD_TEXT=$2 awk 'BEGIN { old = ENVIRON["OLD_TEXT"]; n = 0 }
    { s = $0; while ((i = index(s, old)) > 0) { n++; s = substr(s, i + length(old)) } }
    END { print n }' "$1"
}

# substitute FILE OLD NEW OUT: copy FILE to OUT with the one occurrence of OLD replaced by NEW.
substitute() {
  OLD_TEXT=$2 NEW_TEXT=$3 awk 'BEGIN { old = ENVIRON["OLD_TEXT"]; new = ENVIRON["NEW_TEXT"] }
    { i = index($0, old); if (i > 0) print substr($0, 1, i - 1) new substr($0, i + length(old)); else print $0 }' "$1" > "$4"
}

# run_mutant IDX ID FILE OLD NEW EXPECT: one mutant in its own temp root; writes res/IDX.out and res/IDX.rc
# (rc 0 detected, 1 survived, 2 mismatch, 3 not applied).
run_mutant() {
  local idx=$1 id=$2 file=$3 old=$4 new=$5 expect=$6
  local w="$T/m$idx" out="$T/res/$idx.out" n declared="" spec suite cases observed="" name bin
  mkdir -p "$w/c" "$w/tests" "$w/consumer" "$w/fixtures" "$w/docs/cpu" || { echo "ENV: cannot create $w" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
  cp -R "$ROOT/c/core" "$w/c/core" && cp -R "$ROOT/tests/core" "$w/tests/core" && cp -R "$ROOT/tests/bus" "$w/tests/bus" &&
    cp "$ROOT/consumer/sha256.c" "$ROOT/consumer/sha256.h" "$w/consumer/" && cp "$ROOT/fixtures/sha256.vectors" "$w/fixtures/" &&
    cp "$ROOT/docs/cpu/opcodes.tsv" "$w/docs/cpu/" ||
    { echo "ENV: cannot copy the sources into $w" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
  if [ ! -f "$w/$file" ]; then
    echo "FAIL-REASON: mutants.not-applied $id file $file is not in the copy" > "$out"; echo 3 > "$T/res/$idx.rc"; return
  fi
  n=$(count_occurrences "$w/$file" "$old")
  if [ "$n" != 1 ]; then
    echo "FAIL-REASON: mutants.not-applied $id found $n" > "$out"; echo 3 > "$T/res/$idx.rc"; return
  fi
  substitute "$w/$file" "$old" "$new" "$w/$file.new"
  if cmp -s "$w/$file" "$w/$file.new"; then
    echo "FAIL-REASON: mutants.not-applied $id changed nothing" > "$out"; echo 3 > "$T/res/$idx.rc"; return
  fi
  mv "$w/$file.new" "$w/$file" || { echo "ENV: mv failed" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
  # the declared set: only the suite `core` exists so far (later plans add mini and sample)
  for spec in $(printf '%s' "$expect" | tr ';' ' '); do
    suite=${spec%%=*}
    case "$suite" in
      core) declared=${spec#*=} ;;
      *) echo "FAIL-REASON: mutants.not-applied $id unknown suite $suite" > "$out"; echo 3 > "$T/res/$idx.rc"; return ;;
    esac
  done
  [ "$declared" = "-" ] && declared=""
  # the core object: the purity flags at -O0; the tests: hosted, every tests/core/*.c except the vector runner
  if ! clang -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem "$RD/include" -fno-stack-protector \
       -mgeneral-regs-only -fwrapv -O0 -Wall -Wextra -c "$w/c/core/sys.c" -o "$w/core.o" > "$w/core.log" 2>&1; then
    { echo "FAIL-REASON: mutants.not-applied $id the mutated core did not compile, log $w/core.log"; sed 's/^/  | /' "$w/core.log" | head -n 8; } > "$out"
    echo 3 > "$T/res/$idx.rc"; return
  fi
  local srcs=""
  for name in "$w"/tests/core/*.c; do
    case "$(basename "$name")" in cpu_vectors.c|vecjson.c) continue ;; esac
    srcs="$srcs $name"
  done
  bin="$w/xkq-core-tests"
  # shellcheck disable=SC2086
  if ! clang -std=c17 -O0 -fwrapv -I"$w/c/core" -I"$w/consumer" $srcs "$w/consumer/sha256.c" "$w/core.o" -o "$bin" > "$w/tests.log" 2>&1; then
    { echo "FAIL-REASON: mutants.not-applied $id the mutated test binary did not build, log $w/tests.log"; sed 's/^/  | /' "$w/tests.log" | head -n 8; } > "$out"
    echo 3 > "$T/res/$idx.rc"; return
  fi
  cases=$("$bin" list) || { echo "FAIL-REASON: mutants.not-applied $id the list subcommand failed" > "$out"; echo 3 > "$T/res/$idx.rc"; return; }
  for name in $cases; do
    "$bin" case "$name" --root "$w" > "$w/case.out" 2>&1 || observed="$observed $name"
  done
  observed=$(printf '%s\n' $observed | sort | tr '\n' ',' | sed 's/,$//')
  declared=$(printf '%s\n' $(printf '%s' "$declared" | tr ',' ' ') | sort | tr '\n' ',' | sed 's/,$//')
  if [ -z "$observed" ]; then
    echo "MUTANT $id survived" > "$out"; echo 1 > "$T/res/$idx.rc"
  elif [ "$observed" = "$declared" ]; then
    echo "MUTANT $id detected failing=$observed" > "$out"; echo 0 > "$T/res/$idx.rc"
  else
    echo "MUTANT $id mismatch declared=${declared:--} observed=$observed" > "$out"; echo 2 > "$T/res/$idx.rc"
  fi
}

# Read the table, start the mutants with a bounded job count.
IDX=0
while IFS="$(printf '\t')" read -r id file old new expect; do
  case "$id" in ''|'#'*|id) continue ;; esac
  if [ "$CONTROL" = 1 ]; then
    [ "$id" = none ] || continue
  else
    [ "$id" != none ] || continue
  fi
  IDX=$((IDX + 1))
  while [ "$(jobs -r | wc -l | tr -d ' ')" -ge "$JOBS" ]; do sleep 0.2; done
  run_mutant "$IDX" "$id" "$file" "$old" "$new" "$expect" &
done < "$TABLE"
wait
if [ "$IDX" = 0 ]; then
  echo "FAIL-REASON: mutants.not-applied $TABLE has no mutant rows to run"
  exit 1
fi

NOTAPPLIED=0; SURVIVED=0; MISMATCH=0
i=1
while [ "$i" -le "$IDX" ]; do
  cat "$T/res/$i.out"
  case "$(cat "$T/res/$i.rc" 2>/dev/null)" in
    0) ;;
    1) SURVIVED=$((SURVIVED + 1)) ;;
    2) MISMATCH=$((MISMATCH + 1)) ;;
    *) NOTAPPLIED=$((NOTAPPLIED + 1)) ;;
  esac
  i=$((i + 1))
done

if [ "$NOTAPPLIED" != 0 ]; then
  echo "FAIL-REASON: mutants.not-applied $NOTAPPLIED mutant(s) could not be applied, rebuilt or run"
  exit 1
fi
if [ "$SURVIVED" != 0 ]; then
  echo "FAIL-REASON: mutants.survived $SURVIVED mutant(s) were not detected by any core test case"
  exit 1
fi
if [ "$MISMATCH" != 0 ]; then
  echo "FAIL-REASON: mutants.mismatch $MISMATCH mutant(s) were caught by a different set of cases than declared"
  exit 1
fi
echo "core-mutants: $IDX mutant(s) each detected by exactly its declared cases"
