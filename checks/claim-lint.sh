#!/bin/bash
# checks/claim-lint.sh - lexical over-claim tripwire (PRF-02, D-40). Stock bash 3.2 and awk only.
# Usage: claim-lint.sh [--file PATH]... | --corpus [--bad-file PATH] [--good-file PATH] | --control
#   default  lints the scope: `statement=` and `not_tested=` lines of claims/*.claim, README.md, every
#            file under docs/, and every --file PATH (plan 01-12 passes the printed claim summary).
#            Not in scope: .planning/, commit and PR text.
#   --corpus runs every non-comment line of tests/lint/bad/cases.txt (each must be flagged, one phrase per
#            line) and tests/lint/good/cases.txt (each must be clean). Lines starting with # and blank
#            lines are skipped. Bad-line forms: `PHRASE` (always-banned context, expects lint.banned),
#            `statement=TEXT` (statement context, expects lint.banned), `noverb=TEXT` (statement
#            context, expects lint.no-observable-verb). Every pattern must be hit by at least one bad line.
#   --control runs --corpus with a temp good file that also holds one always-banned phrase; it must fail
#            with lint.corpus-mismatch.
# Matching: case-insensitive and word-bounded. The text is lower-cased, every run of characters other than
# a-z, 0-9 and % becomes one space (so cycle-accurate and cycle accurate are one form, and `imperfect`
# does not contain the word `perfect`), and patterns are matched with a space on both sides. Backtick
# spans and double-quoted spans are stripped first; fenced code blocks (three backticks) in markdown are
# skipped. Quoted owner replies (lines starting `owner_reply=` or `> owner: `) stay verbatim: they are
# skipped and counted as `LINT quoted-skipped=N`. A line carrying `claim-lint-allow: TERM -- REASON`
# (reason required) has the marker text and TERM removed before matching and is counted as
# `LINT allow-escapes=N`.
# Output: `LINT FILE:LINE term=T` or `LINT FILE:LINE no-observable-verb` per hit, the two counts, then on
# failure `FAIL-REASON: lint.banned` (or lint.no-observable-verb when that is the only kind, or
# lint.corpus-mismatch). Exit 0 clean, 1 findings, 2 environment.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

MODE=scope
BAD=tests/lint/bad/cases.txt
GOOD=tests/lint/good/cases.txt
EXTRA=""
usage() {
  echo "usage: claim-lint.sh [--file PATH]... | --corpus [--bad-file PATH] [--good-file PATH] | --control" >&2
  exit 2
}
while [ $# -gt 0 ]; do
  case "$1" in
    --file) [ $# -ge 2 ] || usage; EXTRA="$EXTRA
$2"; shift 2 ;;
    --corpus) MODE=corpus; shift ;;
    --control) MODE=control; shift ;;
    --bad-file) [ $# -ge 2 ] || usage; BAD=$2; shift 2 ;;
    --good-file) [ $# -ge 2 ] || usage; GOOD=$2; shift 2 ;;
    *) usage ;;
  esac
done

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-lint.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

cat > "$T/lint.awk" <<'AWK'
# Variables: MODE (scope|bad|good). Shared pattern table; see the script header.
function strip(s) { gsub(/`[^`]*`/, " ", s); gsub(/"[^"]*"/, " ", s); return s }
function norm(s) { s = tolower(s); gsub(/[^a-z0-9%]+/, " ", s); return " " s " " }
function remove_term(s, t,    i) {
  while ((i = index(s, t)) > 0) s = substr(s, 1, i - 1) " " substr(s, i + length(t))
  return s
}
function addpat(id, re, stmt) { NP++; pid[NP] = id; pre[NP] = re; pstmt[NP] = stmt }
function lint_text(raw, isstmt,    s, t, m, rest, tt, tn, i, term) {
  nhit = 0; noverb = 0; esc = 0
  s = raw
  m = index(s, "claim-lint-allow: ")
  if (m > 0) {
    rest = substr(s, m + 18)
    if (rest ~ /^[^ ].* -- [^ ]/) {
      tt = substr(rest, 1, index(rest, " -- ") - 1)
      esc = 1
      s = substr(s, 1, m - 1)
    }
  }
  t = norm(strip(s))
  if (esc) { tn = norm(tt); if (tn != "  ") t = remove_term(t, tn) }
  for (i = 1; i <= NP; i++) {
    if (pstmt[i] && !isstmt) continue
    if (match(t, pre[i])) {
      nhit++
      hitid[nhit] = pid[i]
      term = substr(t, RSTART, RLENGTH); gsub(/^ +| +$/, "", term)
      hitterm[nhit] = term
    }
  }
  if (isstmt && t !~ / (reports|produces|refuses|rejects|matches|fails) /) noverb = 1
}
BEGIN {
  # always banned (D-40)
  addpat("cycle-accurate", " cycle accurate ", 0)
  addpat("hardware-accurate", " hardware accurate ", 0)
  addpat("bit-perfect", " bit perfect ", 0)
  addpat("perfect", " perfect(ly)? ", 0)
  addpat("flawless", " flawless ", 0)
  addpat("fully-x", " fully (accurate|compatible|supported) ", 0)
  addpat("percent-x", " [0-9]+ ?% (compatible|accurate|playable|working) ", 0)
  addpat("plays-x", " plays? (all|every|most) ", 0)
  addpat("compatible-with-x", " compatible with (all|most|every) ", 0)
  addpat("hundred-percent", " 100% ", 0)
  # plan 11-09 (verifier W9): three phrasings the first list missed; still a lexical tripwire, not a guard against every wording
  addpat("matches-real-console", " matches (the |a )?(real|actual|original) (console|hardware|snes|super nintendo) ", 0)
  addpat("faithful-to-console", " faithful to (the |a )?(real |actual |original )?(console|hardware|snes|super nintendo) ", 0)
  addpat("restores-any", " restores? (any|every|all) (game|games|cartridge|cartridges|rom|roms|title|titles|save|saves|state|states) ", 0)
  # banned on statement lines only (D-40)
  addpat("works", " works? ", 1)
  addpat("working", " working ", 1)
  addpat("accurate", " accurate ", 1)
  addpat("accuracy", " accuracy ", 1)
  addpat("compatible", " compatible ", 1)
  addpat("supports", " supports? ", 1)
  addpat("correct", " correct(ly)? ", 1)
  nesc = 0; nquote = 0; infence = 0; seen_noverb = 0
}
FNR == 1 { infence = 0 }
MODE == "scope" {
  isclaim = (FILENAME ~ /\.claim$/)
  if (isclaim) {
    if ($0 ~ /^statement=/) { isstmt = 1 }
    else if ($0 ~ /^not_tested=/) { isstmt = 0 }
    else next
  } else {
    if ($0 ~ /^[ \t]*```/) { infence = !infence; next }
    if (infence) next
    if ($0 ~ /^owner_reply=/ || $0 ~ /^> owner: /) { nquote++; next }
    isstmt = 0
  }
  lint_text($0, isstmt)
  if (esc) nesc++
  for (i = 1; i <= nhit; i++) printf "LINT %s:%d term=%s\n", FILENAME, FNR, hitterm[i]
  if (noverb) printf "LINT %s:%d no-observable-verb\n", FILENAME, FNR
  next
}
MODE == "bad" || MODE == "good" {
  if ($0 ~ /^#/ || $0 ~ /^[ \t]*$/) next
  text = $0; isstmt = 0; wantnoverb = 0
  if (text ~ /^statement=/) { isstmt = 1; text = substr(text, 11) }
  else if (text ~ /^noverb=/) { isstmt = 1; wantnoverb = 1; text = substr(text, 8) }
  lint_text(text, isstmt)
  ncase++
  if (MODE == "bad") {
    if (wantnoverb) ok = (noverb && nhit == 0)
    else ok = (nhit > 0)
    if (wantnoverb && ok) seen_noverb = 1
    for (i = 1; i <= nhit; i++) covered[hitid[i]] = 1
    if (ok) nok++
    else printf "CORPUS MISMATCH bad line %d not flagged: %s\n", FNR, $0
  } else {
    ok = (nhit == 0 && noverb == 0)
    if (ok) nok++
    else printf "CORPUS MISMATCH good line %d flagged: %s\n", FNR, $0
  }
  next
}
END {
  if (MODE == "scope") {
    printf "LINT allow-escapes=%d\n", nesc
    printf "LINT quoted-skipped=%d\n", nquote
  } else {
    if (MODE == "bad") {
      for (i = 1; i <= NP; i++)
        if (!(pid[i] in covered)) printf "CORPUS MISMATCH bad pattern %s has no flagged line\n", pid[i]
      if (!seen_noverb) printf "CORPUS MISMATCH bad no noverb= line was flagged\n"
    }
    printf "CORPUS %s cases=%d ok=%d\n", MODE, ncase, nok
  }
}
AWK

run_corpus() {  # BADFILE GOODFILE : prints CORPUS lines; returns 1 on any mismatch
  local b=$1 g=$2 rc=0
  [ -f "$b" ] || { echo "ENV: bad corpus not found: $b" >&2; return 2; }
  [ -f "$g" ] || { echo "ENV: good corpus not found: $g" >&2; return 2; }
  awk -v MODE=bad -f "$T/lint.awk" "$b" > "$T/corpus.bad" || return 2
  awk -v MODE=good -f "$T/lint.awk" "$g" > "$T/corpus.good" || return 2
  cat "$T/corpus.bad" "$T/corpus.good"
  if grep -q '^CORPUS MISMATCH' "$T/corpus.bad" "$T/corpus.good"; then rc=1; fi
  # an empty corpus is a mismatch too: nothing was proven
  if ! grep -q 'cases=[1-9]' "$T/corpus.bad" || ! grep -q 'cases=[1-9]' "$T/corpus.good"; then
    echo "CORPUS MISMATCH a corpus file holds no case"
    rc=1
  fi
  return "$rc"
}

if [ "$MODE" = control ]; then
  [ -f "$GOOD" ] || { echo "ENV: good corpus not found: $GOOD" >&2; exit 2; }
  { cat "$GOOD"; printf '%s\n' 'the output is flawless'; } > "$T/good-planted.txt"
  run_corpus "$BAD" "$T/good-planted.txt"
  rc=$?
  [ "$rc" = 1 ] && { echo "FAIL-REASON: lint.corpus-mismatch the planted banned phrase was flagged in the good corpus"; exit 1; }
  [ "$rc" = 2 ] && exit 2
  echo "control: the planted banned phrase was not detected"
  exit 0
fi

if [ "$MODE" = corpus ]; then
  run_corpus "$BAD" "$GOOD"
  rc=$?
  [ "$rc" = 1 ] && { echo "FAIL-REASON: lint.corpus-mismatch"; exit 1; }
  [ "$rc" = 2 ] && exit 2
  exit 0
fi

# scope run
: > "$T/files"
for f in claims/*.claim claims/owner-local/*.claim; do [ -f "$f" ] && echo "$f" >> "$T/files"; done
[ -f README.md ] && echo README.md >> "$T/files"
if [ -d docs ]; then find docs -type f | sort >> "$T/files"; fi
printf '%s\n' "$EXTRA" | grep . >> "$T/files"
set --
while IFS= read -r f; do
  [ -f "$f" ] || { echo "ENV: lint input not found: $f" >&2; exit 2; }
  set -- "$@" "$f"
done < "$T/files"
[ $# -gt 0 ] || { echo "ENV: nothing to lint" >&2; exit 2; }
awk -v MODE=scope -f "$T/lint.awk" "$@" > "$T/out" || exit 2
cat "$T/out"
if grep -q '^LINT .* term=' "$T/out"; then echo "FAIL-REASON: lint.banned"; exit 1; fi
if grep -q '^LINT .* no-observable-verb' "$T/out"; then echo "FAIL-REASON: lint.no-observable-verb"; exit 1; fi
exit 0
