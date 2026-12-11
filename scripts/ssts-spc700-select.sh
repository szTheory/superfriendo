#!/bin/bash
# scripts/ssts-spc700-select.sh SRC_DIR OUT
# Selects the vendored sample from the fetched SingleStepTests spc700 set (SRC_DIR holds v1/*.json, for example
# build/third-party/ssts-spc700) and writes it to OUT. It writes only OUT. Exit 0 done, 1 on a short file
# (`ssts-spc700.select` on stderr), 2 environment or usage. Not a required row: it needs the full set; it belongs to
# the scheduled row ssts-spc700-upstream-pin, which re-derives the sample and compares it with the committed one.
#
# Selection is by position, not by outcome: the FIRST 8 tests of each of the 256 opcode files (v1/00.json ..
# v1/ff.json, 2,048 tests), read in LC_ALL=C glob order. Each upstream file is ONE line holding a JSON array of
# 1,000 test objects; objects are cut at the exact byte boundary `},{"name":"` and printed verbatim, so every
# output line is one JSON object with no brackets and no trailing comma. No result field is inspected.
set -u
LC_ALL=C; export LC_ALL
[ $# -eq 2 ] || { echo "usage: ssts-spc700-select.sh SRC_DIR OUT" >&2; exit 2; }
SRC=$1; OUT=$2
[ -d "$SRC/v1" ] || { echo "ENV: $SRC/v1 not found; run scripts/ssts-spc700-fetch.sh" >&2; exit 2; }
command -v awk >/dev/null 2>&1 || { echo "ENV: awk not found" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ssts-spc-select.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
cat > "$T/select.awk" <<'AWK'
FNR == 1 {
  s = $0
  if (substr(s, 1, 10) != "[{\"name\":\"") { print "ssts-spc700.select unexpected start " FILENAME > "/dev/stderr"; bad = 1; nextfile }
  s = substr(s, 2)
  for (k = 0; k < 8; k++) {
    i = index(s, "},{\"name\":\"")
    if (i == 0) { print "ssts-spc700.select short file " FILENAME > "/dev/stderr"; bad = 1; nextfile }
    print substr(s, 1, i)
    s = substr(s, i + 2)
  }
  nextfile
}
END { if (bad) exit 1 }
AWK
( cd "$SRC" && awk -f "$T/select.awk" v1/*.json ) > "$T/out" 2> "$T/err"
RC=$?
cat "$T/err" >&2
[ "$RC" = 0 ] || { echo "ssts-spc700.select the selector failed (exit $RC)" >&2; exit 1; }
cat "$T/out" > "$OUT" || exit 2
exit 0
