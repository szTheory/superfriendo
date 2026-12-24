#!/bin/bash
# scripts/gen-apumix.sh - build the original apu-mix fixture images with the existing clang/C17 toolchain.
# Normal use writes every generated-only image under OUTPUT_DIR. The fixture-ledger runner supplies
# GSD_LEDGER_FIXTURE_ID and GSD_LEDGER_FIXTURE_PATH; in that mode this script writes only the exact row's
# image to the requested output file. The S0, size, DMA and first-frame generators are separate and untouched.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/apu-mix/apu-mix.spec"
CC=${CC:-clang}

if [ ! -f "$SPEC" ]; then
  echo 'gen-apumix: apu-mix spec is missing' >&2
  exit 2
fi
if ! command -v "$CC" >/dev/null 2>&1; then
  echo "gen-apumix: C17 compiler is unavailable: $CC" >&2
  exit 2
fi

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-apumix.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
printf 'compiler: ' >&2
"$CC" --version 2>/dev/null | sed -n '1p' >&2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic \
  -o "$TMP/gen-apumix" "$ROOT/tools/gen-apumix.c" || exit 2

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  [ "$#" -eq 1 ] || { echo 'gen-apumix: ledger mode requires one output file' >&2; exit 2; }
  ID=${GSD_LEDGER_FIXTURE_ID:-}
  PATH_IN=${GSD_LEDGER_FIXTURE_PATH:-}
  case "$ID|$PATH_IN" in
    apumix-dense\|generated:apumix-dense.sfc) IMAGE=apumix-dense.sfc ;;
    apumix-sparse\|generated:apumix-sparse.sfc) IMAGE=apumix-sparse.sfc ;;
    apumix-muted\|generated:apumix-muted.sfc) IMAGE=apumix-muted.sfc ;;
    *) echo "gen-apumix: unknown fixture-ledger identity: $ID ($PATH_IN)" >&2; exit 2 ;;
  esac
  mkdir -p "$TMP/images" "$(dirname "$1")" || exit 2
  "$TMP/gen-apumix" "$SPEC" "$TMP/images" || exit 2
  cp "$TMP/images/$IMAGE" "$1" || exit 2
  exit 0
fi

[ "$#" -eq 1 ] || { echo 'usage: scripts/gen-apumix.sh OUTPUT_DIR' >&2; exit 2; }
mkdir -p "$1" || exit 2
"$TMP/gen-apumix" "$SPEC" "$1"
