#!/bin/bash
# classify-changes.sh - fail-closed docs-only classifier for the required lane.
#
# Prints `code=true` or `code=false`. `code=false` means every changed path is in the
# closed documentation allowlist below; anything else - an unknown path, an empty diff,
# a missing base, a shallow clone, a git error - is `code=true`.
#
# Usage:
#   classify-changes.sh --base SHA --head SHA
#   classify-changes.sh --files PATH [PATH ...]
#   classify-changes.sh --selftest
#
# With GITHUB_OUTPUT set, also appends `code=<value>` to it.
# Exit: 0 classified (either value), 2 usage or internal error (never used to skip).
set -u
LC_ALL=C; export LC_ALL

SELF=$(cd "$(dirname "$0")" 2>/dev/null && pwd -P)/$(basename "$0")

reason=""
result=""

usage() {
  echo "usage: classify-changes.sh --base SHA --head SHA | --files PATH... | --selftest" >&2
  exit 2
}

# The allowlist is a closed list of documentation paths. A file matches only if it is
# under one of the directories, or is a Markdown file at any depth.
is_doc_path() {
  case "$1" in
    docs/*|docs|.planning/*|.planning|claims/*|claims) return 0 ;;
    *.md) return 0 ;;
  esac
  return 1
}

emit() {
  result=$1
  printf 'code=%s\n' "$result"
  if [ -n "${GITHUB_OUTPUT:-}" ]; then
    printf 'code=%s\n' "$result" >> "$GITHUB_OUTPUT"
  fi
  exit 0
}

classify_files() {
  local path any=0
  for path in "$@"; do
    any=1
    if ! is_doc_path "$path"; then
      emit true
    fi
  done
  # An empty list is not evidence of a docs-only change.
  [ "$any" -eq 1 ] || emit true
  emit false
}

classify_range() {
  local base=$1 head=$2 files
  [ -n "$base" ] && [ -n "$head" ] || emit true
  # A zero base (new branch) or a shallow clone cannot produce a trustworthy diff.
  case "$base" in *[!0]*) ;; *) emit true ;; esac
  files=$(git diff --name-only "$base..$head" 2>/dev/null) || emit true
  [ -n "$files" ] || emit true
  # Word splitting is intentional: git prints one path per line.
  classify_files $files
}

selftest() {
  local tmp rc
  tmp=$(mktemp -d "${TMPDIR:-/tmp}/classify-selftest.XXXXXX") || exit 2
  trap 'rm -rf "$tmp"' EXIT HUP INT TERM
  (
    cd "$tmp" || exit 2
    git init -q . || exit 2
    git config user.email selftest@example.invalid
    git config user.name selftest
    mkdir -p docs .planning claims src
    printf 'a\n' > docs/note.md
    printf 'b\n' > .planning/state.md
    printf 'c\n' > claims/claim.md
    printf 'd\n' > README.md
    git add -A && git commit -qm base
    base=$(git rev-parse HEAD)
    printf 'e\n' > docs/more.md
    git add -A && git commit -qm docs
    head=$(git rev-parse HEAD)
    out=$("$SELF" --base "$base" --head "$head") || exit 2
    [ "$out" = "code=false" ] || { echo "selftest: docs-only classified $out" >&2; exit 1; }
    printf 'x\n' > src/core.c
    git add -A && git commit -qm code
    head2=$(git rev-parse HEAD)
    out=$("$SELF" --base "$head" --head "$head2") || exit 2
    [ "$out" = "code=true" ] || { echo "selftest: code change classified $out" >&2; exit 1; }
    out=$("$SELF" --base "" --head "$head2") || exit 2
    [ "$out" = "code=true" ] || { echo "selftest: empty base classified $out" >&2; exit 1; }
    out=$("$SELF" --files docs/a.md README.md claims/x.md) || exit 2
    [ "$out" = "code=false" ] || { echo "selftest: docs file list classified $out" >&2; exit 1; }
    out=$("$SELF" --files docs/a.md src/core.c) || exit 2
    [ "$out" = "code=true" ] || { echo "selftest: mixed file list classified $out" >&2; exit 1; }
    out=$("$SELF" --files) || exit 2
    [ "$out" = "code=true" ] || { echo "selftest: empty file list classified $out" >&2; exit 1; }
  )
  rc=$?
  [ "$rc" -eq 0 ] || { echo "FAIL-REASON: classify.selftest" >&2; exit 1; }
  echo "classify-changes: selftest ok"
  exit 0
}

mode=""
base=""
head=""
files=()
while [ $# -gt 0 ]; do
  case "$1" in
    --base) [ $# -ge 2 ] || usage; base=$2; shift 2 ;;
    --head) [ $# -ge 2 ] || usage; head=$2; shift 2 ;;
    --files)
      mode=files; shift
      while [ $# -gt 0 ]; do
        if [ ${#files[@]} -eq 0 ]; then files=("$1"); else files=("${files[@]}" "$1"); fi
        shift
      done ;;
    --selftest) mode=selftest; shift ;;
    *) usage ;;
  esac
done

case "$mode" in
  selftest) selftest ;;
  files) [ ${#files[@]} -eq 0 ] && emit true; classify_files "${files[@]}" ;;
  "") [ -n "$head" ] || usage; classify_range "$base" "$head" ;;
  *) usage ;;
esac
