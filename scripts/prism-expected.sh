#!/bin/bash
# scripts/prism-expected.sh - derive (or verify) the committed expected values of the "Prism Pad" scenario.
# Usage: prism-expected.sh --write | --check | --events RUN OUTFILE | --end RUN
# The values come only from tools/prism-model.c (the authored game rules) applied to
# fixtures/prism-pad/{consts.inc,inputs.spec,assets.spec}. No emulator, ROM or cc65 is involved, so this
# runs anywhere the C17 compiler does. --check fails (exit 1, FAIL-REASON: scenario.expected-stale) when a
# committed fixtures/prism-pad/expected-RUN.expect differs from what the model derives now.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
PD=${PRISM_DIR:-$ROOT/fixtures/prism-pad}   # PRISM_DIR is a test seam for the controls
CC=${CC:-clang}
RUNS="short"

command -v "$CC" >/dev/null 2>&1 || { echo "prism-expected: C17 compiler is unavailable: $CC" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/xkq-prism-expected.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$T/model" "$ROOT/tools/prism-model.c" || exit 2
model() { "$T/model" "$PD/consts.inc" "$PD/inputs.spec" "$PD/assets.spec" "$@"; }

case "${1:-}" in
  --write)
    for r in $RUNS; do
      model "$r" expect > "$PD/expected-$r.expect" || exit $?
    done ;;
  --check)
    bad=0
    for r in $RUNS; do
      model "$r" expect > "$T/$r.expect" || exit $?
      if ! cmp -s "$T/$r.expect" "$PD/expected-$r.expect"; then
        echo "FAIL-REASON: scenario.expected-stale expected-$r.expect differs from the model's derivation" >&2
        bad=1
      fi
    done
    [ "$bad" = 0 ] || exit 1 ;;
  --events)
    [ $# -eq 3 ] || exit 2
    model "$2" events > "$3" || exit $? ;;
  --end)
    [ $# -eq 2 ] || exit 2
    model "$2" end || exit $? ;;
  *) echo "usage: prism-expected.sh --write|--check|--events RUN OUTFILE|--end RUN" >&2; exit 2 ;;
esac
exit 0
