#!/bin/bash
# scripts/lib/coretests.sh - sourced by checks/core-tests.sh and later core-test rows (a helper, not a
# check). Bash 3.2. Builds the white-box test executables once per tree state.
#
# coretests_build: configures and builds superfriendo-core-tests and superfriendo-cpu-vectors sanitized
# (ASan + UBSan) into $CHECK_OUT/core-tests-build, from the in-tree sources with -DSUPERFRIENDO_BUILD_TESTS=ON.
# The build is skipped when $CHECK_OUT/core-tests-build/.stamp equals the tree hash of the run
# (CHECK_TREE_SHA256, exported by scripts/check.sh; standalone fallback: the first field of
# scripts/tree-hash.sh), so every row that needs the binaries can call it and only the first one builds.
# Needs ROOT (the repository root) and CHECK_OUT (absolute) from the caller.
# Returns 0 on success, 1 after printing `FAIL-REASON: coretest.build STEP failed, log PATH` on a build
# failure, 2 after printing an `ENV:` line when cmake is missing.
# Nothing is written into the source tree: sources are read in place, outputs go to CHECK_OUT.

CORETESTS_BIN=""
CPUVEC_BIN=""

coretests_build() {
  local b="$CHECK_OUT/core-tests-build" want th step log
  command -v cmake >/dev/null 2>&1 || { echo "ENV: cmake not found; install CMake 3.25 or newer" >&2; return 2; }
  command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; return 2; }
  if [ -n "${CHECK_TREE_SHA256:-}" ]; then
    want=$CHECK_TREE_SHA256
  else
    th=$(/bin/bash "$ROOT/scripts/tree-hash.sh") || return 2
    want=${th%% *}
  fi
  CORETESTS_BIN="$b/tests/core/superfriendo-core-tests"
  CPUVEC_BIN="$b/tests/core/superfriendo-cpu-vectors"
  if [ -f "$b/.stamp" ] && [ "$(cat "$b/.stamp")" = "$want" ] && [ -x "$CORETESTS_BIN" ] && [ -x "$CPUVEC_BIN" ]; then
    return 0
  fi
  rm -rf "$b"
  mkdir -p "$b" || return 2
  ZERO_AR_DATE=1; export ZERO_AR_DATE
  for step in configure build; do
    log="$b/$step.log"
    if [ "$step" = configure ]; then
      cmake -S "$ROOT" -B "$b" -DSUPERFRIENDO_BUILD_TESTS=ON -DSUPERFRIENDO_SANITIZE=ON \
        -DCMAKE_C_FLAGS="-ffile-prefix-map=$CHECK_OUT=check-out" > "$log" 2>&1
    else
      cmake --build "$b" --target superfriendo-core-tests superfriendo-cpu-vectors > "$log" 2>&1
    fi
    if [ $? -ne 0 ]; then
      tail -n 15 "$log" >&2
      echo "FAIL-REASON: coretest.build $step failed, log $log"
      return 1
    fi
  done
  [ -x "$CORETESTS_BIN" ] || { echo "FAIL-REASON: coretest.build superfriendo-core-tests was not produced, log $b/build.log"; return 1; }
  [ -x "$CPUVEC_BIN" ] || { echo "FAIL-REASON: coretest.build superfriendo-cpu-vectors was not produced, log $b/build.log"; return 1; }
  printf '%s\n' "$want" > "$b/.stamp" || return 2
  return 0
}
