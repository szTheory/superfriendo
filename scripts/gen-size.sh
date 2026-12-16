#!/bin/bash
# scripts/gen-size.sh - build the original size-and-mapping images with the existing clang/C17 toolchain.
# Normal use writes every generated-only image under OUTPUT_DIR. The fixture-ledger runner supplies
# GSD_LEDGER_FIXTURE_ID and GSD_LEDGER_FIXTURE_PATH; in that mode this script writes only the exact row's
# image to the requested output file. The S0 and cartridge generators are separate and untouched.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/size/diag-size.spec"
CC=${CC:-clang}

if [ ! -f "$SPEC" ]; then
  echo 'gen-size: size spec is missing' >&2
  exit 2
fi
if ! command -v "$CC" >/dev/null 2>&1; then
  echo "gen-size: C17 compiler is unavailable: $CC" >&2
  exit 2
fi

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-size.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
printf 'compiler: ' >&2
"$CC" --version 2>/dev/null | sed -n '1p' >&2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic \
  -o "$TMP/gen-size" "$ROOT/tools/gen-size.c" || exit 2

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  [ "$#" -eq 1 ] || { echo 'gen-size: ledger mode requires one output file' >&2; exit 2; }
  ID=${GSD_LEDGER_FIXTURE_ID:-}
  PATH_IN=${GSD_LEDGER_FIXTURE_PATH:-}
  case "$ID|$PATH_IN" in
    size-diag-3m\|generated:diag-size-3m.sfc) IMAGE=diag-size-3m.sfc ;;
    size-diag-3m-copier\|generated:diag-size-3m-copier.sfc) IMAGE=diag-size-3m-copier.sfc ;;
    size-diag-shape\|generated:diag-size-shape.sfc) IMAGE=diag-size-shape.sfc ;;
    *) echo "gen-size: unknown fixture-ledger identity: $ID ($PATH_IN)" >&2; exit 2 ;;
  esac
  mkdir -p "$TMP/images" "$(dirname "$1")" || exit 2
  "$TMP/gen-size" "$SPEC" "$TMP/images" || exit 2
  cp "$TMP/images/$IMAGE" "$1" || exit 2
  exit 0
fi

[ "$#" -eq 1 ] || { echo 'usage: scripts/gen-size.sh OUTPUT_DIR' >&2; exit 2; }
mkdir -p "$1" || exit 2
"$TMP/gen-size" "$SPEC" "$1"
