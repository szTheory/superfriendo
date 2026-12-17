#!/bin/bash
# scripts/gen-ppu.sh - build the original PPU data blobs with the repo C17 toolchain.
# Usage: gen-ppu.sh OUTDIR
# Normal use writes every known blob, ppu-<group>-assets.bin, under OUTDIR. The fixture-ledger runner supplies
# GSD_LEDGER_FIXTURE_ID and GSD_LEDGER_FIXTURE_PATH; in that mode this script writes only that row's blob to the
# requested output file and rejects any other identity with exit 2.
# Every blob is a pure function of its committed spec (fixtures/ppu-<group>/assets.spec): no clock, locale,
# random input or host path enters it. Needs only the C compiler.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
CC=${CC:-clang}

# id|generated path|committed spec|output name. Plans 58-03, 58-04, 60-02, 60-04 and 60-05 extend this list.
known_fixtures() {
  printf '%s\n' \
    'ppu-modes234-bg16|generated:ppu-modes234-bg16-assets.bin|fixtures/ppu-modes234-bg16/assets.spec|ppu-modes234-bg16-assets.bin' \
    'ppu-modes234-map64|generated:ppu-modes234-map64-assets.bin|fixtures/ppu-modes234-map64/assets.spec|ppu-modes234-map64-assets.bin' \
    'ppu-modes234-mosaic|generated:ppu-modes234-mosaic-assets.bin|fixtures/ppu-modes234-mosaic/assets.spec|ppu-modes234-mosaic-assets.bin' \
    'ppu-modes234-opt-left|generated:ppu-modes234-opt-left-assets.bin|fixtures/ppu-modes234-opt-left/assets.spec|ppu-modes234-opt-left-assets.bin' \
    'ppu-mode0-layers|generated:ppu-mode0-layers-assets.bin|fixtures/ppu-mode0-layers/assets.spec|ppu-mode0-layers-assets.bin' \
    'ppu-mode0-priority|generated:ppu-mode0-priority-assets.bin|fixtures/ppu-mode0-priority/assets.spec|ppu-mode0-priority-assets.bin' \
    'ppu-mode0-bg4sc|generated:ppu-mode0-bg4sc-assets.bin|fixtures/ppu-mode0-bg4sc/assets.spec|ppu-mode0-bg4sc-assets.bin' \
    'ppu-mode5-math|generated:ppu-mode5-math-assets.bin|fixtures/ppu-mode5-math/assets.spec|ppu-mode5-math-assets.bin' \
    'ppu-modes56-mosaic|generated:ppu-modes56-mosaic-assets.bin|fixtures/ppu-modes56-mosaic/assets.spec|ppu-modes56-mosaic-assets.bin' \
    'ppu-obj-rotation|generated:ppu-obj-rotation-assets.bin|fixtures/ppu-obj-rotation/assets.spec|ppu-obj-rotation-assets.bin' \
    'ppu-obj-limits|generated:ppu-obj-limits-assets.bin|fixtures/ppu-obj-limits/assets.spec|ppu-obj-limits-assets.bin' \
    'ppu-obj-priority|generated:ppu-obj-priority-assets.bin|fixtures/ppu-obj-priority/assets.spec|ppu-obj-priority-assets.bin' \
    'ppu-obj-hires|generated:ppu-obj-hires-assets.bin|fixtures/ppu-obj-hires/assets.spec|ppu-obj-hires-assets.bin' \
    'ppu-obj-direct|generated:ppu-obj-direct-assets.bin|fixtures/ppu-obj-direct/assets.spec|ppu-obj-direct-assets.bin'
}

command -v "$CC" >/dev/null 2>&1 || { echo "gen-ppu: C17 compiler is unavailable: $CC" >&2; exit 2; }

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-ppu.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TMP/gen-ppu" "$ROOT/tools/gen-ppu.c" || exit 2

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  [ "$#" -eq 1 ] || { echo 'gen-ppu: ledger mode requires one output file' >&2; exit 2; }
  ID=${GSD_LEDGER_FIXTURE_ID:-}
  PATH_IN=${GSD_LEDGER_FIXTURE_PATH:-}
  SPEC="" OUTNAME=""
  while IFS='|' read -r kid kpath kspec kout; do
    [ -n "$kid" ] || continue
    if [ "$kid" = "$ID" ] && [ "$kpath" = "$PATH_IN" ]; then
      SPEC=$kspec
      OUTNAME=$kout
      break
    fi
  done <<EOF
$(known_fixtures)
EOF
  [ -n "$SPEC" ] || { echo "gen-ppu: unknown fixture-ledger identity: $ID ($PATH_IN)" >&2; exit 2; }
  [ -f "$ROOT/$SPEC" ] || { echo "gen-ppu: spec is missing: $SPEC" >&2; exit 2; }
  mkdir -p "$TMP/out" "$(dirname "$1")" || exit 2
  "$TMP/gen-ppu" "$ROOT/$SPEC" "$TMP/out/$OUTNAME" || exit 2
  cp "$TMP/out/$OUTNAME" "$1" || exit 2
  exit 0
fi

[ "$#" -eq 1 ] || { echo 'usage: scripts/gen-ppu.sh OUTPUT_DIR' >&2; exit 2; }
mkdir -p "$1" || exit 2
while IFS='|' read -r kid kpath kspec kout; do
  [ -n "$kid" ] || continue
  [ -f "$ROOT/$kspec" ] || { echo "gen-ppu: spec is missing: $kspec" >&2; exit 2; }
  "$TMP/gen-ppu" "$ROOT/$kspec" "$1/$kout" || exit 2
done <<EOF
$(known_fixtures)
EOF
exit 0
