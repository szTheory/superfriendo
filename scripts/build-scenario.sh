#!/bin/bash
# scripts/build-scenario.sh - build the original "Frog Hop" scenario ROM with the PINNED cc65 and write its
# replay recordings and identity record.
# Usage: build-scenario.sh [--out DIR]      (default build/scenario)
# Needs the pinned prefix from scripts/cc65-toolchain.sh --install (exit 2 with the install command when
# absent: never a skip). The assembler and linker are taken ONLY from the pinned prefix; a CA65/LD65
# environment override, or a pinned binary that does not match its identity record, fails with
# FAIL-REASON: cc65.binary-mismatch. A Homebrew or PATH ca65 is never consulted.
# Outputs under DIR: frog-hop.sfc, scenario-assets.bin, frog-hop.o, short.xkqr, full.xkqr, identity.txt
# The ROM is also sha256-pinned in fixtures/scenario/rom.sha256; checks/scenario-build.sh compares.
# Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SC="$ROOT/fixtures/scenario"
CC=${CC:-clang}
OUT="$ROOT/build/scenario"
while [ $# -gt 0 ]; do
  case "$1" in
    --out) [ $# -ge 2 ] || exit 2; OUT=$2; shift 2 ;;
    *) echo "usage: build-scenario.sh [--out DIR]" >&2; exit 2 ;;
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
command -v "$CC" >/dev/null 2>&1 || { echo "build-scenario: C17 compiler is unavailable: $CC" >&2; exit 2; }

mkdir -p "$OUT" || exit 2
OUT=$(cd "$OUT" && pwd -P) || exit 2
rm -f "$OUT/frog-hop.sfc" "$OUT/frog-hop.o" "$OUT/short.xkqr" "$OUT/full.xkqr" "$OUT/identity.txt"

/bin/bash "$ROOT/scripts/gen-scenario-assets.sh" "$OUT/scenario-assets.bin" || exit 1
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$OUT/sfc-header-fix" "$ROOT/tools/sfc-header-fix.c" || exit 2

"$CA65" --cpu 65816 -I "$SC" --bin-include-dir "$OUT" -o "$OUT/frog-hop.o" "$SC/frog-hop.s" || { echo "FAIL-REASON: scenario.assemble" >&2; exit 1; }
"$LD65" -C "$SC/link.cfg" -o "$OUT/frog-hop.sfc" "$OUT/frog-hop.o" || { echo "FAIL-REASON: scenario.link" >&2; exit 1; }
CHECKSUM=$("$OUT/sfc-header-fix" "$OUT/frog-hop.sfc") || { echo "FAIL-REASON: scenario.header-fix" >&2; exit 1; }
[ "$(wc -c < "$OUT/frog-hop.sfc" | tr -d '[:space:]')" = 32768 ] || { echo "FAIL-REASON: scenario.rom-size" >&2; exit 1; }
rm -f "$OUT/sfc-header-fix"

ROM_SHA=$(sha256_of "$OUT/frog-hop.sfc")
ROM_SIZE=32768

# ---- recordings in the repo replay format (consumer/recording.h): profile s0-ntsc-lorom, master-clock units
for run in short full; do
  END=$(/bin/bash "$ROOT/scripts/scenario-expected.sh" --end "$run") || exit 1
  {
    printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=%s\n---\n' \
      "$ROM_SHA" "$ROM_SIZE" "$END"
    /bin/bash "$ROOT/scripts/scenario-expected.sh" --events "$run" /dev/stdout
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
  printf 'source_sha256\t%s\n' "$(sha256_of "$SC/frog-hop.s")"
  printf 'consts_sha256\t%s\n' "$(sha256_of "$SC/consts.inc")"
  printf 'link_cfg_sha256\t%s\n' "$(sha256_of "$SC/link.cfg")"
  printf 'assets_blob_sha256\t%s\n' "$(sha256_of "$OUT/scenario-assets.bin")"
  printf 'assets_spec_sha256\t%s\n' "$(sha256_of "$SC/assets.spec")"
  printf 'inputs_spec_sha256\t%s\n' "$(sha256_of "$SC/inputs.spec")"
  printf 'recording_short_sha256\t%s\n' "$(sha256_of "$OUT/short.xkqr")"
  printf 'recording_full_sha256\t%s\n' "$(sha256_of "$OUT/full.xkqr")"
} > "$OUT/identity.txt" || exit 2
echo "scenario ROM: $OUT/frog-hop.sfc sha256=$ROM_SHA"
exit 0
