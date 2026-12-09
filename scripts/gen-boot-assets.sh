#!/bin/bash
# scripts/gen-boot-assets.sh - build the original boot-envelope backdrop palette blob with the repo C17 toolchain.
# Usage: gen-boot-assets.sh OUTFILE
# Writes one blob, boot-assets.bin: the 32-byte CGRAM palette (entry 0 is the backdrop), see
# fixtures/boot/consts.inc (ASSET_BG_PAL = 0, ASSET_SIZE = 32).
# Fixture-ledger mode (GSD_LEDGER_FIXTURE_ID / GSD_LEDGER_FIXTURE_PATH set) accepts only the one known identity.
# Needs only the C compiler; no cc65.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/boot/assets.spec"
CC=${CC:-clang}

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  case "${GSD_LEDGER_FIXTURE_ID:-}|${GSD_LEDGER_FIXTURE_PATH:-}" in
    boot-assets\|generated:boot-assets.bin) ;;
    *) echo "gen-boot-assets: unknown fixture-ledger identity: ${GSD_LEDGER_FIXTURE_ID:-} (${GSD_LEDGER_FIXTURE_PATH:-})" >&2; exit 2 ;;
  esac
fi
[ "$#" -eq 1 ] || { echo "usage: gen-boot-assets.sh OUTFILE" >&2; exit 2; }
[ -f "$SPEC" ] || { echo "gen-boot-assets: spec is missing" >&2; exit 2; }
command -v "$CC" >/dev/null 2>&1 || { echo "gen-boot-assets: C17 compiler is unavailable: $CC" >&2; exit 2; }

TMP=$(mktemp -d "${TMPDIR:-/tmp}/xkq-gen-boot.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/art" || exit 2
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TMP/art-gen" "$ROOT/tools/gen-boot-assets.c" || exit 2
"$TMP/art-gen" "$SPEC" "$TMP/art" || exit 1
mkdir -p "$(dirname "$1")" || exit 2
cat "$TMP/art/bg_pal.bin" > "$1" || exit 2
[ "$(wc -c < "$1" | tr -d '[:space:]')" = 32 ] || { echo "gen-boot-assets: unexpected blob size" >&2; exit 1; }
exit 0
