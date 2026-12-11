#!/bin/bash
# scripts/ssts65816-select.sh SRC_DIR OUT
# Selects the vendored sample from the fetched SingleStepTests 65816 set (SRC_DIR holds v1/*.json, for example
# build/third-party/ssts-65816) and writes it to OUT. It writes only OUT. Exit 0 done, 1 on a short stratum
# (`ssts.select` on stderr), 2 environment or usage. Not a required row: it needs the full set; it belongs to
# the scheduled row ssts65816-upstream-pin, which re-derives the sample and compares it with the committed one.
#
# Selection is by position, not by outcome: the selector reads only `initial.p` and the number of cycle entries
# of a test, never its results. The rule (3,060 verbatim upstream lines, sha256 395f4fd1...cc18, 1,697,124 bytes):
#   - `.e` files (emulation mode): the first 4 tests;
#   - `.n` files (native mode): 2 tests for each of the four strata of initial p bit 5 (M) and bit 4 (X), scanning
#     the first 100 tests of the file in order; fewer than 8 selected is a short stratum;
#   - files 44 and 54 (MVP and MVN, whose tests are long block moves): the 3 tests with the fewest cycle entries,
#     ties by lower index, printed in file order.
# Each selected record is printed verbatim except that the array brackets and the trailing comma of the line are
# removed, so every output line is one JSON object. Files are read in `LC_ALL=C` glob order of v1/*.json.
# `nextfile` stops reading a file after its first 100 tests (11 s instead of 56 s on the full 2.7 GB).
set -u
LC_ALL=C; export LC_ALL
[ $# -eq 2 ] || { echo "usage: ssts65816-select.sh SRC_DIR OUT" >&2; exit 2; }
SRC=$1; OUT=$2
[ -d "$SRC/v1" ] || { echo "ENV: $SRC/v1 not found; run scripts/ssts65816-fetch.sh" >&2; exit 2; }
command -v awk >/dev/null 2>&1 || { echo "ENV: awk not found" >&2; exit 2; }

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ssts-select.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

cat > "$T/select.awk" <<'AWK'
function strip(s) { sub(/^\[/, "", s); sub(/,$/, "", s); sub(/\]$/, "", s); return s }
function flush(   i, k, best, bi, c, kept) {
  if (fname == "") return
  if (op == "44" || op == "54") {                 # 3 fewest cycle entries, ties lower index, file order
    for (i = 0; i < nl; i++) used[i] = 0
    for (c = 0; c < 3; c++) { best = 1e9; bi = -1
      for (i = 0; i < nl; i++) if (!used[i] && cy[i] < best) { best = cy[i]; bi = i }
      used[bi] = 1 }
    for (i = 0; i < nl; i++) if (used[i]) print line[i]
  } else if (mode == "e") { for (i = 0; i < 4 && i < nl; i++) print line[i] }
  else { delete cnt; kept = 0                     # 2 per (M,X) stratum of initial p
    for (i = 0; i < nl; i++) { k = st[i]; if (cnt[k] < 2) { cnt[k]++; print line[i]; kept++ } }
    if (kept != 8) { print "ssts.select short stratum " fname > "/dev/stderr"; bad = 1 } }
}
FNR == 1 { flush(); fname = FILENAME; n = split(FILENAME, parts, "/"); b = parts[n]
           op = substr(b, 1, 2); mode = substr(b, 4, 1); nl = 0 }
{ if (nl >= 100) nextfile
  s = strip($0); line[nl] = s
  i = index(s, "\"p\": "); p = substr(s, i + 5) + 0
  st[nl] = int(p / 32) % 2 "" int(p / 16) % 2     # bit5 M, bit4 X of initial p
  j = index(s, "\"cycles\":"); t = substr(s, j); cy[nl] = gsub(/"/, "\"", t) / 2
  nl++ }
END { flush(); if (bad) exit 1 }
AWK

( cd "$SRC" && awk -f "$T/select.awk" v1/*.json ) > "$T/out" 2> "$T/err"
RC=$?
if [ "$RC" != 0 ]; then
  cat "$T/err" >&2
  echo "ssts.select the selector failed (exit $RC)" >&2
  exit 1
fi
cat "$T/err" >&2
cat "$T/out" > "$OUT" || exit 2
exit 0
