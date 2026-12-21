#!/bin/bash
# scripts/gen-firstframe.sh - build the original first-frame guest images with the existing clang/C17 toolchain.
# Normal use writes every generated-only image under OUTPUT_DIR. The fixture-ledger runner supplies
# GSD_LEDGER_FIXTURE_ID and GSD_LEDGER_FIXTURE_PATH; in that mode this script writes only the exact row's
# image to the requested output file. The S0, cartridge, size and DMA generators are separate and untouched.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/first-frame/first-frame.spec"
CC=${CC:-clang}

if [ ! -f "$SPEC" ]; then
  echo 'gen-firstframe: first-frame spec is missing' >&2
  exit 2
fi
if ! command -v "$CC" >/dev/null 2>&1; then
  echo "gen-firstframe: C17 compiler is unavailable: $CC" >&2
  exit 2
fi

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-firstframe.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
printf 'compiler: ' >&2
"$CC" --version 2>/dev/null | sed -n '1p' >&2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic \
  -o "$TMP/gen-firstframe" "$ROOT/tools/gen-firstframe.c" || exit 2

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  [ "$#" -eq 1 ] || { echo 'gen-firstframe: ledger mode requires one output file' >&2; exit 2; }
  ID=${GSD_LEDGER_FIXTURE_ID:-}
  PATH_IN=${GSD_LEDGER_FIXTURE_PATH:-}
  case "$ID|$PATH_IN" in
    firstframe-nmi\|generated:firstframe-nmi.sfc) IMAGE=firstframe-nmi.sfc ;;
    firstframe-wai\|generated:firstframe-wai.sfc) IMAGE=firstframe-wai.sfc ;;
    firstframe-nmi-bright0\|generated:firstframe-nmi-bright0.sfc) IMAGE=firstframe-nmi-bright0.sfc ;;
    firstframe-nmi-never\|generated:firstframe-nmi-never.sfc) IMAGE=firstframe-nmi-never.sfc ;;
    firstframe-nmi-stp\|generated:firstframe-nmi-stp.sfc) IMAGE=firstframe-nmi-stp.sfc ;;
    firstframe-wai-control\|generated:firstframe-wai-control.sfc) IMAGE=firstframe-wai-control.sfc ;;
    *) echo "gen-firstframe: unknown fixture-ledger identity: $ID ($PATH_IN)" >&2; exit 2 ;;
  esac
  mkdir -p "$TMP/images" "$(dirname "$1")" || exit 2
  "$TMP/gen-firstframe" "$SPEC" "$TMP/images" || exit 2
  cp "$TMP/images/$IMAGE" "$1" || exit 2
  exit 0
fi

[ "$#" -eq 1 ] || { echo 'usage: scripts/gen-firstframe.sh OUTPUT_DIR' >&2; exit 2; }
mkdir -p "$1" || exit 2
"$TMP/gen-firstframe" "$SPEC" "$1"
