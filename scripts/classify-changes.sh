#!/bin/bash
# scripts/classify-changes.sh - decide whether a change needs the full required lane.
#
# The required workflow always runs the light lane (shard 3). The two full-lane shards
# (1 and 2) run only when the change can affect code. A change is documentation-only when
# every changed path is under .planning/, under docs/, or is a Markdown file; the light
# lane still runs every doc check (scheduler-adr, language-record, claim-lint, ...).
#
# Fail closed: a missing base, a missing commit, a git error or an empty diff all print
# code=true, so the full lane runs rather than being skipped on a classifier fault.
#
# Usage: scripts/classify-changes.sh --base REF --head REF
# Prints one line, code=true|false, on stdout. Diagnostics go to stderr.
set -u
LC_ALL=C; export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

BASE="" HEAD=""
usage() {
  echo "usage: classify-changes.sh --base REF --head REF" >&2
  exit 2
}
while [ $# -gt 0 ]; do
  case "$1" in
    --base) [ $# -ge 2 ] || usage; BASE=$2; shift 2 ;;
    --head) [ $# -ge 2 ] || usage; HEAD=$2; shift 2 ;;
    *) usage ;;
  esac
done
[ -n "$BASE" ] || { echo "classify-changes: no base ref; failing closed" >&2; echo 'code=true'; exit 0; }
[ -n "$HEAD" ] || HEAD=HEAD

# A zero object id means "no previous commit" (a new branch); treat it as code.
case "$BASE" in
  *[!0]*) ;;
  *) echo "classify-changes: base is the zero object id; failing closed" >&2; echo 'code=true'; exit 0 ;;
esac
case "$HEAD" in
  *[!0]*) ;;
  *) echo "classify-changes: head is the zero object id; failing closed" >&2; echo 'code=true'; exit 0 ;;
esac

git cat-file -e "$BASE^{commit}" 2>/dev/null || {
  echo "classify-changes: base $BASE is not a commit; failing closed" >&2
  echo 'code=true'
  exit 0
}
git cat-file -e "$HEAD^{commit}" 2>/dev/null || {
  echo "classify-changes: head $HEAD is not a commit; failing closed" >&2
  echo 'code=true'
  exit 0
}

paths=$(git diff --name-only --no-renames "$BASE"..."$HEAD" 2>/dev/null) || {
  echo "classify-changes: git diff failed; failing closed" >&2
  echo 'code=true'
  exit 0
}
[ -n "$paths" ] || {
  echo "classify-changes: empty diff; failing closed" >&2
  echo 'code=true'
  exit 0
}

code=false
while IFS= read -r path; do
  [ -n "$path" ] || continue
  case "$path" in
    .planning|.planning/*|docs|docs/*|*.md) ;;
    *) code=true ;;
  esac
done <<EOP
$paths
EOP

echo "code=$code"
