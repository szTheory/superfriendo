#!/bin/bash
# scripts/tree-hash.sh - source_tree_sha256 over working-tree bytes (D-23).
# Prints one line: "<64 hex> worktree=clean|dirty". Exit 2 if no sha256 tool exists.
# The hash covers sorted "MODE PATH CONTENT-SHA256" lines from
# `git ls-files -z -c -o --exclude-standard` (tracked + untracked, minus ignored),
# read from working-tree bytes, with no other exclusion list. Same bytes, same hash.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

if [ -x /sbin/sha256sum ]; then
  HASH="/sbin/sha256sum"
elif command -v shasum >/dev/null 2>&1; then
  HASH="shasum -a 256"
else
  echo "ENV: no sha256 tool: need /sbin/sha256sum or shasum (stock macOS has both)" >&2
  exit 2
fi

T=$(mktemp -d "${TMPDIR:-/tmp}/sf-tree.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
git ls-files -z -c -o --exclude-standard > "$T/list" || { echo "ENV: git ls-files failed" >&2; exit 2; }

DIRTY=0
: > "$T/lines"
while IFS= read -r -d '' f; do
  case "$f" in
    *$'\n'*) echo "ENV: path contains a newline, unsupported: $f" >&2; exit 2 ;;
  esac
  if [ -L "$f" ]; then
    mode=120000
    sum=$(printf '%s' "$(readlink "$f")" | $HASH | cut -d' ' -f1)
  elif [ -d "$f" ]; then
    echo "ENV: submodule or directory entry unsupported: $f" >&2; exit 2
  elif [ -f "$f" ]; then
    if [ -x "$f" ]; then mode=100755; else mode=100644; fi
    sum=$($HASH < "$f" | cut -d' ' -f1)
  else
    echo "E_DELETED $f" >&2   # tracked but absent from the working tree
    DIRTY=1
    continue
  fi
  printf '%s %s %s\n' "$mode" "$f" "$sum" >> "$T/lines"
done < "$T/list"

if [ "$DIRTY" = 0 ] && [ -n "$(git status --porcelain 2>/dev/null)" ]; then DIRTY=1; fi
TREE=$(sort "$T/lines" | $HASH | cut -d' ' -f1)
if [ "$DIRTY" = 0 ]; then WT=clean; else WT=dirty; fi
echo "$TREE worktree=$WT"
