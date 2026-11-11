#!/bin/bash
# checks/s0-source.sh - source-owned S0 guest image contract (MAC-01, MAC-06).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

TARGET_TEST='S0 source emits distinct guest PASS and FAIL images'
T=$(mktemp -d "${TMPDIR:-/tmp}/xkq-s0-source.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

guest_pair_exists() {
  OUT=$T/out
  mkdir -p "$OUT" || return 1
  [ -f scripts/gen-s0.sh ] || { echo 'generator script has not been created' > "$T/detail"; return 1; }
  /bin/bash scripts/gen-s0.sh "$OUT" > "$T/generator.log" 2>&1 || { cp "$T/generator.log" "$T/detail"; return 1; }
  [ -s "$OUT/diag-s0-pass.sfc" ] && [ -s "$OUT/diag-s0-fail.sfc" ] || {
    echo 'generator did not emit both guest image variants' > "$T/detail"
    return 1
  }
  cmp -s "$OUT/diag-s0-pass.sfc" "$OUT/diag-s0-fail.sfc" && {
    echo 'PASS and FAIL images are byte-identical' > "$T/detail"
    return 1
  }
}

case "${1:-}" in
  --tdd)
    [ "$#" -eq 1 ] || exit 2
    printf 'TAP version 13\n1..1\n'
    if guest_pair_exists; then
      printf 'ok 1 - %s\n' "$TARGET_TEST"
      exit 0
    fi
    printf 'not ok 1 - %s\n' "$TARGET_TEST"
    if [ -f "$T/detail" ]; then sed 's/^/# /' "$T/detail"; fi
    exit 1
    ;;
  *)
    echo 'usage: checks/s0-source.sh --tdd' >&2
    exit 2
    ;;
esac
