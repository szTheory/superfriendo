#!/bin/bash
# checks/cpu-tables-repro.sh - the generated CPU opcode tables are byte-reproducible and current (D-18, CPU-01).
# Generates c/core/cpu_tables.inc twice with scripts/gen-cpu-tables.sh into CHECK_OUT/cpu-tables/, requires the
# two to be byte-identical (cpu-tables.nonrepro), requires the first to equal the committed c/core/cpu_tables.inc
# (cpu-tables.stale: regenerate with scripts/gen-cpu-tables.sh c/core/cpu_tables.inc), and refuses a committed file
# with 256 or more 0x-plus-two-hex-digit literals (cpu-tables.hex-heavy: the rights detector flags 2048 per file
# and this file has no original-ledger exemption, so the generator must keep emitting decimal). `--control` flips
# one byte of the second generation and must fail with cpu-tables.nonrepro (exit 1). Failures print
# `FAIL-REASON: TOKEN detail`; exit 0 pass, 1 failure, 2 environment or usage.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: cpu-tables-repro.sh [--control]" >&2; exit 2 ;;
esac

if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-cputables.XXXXXX") || exit 2
  trap 'rm -rf "$D"' EXIT
else
  mkdir -p "$CHECK_OUT/cpu-tables" || exit 2
  D="$CHECK_OUT/cpu-tables"
fi

/bin/bash scripts/gen-cpu-tables.sh "$D/a.inc" 2> "$D/gen.log" || { echo "ENV: scripts/gen-cpu-tables.sh failed, see $D/gen.log" >&2; exit 2; }
/bin/bash scripts/gen-cpu-tables.sh "$D/b.inc" 2>> "$D/gen.log" || { echo "ENV: scripts/gen-cpu-tables.sh failed, see $D/gen.log" >&2; exit 2; }
if [ "$CONTROL" = 1 ]; then
  printf '\377' | dd of="$D/b.inc" bs=1 seek=31 conv=notrunc 2>/dev/null   # one flipped byte
fi

if ! cmp -s "$D/a.inc" "$D/b.inc"; then
  echo "FAIL-REASON: cpu-tables.nonrepro two generator runs differ"
  exit 1
fi
if ! cmp -s "$D/a.inc" c/core/cpu_tables.inc; then
  echo "FAIL-REASON: cpu-tables.stale run scripts/gen-cpu-tables.sh c/core/cpu_tables.inc"
  exit 1
fi
# 0x plus two hex digits followed by a non-hex character, the shape check-rights.sh detector (d) counts
HEX=$(grep -o '0[xX][0-9A-Fa-f][0-9A-Fa-f][^0-9A-Fa-f]' c/core/cpu_tables.inc | wc -l | tr -d ' ')
if [ "$HEX" -ge 256 ]; then
  echo "FAIL-REASON: cpu-tables.hex-heavy $HEX two-digit hex literals in c/core/cpu_tables.inc, limit 255"
  exit 1
fi
SIZE=$(wc -c < "$D/a.inc" | tr -d ' ')
echo "cpu-tables-repro: two generator runs identical and equal to the committed c/core/cpu_tables.inc ($SIZE bytes, $HEX hex literals)"
