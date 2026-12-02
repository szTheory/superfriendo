#!/bin/bash
# scripts/build-prism.sh - build the original "Prism Pad" ROM with the PINNED cc65 and write its
# replay recordings and identity record.
# Usage: build-prism.sh [--out DIR]      (default build/prism-pad)
# Needs the pinned prefix from scripts/cc65-toolchain.sh --install (exit 2 with the install command when
# absent: never a skip). The assembler and linker are taken ONLY from the pinned prefix; a CA65/LD65
# environment override, or a pinned binary that does not match its identity record, fails with
# FAIL-REASON: cc65.binary-mismatch. A Homebrew or PATH ca65 is never consulted.
# Outputs under DIR: prism-pad.sfc, prism-assets.bin, prism-pad.o, short.xkqr, wm.xkqr, hd.xkqr, m7.xkqr, identity.txt
# The ROM is also sha256-pinned in fixtures/prism-pad/rom.sha256; checks/prism-build.sh (plan 09-07) compares.
# Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
PD="$ROOT/fixtures/prism-pad"
CC=${CC:-clang}
OUT="$ROOT/build/prism-pad"
while [ $# -gt 0 ]; do
  case "$1" in
    --out) [ $# -ge 2 ] || exit 2; OUT=$2; shift 2 ;;
    *) echo "usage: build-prism.sh [--out DIR]" >&2; exit 2 ;;
  esac
done

sha256_of() { shasum -a 256 "$1" | cut -d' ' -f1; }

# ---- pinned toolchain, never PATH. CA65/LD65 in the environment are overrides and must equal the pinned binaries.
ENV_CA65=${CA65:-} ENV_LD65=${LD65:-}
CA65=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || exit $?
LD65=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ld65) || exit $?
if { [ -n "$ENV_CA65" ] && [ "$ENV_CA65" != "$CA65" ]; } || { [ -n "$ENV_LD65" ] && [ "$ENV_LD65" != "$LD65" ]; }; then
  echo "FAIL-REASON: cc65.binary-mismatch an override names a binary other than the pinned $CA65 / $LD65" >&2
  exit 1
fi
command -v "$CC" >/dev/null 2>&1 || { echo "build-prism: C17 compiler is unavailable: $CC" >&2; exit 2; }

mkdir -p "$OUT" || exit 2
OUT=$(cd "$OUT" && pwd -P) || exit 2
rm -f "$OUT/prism-pad.sfc" "$OUT/prism-pad.o" "$OUT/short.xkqr" "$OUT/wm.xkqr" "$OUT/hd.xkqr" "$OUT/m7.xkqr" "$OUT/identity.txt"

/bin/bash "$ROOT/scripts/gen-prism-assets.sh" "$OUT/prism-assets.bin" || exit 1
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$OUT/sfc-header-fix" "$ROOT/tools/sfc-header-fix.c" || exit 2

"$CA65" --cpu 65816 -I "$PD" --bin-include-dir "$OUT" -o "$OUT/prism-pad.o" "$PD/prism-pad.s" || { echo "FAIL-REASON: prism.assemble" >&2; exit 1; }
"$LD65" -C "$PD/link.cfg" -o "$OUT/prism-pad.sfc" "$OUT/prism-pad.o" || { echo "FAIL-REASON: prism.link" >&2; exit 1; }
CHECKSUM=$("$OUT/sfc-header-fix" "$OUT/prism-pad.sfc") || { echo "FAIL-REASON: prism.header-fix" >&2; exit 1; }
[ "$(wc -c < "$OUT/prism-pad.sfc" | tr -d '[:space:]')" = 32768 ] || { echo "FAIL-REASON: prism.rom-size" >&2; exit 1; }
rm -f "$OUT/sfc-header-fix"

ROM_SHA=$(sha256_of "$OUT/prism-pad.sfc")
ROM_SIZE=32768

# ---- recordings in the repo replay format (consumer/recording.h): profile s0-ntsc-lorom, master-clock units
for run in short wm hd m7; do
  END=$(/bin/bash "$ROOT/scripts/prism-expected.sh" --end "$run") || exit 1
  {
    printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=%s\n---\n' \
      "$ROM_SHA" "$ROM_SIZE" "$END"
    /bin/bash "$ROOT/scripts/prism-expected.sh" --events "$run" /dev/stdout
  } > "$OUT/$run.xkqr" || exit 1
done

{
  printf 'rom_sha256\t%s\n' "$ROM_SHA"
  printf 'rom_bytes\t%s\n' "$ROM_SIZE"
  printf 'header_%s\n' "$CHECKSUM"
  printf 'ca65_path\t%s\n' "$CA65"
  printf 'ld65_path\t%s\n' "$LD65"
  printf 'ca65_sha256\t%s\n' "$(sha256_of "$CA65")"
  printf 'ld65_sha256\t%s\n' "$(sha256_of "$LD65")"
  printf 'ca65_version\t%s\n' "$("$CA65" --version 2>&1)"
  printf 'pin_identity_sha256\t%s\n' "$(sha256_of "$(dirname "$CA65")/../identity.tsv")"
  printf 'source_sha256\t%s\n' "$(sha256_of "$PD/prism-pad.s")"
  printf 'consts_sha256\t%s\n' "$(sha256_of "$PD/consts.inc")"
  printf 'link_cfg_sha256\t%s\n' "$(sha256_of "$PD/link.cfg")"
  printf 'assets_blob_sha256\t%s\n' "$(sha256_of "$OUT/prism-assets.bin")"
  printf 'assets_spec_sha256\t%s\n' "$(sha256_of "$PD/assets.spec")"
  printf 'inputs_spec_sha256\t%s\n' "$(sha256_of "$PD/inputs.spec")"
  for r in short wm hd m7; do printf 'recording_%s_sha256\t%s\n' "$r" "$(sha256_of "$OUT/$r.xkqr")"; done
} > "$OUT/identity.txt" || exit 2
echo "prism ROM: $OUT/prism-pad.sfc sha256=$ROM_SHA"
exit 0
