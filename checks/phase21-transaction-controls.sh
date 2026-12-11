#!/bin/bash
# Retained synthetic-only controls for the Phase 21 shared transaction.
set -u
set -o pipefail
LC_ALL=C
export LC_ALL
umask 077

MODE=all
if [ "$#" -gt 1 ]; then
  echo 'usage: phase21-transaction-controls.sh [--tracer|--scene-controls|--assessment-controls|--request-controls|--transaction-controls|--attempt-controls|--record-controls|--no-launch|--verify-record]' >&2
  exit 2
fi
if [ "$#" -eq 1 ]; then
  case "$1" in
    --tracer) MODE=tracer ;;
    --scene-controls) MODE=scene ;;
    --assessment-controls) MODE=assessment ;;
    --request-controls) MODE=request ;;
    --transaction-controls) MODE=transaction ;;
    --attempt-controls) MODE=attempt ;;
    --record-controls) MODE=record ;;
    --no-launch) MODE=nolaunch ;;
    --verify-record) MODE=verify ;;
    *) echo 'usage: phase21-transaction-controls.sh [--tracer|--scene-controls|--assessment-controls|--request-controls|--transaction-controls|--attempt-controls|--record-controls|--no-launch|--verify-record]' >&2; exit 2 ;;
  esac
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
PYTHON=${PYTHON:-python3}
command -v "$PYTHON" >/dev/null 2>&1 || { echo 'ENV: phase21 controls require Python 3' >&2; exit 2; }
if [ "$MODE" = verify ]; then
  exec "$PYTHON" -B "$ROOT/checks/phase21_owner_smoke.py" --verify-record
fi
TEMP_BASE=${TMPDIR:-/tmp}
[ -d "$TEMP_BASE" ] || { echo 'ENV: phase21 controls temporary base unavailable' >&2; exit 2; }
WORK=$(mktemp -d "$TEMP_BASE/superfriendo-phase21-controls.XXXXXX") || {
  echo 'ENV: phase21 controls cannot create private scratch' >&2
  exit 2
}
chmod 700 "$WORK" || exit 2
WORK=$(cd "$WORK" && pwd -P) || exit 2

cleanup() {
  local status=$?
  trap - EXIT
  if [ -n "${WORK:-}" ] && [ -d "$WORK" ]; then
    rm -rf "$WORK" || status=2
  fi
  if [ -e "${WORK:-/nonexistent}" ]; then
    echo 'CLEANUP-ERROR: phase21 synthetic scratch remains' >&2
    status=2
  else
    echo 'CLEANUP: phase21 synthetic scratch removed'
  fi
  exit "$status"
}
trap cleanup EXIT

TMPDIR="$WORK"
PYTHONPATH="$ROOT/checks${PYTHONPATH:+:$PYTHONPATH}"
PYTHONDONTWRITEBYTECODE=1
export TMPDIR PYTHONPATH PYTHONDONTWRITEBYTECODE

case "$MODE" in
  tracer)
    "$PYTHON" -m unittest -v phase21_transaction_test.ReceiptTracerTests phase21_transaction_test.TransactionTracerTests
    ;;
  scene)
    "$PYTHON" -m unittest -v phase21_transaction_test.SceneControlTests
    ;;
  assessment)
    "$PYTHON" -m unittest -v phase21_transaction_test.AssessmentTests
    ;;
  request)
    "$PYTHON" -m unittest -v phase21_transaction_test.RequestIntakeTests
    ;;
  transaction)
    "$PYTHON" -m unittest -v phase21_transaction_test.TransactionTracerTests phase21_transaction_test.TransactionRecoveryTests phase21_transaction_test.RootAndLeaseControlTests phase21_transaction_test.RouteControlTests phase21_transaction_test.ConcurrencyControlTests
    ;;
  attempt)
    "$PYTHON" -m unittest -v phase21_transaction_test.AttemptGateTests
    ;;
  record)
    "$PYTHON" -m unittest -v phase21_transaction_test.RecordTests
    ;;
  nolaunch)
    "$PYTHON" -m unittest -v phase21_transaction_test.NoLaunchTests
    ;;
  all)
    "$PYTHON" -m unittest -v phase21_transaction_test
    ;;
esac
