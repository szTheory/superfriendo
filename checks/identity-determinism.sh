#!/bin/bash
# checks/identity-determinism.sh - two real runs on one tree give byte-identical identity records
# (FND-04, D-23, D-24: host paths, time or run ids must not leak into records or artifacts).
# Builds a mini inventory with the real rows gen-l0-repro, build-relocate, l0-replay and identity-validate
# (copied from checks/inventory.tsv) and a mini checks dir of symlinks to exactly the top-level
# checks/*.sh files those four rows reference (derived with awk from the MINI rows: the runner's E_ORPHAN
# scan lists every top-level CHECKS_DIR/*.sh, so the real checks/ would make both runs exit 3). Each row
# still executes `/bin/bash checks/ID.sh` from the repository root; the symlinks resolve to the same files.
# Then runs two independent real `scripts/check.sh` mini lanes, one with `--out T/a` and one with
# `--out T/b`, overlapping their independent work with serial CMake builds, and requires both runs to exit 0 with no RECONCILE line (else `FAIL-REASON:
# identity.mini-run EXIT`; a failing run is never compared) and run-identity.txt of T/a and T/b to be
# byte-identical.
# Output: `IDENTITY identical keys=N`, or one `IDENTITY differs KEY` line per differing key (sorted)
# followed by `FAIL-REASON: identity.nondeterministic`.
# The mini lane has no claim-check row (the L0 claim cites evidence rows that are not in it), so the
# records of both runs carry `claim_summary=not-in-lane` and identity-validate skips the summary lint.
# `--control` calls identity_write twice on a synthetic world with the same inputs except that the second
# results file marks one row FAIL; it must report identity.nondeterministic.
# Exit 0 identical, 1 differs or a mini run failed, 2 environment.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
# shellcheck source=../scripts/lib/identity.sh
. "$ROOT/scripts/lib/identity.sh"

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: identity-determinism.sh [--control]" >&2; exit 2 ;;
esac

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-iddet.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

compare_records() {  # A B : print the IDENTITY result; return 0 identical, 1 differs
  local n
  # key = text before the first '=', except a claim line whose key is `claim=ID`
  awk '
    function key(l,    k) { if (l ~ /^claim=/) { k = l; sub(/ .*/, "", k); return k } k = l; sub(/=.*/, "", k); return k }
    FNR == NR { a[key($0)] = $0; next }
    { b[key($0)] = $0 }
    END {
      for (k in a) if (!(k in b) || a[k] != b[k]) print "IDENTITY differs " k
      for (k in b) if (!(k in a)) print "IDENTITY differs " k
    }' "$1" "$2" | sort -u > "$T/diff.txt"
  if [ -s "$T/diff.txt" ]; then
    cat "$T/diff.txt"
    return 1
  fi
  if ! cmp -s "$1" "$2"; then echo "IDENTITY differs (bytes)"; return 1; fi
  n=$(grep -c . "$1")
  echo "IDENTITY identical keys=$n"
  return 0
}

if [ "$CONTROL" = 1 ]; then
  W="$T/world"
  mkdir -p "$W/work/prefix-plain/lib" "$W/work/prefix-plain/include/superfriendo" "$W/work/consumer-build" \
    "$W/work/fixtures" "$W/logs" || exit 2
  printf 'archive\n' > "$W/work/prefix-plain/lib/libsuperfriendo.a"
  printf 'header\n' > "$W/work/prefix-plain/include/superfriendo/superfriendo.h"
  printf 'consumer\n' > "$W/work/consumer-build/superfriendo-replay"
  printf 'content\n' > "$W/work/fixtures/diag-l0.bin"
  {
    echo "seed=0123456789abcdef"; echo "seed_source=recording"; echo "power_on_policy=l0-splitmix64-v0"
    echo "digest.progress=1111111111111111111111111111111111111111111111111111111111111111 (repeatability observation)"
    echo "digest.video=2222222222222222222222222222222222222222222222222222222222222222 (repeatability observation)"
    echo "digest.audio=3333333333333333333333333333333333333333333333333333333333333333 (repeatability observation)"
  } > "$W/logs/l0-replay.log"
  P=$(printf '\t')
  { printf 'r1%sgen-l0-repro%sPASS%s0%s-%s0%s0%sPASS\n' "$P" "$P" "$P" "$P" "$P" "$P" "$P"
    printf 'r1%sl0-replay%sPASS%s0%s-%s0%s0%sPASS\n' "$P" "$P" "$P" "$P" "$P" "$P" "$P"
    printf 'RUN-COMPLETE required=2 passed=2\n'; } > "$W/results-a.tsv"
  sed 's/l0-replay'"$P"'PASS/l0-replay'"$P"'FAIL/' "$W/results-a.tsv" > "$W/results-b.tsv"
  export CHECK_OUT="$W/work" CHECK_LANE=required CHECK_WORKTREE=clean
  export CHECK_TREE_SHA256=0000000000000000000000000000000000000000000000000000000000000000
  identity_write "$W/a.txt" "$W/results-a.tsv" checks/inventory.tsv "$W/logs" || exit 2
  identity_write "$W/b.txt" "$W/results-b.tsv" checks/inventory.tsv "$W/logs" || exit 2
  if compare_records "$W/a.txt" "$W/b.txt"; then
    echo "control: two records from different results were identical"
    exit 0
  fi
  echo "FAIL-REASON: identity.nondeterministic the control records differ by construction"
  exit 1
fi

# ------------------------------------------------------------------ real two-run comparison
INV=checks/inventory.tsv
[ -f "$INV" ] || { echo "ENV: $INV not found" >&2; exit 2; }
HDR=$(awk '/^#/ || NF == 0 { next } { print; exit }' "$INV")
{
  printf '%s\n' "$HDR"
  for id in gen-l0-repro build-relocate l0-replay identity-validate; do
    awk -F'\t' -v id="$id" '$1 == id && $2 == "required" { print; found = 1 } END { exit !found }' "$INV" ||
      { echo "ENV: $INV has no required row $id" >&2; exit 2; }
  done
} > "$T/mini.tsv" || exit 2

# the checks/*.sh files the MINI rows reference (cmd and control_cmd), not a hand-written list
mkdir -p "$T/checks" || exit 2
awk -F'\t' '/^#/ || NF == 0 || ($1 == "id" && $2 == "lane") { next }
  { for (c = 4; c <= 6; c += 2) { n = split($c, tok, /[ \t]+/)
      for (i = 1; i <= n; i++) if (tok[i] ~ /(^|\/)checks\/[^\/]+\.sh$/) { b = tok[i]; sub(/^.*\//, "", b); print b } } }' \
  "$T/mini.tsv" | sort -u > "$T/referenced.txt"
[ -s "$T/referenced.txt" ] || { echo "ENV: the mini rows reference no checks/*.sh" >&2; exit 2; }
while IFS= read -r s; do
  [ -f "$ROOT/checks/$s" ] || { echo "ENV: $ROOT/checks/$s is referenced by a mini row but missing" >&2; exit 2; }
  ln -s "$ROOT/checks/$s" "$T/checks/$s" || exit 2
done < "$T/referenced.txt"

# Both runs remain fresh and complete: no shared build dirs, installed libraries,
# consumers, records, or cached compiler outputs. The helper waits for both and
# rejects either failure/reconciliation/missing record before comparison.
/bin/bash "$ROOT/scripts/lib/identity-runs.sh" "$ROOT/scripts/check.sh" "$T/mini.tsv" "$T/checks" "$T"
PAIR_RC=$?
# Retain each run's records and row timings without retaining its build products.
EVIDENCE="$CHECK_OUT/identity-determinism"
mkdir -p "$EVIDENCE" || exit 2
rm -f "$EVIDENCE/a.log" "$EVIDENCE/b.log" "$EVIDENCE/a.identity.txt" "$EVIDENCE/b.identity.txt" \
  "$EVIDENCE/a.timing.tsv" "$EVIDENCE/b.timing.tsv"
for run in a b; do
  [ ! -f "$T/$run.log" ] || cp "$T/$run.log" "$EVIDENCE/$run.log" || exit 2
  [ ! -f "$T/$run/run-identity.txt" ] || cp "$T/$run/run-identity.txt" "$EVIDENCE/$run.identity.txt" || exit 2
  for file in "$T/$run"/*/timing.txt; do
    [ ! -f "$file" ] || cp "$file" "$EVIDENCE/$run.timing.tsv" || exit 2
  done
done
[ "$PAIR_RC" = 0 ] || exit "$PAIR_RC"

if compare_records "$T/a/run-identity.txt" "$T/b/run-identity.txt"; then
  exit 0
fi
echo "FAIL-REASON: identity.nondeterministic two runs on one tree produced different identity records"
exit 1
