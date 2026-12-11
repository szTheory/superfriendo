#!/bin/bash
# scripts/scenario-expected.sh - derive (or verify) the committed expected values of the "Frog Hop" scenario.
# Usage: scenario-expected.sh --write | --check | --events RUN OUTFILE | --end RUN
# The values come only from tools/scenario-model.c (the authored game rules) applied to
# fixtures/scenario/{consts.inc,inputs.spec,assets.spec}. No emulator, ROM or cc65 is involved, so this
# runs anywhere the C17 compiler does. --check fails (exit 1, FAIL-REASON: scenario.expected-stale) when a
# committed fixtures/scenario/expected-RUN.{expect,wram} differs from what the model derives now.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SC=${SCENARIO_DIR:-$ROOT/fixtures/scenario}   # SCENARIO_DIR is a test seam for the controls
CC=${CC:-clang}
RUNS="short full"

command -v "$CC" >/dev/null 2>&1 || { echo "scenario-expected: C17 compiler is unavailable: $CC" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-scenario-expected.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$T/model" "$ROOT/tools/scenario-model.c" || exit 2
model() { "$T/model" "$SC/consts.inc" "$SC/inputs.spec" "$SC/assets.spec" "$@"; }

case "${1:-}" in
  --write)
    for r in $RUNS; do
      model "$r" expect > "$SC/expected-$r.expect" || exit 1
      model "$r" wram > "$SC/expected-$r.wram" || exit 1
    done ;;
  --check)
    bad=0
    for r in $RUNS; do
      for kind in expect wram; do
        model "$r" "$kind" > "$T/$r.$kind" || exit 1
        if ! cmp -s "$T/$r.$kind" "$SC/expected-$r.$kind"; then
          echo "FAIL-REASON: scenario.expected-stale expected-$r.$kind differs from the model's derivation" >&2
          bad=1
        fi
      done
    done
    [ "$bad" = 0 ] || exit 1 ;;
  --events)
    [ $# -eq 3 ] || exit 2
    model "$2" events > "$3" || exit 1 ;;
  --end)
    [ $# -eq 2 ] || exit 2
    model "$2" end || exit 1 ;;
  *) echo "usage: scenario-expected.sh --write|--check|--events RUN OUTFILE|--end RUN" >&2; exit 2 ;;
esac
exit 0
