#!/bin/bash
# scripts/gen-s0.sh - build the original S0 images with the existing clang/C17 toolchain.
# Normal use writes every generated-only image under OUTPUT_DIR. The fixture-ledger
# runner supplies GSD_LEDGER_FIXTURE_ID and GSD_LEDGER_FIXTURE_PATH; in that mode
# this script writes only the exact row's image to the requested output file.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/s0/diag-s0.spec"
CC=${CC:-clang}

if [ ! -f "$SPEC" ]; then
  echo 'gen-s0: diagnostic spec is missing' >&2
  exit 2
fi
if ! command -v "$CC" >/dev/null 2>&1; then
  echo "gen-s0: C17 compiler is unavailable: $CC" >&2
  exit 2
fi

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-s0.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
printf 'compiler: ' >&2
"$CC" --version 2>/dev/null | sed -n '1p' >&2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic \
  -o "$TMP/gen-s0" "$ROOT/tools/gen-s0.c" || exit 2

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  [ "$#" -eq 1 ] || { echo 'gen-s0: ledger mode requires one output file' >&2; exit 2; }
  ID=${GSD_LEDGER_FIXTURE_ID:-}
  PATH_IN=${GSD_LEDGER_FIXTURE_PATH:-}
  case "$ID|$PATH_IN" in
    s0-diag-pass\|generated:diag-s0-pass.sfc) IMAGE=diag-s0-pass.sfc ;;
    s0-diag-fail\|generated:diag-s0-fail.sfc) IMAGE=diag-s0-fail.sfc ;;
    s0-diag-copier\|generated:diag-s0-copier.sfc) IMAGE=diag-s0-copier.sfc ;;
    s0-diag-nonpow2\|generated:diag-s0-nonpow2.sfc) IMAGE=diag-s0-nonpow2.sfc ;;
    s0-diag-region-ambiguous\|generated:diag-s0-region-ambiguous.sfc) IMAGE=diag-s0-region-ambiguous.sfc ;;
    s0-diag-region-0d\|generated:diag-s0-region-0d.sfc) IMAGE=diag-s0-region-0d.sfc ;;
    s0-diag-region-ff\|generated:diag-s0-region-ff.sfc) IMAGE=diag-s0-region-ff.sfc ;;
    *) echo "gen-s0: unknown fixture-ledger identity: $ID ($PATH_IN)" >&2; exit 2 ;;
  esac
  mkdir -p "$TMP/images" "$(dirname "$1")" || exit 2
  "$TMP/gen-s0" "$SPEC" "$TMP/images" || exit 2
  cp "$TMP/images/$IMAGE" "$1" || exit 2
  exit 0
fi

[ "$#" -eq 1 ] || { echo 'usage: scripts/gen-s0.sh OUTPUT_DIR' >&2; exit 2; }
mkdir -p "$1" || exit 2
"$TMP/gen-s0" "$SPEC" "$1"
