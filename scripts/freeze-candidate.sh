#!/bin/bash
# scripts/freeze-candidate.sh - emit or verify a release candidate identity (v1.17 close-out).
#
# Shift-left fix for the v1.17 freeze defect: the recorded commit, tree hash and artifact build
# commit were three different identities. This script makes one command emit the exact identity a
# tag would carry, and makes the same command verify a recorded identity against Git before a push.
#
# Usage:
#   freeze-candidate.sh [emit]                 print the candidate block for HEAD
#   freeze-candidate.sh check --commit <40hex> --git-tree <40hex> --tree-hash <64hex>
#                                              verify a recorded identity against HEAD
#
# Exit 0 when the identity is coherent; 1 on a mismatch or a dirty tree; 2 on usage or ENV.
# The tag candidate is HEAD. CI rebuilds the artifacts from it, so the published SHA256SUMS is the
# artifact identity; a locally built module hash is an observation, never the candidate identity.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

MODE="${1:-emit}"
shift || true

dirty() {
  [ -n "$(git status --porcelain 2>/dev/null)" ]
}

field() {
  # field <record> <key> -> value (empty when absent)
  sed -n "s/^$2=//p" "$1" | head -1
}

emit() {
  local commit git_tree tree_hash ahead notes tag_state variable
  commit=$(git rev-parse HEAD) || exit 2
  git_tree=$(git rev-parse 'HEAD^{tree}') || exit 2
  tree_hash=$(/bin/bash scripts/tree-hash.sh) || exit 2
  ahead=$(git rev-list --count origin/main..HEAD 2>/dev/null || echo "unknown")
  notes="docs/release-notes/v0.1.0-preview.12.md"
  tag_state=$(git tag -l 'v0.1.0-preview.12')
  variable=$(gh variable get RELEASE_OWNER_APPROVED 2>/dev/null || echo "unreadable")
  printf 'tag_candidate=%s\n' "$commit"
  printf 'git_tree=%s\n' "$git_tree"
  printf 'tree_hash=%s\n' "$tree_hash"
  printf 'ahead_of_origin=%s\n' "$ahead"
  printf 'notes_file=%s (%s)\n' "$notes" "$([ -f "$notes" ] && echo present || echo missing)"
  printf 'tag_state=%s\n' "${tag_state:-none}"
  printf 'release_owner_approved=%s\n' "$variable"
  printf 'worktree=%s\n' "$(dirty && echo dirty || echo clean)"
  [ -f "$notes" ] || { echo "FAIL-REASON: freeze-candidate.notes-missing" >&2; exit 1; }
  [ -z "$tag_state" ] || { echo "FAIL-REASON: freeze-candidate.tag-exists" >&2; exit 1; }
  dirty && { echo "FAIL-REASON: freeze-candidate.worktree-dirty" >&2; exit 1; }
  return 0
}

check() {
  local record=""
  while [ $# -gt 0 ]; do
    case "$1" in
      --record) record="${2:-}"; shift 2 ;;
      *) echo "usage: freeze-candidate.sh check --record <file>" >&2; exit 2 ;;
    esac
  done
  [ -n "$record" ] && [ -f "$record" ] || { echo "usage: freeze-candidate.sh check --record <file>" >&2; exit 2; }
  local commit git_tree tree_hash
  commit=$(field "$record" tag_candidate)
  git_tree=$(field "$record" git_tree)
  tree_hash=$(field "$record" tree_hash)
  [ -n "$commit" ] && [ -n "$git_tree" ] && [ -n "$tree_hash" ] || {
    echo "FAIL-REASON: freeze-candidate.record-malformed" >&2; exit 1; }
  [ "$(git rev-parse HEAD 2>/dev/null)" = "$commit" ] || {
    echo "FAIL-REASON: freeze-candidate.commit-mismatch head=$(git rev-parse HEAD 2>/dev/null)" >&2; exit 1; }
  [ "$(git rev-parse 'HEAD^{tree}' 2>/dev/null)" = "$git_tree" ] || {
    echo "FAIL-REASON: freeze-candidate.git-tree-mismatch" >&2; exit 1; }
  [ "$(/bin/bash scripts/tree-hash.sh 2>/dev/null)" = "$tree_hash" ] || {
    echo "FAIL-REASON: freeze-candidate.tree-hash-mismatch" >&2; exit 1; }
  dirty && { echo "FAIL-REASON: freeze-candidate.worktree-dirty" >&2; exit 1; }
  echo "FREEZE-CANDIDATE ok commit=$commit"
}

case "$MODE" in
  emit) emit ;;
  check) check "$@" ;;
  *) echo "usage: freeze-candidate.sh [emit|check --record <file>]" >&2; exit 2 ;;
esac
