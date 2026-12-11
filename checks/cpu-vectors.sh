#!/bin/bash
# checks/cpu-vectors.sh - the CPU vector rows (plan 02-04; CPU-01, CPU-02, D-19, D-21). Today: `--set mini`, the
# original hand-derived vectors (fixtures/cpu/mini-vectors.jsonl, docs/cpu/mini-vectors.md); `--set sample` (row
# cpu-vectors-sample, plan 02-06): the vendored SingleStepTests 65816 sample, 3,060 verbatim tests under G3
# (docs/decisions/G3-ssts65816.md), run through the same runner and ratchet; `--set full` (row cpu-vectors-full,
# scheduled lane only): the 512 files of the fetched full set (${SUPERFRIENDO_SSTS65816_DIR:-build/third-party/ssts-65816}/v1,
# fetched by scripts/ssts65816-fetch.sh), run file by file with `--no-pins`. A missing cache is exit 2 naming the
# fetch command, never a skip. Output: each runner line is re-emitted with the prefix `file=<name> ` (so no per-file
# line starts with `ran=`), then exactly one aggregate line `ran=<total> pass=<total> fail=<total> ratchet=<total>
# waived=<total> skipped=0`. The total of `ran` must be 5080400 (`ssts.count`) and `ratchet` must equal the sum of
# the manifest `tests` column over the files of unlisted opcodes (`cpu.ratchet`). checks/ssts65816-waivers.tsv
# lists waived (test, field) pairs; a waiver needs a primary-source proof and a stale one is `ssts.waiver-stale`.
# Runs the sanitized `superfriendo-cpu-vectors` (tests/core/cpu_vectors.c) with the vector file, the implemented-opcode
# ratchet (checks/cpu-implemented.txt) and the pinned counts (checks/cpu-vectors.pins) and passes the runner's
# `FAIL-REASON:` line through unchanged; a failing run without one gets `FAIL-REASON: cpu.vector-runner`.
# A passing run must print `skipped=0`, and its `ran=` count must equal the number of non-empty lines of the file
# (counted here with awk, independently of the runner's own count).
# `--control` copies the vector file into a mktemp -d, adds 1 modulo 65536 to the `a` value inside `final` of
# the first line whose opcode is listed in the ratchet (line 1 for the mini set; an unlisted opcode only has to
# fault, so corrupting its expectation would prove nothing) with awk, refuses an unchanged copy, runs the runner on the copy and must see `FAIL-REASON:
# cpu.vector-mismatch` with exit 1; this script then prints that line and exits 1.
# `--set full --control` copies v1/42.e.json into a temp dir, corrupts the `final` `a` of its first line and runs the
# runner on that one file; it must print `FAIL-REASON: cpu.vector-mismatch` with exit 1.
# Usage: cpu-vectors.sh --set NAME [--control] [--implemented PATH]. Exit 0 pass, 1 failure, 2 environment or usage.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

SET=""
CONTROL=0
IMPL=checks/cpu-implemented.txt
while [ $# -gt 0 ]; do
  case "$1" in
    --set) [ $# -ge 2 ] || { echo "usage: cpu-vectors.sh --set NAME [--control] [--implemented PATH]" >&2; exit 2; }
           SET=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    --implemented) [ $# -ge 2 ] || { echo "usage: cpu-vectors.sh --set NAME [--control] [--implemented PATH]" >&2; exit 2; }
                   IMPL=$2; shift 2 ;;
    *) echo "usage: cpu-vectors.sh --set NAME [--control] [--implemented PATH]" >&2; exit 2 ;;
  esac
done
case "$SET" in
  mini) VECTORS=fixtures/cpu/mini-vectors.jsonl ;;
  sample) VECTORS=fixtures/third-party/ssts-65816/sample.jsonl ;;
  full) VECTORS="" ;;
  *) echo "usage: cpu-vectors.sh --set mini|sample|full [--control] [--implemented PATH]" >&2; exit 2 ;;
esac
PINS=checks/cpu-vectors.pins
WAIVERS=checks/ssts65816-waivers.tsv
for f in ${VECTORS:+"$VECTORS"} "$IMPL" "$PINS"; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done
INCOMPLETE=$(awk '
  /^op=[0-9A-F][0-9A-F]$/ { count++ }
  /^pinned\.mini\.unimplemented=/ { mini = substr($0, index($0, "=") + 1); have_mini = 1 }
  /^pinned\.sample\.unimplemented=/ { sample = substr($0, index($0, "=") + 1); have_sample = 1 }
  END {
    missing = 256 - count
    if (missing < 0) missing = -missing
    bad_pins = (!have_mini || !have_sample || mini != "0" || sample != "0")
    printf "%d\n", missing + bad_pins
  }
' "$IMPL")
if [ "$INCOMPLETE" != 0 ]; then
  echo "FAIL-REASON: cpu.ratchet incomplete $INCOMPLETE"
  exit 1
fi
WAIVER_ARGS=""
case "$SET" in sample|full) [ -f "$WAIVERS" ] || { echo "ENV: $WAIVERS is missing" >&2; exit 2; }; WAIVER_ARGS="--waivers $WAIVERS" ;; esac
FULL_TESTS=5080400
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-cpuvec.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# shellcheck source=../scripts/lib/coretests.sh
. "$ROOT/scripts/lib/coretests.sh" || exit 2
coretests_build
RC=$?
[ "$RC" = 0 ] || exit "$RC"
BIN=$CPUVEC_BIN

# The control: add 1 modulo 65536 to the final `a` of the first line whose opcode is in the ratchet.
corrupt_first_listed() {  # IN OUT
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
       { print }' impl="$IMPL" "$IMPL" "$1" > "$2"
}

# The full set: 512 files run one by one, never pinned by a pins file; the totals are checked here.
run_full() {
  local cache=${SUPERFRIENDO_SSTS65816_DIR:-build/third-party/ssts-65816} manifest=fixtures/third-party/ssts-65816/MANIFEST.tsv
  local f base rrc first_reason="" total_ran=0 total_pass=0 total_fail=0 total_ratchet=0 total_waived=0 expect_unimpl line
  [ -f "$manifest" ] || { echo "ENV: $manifest is missing" >&2; return 2; }
  [ -d "$cache/v1" ] || { echo "ENV: the full vector set is not fetched ($cache/v1 is missing); run scripts/ssts65816-fetch.sh" >&2; return 2; }
  if [ "$CONTROL" = 1 ]; then
    [ -f "$cache/v1/42.e.json" ] || { echo "ENV: $cache/v1/42.e.json is missing; run scripts/ssts65816-fetch.sh" >&2; return 2; }
    corrupt_first_listed "$cache/v1/42.e.json" "$D/42.e.json" || return 2
    if cmp -s "$cache/v1/42.e.json" "$D/42.e.json"; then
      echo "FAIL-REASON: cpu.control-unchanged the control copy equals v1/42.e.json"; return 1
    fi
    ASAN_OPTIONS=abort_on_error=1 "$BIN" --vectors "$D/42.e.json" --implemented "$IMPL" --no-pins --set full $WAIVER_ARGS > "$D/ctl.out" 2> "$D/ctl.err"
    rrc=$?
    cat "$D/ctl.out"; cat "$D/ctl.err" >&2
    if [ "$rrc" = 1 ] && grep -q '^FAIL-REASON: cpu.vector-mismatch' "$D/ctl.out"; then return 1; fi
    echo "FAIL-REASON: cpu.control-passed the corrupted copy of 42.e.json did not report cpu.vector-mismatch (rc=$rrc)"
    return 1
  fi
  awk -F'\t' '!/^#/ && $1 ~ /^v1\// { print $1 "\t" $4 }' "$manifest" > "$D/files.tsv"
  [ "$(wc -l < "$D/files.tsv" | tr -d ' ')" = 512 ] || { echo "ENV: $manifest does not list 512 files" >&2; return 2; }
  expect_unimpl=$(awk -F'\t' 'FILENAME == impl { if ($0 ~ /^op=[0-9A-F][0-9A-F]$/) listed[substr($0, 4, 2)] = 1; next }
                       { n = split($1, parts, "/"); op = toupper(substr(parts[n], 1, 2)); if (!(op in listed)) sum += $2 }
                       END { print sum + 0 }' impl="$IMPL" "$IMPL" "$D/files.tsv")
  while IFS=$'\t' read -r f _; do
    base=${f#v1/}
    [ -f "$cache/$f" ] || { echo "ENV: $cache/$f is missing; run scripts/ssts65816-fetch.sh" >&2; return 2; }
    ASAN_OPTIONS=abort_on_error=1 "$BIN" --vectors "$cache/$f" --implemented "$IMPL" --no-pins --set full $WAIVER_ARGS > "$D/f.out" 2> "$D/f.err"
    rrc=$?
    cat "$D/f.err" >&2
    if [ "$rrc" = 2 ]; then cat "$D/f.out"; return 2; fi
    while IFS= read -r line; do
      case "$line" in
        FAIL-REASON:*) [ -n "$first_reason" ] || first_reason="$line (file $base)" ;;
        ran=*|trace_sha256=*) echo "file=$base $line" ;;
        *) echo "$line" ;;
      esac
    done < "$D/f.out"
    line=$(grep '^ran=' "$D/f.out" | head -n 1)
    if [ -n "$line" ]; then
      total_ran=$(( total_ran + $(printf '%s' "$line" | sed -n 's/^ran=\([0-9]*\) .*/\1/p') ))
      total_pass=$(( total_pass + $(printf '%s' "$line" | sed -n 's/.* pass=\([0-9]*\) .*/\1/p') ))
      total_fail=$(( total_fail + $(printf '%s' "$line" | sed -n 's/.* fail=\([0-9]*\) .*/\1/p') ))
      total_ratchet=$(( total_ratchet + $(printf '%s' "$line" | sed -n 's/.* ratchet=\([0-9]*\) .*/\1/p') ))
      total_waived=$(( total_waived + $(printf '%s' "$line" | sed -n 's/.* waived=\([0-9]*\) .*/\1/p') ))
    elif [ -z "$first_reason" ]; then
      first_reason="FAIL-REASON: cpu.vector-runner superfriendo-cpu-vectors exited $rrc without a summary (file $base)"
    fi
    if [ "$rrc" != 0 ] && [ -z "$first_reason" ]; then first_reason="FAIL-REASON: cpu.vector-runner superfriendo-cpu-vectors exited $rrc (file $base)"; fi
  done < "$D/files.tsv"
  echo "ran=$total_ran pass=$total_pass fail=$total_fail ratchet=$total_ratchet waived=$total_waived skipped=0"
  if [ -n "$first_reason" ]; then echo "$first_reason"; return 1; fi
  if [ "$total_ran" != "$FULL_TESTS" ]; then echo "FAIL-REASON: ssts.count the run covered $total_ran tests, the pinned set has $FULL_TESTS"; return 1; fi
  if [ "$total_ratchet" != "$expect_unimpl" ]; then
    echo "FAIL-REASON: cpu.ratchet $total_ratchet unlisted tests faulted, the manifest says $expect_unimpl belong to unlisted opcodes"; return 1
  fi
  echo "cpu-vectors: set full ran $total_ran tests, none skipped"
  return 0
}

if [ "$SET" = full ]; then
  run_full
  exit $?
fi

if [ "$CONTROL" = 1 ]; then
  corrupt_first_listed "$VECTORS" "$D/vectors" || exit 2
  if cmp -s "$VECTORS" "$D/vectors"; then
    echo "FAIL-REASON: cpu.control-unchanged the control copy equals the vector file"
    exit 1
  fi
  VECTORS=$D/vectors
fi

ASAN_OPTIONS=abort_on_error=1 "$BIN" --vectors "$VECTORS" --implemented "$IMPL" --pins "$PINS" --set "$SET" $WAIVER_ARGS > "$D/run.out" 2> "$D/run.err"
RRC=$?
cat "$D/run.out"
cat "$D/run.err" >&2
if [ "$RRC" = 2 ]; then exit 2; fi
if [ "$RRC" != 0 ]; then
  grep -q '^FAIL-REASON: ' "$D/run.out" || echo "FAIL-REASON: cpu.vector-runner superfriendo-cpu-vectors exited $RRC"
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
