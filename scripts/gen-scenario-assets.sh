#!/bin/bash
# scripts/gen-scenario-assets.sh - build the original scenario asset blob with the repo C17 toolchain.
# Usage: gen-scenario-assets.sh OUTFILE
# Writes one blob, scenario-assets.bin, the concatenation (fixed offsets, see fixtures/scenario/consts.inc):
#   0 bg palette 32 | 32 obj palette 32 | 64 bg tiles 192 | 256 obj row0 128 | 384 obj row1 128 | 512 map 4096 | 4608 coin table 64 = 4672 B
# Fixture-ledger mode (GSD_LEDGER_FIXTURE_ID / GSD_LEDGER_FIXTURE_PATH set) accepts only the one known identity.
# Needs only the C compiler; no cc65.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/scenario/assets.spec"
CC=${CC:-clang}

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  case "${GSD_LEDGER_FIXTURE_ID:-}|${GSD_LEDGER_FIXTURE_PATH:-}" in
    scenario-assets\|generated:scenario-assets.bin) ;;
    *) echo "gen-scenario-assets: unknown fixture-ledger identity: ${GSD_LEDGER_FIXTURE_ID:-} (${GSD_LEDGER_FIXTURE_PATH:-})" >&2; exit 2 ;;
  esac
fi
[ "$#" -eq 1 ] || { echo "usage: gen-scenario-assets.sh OUTFILE" >&2; exit 2; }
[ -f "$SPEC" ] || { echo "gen-scenario-assets: spec is missing" >&2; exit 2; }
command -v "$CC" >/dev/null 2>&1 || { echo "gen-scenario-assets: C17 compiler is unavailable: $CC" >&2; exit 2; }

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-scenario.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/art" || exit 2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TMP/art-gen" "$ROOT/tools/gen-scenario-art.c" || exit 2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TMP/tab-gen" "$ROOT/tools/gen-scenario-tables.c" || exit 2
"$TMP/art-gen" "$SPEC" "$TMP/art" || exit 1
"$TMP/tab-gen" "$SPEC" "$TMP/coins.bin" || exit 1
mkdir -p "$(dirname "$1")" || exit 2
cat "$TMP/art/bg_pal.bin" "$TMP/art/obj_pal.bin" "$TMP/art/bg_tiles.bin" "$TMP/art/obj_row0.bin" \
    "$TMP/art/obj_row1.bin" "$TMP/art/map.bin" "$TMP/coins.bin" > "$1" || exit 2
[ "$(wc -c < "$1" | tr -d '[:space:]')" = 4672 ] || { echo "gen-scenario-assets: unexpected blob size" >&2; exit 1; }
exit 0
