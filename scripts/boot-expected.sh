#!/bin/bash
# scripts/boot-expected.sh - derive (or verify) the committed expected values of the boot-envelope guest.
# Usage: boot-expected.sh --write [VARIANT] | --check | --selftest | --end [VARIANT]
# The values come only from tools/boot-model.c (the authored constants, recording parameters and palette)
# applied to fixtures/boot/{consts.inc,inputs.spec,assets.spec}. No emulator, ROM or cc65 is involved, so
# this runs anywhere the C17 compiler does. --check fails (exit 1, FAIL-REASON: boot.expected-stale) when a
# committed fixtures/boot/expected-boot.expect differs from what the model derives now, and also verifies
# that the committed fixtures/boot/boot.xkqr header binds to the fixtures/boot/rom.sha256 pin, the 32768-byte
# ROM and the model end (FAIL-REASON: boot.recording-binding).
# BOOT_DIR is a test seam for the controls (default fixtures/boot).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
BD=${BOOT_DIR:-$ROOT/fixtures/boot}
CC=${CC:-clang}
VARIANT=boot

command -v "$CC" >/dev/null 2>&1 || { echo "boot-expected: C17 compiler is unavailable: $CC" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/xkq-boot-expected.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$T/model" "$ROOT/tools/boot-model.c" || exit 2
model() { "$T/model" "$BD/consts.inc" "$BD/inputs.spec" "$BD/assets.spec" "$@"; }

# check_limits FILE: enforce the consumer/expect.h limits (64 asserts, 16384 bytes, 256 chars/line).
check_limits() {
  local f=$1 n bytes long bad=0
  n=$(grep -c '^assert ' "$f")
  bytes=$(wc -c < "$f" | tr -d ' ')
  long=$(awk 'length > 256' "$f" | wc -l | tr -d ' ')
  [ "$n" -le 64 ] || { echo "FAIL-REASON: boot.expect-too-large $f has $n asserts, above the 64 limit" >&2; bad=1; }
  [ "$bytes" -le 16384 ] || { echo "FAIL-REASON: boot.expect-too-large $f is $bytes bytes, above 16384" >&2; bad=1; }
  [ "$long" = 0 ] || { echo "FAIL-REASON: boot.expect-too-large $f has $long lines above 256 characters" >&2; bad=1; }
  return "$bad"
}

# check_recording: the committed recording's header binds to the ROM pin, size and model end.
check_recording() {
  local rec="$BD/boot.xkqr" pin="$BD/rom.sha256" want end bad=0 line
  if [ ! -f "$rec" ]; then echo "FAIL-REASON: boot.recording-binding boot.xkqr is missing" >&2; return 1; fi
  if [ ! -f "$pin" ]; then echo "FAIL-REASON: boot.recording-binding rom.sha256 is missing" >&2; return 1; fi
  want=$(cut -d' ' -f1 "$pin")
  end=$(model "$VARIANT" end) || return 1
  line=$(sed -n '1p' "$rec")
  [ "$line" = "XKQR 1" ] || { echo "FAIL-REASON: boot.recording-binding line 1 is not 'XKQR 1'" >&2; bad=1; }
  grep -Fxq "content_sha256=$want" "$rec" || { echo "FAIL-REASON: boot.recording-binding content_sha256 does not name the ROM pin" >&2; bad=1; }
  grep -Fxq "content_size=32768" "$rec" || { echo "FAIL-REASON: boot.recording-binding content_size is not 32768" >&2; bad=1; }
  grep -Fxq "end=$end" "$rec" || { echo "FAIL-REASON: boot.recording-binding end is not the model end $end" >&2; bad=1; }
  return "$bad"
}

case "${1:-}" in
  --write)
    [ $# -le 2 ] || exit 2
    [ $# -eq 2 ] && VARIANT=$2
    model "$VARIANT" expect > "$BD/expected-boot.expect" || exit 1
    check_limits "$BD/expected-boot.expect" || exit 1 ;;
  --check)
    bad=0
    model "$VARIANT" expect > "$T/boot.expect" || exit 1
    if ! cmp -s "$T/boot.expect" "$BD/expected-boot.expect"; then
      echo "FAIL-REASON: boot.expected-stale expected-boot.expect differs from the model's derivation" >&2
      bad=1
    fi
    check_limits "$BD/expected-boot.expect" || bad=1
    check_recording || bad=1
    [ "$bad" = 0 ] || exit 1 ;;
  --selftest)
    model boot selftest || exit 1 ;;
  --end)
    [ $# -le 2 ] || exit 2
    [ $# -eq 2 ] && VARIANT=$2
    model "$VARIANT" end || exit 1 ;;
  *) echo "usage: boot-expected.sh --write [VARIANT]|--check|--selftest|--end [VARIANT]" >&2; exit 2 ;;
esac
exit 0
