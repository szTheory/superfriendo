#!/bin/bash
# checks/power-on-golden.sh - the power-on streams of policy poweron-v1 equal the pinned golden file (plan 02-02; D-29,
# COR-04). For every distinct seed in fixtures/seed/golden-v1.tsv it runs the sanitized `superfriendo-core-tests power-dump
# --seed S`, requires `power_on_policy=poweron-v1`, and compares every golden row (seed, field, value) with the
# printed `field=value` line. The golden values were derived outside the core and outside the test code (a scratch
# implementation of docs/power-on.md section Formulas, see the file's header); the core-tests case
# power.ref-crosscheck cross-checks every byte against tests/core/poweron_ref.c.
# The first difference prints `FAIL-REASON: poweron.stream-changed seed=S field=F expected=E got=G` and exits 1.
# `--control` copies the golden file into a mktemp -d, changes the first hex digit of the first data row's value
# (0 becomes 1, anything else becomes 0), refuses an unchanged copy, runs the same comparison against the copy and
# must print `FAIL-REASON: poweron.stream-changed` and exit 1 (this script exits 1 with that line).
# Exit 0 pass, 1 failure, 2 environment or usage.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: power-on-golden.sh [--control]" >&2; exit 2 ;;
esac

GOLDEN=fixtures/seed/golden-v1.tsv
[ -f "$GOLDEN" ] || { echo "ENV: $GOLDEN is missing" >&2; exit 2; }
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-poweron.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# shellcheck source=../scripts/lib/coretests.sh
. "$ROOT/scripts/lib/coretests.sh" || exit 2
coretests_build
RC=$?
[ "$RC" = 0 ] || exit "$RC"
BIN=$CORETESTS_BIN

if [ "$CONTROL" = 1 ]; then
  # change the first hex digit of the value of the first data row: 0 becomes 1, anything else becomes 0
  awk -F'\t' 'BEGIN { OFS = "\t"; done = 0 }
       !done && $0 !~ /^#/ && NF == 3 && $1 != "seed" {
         c = substr($3, 1, 1); n = (c == "0") ? "1" : "0"
         $3 = n substr($3, 2); done = 1
       }
       { print }' "$GOLDEN" > "$D/golden" || exit 2
  if cmp -s "$GOLDEN" "$D/golden"; then
    echo "FAIL-REASON: poweron.control-unchanged the control copy equals the golden file"
    exit 1
  fi
  GOLDEN=$D/golden
fi

# the distinct seeds, in file order
awk -F'\t' '$0 !~ /^#/ && NF == 3 && $1 != "seed" && !($1 in seen) { seen[$1] = 1; print $1 }' "$GOLDEN" > "$D/seeds" || exit 2
[ -s "$D/seeds" ] || { echo "FAIL-REASON: poweron.golden-empty $GOLDEN has no data rows"; exit 1; }

NROWS=0
while IFS= read -r seed; do
  ASAN_OPTIONS=abort_on_error=1 "$BIN" power-dump --seed "$seed" > "$D/dump.$seed" 2> "$D/dump.err"
  if [ $? -ne 0 ]; then
    cat "$D/dump.err"
    echo "FAIL-REASON: poweron.dump power-dump --seed $seed failed"
    exit 1
  fi
  grep -qx 'power_on_policy=poweron-v1' "$D/dump.$seed" || {
    echo "FAIL-REASON: poweron.policy power-dump --seed $seed did not print power_on_policy=poweron-v1"
    exit 1
  }
  grep -qx "seed=$seed" "$D/dump.$seed" || {
    echo "FAIL-REASON: poweron.policy power-dump --seed $seed did not echo the seed"
    exit 1
  }
  # compare every golden row of this seed with the dump; stop at the first difference
  awk -F'\t' -v seed="$seed" '
    FILENAME == dumpfile {
      i = index($0, "="); if (i > 0) got[substr($0, 1, i - 1)] = substr($0, i + 1)
      next
    }
    $0 ~ /^#/ || NF != 3 || $1 == "seed" || $1 != seed { next }
    {
      f = $2; e = $3; n++
      if (!(f in got)) { printf "FAIL-REASON: poweron.stream-changed seed=%s field=%s expected=%s got=<missing>\n", seed, f, e; bad = 1; exit }
      if (got[f] != e) { printf "FAIL-REASON: poweron.stream-changed seed=%s field=%s expected=%s got=%s\n", seed, f, e, got[f]; bad = 1; exit }
    }
    END { if (!bad) print "ROWS " n + 0; exit bad ? 1 : 0 }
  ' dumpfile="$D/dump.$seed" "$D/dump.$seed" "$GOLDEN" > "$D/cmp.out"
  CRC=$?
  if [ "$CRC" -ne 0 ]; then
    grep '^FAIL-REASON: ' "$D/cmp.out" | head -n 1
    exit 1
  fi
  N=$(sed -n 's/^ROWS //p' "$D/cmp.out")
  NROWS=$((NROWS + N))
done < "$D/seeds"

echo "power-on-golden: $NROWS golden rows equal the poweron-v1 streams of the core"
