#!/bin/bash
# checks/fault-provenance.sh - runner first-fault output proof (Phase 31, FAULT-04).
# The positive path ensures the uninstalled SUPERFRIENDO_REPLAY_TESTS consumer build and the original S0
# images, then runs `superfriendo-replay --fault-selftest`: it loads a real S0 machine, drives the production
# advance-failure function (runner_advance_failure) with a forced first-fault record, and asserts one
# deterministic FAULT line, fault.tsv and fault-trace.tsv, and that output_abort preserves the
# directory with no output.cleanup line. A missing line, file, directory or a published run.manifest
# fails with fault.provenance-missing. `--control` runs --fault-selftest-control, which removes one
# fault file and requires the missing-file assertion (runner.fault-missing), then exits 1 with
# fault.provenance-missing; if the control does not detect the removed file it exits 1 with the
# distinct fault.provenance-control-missed so scripts/check.sh records a wrong-reason failure.
# Exit 0 pass, 1 failure, 2 environment or usage.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: fault-provenance.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
S0_DIR="$CHECK_OUT/fixtures/s0"
REUSE_CURRENT_PREREQUISITES=0
current_row_pass() {
  [ -n "${CHECK_RUN_ID:-}" ] && [ -f "${CHECK_RESULTS:-}" ] && \
    awk -F'\t' -v run="$CHECK_RUN_ID" -v id="$1" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"
}
if [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ] && \
   current_row_pass gen-l0-repro && current_row_pass build-relocate && current_row_pass s0-source; then
  CURRENT_TREE=$(/bin/bash scripts/tree-hash.sh) || exit 2
  if [ "${CURRENT_TREE%% *}" = "$CHECK_TREE_SHA256" ] && \
     [ -x "$REPLAY" ] && \
     [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-pass.sfc" ]; then
    S0_DIR="$CHECK_OUT/fixtures/s0-source/run-a"
    REUSE_CURRENT_PREREQUISITES=1
  fi
fi

if [ "$CONTROL" = 0 ] && [ "$REUSE_CURRENT_PREREQUISITES" = 0 ]; then
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh || exit $?
  /bin/bash scripts/gen-s0.sh "$S0_DIR" || exit 2
  CHECK_OUT="$CHECK_OUT" CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/build-relocate.sh || exit $?
fi

CONTENT="$S0_DIR/diag-s0-pass.sfc"
[ -x "$REPLAY" ] || { echo "ENV: $REPLAY is missing; run checks/build-relocate.sh first" >&2; exit 2; }
[ -f "$CONTENT" ] || { echo "ENV: $CONTENT is missing; run checks/s0-source.sh first" >&2; exit 2; }

WORK="$CHECK_OUT/fault-provenance"
OUT="$WORK/out"
LOG="$WORK/selftest.log"
RECORDING="$WORK/fault-provenance.xkqr"
rm -rf "$WORK" || exit 2
mkdir -p "$WORK" || exit 2

# A minimal original S0 recording bound to CONTENT. The self-test loads and does not advance, so it
# needs only a valid header; the recording is an output artifact of this check, never a fixture.
CONTENT_SHA256=$(shasum -a 256 "$CONTENT" | awk '{ print $1 }') || exit 2
CONTENT_SIZE=$(wc -c < "$CONTENT" | tr -d '[:space:]') || exit 2
printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=90000\n---\n' \
  "$CONTENT_SHA256" "$CONTENT_SIZE" > "$RECORDING" || exit 2

if [ "$CONTROL" = 0 ]; then
  ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --fault-selftest --content "$CONTENT" \
    --recording "$RECORDING" --output-dir "$OUT" > "$LOG" 2>&1
  run_rc=$?
  if [ "$run_rc" != 0 ]; then
    echo "FAIL-REASON: fault.provenance-missing the runner self-test exited $run_rc (see $LOG)"
    exit 1
  fi
  [ "$(grep -c '^FAULT: code=2 stage=cpu-invariant ' "$LOG")" = 1 ] || {
    echo "FAIL-REASON: fault.provenance-missing the deterministic FAULT line was not printed exactly once (see $LOG)"
    exit 1
  }
  if grep -q '^FAIL-REASON: output.cleanup' "$LOG"; then
    echo "FAIL-REASON: fault.provenance-missing output_abort reported a cleanup failure for a preserved fault directory (see $LOG)"
    exit 1
  fi
  [ -d "$OUT" ] || { echo 'FAIL-REASON: fault.provenance-missing the fault directory was removed'; exit 1; }
  for f in fault.tsv fault-trace.tsv; do
    [ -s "$OUT/$f" ] || { echo "FAIL-REASON: fault.provenance-missing $f is absent"; exit 1; }
  done
  [ ! -e "$OUT/run.manifest" ] || { echo 'FAIL-REASON: fault.provenance-missing a failed advance published run.manifest'; exit 1; }
  [ "$(sed -n '1p' "$OUT/fault.tsv")" = 'superfriendo-fault-v0' ] || {
    echo 'FAIL-REASON: fault.provenance-missing fault.tsv format id is wrong'
    exit 1
  }
  [ "$(sed -n '2p' "$OUT/fault.tsv")" = "$(printf 'code\tstage\tpc\tpbr\topcode\tclock')" ] || {
    echo 'FAIL-REASON: fault.provenance-missing fault.tsv header is wrong'
    exit 1
  }
  # Pin the forced record's value row independently of fault_build, so a field-order or value
  # regression (for example pc/pbr swapped) cannot pass by matching the same builder's output.
  grep -Fqx "$(printf '2\tcpu-invariant\t4660\t0\t169\t65536')" "$OUT/fault.tsv" || {
    echo 'FAIL-REASON: fault.provenance-missing fault.tsv value row is wrong'
    exit 1
  }
  [ "$(sed -n '1p' "$OUT/fault-trace.tsv")" = 'superfriendo-fault-trace-v0' ] || {
    echo 'FAIL-REASON: fault.provenance-missing fault-trace.tsv format id is wrong'
    exit 1
  }
  [ "$(sed -n '2p' "$OUT/fault-trace.tsv")" = "$(printf 'ordinal\tt_start\tw0\tw1\tcost\tstall')" ] || {
    echo 'FAIL-REASON: fault.provenance-missing fault-trace.tsv header is wrong'
    exit 1
  }
  echo 'fault-provenance: ok (FAULT line, fault.tsv, fault-trace.tsv, preserved directory)'
  exit 0
fi

ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --fault-selftest-control --content "$CONTENT" \
  --recording "$RECORDING" --output-dir "$OUT" > "$LOG" 2>&1
run_rc=$?
# The control must exit 1 and its own log must show the missing-file assertion fired. The runner's
# FAIL-REASON lines stay in the log so this script's token is the only one the runner sees.
if [ "$run_rc" != 1 ] || ! grep -q '^FAIL-REASON: runner.fault-missing' "$LOG"; then
  echo "FAIL-REASON: fault.provenance-control-missed the control did not detect the removed fault file (exit $run_rc, see $LOG)"
  exit 1
fi
echo 'FAIL-REASON: fault.provenance-missing'
exit 1
