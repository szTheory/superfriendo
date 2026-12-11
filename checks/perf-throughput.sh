#!/bin/bash
# checks/perf-throughput.sh - required arithmetic controls and separately gated installed throughput probe.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"

usage() {
  echo "usage: perf-throughput.sh --selftest-math|--control|--run-approved" >&2
  exit 2
}

case "${1:-}" in
  --selftest-math)
    [ "$#" = 1 ] || usage
    [ -x "$REPLAY" ] || { echo "ENV: $REPLAY is missing; run checks/s0-replay.sh first" >&2; exit 2; }
    output=$("$REPLAY" --throughput-math-selftest-only 2>&1)
    result=$?
    printf '%s\n' "$output"
    [ "$result" = 0 ] && printf '%s\n' "$output" | grep -Fqx \
      'throughput-math-selftest: exact, zero, negative, overflow and workload identity controls pass' || {
        echo 'FAIL-REASON: throughput.math-selftest'
        exit 1
      }
    ;;
  --control)
    [ "$#" = 1 ] || usage
    [ -x "$REPLAY" ] || { echo "ENV: $REPLAY is missing; run checks/s0-replay.sh first" >&2; exit 2; }
    math_output=$("$REPLAY" --throughput-math-control-only 2>&1)
    math_result=$?
    if [ "$math_result" = 2 ]; then
      printf '%s\n' "$math_output"
      exit 2
    fi
    if [ "$math_result" != 1 ] || ! printf '%s\n' "$math_output" | grep -Fq \
      'FAIL-REASON: throughput.math-control'; then
      printf '%s\n' "$math_output"
      if [ "$math_result" = 0 ]; then exit 0; fi
      exit 1
    fi
    approval_output=$(/bin/bash scripts/phase4-runtime.sh --approval-check 2>&1)
    approval_result=$?
    if [ "$approval_result" = 2 ]; then
      printf '%s\n' "$approval_output"
      exit 2
    fi
    if [ "$approval_result" != 0 ]; then
      printf '%s\n' "$approval_output"
      exit "$approval_result"
    fi
    case "$approval_output" in
      *'runtime-approval-check: strict report schema, immutable helper binding, evidence symlink writes, lock ordering, identity drift and consumed-window reuse are refused'*|\
      *'runtime-approval-check: local record present; exact candidate/resource validation remains fail-closed'*) ;;
      *) printf '%s\n' "$approval_output"; echo 'FAIL-REASON: throughput.control-completion-missing'; exit 1 ;;
    esac
    echo 'throughput-control: arithmetic boundaries and runtime approval refusals pass'
    echo 'FAIL-REASON: throughput.runtime-control'
    exit 1
    ;;
  --run-approved)
    [ "$#" = 1 ] || usage
    exec /bin/bash scripts/phase4-runtime.sh --run-throughput
    ;;
  *) usage ;;
esac
