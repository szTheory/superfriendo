#!/bin/bash
# scripts/cut-release.sh - cut the next release from a green, clean main.
#
# Milestone-close automation (owner instruction 2026-12-21: "cut releases at the end of a
# milestone when main CI is green and everything is clean; I shouldn't have to trigger it").
#
# The release REQUEST is a committed docs/release-notes/v*.md file whose tag does not exist
# yet and which sorts strictly after the latest tag (a stale old notes file never triggers a
# release). The script refuses unless:
#   1. it is on main with a clean working tree;
#   2. HEAD equals origin/main;
#   3. the "Superfriendo required checks" run for that exact commit succeeded;
#   4. the release-notes file for the next tag exists.
# It then creates a LIGHTWEIGHT tag (the preflight's exact-ref lookup only peels a commit for a
# lightweight tag; an annotated tag resolves to its tag-object SHA and is refused), pushes it,
# and dispatches release.yml with that tag so the tag-triggered pipeline publishes.
#
# Exit 0 released or nothing to release; 1 refused; 2 usage or environment.
# Stock macOS bash 3.2: no associative arrays, no namerefs, no mapfile, no ${x,,}.
set -u
LC_ALL=C
export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

DRY=0
while [ $# -gt 0 ]; do
  case "$1" in
    --dry-run) DRY=1; shift ;;
    *) echo 'usage: cut-release.sh [--dry-run]' >&2; exit 2 ;;
  esac
done

fail() { echo "CUT-RELEASE: $*" >&2; exit 1; }

command -v gh >/dev/null 2>&1 || fail 'gh is required'

# 1. On main, clean.
branch=$(git symbolic-ref --quiet --short HEAD 2>/dev/null) || fail 'not on a branch'
[ "$branch" = "main" ] || fail "refusing to cut from '$branch'; check out main"
[ -z "$(git status --porcelain)" ] || fail 'working tree is not clean'

# 2. HEAD == origin/main.
git fetch --quiet origin main || fail 'git fetch origin main failed'
git fetch --quiet --tags origin || fail 'git fetch --tags origin failed'
head=$(git rev-parse HEAD) || fail 'cannot resolve HEAD'
origin=$(git rev-parse origin/main) || fail 'cannot resolve origin/main'
[ "$head" = "$origin" ] || fail "HEAD ($head) is not origin/main ($origin); push or pull first"

# 3. Required checks green on this exact commit.
conclusion=$(gh run list --workflow required.yml --commit "$head" --limit 1 --json conclusion \
  --jq '.[0].conclusion // "none"' 2>/dev/null) || fail "cannot read the required-checks runs for $head"
[ "$conclusion" = "success" ] || fail "required checks are '$conclusion' for $head, want success"

# 4. The next tag is the LOWEST committed release-notes file that is untagged AND sorts strictly
# after the latest existing tag. The "strictly after" half is load-bearing: a stale untagged
# notes file for an OLD version must never be cut as if it were the next release.
latest_tagged=$(git tag -l 'v*' | sort -V | tail -n 1)
candidates=""
for f in docs/release-notes/v*.md; do
  [ -f "$f" ] || continue
  t=$(basename "$f" .md)
  if git rev-parse -q --verify "refs/tags/$t" >/dev/null 2>&1; then
    continue
  fi
  if [ -n "$latest_tagged" ]; then
    newer=$(printf '%s\n%s\n' "$latest_tagged" "$t" | sort -V | tail -n 1)
    [ "$newer" = "$t" ] || continue
  fi
  candidates="$candidates$t
"
done
next=$(printf '%s' "$candidates" | sed '/^$/d' | sort -V | head -n 1)
[ -n "$next" ] || { echo 'CUT-RELEASE: nothing to release (every release-notes file is tagged)'; exit 0; }
case "$next" in
  v*) ;;
  *) fail "release-notes file '$next.md' does not name a v-prefixed tag" ;;
esac

if [ "$DRY" = 1 ]; then
  echo "CUT-RELEASE: would tag $next at $head (required checks: success)"
  exit 0
fi

# 5. Lightweight tag, then push. An annotated tag is refused by the preflight.
git tag "$next" "$head" || fail "git tag $next failed"
git push origin "refs/tags/$next" || fail "git push refs/tags/$next failed"

# 6. A GITHUB_TOKEN tag push does not start `push: tags`; workflow_dispatch is the exception.
if ! gh workflow run release.yml -f "tag=$next" >/dev/null 2>&1; then
  echo "CUT-RELEASE: tag $next pushed, but dispatching release.yml failed; run: gh workflow run release.yml -f tag=$next" >&2
  exit 1
fi
echo "CUT-RELEASE: tagged and dispatched $next at $head"
