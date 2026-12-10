#!/bin/bash
# scripts/build-boot.sh - build the original boot-envelope guest ROM with the PINNED cc65.
# Usage: build-boot.sh [--out DIR] [--variant NAME]
#   NAME one of boot | boot-wrong-handshake | boot-wrong-upload | boot-frame-control | boot-wrong-register
#   | boot-tile16 | boot-tile16-control | boot-mosaic | boot-mosaic-control | boot-live | boot-live-control.
#   (default build/boot, variant boot)
# Needs the pinned prefix from scripts/cc65-toolchain.sh --install (exit 2 with the install command when
# absent: never a skip). The assembler and linker are taken ONLY from the pinned prefix; a CA65/LD65
# environment override, or a pinned binary that does not match its identity record, fails with
# FAIL-REASON: cc65.binary-mismatch. A Homebrew or PATH ca65 is never consulted.
# Outputs under DIR: boot-guest.sfc, boot-assets.bin, boot-guest.o, identity.txt
# The ROM is sha256-pinned in fixtures/boot/rom.sha256; checks/boot-build.sh compares.
# Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SC="$ROOT/fixtures/boot"
CC=${CC:-clang}
OUT="$ROOT/build/boot"
VARIANT=boot
while [ $# -gt 0 ]; do
  case "$1" in
    --out) [ $# -ge 2 ] || exit 2; OUT=$2; shift 2 ;;
    --variant) [ $# -ge 2 ] || exit 2; VARIANT=$2; shift 2 ;;
    *) echo "usage: build-boot.sh [--out DIR] [--variant boot|boot-wrong-handshake|boot-wrong-upload|boot-frame-control|boot-wrong-register|boot-tile16|boot-tile16-control|boot-mosaic|boot-mosaic-control|boot-live|boot-live-control]" >&2; exit 2 ;;
  esac
done

DEFINE=""
case "$VARIANT" in
  boot) ;;
  boot-wrong-handshake) DEFINE="-D VARIANT_WRONG_HANDSHAKE" ;;
  boot-wrong-upload) DEFINE="-D VARIANT_WRONG_UPLOAD" ;;
  boot-frame-control) DEFINE="-D VARIANT_FRAME_CONTROL" ;;
  boot-wrong-register) DEFINE="-D VARIANT_WRONG_REGISTER" ;;
  boot-tile16) DEFINE="-D VARIANT_TILE16" ;;
  boot-tile16-control) DEFINE="-D VARIANT_TILE16 -D VARIANT_TILE16_CONTROL" ;;
  boot-mosaic) DEFINE="-D VARIANT_MOSAIC" ;;
  boot-mosaic-control) DEFINE="-D VARIANT_MOSAIC -D VARIANT_MOSAIC_CONTROL" ;;
  boot-live) DEFINE="-D VARIANT_LIVE" ;;
  boot-live-control) DEFINE="-D VARIANT_LIVE -D VARIANT_LIVE_CONTROL" ;;
  *) echo "build-boot.sh: unknown variant: $VARIANT (boot|boot-wrong-handshake|boot-wrong-upload|boot-frame-control|boot-wrong-register|boot-tile16|boot-tile16-control|boot-mosaic|boot-mosaic-control|boot-live|boot-live-control)" >&2; exit 2 ;;
esac

sha256_of() { shasum -a 256 "$1" | cut -d' ' -f1; }

# ---- pinned toolchain, never PATH. CA65/LD65 in the environment are overrides and must equal the pinned binaries.
ENV_CA65=${CA65:-} ENV_LD65=${LD65:-}
CA65=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || exit $?
LD65=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ld65) || exit $?
if { [ -n "$ENV_CA65" ] && [ "$ENV_CA65" != "$CA65" ]; } || { [ -n "$ENV_LD65" ] && [ "$ENV_LD65" != "$LD65" ]; }; then
  echo "FAIL-REASON: cc65.binary-mismatch an override names a binary other than the pinned $CA65 / $LD65" >&2
  exit 1
fi
command -v "$CC" >/dev/null 2>&1 || { echo "build-boot: C17 compiler is unavailable: $CC" >&2; exit 2; }

mkdir -p "$OUT" || exit 2
OUT=$(cd "$OUT" && pwd -P) || exit 2
rm -f "$OUT/boot-guest.sfc" "$OUT/boot-guest.o" "$OUT/boot.xkqr" "$OUT/$VARIANT.xkqr" "$OUT/identity.txt"

/bin/bash "$ROOT/scripts/gen-boot-assets.sh" "$OUT/boot-assets.bin" || exit 1
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$OUT/sfc-header-fix" "$ROOT/tools/sfc-header-fix.c" || exit 2

# shellcheck disable=SC2086
"$CA65" --cpu 65816 -I "$SC" --bin-include-dir "$OUT" $DEFINE -o "$OUT/boot-guest.o" "$SC/boot-guest.s" \
  || { echo "FAIL-REASON: boot.assemble" >&2; exit 1; }
"$LD65" -C "$SC/link.cfg" -o "$OUT/boot-guest.sfc" "$OUT/boot-guest.o" || { echo "FAIL-REASON: boot.link" >&2; exit 1; }
CHECKSUM=$("$OUT/sfc-header-fix" "$OUT/boot-guest.sfc") || { echo "FAIL-REASON: boot.header-fix" >&2; exit 1; }
[ "$(wc -c < "$OUT/boot-guest.sfc" | tr -d '[:space:]')" = 32768 ] || { echo "FAIL-REASON: boot.rom-size" >&2; exit 1; }
rm -f "$OUT/sfc-header-fix"

ROM_SHA=$(sha256_of "$OUT/boot-guest.sfc")
ROM_SIZE=32768

# ---- recording in the repo replay format (consumer/recording.h): profile s0-ntsc-lorom, master-clock units.
# The positive variants (boot, boot-tile16, boot-mosaic, boot-live, boot-live-control) have no input events;
# the model derives the end. Control variants (wrong-handshake, etc.) build a ROM and identity record but
# write no recording.
RECORDING_SHA=""
case "$VARIANT" in
  boot|boot-tile16|boot-mosaic|boot-live|boot-live-control)
    END=$(/bin/bash "$ROOT/scripts/boot-expected.sh" --end "$VARIANT") || exit 1
    printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=%s\n---\n' \
      "$ROM_SHA" "$ROM_SIZE" "$END" > "$OUT/$VARIANT.xkqr" || exit 2
    RECORDING_SHA=$(sha256_of "$OUT/$VARIANT.xkqr")
    ;;
esac

{
  printf 'rom_sha256\t%s\n' "$ROM_SHA"
  printf 'rom_bytes\t%s\n' "$ROM_SIZE"
  printf 'header_%s\n' "$CHECKSUM"
  printf 'variant\t%s\n' "$VARIANT"
  printf 'ca65_path\t%s\n' "$CA65"
  printf 'ld65_path\t%s\n' "$LD65"
  printf 'ca65_sha256\t%s\n' "$(sha256_of "$CA65")"
  printf 'ld65_sha256\t%s\n' "$(sha256_of "$LD65")"
  printf 'ca65_version\t%s\n' "$("$CA65" --version 2>&1)"
  printf 'pin_identity_sha256\t%s\n' "$(sha256_of "$(dirname "$CA65")/../identity.tsv")"
  printf 'source_sha256\t%s\n' "$(sha256_of "$SC/boot-guest.s")"
  printf 'consts_sha256\t%s\n' "$(sha256_of "$SC/consts.inc")"
  printf 'link_cfg_sha256\t%s\n' "$(sha256_of "$SC/link.cfg")"
  printf 'assets_blob_sha256\t%s\n' "$(sha256_of "$OUT/boot-assets.bin")"
  printf 'assets_spec_sha256\t%s\n' "$(sha256_of "$SC/assets.spec")"
  printf 'inputs_spec_sha256\t%s\n' "$(sha256_of "$SC/inputs.spec")"
  if [ -n "$RECORDING_SHA" ]; then printf 'recording_sha256\t%s\n' "$RECORDING_SHA"; fi
} > "$OUT/identity.txt" || exit 2
echo "boot ROM: $OUT/boot-guest.sfc variant=$VARIANT sha256=$ROM_SHA"
exit 0
