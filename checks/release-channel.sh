#!/bin/bash
# checks/release-channel.sh - the owner-local release build row (REL-01, REL-02, REL-03).
#
# The normal path builds this host's release pair through `scripts/release.sh`: it detects
# the supported host/arch (Darwin/arm64 or Linux/x86_64), creates an invocation-owned
# scratch directory outside the source tree, and runs the full build/stage/assert path with
# an explicit `--version 0.0.0-local` so the staged .info always gets a valid display_version
# on a local machine. Any failure is forwarded unchanged.
#
# `--control` exercises the sourced assertion helper at helper level with no rebuild: it
# builds a 24-symbol actual list by filtering `^_retro_` from checks/libretro-exports.expected
# and dropping one line, then requires `release_assert_exports` to exit 1 with
# `FAIL-REASON: release.exports`. The tracked tree is never modified.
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
    *) echo 'usage: release-channel.sh [--control]' >&2; exit 2 ;;
  esac
done

HOST=$(uname -s 2>/dev/null || true)
ARCH=$(uname -m 2>/dev/null || true)
case "$HOST/$ARCH" in
  Darwin/arm64) PLATFORM=macos-arm64 ;;
  Linux/x86_64) PLATFORM=linux-x86_64 ;;
  *)
    echo "ENV: release-channel.sh supports Darwin/arm64 and Linux/x86_64 (found $HOST/$ARCH)" >&2
    exit 2 ;;
esac

if [ "$CONTROL" = 0 ]; then
  SCRATCH=$(mktemp -d "${TMPDIR:-/tmp}/sf-release-channel.XXXXXX") || exit 2
  trap 'rm -rf "$SCRATCH"' EXIT
  case "$SCRATCH/" in
    "$ROOT/"*)
      echo 'ENV: release-channel.sh scratch directory resolved inside the source tree' >&2
      exit 2 ;;
  esac
  /bin/bash "$ROOT/scripts/release.sh" --platform "$PLATFORM" --out "$SCRATCH/out" --version 0.0.0-local
  exit $?
fi

[ -f scripts/lib/release-assert.sh ] || { echo 'ENV: scripts/lib/release-assert.sh is missing' >&2; exit 2; }
[ -f checks/libretro-exports.expected ] || { echo 'ENV: checks/libretro-exports.expected is missing' >&2; exit 2; }
# shellcheck source=../scripts/lib/release-assert.sh
. "$ROOT/scripts/lib/release-assert.sh"

D=$(mktemp -d "${TMPDIR:-/tmp}/sf-release-channel-control.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# A 24-symbol actual list: the 25 expected names in this platform's spelling, minus one.
case "$PLATFORM" in
  linux-x86_64)
    grep '^_retro_' checks/libretro-exports.expected | sed 's/^_//' | sort | sed '$d' >"$D/actual" ;;
  *)
    grep '^_retro_' checks/libretro-exports.expected | sort | sed '$d' >"$D/actual" ;;
esac

if release_assert_exports "$D/actual" checks/libretro-exports.expected "$PLATFORM" >"$D/out" 2>"$D/err"; then
  echo 'CONTROL-INVALID: release.exports control was accepted' >&2
  exit 2
fi
if ! grep -q 'FAIL-REASON: release.exports' "$D/err"; then
  echo 'CONTROL-INVALID: release.exports control failed with the wrong token' >&2
  cat "$D/err" >&2
  exit 2
fi
echo 'FAIL-REASON: release.exports'
exit 1
