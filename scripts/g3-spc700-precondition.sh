#!/bin/bash
# scripts/g3-spc700-precondition.sh
# a precondition, not a check row: the hard stop for every script that depends on the G3 spc700 approval
# (SingleStepTests spc700 vectors; docs/decisions/G3-ssts-spc700.md). Exit 0 only when the decision file is
# committed, unmodified against HEAD and carries the owner machine lines exactly once; otherwise print
# `PRECONDITION FAILED: <reason>` and exit 1. It never writes anything.
# ${SUPERFRIENDO_G3_ROOT:-the repository root} is overridable so the refusal can be proven on a temp copy.
set -u
export LC_ALL=C
ROOT=${SUPERFRIENDO_G3_ROOT:-$(cd "$(dirname "$0")/.." && pwd)}
DEC=docs/decisions/G3-ssts-spc700.md
BATCH=docs/decisions/phase6-7-owner-batch-2026-12-02.md

fail() { echo "PRECONDITION FAILED: $1" >&2; exit 1; }

cd "$ROOT" 2>/dev/null || fail "root $ROOT is not a directory"
git rev-parse --git-dir >/dev/null 2>&1 || fail "$ROOT is not a git work tree"
for f in "$DEC" "$BATCH"; do
  [ -f "$f" ] || fail "$f is missing"
  git ls-files --error-unmatch "$f" >/dev/null 2>&1 || fail "$f is not committed"
  git diff --quiet HEAD -- "$f" || fail "$f differs from HEAD (committed copy must be unmodified)"
done
for line in 'gate=G3-spc700' 'decision=approved' 'date=2026-12-02' 'owner_reply_attribution=owner-direct'; do
  n=$(grep -cx -- "$line" "$DEC")
  [ "$n" = 1 ] || fail "$DEC must carry the line '$line' exactly once (found $n)"
done
grep -qx 'owner_reply=All right, so let'"'"'s follow your recommendations here.' "$DEC" || fail "$DEC lacks the quoted owner reply line"
grep -qx 'decision: approve-batch-g8-g9-g3spc700' "$BATCH" || fail "$BATCH lacks the batch decision line"
echo "G3 SPC700 PRECONDITION OK"
exit 0
