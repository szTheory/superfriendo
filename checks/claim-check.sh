#!/bin/bash
# checks/claim-check.sh - structural claim checker (PRF-02, PRF-03, D-38, D-39, D-41).
# Usage: claim-check.sh [--claims-dir DIR] [--inventory FILE] [--results FILE] [--profiles-dir DIR]
#                       [--expect-fail TOKEN] [--control]
#   defaults: claims, $CHECK_INVENTORY (else checks/inventory.tsv), $CHECK_RESULTS, profiles
#   --expect-fail TOKEN  the given claims MUST fail with exactly TOKEN (and no other token); exit 0 then,
#                        else FAIL-REASON: claims.fixture-not-rejected
#   --control            copies the real claim into a temp claims dir, cites one inventory check that has
#                        no PASS record, and must fail with claim.evidence-not-passed
# Rules per claims/*.claim with status=current (a claim never rests on an earlier run: evidence must have
# a PASS record in the results of THIS run, read from CHECK_RESULTS):
#   required keys id status profile rung statement reviewed            claim.missing-key
#   at least one evidence= line                                         claim.no-evidence
#   at least one non-empty not_tested= line                             claim.not-tested-empty
#   every evidence id is an inventory check                             claim.evidence-unknown
#   every cited check has a PASS record in this run's results           claim.evidence-not-passed
#   rung equals the highest cited rung, one cited check sits there      claim.rung-mismatch
#   a claim citing both an L2 and an L3 check (unordered)               claim.rung-unordered
#   a claim citing an L3 check needs at least one expected_note=PATH line naming a non-empty file
#   under docs/ (the authored expected-result note, FIX-05); a missing, empty or out-of-tree note
#                                                                       claim.l3-no-expected-note
#   profile diagnostic-only only at L0; component-only profile at L0/L1; else owner_confirmed=G4:YYYY-MM-DD
#                                                                       claim.profile-unconfirmed
#   structure problems (unknown key, repeated scalar key, bad rung/status/date, statement over 200 bytes
#   or not ASCII, id not equal to the file name, empty file, no current claim)
#                                                                       claim.malformed / claim.no-claims
# A defect never cascades: a missing rung skips the rung rules, an unknown evidence id skips its
# not-passed rule, no evidence skips the rung rules, a mismatch skips the diagnostic-only rung rule.
# Summary (D-42, D-39): on a clean pass the main mode also writes $CHECK_OUT/claim-summary.txt (default
#   build/check/work): per current claim `claim ID rung=Lk/NAME profile=P worktree=clean|dirty` (the
#   worktree value is CHECK_WORKTREE, else scripts/tree-hash.sh; a dirty value adds ` (not citable: worktree
#   dirty)`) and one `  not tested: ITEM` line per not_tested entry, then `claims: N (L0 xA[, Lk xB...]);
#   no hardware profile confirmed` (that clause only while no profile file has owner_confirmed=G4:).
#   The runner prints the file before its CHECK RESULT line; identity-validate lints it.
# Output: `CLAIM id rung=Lk profile=P not_tested=N` per valid claim, findings `PATH TOKEN DETAIL`
# (all sorted under LC_ALL=C), `SWEEP NAME rejected TOKEN` lines (main mode), then on failure
# `FAIL-REASON: TOKEN` (first sorted finding). Exit 0 clean, 1 findings, 2 environment.
# The sweep builds bad claims at run time from the named L0 claim (no committed bad claim file) in a
# synthetic world: an inventory with one check at each of L0..L3 plus the live claim's evidence ids at L0,
# and results where all of them passed. Each must fail with exactly its declared token.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner
# shellcheck source=../scripts/lib/identity.sh
. "$ROOT/scripts/lib/identity.sh"

CLAIMS_DIR=claims
INV=${CHECK_INVENTORY:-checks/inventory.tsv}
RES=${CHECK_RESULTS:-}
PROFILES_DIR=profiles
EXPECT=""
CONTROL=0
usage() {
  echo "usage: claim-check.sh [--claims-dir DIR] [--inventory FILE] [--results FILE] [--profiles-dir DIR] [--expect-fail TOKEN] [--control]" >&2
  exit 2
}
while [ $# -gt 0 ]; do
  case "$1" in
    --claims-dir) [ $# -ge 2 ] || usage; CLAIMS_DIR=$2; shift 2 ;;
    --inventory) [ $# -ge 2 ] || usage; INV=$2; shift 2 ;;
    --results) [ $# -ge 2 ] || usage; RES=$2; shift 2 ;;
    --profiles-dir) [ $# -ge 2 ] || usage; PROFILES_DIR=$2; shift 2 ;;
    --expect-fail) [ $# -ge 2 ] || usage; EXPECT=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) usage ;;
  esac
done

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-claim.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

cat > "$T/check.awk" <<'AWK'
# Variables: INV RES PROFDIR. Prints "C<TAB>line" for valid claims, "F<TAB>path<TAB>token<TAB>detail".
function emit(tok, detail) { nfind++; printf "F\t%s\t%s\t%s\n", cur, tok, detail }
function rk(r) { return substr(r, 2) + 0 }
function profile_confirmed(p,    path, line, ok, rc) {
  path = PROFDIR "/" p ".profile"
  ok = 0
  while ((rc = (getline line < path)) > 0) {
    if (line ~ /^owner_confirmed=G4:[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]$/) ok = 1
  }
  if (rc >= 0) close(path)
  return ok
}
function profile_component_only(p,    path, line, ok, rc) {
  path = PROFDIR "/" p ".profile"
  ok = 0
  while ((rc = (getline line < path)) > 0) {
    if (line == "status=component-only") ok = 1
  }
  if (rc >= 0) close(path)
  return ok
}
function reset() {
  split("", seen); split("", ev); split("", nt); split("", en)
  nev = 0; nnt = 0; nen = 0; nfind = 0
  val_id = ""; val_status = ""; val_profile = ""; val_rung = ""; val_stmt = ""; val_rev = ""
}
function note_ok(p,    line, rc, ok) {
  if (p !~ /^docs\/[A-Za-z0-9._\/-]+$/ || p ~ /\.\./) return 0
  ok = 0
  while ((rc = (getline line < p)) > 0) { if (line ~ /[^ \t]/) ok = 1 }
  if (rc >= 0) close(p)
  return ok
}
function finish(    k, i, e, known, maxr, has2, has3, rungok, mism, nvalid, r) {
  if (cur == "") return
  if (val_status == "withdrawn") return
  nvalid++
  ncur++
  if (val_status != "current") {
    emit("claim.malformed", "status must be current or withdrawn")
  }
  if (!("id" in seen)) emit("claim.missing-key", "id")
  else if (val_id != base) emit("claim.malformed", "id does not equal the file name")
  if (!("status" in seen)) emit("claim.missing-key", "status")
  if (!("profile" in seen)) emit("claim.missing-key", "profile")
  else if (val_profile !~ /^[a-z0-9][a-z0-9-]*$/) emit("claim.malformed", "profile is not a safe id")
  if (!("rung" in seen)) emit("claim.missing-key", "rung")
  else if (val_rung !~ /^L[0-6]$/) emit("claim.malformed", "rung must be L0 to L6")
  if (!("statement" in seen)) emit("claim.missing-key", "statement")
  else {
    if (length(val_stmt) > 200) emit("claim.malformed", "statement is over 200 bytes")
    if (val_stmt ~ /[^ -~]/) emit("claim.malformed", "statement is not ASCII")
    if (val_stmt == "") emit("claim.malformed", "statement is empty")
  }
  if (!("reviewed" in seen)) emit("claim.missing-key", "reviewed")
  else if (val_rev !~ /^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]$/) emit("claim.malformed", "reviewed must be YYYY-MM-DD")
  if (nev == 0) emit("claim.no-evidence", "no evidence= line")
  if (nnt == 0) emit("claim.not-tested-empty", "no non-empty not_tested= line")

  rungok = (val_rung ~ /^L[0-6]$/)
  known = 0; maxr = -1; has2 = 0; has3 = 0
  for (i = 1; i <= nev; i++) {
    e = ev[i]
    if (!(e in invrung)) { emit("claim.evidence-unknown", e); continue }
    if (!(e in passed)) emit("claim.evidence-not-passed", e)
    known++
    r = rk(invrung[e])
    if (r > maxr) maxr = r
    if (r == 2) has2 = 1
    if (r == 3) has3 = 1
  }
  if (has3 && !has2) {
    nok = 0
    for (i = 1; i <= nen; i++) if (note_ok(en[i])) nok++
    if (nok == 0) emit("claim.l3-no-expected-note", "an L3 citation needs an expected_note=docs/PATH file that exists and is not empty")
  }
  mism = 0
  if (rungok && known > 0) {
    if (has2 && has3) { emit("claim.rung-unordered", "cites both an L2 and an L3 check"); mism = 1 }
    else if (rk(val_rung) != maxr) { emit("claim.rung-mismatch", "rung=" val_rung " highest cited rung=L" maxr); mism = 1 }
  }
  if ("profile" in seen && val_profile ~ /^[a-z0-9][a-z0-9-]*$/) {
    if (val_profile == "diagnostic-only") {
      if (rungok && !mism && val_rung != "L0") emit("claim.profile-unconfirmed", "diagnostic-only allows rung L0 only")
    } else if (profile_component_only(val_profile)) {
      if (rungok && !mism && val_rung !~ /^L[01]$/) emit("claim.profile-unconfirmed", "component-only profiles allow rung L0 or L1 only")
    } else if (!profile_confirmed(val_profile)) {
      emit("claim.profile-unconfirmed", "profile " val_profile " has no profile file with owner_confirmed=G4:YYYY-MM-DD")
    }
  }
  if (nfind == 0) printf "C\tCLAIM %s rung=%s profile=%s not_tested=%d\n", val_id, val_rung, val_profile, nnt
}
BEGIN {
  while ((getline line < INV) > 0) {
    if (line ~ /^#/ || line == "") continue
    n = split(line, f, "\t")
    if (f[1] == "id" && f[2] == "lane") continue
    invrung[f[1]] = f[3]
  }
  close(INV)
  if (RES != "") {
    while ((getline line < RES) > 0) {
      n = split(line, f, "\t")
      if (n >= 3 && f[3] == "PASS") passed[f[2]] = 1
    }
    close(RES)
  }
  cur = ""; ncur = 0
  reset()
}
FNR == 1 {
  finish()
  reset()
  cur = FILENAME
  base = FILENAME; sub(/^.*\//, "", base); sub(/\.claim$/, "", base)
}
{
  if ($0 ~ /^#/ || $0 ~ /^[ \t]*$/) next
  idx = index($0, "=")
  if (idx == 0) { emit("claim.malformed", "line " FNR " has no key=value"); next }
  k = substr($0, 1, idx - 1); v = substr($0, idx + 1)
  if (k == "evidence") { if (v != "") ev[++nev] = v; next }
  if (k == "not_tested") { if (v != "") nt[++nnt] = v; next }
  if (k == "expected_note") { en[++nen] = v; next }
  if (k == "id" || k == "status" || k == "profile" || k == "rung" || k == "statement" || k == "reviewed") {
    if (k in seen) { emit("claim.malformed", "repeated key " k); next }
    seen[k] = 1
    if (k == "id") val_id = v
    else if (k == "status") val_status = v
    else if (k == "profile") val_profile = v
    else if (k == "rung") val_rung = v
    else if (k == "statement") val_stmt = v
    else val_rev = v
    next
  }
  emit("claim.malformed", "unknown key " k)
}
END {
  finish()
  if (ncur == 0) { cur = "-"; emit("claim.no-claims", "no claim with status=current") }
}
AWK

# run_check CLAIMS_DIR INV RES PROFDIR OUTFILE : writes sorted CLAIM and finding lines; returns the finding count.
# Findings are "PATH<TAB>TOKEN<TAB>DETAIL" in OUTFILE.f, valid claim lines in OUTFILE.c.
run_check() {
  local cdir=$1 inv=$2 res=$3 pd=$4 out=$5 f n=0
  : > "$out.raw"; : > "$out.c"; : > "$out.f"
  set --
  for f in "$cdir"/*.claim; do
    [ -e "$f" ] || continue
    if [ ! -s "$f" ]; then printf 'F\t%s\tclaim.malformed\tempty file\n' "$f" >> "$out.raw"; continue; fi
    set -- "$@" "$f"
    n=$((n + 1))
  done
  if [ "$n" -gt 0 ]; then
    awk -v INV="$inv" -v RES="$res" -v PROFDIR="$pd" -f "$T/check.awk" "$@" >> "$out.raw"
  elif ! grep -q . "$out.raw"; then
    printf 'F\t-\tclaim.no-claims\tno claim files in %s\n' "$cdir" >> "$out.raw"
  fi
  grep '^C	' "$out.raw" | cut -f2- | sort > "$out.c"
  grep '^F	' "$out.raw" | cut -f2- | sort > "$out.f"
  return 0
}

# first_token FILE : the token of the first sorted finding, empty when none
first_token() { awk -F'\t' 'NR == 1 { print $2 }' "$1"; }
# token_set FILE : the sorted distinct tokens, space separated
token_set() { cut -f2 "$1" | sort -u | tr '\n' ' ' | sed 's/ $//'; }
print_result() {  # OUTFILE : print CLAIM lines then findings with tab turned to space
  cat "$1.c"
  tr '\t' ' ' < "$1.f"
}

[ -f "$INV" ] || { echo "ENV: inventory not found: $INV" >&2; exit 2; }

# ---------------------------------------------------------------- control
if [ "$CONTROL" = 1 ]; then
  [ -f "$CLAIMS_DIR/l0-harness-001.claim" ] || { echo "ENV: $CLAIMS_DIR/l0-harness-001.claim is missing" >&2; exit 2; }
  mkdir -p "$T/ctl/claims" "$T/ctl/profiles" || exit 2
  # results: every inventory id passed, except claim-check itself (it never has a record while it runs)
  awk -F'\t' '/^#/ || NF == 0 { next } $1 == "id" && $2 == "lane" { next } $1 != "claim-check" { printf "ctl\t%s\tPASS\t0\t-\t0\t0\tPASS\n", $1 }' "$INV" > "$T/ctl/results.tsv"
  if ! awk -F'\t' '$1 == "claim-check"' "$INV" | grep -q .; then
    echo "ENV: the inventory has no claim-check row to cite as the unpassed check" >&2; exit 2
  fi
  awk '!done && /^evidence=/ { print "evidence=claim-check"; done = 1; next } { print }' "$CLAIMS_DIR/l0-harness-001.claim" > "$T/ctl/claims/l0-harness-001.claim"
  run_check "$T/ctl/claims" "$INV" "$T/ctl/results.tsv" "$T/ctl/profiles" "$T/ctl/out"
  print_result "$T/ctl/out"
  tok=$(first_token "$T/ctl/out.f")
  if [ "$tok" = claim.evidence-not-passed ] && [ "$(token_set "$T/ctl/out.f")" = claim.evidence-not-passed ]; then
    echo "FAIL-REASON: claim.evidence-not-passed control cited a check with no PASS record"
    exit 1
  fi
  echo "FAIL-REASON: claim.control-misfire expected only claim.evidence-not-passed, got '$(token_set "$T/ctl/out.f")'"
  exit 1
fi

# ---------------------------------------------------------------- --expect-fail
if [ -n "$EXPECT" ]; then
  [ -n "$RES" ] && [ -f "$RES" ] || { echo "ENV: results file not found: ${RES:-unset}" >&2; exit 2; }
  run_check "$CLAIMS_DIR" "$INV" "$RES" "$PROFILES_DIR" "$T/exp"
  print_result "$T/exp"
  if [ "$(token_set "$T/exp.f")" = "$EXPECT" ]; then exit 0; fi
  echo "FAIL-REASON: claims.fixture-not-rejected expected only $EXPECT, got '$(token_set "$T/exp.f")'"
  exit 1
fi

# ---------------------------------------------------------------- main
if [ -z "$RES" ]; then
  # standalone feedback only: the newest results file of an earlier runner run; evidence comes from scripts/check.sh
  RES=$(ls -t build/check/*/results.tsv 2>/dev/null | head -n 1)
  [ -n "$RES" ] || { echo "ENV: CHECK_RESULTS is unset and there is no earlier build/check/*/results.tsv; run scripts/check.sh" >&2; exit 2; }
  echo "NOTE standalone run, reading $RES; only the runner's own results are evidence"
fi
[ -f "$RES" ] || { echo "ENV: results file not found: $RES" >&2; exit 2; }

run_check "$CLAIMS_DIR" "$INV" "$RES" "$PROFILES_DIR" "$T/real"
print_result "$T/real"
real_fail=0
[ -s "$T/real.f" ] && real_fail=1

# sweep (only when the real claims are sound, so the base claim is valid)
sweep_fail=0
if [ "$real_fail" = 0 ]; then
  base=$CLAIMS_DIR/l0-harness-001.claim
  # claims/owner-local/ holds claims whose evidence runs only in the owner-local lane; the sweep still
  # derives its bad claims from the committed L0 harness claim.
  [ -f "$base" ] || base=claims/l0-harness-001.claim
  [ -f "$base" ] || { echo "ENV: $CLAIMS_DIR/l0-harness-001.claim is missing" >&2; exit 2; }
  S="$T/sweep"
  mkdir -p "$S" || exit 2
  # synthetic inventory: one check at each of L0..L3, plus the live claim's evidence ids at L0
  {
    printf 'id\tlane\trung\tcmd\ttimeout_s\tcontrol_cmd\tcontrol_reason\twhy\n'
    grep '^evidence=' "$base" | sed 's/^evidence=//' | while IFS= read -r e; do
      printf '%s\trequired\tL0\t-\t1\t-\t-\tsynthetic\n' "$e"
    done
    printf 'syn-l1\trequired\tL1\t-\t1\t-\t-\tsynthetic\n'
    printf 'syn-l2\trequired\tL2\t-\t1\t-\t-\tsynthetic\n'
    printf 'syn-l3\trequired\tL3\t-\t1\t-\t-\tsynthetic\n'
    printf 'syn-earlier\trequired\tL0\t-\t1\t-\t-\tsynthetic\n'
  } > "$S/inventory.tsv"
  awk -F'\t' 'NR > 1 { printf "sweep\t%s\tPASS\t0\t-\t0\t0\tPASS\n", $1 }' "$S/inventory.tsv" > "$S/results.tsv"
  mkdir -p "$S/profiles"

  sweep_case() {  # NAME TOKEN AWKPROG : mutate the live claim, run, expect exactly TOKEN
    local name=$1 want=$2 prog=$3 d="$S/case-$1" got
    mkdir -p "$d/claims" || exit 2
    awk "$prog" "$base" > "$d/claims/l0-harness-001.claim"
    if [ "$name" = earlier-sorting-claim ]; then
      cat > "$d/claims/aa-extra-001.claim" <<'CLAIM'
id=aa-extra-001
status=current
profile=diagnostic-only
rung=L0
statement=the synthetic claim reports one passing evidence row
evidence=syn-earlier
not_tested=synthetic only
reviewed=2026-11-10
CLAIM
    fi
    run_check "$d/claims" "$S/inventory.tsv" "$S/results.tsv" "$S/profiles" "$d/out"
    got=$(token_set "$d/out.f")
    if [ -z "$got" ]; then
      echo "SWEEP $name accepted"; sweep_fail=1
    elif [ "$got" = "$want" ]; then
      echo "SWEEP $name rejected $want"
    else
      echo "SWEEP $name rejected-wrong $got expected=$want"; sweep_fail=1
    fi
  }
  sweep_case missing-rung claim.missing-key '/^rung=/ { next } { print }'
  sweep_case empty-not-tested claim.not-tested-empty '/^not_tested=/ { next } { print }'
  sweep_case unknown-evidence claim.evidence-unknown '!d && /^evidence=/ { print "evidence=syn-absent"; d = 1; next } { print }'
  sweep_case rung-above claim.rung-mismatch '/^rung=/ { print "rung=L1"; next } { print }'
  sweep_case rung-unordered claim.rung-unordered '/^evidence=/ { if (!d) { print "evidence=syn-l2"; print "evidence=syn-l3"; d = 1 } next } /^rung=/ { print "rung=L3"; next } { print }'
  sweep_case no-evidence claim.no-evidence '/^evidence=/ { next } { print }'
  sweep_case unconfirmed-profile claim.profile-unconfirmed '/^profile=/ { print "profile=ntsc-lorom"; next } { print }'
  sweep_case earlier-sorting-claim claim.missing-key '/^rung=/ { next } { print }'
  printf 'id=component-sweep\nstatus=component-only\nowner_confirmed=no\n' > "$S/profiles/component-sweep.profile"
  sweep_case component-l2-rejected claim.profile-unconfirmed '/^profile=/ { print "profile=component-sweep"; next } /^rung=/ { print "rung=L2"; next } /^evidence=/ { if (!d) { print "evidence=syn-l2"; d = 1 } next } { print }'
  printf 'id=l3-sweep\nstatus=confirmed\nowner_confirmed=G4:2026-11-11\n' > "$S/profiles/l3-sweep.profile"
  L3MUT='/^profile=/ { print "profile=l3-sweep"; next } /^rung=/ { print "rung=L3"; next } /^evidence=/ { if (!d) { print "evidence=syn-l3"; d = 1 } next }'
  sweep_case l3-without-note claim.l3-no-expected-note "$L3MUT { print }"
  sweep_case l3-note-missing-file claim.l3-no-expected-note "$L3MUT /^reviewed=/ { print \"expected_note=docs/absent-note-for-sweep.md\" } { print }"
  sweep_case l3-note-outside-docs claim.l3-no-expected-note "$L3MUT /^reviewed=/ { print \"expected_note=checks/claim-check.sh\" } { print }"
  # positive control: an L3 claim with an existing non-empty note under docs/ is accepted
  d="$S/case-l3-with-note"; mkdir -p "$d/claims" || exit 2
  awk "$L3MUT /^reviewed=/ { print \"expected_note=docs/decisions/phase6-7-owner-batch-2026-12-02.md\" } { print }" "$base" > "$d/claims/l0-harness-001.claim"
  run_check "$d/claims" "$S/inventory.tsv" "$S/results.tsv" "$S/profiles" "$d/out"
  if [ -z "$(token_set "$d/out.f")" ]; then echo "SWEEP l3-with-note accepted-as-expected"; else echo "SWEEP l3-with-note rejected $(token_set "$d/out.f") expected=none"; sweep_fail=1; fi
  sweep_case component-profile-missing claim.profile-unconfirmed '/^profile=/ { print "profile=missing-component"; next } { print }'
fi

if [ "$real_fail" = 1 ]; then
  echo "FAIL-REASON: $(first_token "$T/real.f")"
  exit 1
fi
if [ "$sweep_fail" = 1 ]; then
  echo "FAIL-REASON: claims.fixture-not-rejected a mutated claim was not rejected with exactly its declared token"
  exit 1
fi

# claim summary (D-42): only after a clean pass, so a missing file means claim-check did not pass.
SWT=${CHECK_WORKTREE:-}
if [ -z "$SWT" ]; then
  TH=$(/bin/bash "$ROOT/scripts/tree-hash.sh") || { echo "ENV: tree hash failed" >&2; exit 2; }
  SWT=${TH##*worktree=}
fi
SUFFIX=""
[ "$SWT" = clean ] || SUFFIX=" (not citable: worktree $SWT)"
mkdir -p "$CHECK_OUT" || exit 2
SUM="$CHECK_OUT/claim-summary.txt"
: > "$SUM"
NCL=0
: > "$T/rungs"
for f in "$CLAIMS_DIR"/*.claim; do
  grep -q '^status=current$' "$f" 2>/dev/null || continue
  # shellcheck disable=SC2046  # id, rung and profile hold no spaces
  set -- $(awk '/^id=/ { id = substr($0, 4) } /^rung=/ { rung = substr($0, 6) } /^profile=/ { profile = substr($0, 9) }
    END { print id, rung, profile }' "$f")
  printf 'claim %s rung=%s/%s profile=%s worktree=%s%s\n' "$1" "$2" "$(identity_rung_name "$2")" "$3" "$SWT" "$SUFFIX" >> "$SUM"
  awk '/^not_tested=./ { print "  not tested: " substr($0, 12) }' "$f" >> "$SUM"
  echo "$2" >> "$T/rungs"
  NCL=$((NCL + 1))
done
RUNGS=$(sort "$T/rungs" | uniq -c | awk '{ printf "%s%s x%d", (NR > 1 ? ", " : ""), $2, $1 }')
CONFIRMED=$(cat "$PROFILES_DIR"/*.profile 2>/dev/null | grep -c '^owner_confirmed=G4:')
if [ "$CONFIRMED" = 0 ]; then TAIL="no hardware profile confirmed"; else TAIL="$CONFIRMED hardware profile(s) confirmed"; fi
printf 'claims: %d (%s); %s\n' "$NCL" "$RUNGS" "$TAIL" >> "$SUM"
exit 0
