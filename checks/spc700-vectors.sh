#!/bin/bash
# checks/spc700-vectors.sh - the SPC700 instruction core against the pinned SingleStepTests spc700 sample (plan 07-02;
# APU-01; G3 spc700, docs/decisions/G3-ssts-spc700.md). Builds tests/apu/spc700_vectors.c with c/apu/spc700.c
# sanitized (ASan + UBSan) into $CHECK_OUT/spc700 and runs the 2,048 vendored tests with the opcode ratchet
# (checks/spc700-ratchet.txt, all 256 opcodes) and the named waivers (checks/spc700-waivers.tsv, no rows today).
# Passes only with `ran=2048 pass=2048 fail=0 ratchet=2048 waived=0 skipped=0`; the number of tests is also counted
# here with awk, independently of the runner. A runner `FAIL-REASON:` line is passed through unchanged.
# Usage: spc700-vectors.sh [--control]. Exit 0 pass, 1 failure, 2 environment.
#   --control  three planted failures, each must exit 1 with its token or this script prints `spc700.control-misfire`:
#              1. one expectation corrupted (the final `a` of the first test +1)                 -> spc700.vector-mismatch
#              2. a copy of the core with one comparison changed (CMP carry `>=` to `>`)          -> spc700.vector-mismatch
#              3. a waiver row that nothing uses                                                  -> spc700.waiver-stale
#              then it prints the first inner FAIL-REASON line and exits 1.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: spc700-vectors.sh [--control]" >&2; exit 2 ;;
esac

SAMPLE=fixtures/third-party/ssts-spc700/sample.jsonl
RATCHET=checks/spc700-ratchet.txt
WAIVERS=checks/spc700-waivers.tsv
for f in "$SAMPLE" "$RATCHET" "$WAIVERS" c/apu/spc700.c c/apu/spc700.h tests/apu/spc700_vectors.c; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-spc700.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

NRATCHET=$(awk '/^op=[0-9A-F][0-9A-F]$/ { n++ } END { print n + 0 }' "$RATCHET")
[ "$NRATCHET" = 256 ] || { echo "FAIL-REASON: spc700.ratchet $RATCHET lists $NRATCHET opcodes, expected 256"; exit 1; }
EXPECT=$(awk 'NF { n++ } END { print n + 0 }' "$SAMPLE")
[ "$EXPECT" = 2048 ] || { echo "FAIL-REASON: spc700.count the sample has $EXPECT tests, expected 2048"; exit 1; }

# build SRC_DIR OUT_BIN : SRC_DIR holds spc700.c and spc700.h
build() {
  clang -std=c17 -Wall -Wextra -Werror -fwrapv -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -I"$1" tests/apu/spc700_vectors.c "$1/spc700.c" -o "$2" > "$D/build.log" 2>&1 || {
      cat "$D/build.log"; echo "FAIL-REASON: spc700.build the vector runner did not compile"; return 1; }
}
# run BIN VECTORS WAIVERS : output in $D/out, exit code in RC
run() {
  ASAN_OPTIONS=abort_on_error=1 "$1" --expect-ran 2048 --ratchet "$RATCHET" --waivers "$3" "$2" > "$D/out" 2> "$D/err"
  RC=$?
  if [ "$RC" = 2 ]; then cat "$D/out"; cat "$D/err" >&2; exit 2; fi
}

BIN=$CHECK_OUT/spc700/spc700-vectors
mkdir -p "$CHECK_OUT/spc700" || exit 2
build c/apu "$BIN" || exit 1

if [ "$CONTROL" = 0 ]; then
  run "$BIN" "$SAMPLE" "$WAIVERS"
  cat "$D/out"
  if [ "$RC" != 0 ]; then
    grep -q '^FAIL-REASON:' "$D/out" || echo "FAIL-REASON: spc700.vector-runner the runner exited $RC without a reason"
    exit 1
  fi
  grep -qx 'ran=2048 pass=2048 fail=0 ratchet=2048 waived=0 skipped=0' "$D/out" \
    || { echo "FAIL-REASON: spc700.count the aggregate line is not the pinned one"; exit 1; }
  exit 0
fi

# ---- controls ----
FIRST=""
want() {  # NAME TOKEN : the last run must have failed with TOKEN
  if [ "$RC" = 1 ] && grep -q "^FAIL-REASON: $2" "$D/out"; then
    [ -n "$FIRST" ] || FIRST=$(grep '^FAIL-REASON:' "$D/out" | head -n 1)
    echo "control $1: caught ($2)"
    return 0
  fi
  echo "FAIL-REASON: spc700.control-misfire $1 expected $2, rc=$RC"
  exit 1
}

# 1. corrupted expectation
awk 'NR == 1 { k = index($0, "\"final\":{\"a\":")
               if (k > 0) { head = substr($0, 1, k + 12); rest = substr($0, k + 13)
                 match(rest, /^[0-9]+/); v = substr(rest, 1, RLENGTH) + 0
                 $0 = head ((v + 1) % 256) substr(rest, RLENGTH + 1) } }
     { print }' "$SAMPLE" > "$D/corrupt.jsonl" || exit 2
cmp -s "$SAMPLE" "$D/corrupt.jsonl" && { echo "FAIL-REASON: spc700.control-misfire the corrupted copy equals the sample"; exit 1; }
run "$BIN" "$D/corrupt.jsonl" "$WAIVERS"
want corrupted-expectation spc700.vector-mismatch

# 2. mutated core
mkdir -p "$D/mut" || exit 2
cp c/apu/spc700.h "$D/mut/spc700.h" || exit 2
sed 's/set_flag(s, F_C, a >= b);/set_flag(s, F_C, a > b);/' c/apu/spc700.c > "$D/mut/spc700.c" || exit 2
cmp -s c/apu/spc700.c "$D/mut/spc700.c" && { echo "FAIL-REASON: spc700.control-misfire the mutated core equals the core"; exit 1; }
build "$D/mut" "$D/mut/bin" || exit 1
run "$D/mut/bin" "$SAMPLE" "$WAIVERS"
want mutated-core spc700.vector-mismatch

# 3. stale waiver
{ cat "$WAIVERS"; printf '00 0000\ta\tplanted control row that nothing uses\tcontrol\n'; } > "$D/stale.tsv" || exit 2
run "$BIN" "$SAMPLE" "$D/stale.tsv"
want stale-waiver spc700.waiver-stale

echo "$FIRST"
exit 1
