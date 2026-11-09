#!/bin/bash
# checks/language-record.sh - structural check of the language decision record and of the
# pre-registration of its flip thresholds (FND-08; D-02, D-03; research A4; threat T-01-31).
# It judges the SHAPE and the HISTORY of the record, never which language is better.
#   (no flag)        check the real record
#   --record PATH    check PATH instead (used by --control; the thresholds commit is still read
#                    from git for the real record's repository path)
#   --control        run planted mutations on temp copies of the record: a moved threshold number,
#                    a missing section, a passed criterion 5, a bad status and a measured cell at the
#                    thresholds commit. Each must be detected with its own token. Prints
#                    `CONTROL NAME detected|undetected`; ends with FAIL-REASON: record.thresholds-changed
#                    (exit 1) only when every mutation was detected, else record.control-undetected.
# Checks and tokens (first failure is the FAIL-REASON, every failure is printed as a FINDING line):
#   record.structure                 headings (a)..(g) and Judgement in order, the (a) key lines, the
#                                    dual_core_exception= line in (g), the (b) and (c) tables
#   record.status                    status= is proposed, confirmed or blocked
#   record.criterion5                the criterion 5 row says `deferred` and never `pass`
#   record.thresholds-changed        thresholds_commit= is a 40-hex commit reachable from HEAD and the
#                                    (e) section at that commit equals the current (e) section
#   record.measured-before-thresholds every cell of the (c) table was `pending` at that commit
#   record.unconfirmed               status=confirmed needs an owner_decision= line carrying a date
# Exit: 0 pass, 1 a check failed, 2 environment. Stock macOS bash 3.2, awk and git.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

REL=".planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md"
REC=$REL
CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --record) [ $# -ge 2 ] || { echo "usage: language-record.sh [--record PATH] [--control]" >&2; exit 2; }
              REC=$2; shift ;;
    --control) CONTROL=1 ;;
    *) echo "usage: language-record.sh [--record PATH] [--control]" >&2; exit 2 ;;
  esac
  shift
done

T=$(mktemp -d "${TMPDIR:-/tmp}/xkq-langrec.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

HEADINGS='## (a) Verdict
## (b) Gate criteria
## (c) Measured comparison
## (d) Not proven
## (e) Flip triggers (pre-registered)
## (f) Reversal cost by phase
## (g) Build-system consequence
## Judgement'

# section FILE HEADING-PREFIX : the lines of one section, heading excluded, up to the next `## ` heading.
section() {
  awk -v h="$2" '
    /^## / { if (on) exit; if (index($0, h) == 1) { on = 1; next } }
    on { print }
  ' "$1"
}
# table_rows FILE HEADING-PREFIX : data rows of the first markdown table in a section, one per line,
# cells separated by TAB and trimmed (header and separator rows dropped).
table_rows() {
  section "$1" "$2" | awk '
    /^\|/ {
      n++
      if (n <= 2) next
      line = $0
      sub(/^\|[ \t]*/, "", line); sub(/[ \t]*\|[ \t]*$/, "", line)
      m = split(line, c, /[ \t]*\|[ \t]*/)
      out = c[1]
      for (i = 2; i <= m; i++) out = out "\t" c[i]
      print out
      next
    }
    n > 0 { exit }
  '
}
# key_value FILE KEY : value of the first line `KEY=VALUE` (empty when absent).
key_value() { awk -v k="$2=" 'index($0, k) == 1 { print substr($0, length(k) + 1); exit }' "$1"; }

NFIND=0
FIRST=""
find_fail() {  # TOKEN DETAIL
  NFIND=$((NFIND + 1))
  echo "FINDING $1 $2"
  [ -n "$FIRST" ] || FIRST="$1 $2"
}

# check_shape FILE : record.structure, record.status, record.criterion5, record.unconfirmed
check_shape() {
  local f=$1 h pos last=0 hl k v st
  # headings: each present, in order
  while IFS= read -r h; do
    hl=$(awk -v h="$h" '$0 == h { print FNR; exit }' "$f")
    if [ -z "$hl" ]; then find_fail record.structure "missing heading: $h"; continue; fi
    if [ "$hl" -le "$last" ]; then find_fail record.structure "heading out of order: $h"; fi
    last=$hl
  done <<EOF
$HEADINGS
EOF
  for k in recommended confidence status owner_line g1 thresholds_commit; do
    awk -v k="$k=" 'index($0, k) == 1 { f = 1 } END { exit f ? 0 : 1 }' "$f" ||
      find_fail record.structure "missing key line in (a): $k="
  done
  section "$f" "## (g) " | awk 'index($0, "dual_core_exception=") == 1 { f = 1 } END { exit f ? 0 : 1 }' ||
    find_fail record.structure "missing dual_core_exception= line in (g)"
  pos=$(table_rows "$f" "## (b) " | awk 'END { print NR }')
  [ "${pos:-0}" -ge 5 ] || find_fail record.structure "(b) table has ${pos:-0} rows, need 5"
  pos=$(table_rows "$f" "## (c) " | awk 'END { print NR }')
  [ "${pos:-0}" -ge 1 ] || find_fail record.structure "(c) table has no rows"
  # (e): the rule lines
  for k in 'Baseline:' 'T1:' 'T2:' 'T3:' 'T4:' 'T5:' 'T6:' 'T7:' 'T8:' 'No trigger fires:'; do
    section "$f" "## (e) " | awk -v k="$k" '{ s = $0; sub(/^- /, "", s) } index(s, k) == 1 { f = 1 } END { exit f ? 0 : 1 }' ||
      find_fail record.structure "(e) lacks the line: $k"
  done
  # status
  st=$(key_value "$f" status)
  case "$st" in
    proposed|confirmed|blocked) ;;
    *) find_fail record.status "status='$st', need proposed, confirmed or blocked" ;;
  esac
  # criterion 5: deferred and never passed
  v=$(table_rows "$f" "## (b) " | awk -F'\t' '$1 ~ /^5[.]/ { print; exit }')
  if [ -z "$v" ]; then
    find_fail record.criterion5 "no criterion 5 row in (b)"
  else
    printf '%s\n' "$v" | awk '{ l = tolower($0); exit (index(l, "deferred") > 0) ? 0 : 1 }' ||
      find_fail record.criterion5 "criterion 5 row does not say deferred"
    printf '%s\n' "$v" | awk '{ l = tolower($0); exit (index(l, "pass") > 0) ? 0 : 1 }' &&
      find_fail record.criterion5 "criterion 5 row mentions pass; it is deferred to Phase 4 per D-08 and never reported as passed"
  fi
  # confirmed needs the owner's dated decision
  if [ "$st" = confirmed ]; then
    v=$(key_value "$f" owner_decision)
    case "$v" in
      *[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]*) ;;
      *) find_fail record.unconfirmed "status=confirmed without an owner_decision= line carrying a date" ;;
    esac
  fi
}

# cells_pending FILE : record.measured-before-thresholds. Every cell after the metric name is `pending`.
cells_pending() {
  local bad
  bad=$(table_rows "$1" "## (c) " | awk -F'\t' '
    { for (i = 2; i <= NF; i++) if ($i != "pending") { print $1 " [" i "]=" $i; exit } }')
  if [ -n "$bad" ]; then
    find_fail record.measured-before-thresholds "a (c) cell was already filled at the thresholds commit: $bad"
    return 1
  fi
  return 0
}

# check_thresholds FILE : record.thresholds-changed and record.measured-before-thresholds
check_thresholds() {
  local f=$1 tc
  tc=$(key_value "$f" thresholds_commit)
  if ! printf '%s\n' "$tc" | grep -Eq '^[0-9a-f]{40}$'; then
    find_fail record.thresholds-changed "thresholds_commit='$tc' is not a 40-hex commit; the thresholds are not pre-registered"; return
  fi
  if ! git cat-file -e "$tc^{commit}" 2>/dev/null; then
    find_fail record.thresholds-changed "thresholds_commit $tc is not a commit in this repository"; return
  fi
  if ! git merge-base --is-ancestor "$tc" HEAD 2>/dev/null; then
    find_fail record.thresholds-changed "thresholds_commit $tc is not reachable from HEAD"; return
  fi
  if ! git show "$tc:$REL" > "$T/at-commit.md" 2>/dev/null; then
    find_fail record.thresholds-changed "the record does not exist at thresholds_commit $tc"; return
  fi
  section "$T/at-commit.md" "## (e) " > "$T/e-old.txt"
  section "$f" "## (e) " > "$T/e-new.txt"
  if [ ! -s "$T/e-old.txt" ] || ! cmp -s "$T/e-old.txt" "$T/e-new.txt"; then
    find_fail record.thresholds-changed "section (e) differs from its text at thresholds_commit $tc"
  fi
  cells_pending "$T/at-commit.md"
}

check_record() {  # FILE : run every check, print the summary line
  check_shape "$1"
  check_thresholds "$1"
  if [ "$NFIND" -gt 0 ]; then
    echo "language-record: $NFIND finding(s) in $1"
    echo "FAIL-REASON: $FIRST"
    return 1
  fi
  echo "language-record: $1 has all sections in order, status=$(key_value "$1" status), criterion 5 deferred, thresholds_commit=$(key_value "$1" thresholds_commit) unchanged since"
  return 0
}

[ -f "$REC" ] || { echo "ENV: record not found: $REC" >&2; exit 2; }
git rev-parse --git-dir >/dev/null 2>&1 || { echo "ENV: not a git repository" >&2; exit 2; }

if [ "$CONTROL" = 0 ]; then
  check_record "$REC" || exit 1
  exit 0
fi

# --control: every planted mutation is run on its own temp copy through the real checks.
UNDETECTED=0
plant() {  # NAME TOKEN SED-EXPR-ON-SECTION-TEXT : mutate a copy, run this script on it, require the token
  local name=$1 tok=$2 rc
  cp "$REC" "$T/plant-$name.md"
  case "$name" in
    threshold-number)   # one number in (e) moves: T6's 60 CMake lines becomes 61
      awk 'BEGIN { s = 0 } /^## / { s = (index($0, "## (e) ") == 1) } s && !d && index($0, "more than 60 CMake lines") { sub(/more than 60 CMake/, "more than 61 CMake"); d = 1 } { print }' \
        "$REC" > "$T/plant-$name.md" ;;
    missing-section)
      awk '/^## \(d\) Not proven/ { skip = 1; next } /^## / { skip = 0 } !skip { print }' "$REC" > "$T/plant-$name.md" ;;
    criterion5-passed)
      awk '/^\| 5[.]/ { sub(/deferred to Phase 4 per D-08/, "pass") } { print }' "$REC" > "$T/plant-$name.md" ;;
    bad-status)
      awk 'index($0, "status=") == 1 { print "status=maybe"; next } { print }' "$REC" > "$T/plant-$name.md" ;;
  esac
  cmp -s "$REC" "$T/plant-$name.md" && { echo "CONTROL $name undetected (the planted mutation changed nothing)"; UNDETECTED=1; return; }
  /bin/bash "$0" --record "$T/plant-$name.md" > "$T/plant-$name.out" 2>&1
  rc=$?
  if [ "$rc" = 1 ] && grep -q "^FINDING $tok " "$T/plant-$name.out"; then
    echo "CONTROL $name detected ($tok)"
  else
    echo "CONTROL $name undetected (exit $rc, expected a FINDING $tok)"
    sed 's/^/  | /' "$T/plant-$name.out"
    UNDETECTED=1
  fi
}
plant threshold-number record.thresholds-changed
plant missing-section record.structure
plant criterion5-passed record.criterion5
plant bad-status record.status
# A filled (c) cell at the thresholds commit is detected by the same function the real check uses.
# The planted copy gets one filled cell in an otherwise pending row, whatever the real record holds now.
awk 'BEGIN { s = 0 } /^## / { s = (index($0, "## (c) ") == 1) } s && index($0, "| skeleton LOC |") == 1 { print "| skeleton LOC | 123 | pending |"; next } { print }' \
  "$REC" > "$T/plant-filled.md"
NFIND=0 FIRST=""
if cells_pending "$T/plant-filled.md" >/dev/null; then
  echo "CONTROL measured-cell undetected (a filled (c) cell was accepted)"; UNDETECTED=1
else
  echo "CONTROL measured-cell detected (record.measured-before-thresholds)"
fi
if [ "$UNDETECTED" = 0 ]; then
  echo "FAIL-REASON: record.thresholds-changed every planted mutation was detected"
  exit 1
fi
echo "FAIL-REASON: record.control-undetected a planted mutation was not caught"
exit 1
