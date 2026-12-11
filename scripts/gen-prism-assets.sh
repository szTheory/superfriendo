#!/bin/bash
# scripts/gen-prism-assets.sh - build the original Prism Pad asset blob with the repo C17 toolchain.
# Usage: gen-prism-assets.sh OUTFILE
# Writes one blob, the concatenation (fixed offsets, see fixtures/prism-pad/consts.inc):
#   0 palette 32 | 32 bg tiles 160 | 192 bg1 map 2048 | 2240 bg2 map 2048 | 4288 m7 characters 320
#   | 4608 m7 map 4352 | 8960 hdma table 49 = 9009 B
# Fixture-ledger mode (GSD_LEDGER_FIXTURE_ID / GSD_LEDGER_FIXTURE_PATH set) accepts only the one known identity and
# refuses the PRISM_ASSETS_SPEC test seam, so a ledger row can never be satisfied by a substitute spec.
# Needs only the C compiler; no cc65.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/prism-pad/assets.spec"
CC=${CC:-clang}

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  case "${GSD_LEDGER_FIXTURE_ID:-}|${GSD_LEDGER_FIXTURE_PATH:-}" in
    prism-assets\|generated:prism-assets.bin) ;;
    *) echo "gen-prism-assets: unknown fixture-ledger identity: ${GSD_LEDGER_FIXTURE_ID:-} (${GSD_LEDGER_FIXTURE_PATH:-})" >&2; exit 2 ;;
  esac
  if [ "${PRISM_ASSETS_SPEC+x}" = x ]; then
    echo "gen-prism-assets: PRISM_ASSETS_SPEC is refused in fixture-ledger mode" >&2; exit 2
  fi
fi
[ "${PRISM_ASSETS_SPEC+x}" = x ] && SPEC=$PRISM_ASSETS_SPEC
[ "$#" -eq 1 ] || { echo "usage: gen-prism-assets.sh OUTFILE" >&2; exit 2; }
[ -f "$SPEC" ] || { echo "gen-prism-assets: spec is missing" >&2; exit 2; }
command -v "$CC" >/dev/null 2>&1 || { echo "gen-prism-assets: C17 compiler is unavailable: $CC" >&2; exit 2; }

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-prism.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/art" || exit 2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TMP/art-gen" "$ROOT/tools/gen-prism-art.c" || exit 2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TMP/tab-gen" "$ROOT/tools/gen-prism-tables.c" || exit 2
"$TMP/art-gen" "$SPEC" "$TMP/art" || exit 1
"$TMP/tab-gen" "$SPEC" "$TMP/hdma.bin" || exit 1
mkdir -p "$(dirname "$1")" || exit 2
cat "$TMP/art/pal.bin" "$TMP/art/bg_tiles.bin" "$TMP/art/bg1_map.bin" "$TMP/art/bg2_map.bin" \
    "$TMP/art/m7_pix.bin" "$TMP/art/m7_map.bin" "$TMP/hdma.bin" > "$1" || exit 2
[ "$(wc -c < "$1" | tr -d '[:space:]')" = 9009 ] || { echo "gen-prism-assets: unexpected blob size" >&2; rm -f "$1"; exit 1; }
exit 0
