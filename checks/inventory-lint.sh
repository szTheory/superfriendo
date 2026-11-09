#!/bin/bash
# checks/inventory-lint.sh - schema and tombstone lint for checks/inventory.tsv (D-10, D-11).
# Flags: --inventory PATH (default checks/inventory.tsv), --baseline FILE (the earlier
# inventory to compare ids against; default `git show HEAD:checks/inventory.tsv`, an empty
# baseline when HEAD has none or when --inventory points elsewhere), --control.
# Every violation prints `FAIL-REASON: inventory.TOKEN DETAIL`; any violation exits 1.
# Tokens: columns id duplicate lane rung timeout cmd control why removed-without-tombstone.
# A removed id must stay in the file as a `retired` row (a tombstone); tombstones stay too.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

INV=checks/inventory.tsv BASE="" CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --inventory) [ $# -ge 2 ] || exit 2; INV=$2; shift 2 ;;
    --baseline) [ $# -ge 2 ] || exit 2; BASE=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: inventory-lint.sh [--inventory PATH] [--baseline FILE] [--control]" >&2; exit 2 ;;
  esac
done

T=$(mktemp -d "${TMPDIR:-/tmp}/sf-invlint.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

lint() {  # INVENTORY BASELINE -> violations on stdout, exit 1 if any
  awk -F'\t' -v base="$2" '
    function bad(tok, detail) { print "FAIL-REASON: inventory." tok " " detail; nbad++ }
    function blank(s) { return s ~ /^[ \t]*$/ }
    BEGIN {
      while ((getline line < base) > 0) {
        if (line ~ /^#/ || line ~ /^[ \t]*$/) continue
        split(line, b, "\t")
        if (b[1] == "id" && b[2] == "lane") continue
        baseid[b[1]] = 1
      }
      lanes = " required scheduled measured owner-local planned tracer-rust retired "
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
      if (index(lanes, " " lane " ") == 0 || lane == "") bad("lane", id)
      if ($3 !~ /^L[0-6]$/) bad("rung", id)
      if ($5 !~ /^[1-9][0-9]*$/) bad("timeout", id)
      if (blank($4)) bad("cmd", id " empty")
      else if ($4 == "-" && lane != "planned" && lane != "retired") bad("cmd", id " has no command outside planned/retired")
      if (blank($6)) bad("control", id " empty control_cmd")
      else if ($6 ~ /^no-control:/) {
        r = substr($6, 12)
        if (blank(r)) bad("control", id " no-control needs a reason")
      } else if ($7 !~ /^[a-z0-9][a-z0-9.-]*$/) bad("control", id " control_reason must be a token")
      if (blank($8)) bad("why", id)
    }
    END {
      if (!hdr) bad("columns", "no header row")
      for (id in baseid) if (!(id in seen)) bad("removed-without-tombstone", id)
      exit (nbad > 0)
    }' "$1"
}

if [ "$CONTROL" = 1 ]; then
  # Delete the first non-selftest id from a copy of the real inventory; the real file is
  # the stand-in for the earlier (HEAD) baseline that still lists it, with no tombstone.
  awk -F'\t' '/^#/ || NF == 0 || ($1 == "id" && $2 == "lane") { print; next }
    !gone && $1 != "checker-selftest" { gone = 1; next } { print }' "$INV" > "$T/mutated.tsv"
  if lint "$T/mutated.tsv" "$INV"; then
    echo "control: removal without tombstone was not detected"
    exit 0
  fi
  exit 1
fi

if [ -z "$BASE" ]; then
  : > "$T/base.tsv"
  if [ "$INV" = checks/inventory.tsv ]; then
    git show HEAD:checks/inventory.tsv > "$T/base.tsv" 2>/dev/null || : > "$T/base.tsv"
  fi
  BASE="$T/base.tsv"
fi
[ -f "$INV" ] || { echo "ENV: inventory not found: $INV" >&2; exit 2; }
lint "$INV" "$BASE" || exit 1
echo "inventory-lint: $INV ok"
