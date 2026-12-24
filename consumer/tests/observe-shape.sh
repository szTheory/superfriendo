#!/bin/bash
# consumer/tests/observe-shape.sh TOOL S0_CONTENT L0_CONTENT
# Pins the superfriendo-observe record contract (Phase 69; OBS-01): the accepted run prints exactly one
# tab-separated six-key line in the locked order with a valid category and a decimal-or-none ordinal, the
# refused L0 load prints no record and exits non-zero, and neither stream ever carries the content path or
# a 64-hex digest. It also pins the Phase 73 sampled pc/pbr mode (STALL-01): a lazy frame/pc/pbr/halt
# header then one row per completed frame whose 0-based ordinal is a multiple of --sample-pc N, the
# unchanged record last, usage refusals, and a refused load that still prints nothing. This is the
# required-lane CTest observe_record_shape; checks/tests.expected lists it.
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
OUT2=$(mktemp "${TMPDIR:-/tmp}/observe-out2.XXXXXX") || exit 2
trap 'rm -f "$OUT" "$ERR" "$OUT2"' EXIT

fail() { echo "FAIL-REASON: observe.shape $1"; exit 1; }

# Privacy: no scanned stream may name the content path or carry a 64-hex digest. Scans the given files,
# or "$OUT" "$ERR" when none are passed, so the default-run and refused-load calls stay unchanged.
check_privacy() {  # check_privacy CONTENT_PATH LABEL [FILE...]
  local path=$1 label=$2
  shift 2
  if [ $# -eq 0 ]; then set -- "$OUT" "$ERR"; fi
  if grep -Fq -- "$path" "$@"; then fail "$label output contains the content path"; fi
  if grep -Eq '[0-9a-fA-F]{64}' "$@"; then fail "$label output contains a 64-hex digest"; fi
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

# Sampled pc/pbr/halt mode (Phase 73; STALL-01). One run at N=1 must print the lazy header, one row per
# completed frame ordinal 0..2 and the unchanged record last; a cadence of 2 must pick ordinals 0,2,4.
DEFAULT_RECORD=$(cat "$OUT")
# The separator is a real tab, not the two characters `\t`: GNU grep's ERE treats `\t` as a literal
# `t`, so a `\t`-built pattern rejects every valid row on Linux while BSD grep tolerates it.
TAB=$(printf '\t')
SAMPLE_ROW_RE="^[0-9]+${TAB}0x[0-9a-f]{4}${TAB}0x[0-9a-f]{2}${TAB}[012]\$"

"$TOOL" --content "$S0_CONTENT" --frames 3 --sample-pc 1 > "$OUT2" 2> "$ERR"
RC=$?
[ "$RC" = 0 ] || fail "sampled run exited $RC"
SLINES=$(wc -l < "$OUT2" | tr -d ' ')
[ "$SLINES" = 5 ] || fail "sampled --sample-pc 1 expected five stdout lines, got $SLINES"
[ "$(sed -n '1p' "$OUT2")" = "$(printf 'frame\tpc\tpbr\thalt')" ] || fail "sampled header is not frame<TAB>pc<TAB>pbr<TAB>halt"
if sed -n '2,4p' "$OUT2" | grep -Eqv "$SAMPLE_ROW_RE"; then fail "a sampled row does not match ordinal<TAB>0xhhhh<TAB>0xhh<TAB>0|1|2"; fi
[ "$(sed -n '2p' "$OUT2" | cut -f1)" = 0 ] || fail "first sampled ordinal is not 0"
[ "$(sed -n '3p' "$OUT2" | cut -f1)" = 1 ] || fail "second sampled ordinal is not 1"
[ "$(sed -n '4p' "$OUT2" | cut -f1)" = 2 ] || fail "third sampled ordinal is not 2"
[ "$(sed -n '5p' "$OUT2")" = "$DEFAULT_RECORD" ] || fail "the six-key record is not the last line or differs from the default run"
check_privacy "$S0_CONTENT" "sampled" "$OUT2" "$ERR"

"$TOOL" --content "$S0_CONTENT" --frames 5 --sample-pc 2 > "$OUT2" 2> "$ERR"
RC=$?
[ "$RC" = 0 ] || fail "sampled --sample-pc 2 run exited $RC"
SLINES=$(wc -l < "$OUT2" | tr -d ' ')
[ "$SLINES" = 5 ] || fail "sampled --sample-pc 2 expected five stdout lines, got $SLINES"
[ "$(sed -n '1p' "$OUT2")" = "$(printf 'frame\tpc\tpbr\thalt')" ] || fail "sampled --sample-pc 2 header is wrong"
if sed -n '2,4p' "$OUT2" | grep -Eqv "$SAMPLE_ROW_RE"; then fail "a --sample-pc 2 row does not match the row shape"; fi
[ "$(sed -n '2p' "$OUT2" | cut -f1)" = 0 ] || fail "--sample-pc 2 first ordinal is not 0"
[ "$(sed -n '3p' "$OUT2" | cut -f1)" = 2 ] || fail "--sample-pc 2 second ordinal is not 2"
[ "$(sed -n '4p' "$OUT2" | cut -f1)" = 4 ] || fail "--sample-pc 2 third ordinal is not 4"
[ "$(sed -n '5p' "$OUT2" | cut -f1)" = 'frames_observed=5' ] || fail "--sample-pc 2 record is not the last line"
check_privacy "$S0_CONTENT" "sampled" "$OUT2" "$ERR"

# A bad cadence is a usage refusal (exit 2, usage on stderr, nothing on stdout).
for BAD in 0 1000001 abc -1; do
  "$TOOL" --content "$S0_CONTENT" --frames 3 --sample-pc "$BAD" > "$OUT2" 2> "$ERR"
  RC=$?
  [ "$RC" = 2 ] || fail "--sample-pc $BAD exited $RC, expected 2"
  [ ! -s "$OUT2" ] || fail "--sample-pc $BAD wrote to stdout"
  grep -q 'usage:' "$ERR" || fail "--sample-pc $BAD did not print a usage line on stderr"
done

# A refused load with --sample-pc 1 must still print nothing on stdout: the lazy header never precedes a refusal.
"$TOOL" --content "$L0_CONTENT" --frames 3 --sample-pc 1 > "$OUT2" 2> "$ERR"
RC=$?
[ "$RC" = 1 ] || fail "sampled refused L0 load exited $RC, expected 1"
[ ! -s "$OUT2" ] || fail "sampled refused L0 load printed a lazy header or record"
check_privacy "$L0_CONTENT" "sampled-refused" "$OUT2" "$ERR"

# A refused load prints no record, exits 1 (the documented refused-load exit) and names the refusal
# on stderr; requiring the exact exit rejects a crash or a usage exit that would also be non-zero.
"$TOOL" --content "$L0_CONTENT" --frames 3 > "$OUT" 2> "$ERR"
RC=$?
[ "$RC" = 1 ] || fail "refused L0 load exited $RC, expected 1"
[ ! -s "$OUT" ] || fail "refused L0 load printed a record"
grep -q 'load refused' "$ERR" || fail "refused L0 load did not report the refusal on stderr"
check_privacy "$L0_CONTENT" "refused"

echo "OBSERVE-SHAPE ok"
