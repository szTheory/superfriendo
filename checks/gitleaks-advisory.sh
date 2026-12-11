#!/bin/bash
# checks/gitleaks-advisory.sh - advisory secret scan with gitleaks, scheduled lane only (D-26).
# Never required and never fails the lane: findings are printed redacted with `ADVISORY findings=N`,
# an absent gitleaks prints `ADVISORY gitleaks absent`, and the exit status is 0 either way. It scans
# git history through `gitleaks detect` (git objects, not the working directory), so git-ignored local
# files are never read. gitleaks is never installed by this script. It knows secret formats that the
# in-script regexes of check-rights do not; a finding here is a prompt to look, not a verdict.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

if ! command -v gitleaks >/dev/null 2>&1; then
  echo "ADVISORY gitleaks absent"
  exit 0
fi

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gitleaks.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
gitleaks detect --no-banner --no-color --redact --verbose --source . > "$T/out" 2>&1
RC=$?
# print only locations and rule ids, never the (redacted) match text
grep -E '^(RuleID|File|Line|Commit):' "$T/out"
N=$(grep -c '^RuleID:' "$T/out")
if [ "$RC" -ne 0 ] && [ "$N" -eq 0 ] && ! grep -q 'no leaks found' "$T/out"; then
  echo "ADVISORY gitleaks exited $RC without a parsable report"
fi
echo "ADVISORY findings=$N"
exit 0
