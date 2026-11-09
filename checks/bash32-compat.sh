#!/bin/bash
# checks/bash32-compat.sh - the canonical command must run on stock macOS /bin/bash 3.2.
# For every scripts/*.sh, scripts/lib/*.sh and checks/*.sh: line 1 is exactly the shebang,
# `/bin/bash -n` parses it, and no non-comment line uses a bash-4-only construct.
# Prints `FAIL-REASON: TOKEN FILE[:LINE]` and exits 1 on a hit. `--control` scans a temp
# dir holding one planted offender and must fail with `bash32.construct`.
#
# This file must pass its own scan, so every pattern below is assembled from two
# fragments at run time: no complete construct appears literally in this source.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

PAT='(declare|typeset|local|readonly)[[:space:]]+-[a-zA-Z]*[A''n]'      # associative array or nameref
PAT="$PAT"'|(^|[^A-Za-z0-9_])(map''file|read''array|co''proc)([^A-Za-z0-9_]|$)'
PAT="$PAT"'|[$][{][A-Za-z0-9_]+[,^]'       # case-modifying expansion
PAT="$PAT"'|[&][>][>]|[|][&]|;;[&]'       # append-both redirect, pipe-stderr, case fallthrough
PAT="$PAT"'|(^|[^A-Za-z0-9_])wait[[:space:]]+-n([^A-Za-z0-9_]|$)'

scan_root() {  # $1 = root holding scripts/ and checks/ ; prints violations, returns 1 if any
  local root=$1 f hits=0 first rest hit
  for f in "$root"/scripts/*.sh "$root"/scripts/lib/*.sh "$root"/checks/*.sh; do
    [ -f "$f" ] || continue
    first=$(head -n 1 "$f")
    if [ "$first" != '#!/bin/bash' ]; then echo "FAIL-REASON: bash32.shebang $f"; hits=1; fi
    if ! /bin/bash -n "$f" 2>/dev/null; then echo "FAIL-REASON: bash32.syntax $f"; hits=1; fi
    hit=$(awk -v pat="$PAT" '/^[ \t]*#/ { next } $0 ~ pat { print FNR; exit }' "$f")
    if [ -n "$hit" ]; then echo "FAIL-REASON: bash32.construct $f:$hit"; hits=1; fi
  done
  [ "$hits" = 0 ]
}

if [ "${1:-}" = "--control" ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/sf-bash32.XXXXXX") || exit 2
  trap 'rm -rf "$D"' EXIT
  mkdir -p "$D/checks"
  { echo '#!/bin/bash'; printf 'declare %s planted\n' '-A'; } > "$D/checks/planted.sh"
  scan_root "$D" && { echo "control: planted offender was not detected"; exit 0; }
  exit 1
fi

[ $# -eq 0 ] || { echo "usage: bash32-compat.sh [--control]" >&2; exit 2; }
scan_root "$ROOT" || exit 1
echo "bash32-compat: scripts and checks parse under /bin/bash and use no bash-4 constructs"
