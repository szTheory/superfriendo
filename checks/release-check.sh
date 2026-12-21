#!/bin/bash
# checks/release-check.sh - the required-lane release preflight row (REL-01, REL-03).
#
# The normal path runs `scripts/release.sh --check`, the side-effect-free preflight that
# validates the host/arch, the per-host tools, the tracked .info sentinel and metadata, the
# 25-symbol export list, the seven-name asset set and the container decision. It builds
# nothing, so it is safe on a dirty local tree and fast in the required lane.
#
# `--control` writes an invocation-owned temp copy of checks/release-assets.expected with
# exactly one asset name renamed, runs `scripts/release.sh --check --assets <temp copy>`,
# asserts the planted copy differs from the tracked file (exit 2 otherwise), and requires
# exit 1 with `FAIL-REASON: release.asset-set`. The tracked file is never modified.
#
# Exit 0 pass, 1 a release.<token> finding, 2 environment or usage.
# Stock macOS bash 3.2: no associative arrays, no namerefs, no mapfile, no ${x,,}.
set -u
LC_ALL=C
export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1; shift ;;
    *) echo 'usage: release-check.sh [--control]' >&2; exit 2 ;;
  esac
done

if [ "$CONTROL" = 0 ]; then
  # Regression guard: a pull_request event sets GITHUB_REF_NAME to '<PR#>/merge'. The preflight
  # must fall back to the local placeholder instead of failing on that shape — it took the whole
  # required lane down on every PR until 2026-12-21.
  if ! GITHUB_REF_NAME='12/merge' /bin/bash "$ROOT/scripts/release.sh" --check >/dev/null 2>&1; then
    echo 'FAIL-REASON: release.ref-name-fallback' >&2
    exit 1
  fi
  /bin/bash "$ROOT/scripts/release.sh" --check
  exit $?
fi

ASSETS=checks/release-assets.expected
[ -f "$ASSETS" ] || { echo "ENV: $ASSETS is missing" >&2; exit 2; }
D=$(mktemp -d "${TMPDIR:-/tmp}/sf-release-check.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# Rename exactly one asset line in an invocation-owned copy. Keep comments so the copy is
# the same file apart from the planted name.
sed 's/^libsuperfriendo-linux-x86_64\.so$/libsuperfriendo-linux-x86_64.so.wrong/' "$ASSETS" >"$D/assets" || exit 2
if cmp -s "$ASSETS" "$D/assets"; then
  echo 'ENV: release.asset-set control plant did not change the tracked asset list' >&2
  exit 2
fi

/bin/bash "$ROOT/scripts/release.sh" --check --assets "$D/assets" >"$D/out" 2>"$D/err"
rc=$?
if [ "$rc" -ne 1 ]; then
  echo "CONTROL-INVALID: release.asset-set control exited $rc, expected 1" >&2
  cat "$D/out" "$D/err" >&2
  exit 2
fi
if ! grep -q 'FAIL-REASON: release.asset-set' "$D/err"; then
  echo 'CONTROL-INVALID: release.asset-set control failed with the wrong token' >&2
  cat "$D/err" >&2
  exit 2
fi
echo 'FAIL-REASON: release.asset-set'
exit 1
