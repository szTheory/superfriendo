#!/bin/bash
# checks/inventory-lint.sh - schema and tombstone lint for checks/inventory.tsv (D-10, D-11).
# A removed id must stay in the file as a `retired` row (a tombstone); tombstones stay too.
# The baseline that proves a removal does not move with the commit under test (WR-03). It is the
# union of: the checked-in append-only id list checks/inventory.ids (every id the inventory has ever
# had, one per line; a new inventory id must be appended there or the lint reports ids-unlisted),
# and, when git has them, checks/inventory.tsv and checks/inventory.ids at HEAD (catches an
# uncommitted edit to both files), at --base-ref REF (for CI: the target branch) and --baseline FILE.
# Flags: --inventory PATH (default checks/inventory.tsv), --ids FILE (default checks/inventory.ids
# when --inventory is the default, else none), --baseline FILE (an earlier inventory), --base-ref REF,
# --dag FILE (default checks/dag.tsv when --inventory is the default, else the dag checks are skipped),
# --control. A baseline source that was asked for and cannot be read (--baseline, --base-ref, the id
# list) is exit 2, never an empty baseline.
# Every violation prints `FAIL-REASON: inventory.TOKEN DETAIL`; any violation exits 1.
# Tokens: columns id duplicate lane rung timeout cmd control why removed-without-tombstone ids-unlisted
# and, from the dag table (scripts/lib/dag.awk): dag-columns dag-duplicate dag-unlisted dag-missing dag-weight
# dag-edge dag-cycle (every runnable lane needs a weight 1..4 and a valid acyclic edge set in checks/dag.tsv).
# `no-control: REASON` is accepted only in lanes scheduled, measured, owner-local, planned and retired (WR-04);
# a required (or tracer-rust) row must carry a real control that exits 1 with its token.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

INV=checks/inventory.tsv IDS="" BASE="" REF="" CONTROL=0 DAG=""
while [ $# -gt 0 ]; do
  case "$1" in
    --inventory) [ $# -ge 2 ] || exit 2; INV=$2; shift 2 ;;
    --ids) [ $# -ge 2 ] || exit 2; IDS=$2; shift 2 ;;
    --baseline) [ $# -ge 2 ] || exit 2; BASE=$2; shift 2 ;;
    --base-ref) [ $# -ge 2 ] || exit 2; REF=$2; shift 2 ;;
    --dag) [ $# -ge 2 ] || exit 2; DAG=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: inventory-lint.sh [--inventory PATH] [--ids FILE] [--baseline FILE] [--base-ref REF] [--dag FILE] [--control]" >&2; exit 2 ;;
  esac
done
[ -n "$IDS" ] || { [ "$INV" != checks/inventory.tsv ] || IDS=checks/inventory.ids; }
[ -n "$DAG" ] || { [ "$INV" != checks/inventory.tsv ] || DAG=checks/dag.tsv; }

T=$(mktemp -d "${TMPDIR:-/tmp}/sf-invlint.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

ids_of() {  # FILE : the ids in an inventory (first column) or an id list (one per line)
  awk -F'\t' '/^#/ || NF == 0 { next } $1 == "id" && $2 == "lane" { next } { print $1 }' "$1"
}

lint() {  # INVENTORY BASELINE_IDS LISTED_IDS(or empty = do not require) -> violations on stdout, exit 1 if any
  awk -F'\t' -v base="$2" -v listed="$3" '
    function bad(tok, detail) { print "FAIL-REASON: inventory." tok " " detail; nbad++ }
    function blank(s) { return s ~ /^[ \t]*$/ }
    BEGIN {
      while ((getline line < base) > 0) if (line != "") baseid[line] = 1
      if (listed != "") {
        haveids = 1
        while ((getline line < listed) > 0) if (line != "") listedid[line] = 1
      }
      lanes = " required scheduled measured owner-local planned tracer-rust retired "
      nocontrol_lanes = " scheduled measured owner-local planned retired "   # never a lane whose pass is a gate
    }
    /^#/ || /^[ \t]*$/ { next }
    !hdr {
      hdr = 1
      if ($0 != "id\tlane\trung\tcmd\ttimeout_s\tcontrol_cmd\tcontrol_reason\twhy") bad("columns", "header row")
      next
    }
    NF != 8 { bad("columns", "line " FNR " has " NF " columns, need 8"); next }
    {
      id = $1; lane = $2
      if (id !~ /^[a-z0-9][a-z0-9-]*$/) bad("id", "line " FNR)
      if (id in seen) bad("duplicate", id)
      seen[id] = 1
      if (haveids && !(id in listedid)) bad("ids-unlisted", id " is not in checks/inventory.ids (append it)")
      if (index(lanes, " " lane " ") == 0 || lane == "") bad("lane", id)
      if ($3 !~ /^L[0-6]$/) bad("rung", id)
      if ($5 !~ /^[1-9][0-9]*$/) bad("timeout", id)
      if (blank($4)) bad("cmd", id " empty")
      else if ($4 == "-" && lane != "planned" && lane != "retired") bad("cmd", id " has no command outside planned/retired")
      if (blank($6)) bad("control", id " empty control_cmd")
      else if ($6 ~ /^no-control:/) {
        r = substr($6, 12)
        if (blank(r)) bad("control", id " no-control needs a reason")
        if (index(nocontrol_lanes, " " lane " ") == 0) bad("control", id " lane " lane " needs a real negative control, no-control: is only for scheduled, measured, owner-local, planned and retired rows")
      } else if ($7 !~ /^[a-z0-9][a-z0-9.-]*$/) bad("control", id " control_reason must be a token")
      if (blank($8)) bad("why", id)
    }
    END {
      if (!hdr) bad("columns", "no header row")
      for (id in baseid) if (!(id in seen)) bad("removed-without-tombstone", id)
      exit (nbad > 0)
    }' "$1"
}

dag_lint() {  # INVENTORY DAGFILE -> `FAIL-REASON: inventory.dag-TOKEN DETAIL` lines on stdout; exit 1 if any
  local out
  out=$(awk -v mode=lint -v lane=- -v inv="$1" -f scripts/lib/dag.awk "$2" | awk '
    BEGIN { m["E_COLUMNS"] = "dag-columns"; m["E_DUP"] = "dag-duplicate"; m["E_UNKNOWN_ID"] = "dag-unlisted"
            m["E_NO_DECL"] = "dag-missing"; m["E_BAD_WEIGHT"] = "dag-weight"; m["E_BAD_EDGE"] = "dag-edge"; m["E_CYCLE"] = "dag-cycle" }
    $1 == "DAG" { t = ($2 in m) ? m[$2] : "dag-columns"; d = $0; sub(/^DAG [A-Z_]+ ?/, "", d); print "FAIL-REASON: inventory." t " " d }')
  [ -z "$out" ] && return 0
  printf '%s\n' "$out"
  return 1
}

REALIDS="$T/real.ids"
if [ -n "$IDS" ] && [ -f "$IDS" ]; then ids_of "$IDS" | sort -u > "$REALIDS"; else : > "$REALIDS"; fi

if [ "$CONTROL" = 1 ]; then
  [ -f "$INV" ] && [ -n "$IDS" ] && [ -f "$IDS" ] || { echo "ENV: the control needs $INV and its id list" >&2; exit 2; }
  # (a) a NEW inventory id that was never appended to the id list must be reported.
  { cat "$INV"; printf 'control-new-id\trequired\tL0\t/bin/bash x.sh\t30\tno-control: x\t-\tcontrol\n'; } > "$T/added.tsv"
  if lint "$T/added.tsv" "$REALIDS" "$REALIDS" > "$T/added.out"; then
    echo "control: an inventory id missing from the id list was not detected"
    exit 0
  fi
  grep -q 'inventory.ids-unlisted control-new-id' "$T/added.out" || { echo "control: wrong report for an unlisted id"; exit 0; }
  # (c) a required row that trades its control for a stated reason must be reported (WR-04).
  { cat "$INV"; printf 'control-no-ctl\trequired\tL0\t/bin/bash x.sh\t30\tno-control: by hand\t-\tcontrol\n'; } > "$T/noctl.tsv"
  printf 'control-no-ctl\n' | cat "$REALIDS" - > "$T/noctl.ids"
  if lint "$T/noctl.tsv" "$REALIDS" "$T/noctl.ids" > "$T/noctl.out"; then
    echo "control: a required row with no-control was not detected"
    exit 0
  fi
  grep -q 'inventory.control control-no-ctl' "$T/noctl.out" || { echo "control: wrong report for a required no-control row"; exit 0; }
  # (d) the dag table: a missing declaration, a bad weight, a cycle and an unknown edge must each be reported.
  if [ -n "$DAG" ] && [ -f "$DAG" ]; then
    awk -F'\t' -v OFS='\t' '$1 == "bash32-compat" { next } { print }' "$DAG" > "$T/dag-missing.tsv"
    if dag_lint "$INV" "$T/dag-missing.tsv" > "$T/dag-missing.out"; then echo "control: a missing dag declaration was not detected"; exit 0; fi
    grep -q 'inventory.dag-missing bash32-compat' "$T/dag-missing.out" || { echo "control: wrong report for a missing dag declaration"; exit 0; }
    awk -F'\t' -v OFS='\t' '$1 == "gen-l0-repro" { $2 = 0 } { print }' "$DAG" > "$T/dag-weight.tsv"
    if dag_lint "$INV" "$T/dag-weight.tsv" > "$T/dag-weight.out"; then echo "control: a bad dag weight was not detected"; exit 0; fi
    grep -q 'inventory.dag-weight gen-l0-repro' "$T/dag-weight.out" || { echo "control: wrong report for a bad dag weight"; exit 0; }
    awk -F'\t' -v OFS='\t' '$1 == "s0-source" { $3 = "build-relocate" } { print }' "$DAG" > "$T/dag-cycle.tsv"
    if dag_lint "$INV" "$T/dag-cycle.tsv" > "$T/dag-cycle.out"; then echo "control: a dag cycle was not detected"; exit 0; fi
    grep -q 'inventory.dag-cycle' "$T/dag-cycle.out" || { echo "control: wrong report for a dag cycle"; exit 0; }
    awk -F'\t' -v OFS='\t' '$1 == "gen-l0-repro" { $3 = "no-such-row" } { print }' "$DAG" > "$T/dag-edge.tsv"
    if dag_lint "$INV" "$T/dag-edge.tsv" > "$T/dag-edge.out"; then echo "control: an unknown dag edge was not detected"; exit 0; fi
    grep -q 'inventory.dag-edge gen-l0-repro' "$T/dag-edge.out" || { echo "control: wrong report for an unknown dag edge"; exit 0; }
  fi
  # (b) delete the first non-selftest id from a copy of the real inventory. The ONLY baseline is the
  # checked-in id list (git is not consulted), as in a clean CI checkout where HEAD equals the tree.
  awk -F'\t' '/^#/ || NF == 0 || ($1 == "id" && $2 == "lane") { print; next }
    !gone && $1 != "checker-selftest" { gone = 1; next } { print }' "$INV" > "$T/mutated.tsv"
  if lint "$T/mutated.tsv" "$REALIDS" ""; then
    echo "control: removal without tombstone was not detected"
    exit 0
  fi
  exit 1
fi

[ -f "$INV" ] || { echo "ENV: inventory not found: $INV" >&2; exit 2; }
if [ -n "$IDS" ] && [ ! -f "$IDS" ]; then echo "ENV: id list not found: $IDS (expected the append-only list of every inventory id)" >&2; exit 2; fi
ALL="$T/baseline.ids"
cp "$REALIDS" "$ALL"
add_inventory() {  # LABEL FILE : fold an earlier inventory or id list into the baseline
  ids_of "$2" >> "$ALL" || { echo "ENV: cannot read $1" >&2; exit 2; }
}
if [ -n "$BASE" ]; then
  [ -f "$BASE" ] || { echo "ENV: --baseline not found: $BASE" >&2; exit 2; }
  add_inventory "--baseline $BASE" "$BASE"
fi
if [ "$INV" = checks/inventory.tsv ] && git rev-parse --git-dir >/dev/null 2>&1; then
  for src in checks/inventory.tsv checks/inventory.ids; do
    # HEAD: a file HEAD does not have yet (bootstrap) adds nothing, which is not a baseline failure.
    if git cat-file -e "HEAD:$src" 2>/dev/null; then
      git show "HEAD:$src" > "$T/head.src" 2>/dev/null || { echo "ENV: cannot read HEAD:$src" >&2; exit 2; }
      add_inventory "HEAD:$src" "$T/head.src"
    fi
    if [ -n "$REF" ]; then
      git cat-file -e "$REF:$src" 2>/dev/null || { [ "$src" = checks/inventory.ids ] && continue; echo "ENV: --base-ref $REF has no $src" >&2; exit 2; }
      git show "$REF:$src" > "$T/ref.src" 2>/dev/null || { echo "ENV: cannot read $REF:$src" >&2; exit 2; }
      add_inventory "$REF:$src" "$T/ref.src"
    fi
  done
elif [ -n "$REF" ]; then
  echo "ENV: --base-ref needs the default inventory inside a git work tree" >&2; exit 2
fi
sort -u "$ALL" -o "$ALL"
lint "$INV" "$ALL" "$([ -n "$IDS" ] && echo "$REALIDS")" || exit 1
if [ -n "$DAG" ]; then
  [ -f "$DAG" ] || { echo "ENV: dag table not found: $DAG" >&2; exit 2; }
  dag_lint "$INV" "$DAG" || exit 1
fi
echo "inventory-lint: $INV ok"
