#!/bin/bash
# Run and validate two independent identity mini lanes in separate fresh roots.
# Each nested runner is pinned to --workers 1 (a mini inventory has no dag table, and the default worker
# count must never let the real dag be preflighted against it). Only these two workers overlap, each with a serial CMake build, so their compiler
# concurrency is at most two (below the existing four-job cap). No outputs are reused between workers.
set -u
[ "$#" = 4 ] || exit 2
runner=$1 inventory=$2 checks=$3 out=$4
run="" rc=0 a_rc=0 b_rc=0
a_pid="" b_pid="" pid=""
cleanup_pair() {
  for pid in "$a_pid" "$b_pid"; do
    [ -z "$pid" ] || kill -TERM "$pid" 2>/dev/null || true
  done
  for pid in "$a_pid" "$b_pid"; do
    [ -z "$pid" ] || wait "$pid" 2>/dev/null || true
  done
}
trap cleanup_pair EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
trap 'exit 129' HUP

CMAKE_BUILD_PARALLEL_LEVEL=1 /bin/bash "$runner" --workers 1 --inventory "$inventory" --checks-dir "$checks" \
  --out "$out/a" > "$out/a.log" 2>&1 &
a_pid=$!
CMAKE_BUILD_PARALLEL_LEVEL=1 /bin/bash "$runner" --workers 1 --inventory "$inventory" --checks-dir "$checks" \
  --out "$out/b" > "$out/b.log" 2>&1 &
b_pid=$!
# Collect both statuses, even if the first run fails; never strand the other run.
wait "$a_pid" || a_rc=$?
a_pid=""
wait "$b_pid" || b_rc=$?
b_pid=""

for run in a b; do
  if [ "$run" = a ]; then rc=$a_rc; else rc=$b_rc; fi
  if [ "$rc" != 0 ] || grep -q '^RECONCILE ' "$out/$run.log"; then
    tail -n 20 "$out/$run.log"
    echo "FAIL-REASON: identity.mini-run exit $rc in run $run, a failing run is not compared"
    exit 1
  fi
  [ -s "$out/$run/run-identity.txt" ] || {
    tail -n 20 "$out/$run.log"
    echo "FAIL-REASON: identity.mini-run run $run wrote no run-identity.txt"; exit 1;
  }
done
exit 0
