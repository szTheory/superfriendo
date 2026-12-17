#!/bin/bash
# ci-durations.sh - per-row duration statistics from retained results.tsv runs.
#
# Reads every results.tsv (columns: run_id, id, outcome, exit, reason, start, dur, control)
# and prints, per row id: runs, median seconds, maximum seconds, and the inventory timeout.
#
# Usage:
#   ci-durations.sh [--results PATH...] [--inventory PATH] [--lane LANE] [--check] [--factor N]
#
# --results  a results.tsv file, a directory containing them, or a glob (default:
#            build/check/*/results.tsv). A directory is searched one level deep.
# --check    fail (exit 1) when an inventory timeout is below factor x the observed maximum.
#            Default factor 2. The check is advisory until a Linux lane has its own numbers.
# Exit: 0 ok, 1 check failure, 2 usage or no results.
set -u
LC_ALL=C; export LC_ALL

RESULTS=()
INVENTORY=checks/inventory.tsv
LANE=""
CHECK=0
FACTOR=2

usage() {
  echo "usage: ci-durations.sh [--results PATH...] [--inventory PATH] [--lane LANE] [--check] [--factor N]" >&2
  exit 2
}

while [ $# -gt 0 ]; do
  case "$1" in
    --results)
      shift
      [ $# -gt 0 ] || usage
      while [ $# -gt 0 ]; do
        case "$1" in --*) break ;; esac
        RESULTS+=("$1"); shift
      done ;;
    --inventory) [ $# -ge 2 ] || usage; INVENTORY=$2; shift 2 ;;
    --lane) [ $# -ge 2 ] || usage; LANE=$2; shift 2 ;;
    --check) CHECK=1; shift ;;
    --factor) [ $# -ge 2 ] || usage; FACTOR=$2; shift 2 ;;
    *) usage ;;
  esac
done

case "$FACTOR" in ''|*[!0-9]*) usage ;; esac
[ "$FACTOR" -ge 1 ] || usage

if [ ${#RESULTS[@]} -eq 0 ]; then
  RESULTS=(build/check/*/results.tsv)
fi

TMP=$(mktemp -d "${TMPDIR:-/tmp}/ci-durations.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT HUP INT TERM
: > "$TMP/all"

for path in "${RESULTS[@]}"; do
  if [ -d "$path" ]; then
    for f in "$path"/*/results.tsv "$path"/results.tsv; do
      [ -f "$f" ] || continue
      awk -F'\t' 'NF >= 7 && $7 ~ /^[0-9]+$/ { print $2 "\t" $7 }' "$f" >> "$TMP/all"
    done
  elif [ -f "$path" ]; then
    awk -F'\t' 'NF >= 7 && $7 ~ /^[0-9]+$/ { print $2 "\t" $7 }' "$path" >> "$TMP/all"
  fi
done

[ -s "$TMP/all" ] || { echo "no numeric duration rows found in: ${RESULTS[*]}" >&2; exit 2; }

sort -t"$(printf '\t')" -k1,1 -k2,2n "$TMP/all" > "$TMP/sorted"

# Per-id count, median, max. Values arrive sorted, so the median index is positional.
awk -F'\t' '
  { id=$1; n[id]++; v[id, n[id]]=$2 }
  END {
    for (id in n) {
      c=n[id]
      if (c % 2 == 1) med=v[id, (c+1)/2]
      else med=(v[id, c/2] + v[id, c/2+1]) / 2
      printf "%s\t%d\t%.1f\t%d\n", id, c, med, v[id, c]
    }
  }
' "$TMP/sorted" | sort > "$TMP/stats"

# Join the inventory timeout and lane. The inventory is the source of truth for both.
awk -F'\t' -v want_lane="$LANE" '
  FNR==NR {
    if ($0 ~ /^#/ || NF < 5) next
    if ($1 == "id") next
    if (want_lane != "" && $2 != want_lane) next
    timeout[$1]=$5; lane[$1]=$2; seen[$1]=1
    next
  }
  {
    id=$1
    if (want_lane != "" && !(id in seen)) next
    t=(id in timeout) ? timeout[id] : "-"
    printf "%-28s lane=%-12s runs=%-3s median=%-7s max=%-6s timeout=%s\n", id, (id in lane ? lane[id] : "-"), $2, $3 "s", $4 "s", t
    if (!(id in timeout)) { print "  note: no inventory row for " id > "/dev/stderr" }
    else if ($4 * 1 > timeout[id] * 1) { print "  note: max " $4 "s exceeds timeout " timeout[id] "s for " id > "/dev/stderr" }
  }
' "$INVENTORY" "$TMP/stats"

if [ "$CHECK" -eq 1 ]; then
  rc=0
  while IFS="$(printf '\t')" read -r id runs med max; do
    [ -n "$id" ] || continue
    t=$(awk -F'\t' -v id="$id" -v lane="$LANE" '$0 !~ /^#/ && $1 == id && (lane == "" || $2 == lane) { print $5; exit }' "$INVENTORY")
    [ -n "$t" ] || continue
    need=$((max * FACTOR))
    if [ "$t" -lt "$need" ]; then
      echo "FAIL-REASON: ci.durations.timeout $id timeout=${t}s need>=${need}s (${FACTOR}x max ${max}s)" >&2
      rc=1
    fi
  done < "$TMP/stats"
  [ "$rc" -eq 0 ] && echo "ci-durations: all inventory timeouts >= ${FACTOR}x observed max"
  exit "$rc"
fi
exit 0
