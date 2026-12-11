#!/bin/bash
# checks/cpu-optable.sh - docs/cpu/opcodes.tsv and docs/cpu/recipes.tsv are internally consistent (D-18, CPU-01,
# 02-RESEARCH.md Pitfall 3). Reads both TSVs and prints at most one `FAIL-REASON: optable.inconsistent RULE DETAIL`
# line (the first finding wins) and exits 1. Rules, in order:
#   header       both header lines are exact
#   rows         256 opcode rows, opcodes 00-FF each exactly once, 7 and 11 columns per line
#   mnemonics    exactly 92 distinct names, each three uppercase letters
#   mode         the mode is in the closed set of Table 5-6 symbols (listed in docs/cpu/design.md)
#   columns      bytes and cycles are digits; width in m x -; class in R W RMW A S; flags a subsequence of
#                NVMXDIZCE or -; page a positive integer; group id shaped like 1a, 6aw, 22b16, 18s
#   bytes        bytes = 1 + the operand bytes of the mode, except the opcodes in the exception list below
#   group        every group named by an opcode has recipe rows
#   cycles       cycles = the number of distinct seq values among the group's rows whose cond is - or e0
#                (- or e1 when the opcode note contains base=e1)
#   pins         pins match five positions [d-][p-][v-][rw][l-], cond is in the closed set, seq is positive
#   first-cycle  every recipe group has seq 1 rows with pins dp-r- (an opcode-fetch-shaped read)
# `--control` plants four inconsistencies into copies in a mktemp dir (a duplicated opcode row, opcode A9 bytes
# off by one, a group's first cycle changed to -p-r-, one opcode's cycles off by one), requires each to be caught
# by its own rule, prints `CONTROL NAME detected` for each, and then prints the FAIL-REASON line and exits 1
# (optable.plant-undetected when a plant was missed or caught by another rule). Exit 0 pass, 1 failure, 2 usage
# or environment.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: cpu-optable.sh [--control]" >&2; exit 2 ;;
esac

OPS=docs/cpu/opcodes.tsv
REC=docs/cpu/recipes.tsv
[ -f "$OPS" ] && [ -f "$REC" ] || { echo "ENV: $OPS or $REC is missing" >&2; exit 2; }

lint() {   # lint OPCODES-FILE RECIPES-FILE; prints the first finding, or nothing; exit status 1 on a finding
  awk -F'\t' '
function bad(rule, detail) { print "FAIL-REASON: optable.inconsistent " rule " " detail; found = 1; exit 1 }
function subseq(f,   i, j, c, k) {
  j = 1
  for (i = 1; i <= length(f); i++) {
    c = substr(f, i, 1)
    k = index(substr("NVMXDIZCE", j), c)
    if (k == 0) return 0
    j += k
  }
  return 1
}
BEGIN {
  # operand bytes of each Table 5-6 mode symbol; the keys are the closed mode set
  ob["#"] = 1; ob["A"] = 0; ob["r"] = 1; ob["rl"] = 2; ob["I"] = 0; ob["s"] = 0
  ob["d"] = 1; ob["d,x"] = 1; ob["d,y"] = 1; ob["(d)"] = 1; ob["(d,x)"] = 1; ob["(d),y"] = 1
  ob["[d]"] = 1; ob["[d],y"] = 1; ob["a"] = 2; ob["a,x"] = 2; ob["a,y"] = 2; ob["al"] = 3
  ob["al,x"] = 3; ob["d,s"] = 1; ob["(d,s),y"] = 1; ob["(a)"] = 2; ob["(a,x)"] = 2; ob["xyc"] = 2
  # opcodes whose byte count is not 1 + the mode operand bytes (each entry names its datasheet page)
  exc["F4"] = 3   # PEA, mode s, 3 bytes: Table 5-4 and Table 5-7 group 22d (page 41)
  exc["D4"] = 2   # PEI, mode s, 2 bytes: Table 5-4 and Table 5-7 group 22e (page 41)
  exc["62"] = 3   # PER, mode s, 3 bytes: Table 5-4 and Table 5-7 group 22f (page 41)
  exc["00"] = 2   # BRK, mode s, signature byte: Table 5-4 and Table 5-7 group 22j (page 42)
  exc["02"] = 2   # COP, mode s, signature byte: Table 5-4 and Table 5-7 group 22j (page 42)
  exc["42"] = 2   # WDM, mode I, 2 bytes: Table 5-4 (page 31); Table 5-7 has no row for it
  condok["-"] = 1; condok["m16"] = 1; condok["x16"] = 1; condok["dl"] = 1; condok["px"] = 1
  condok["e0"] = 1; condok["e1"] = 1; condok["taken"] = 1; condok["taken-px-e1"] = 1
  hdr1 = "opcode\tmnemonic\tmode\tgroup\tbytes\tcycles\twidth\tclass\tflags\tpage\tnote"
  hdr2 = "group\tseq\tpins\taddr\tdata\tcond\tnote"
  nop = 0; nrec = 0
}
FILENAME == ARGV[1] {
  if (FNR == 1) { if ($0 != hdr1) bad("header", "opcodes.tsv header differs"); next }
  nop++; nfo[nop] = NF
  for (k = 1; k <= 11; k++) o[nop, k] = $k
  next
}
{
  if (FNR == 1) { if ($0 != hdr2) bad("header", "recipes.tsv header differs"); next }
  nrec++; nfr[nrec] = NF
  for (k = 1; k <= 7; k++) r[nrec, k] = $k
}
END {
  if (found) exit 1
  if (nop != 256) bad("rows", nop " opcode rows, need 256")
  for (i = 1; i <= nop; i++) {
    if (nfo[i] != 11) bad("rows", "opcodes.tsv row " i " has " nfo[i] " columns, need 11")
    if (o[i, 1] !~ /^[0-9A-F][0-9A-F]$/) bad("rows", "opcode " o[i, 1] " is not two uppercase hex digits")
    if (o[i, 1] in seenop) bad("rows", "duplicate opcode " o[i, 1])
    seenop[o[i, 1]] = 1
  }
  for (i = 0; i < 256; i++) {
    h = sprintf("%02X", i)
    if (!(h in seenop)) bad("rows", "missing opcode " h)
  }
  for (i = 1; i <= nrec; i++)
    if (nfr[i] != 7) bad("rows", "recipes.tsv row " i " has " nfr[i] " columns, need 7")
  nmn = 0
  for (i = 1; i <= nop; i++) {
    if (o[i, 2] !~ /^[A-Z][A-Z][A-Z]$/) bad("mnemonics", "opcode " o[i, 1] " mnemonic " o[i, 2] " is not three uppercase letters")
    if (!(o[i, 2] in mn)) { mn[o[i, 2]] = 1; nmn++ }
  }
  if (nmn != 92) bad("mnemonics", nmn " distinct mnemonics, need 92")
  for (i = 1; i <= nop; i++)
    if (!(o[i, 3] in ob)) bad("mode", "opcode " o[i, 1] " mode " o[i, 3] " is not in the closed set")
  for (i = 1; i <= nop; i++) {
    op = o[i, 1]
    if (o[i, 5] !~ /^[1-9]$/) bad("columns", "opcode " op " bytes " o[i, 5])
    if (o[i, 6] !~ /^[1-9]$/) bad("columns", "opcode " op " cycles " o[i, 6])
    if (o[i, 7] !~ /^(m|x|-)$/) bad("columns", "opcode " op " width " o[i, 7])
    if (o[i, 8] !~ /^(R|W|RMW|A|S)$/) bad("columns", "opcode " op " class " o[i, 8])
    if (o[i, 9] != "-" && (o[i, 9] == "" || !subseq(o[i, 9]))) bad("columns", "opcode " op " flags " o[i, 9])
    if (o[i, 10] !~ /^[1-9][0-9]*$/) bad("columns", "opcode " op " page " o[i, 10])
    if (o[i, 4] !~ /^[0-9]+[a-z]?(w|8|16)?$/) bad("columns", "opcode " op " group " o[i, 4])
  }
  for (i = 1; i <= nop; i++) {
    op = o[i, 1]
    want = (op in exc) ? exc[op] : 1 + ob[o[i, 3]]
    if (o[i, 5] + 0 != want) bad("bytes", "opcode " op " bytes " o[i, 5] ", mode " o[i, 3] " gives " want)
  }
  for (i = 1; i <= nrec; i++) hasrows[r[i, 1]] = 1
  for (i = 1; i <= nop; i++)
    if (!(o[i, 4] in hasrows)) bad("group", "opcode " o[i, 1] " group " o[i, 4] " has no recipe rows")
  for (i = 1; i <= nrec; i++) {
    c = r[i, 6]
    if (c == "-" || c == "e0") { if (!((r[i, 1], r[i, 2]) in b0)) { b0[r[i, 1], r[i, 2]] = 1; n0[r[i, 1]]++ } }
    if (c == "-" || c == "e1") { if (!((r[i, 1], r[i, 2]) in b1)) { b1[r[i, 1], r[i, 2]] = 1; n1[r[i, 1]]++ } }
  }
  for (i = 1; i <= nop; i++) {
    g = o[i, 4]
    got = (o[i, 11] ~ /base=e1/) ? n1[g] + 0 : n0[g] + 0
    if (got != o[i, 6] + 0) bad("cycles", "opcode " o[i, 1] " cycles " o[i, 6] ", recipe group " g " has " got)
  }
  for (i = 1; i <= nrec; i++) {
    if (r[i, 3] !~ /^[d-][p-][v-][rw][l-]$/) bad("pins", "group " r[i, 1] " seq " r[i, 2] " pins " r[i, 3])
    if (!(r[i, 6] in condok)) bad("pins", "group " r[i, 1] " seq " r[i, 2] " cond " r[i, 6])
    if (r[i, 2] !~ /^[1-9][0-9]*$/) bad("pins", "group " r[i, 1] " seq " r[i, 2])
  }
  for (i = 1; i <= nrec; i++) {
    if (r[i, 2] == "1") { first[r[i, 1]] = 1; if (r[i, 3] != "dp-r-") bad("first-cycle", "group " r[i, 1] " seq 1 pins " r[i, 3]) }
    seen_g[r[i, 1]] = 1
  }
  for (g in seen_g) if (!(g in first)) bad("first-cycle", "group " g " has no seq 1 row")
}
' "$1" "$2"
}

if [ "$CONTROL" = 0 ]; then
  OUT=$(lint "$OPS" "$REC"); RC=$?
  if [ -n "$OUT" ]; then printf '%s\n' "$OUT"; exit 1; fi
  [ "$RC" = 0 ] || { echo "ENV: awk failed (status $RC)" >&2; exit 2; }
  echo "cpu-optable: 256 opcodes, 92 mnemonics and $(awk 'END { print NR - 1 }' "$REC") recipe rows are internally consistent"
  exit 0
fi

D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-optable.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT
OUT=$(lint "$OPS" "$REC"); RC=$?
if [ -n "$OUT" ]; then printf '%s\n' "$OUT"; exit 1; fi
[ "$RC" = 0 ] || { echo "ENV: awk failed (status $RC)" >&2; exit 2; }

MISSED=0
plant() {   # plant NAME EXPECTED-RULE OPCODES-FILE RECIPES-FILE
  local out
  out=$(lint "$3" "$4")
  case "$out" in
    "FAIL-REASON: optable.inconsistent $2 "*) echo "CONTROL $1 detected" ;;
    *) echo "CONTROL $1 undetected (wanted rule $2, got: ${out:-nothing})"; MISSED=1 ;;
  esac
}
# 1. a duplicated opcode row
{ cat "$OPS"; awk -F'\t' '$1 == "A9"' "$OPS"; } > "$D/ops1.tsv"
plant duplicated-opcode rows "$D/ops1.tsv" "$REC"
# 2. opcode A9 (LDA #) with one byte too many
awk -F'\t' -v OFS='\t' '$1 == "A9" { $5 = $5 + 1 } { print }' "$OPS" > "$D/ops2.tsv"
plant bytes-off-by-one bytes "$D/ops2.tsv" "$REC"
# 3. the first cycle of group 1a is no opcode fetch
awk -F'\t' -v OFS='\t' '$1 == "1a" && $2 == "1" { $3 = "-p-r-" } { print }' "$REC" > "$D/rec3.tsv"
plant first-cycle-not-fetch first-cycle "$OPS" "$D/rec3.tsv"
# 4. opcode EA (NOP) with one cycle too many
awk -F'\t' -v OFS='\t' '$1 == "EA" { $6 = $6 + 1 } { print }' "$OPS" > "$D/ops4.tsv"
plant cycles-off-by-one cycles "$D/ops4.tsv" "$REC"
if [ "$MISSED" = 0 ]; then
  echo "FAIL-REASON: optable.inconsistent control: all four planted inconsistencies were detected"
else
  echo "FAIL-REASON: optable.plant-undetected a planted inconsistency was not caught by its rule"
fi
exit 1
