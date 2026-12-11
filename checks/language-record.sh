#!/bin/bash
# checks/language-record.sh - structural check of the language decision record and of the
# pre-registration of its flip thresholds (FND-08; D-02, D-03; research A4; threat T-01-31).
# It judges the SHAPE and the HISTORY of the record, never which language is better.
#   (no flag)        check the archived current `.planning/milestones/m1-m3-phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md`
#   --record PATH    check PATH instead (used by --control; thresholds are always read from the
#                    historical `.planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md` path)
#   --control-verdict flip `recommended=` in a temp copy (override_reason= removed): the evaluator must report
#                    record.verdict-inconsistent. Prints `CONTROL verdict-flip detected|undetected`; exits 1 with
#                    FAIL-REASON: record.verdict-inconsistent when detected, record.control-undetected otherwise.
#                    It needs an evaluated record (no pending cell), so it is run once the evidence is complete.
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
#   record.pending-cells             (plan 01-16) a required (b) or (c) cell still says pending while the verdict box
#                                    has evidence_complete=yes or a status other than proposed. While the status is
#                                    proposed and evidence_complete=yes is absent the check passes and prints
#                                    `THRESHOLDS not-evaluated pending=CELL,CELL,...` (never a silent pass).
#   record.verdict-inconsistent      the verdict box's recommended= differs from the mechanical evaluation of section (e)
#                                    and no override_reason= line explains why
#   record.confidence-cap            confidence= is above the cap the evaluation sets: any unevaluated trigger forces
#                                    low; any gate2a-* finding caps at medium (the lower cap wins)
#   record.unevaluated-unnamed       an unevaluated trigger is not named in the Judgement paragraph
# The evaluator (plan 01-16) applies exactly T1..T8 of section (e): start from the baseline Rust; T1 (criterion 1 fails
# for Rust), T2 (the criterion 2 Rust cell starts `fail: no route exists without a declined toolchain`; a `finding:` cell
# is never a trigger and becomes gate2a-built-check-failed, gate2a-build-failed or gate2a-unmeasured in findings=;
# `finding: not measured, network unavailable` also makes T6 unevaluated), T3, T4 (criteria 3 and 4 fail for Rust),
# T5 (Rust skeleton LOC above 2x C17), T6 (the Rust libfuturo hook adds more than 60 CMake lines, or a fetch cell lists
# anything but 0 or NAME@40-hex; unevaluated when the cell holds no number), T7 (Rust required-lane wall above 3x C17 and
# above 60 s), T8 (g1=declined). Recommendation C17 if anything triggered, else Rust. Prints
# `THRESHOLDS triggered=LIST unevaluated=LIST findings=LIST recommendation=C17|Rust`. A cell that reads
# `Rust untraced (G1 declined)` is skipped by T1..T7 (T8 decides).
# Exit: 0 pass, 1 a check failed, 2 environment. Stock macOS bash 3.2, awk and git.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

CURRENT_RECORD_PATH="docs/language-decision.md"
HISTORICAL_RECORD_PATH=".planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md"
RECORD_PATH=$CURRENT_RECORD_PATH
CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --record) [ $# -ge 2 ] || { echo "usage: language-record.sh [--record PATH] [--control | --control-verdict]" >&2; exit 2; }
              RECORD_PATH=$2; shift ;;
    --control) CONTROL=1 ;;
    --control-verdict) CONTROL=2 ;;
    *) echo "usage: language-record.sh [--record PATH] [--control | --control-verdict]" >&2; exit 2 ;;
  esac
  shift
done

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-langrec.XXXXXX") || exit 2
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
  # The 2026-12-11 public history rewrite removed .planning from every commit, so
  # the pre-rewrite thresholds_commit no longer exists. When the stored copy of
  # the pre-registered section is present, compare against it instead.
  local stored="$ROOT/docs/language-decision-thresholds-at-commit.md"
  if [ -f "$stored" ]; then
    section "$stored" "## (e) " > "$T/e-old.txt"
    section "$f" "## (e) " > "$T/e-new.txt"
    if [ ! -s "$T/e-old.txt" ] || ! cmp -s "$T/e-old.txt" "$T/e-new.txt"; then
      find_fail record.thresholds-changed "section (e) differs from the stored pre-registered text"
    fi
    cells_pending "$stored"
    return
  fi
  if ! git cat-file -e "$tc^{commit}" 2>/dev/null; then
    find_fail record.thresholds-changed "thresholds_commit $tc is not a commit in this repository"; return
  fi
  if ! git merge-base --is-ancestor "$tc" HEAD 2>/dev/null; then
    find_fail record.thresholds-changed "thresholds_commit $tc is not reachable from HEAD"; return
  fi
  if ! git show "$tc:$HISTORICAL_RECORD_PATH" > "$T/at-commit.md" 2>/dev/null; then
    find_fail record.thresholds-changed "the record does not exist at thresholds_commit $tc"; return
  fi
  section "$T/at-commit.md" "## (e) " > "$T/e-old.txt"
  section "$f" "## (e) " > "$T/e-new.txt"
  if [ ! -s "$T/e-old.txt" ] || ! cmp -s "$T/e-old.txt" "$T/e-new.txt"; then
    find_fail record.thresholds-changed "section (e) differs from its text at thresholds_commit $tc"
  fi
  cells_pending "$T/at-commit.md"
}

# ---- the threshold evaluator (plan 01-16) ---------------------------------------------------------------------------
# b_cell FILE N COL : cell COL (1-based; 2 C17, 3 Rust, 4 value, 5 evidence) of the (b) row for criterion N.
b_cell() { table_rows "$1" "## (b) " | awk -F'\t' -v n="$2" -v col="$3" '$1 ~ ("^" n "[.]") { print $col; exit }'; }
# c_cell FILE METRIC COL : cell COL (2 C17, 3 Rust) of the (c) row named METRIC.
c_cell() { table_rows "$1" "## (c) " | awk -F'\t' -v m="$2" -v col="$3" '$1 == m { print $col; exit }'; }
num_of() { printf '%s' "$1" | sed -n 's/^\([0-9][0-9]*\(\.[0-9][0-9]*\)\{0,1\}\).*/\1/p'; }
# pending_cells FILE : the required cells that still say pending, one per line (criterion 5 is deferred, never pending).
pending_cells() {
  { table_rows "$1" "## (b) " | awk -F'\t' '
      function pend(s) { return s ~ /(^|[^A-Za-z])pending([^A-Za-z]|$)/ }
      BEGIN { nm[2] = "C17"; nm[3] = "Rust"; nm[4] = "value"; nm[5] = "evidence" }
      $1 !~ /^5[.]/ { for (i = 2; i <= NF; i++) if (pend($i)) print "b" substr($1, 1, 1) "." nm[i] }'
    table_rows "$1" "## (c) " | awk -F'\t' '
      function pend(s) { return s ~ /(^|[^A-Za-z])pending([^A-Za-z]|$)/ }
      BEGIN { nm[2] = "C17"; nm[3] = "Rust" }
      { m = $1; gsub(/ /, "-", m); for (i = 2; i <= NF; i++) if (pend($i)) print "c." m "." nm[i] }'
  }
}
TRIG="" UNEV="" FINDS=""
trig() { case ",$TRIG," in *,"$1",*) ;; *) TRIG="${TRIG:+$TRIG,}$1" ;; esac; }
unev() { UNEV="${UNEV:+$UNEV,}$1"; }
fnd() { FINDS="${FINDS:+$FINDS,}$1"; }
# evaluate FILE : fill TRIG, UNEV, FINDS and REC from the (b), (c) and (a) values (section (e), T1..T8).
evaluate() {
  local f=$1 v rl cl rn cn t6u=0 g1 g1f="docs/decisions/G1-toolchain.md" n
  TRIG="" UNEV="" FINDS=""
  # T1, T3, T4: a Rust criterion cell
  for n in 1 3 4; do
    v=$(b_cell "$f" "$n" 3)
    case "$v" in
      pass*|"Rust untraced (G1 declined)"*) ;;
      fail*) trig "T$n" ;;
      *) unev "T$n" ;;
    esac
  done
  # T2: exactly D-06's veto, read from the criterion 2 Rust cell
  v=$(b_cell "$f" 2 3)
  case "$v" in
    "fail: no route exists without a declined toolchain"*) trig T2 ;;
    "pass ("*|"Rust untraced (G1 declined)"*) ;;
    "finding: built, libfuturo check failed"*) fnd gate2a-built-check-failed ;;
    "finding: no route built under the accepted toolchain"*) fnd gate2a-build-failed ;;
    "finding: not measured, network unavailable"*) fnd gate2a-unmeasured; t6u=1 ;;
    *) unev T2 ;;
  esac
  # T5: skeleton LOC
  rl=$(num_of "$(c_cell "$f" "skeleton LOC" 3)"); cl=$(num_of "$(c_cell "$f" "skeleton LOC" 2)")
  v=$(c_cell "$f" "skeleton LOC" 3)
  case "$v" in
    "Rust untraced (G1 declined)"*) ;;
    *) if [ -z "$rl" ] || [ -z "$cl" ]; then unev T5
       elif awk -v r="$rl" -v c="$cl" 'BEGIN { exit (r > 2 * c) ? 0 : 1 }'; then trig T5; fi ;;
  esac
  # T6: the cleanest buildable Rust route's CMake lines, and any unpinned fetch
  v=$(c_cell "$f" "libfuturo hook CMake lines" 3)
  case "$v" in
    "Rust untraced (G1 declined)"*) ;;
    *) rl=$(num_of "$v")
       if [ "$t6u" = 1 ] || [ -z "$rl" ]; then unev T6
       else
         if awk -v r="$rl" 'BEGIN { exit (r > 60) ? 0 : 1 }'; then trig T6; fi
         v=$(c_cell "$f" "libfuturo new network fetches" 3)
         rn=$(printf '%s' "$v" | awk '{ print $1 }')
         if [ -z "$rn" ]; then unev T6
         else
           for cn in $(printf '%s' "$rn" | tr ',' ' '); do
             case "$cn" in
               0) ;;
               *@*) printf '%s' "$cn" | grep -Eq '^[A-Za-z0-9_.-]+@[0-9a-f]{40}$' || trig T6 ;;
               *) trig T6 ;;
             esac
           done
         fi
       fi ;;
  esac
  # T7: required-lane wall time
  rl=$(num_of "$(c_cell "$f" "check.sh required wall s" 3)"); cl=$(num_of "$(c_cell "$f" "check.sh required wall s" 2)")
  v=$(c_cell "$f" "check.sh required wall s" 3)
  case "$v" in
    "Rust untraced (G1 declined)"*) ;;
    *) if [ -z "$rl" ] || [ -z "$cl" ]; then unev T7
       elif awk -v r="$rl" -v c="$cl" 'BEGIN { exit (r > 3 * c && r > 60) ? 0 : 1 }'; then trig T7; fi ;;
  esac
  # T8: G1 declined (the record's g1= line and the G1 record itself)
  g1=$(key_value "$f" g1)
  v=""; [ -f "$g1f" ] && v=$(awk -F= '$1 == "decision" { print $2; exit }' "$g1f")
  if [ "$g1" = declined ] || [ "$v" = declined ]; then trig T8
  elif [ "$g1" = accepted ]; then :
  else unev T8; fi
  case "$(b_cell "$f" 2 3)" in "Rust untraced (G1 declined)"*) trig T8 ;; esac
  if [ -n "$TRIG" ]; then REC=C17; else REC=Rust; fi
}

check_evaluation() {  # FILE : pending cells or the mechanical verdict check
  local f=$1 pend ec st rec cf cap rank=0 caprank=3 id
  pend=$(pending_cells "$f" | tr '\n' ',' | sed 's/,$//')
  ec=$(key_value "$f" evidence_complete); st=$(key_value "$f" status)
  if [ -n "$pend" ]; then
    if [ "$ec" = yes ] || [ "$st" != proposed ]; then
      find_fail record.pending-cells "required cells still say pending (evidence_complete=${ec:-absent}, status=$st): $pend"
    else
      echo "THRESHOLDS not-evaluated pending=$pend"
    fi
    return
  fi
  evaluate "$f"
  echo "THRESHOLDS triggered=${TRIG:-none} unevaluated=${UNEV:-none} findings=${FINDS:-none} recommendation=$REC"
  rec=$(key_value "$f" recommended)
  rec=${rec%% *}
  if [ "$rec" != "$REC" ] && [ -z "$(key_value "$f" override_reason)" ]; then
    find_fail record.verdict-inconsistent "recommended=${rec:-absent} but the pre-registered rule in (e) gives $REC (triggered=${TRIG:-none}); fix the verdict or add an override_reason= line"
  fi
  # confidence: the lower cap wins (unevaluated forces low; a gate2a finding caps at medium)
  [ -n "$FINDS" ] && caprank=2
  [ -n "$UNEV" ] && caprank=1
  cf=$(key_value "$f" confidence)
  cf=$(printf '%s' "$cf" | sed 's/[^a-z].*//')
  case "$cf" in low) rank=1 ;; medium) rank=2 ;; high) rank=3 ;; *) rank=0 ;; esac
  if [ "$rank" = 0 ]; then
    find_fail record.confidence "confidence= must start with low, medium or high"
  elif [ "$rank" -gt "$caprank" ]; then
    case "$caprank" in 1) cap=low ;; 2) cap=medium ;; *) cap=high ;; esac
    find_fail record.confidence-cap "confidence=$cf is above the cap $cap set by unevaluated=${UNEV:-none} findings=${FINDS:-none}"
  fi
  for id in $(printf '%s' "$UNEV" | tr ',' ' '); do
    section "$f" "## Judgement" | grep -q "$id" ||
      find_fail record.unevaluated-unnamed "the Judgement paragraph does not name the unevaluated trigger $id"
  done
}

check_record() {  # FILE : run every check, print the summary line
  check_shape "$1"
  check_thresholds "$1"
  check_evaluation "$1"
  if [ "$NFIND" -gt 0 ]; then
    echo "language-record: $NFIND finding(s) in $1"
    echo "FAIL-REASON: $FIRST"
    return 1
  fi
  echo "language-record: $1 has all sections in order, status=$(key_value "$1" status), criterion 5 deferred, thresholds_commit=$(key_value "$1" thresholds_commit) unchanged since"
  return 0
}

[ -f "$RECORD_PATH" ] || { echo "ENV: record not found: $RECORD_PATH" >&2; exit 2; }
git rev-parse --git-dir >/dev/null 2>&1 || { echo "ENV: not a git repository" >&2; exit 2; }

if [ "$CONTROL" = 0 ]; then
  check_record "$RECORD_PATH" || exit 1
  exit 0
fi

# --control-verdict: flip recommended= in a temp copy; the evaluator must call the verdict inconsistent.
if [ "$CONTROL" = 2 ]; then
  cur=$(key_value "$RECORD_PATH" recommended); cur=${cur%% *}
  case "$cur" in C17) flip=Rust ;; *) flip=C17 ;; esac
  awk -v f="$flip" 'index($0, "recommended=") == 1 { print "recommended=" f; next } index($0, "override_reason=") == 1 { next } { print }' \
    "$RECORD_PATH" > "$T/plant-verdict.md"
  /bin/bash "$0" --record "$T/plant-verdict.md" > "$T/plant-verdict.out" 2>&1
  rc=$?
  if [ "$rc" = 1 ] && grep -q '^FINDING record.verdict-inconsistent ' "$T/plant-verdict.out"; then
    echo "CONTROL verdict-flip detected (recommended=$cur flipped to $flip, record.verdict-inconsistent)"
    echo "FAIL-REASON: record.verdict-inconsistent the flipped verdict was caught"
    exit 1
  fi
  echo "CONTROL verdict-flip undetected (exit $rc, expected a FINDING record.verdict-inconsistent)"
  sed 's/^/  | /' "$T/plant-verdict.out"
  echo "FAIL-REASON: record.control-undetected the flipped verdict was not caught"
  exit 1
fi

# --control: every planted mutation is run on its own temp copy through the real checks.
UNDETECTED=0
plant() {  # NAME TOKEN SED-EXPR-ON-SECTION-TEXT : mutate a copy, run this script on it, require the token
  local name=$1 tok=$2 rc
  cp "$RECORD_PATH" "$T/plant-$name.md"
  chmod u+w "$T/plant-$name.md" || exit 2
  case "$name" in
    threshold-number)   # one number in (e) moves: T6's 60 CMake lines becomes 61
      awk 'BEGIN { s = 0 } /^## / { s = (index($0, "## (e) ") == 1) } s && !d && index($0, "more than 60 CMake lines") { sub(/more than 60 CMake/, "more than 61 CMake"); d = 1 } { print }' \
        "$RECORD_PATH" > "$T/plant-$name.md" ;;
    missing-section)
      awk '/^## \(d\) Not proven/ { skip = 1; next } /^## / { skip = 0 } !skip { print }' "$RECORD_PATH" > "$T/plant-$name.md" ;;
    criterion5-passed)
      awk '/^\| 5[.]/ { sub(/deferred to Phase 4 per D-08/, "pass") } { print }' "$RECORD_PATH" > "$T/plant-$name.md" ;;
    bad-status)
      awk 'index($0, "status=") == 1 { print "status=maybe"; next } { print }' "$RECORD_PATH" > "$T/plant-$name.md" ;;
  esac
  cmp -s "$RECORD_PATH" "$T/plant-$name.md" && { echo "CONTROL $name undetected (the planted mutation changed nothing)"; UNDETECTED=1; return; }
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
  "$RECORD_PATH" > "$T/plant-filled.md"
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
