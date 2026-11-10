#!/bin/bash
# checks/cpu-vectors.sh - the CPU vector rows (plan 02-04; CPU-01, CPU-02, D-19, D-21). Today: `--set mini`, the
# original hand-derived vectors (fixtures/cpu/mini-vectors.jsonl, docs/cpu/mini-vectors.md); `--set sample` (row
# cpu-vectors-sample, plan 02-06): the vendored SingleStepTests 65816 sample, 3,060 verbatim tests under G3
# (docs/decisions/G3-ssts65816.md), run through the same runner and ratchet. Plan 02-06 also adds `--set full`.
# Runs the sanitized `xkq-cpu-vectors` (tests/core/cpu_vectors.c) with the vector file, the implemented-opcode
# ratchet (checks/cpu-implemented.txt) and the pinned counts (checks/cpu-vectors.pins) and passes the runner's
# `FAIL-REASON:` line through unchanged; a failing run without one gets `FAIL-REASON: cpu.vector-runner`.
# A passing run must print `skipped=0`, and its `ran=` count must equal the number of non-empty lines of the file
# (counted here with awk, independently of the runner's own count).
# `--control` copies the vector file into a mktemp -d, adds 1 modulo 65536 to the `a` value inside `final` of
# the first line whose opcode is listed in the ratchet (line 1 for the mini set; an unlisted opcode only has to
# fault, so corrupting its expectation would prove nothing) with awk, refuses an unchanged copy, runs the runner on the copy and must see `FAIL-REASON:
# cpu.vector-mismatch` with exit 1; this script then prints that line and exits 1.
# Usage: cpu-vectors.sh --set NAME [--control]. Exit 0 pass, 1 failure, 2 environment or usage.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

SET=""
CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --set) [ $# -ge 2 ] || { echo "usage: cpu-vectors.sh --set NAME [--control]" >&2; exit 2; }
           SET=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: cpu-vectors.sh --set NAME [--control]" >&2; exit 2 ;;
  esac
done
case "$SET" in
  mini) VECTORS=fixtures/cpu/mini-vectors.jsonl ;;
  sample) VECTORS=fixtures/third-party/ssts-65816/sample.jsonl ;;
  *) echo "usage: cpu-vectors.sh --set mini|sample [--control]" >&2; exit 2 ;;
esac
IMPL=checks/cpu-implemented.txt
PINS=checks/cpu-vectors.pins
for f in "$VECTORS" "$IMPL" "$PINS"; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-cpuvec.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# shellcheck source=../scripts/lib/coretests.sh
. "$ROOT/scripts/lib/coretests.sh" || exit 2
coretests_build
RC=$?
[ "$RC" = 0 ] || exit "$RC"
BIN=$CPUVEC_BIN

if [ "$CONTROL" = 1 ]; then
  awk 'FILENAME == impl { if ($0 ~ /^op=[0-9A-F][0-9A-F]$/) listed[substr($0, 4, 2)] = 1; next }
       !done {
         k = index($0, "\"name\": \"")
         if (k > 0 && (toupper(substr($0, k + 9, 2)) in listed)) {
           k = index($0, "\"final\"")
           head = substr($0, 1, k - 1); rest = substr($0, k)
           if (match(rest, /"a": [0-9]+/)) {
             v = substr(rest, RSTART + 5, RLENGTH - 5) + 0
             rest = substr(rest, 1, RSTART + 4) ((v + 1) % 65536) substr(rest, RSTART + RLENGTH)
           }
           $0 = head rest; done = 1
         }
       }
       { print }' impl="$IMPL" "$IMPL" "$VECTORS" > "$D/vectors" || exit 2
  if cmp -s "$VECTORS" "$D/vectors"; then
    echo "FAIL-REASON: cpu.control-unchanged the control copy equals the vector file"
    exit 1
  fi
  VECTORS=$D/vectors
fi

ASAN_OPTIONS=abort_on_error=1 "$BIN" --vectors "$VECTORS" --implemented "$IMPL" --pins "$PINS" --set "$SET" > "$D/run.out" 2> "$D/run.err"
RRC=$?
cat "$D/run.out"
cat "$D/run.err" >&2
if [ "$RRC" = 2 ]; then exit 2; fi
if [ "$RRC" != 0 ]; then
  grep -q '^FAIL-REASON: ' "$D/run.out" || echo "FAIL-REASON: cpu.vector-runner xkq-cpu-vectors exited $RRC"
  exit 1
fi
if [ "$CONTROL" = 1 ]; then
  echo "FAIL-REASON: cpu.control-passed the corrupted copy passed"
  exit 1
fi
grep -q '^ran=[0-9][0-9]* .* skipped=0$' "$D/run.out" || { echo "FAIL-REASON: cpu.vector-count the summary line is missing or reports skipped tests"; exit 1; }
RAN=$(sed -n 's/^ran=\([0-9][0-9]*\) .*/\1/p' "$D/run.out")
LINES=$(awk 'NF { n++ } END { print n + 0 }' "$VECTORS")
[ "$RAN" = "$LINES" ] || { echo "FAIL-REASON: cpu.vector-count ran=$RAN but the file has $LINES non-empty lines"; exit 1; }
echo "cpu-vectors: set $SET ran $RAN tests, none skipped"
exit 0
