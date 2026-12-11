#!/bin/bash
# checks/refusal-twin.sh - a refused load or an unknown profile leaves the session byte-identical (PRF-04; D-36, D-41).
# Runs `superfriendo-contract refusal-twin` from the relocated, sanitized consumer build (checks/build-relocate.sh built it from
# the MOVED install prefix). Twin machines A and B load the generated diag-l0 content, queue the same input and advance
# 8 ticks; A then receives each refused load (truncated, oversized, ROM-shaped blob, bad magic, wrong kind, reserved
# non-zero), the consumer requires the exact static refusal id, unchanged allocator counters (a refused load makes no
# hook call), and byte-identical progress, video and audio from both machines after 8 more ticks. Also: create with an
# unknown profile id is UNSUPPORTED/profile.unsupported with *out untouched and no allocation, and a refused load on an
# unloaded instance leaves it unloaded. This script requires: exit 0, at least 8 `CASE NAME ok` lines, the line
# `refused: profile.unsupported requested=unknown-profile supported=diag-l0,s0-ntsc-lorom,s0-ntsc-hirom,s0-ntsc-lorom-sram` and the final `REFUSAL-TWIN ok` line
# (else refusal.cases). The consumer prints its own FAIL-REASON (refusal.state-changed, refusal.wrong-id).
# `--control` runs the same subcommand with --diverge-control: machine A then gets a SUCCESSFUL load of a valid variant
# (ticks_per_frame 8) at the refusal point, and the comparison must fail with refusal.state-changed.
# Needs CHECK_OUT/consumer-build/superfriendo-contract and CHECK_OUT/fixtures/diag-l0.bin (exit 2 otherwise).
# Never enables LeakSanitizer (unsupported on macOS; the counting allocator is the leak oracle).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: refusal-twin.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/superfriendo-contract"
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }

if [ "$CONTROL" = 1 ]; then
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" refusal-twin --content "$FIX" --diverge-control 2>&1)
else
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" refusal-twin --content "$FIX" 2>&1)
fi
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ]; then
  printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: ' || echo "FAIL-REASON: refusal.run superfriendo-contract exited $RC"
  exit 1
fi
if [ "$CONTROL" = 1 ]; then
  echo "FAIL-REASON: refusal.control-passed the divergence control (a successful load on A) was not detected"
  exit 1
fi

NCASE=$(printf '%s\n' "$OUT" | grep -c '^CASE .* ok$')
if [ "$NCASE" -lt 8 ] ||
   ! printf '%s\n' "$OUT" | grep -qx 'refused: profile.unsupported requested=unknown-profile supported=diag-l0,s0-ntsc-lorom,s0-ntsc-hirom,s0-ntsc-lorom-sram' ||
   ! printf '%s\n' "$OUT" | grep -qx 'REFUSAL-TWIN ok causes=6 profile=1 unloaded=1'; then
  echo "FAIL-REASON: refusal.cases expected at least 8 CASE lines ending in ok, the profile refusal line and the REFUSAL-TWIN summary (got $NCASE CASE lines)"
  exit 1
fi
echo "refusal-twin: $NCASE cases ok; refused loads and the unknown profile left the twin session byte-identical"
