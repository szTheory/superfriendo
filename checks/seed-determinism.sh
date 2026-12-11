#!/bin/bash
# checks/seed-determinism.sh - the seed stub is deterministic and separates power-on-derived results from
# input-derived ones (FND-03, RUN-02; D-22). Uses the relocated, sanitized consumer superfriendo-replay.
#   1. The good recording runs twice: every `digest.*` and `progress.*` line must be identical
#      (else FAIL-REASON: seed.nondeterministic).
#   2. A temp copy of the recording with ONLY the seed= value changed (fedcba9876543210) runs with
#      `--expect fixtures/l0/expect-good.txt`: every input-derived assertion must still pass, the input-derived
#      fields progress.ticks, frames, events_applied, latch_xor, audio_samples_total, time_consumed and the
#      digests digest.video and digest.audio must be equal (else seed.leaks-into-input), and the power-on-derived
#      fields progress.scratch_lo, progress.scratch_hi and digest.progress must DIFFER (else seed.no-effect).
#   The run must also list seed=HEX16 (the recording's seed), seed_source=recording and
#   power_on_policy=l0-splitmix64-v0.
# A baseline run that does not exit 0 is FAIL-REASON: seed.run. `--control` feeds the SECOND same-seed run
# the changed seed, so the two runs differ and the script must fail with seed.nondeterministic.
# Needs CHECK_OUT/consumer-build/superfriendo-replay and CHECK_OUT/fixtures/diag-l0.bin (exit 2 otherwise).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: seed-determinism.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/superfriendo-replay"
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
REC="$ROOT/fixtures/l0/good.xkqr"
EXP="$ROOT/fixtures/l0/expect-good.txt"
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }
[ -f "$EXP" ] && [ -f "$REC" ] || { echo "ENV: fixtures/l0/good.xkqr or expect-good.txt is missing" >&2; exit 2; }

D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-seed.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

ORIG_SEED=$(sed -n 's/^seed=//p' "$REC")
NEW_SEED=fedcba9876543210
[ "$ORIG_SEED" != "$NEW_SEED" ] || { echo "ENV: the good recording already uses the changed seed" >&2; exit 2; }
awk -v s="$NEW_SEED" '/^seed=/ { print "seed=" s; next } { print }' "$REC" > "$D/changed.xkqr" || exit 2
cmp -s "$REC" "$D/changed.xkqr" && { echo "ENV: the seed substitution changed nothing" >&2; exit 2; }

run() {  # run LABEL RECORDING : output in $D/LABEL.out; any non-zero exit is a seed.run failure
  local rc
  ASAN_OPTIONS=abort_on_error=1 "$BIN" --content "$FIX" --recording "$2" --expect "$EXP" > "$D/$1.out" 2>&1
  rc=$?
  if [ "$rc" != 0 ]; then
    tail -n 5 "$D/$1.out" >&2
    return "$rc"
  fi
  return 0
}

field() {  # field LABEL NAME : value of the `NAME=value` line, without a trailing note
  grep "^$2=" "$D/$1.out" | head -n 1 | cut -d= -f2- | cut -d' ' -f1
}

observed() {  # observed LABEL : the repeatability lines, in order
  grep -E '^(digest|progress)\.' "$D/$1.out"
}

run first "$REC" || { echo "FAIL-REASON: seed.run the first run of the good recording exited non-zero"; exit 1; }
if [ "$CONTROL" = 1 ]; then
  SECOND_REC="$D/changed.xkqr"   # the control: the "same seed" run gets another seed
else
  SECOND_REC="$REC"
fi
run second "$SECOND_REC" || {
  if [ "$CONTROL" = 1 ]; then
    echo "FAIL-REASON: seed.run the control's second run exited non-zero (it should only differ)"
  else
    echo "FAIL-REASON: seed.run the second run of the good recording exited non-zero"
  fi
  exit 1
}
if [ "$(observed first)" != "$(observed second)" ]; then
  echo "same-seed comparison: the digest.* and progress.* lines of two runs differ"
  diff <(observed first) <(observed second) | head -n 8
  echo "FAIL-REASON: seed.nondeterministic two runs with one seed gave different digests or progress"
  exit 1
fi
if [ "$CONTROL" = 1 ]; then
  echo "FAIL-REASON: seed.control the control's two runs were identical; the comparison cannot see a changed seed"
  exit 1
fi
echo "same-seed comparison: two runs of the good recording give identical digest.* and progress.* lines"

# The run lines D-22 asks for.
[ "$(field first seed)" = "$ORIG_SEED" ] && [ "$(field first seed_source)" = recording ] \
  && [ "$(field first power_on_policy)" = l0-splitmix64-v0 ] \
  || { echo "FAIL-REASON: seed.run the consumer did not print seed=$ORIG_SEED, seed_source=recording and power_on_policy=l0-splitmix64-v0"; exit 1; }

# Changed seed, judged by the hand-derived input-derived assertions as well.
if ! run changed "$D/changed.xkqr"; then
  echo "FAIL-REASON: seed.leaks-into-input the changed-seed run no longer passes the input-derived assertions"
  exit 1
fi
[ "$(field changed seed)" = "$NEW_SEED" ] && [ "$(field changed seed_source)" = recording ] \
  || { echo "FAIL-REASON: seed.run the changed-seed run did not report seed=$NEW_SEED"; exit 1; }

BAD_LEAK=0
BAD_NOEFFECT=0
for f in progress.ticks progress.frames progress.events_applied progress.latch_xor progress.audio_samples_total progress.time_consumed digest.video digest.audio; do
  a=$(field first "$f"); b=$(field changed "$f")
  if [ -n "$a" ] && [ "$a" = "$b" ]; then
    echo "field $f equal (input-derived)"
  else
    echo "field $f DIFFERENT (input-derived): $a vs $b"
    BAD_LEAK=1
  fi
done
for f in progress.scratch_lo progress.scratch_hi digest.progress; do
  a=$(field first "$f"); b=$(field changed "$f")
  if [ -n "$a" ] && [ "$a" != "$b" ]; then
    echo "field $f different (power-on-derived)"
  else
    echo "field $f EQUAL (power-on-derived): $a"
    BAD_NOEFFECT=1
  fi
done
if [ "$BAD_LEAK" != 0 ]; then
  echo "FAIL-REASON: seed.leaks-into-input a field derived from the input changed with the seed"
  exit 1
fi
if [ "$BAD_NOEFFECT" != 0 ]; then
  echo "FAIL-REASON: seed.no-effect a power-on-derived field did not change with the seed"
  exit 1
fi
echo "seed-determinism: same seed gives identical results; seed $NEW_SEED changes only the power-on-derived fields"
