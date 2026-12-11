#!/bin/bash
# scripts/planning-commit.sh - commit planning changes in the private .planning submodule and
# update the public repo's gitlink in one step. Planning artifacts live in a private repository
# (szTheory/superfriendo-planning); the public repository carries only the submodule pointer.
#
# Usage: planning-commit.sh ["commit message"]
#
# Behavior:
#   1. Refuse if .planning is missing or not an initialized submodule.
#   2. If .planning has changes, stage and commit them inside the submodule.
#   3. Push the submodule to its private remote (best effort; a push failure is a warning,
#      because the local planning history is still safe and can be pushed later).
#   4. If the submodule HEAD moved, stage the updated gitlink in the public repo and commit it.
#
# GSD's own commit helper stages planning paths directly, which a submodule cannot do. Call this
# script instead whenever a commit includes .planning changes; a pre-commit hook can call it
# automatically (see docs/planning-repo.md).
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

[ -d .planning ] || { echo "planning-commit: .planning is missing (clone with --recurse-submodules)" >&2; exit 2; }
git -C .planning rev-parse --git-dir >/dev/null 2>&1 || {
  echo "planning-commit: .planning is not an initialized git repository; run: git submodule update --init" >&2
  exit 2
}

MSG=${1:-"planning: update"}

if [ -n "$(git -C .planning status --porcelain)" ]; then
  git -C .planning add -A || exit 1
  git -C .planning commit -m "$MSG" || exit 1
  echo "planning-commit: committed planning changes"
else
  echo "planning-commit: no planning changes to commit"
fi

if ! git -C .planning push origin HEAD:main >/dev/null 2>&1; then
  echo "planning-commit: warning: could not push the private planning repo (local history is kept)" >&2
fi

if [ -n "$(git status --porcelain -- .planning)" ]; then
  git add .planning || exit 1
  git commit -m "$MSG" || exit 1
  echo "planning-commit: updated the public gitlink"
else
  echo "planning-commit: gitlink already up to date"
fi
