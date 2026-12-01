#!/bin/bash
# scripts/tests/lane-accounting.sh - cheap reconcile preflight over the REAL inventory with SYNTHETIC results.
# NOT an inventory row: run it before spending any required-lane window. It executes no inventory row, never
# calls scripts/check.sh, reads and writes nothing under build/, and uses a scratch directory only.
# It proves inventory vs checks/*.sh accounting (E_ORPHAN, E_MISSING, ...) and nothing about row behavior or timing.
#   lane-accounting.sh [CASE...]   no argument runs every case
#   lane-accounting.sh --control   positive case against a checks list with a fake orphan: must exit 1
# Prints `CASE NAME ok` or `CASE NAME FAIL ...`; exits 0 only when every selected case passes.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
INV=checks/inventory.tsv
AWK=scripts/lib/reconcile.awk
RUN=lane-accounting-run
T=$(mktemp -d "${TMPDIR:-/tmp}/sf-laneacct.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
trap 'exit 129' HUP
BAD=0

usage() { echo "usage: lane-accounting.sh [--control | positive negative-orphan-fake negative-orphan-stripped-ref negative-missing]" >&2; exit 2; }

[ -f "$INV" ] && [ -f "$AWK" ] || { echo "ENV: $INV or $AWK missing" >&2; exit 2; }

# the real checks list, as scripts/check.sh builds it: basenames of checks/*.sh
: > "$T/real.list"
for f in checks/*.sh; do [ -e "$f" ] && echo "${f##*/}" >> "$T/real.list"; done
[ -s "$T/real.list" ] || { echo "ENV: no checks/*.sh" >&2; exit 2; }

# required-lane ids in inventory order
awk -F'\t' '/^#/ || /^[ \t]*$/ || ($1=="id" && $2=="lane") {next} $2=="required" {print $1}' "$INV" > "$T/ids"
N=$(wc -l < "$T/ids" | tr -d ' ')
[ "$N" -gt 0 ] || { echo "ENV: no required rows in $INV" >&2; exit 2; }

synth() {  # IDFILE OUT : one PASS record per id, then the sentinel
  n=$(wc -l < "$1" | tr -d ' ')
  awk -v r="$RUN" -F'\n' '{printf "%s\t%s\tPASS\t0\t-\t0\t1\tpass\n", r, $1}' "$1" > "$2"
  printf 'RUN-COMPLETE required=%s passed=%s\n' "$n" "$n" >> "$2"
}
recon() {  # INV RES LIST
  awk -v lane=required -v run_id="$RUN" -v inv="$1" -v res="$2" -v chk="$3" -f "$AWK" | sort -u
}
pass() { echo "CASE $1 ok"; }
fail() { echo "CASE $1 FAIL $2"; BAD=$((BAD + 1)); }

synth "$T/ids" "$T/res"

c_positive() {
  out=$(recon "$INV" "$T/res" "$T/real.list")
  echo "required rows: $N"
  if [ -z "$out" ]; then pass positive; else fail positive "reconcile printed: $(echo "$out" | tr '\n' ';')"; fi
}
c_fake() {
  { cat "$T/real.list"; echo zz-lane-accounting-fake.sh; } > "$T/fake.list"
  out=$(recon "$INV" "$T/res" "$T/fake.list")
  if [ "$out" = "RECONCILE E_ORPHAN zz-lane-accounting-fake.sh" ]; then pass negative-orphan-fake; else fail negative-orphan-fake "got: $out"; fi
}
c_stripped() {
  sed 's#checks/package-manifest\.sh#checks/package-manifest.gone#g' "$INV" > "$T/inv.stripped"
  out=$(recon "$T/inv.stripped" "$T/res" "$T/real.list")
  if [ "$out" = "RECONCILE E_ORPHAN package-manifest.sh" ]; then pass negative-orphan-stripped-ref; else fail negative-orphan-stripped-ref "got: $out"; fi
}
c_missing() {
  first=$(sed -n 1p "$T/ids")
  sed 1d "$T/ids" > "$T/ids.short"
  synth "$T/ids.short" "$T/res.short"
  out=$(recon "$INV" "$T/res.short" "$T/real.list")
  if [ "$out" = "RECONCILE E_MISSING $first" ]; then pass negative-missing; else fail negative-missing "got: $out"; fi
}

if [ "${1:-}" = "--control" ]; then
  [ $# -eq 1 ] || usage
  { cat "$T/real.list"; echo zz-lane-accounting-fake.sh; } > "$T/fake.list"
  out=$(recon "$INV" "$T/res" "$T/fake.list")
  if [ -n "$out" ]; then
    echo "$out"
    echo "FAIL-REASON: lane-accounting.orphan reconcile reported lines the positive case requires to be empty"
    exit 1
  fi
  echo "control did not fail" >&2
  exit 3
fi

if [ $# -eq 0 ]; then set -- positive negative-orphan-fake negative-orphan-stripped-ref negative-missing; fi
for c in "$@"; do
  case "$c" in
    positive) c_positive ;;
    negative-orphan-fake) c_fake ;;
    negative-orphan-stripped-ref) c_stripped ;;
    negative-missing) c_missing ;;
    *) usage ;;
  esac
done
[ "$BAD" -eq 0 ]
