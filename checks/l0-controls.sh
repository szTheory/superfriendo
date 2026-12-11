#!/bin/bash
# checks/l0-controls.sh - exact-set expect-fail wrapper for the D-21 control variants (FND-03, RUN-02).
# Every variant in fixtures/l0/controls.txt is built at run time from the LIVE fixtures/l0/good.xkqr and
# fixtures/l0/expect-good.txt (no committed mutated copy) and run through the SAME superfriendo-replay command as
# checks/l0-replay.sh. A variant passes only when the consumer exits exactly 1, prints
# `FAIL-REASON: l0.assertions`, prints no digest, and its set of `ASSERT-FAIL` ids equals the failed set
# listed (hand-derived, D-16) in controls.txt. A refusal (exit 2), a crash, exit 0 or any other set
# never passes. A mutation that changes nothing is also refused, so no variant can silently test
# nothing. Output lines:
#   VARIANT NAME ok failed=ID1,ID2,...                      (ids sorted under LC_ALL=C)
#   VARIANT NAME FAIL expected=SET got=SET exit=N           (then FAIL-REASON: controls.TOKEN NAME)
#   CONTROLS ok variants=6                                   (all six named variants passed)
# `--control` runs the correct recording with the correct expectation declared as an expected failure
# set {ticks}: no failure happens, so the wrapper must report `FAIL-REASON: controls.no-failure` and
# exit 1 (proves the wrapper is not vacuous). Tokens: controls.no-failure (the run passed),
# controls.wrong-reason (anything else). Needs CHECK_OUT/consumer-build/superfriendo-replay and
# CHECK_OUT/fixtures/diag-l0.bin (exit 2 otherwise).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: l0-controls.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/superfriendo-replay"
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
REC="$ROOT/fixtures/l0/good.xkqr"
EXP="$ROOT/fixtures/l0/expect-good.txt"
SPEC="$ROOT/fixtures/l0/controls.txt"
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }
for f in "$EXP" "$REC" "$SPEC"; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done

D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-l0controls.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

sorted_set() {  # sorted_set A,B,C : the ids sorted under LC_ALL=C, comma separated, no trailing comma
  printf '%s\n' "$1" | tr ',' '\n' | grep . | sort | tr '\n' ',' | sed 's/,$//'
}

NFAIL=0
FIRST_TOKEN=""
FIRST_NAME=""
NPASS=0
PASSED_NAMES=" "

note_fail() {  # note_fail NAME TOKEN
  NFAIL=$((NFAIL + 1))
  if [ -z "$FIRST_TOKEN" ]; then FIRST_TOKEN=$2; FIRST_NAME=$1; fi
}

run_variant() {  # run_variant NAME MUTATIONS(newline separated) WANT(comma list)
  local name=$1 muts=$2 want rec exp out rc got verb a b c before line
  want=$(sorted_set "$3")
  rec="$D/$name.xkqr"
  exp="$D/$name.exp"
  cp "$REC" "$rec" || exit 2
  cp "$EXP" "$exp" || exit 2
  while IFS= read -r line; do
    [ -n "$line" ] || continue
    set -- $line
    verb=$1
    case "$verb" in
      recording-strip-events)
        awk '!/^at=/' "$rec" > "$rec.new" || exit 2
        ;;
      recording-token)
        a=$2; b=$3
        awk -v f="$a" -v t="$b" '/^at=/ { for (i = 1; i <= NF; i++) if ($i == f) $i = t } { print }' "$rec" > "$rec.new" || exit 2
        ;;
      expect-value)
        a=$2; b=$3
        awk -v id="$a" -v v="$b" '$1 == "assert" && $2 == id && $4 == "==" { $5 = v; hit = 1 } { print } END { if (!hit) exit 3 }' "$exp" > "$exp.new"
        c=$?
        if [ "$c" != 0 ]; then
          echo "VARIANT $name FAIL expected=$want got=none exit=mutation-no-target"
          note_fail "$name" controls.wrong-reason
          return
        fi
        ;;
      *)
        echo "VARIANT $name FAIL expected=$want got=none exit=unknown-mutation-$verb"
        note_fail "$name" controls.wrong-reason
        return
        ;;
    esac
    case "$verb" in
      expect-value) before=$exp ;;
      *) before=$rec ;;
    esac
    if cmp -s "$before" "$before.new"; then
      echo "VARIANT $name FAIL expected=$want got=none exit=mutation-changed-nothing"
      note_fail "$name" controls.wrong-reason
      return
    fi
    mv "$before.new" "$before" || exit 2
  done <<EOF
$muts
EOF

  out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --content "$FIX" --recording "$rec" --expect "$exp" 2>&1)
  rc=$?
  got=$(sorted_set "$(printf '%s\n' "$out" | grep '^ASSERT-FAIL ' | cut -d' ' -f2 | tr '\n' ',')")
  if [ "$rc" = 0 ]; then
    echo "VARIANT $name FAIL expected=$want got=$got exit=$rc"
    note_fail "$name" controls.no-failure
    return
  fi
  if [ "$rc" != 1 ] \
     || ! printf '%s\n' "$out" | grep -qx 'FAIL-REASON: l0.assertions' \
     || printf '%s\n' "$out" | grep -q '^digest\.' \
     || [ "$got" != "$want" ]; then
    echo "VARIANT $name FAIL expected=$want got=$got exit=$rc"
    note_fail "$name" controls.wrong-reason
    return
  fi
  echo "VARIANT $name ok failed=$got"
  NPASS=$((NPASS + 1))
  PASSED_NAMES="$PASSED_NAMES$name "
}

if [ "$CONTROL" = 1 ]; then
  # The correct recording and the correct expectation, declared to fail with {ticks}: nothing fails.
  run_variant control-good "" "ticks"
  if [ "$FIRST_TOKEN" = controls.no-failure ]; then
    echo "FAIL-REASON: controls.no-failure $FIRST_NAME ran clean although a failure was declared"
    exit 1
  fi
  echo "FAIL-REASON: controls.wrapper-vacuous the wrapper did not report the missing failure"
  exit 1
fi

# Parse controls.txt: variant / mutate / failed blocks; run each block when the next one starts.
CUR=""; MUTS=""; WANT=""; HAVE_WANT=0; LINENO_SPEC=0
flush() {
  [ -n "$CUR" ] || return 0
  if [ -z "$MUTS" ] || [ "$HAVE_WANT" != 1 ]; then
    echo "VARIANT $CUR FAIL expected=none got=none exit=controls.txt-block-incomplete"
    note_fail "$CUR" controls.wrong-reason
  else
    run_variant "$CUR" "$MUTS" "$WANT"
  fi
}
while IFS= read -r line; do
  LINENO_SPEC=$((LINENO_SPEC + 1))
  case "$line" in
    ""|"#"*) continue ;;
    "variant "*) flush; CUR=${line#variant }; MUTS=""; WANT=""; HAVE_WANT=0 ;;
    "mutate "*)
      if [ -z "$CUR" ]; then echo "FAIL-REASON: controls.wrong-reason controls.txt:$LINENO_SPEC mutate before variant"; exit 1; fi
      if [ -z "$MUTS" ]; then MUTS=${line#mutate }; else MUTS="$MUTS
${line#mutate }"; fi
      ;;
    "failed "*)
      if [ -z "$CUR" ]; then echo "FAIL-REASON: controls.wrong-reason controls.txt:$LINENO_SPEC failed before variant"; exit 1; fi
      WANT=${line#failed }; HAVE_WANT=1
      ;;
    *) echo "FAIL-REASON: controls.wrong-reason controls.txt:$LINENO_SPEC unknown directive"; exit 1 ;;
  esac
done < "$SPEC"
flush

for need in no-input wrong-input shift1 bad-progress bad-pixel bad-audio; do
  case "$PASSED_NAMES" in
    *" $need "*) ;;
    *)
      if [ "$NFAIL" = 0 ]; then
        echo "VARIANT $need FAIL expected=none got=none exit=variant-missing-from-controls.txt"
        note_fail "$need" controls.wrong-reason
      fi
      ;;
  esac
done

if [ "$NFAIL" != 0 ]; then
  echo "FAIL-REASON: $FIRST_TOKEN $FIRST_NAME ($NFAIL variant(s) did not fail for exactly the pre-derived reason)"
  exit 1
fi
echo "CONTROLS ok variants=$NPASS"
