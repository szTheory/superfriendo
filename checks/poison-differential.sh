#!/bin/bash
# checks/poison-differential.sh - allocator-poison differential (FND-03; D-37b, stands in for MSan, which macOS
# lacks). Builds the PROBE variant of the library and consumer (checks/build-relocate.sh with
# SUPERFRIENDO_POISON_PROBE=ON, into CHECK_OUT/poison): in the probe build the facade skips its block zeroing, so the
# bytes the consumer's allocator fills into a fresh state block (`superfriendo-replay --alloc-fill HEX`) reach the core's
# own init, and any field the core never writes shows up in the outputs. The good recording runs with fills 00,
# a5 and 5a; all three `digest.*` triples must be identical, else FAIL-REASON: poison.diverged.
# Production builds still zero the block (D-07); this row is the only user of the probe.
# The C core implementation must carry exactly one `poison-probe-field` marker line (c/core/*.c),
# else FAIL-REASON: poison.marker: that line is the one write of a field that
# reaches a digested output, so the control can delete it.
# `--control` copies the current worktree and Git metadata into a mktemp dir, deletes every marker line from the
# copied core sources (the field is now uninitialised), derives that mutated tree's build id, and builds the
# probe variant from that copy (SUPERFRIENDO_SRC_ROOT=COPY, its own mktemp CHECK_OUT), runs fills a5 and 5a and must fail
# with poison.diverged (the differential sees an uninitialised read, not just a seed change). The control skips the
# marker-presence check (it deletes the markers itself), so it cannot fail with poison.marker.
# Needs CHECK_OUT/fixtures/diag-l0.bin (exit 2 naming checks/gen-l0-repro.sh otherwise).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: poison-differential.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
GENFIX="$CHECK_OUT/fixtures/diag-l0.bin"
REC="$ROOT/fixtures/l0/good.xkqr"
[ -f "$GENFIX" ] || { echo "ENV: $GENFIX is missing; run checks/gen-l0-repro.sh (or scripts/check.sh) first" >&2; exit 2; }
[ -f "$REC" ] || { echo "ENV: $REC is missing" >&2; exit 2; }

MARK='poison-probe-field'
D=""
cleanup() { [ -z "$D" ] || rm -rf "$D"; }
trap cleanup EXIT

if [ "$CONTROL" = 0 ]; then
  # Exactly one marker in the canonical C core.
  set -- c/core/*.c
  [ -f "$1" ] || { echo "FAIL-REASON: poison.marker no C core implementation found"; exit 1; }
  N=$(cat "$@" | grep -c "$MARK")
  [ "$N" = 1 ] || { echo "FAIL-REASON: poison.marker c/core has $N '$MARK' lines, expected exactly 1"; exit 1; }
  PW="$CHECK_OUT/poison"
  SRC=""
  FILLS="00 a5 5a"
else
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-poison.XXXXXX") || exit 2
  SRC="$D/src"
  PW="$D/out"
  mkdir -p "$SRC" || exit 2
  cp -R "$ROOT/.git" "$SRC/.git" || exit 2
  git -C "$ROOT" ls-files -z -c -o --exclude-standard > "$D/source-files" || exit 2
  while IFS= read -r -d '' path; do
    [ -f "$ROOT/$path" ] || [ -L "$ROOT/$path" ] || continue
    mkdir -p "$SRC/$(dirname "$path")" || exit 2
    cp -pP "$ROOT/$path" "$SRC/$path" || exit 2
  done < "$D/source-files"
  chmod -R u+w "$SRC" || exit 2
  PLANTED=0
  for f in "$SRC"/c/core/*.c; do
    [ -f "$f" ] || continue
    if grep -q "$MARK" "$f"; then
      grep -v "$MARK" "$f" > "$f.new" || { [ -s "$f.new" ] || exit 2; }
      mv "$f.new" "$f" || exit 2
      PLANTED=$((PLANTED + 1))
      echo "planted: removed the $MARK line from the copy of ${f#$SRC/}"
    fi
  done
  [ "$PLANTED" != 0 ] || { echo "ENV: no $MARK line found in the copied core sources; nothing to plant" >&2; exit 2; }
  source_tree_line=$(/bin/bash "$SRC/scripts/tree-hash.sh") || exit 2
  CHECK_BUILD_ID=$(printf '%s\n' "$source_tree_line" | cut -c1-16)
  FILLS="a5 5a"
fi

mkdir -p "$PW/fixtures" || exit 2
cp "$GENFIX" "$PW/fixtures/diag-l0.bin" || exit 2
if [ -n "$SRC" ]; then
  env SUPERFRIENDO_POISON_PROBE=ON SUPERFRIENDO_SRC_ROOT="$SRC" CHECK_BUILD_ID="$CHECK_BUILD_ID" CHECK_OUT="$PW" /bin/bash checks/build-relocate.sh > "$PW/build.log" 2>&1
else
  env SUPERFRIENDO_POISON_PROBE=ON CHECK_OUT="$PW" /bin/bash checks/build-relocate.sh > "$PW/build.log" 2>&1
fi
RC=$?
if [ "$RC" != 0 ]; then
  tail -n 15 "$PW/build.log" >&2
  echo "FAIL-REASON: poison.build the probe variant did not build or its smoke failed (exit $RC), log $PW/build.log"
  exit 1
fi
grep '^build-relocate: library configure' "$PW/build.log"
PBIN="$PW/consumer-build/superfriendo-replay"
[ -x "$PBIN" ] || { echo "ENV: $PBIN was not built" >&2; exit 2; }

REF=""
REFFILL=""
DIVERGED=0
for fill in $FILLS; do
  ASAN_OPTIONS=abort_on_error=1 "$PBIN" --content "$PW/fixtures/diag-l0.bin" --recording "$REC" --alloc-fill "$fill" > "$PW/run-$fill.out" 2>&1
  RC=$?
  if [ "$RC" != 0 ]; then
    tail -n 8 "$PW/run-$fill.out" >&2
    echo "FAIL-REASON: poison.run the probe consumer exited $RC with --alloc-fill $fill"
    exit 1
  fi
  TRIPLE=$(grep '^digest\.' "$PW/run-$fill.out" | cut -d' ' -f1 | tr '\n' ' ')
  N=$(grep -c '^digest\.' "$PW/run-$fill.out")
  [ "$N" = 3 ] || { echo "FAIL-REASON: poison.run fill $fill printed $N digest lines, expected 3"; exit 1; }
  echo "fill $fill: $TRIPLE"
  if [ -z "$REF" ]; then
    REF=$TRIPLE
    REFFILL=$fill
  elif [ "$TRIPLE" != "$REF" ]; then
    echo "fill $fill DIVERGES from fill $REFFILL"
    DIVERGED=1
  fi
done

if [ "$DIVERGED" != 0 ]; then
  echo "FAIL-REASON: poison.diverged the digests depend on the allocator fill, so some state is read before it is written"
  exit 1
fi
echo "poison-differential: fills $FILLS give identical digest triples on the probe build (the facade does not zero its block)"
