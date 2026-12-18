#!/bin/bash
# scripts/gen-dma.sh - build the original DMA address-adjust images with the existing clang/C17 toolchain.
# Normal use writes every generated-only image under OUTPUT_DIR. The fixture-ledger runner supplies
# GSD_LEDGER_FIXTURE_ID and GSD_LEDGER_FIXTURE_PATH; in that mode this script writes only the exact row's
# image to the requested output file. The S0, cartridge and size generators are separate and untouched.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/dma/dma-diag.spec"
CC=${CC:-clang}

if [ ! -f "$SPEC" ]; then
  echo 'gen-dma: DMA spec is missing' >&2
  exit 2
fi
if ! command -v "$CC" >/dev/null 2>&1; then
  echo "gen-dma: C17 compiler is unavailable: $CC" >&2
  exit 2
fi

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-dma.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
printf 'compiler: ' >&2
"$CC" --version 2>/dev/null | sed -n '1p' >&2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic \
  -o "$TMP/gen-dma" "$ROOT/tools/gen-dma.c" || exit 2

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  [ "$#" -eq 1 ] || { echo 'gen-dma: ledger mode requires one output file' >&2; exit 2; }
  ID=${GSD_LEDGER_FIXTURE_ID:-}
  PATH_IN=${GSD_LEDGER_FIXTURE_PATH:-}
  case "$ID|$PATH_IN" in
    dma-diag-fixed-vram\|generated:diag-dma-fixed-vram.sfc) IMAGE=diag-dma-fixed-vram.sfc ;;
    dma-diag-fixed-oam\|generated:diag-dma-fixed-oam.sfc) IMAGE=diag-dma-fixed-oam.sfc ;;
    dma-diag-decrement\|generated:diag-dma-decrement.sfc) IMAGE=diag-dma-decrement.sfc ;;
    *) echo "gen-dma: unknown fixture-ledger identity: $ID ($PATH_IN)" >&2; exit 2 ;;
  esac
  mkdir -p "$TMP/images" "$(dirname "$1")" || exit 2
  "$TMP/gen-dma" "$SPEC" "$TMP/images" || exit 2
  cp "$TMP/images/$IMAGE" "$1" || exit 2
  exit 0
fi

[ "$#" -eq 1 ] || { echo 'usage: scripts/gen-dma.sh OUTPUT_DIR' >&2; exit 2; }
mkdir -p "$1" || exit 2
"$TMP/gen-dma" "$SPEC" "$1"
