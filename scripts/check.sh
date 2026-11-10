#!/bin/bash
# scripts/check.sh - the canonical local command (D-09, FND-01..03). Stock macOS bash 3.2.
# Runs exactly the inventoried rows of one lane in file order, runs each row's control,
# writes records itself, reconciles inventory against records, and never skips quietly.
# Exit: 0 pass, 1 check/control failed, 2 environment, 3 inventory/reconciliation,
# 130/143/129 cancelled. Details: docs/checks.md. No network, no installs, no language tools.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
# shellcheck source=lib/run-row.sh
. "$ROOT/scripts/lib/run-row.sh"

LANE=required INV=checks/inventory.tsv CHECKS_DIR=checks OUT=build/check REQUIRE_CLEAN=0
usage() {
  echo "usage: scripts/check.sh [--lane NAME] [--inventory PATH] [--checks-dir DIR] [--out DIR] [--require-clean]" >&2
  echo "lanes: required scheduled measured owner-local tracer-rust (default required)." >&2
  echo "relative paths are relative to the repository root; see docs/checks.md" >&2
  exit 2
}
while [ $# -gt 0 ]; do
  case "$1" in
    --lane) [ $# -ge 2 ] || usage; LANE=$2; shift 2 ;;
    --inventory) [ $# -ge 2 ] || usage; INV=$2; shift 2 ;;
    --checks-dir) [ $# -ge 2 ] || usage; CHECKS_DIR=$2; shift 2 ;;
    --out) [ $# -ge 2 ] || usage; OUT=$2; shift 2 ;;
    --require-clean) REQUIRE_CLEAN=1; shift ;;
    *) usage ;;
  esac
done
case "$LANE" in required|scheduled|measured|owner-local|tracer-rust) ;; *) usage ;; esac
[ -f "$INV" ] || { echo "ENV: inventory not found: $INV" >&2; exit 2; }
[ -d "$CHECKS_DIR" ] || { echo "ENV: checks dir not found: $CHECKS_DIR" >&2; exit 2; }

# Wipe the out dir only if it is empty or was created by this command (it carries the sentinel
# file written below); never one that contains the repository. Then record identity.
SENTINEL=.xkq-check-out
if [ -e "$OUT" ]; then
  OA=$(cd "$OUT" 2>/dev/null && pwd -P) || { echo "ENV: --out is not a directory: $OUT" >&2; exit 2; }
  case "$ROOT/" in "$OA"/*) echo "ENV: refusing to wipe $OA (contains the repository)" >&2; exit 2 ;; esac
  [ "$OA" != / ] || { echo "ENV: refusing to wipe /" >&2; exit 2; }
  if [ -n "$(ls -A "$OA")" ] && [ ! -f "$OA/$SENTINEL" ]; then
    # Residue of a standalone check script (it creates only work/) or of a pre-sentinel run (work/ plus
    # run-id dirs) is still ours; any other entry makes this not a directory the runner created.
    for e in "$OA"/* "$OA"/.[!.]* "$OA"/..?*; do
      [ -e "$e" ] || [ -L "$e" ] || continue
      case "${e##*/}" in
        work|[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]T[0-9][0-9][0-9][0-9][0-9][0-9]Z-*) ;;
        *) echo "ENV: refusing to wipe $OA: not empty and not created by scripts/check.sh (no $SENTINEL, has ${e##*/})" >&2; exit 2 ;;
      esac
    done
  fi
  rm -rf "$OA"
fi
RUN_ID="$(date -u +%Y%m%dT%H%M%SZ)-$$"
mkdir -p "$OUT/work" "$OUT/$RUN_ID/logs" || exit 2
: > "$OUT/$SENTINEL" || exit 2
OUT=$(cd "$OUT" && pwd -P)
RUND="$OUT/$RUN_ID"
LOGS="$RUND/logs"
RESULTS="$RUND/results.tsv"
MARK="$RUND/.timeout-mark"
: > "$RESULTS"
TH=$(/bin/bash scripts/tree-hash.sh) || { echo "ENV: tree hash failed (needs git and a sha256 tool)" >&2; exit 2; }
CHECK_TREE_SHA256=${TH%% *}
WORKTREE=${TH##*worktree=}
if [ "$REQUIRE_CLEAN" = 1 ] && [ "$WORKTREE" != clean ]; then echo "REQUIRE-CLEAN: worktree dirty"; exit 2; fi
CHECK_BUILD_ID=$(printf '%s' "$CHECK_TREE_SHA256" | cut -c1-16)
CHECK_RUN_ID=$RUN_ID CHECK_LANE=$LANE CHECK_OUT="$OUT/work" CHECK_RESULTS=$RESULTS CHECK_INVENTORY=$INV
CHECK_WORKTREE=$WORKTREE CHECK_REQUIRE_CLEAN=$REQUIRE_CLEAN
export CHECK_RUN_ID CHECK_LANE CHECK_OUT CHECK_RESULTS CHECK_INVENTORY CHECK_TREE_SHA256 CHECK_BUILD_ID CHECK_WORKTREE CHECK_REQUIRE_CLEAN
echo "check run=$RUN_ID lane=$LANE tree=$CHECK_BUILD_ID worktree=$WORKTREE"

CHILD="" WD="" CUR_ID="" CUR_START=0 DONE=0
N=0 P=0 M=0 EF=0 FF=0
RC=0 TIMEDOUT=0 OUTCOME="" REASON="" CTL="" FAILLOG=""

record() {  # id outcome exit reason start dur control -> results.tsv (the runner is the only writer)
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$RUN_ID" "$1" "$2" "$3" "$4" "$5" "$6" "$7" >> "$RESULTS"
}
cancel() {  # signal handler: record the row that was running, then leave through on_exit
  if [ -n "$CUR_ID" ]; then
    [ -n "$CHILD" ] && { stop_row "$CHILD"; CHILD=""; }
    record "$CUR_ID" FAIL "$1" E_CANCELLED "$CUR_START" "$((SECONDS - CUR_START))" -
    echo "FAIL $CUR_ID $((SECONDS - CUR_START))s E_CANCELLED"
    CUR_ID=""
  fi
  exit "$1"
}
on_exit() {
  rc=$?
  [ -n "$CHILD" ] && stop_row "$CHILD"
  [ -n "$WD" ] && kill_tree "$WD"
  if [ "$DONE" != 1 ]; then
    echo "INCOMPLETE run=$RUN_ID"
    [ "$rc" -eq 0 ] && rc=1
  fi
  exit "$rc"
}
trap 'cancel 130' INT
trap 'cancel 143' TERM
trap 'cancel 129' HUP
trap on_exit EXIT

fail_token() { awk '/^FAIL-REASON: /{ split(substr($0, 14), a, " "); print a[1]; exit }' "$1"; }
row_script() {  # basename of the checks/NAME.sh token in a cmd, empty if none
  local tok
  set -f
  for tok in $1; do
    case "$tok" in */checks/*.sh|checks/*.sh) set +f; echo "${tok##*/}"; return ;; esac
  done
  set +f
}
classify() {  # RC TIMEDOUT + log $1 -> OUTCOME REASON (a skip is a failure, never a pass)
  OUTCOME=FAIL
  if [ "$TIMEDOUT" = 1 ]; then REASON=E_TIMEOUT
  elif [ "$RC" = 77 ] || grep -q '^SKIPPED$' "$1"; then REASON=E_SKIPPED
  elif [ "$RC" = 0 ]; then OUTCOME=PASS REASON=-
  elif [ "$RC" = 2 ]; then REASON=E_ENV
  elif [ "$RC" = 1 ]; then REASON=$(fail_token "$1"); [ -n "$REASON" ] || REASON=E_FAILED
  else REASON=E_CRASH; fi
}
run_control() {  # after a passing row: exit exactly 1 AND "FAIL-REASON: TOKEN" == control_reason (D-11)
  local r tok
  case "$ctl" in
    "no-control:"*)
      r=$(printf '%s' "${ctl#no-control:}" | tr -d ' \t')
      # a required row must carry a real control (WR-04); no-control is for lanes that gate nothing
      if [ -n "$r" ] && [ "$lane" != required ]; then CTL=NONE; else CTL=FAIL; REASON=E_CONTROL_MISSING; fi ;;
    ""|-) CTL=FAIL; REASON=E_CONTROL_MISSING ;;
    *)
      FAILLOG="$LOGS/$lid.control.log"
      run_row "$tmo" "$FAILLOG" "$ctl"
      tok=$(fail_token "$FAILLOG")
      if [ "$RC" = 0 ]; then CTL=FAIL; REASON=E_CONTROL_PASSED
      elif [ "$RC" != 1 ]; then CTL=FAIL; REASON=E_CONTROL_WRONG_EXIT
      elif [ "$tok" != "$creason" ]; then CTL=FAIL; REASON=E_CONTROL_WRONG_REASON
      else CTL=PASS; fi ;;
  esac
}

# Rows are parsed by awk and joined with a non-whitespace separator, so empty fields survive.
ROWS="$RUND/.rows"
awk -F'\t' -v OFS='\037' '/^#/ || NF == 0 { next } $1 == "id" && $2 == "lane" { next }
  { print $1, $2, $3, $4, $5, $6, $7, $8 }' "$INV" > "$ROWS"
while IFS=$'\037' read -r id lane rung cmd tmo ctl creason why; do
  if [ "$lane" != "$LANE" ]; then
    [ "$lane" = retired ] || echo "NOT RUN BY THIS COMMAND (lane=$lane): $id [$why]"
    continue
  fi
  N=$((N + 1))
  lid=$(printf '%s' "$id" | tr -c 'A-Za-z0-9._-' '_')
  script=$(row_script "$cmd")
  if [ "$cmd" = "-" ] || { [ -n "$script" ] && [ ! -f "$CHECKS_DIR/$script" ]; }; then
    # Not run, no record: reconciliation reports E_MISSING for the registered row (exit 3).
    echo "FAIL $id 0s E_MISSING"; FF=$((FF + 1)); continue
  fi
  case "$tmo" in ""|*[!0-9]*|0) tmo=60 ;; esac   # inventory-lint is the gate for a bad timeout
  CUR_ID=$id CUR_START=$SECONDS CTL=-
  FAILLOG="$LOGS/$lid.log"
  run_row "$tmo" "$FAILLOG" "$cmd"
  ROWRC=$RC
  classify "$FAILLOG"
  [ "$OUTCOME" = PASS ] && run_control
  [ "$CTL" = FAIL ] && OUTCOME=FAIL
  dur=$((SECONDS - CUR_START))
  record "$id" "$OUTCOME" "$ROWRC" "$REASON" "$CUR_START" "$dur" "$CTL"
  printf '%s\t%s\t%s\n' "$id" "$CUR_START" "$dur" >> "$RUND/timing.txt"
  CUR_ID=""
  if [ "$OUTCOME" = PASS ]; then
    P=$((P + 1)); echo "PASS $id ${dur}s"
  else
    FF=$((FF + 1)); [ "$REASON" = E_ENV ] && EF=$((EF + 1))
    echo "FAIL $id ${dur}s $REASON"
    tail -n 5 "$FAILLOG" | sed 's/^/  | /'
  fi
  [ "$CTL" = PASS ] && M=$((M + 1))
done < "$ROWS"

# Reconcile inventory against records; every violation is a visible line and exit 3.
CL="$RUND/.checks"
for f in "$CHECKS_DIR"/*.sh; do [ -f "$f" ] && echo "${f##*/}"; done > "$CL"
awk -v lane="$LANE" -v run_id="$RUN_ID" -v inv="$INV" -v res="$RESULTS" -v chk="$CL" \
  -f scripts/lib/reconcile.awk | sort -u > "$RUND/reconcile.txt"
RECON=$(grep -c . "$RUND/reconcile.txt")
cat "$RUND/reconcile.txt"

[ -f "$RUND/timing.txt" ] && {
  printf 'SLOWEST: '
  sort -t "$(printf '\t')" -k3,3nr -k1,1 "$RUND/timing.txt" | head -n 5 |
    awk -F'\t' '{ printf "%s%s %ss", (NR > 1 ? ", " : ""), $1, $3 } END { print "" }'
}
printf 'RUN-COMPLETE required=%s passed=%s\n' "$N" "$P" >> "$RESULTS"
DONE=1
# D-42: each claim's rung and not-tested list, never a bare "works" line (written by claim-check only after it passed)
[ -f "$CHECK_OUT/claim-summary.txt" ] && cat "$CHECK_OUT/claim-summary.txt"

if [ "$RECON" -gt 0 ]; then CODE=3; elif [ "$EF" -gt 0 ]; then CODE=2; elif [ "$FF" -gt 0 ]; then CODE=1; else CODE=0; fi
if [ "$CODE" -eq 0 ]; then V=PASS; else V=FAIL; fi
echo "CHECK RESULT: $V ($P/$N required, $M controls, lane=$LANE) run=$RUN_ID"
exit "$CODE"
