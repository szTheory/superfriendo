#!/bin/bash
# Static second-target preparation checker. This mode never builds or runs a target.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

fail() {
  reason=$1
  echo "FAIL-REASON: wasm.$reason" >&2
  exit 1
}

plan_check() {
  local bad=0
  echo "WASI replay plan check (static links and synthetic guards only)"
  for file in c/core/l0_core.c c/core/sys.c c/facade/facade.c \
              consumer/replay.c consumer/recording.c consumer/sha256.c consumer/expect.c \
              fixtures/LEDGER.tsv profiles/s0-ntsc-lorom.profile checks/wasm-core-object.sh; do
    [ -f "$file" ] || { echo "MISSING_SOURCE $file"; bad=1; }
  done
  grep -Fq 'add_executable(xkq-run consumer/replay.c consumer/recording.c consumer/sha256.c consumer/expect.c)' CMakeLists.txt || {
    echo "FAIL-REASON: wasm.runner-source-link"
    bad=1
  }
  grep -Fq 'add_library(xkq_core OBJECT c/core/l0_core.c c/core/sys.c)' CMakeLists.txt || {
    echo "FAIL-REASON: wasm.canonical-core-link"
    bad=1
  }
  grep -Fq 'add_library(xkq STATIC c/facade/facade.c $<TARGET_OBJECTS:xkq_core>)' CMakeLists.txt || {
    echo "FAIL-REASON: wasm.canonical-facade-link"
    bad=1
  }
  awk -F '\t' '$1 == "s0-diag-pass" { found = 1 } END { exit !found }' fixtures/LEDGER.tsv || {
    echo "FAIL-REASON: wasm.original-workload-link"
    bad=1
  }
  grep -Fq 'hardware_accuracy=model-not-qualified' docs/decisions/G4-first-profile.md || {
    echo "FAIL-REASON: wasm.profile-scope-link"
    bad=1
  }
  awk -F= '$1 == "replay_status" { count++; if ($0 == "replay_status=not-executed") valid++ } END { exit !(count == 1 && valid == 1) }' docs/decisions/phase4-second-target.md || {
    echo "FAIL-REASON: wasm.proposal-claims-execution"
    bad=1
  }
  /bin/bash scripts/wasm-toolchain.sh --plan-check || bad=1
  /bin/bash scripts/wasm-toolchain.sh --selftest-plan || bad=1
  [ "$bad" = 0 ] || return 1
  echo "RUN-05=unverified replay_not_executed"
  echo "RESULT=plan-check-pass; canonical C runner/parser/core link verified; no CMake configure, compiler, runtime, or target execution"
}

case "${1:-}" in
  --plan-check) plan_check || exit 1 ;;
  *)
    echo "usage: checks/wasm-replay.sh --plan-check" >&2
    exit 2
    ;;
esac
