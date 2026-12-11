#!/bin/bash
# scripts/gen-boot-assets.sh - build the original boot-envelope scene blob with the repo C17 toolchain.
# Usage: gen-boot-assets.sh OUTFILE
# Writes one blob, boot-assets.bin, concatenating the generator parts in the fixed order declared by
# fixtures/boot/consts.inc (ASSET_*): bg_pal, obj_pal, bg_tiles, bg3_tiles, obj_row0, obj_row1,
# map1, map2, map3, oam, hdma. ASSET_SIZE = 7355 bytes.
# Also writes boot-brr.bin (9 bytes) beside OUTFILE from the spec's one `brr` line; it is never appended to
# the shared blob, so boot-assets.bin and the base ROM stay byte-identical (plan 32-04).
# Fixture-ledger mode (GSD_LEDGER_FIXTURE_ID / GSD_LEDGER_FIXTURE_PATH set) accepts only the one known identity.
# Needs only the C compiler; no cc65.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/boot/assets.spec"
CC=${CC:-clang}
EXPECTED=7355

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  case "${GSD_LEDGER_FIXTURE_ID:-}|${GSD_LEDGER_FIXTURE_PATH:-}" in
    boot-assets\|generated:boot-assets.bin) ;;
    *) echo "gen-boot-assets: unknown fixture-ledger identity: ${GSD_LEDGER_FIXTURE_ID:-} (${GSD_LEDGER_FIXTURE_PATH:-})" >&2; exit 2 ;;
  esac
fi
[ "$#" -eq 1 ] || { echo "usage: gen-boot-assets.sh OUTFILE" >&2; exit 2; }
[ -f "$SPEC" ] || { echo "gen-boot-assets: spec is missing" >&2; exit 2; }
command -v "$CC" >/dev/null 2>&1 || { echo "gen-boot-assets: C17 compiler is unavailable: $CC" >&2; exit 2; }

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-boot.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/art" || exit 2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TMP/art-gen" "$ROOT/tools/gen-boot-assets.c" || exit 2
"$TMP/art-gen" "$SPEC" "$TMP/art" || exit 1
mkdir -p "$(dirname "$1")" || exit 2
cat "$TMP/art/bg_pal.bin" "$TMP/art/obj_pal.bin" "$TMP/art/bg_tiles.bin" "$TMP/art/bg3_tiles.bin" \
    "$TMP/art/obj_row0.bin" "$TMP/art/obj_row1.bin" "$TMP/art/map1.bin" "$TMP/art/map2.bin" \
    "$TMP/art/map3.bin" "$TMP/art/oam.bin" "$TMP/art/hdma.bin" > "$1" || exit 2
[ "$(wc -c < "$1" | tr -d '[:space:]')" = "$EXPECTED" ] || { echo "gen-boot-assets: unexpected blob size (want $EXPECTED)" >&2; exit 1; }
BRR_OUT="$(dirname "$1")/boot-brr.bin"
cp "$TMP/art/brr.bin" "$BRR_OUT" || exit 2
[ "$(wc -c < "$BRR_OUT" | tr -d '[:space:]')" = 9 ] || { echo "gen-boot-assets: unexpected BRR size (want 9)" >&2; exit 1; }
exit 0
