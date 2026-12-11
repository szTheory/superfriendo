#!/bin/bash
# checks/spc700-vectors-full.sh - the SPC700 instruction core against ALL 256,000 pinned SingleStepTests spc700 tests
# (plan 08-01; HRD-01; closes Phase 7 audit gaps W2/W3; G3 spc700, docs/decisions/G3-ssts-spc700.md). A scheduled row
# (spc700-vectors-full): it needs the cache that scripts/ssts-spc700-fetch.sh writes and is never in the required lane.
# Cheap preflight first (the pin: every file's bytes and sha256 equal the manifest, via checks/ssts-spc700-upstream-pin.sh),
# then the 256 upstream files (one JSON array each) are split into one test per line in a temp dir, the sanitized runner
# (tests/apu/spc700_vectors.c, ASan + UBSan) runs them with the 256-opcode ratchet and no waivers, and the run passes only
# with `ran=256000 pass=256000 fail=0 ratchet=256000 waived=0 skipped=0`. The number of lines is also counted here, and
# each file must hold exactly 1,000 tests. A missing cache is exit 2 with an `ENV:` line (never a skip).
# Usage: spc700-vectors-full.sh [--control]. Exit 0 pass, 1 failure, 2 environment.
#   --control  two planted failures, each must exit 1 with its token or this script prints `spc700-full.control-misfire`:
#              1. the last expectation corrupted (final `a` of the last test +1)                  -> spc700.vector-mismatch
#              2. a copy of the core with the DIV V-flag compare `y >= x` changed to `y > x`, a mutant the committed
#                 2,048-test sample does NOT kill (the same mutant is first proven to pass the sample) -> spc700.vector-mismatch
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
  *) echo "usage: spc700-vectors-full.sh [--control]" >&2; exit 2 ;;
esac
[ $# -le 1 ] || { echo "usage: spc700-vectors-full.sh [--control]" >&2; exit 2; }

CACHE=${SUPERFRIENDO_SSTS_SPC700_DIR:-build/third-party/ssts-spc700}
SAMPLE=fixtures/third-party/ssts-spc700/sample.jsonl
RATCHET=checks/spc700-ratchet.txt
WAIVERS=checks/spc700-waivers.tsv
for f in "$SAMPLE" "$RATCHET" "$WAIVERS" c/apu/spc700.c c/apu/spc700.h tests/apu/spc700_vectors.c checks/ssts-spc700-upstream-pin.sh; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done
[ -d "$CACHE/v1" ] || { echo "ENV: the full vector set is not fetched ($CACHE/v1 is missing); run scripts/ssts-spc700-fetch.sh" >&2; exit 2; }
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-spc700-full.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

NRATCHET=$(awk '/^op=[0-9A-F][0-9A-F]$/ { n++ } END { print n + 0 }' "$RATCHET")
[ "$NRATCHET" = 256 ] || { echo "FAIL-REASON: spc700.ratchet $RATCHET lists $NRATCHET opcodes, expected 256"; exit 1; }

# preflight: the pin (identity of the 256 files), before the expensive build and run
CHECK_OUT=$CHECK_OUT /bin/bash checks/ssts-spc700-upstream-pin.sh > "$D/pin.out" 2>&1
PINRC=$?
if [ "$PINRC" = 2 ]; then cat "$D/pin.out" >&2; exit 2; fi
if [ "$PINRC" != 0 ]; then cat "$D/pin.out"; exit 1; fi

# one test per line; exactly 1,000 tests per file
cat > "$D/split.awk" <<'AWK'
FNR == 1 {
  s = $0
  if (substr(s, 1, 10) != "[{\"name\":\"") { print "ssts-spc700.split unexpected start " FILENAME > "/dev/stderr"; bad = 1; nextfile }
  s = substr(s, 2); n = 0
  while ((i = index(s, "},{\"name\":\"")) > 0) { print substr(s, 1, i); s = substr(s, i + 2); n++ }
  if (substr(s, length(s)) != "]") { print "ssts-spc700.split unexpected end " FILENAME > "/dev/stderr"; bad = 1; nextfile }
  print substr(s, 1, length(s) - 1); n++
  if (n != 1000) { print "ssts-spc700.split " FILENAME " holds " n " tests, expected 1000" > "/dev/stderr"; bad = 1 }
  nextfile
}
END { if (bad) exit 1 }
AWK
( cd "$CACHE" && awk -f "$D/split.awk" v1/*.json ) > "$D/full.jsonl" 2> "$D/split.err" || { cat "$D/split.err"; echo "FAIL-REASON: spc700.count the full set could not be split into 256 x 1000 tests"; exit 1; }
NLINES=$(awk 'NF { n++ } END { print n + 0 }' "$D/full.jsonl")
[ "$NLINES" = 256000 ] || { echo "FAIL-REASON: spc700.count the full set has $NLINES tests, expected 256000"; exit 1; }

build() {  # SRC_DIR OUT_BIN
  clang -std=c17 -Wall -Wextra -Werror -fwrapv -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -I"$1" tests/apu/spc700_vectors.c "$1/spc700.c" -o "$2" > "$D/build.log" 2>&1 || {
      cat "$D/build.log"; echo "FAIL-REASON: spc700.build the vector runner did not compile"; return 1; }
}
run() {  # BIN VECTORS EXPECT_RAN : output in $D/out, exit code in RC
  ASAN_OPTIONS=abort_on_error=1 "$1" --expect-ran "$3" --ratchet "$RATCHET" --waivers "$WAIVERS" "$2" > "$D/out" 2> "$D/err"
  RC=$?
  if [ "$RC" = 2 ]; then cat "$D/out"; cat "$D/err" >&2; exit 2; fi
}

BIN=$D/spc700-vectors
build c/apu "$BIN" || exit 1

if [ "$CONTROL" = 0 ]; then
  run "$BIN" "$D/full.jsonl" 256000
  cat "$D/out"
  if [ "$RC" != 0 ]; then
    grep -q '^FAIL-REASON:' "$D/out" || echo "FAIL-REASON: spc700.vector-runner the runner exited $RC without a reason"
    exit 1
  fi
  grep -qx 'ran=256000 pass=256000 fail=0 ratchet=256000 waived=0 skipped=0' "$D/out" \
    || { echo "FAIL-REASON: spc700.count the aggregate line is not the pinned one"; exit 1; }
  exit 0
fi

# ---- controls ----
FIRST=""
want() {  # NAME TOKEN
  if [ "$RC" = 1 ] && grep -q "^FAIL-REASON: $2" "$D/out"; then
    [ -n "$FIRST" ] || FIRST=$(grep '^FAIL-REASON:' "$D/out" | head -n 1)
    echo "control $1: caught ($2)"
    return 0
  fi
  echo "FAIL-REASON: spc700-full.control-misfire $1 expected $2, rc=$RC"
  exit 1
}

# 1. the last expectation corrupted (proves the whole file is read to its end)
awk -v last=256000 'NR == last { k = index($0, "\"final\":{\"a\":")
               if (k > 0) { head = substr($0, 1, k + 12); rest = substr($0, k + 13)
                 match(rest, /^[0-9]+/); v = substr(rest, 1, RLENGTH) + 0
                 $0 = head ((v + 1) % 256) substr(rest, RLENGTH + 1) } }
     { print }' "$D/full.jsonl" > "$D/corrupt.jsonl" || exit 2
cmp -s "$D/full.jsonl" "$D/corrupt.jsonl" && { echo "FAIL-REASON: spc700-full.control-misfire the corrupted copy equals the full set"; exit 1; }
run "$BIN" "$D/corrupt.jsonl" 256000
want corrupted-last-expectation spc700.vector-mismatch
rm -f "$D/corrupt.jsonl"

# 2. a mutant the 2,048 sample misses
mkdir -p "$D/mut" || exit 2
cp c/apu/spc700.h "$D/mut/spc700.h" || exit 2
sed 's/set_flag(s, F_V, s->y >= s->x);/set_flag(s, F_V, s->y > s->x);/' c/apu/spc700.c > "$D/mut/spc700.c" || exit 2
cmp -s c/apu/spc700.c "$D/mut/spc700.c" && { echo "FAIL-REASON: spc700-full.control-misfire the mutated core equals the core"; exit 1; }
build "$D/mut" "$D/mut/bin" || exit 1
ASAN_OPTIONS=abort_on_error=1 "$D/mut/bin" --expect-ran 2048 --ratchet "$RATCHET" --waivers "$WAIVERS" "$SAMPLE" > "$D/sample.out" 2>&1
grep -qx 'ran=2048 pass=2048 fail=0 ratchet=2048 waived=0 skipped=0' "$D/sample.out" \
  || { echo "FAIL-REASON: spc700-full.control-misfire the DIV mutant is killed by the 2,048 sample, so it no longer shows what the full set adds"; exit 1; }
run "$D/mut/bin" "$D/full.jsonl" 256000
want mutant-the-sample-misses spc700.vector-mismatch

echo "$FIRST"
exit 1
