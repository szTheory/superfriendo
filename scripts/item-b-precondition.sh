#!/bin/bash
# a precondition, not a check row: the hard stop before the delegated claim profile is changed.
# Exit 0 only when the owner's reply is recorded in all three sources and the deviation entry is committed.
set -u
LC_ALL=C; export LC_ALL

ROOT=${SUPERFRIENDO_G3_ROOT:-$(cd "$(dirname "$0")/.." && pwd -P)}
PH=.planning/phases/02-65c816-cpu-and-bus-contract
CTX=$PH/02-CONTEXT.md
LOG=$PH/02-DISCUSSION-LOG.md
DEV=docs/decisions/phase2-deviations.md

fail() { echo "PRECONDITION FAILED: $1" >&2; exit 1; }

cd "$ROOT" 2>/dev/null || fail "root $ROOT is not a directory"
git rev-parse --git-dir >/dev/null 2>&1 || fail "$ROOT is not a git work tree"

[ -f "$CTX" ] || fail "$CTX is missing"
grep -qF 'reply "follow ur recs"' "$CTX" || fail "the reply \"follow ur recs\" is not recorded in $CTX"

[ -f "$LOG" ] || fail "$LOG is missing"
grep '^| L1 CPU claim profile |' "$LOG" | grep -qF '`follow ur recs`' || fail "the L1 CPU claim profile reply row is not in $LOG"

[ -f "$DEV" ] || fail "$DEV is missing"
git ls-files --error-unmatch "$DEV" >/dev/null 2>&1 || fail "$DEV is not committed"
git diff --quiet HEAD -- "$DEV" || fail "$DEV differs from HEAD (committed copy must be unmodified)"
owner_count=$(grep -cx -- '> owner: follow ur recs' "$DEV" || true)
[ "$owner_count" = 1 ] || fail "$DEV must carry exactly one '> owner: follow ur recs' line (found $owner_count)"
dev_count=$(grep -c '^DEV2-02 ack=delegated, resolved to component-only' "$DEV" || true)
[ "$dev_count" = 1 ] || fail "$DEV must carry exactly one DEV2-02 delegated resolution line (found $dev_count)"

echo "ITEM B PRECONDITION OK"
exit 0
