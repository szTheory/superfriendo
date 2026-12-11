#!/bin/bash
# checks/alloc-injection.sh - allocation failure at every ordinal inside create and load (D-07, D-34, D-36).
# Runs `superfriendo-contract alloc-sweep` from the relocated, sanitized consumer build. The consumer's counting hook records
# allocations, frees and live bytes and fails the allocation whose 1-based ordinal equals the injection point. It first
# observes how many allocations create and load make (and that advance and every read allocate nothing), then fails each
# ordinal in turn: create must return RESOURCE_EXHAUSTED with *out untouched and live bytes at baseline; a second load on
# a running session must return RESOURCE_EXHAUSTED, keep live bytes at baseline and leave the session byte-identical to
# a twin that never saw the call. This script requires: exit 0, at least one `ORDINAL create N ok` line, at least one
# `ORDINAL load N ok` line and the final `ALLOC-SWEEP ok` line (else alloc.cases). The consumer prints its own
# FAIL-REASON (alloc.status, alloc.leak, alloc.session-changed, alloc.reads-allocate, alloc.no-failure-observed).
# `--control` runs the sweep with `--hook never-fail`, a hook that never fails an allocation: the harness must report
# alloc.no-failure-observed (a sweep that injects nothing must not pass). The leak oracle's own control (a hook that never
# frees must be reported as alloc.leak) is the CTest case contract_alloc_never_free_detected.
# Needs CHECK_OUT/consumer-build/superfriendo-contract and CHECK_OUT/fixtures/diag-l0.bin (exit 2 otherwise).
# Never enables LeakSanitizer (unsupported on macOS; the counting hooks are the only leak oracle).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: alloc-injection.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/superfriendo-contract"
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }

if [ "$CONTROL" = 1 ]; then
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" alloc-sweep --content "$FIX" --hook never-fail 2>&1)
else
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" alloc-sweep --content "$FIX" --hook counting 2>&1)
fi
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ]; then
  printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: ' || echo "FAIL-REASON: alloc.run superfriendo-contract exited $RC"
  exit 1
fi
if [ "$CONTROL" = 1 ]; then
  echo "FAIL-REASON: alloc.control-passed the sweep passed with a hook that never fails an allocation"
  exit 1
fi

NC=$(printf '%s\n' "$OUT" | grep -c '^ORDINAL create [0-9][0-9]* ok$')
NL=$(printf '%s\n' "$OUT" | grep -c '^ORDINAL load [0-9][0-9]* ok$')
if [ "$NC" -lt 1 ] || [ "$NL" -lt 1 ] || ! printf '%s\n' "$OUT" | grep -q '^ALLOC-SWEEP ok '; then
  echo "FAIL-REASON: alloc.cases expected at least one create ordinal, one load ordinal and the ALLOC-SWEEP summary (got create=$NC load=$NL)"
  exit 1
fi
echo "alloc-injection: $NC create and $NL load ordinals failed cleanly; live bytes back at baseline each time"
