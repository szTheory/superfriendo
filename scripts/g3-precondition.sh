#!/bin/bash
# scripts/g3-precondition.sh
# a precondition, not a check row: the hard stop for every task and script that depends on gate G3
# (SingleStepTests 65816 vectors). Exit 0 only when the owner's recorded replies are committed and
# unmodified; otherwise print `PRECONDITION FAILED: <reason>` and exit 1. It never writes anything.
#
# It requires, all relative to ${SUPERFRIENDO_G3_ROOT:-the repository root} (the override exists only so the
# refusal can be proven on a temp copy):
#   - docs/decisions/G3-ssts65816.md tracked by git and unmodified against HEAD, with the four lines
#     gate=G3, decision=approved, date=2026-11-10, owner_reply=approve exactly once each;
#   - the discussion-log row recording the G3 reply `approve`;
#   - the D-23 rights-guard reply `follow ur recs i approve ur recs` in 02-CONTEXT.md and in the
#     discussion-log row, and in the committed, unmodified docs/decisions/phase2-deviations.md as the line
#     `> owner: follow ur recs i approve ur recs` together with a line starting `DEV2-01 ack=yes`.
set -u
export LC_ALL=C
ROOT=${SUPERFRIENDO_G3_ROOT:-$(cd "$(dirname "$0")/.." && pwd)}
PH=.planning/phases/02-65c816-cpu-and-bus-contract
DEC=docs/decisions/G3-ssts65816.md
DEV=docs/decisions/phase2-deviations.md
CTX=$PH/02-CONTEXT.md
LOG=$PH/02-DISCUSSION-LOG.md

fail() { echo "PRECONDITION FAILED: $1" >&2; exit 1; }

cd "$ROOT" 2>/dev/null || fail "root $ROOT is not a directory"
git rev-parse --git-dir >/dev/null 2>&1 || fail "$ROOT is not a git work tree"

for f in "$DEC" "$DEV"; do
  [ -f "$f" ] || fail "$f is missing"
  git ls-files --error-unmatch "$f" >/dev/null 2>&1 || fail "$f is not committed"
  git diff --quiet HEAD -- "$f" || fail "$f differs from HEAD (committed copy must be unmodified)"
done

for line in 'gate=G3' 'decision=approved' 'date=2026-11-10' 'owner_reply=approve'; do
  n=$(grep -cx -- "$line" "$DEC")
  [ "$n" = 1 ] || fail "$DEC must carry the line '$line' exactly once (found $n)"
done

[ -f "$CTX" ] || fail "$CTX is missing"
[ -f "$LOG" ] || fail "$LOG is missing"
grep -qF 'reply `approve`' "$CTX" || fail "the G3 reply 'approve' is not recorded in $CTX"
grep -qF '| G3 | approve / fetch-only / decline | `approve` |' "$LOG" || fail "the G3 reply row is not in $LOG"

grep -qF 'follow ur recs i approve ur recs' "$CTX" || fail "the D-23 reply 'follow ur recs i approve ur recs' is not recorded in $CTX"
grep -qF '| Rights-guard mechanism | ack / keep the constant | `follow ur recs i approve ur recs` |' "$LOG" \
  || fail "the D-23 rights-guard reply row is not in $LOG"
grep -qx -- '> owner: follow ur recs i approve ur recs' "$DEV" || fail "$DEV lacks the line '> owner: follow ur recs i approve ur recs'"
grep -q '^DEV2-01 ack=yes' "$DEV" || fail "$DEV lacks a line starting 'DEV2-01 ack=yes'"

echo "G3 PRECONDITION OK"
exit 0
