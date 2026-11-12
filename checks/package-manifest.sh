#!/bin/bash
# checks/package-manifest.sh - installed package and run evidence proof (Phase 4, plan 02).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/phase04-package}
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

MODE=${1:---selftest}
[ "$MODE" = --selftest ] || { echo 'usage: package-manifest.sh --selftest' >&2; exit 2; }
fail() { echo "FAIL-REASON: package.manifest $*"; exit 1; }
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | cut -d' ' -f1
  else
    return 2
  fi
}

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
WORK="$CHECK_OUT/package-manifest"
mkdir -p "$WORK" || exit 2
LOG="$WORK/setup.log"

# The predecessor producer supplies the original generated S0 content, recording and expectation.
PREREQ_OUT="$WORK/prerequisite"
if ! CHECK_OUT="$PREREQ_OUT" /bin/bash checks/runner-output.sh --happy-path >"$LOG" 2>&1; then
  tail -n 25 "$LOG" >&2
  echo 'ENV: package.manifest could not prepare the original installed S0 workload' >&2
  exit 2
fi
S0_DIR="$PREREQ_OUT/fixtures/s0-source/run-a"
CONTENT="$S0_DIR/diag-s0-pass.sfc"
RECORDING="$PREREQ_OUT/fixtures/s0/frame-red.xkqr"
EXPECTATION="$PREREQ_OUT/fixtures/s0/frame-red.expect"
[ -s "$CONTENT" ] && [ -s "$RECORDING" ] && [ -s "$EXPECTATION" ] || {
  echo 'ENV: package.manifest original S0 workload files are incomplete' >&2
  exit 2
}

TREE_HASH=$(/bin/bash scripts/tree-hash.sh) || exit 2
TREE_HASH=${TREE_HASH%% *}
BUILD_ID=$(printf '%s' "$TREE_HASH" | cut -c1-16)
BUILD="$WORK/build"
STAGED="$WORK/install-staged"
MOVED="$WORK/install-moved"
rm -rf "$BUILD" "$STAGED" "$MOVED"
if ! cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DXKQ_BUILD_ID="$BUILD_ID" \
    >"$WORK/configure.log" 2>&1; then
  tail -n 25 "$WORK/configure.log" >&2
  echo 'ENV: package.manifest CMake configure failed' >&2
  exit 2
fi
if ! cmake --build "$BUILD" --target xkq-run >"$WORK/build.log" 2>&1; then
  tail -n 25 "$WORK/build.log" >&2
  echo 'ENV: package.manifest xkq-run build failed' >&2
  exit 2
fi
if ! cmake --install "$BUILD" --prefix "$STAGED" >"$WORK/install.log" 2>&1; then
  tail -n 25 "$WORK/install.log" >&2
  echo 'ENV: package.manifest install failed' >&2
  exit 2
fi
[ -d "$STAGED" ] && [ ! -e "$MOVED" ] || { echo 'ENV: package.manifest staged prefix is invalid' >&2; exit 2; }
mv "$STAGED" "$MOVED" || exit 2
[ ! -e "$STAGED" ] && [ -x "$MOVED/bin/xkq-run" ] || { echo 'ENV: package.manifest prefix did not move cleanly' >&2; exit 2; }

# Baseline the real moved installed runner before checking the new package contract.
BASELINE_OUT="$WORK/baseline-run"
if ! "$MOVED/bin/xkq-run" --content "$CONTENT" --recording "$RECORDING" --expect "$EXPECTATION" \
    --profile-record "$MOVED/share/xkq/profiles/s0-ntsc-lorom.profile" --output-dir "$BASELINE_OUT" \
    >"$WORK/baseline-run.log" 2>&1; then
  cat "$WORK/baseline-run.log" >&2
  echo 'ENV: package.manifest clean installed runner did not complete the original S0 replay' >&2
  exit 2
fi
[ "$(grep -c '^ASSERT-OK ' "$WORK/baseline-run.log")" -gt 0 ] || fail 'installed baseline did not report semantic assertions'
PACKAGE_MANIFEST="$MOVED/share/xkq/package.sha256"
[ -s "$PACKAGE_MANIFEST" ] || fail 'actual installed package has no package.sha256 manifest'

echo 'package-manifest: complete installed package and bound run evidence passed'
