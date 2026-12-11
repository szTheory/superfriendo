#!/bin/bash
# checks/ssts65816-upstream-pin.sh - the fetched full SingleStepTests 65816 set and the committed sample still
# equal the pin (plan 02-06; G3, D-22, T-02-18). A scheduled row (row ssts65816-upstream-pin): it needs the cache
# that scripts/ssts65816-fetch.sh writes, so it is never in the required lane.
# Usage: ssts65816-upstream-pin.sh [--control]. Exit 0 pinned, 1 drift, 2 environment.
#   cache  ${SUPERFRIENDO_SSTS65816_DIR:-build/third-party/ssts-65816}; a missing or incomplete cache is exit 2 with an
#          `ENV:` line naming scripts/ssts65816-fetch.sh (never a skip).
#   checks every row of fixtures/third-party/ssts-65816/MANIFEST.tsv (path, bytes, sha256), that v1/ holds no
#          other .json file, the LICENCE sha256 from the manifest header, and re-derives the sample with
#          scripts/ssts65816-select.sh into $CHECK_OUT/ssts-sample.jsonl and compares it byte for byte with the
#          committed sample. The first difference is `FAIL-REASON: ssts.pin-drift <what>`.
#   --control  runs the same manifest verification against a temp copy of the manifest with one hex digit of the
#          first row's sha256 flipped; it must print `FAIL-REASON: ssts.pin-drift` and this script then exits 1.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: ssts65816-upstream-pin.sh [--control]" >&2; exit 2 ;;
esac
[ $# -le 1 ] || { echo "usage: ssts65816-upstream-pin.sh [--control]" >&2; exit 2; }

CACHE=${SUPERFRIENDO_SSTS65816_DIR:-build/third-party/ssts-65816}
MANIFEST=fixtures/third-party/ssts-65816/MANIFEST.tsv
SAMPLE=fixtures/third-party/ssts-65816/sample.jsonl
FETCH_HINT="run scripts/ssts65816-fetch.sh"
[ -f "$MANIFEST" ] || { echo "ENV: $MANIFEST is missing" >&2; exit 2; }
[ -d "$CACHE/v1" ] && [ -f "$CACHE/LICENCE" ] || { echo "ENV: the full vector set is not fetched ($CACHE/v1 or $CACHE/LICENCE is missing); $FETCH_HINT" >&2; exit 2; }
if [ -x /sbin/sha256sum ]; then SHA=/sbin/sha256sum; elif command -v shasum >/dev/null 2>&1; then SHA="shasum -a 256"
else echo "ENV: no sha256 tool (need shasum or sha256sum)" >&2; exit 2; fi
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ssts-pin.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

# the actual table: path TAB bytes TAB sha256, sorted by path
( cd "$CACHE" && $SHA v1/*.json 2>/dev/null ) | awk '{ h = $1; $1 = ""; sub(/^ +\*?/, ""); print $0 "\t" h }' > "$T/hashes"
[ -s "$T/hashes" ] || { echo "ENV: $CACHE/v1 holds no .json file; $FETCH_HINT" >&2; exit 2; }
: > "$T/actual.unsorted"
while IFS=$'\t' read -r p h; do
  [ -f "$CACHE/$p" ] || { echo "ENV: $CACHE/$p is unreadable; $FETCH_HINT" >&2; exit 2; }
  printf '%s\t%s\t%s\n' "$p" "$(wc -c < "$CACHE/$p" | tr -d ' ')" "$h" >> "$T/actual.unsorted"
done < "$T/hashes"
sort -t "$(printf '\t')" -k1,1 "$T/actual.unsorted" > "$T/actual"
LIC_ACTUAL=$($SHA "$CACHE/LICENCE" | awk '{ print $1 }')

# verify MANIFEST-FILE: 0 pinned, 1 drift (prints the FAIL-REASON line)
verify() {
  local m=$1 want first
  awk -F'\t' '!/^#/ && $1 ~ /^v1\// { print $1 "\t" $2 "\t" $3 }' "$m" | sort -t "$(printf '\t')" -k1,1 > "$T/expected"
  want=$(sed -n 's/^# licence_sha256=//p' "$m" | head -n 1)
  if [ "$LIC_ACTUAL" != "$want" ]; then echo "FAIL-REASON: ssts.pin-drift LICENCE"; return 1; fi
  if ! cmp -s "$T/expected" "$T/actual"; then
    first=$(diff "$T/expected" "$T/actual" | awk -F'\t' '/^[<>] / { sub(/^[<>] /, "", $1); print $1; exit }')
    echo "FAIL-REASON: ssts.pin-drift ${first:-the set of files}"
    return 1
  fi
  return 0
}

if [ "$CONTROL" = 1 ]; then
  # flip the first hex digit of the first row's sha256 in a temp copy of the manifest
  awk -F'\t' -v OFS='\t' '!/^#/ && $1 ~ /^v1\// && !done { c = substr($3, 1, 1); r = (c == "0") ? "1" : "0"; $3 = r substr($3, 2); done = 1 } { print }' "$MANIFEST" > "$T/manifest.flipped" || exit 2
  if cmp -s "$MANIFEST" "$T/manifest.flipped"; then echo "FAIL-REASON: ssts.control-unchanged the control manifest equals the committed one"; exit 1; fi
  verify "$T/manifest.flipped" > "$T/ctl.out"
  rc=$?
  cat "$T/ctl.out"
  if [ "$rc" = 1 ] && grep -q '^FAIL-REASON: ssts.pin-drift' "$T/ctl.out"; then exit 1; fi
  echo "FAIL-REASON: ssts.control-passed the manifest with a flipped digit did not report ssts.pin-drift"
  exit 1
fi

verify "$MANIFEST" || exit 1

mkdir -p "$CHECK_OUT" || exit 2
if ! /bin/bash scripts/ssts65816-select.sh "$CACHE" "$CHECK_OUT/ssts-sample.jsonl" > "$T/select.out" 2>&1; then
  cat "$T/select.out"
  echo "FAIL-REASON: ssts.pin-drift sample (the selector failed on the fetched set)"
  exit 1
fi
if ! cmp -s "$CHECK_OUT/ssts-sample.jsonl" "$SAMPLE"; then
  echo "FAIL-REASON: ssts.pin-drift sample"
  exit 1
fi
echo "ssts65816-upstream-pin: 512 files, the LICENCE and the re-derived sample equal the pin"
exit 0
