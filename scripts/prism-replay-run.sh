#!/bin/bash
# scripts/prism-replay-run.sh - one-run replay helper of the original "Prism Pad" scenario.
# Usage: prism-replay-run.sh RUN [--out DIR]       RUN is short, wm, hd or m7; DIR defaults to build/prism-pad
# Builds the ROM and the four recordings (scripts/build-prism.sh) when absent, builds the sanitized consumer
# when absent, then replays RUN.xkqr through superfriendo-replay --profile s0-ntsc-lorom with the state file
# fixtures/prism-pad/expected-RUN.expect, concatenated with expected-RUN-pixels.expect when that exists.
# Prints the ASSERT lines. Exit 0 only when every assertion held and no ASSERT-FAIL line appears; exit 1
# otherwise; exit 2 with the install command when the pinned cc65 is absent (never a skip).
# Used by the 09-06 verify commands and by plan 09-07. Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
PD="$ROOT/fixtures/prism-pad"
RUN=${1:-}
case "$RUN" in
  short|wm|hd|m7) shift ;;
  *) echo "usage: prism-replay-run.sh short|wm|hd|m7 [--out DIR]" >&2; exit 2 ;;
esac
OUT="$ROOT/build/prism-pad"
while [ $# -gt 0 ]; do
  case "$1" in
    --out) [ $# -ge 2 ] || exit 2; OUT=$2; shift 2 ;;
    *) echo "usage: prism-replay-run.sh RUN [--out DIR]" >&2; exit 2 ;;
  esac
done

/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --verify >/dev/null 2>"${TMPDIR:-/tmp}/prism-cc65-verify.$$"
vrc=$?
if [ "$vrc" != 0 ]; then
  cat "${TMPDIR:-/tmp}/prism-cc65-verify.$$" >&2; rm -f "${TMPDIR:-/tmp}/prism-cc65-verify.$$"
  echo "ENV: the pinned cc65 is not usable (exit $vrc); install it with: /bin/bash scripts/cc65-toolchain.sh --install" >&2
  exit 2
fi
rm -f "${TMPDIR:-/tmp}/prism-cc65-verify.$$"

# the ROM and recordings are always rebuilt (a few hundred milliseconds), so a stale file can never be replayed
/bin/bash "$ROOT/scripts/build-prism.sh" --out "$OUT" >"${TMPDIR:-/tmp}/prism-build.$$" 2>&1 || {
  cat "${TMPDIR:-/tmp}/prism-build.$$"; rm -f "${TMPDIR:-/tmp}/prism-build.$$"; exit 1; }
rm -f "${TMPDIR:-/tmp}/prism-build.$$"

CHECK_OUT=${CHECK_OUT:-$ROOT/build/check/work}
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
if [ ! -x "$REPLAY" ] || [ ! -f "$CHECK_OUT/fixtures/diag-l0.bin" ]; then
  [ -f "$CHECK_OUT/fixtures/diag-l0.bin" ] || { CHECK_OUT="$CHECK_OUT" /bin/bash "$ROOT/checks/gen-l0-repro.sh" || exit $?; }
  CHECK_OUT="$CHECK_OUT" /bin/bash "$ROOT/checks/build-relocate.sh" >/dev/null 2>&1 || { echo "ENV: consumer build failed" >&2; exit 2; }
fi
[ -x "$REPLAY" ] || { echo "ENV: $REPLAY is missing" >&2; exit 2; }

EXP=$(mktemp "${TMPDIR:-/tmp}/prism-expect.XXXXXX") || exit 2
trap 'rm -f "$EXP"' EXIT
cat "$PD/expected-$RUN.expect" > "$EXP" || exit 2
[ ! -f "$PD/expected-$RUN-pixels.expect" ] || cat "$PD/expected-$RUN-pixels.expect" >> "$EXP" || exit 2
N=$(grep -c '^assert ' "$EXP")

RES=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$OUT/prism-pad.sfc" --recording "$OUT/$RUN.xkqr" \
  --profile s0-ntsc-lorom --expect "$EXP" 2>&1)
RC=$?
printf '%s\n' "$RES" | grep -E '^(ASSERT|assert-detail|FAIL-REASON|REFUSED)'
OK=$(printf '%s\n' "$RES" | grep -c '^ASSERT-OK ')
if [ "$RC" != 0 ] || [ "$OK" != "$N" ] || printf '%s\n' "$RES" | grep -q '^ASSERT-FAIL'; then
  echo "PRISM-REPLAY $RUN FAIL: $OK of $N assertions held (exit $RC)"
  exit 1
fi
echo "PRISM-REPLAY $RUN $OK/$N assertions held"
exit 0
