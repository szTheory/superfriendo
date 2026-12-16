#!/bin/bash
# scripts/tree-hash.sh - source_tree_sha256 over working-tree bytes (D-23).
# Prints one line: "<64 hex> worktree=clean|dirty". Exit 2 if no sha256 tool exists.
# The hash covers sorted "MODE PATH CONTENT-SHA256" lines from
# `git ls-files -z -c -o --exclude-standard` (tracked + untracked, minus ignored),
# read from working-tree bytes, with no other exclusion list. Same bytes, same hash.
set -u
set -o pipefail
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
: > "$T/files"
while IFS= read -r -d '' f; do
  case "$f" in
    *$'\n'*) echo "ENV: path contains a newline, unsupported: $f" >&2; exit 2 ;;
  esac
  if [ -L "$f" ]; then
    mode=120000
    # Keep the target in the byte stream: command substitution removes trailing newlines.
    # Suppress output formatting: macOS readlink otherwise forces a final LF only when needed,
    # making targets with zero and one trailing LF indistinguishable.
    sum=$(readlink -n "$f" | $HASH | cut -d' ' -f1) || exit 2
  elif [ -d "$f" ]; then
    # A tracked gitlink: hash the sha recorded in the index, never its contents.
    # (The private .planning submodule must not make the tree hash depend on files
    # outside the public repository.) Read the index rather than entering the
    # directory: in a `submodules: false` checkout the directory is empty and
    # `git -C "$f"` walks up to the enclosing repository, recording the parent
    # commit instead of the gitlink, so one commit would hash two ways. An
    # untracked nested repository has no index entry and keeps its own HEAD.
    sum=$(git ls-files -s -- "$f" | awk 'NR == 1 && $1 == "160000" { print $2 }') || exit 2
    if [ -z "$sum" ]; then
      sum=$(git -C "$f" rev-parse HEAD) || sum=
    fi
    if [ -z "$sum" ]; then
      sum=$(git ls-tree HEAD -- "$f" | awk '{print $3}') || exit 2
      [ -n "$sum" ] || { echo "ENV: cannot resolve submodule entry: $f" >&2; exit 2; }
    fi
    mode=160000
  elif [ -f "$f" ]; then
    if [ -x "$f" ]; then mode=100755; else mode=100644; fi
    if [ -x /sbin/sha256sum ]; then
      # Batch regular files through the same SHA tool, without one pipeline per file.
      # Prefix ./ so a path beginning with '-' can never become an option.
      printf './%s\0' "$f" >> "$T/files"
      continue
    fi
    sum=$($HASH < "$f" | cut -d' ' -f1) || exit 2
  else
    echo "E_DELETED $f" >&2   # tracked but absent from the working tree
    DIRTY=1
    continue
  fi
  printf '%s %s %s\n' "$mode" "$f" "$sum" >> "$T/lines"
done < "$T/list"

# -z leaves names (including backslashes, tabs and spaces) literal and NUL delimited.
# xargs bounds argv size and runs serially; no file hash or source identity is cached.
if [ -s "$T/files" ]; then
  xargs -0 /sbin/sha256sum -z -- < "$T/files" > "$T/sums" || exit 2
  while IFS= read -r -d '' entry; do
    sum=${entry:0:64}
    f=${entry:68}   # 64 digest bytes, two spaces, and our ./ prefix
    if [ -x "$f" ]; then mode=100755; else mode=100644; fi
    printf '%s %s %s\n' "$mode" "$f" "$sum" >> "$T/lines"
  done < "$T/sums"
fi

if [ "$DIRTY" = 0 ] && [ -n "$(git status --porcelain 2>/dev/null)" ]; then DIRTY=1; fi
TREE=$(sort "$T/lines" | $HASH | cut -d' ' -f1)
if [ "$DIRTY" = 0 ]; then WT=clean; else WT=dirty; fi
echo "$TREE worktree=$WT"
