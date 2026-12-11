#!/bin/bash
# checks/seed-sweep.sh - original guest-code sweep over the seeded power-on state (D-29).
# Required mode compares 16 committed seeds and four canonical-seed fill overrides. Wide mode
# checks generated SplitMix seeds; neither mode proves independence outside the sampled cases.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
WIDE=0
CONTROL=0
RED_SMOKE=0
while [ $# -gt 0 ]; do
  case "$1" in
    --wide) WIDE=1; shift ;;
    --control) CONTROL=1; shift ;;
    --red-smoke) RED_SMOKE=1; shift ;;
    *) echo "usage: seed-sweep.sh [--wide] [--control] [--red-smoke]" >&2; exit 2 ;;
  esac
done
if [ "$RED_SMOKE" = 1 ] && { [ "$WIDE" = 1 ] || [ "$CONTROL" = 1 ]; }; then
  echo "usage: seed-sweep.sh [--wide] [--control] [--red-smoke]" >&2
  exit 2
fi
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
# shellcheck source=../scripts/lib/coretests.sh
. "$ROOT/scripts/lib/coretests.sh" || exit 2
coretests_build
RC=$?
[ "$RC" = 0 ] || exit "$RC"
BIN=$CORETESTS_BIN
SEEDS=$ROOT/fixtures/seed/sweep-seeds.txt
[ -f "$SEEDS" ] || { echo "ENV: $SEEDS is missing" >&2; exit 2; }
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-sweep.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

field() {
  printf '%s\n' "$1" | awk -v key="$2" '{ for (i = 1; i <= NF; i++) if (index($i, key "=") == 1) { print substr($i, length(key) + 2); exit } }'
}

run_sweep() {
  local seed=$1 fill=$2 plant=$3 line
  if [ "$plant" = 1 ]; then
    line=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" sweep --seed "$seed" --plant uninit-read) || return 1
  elif [ "$fill" = none ]; then
    line=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" sweep --seed "$seed") || return 1
  else
    line=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" sweep --seed "$seed" --fill "$fill") || return 1
  fi
  case "$line" in
    "SWEEP "*" sync_policy=lazy "*) ;;
    *) echo "FAIL-REASON: sweep.run malformed output: $line"; return 1 ;;
  esac
  printf '%s\n' "$line"
  return 0
}

if [ "$RED_SMOKE" = 1 ]; then
  line=$(run_sweep 0123456789abcdef none 0) || exit 1
  echo "$line"
  exit 0
fi

if [ "$CONTROL" = 1 ]; then
  first=$(run_sweep 0000000000000000 none 1) || { echo "FAIL-REASON: sweep.control-run"; exit 1; }
  second=$(run_sweep 0000000000000001 none 1) || { echo "FAIL-REASON: sweep.control-run"; exit 1; }
  a=$(field "$first" invariant)
  b=$(field "$second" invariant)
  if [ -n "$a" ] && [ -n "$b" ] && [ "$a" != "$b" ]; then
    echo "FAIL-REASON: sweep.seed-dependent planted uninitialised read changed the result for seed=0000000000000001"
    exit 1
  fi
  echo "FAIL-REASON: sweep.control-undetected planted uninitialised read did not change the result"
  exit 1
fi

if [ "$WIDE" = 1 ]; then
  N=${SUPERFRIENDO_SWEEP_N:-4096}
  case "$N" in ''|*[!0-9]*) echo "ENV: SUPERFRIENDO_SWEEP_N must be a positive integer" >&2; exit 2 ;; esac
  [ "$N" -gt 0 ] && [ "$N" -le 1000000 ] || { echo "ENV: SUPERFRIENDO_SWEEP_N must be between 1 and 1000000" >&2; exit 2; }
  "$BIN" sweep --generate "$N" > "$D/seeds" || exit 2
else
  awk '!/^#/ && NF { print }' "$SEEDS" > "$D/seeds" || exit 2
  [ "$(wc -l < "$D/seeds" | tr -d ' ')" = 16 ] || { echo "FAIL-REASON: sweep.seed-count expected 16 committed seeds"; exit 1; }
fi

: > "$D/sweeps" || exit 2
: > "$D/folds" || exit 2
RUNS=0
CANONICAL=0123456789abcdef
if [ "$WIDE" = 1 ]; then
  line=$(run_sweep "$CANONICAL" none 0) || { echo "FAIL-REASON: sweep.run seed=$CANONICAL"; exit 1; }
  printf '%s\n' "$line" | tee -a "$D/sweeps"
  RUNS=1
fi
while IFS= read -r seed || [ -n "$seed" ]; do
  case "$seed" in
    [0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]) ;;
    *) echo "FAIL-REASON: sweep.seed-format seed=$seed"; exit 1 ;;
  esac
  line=$(run_sweep "$seed" none 0) || { echo "FAIL-REASON: sweep.run seed=$seed"; exit 1; }
  printf '%s\n' "$line" | tee -a "$D/sweeps"
  RUNS=$((RUNS + 1))
  if [ "$WIDE" = 0 ]; then
    pair="$(field "$line" fold_xor) $(field "$line" fold_sum)"
    if grep -Fqx "$pair" "$D/folds"; then
      echo "FAIL-REASON: sweep.collision seed=$seed"
      exit 1
    fi
    printf '%s\n' "$pair" >> "$D/folds"
  fi
done < "$D/seeds"

if [ "$WIDE" = 0 ]; then
  for fill in 00 ff 55 aa; do
    line=$(run_sweep "$CANONICAL" "$fill" 0) || { echo "FAIL-REASON: sweep.run fill=$fill"; exit 1; }
    printf '%s\n' "$line" | tee -a "$D/sweeps"
    RUNS=$((RUNS + 1))
  done
fi

BASE=$(awk -v seed="$CANONICAL" '{
  s=""; inv=""; for (i=1;i<=NF;i++) { if ($i ~ /^seed=/) s=substr($i,6); if ($i ~ /^invariant=/) inv=substr($i,11) }
  if (s==seed && inv!="") { print inv; exit }
}' "$D/sweeps")
[ -n "$BASE" ] || { echo "FAIL-REASON: sweep.canonical-missing seed=$CANONICAL"; exit 1; }
while IFS= read -r line || [ -n "$line" ]; do
  seed=$(field "$line" seed)
  fill=$(field "$line" fill)
  inv=$(field "$line" invariant)
  if [ "$inv" != "$BASE" ]; then
    if [ "$fill" = none ]; then
      if [ "$WIDE" = 1 ]; then
        echo "FAIL-REASON: sweep.seed-dependent seed=$seed"
        echo "REPLAY: $BIN sweep --seed $seed"
      else
        echo "FAIL-REASON: sweep.seed-dependent seed=$seed"
      fi
    else
      echo "FAIL-REASON: sweep.seed-dependent fill=$fill"
    fi
    exit 1
  fi
done < "$D/sweeps"

if command -v shasum >/dev/null 2>&1; then
  SEED_HASH=$(shasum -a 256 "$SEEDS" | awk '{print $1}')
elif command -v sha256sum >/dev/null 2>&1; then
  SEED_HASH=$(sha256sum "$SEEDS" | awk '{print $1}')
else
  echo "ENV: no SHA-256 utility found" >&2
  exit 2
fi
echo "sweep_runs=$RUNS"
echo "sweep_seeds_sha256=$SEED_HASH"
