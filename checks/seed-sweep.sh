#!/bin/bash
# checks/seed-sweep.sh - test-first CLI assertion; full required/scheduled sweep is added in the GREEN change.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
BIN="$CHECK_OUT/core-tests-build/tests/core/xkq-core-tests"
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh first" >&2; exit 2; }
[ "${1:-}" = --red-smoke ] && [ "$#" = 1 ] || { echo "usage: seed-sweep.sh --red-smoke" >&2; exit 2; }

T=$(mktemp -d "${TMPDIR:-/tmp}/xkq-sweep-red.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
printf 'TAP version 13\n1..1\n'
if "$BIN" sweep --seed 0123456789abcdef >"$T/out" 2>&1; then
  if grep -E '^SWEEP seed=0123456789abcdef fill=none sync_policy=lazy invariant=[0-9a-f]{64} fold_xor=[0-9a-f]{16} fold_sum=[0-9a-f]{16} phase0=[0-9]+ cpu_word=[0-9a-f]{16}$' "$T/out" >/dev/null; then
    echo 'ok 1 - seed sweep emits the canonical run record'
    exit 0
  fi
  echo 'not ok 1 - seed sweep emits the canonical run record'
  printf '# actual output: %s\n' "$(tr '\n' ' ' < "$T/out")"
  exit 1
else
  rc=$?
  echo 'not ok 1 - seed sweep emits the canonical run record'
  printf '# actual exit=%s output: %s\n' "$rc" "$(tr '\n' ' ' < "$T/out")"
  exit 1
fi
