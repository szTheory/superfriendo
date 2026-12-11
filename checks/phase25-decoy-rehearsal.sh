#!/bin/bash
# checks/phase25-decoy-rehearsal.sh - task-owned decoy rehearsal of the guarded
# transaction.  It never receives the owner's real cores, config, saves or
# process: the fake core directory, fake candidate, owner process, child and
# task config all live under one task-owned root, and the installed RetroArch
# bundle is copied into task-owned scratch and launched from that copy.
set -u
set -o pipefail
LC_ALL=C
export LC_ALL
umask 077

MODE=run
if [ "${1:-}" = --control ]; then
  [ "$#" -eq 1 ] || { echo 'usage: phase25-decoy-rehearsal.sh [--control]' >&2; exit 2; }
  MODE=control
elif [ "$#" -ne 0 ]; then
  echo 'usage: phase25-decoy-rehearsal.sh [--control]' >&2
  exit 2
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
HOST=$(uname -s 2>/dev/null || true)
ARCH=$(uname -m 2>/dev/null || true)
[ "$HOST" = Darwin ] && [ "$ARCH" = arm64 ] || {
  echo 'ENV: phase25 rehearsal requires macOS arm64' >&2
  exit 2
}
for command_name in cmake clang lipo nm otool ditto pgrep ps shasum python3; do
  command -v "$command_name" >/dev/null 2>&1 || {
    echo "ENV: phase25 rehearsal requires '$command_name'" >&2
    exit 2
  }
done
APP_SOURCE=/Applications/RetroArch.app
[ -d "$APP_SOURCE" ] || {
  echo 'ENV: phase25 rehearsal requires the installed /Applications/RetroArch.app; no stand-in is accepted' >&2
  exit 2
}

TEMP_BASE=${TMPDIR:-/tmp}
[ -d "$TEMP_BASE" ] || { echo 'ENV: phase25 rehearsal temporary base is unavailable' >&2; exit 2; }
WORK=$(mktemp -d "$TEMP_BASE/superfriendo-phase25-rehearsal.XXXXXX") || {
  echo 'ENV: phase25 rehearsal cannot create task-owned scratch' >&2
  exit 2
}
chmod 700 "$WORK" || exit 2
WORK=$(cd "$WORK" && pwd -P) || exit 2

cleanup() {
  local status=$?
  trap - EXIT
  if [ -n "${WORK:-}" ] && [ -d "$WORK/RetroArch.app" ]; then
    chmod -R u+w "$WORK/RetroArch.app" 2>/dev/null || true
  fi
  if [ -n "${WORK:-}" ] && [ -d "$WORK" ]; then
    rm -rf "$WORK" || status=2
  fi
  if [ -e "${WORK:-/nonexistent}" ]; then
    echo 'CLEANUP-ERROR: phase25 rehearsal scratch remains' >&2
    status=2
  else
    echo 'CLEANUP: phase25 rehearsal scratch removed'
  fi
  exit "$status"
}
trap cleanup EXIT

# Plan 25-01 negative control: an agent-synthesized request with no owner
# confirmation is refused before admission, install or spawn.  This runs before
# any install path is exercised.
echo 'phase25-rehearsal: running the agent-synthesized request negative control'
if ! TMPDIR="$WORK" PYTHONPATH="$ROOT/checks" PYTHONDONTWRITEBYTECODE=1 \
    python3 -B -m unittest \
    phase21_transaction_test.RequestIntakeTests.test_agent_synthesized_request_without_confirmation_is_refused_before_effects \
    >"$WORK/request-control.log" 2>&1; then
  cat "$WORK/request-control.log" >&2
  echo 'FAIL-REASON: phase25.rehearsal-request-control' >&2
  exit 1
fi
echo 'REHEARSAL: agent-synthesized-request-control=passed runtime.request-missing zero-effects=true'

echo 'phase25-rehearsal: building the exact module from the current source'
PREPARED="$WORK/prepared"
mkdir -m 700 "$PREPARED" || exit 2
if ! CHECK_OUT="$WORK" /bin/bash "$ROOT/checks/libretro-link.sh" --prepare "$PREPARED" \
    >"$WORK/libretro-link.log" 2>&1; then
  tail -n 40 "$WORK/libretro-link.log" >&2
  echo 'FAIL-REASON: phase25.rehearsal-module-build' >&2
  exit 1
fi
MODULE="$PREPARED/module-build/superfriendo_libretro.dylib"
[ -s "$MODULE" ] || { echo 'FAIL-REASON: phase25.rehearsal-module-missing' >&2; exit 1; }

echo 'phase25-rehearsal: copying the installed RetroArch bundle into task-owned scratch'
if ! ditto "$APP_SOURCE" "$WORK/RetroArch.app" >"$WORK/ditto.log" 2>&1; then
  cat "$WORK/ditto.log" >&2
  echo 'FAIL-REASON: phase25.rehearsal-app-copy' >&2
  exit 1
fi
APP_COPY="$WORK/RetroArch.app"
APP_EXECUTABLE="$APP_COPY/Contents/MacOS/RetroArch"
[ -x "$APP_EXECUTABLE" ] || { echo 'FAIL-REASON: phase25.rehearsal-app-copy-executable' >&2; exit 1; }
chmod -R a-w "$APP_COPY" || { echo 'FAIL-REASON: phase25.rehearsal-app-readonly' >&2; exit 1; }
echo "REHEARSAL: app-copy=$APP_COPY"
echo 'REHEARSAL: launches the task-owned copy, never the installed bundle'

if [ "$MODE" = control ]; then
  control_status=0
  for case_name in rollback-mutation install-permission rollback-blocked; do
    TMPDIR="$WORK" PYTHONPATH="$ROOT/checks" PYTHONDONTWRITEBYTECODE=1 \
      python3 -B "$ROOT/checks/phase25_decoy_rehearsal.py" \
      --module "$MODULE" --app "$APP_COPY" --root "$WORK/rehearsal-root-$case_name" \
      --case "$case_name"
    status=$?
    if [ "$status" -eq 3 ]; then
      echo "REHEARSAL: control=$case_name not-detected" >&2
      control_status=3
    elif [ "$status" -ne 0 ]; then
      echo "REHEARSAL: control=$case_name driver-failed status=$status" >&2
      control_status=1
    fi
  done
  if [ "$control_status" -eq 3 ]; then
    echo 'FAIL-REASON: phase25.decoy-rehearsal-control-not-detected' >&2
    exit 2
  elif [ "$control_status" -ne 0 ]; then
    exit 1
  fi
  echo 'FAIL-REASON: phase25.decoy-rehearsal-control-detected' >&2
  exit 1
fi

TMPDIR="$WORK" PYTHONPATH="$ROOT/checks" PYTHONDONTWRITEBYTECODE=1 \
  python3 -B "$ROOT/checks/phase25_decoy_rehearsal.py" \
  --module "$MODULE" --app "$APP_COPY" --root "$WORK/rehearsal-root" --case normal
status=$?

if [ "$status" -ne 0 ]; then
  echo "FAIL-REASON: phase25.rehearsal-driver status=$status" >&2
  exit 1
fi

echo 'PASS: task-owned decoy rehearsal restored the exact backup by hash with zero owner effects'
