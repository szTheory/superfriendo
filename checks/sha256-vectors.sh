#!/bin/bash
# checks/sha256-vectors.sh - the digest helper agrees with an independent implementation (D-20).
# Runs the relocated, sanitized consumer `superfriendo-replay --vectors fixtures/sha256.vectors
# --sha256-selftest-only`: the helper in consumer/sha256.c must reproduce every digest in the
# vectors file, which was generated with the system `shasum -a 256` (not with the helper under
# test). The run must exit 0 and report exactly as many vectors as the file has data lines, so an
# empty or shortened vectors file cannot pass.
# `--control` runs the same program on a mktemp copy of the vectors with one hex digit of the
# first digest changed; the consumer must exit 1 and print FAIL-REASON: sha256.vector, which this
# script passes through unchanged (one FAIL-REASON line) and exits 1.
# Needs CHECK_OUT/consumer-build/superfriendo-replay (exit 2 otherwise).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: sha256-vectors.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/superfriendo-replay"
VEC="$ROOT/fixtures/sha256.vectors"
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$VEC" ] || { echo "ENV: $VEC is missing" >&2; exit 2; }

if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-sha256.XXXXXX") || exit 2
  trap 'rm -rf "$D"' EXIT
  # change the first hex digit of the first data line: 0 becomes 1, anything else becomes 0
  awk 'BEGIN { done = 0 }
       !done && $0 !~ /^#/ && length($0) > 0 {
         c = substr($0, 1, 1); n = (c == "0") ? "1" : "0"
         print n substr($0, 2); done = 1; next
       }
       { print }' "$VEC" > "$D/vectors" || exit 2
  VEC="$D/vectors"
fi

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --vectors "$VEC" --sha256-selftest-only 2>&1)
RC=$?
printf '%s\n' "$OUT"

if [ "$CONTROL" = 1 ]; then
  if [ "$RC" = 1 ] && [ "$(printf '%s\n' "$OUT" | grep -c '^FAIL-REASON: sha256.vector')" = 1 ]; then
    exit 1
  fi
  echo "FAIL-REASON: sha256.control the corrupted vectors were not refused with sha256.vector (exit $RC)"
  exit 1
fi

if [ "$RC" != 0 ]; then
  if ! printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: '; then
    echo "FAIL-REASON: sha256.run superfriendo-replay --sha256-selftest-only exited $RC"
  fi
  exit 1
fi
WANT=$(grep -v '^#' "$VEC" | grep -c .)
if [ "$WANT" -lt 8 ] || [ "$(printf '%s\n' "$OUT" | grep -c "^sha256-selftest: $WANT vectors ok\$")" != 1 ]; then
  echo "FAIL-REASON: sha256.count the self-test did not report all $WANT vectors (a file with fewer than 8 cannot pass)"
  exit 1
fi
echo "sha256-vectors: $WANT independent vectors reproduced by consumer/sha256.c"
