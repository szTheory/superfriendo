#!/bin/bash
# consumer/tests/observe-shape.sh TOOL S0_CONTENT L0_CONTENT
# Pins the superfriendo-observe record contract (Phase 69; OBS-01): the accepted run prints exactly one
# tab-separated six-key line in the locked order with a valid category and a decimal-or-none ordinal, the
# refused L0 load prints no record and exits non-zero, and neither stream ever carries the content path or
# a 64-hex digest. This is the required-lane CTest observe_record_shape; checks/tests.expected lists it.
set -u
LC_ALL=C; export LC_ALL
[ $# -eq 3 ] || { echo "usage: observe-shape.sh TOOL S0_CONTENT L0_CONTENT" >&2; exit 2; }
TOOL=$1
S0_CONTENT=$2
L0_CONTENT=$3
[ -x "$TOOL" ] || { echo "observe-shape.sh: $TOOL not executable" >&2; exit 2; }
[ -f "$S0_CONTENT" ] || { echo "observe-shape.sh: $S0_CONTENT not found" >&2; exit 2; }
[ -f "$L0_CONTENT" ] || { echo "observe-shape.sh: $L0_CONTENT not found" >&2; exit 2; }

OUT=$(mktemp "${TMPDIR:-/tmp}/observe-out.XXXXXX") || exit 2
ERR=$(mktemp "${TMPDIR:-/tmp}/observe-err.XXXXXX") || exit 2
trap 'rm -f "$OUT" "$ERR"' EXIT

fail() { echo "FAIL-REASON: observe.shape $1"; exit 1; }

# Privacy: neither stream may name the content path or carry a 64-hex digest.
check_privacy() {  # check_privacy CONTENT_PATH LABEL
  if grep -Fq -- "$1" "$OUT" "$ERR"; then fail "$2 output contains the content path"; fi
  if grep -Eq '[0-9a-fA-F]{64}' "$OUT" "$ERR"; then fail "$2 output contains a 64-hex digest"; fi
}

field_value() {  # field_value KEY -> prints the value of KEY= in the single record line
  awk -F'\t' -v key="$1" '{
    for (i = 1; i <= NF; i++) {
      if (index($i, key "=") == 1) { print substr($i, length(key) + 2); exit }
    }
  }' "$OUT"
}

"$TOOL" --content "$S0_CONTENT" --frames 3 > "$OUT" 2> "$ERR"
RC=$?
[ "$RC" = 0 ] || fail "accepted run exited $RC"
check_privacy "$S0_CONTENT" "accepted"

LINES=$(wc -l < "$OUT" | tr -d ' ')
[ "$LINES" = 1 ] || fail "expected exactly one stdout line, got $LINES"

EXPECT_KEYS='frames_observed first_visible_frame distinct_nonbackdrop_at_first backdrop_at_first halt_at_end category'
ACTUAL_KEYS=$(awk -F'\t' '{
  for (i = 1; i <= NF; i++) { split($i, kv, "="); printf "%s%s", (i > 1 ? " " : ""), kv[1] }
}' "$OUT")
[ "$ACTUAL_KEYS" = "$EXPECT_KEYS" ] || fail "keys are '$ACTUAL_KEYS', expected '$EXPECT_KEYS'"

CATEGORY=$(field_value category)
case "$CATEGORY" in
  fault|advancing|halted|spinning) ;;
  *) fail "category '$CATEGORY' is not one of fault, advancing, halted, spinning" ;;
esac

FVF=$(field_value first_visible_frame)
case "$FVF" in
  none) ;;
  '') fail "first_visible_frame is empty" ;;
  *[!0-9]*) fail "first_visible_frame '$FVF' is neither none nor decimal digits" ;;
esac

# Pin the actual observation, not just its shape: a regression that stops the advance loop would
# print frames_observed=0 ... category=spinning and still satisfy every shape check above.
[ "$(field_value frames_observed)" = 3 ] || fail "frames_observed is not 3"
[ "$FVF" = 0 ] || fail "first_visible_frame is '$FVF', expected 0"
[ "$(field_value distinct_nonbackdrop_at_first)" = 1 ] || fail "distinct_nonbackdrop_at_first is not 1"
[ "$(field_value backdrop_at_first)" = 0x0000 ] || fail "backdrop_at_first is not 0x0000"
[ "$CATEGORY" = advancing ] || fail "category is '$CATEGORY', expected advancing"

# A refused load prints no record, exits 1 (the documented refused-load exit) and names the refusal
# on stderr; requiring the exact exit rejects a crash or a usage exit that would also be non-zero.
"$TOOL" --content "$L0_CONTENT" --frames 3 > "$OUT" 2> "$ERR"
RC=$?
[ "$RC" = 1 ] || fail "refused L0 load exited $RC, expected 1"
[ ! -s "$OUT" ] || fail "refused L0 load printed a record"
grep -q 'load refused' "$ERR" || fail "refused L0 load did not report the refusal on stderr"
check_privacy "$L0_CONTENT" "refused"

echo "OBSERVE-SHAPE ok"
