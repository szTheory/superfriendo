#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# scripts/build-web-save.sh - build the original save-view guest (fixtures/web-save/save-view.s) with the PINNED cc65.
# Usage: build-web-save.sh [--out DIR]      (default build/web-save)
# Needs the pinned prefix from scripts/cc65-toolchain.sh --install (exit 2 with the install command when
# absent: never a skip). The assembler and linker are taken ONLY from the pinned prefix; a CA65/LD65
# environment override, or a pinned binary that does not match its identity record, fails with
# FAIL-REASON: cc65.binary-mismatch. A Homebrew or PATH ca65 is never consulted.
# Output: DIR/save-view.sfc, exactly 32768 bytes, and a line with its sha256. The ROM is never committed.
# Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
CC=${CC:-clang}
OUT="$ROOT/build/web-save"
while [ $# -gt 0 ]; do
  case "$1" in
    --out) [ $# -ge 2 ] || exit 2; OUT=$2; shift 2 ;;
    *) echo "usage: build-web-save.sh [--out DIR]" >&2; exit 2 ;;
  esac
done

# ---- pinned toolchain, never PATH. CA65/LD65 in the environment are overrides and must equal the pinned binaries.
ENV_CA65=${CA65:-} ENV_LD65=${LD65:-}
CA65=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || exit $?
LD65=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ld65) || exit $?
if { [ -n "$ENV_CA65" ] && [ "$ENV_CA65" != "$CA65" ]; } || { [ -n "$ENV_LD65" ] && [ "$ENV_LD65" != "$LD65" ]; }; then
  echo "FAIL-REASON: cc65.binary-mismatch an override names a binary other than the pinned $CA65 / $LD65" >&2
  exit 1
fi
command -v "$CC" >/dev/null 2>&1 || { echo "build-web-save: C17 compiler is unavailable: $CC" >&2; exit 2; }

mkdir -p "$OUT" || exit 2
OUT=$(cd "$OUT" && pwd -P) || exit 2
rm -f "$OUT/save-view.sfc" "$OUT/save-view.o"

"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$OUT/sfc-header-fix" "$ROOT/tools/sfc-header-fix.c" || exit 2
"$CA65" --cpu 65816 -o "$OUT/save-view.o" "$ROOT/fixtures/web-save/save-view.s" ||
  { echo "FAIL-REASON: web-save.assemble" >&2; exit 1; }
"$LD65" -C "$ROOT/fixtures/scenario/link.cfg" -o "$OUT/save-view.sfc" "$OUT/save-view.o" ||
  { echo "FAIL-REASON: web-save.link" >&2; exit 1; }
"$OUT/sfc-header-fix" "$OUT/save-view.sfc" >/dev/null || { echo "FAIL-REASON: web-save.header-fix" >&2; exit 1; }
[ "$(wc -c < "$OUT/save-view.sfc" | tr -d '[:space:]')" = 32768 ] ||
  { echo "FAIL-REASON: web-save.rom-size" >&2; exit 1; }
rm -f "$OUT/sfc-header-fix" "$OUT/save-view.o"

echo "save-view ROM: $OUT/save-view.sfc sha256=$(shasum -a 256 "$OUT/save-view.sfc" | cut -d' ' -f1)"
exit 0
