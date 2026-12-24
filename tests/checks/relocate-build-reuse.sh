#!/bin/bash
# Exercise the real relocation wrapper's same-run reuse selection. A minimal
# CMake driver records build dirs and resolves the deliberately wrong prefix;
# real compiler/install/smoke behavior is covered by build-relocate and both
# independent identity mini lanes in the required lane.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-relocate-reuse.XXXXXX")
trap 'rm -rf "$T"' EXIT
T=$(cd "$T" && pwd -P)
RELOCATE_TEST_SCRIPT=${RELOCATE_TEST_SCRIPT:-$ROOT/checks/build-relocate.sh}
mkdir -p "$T/bin"
cat > "$T/bin/cmake" <<'CMAKE'
#!/bin/bash
set -eu
printf '%s\n' "$*" >> "$REUSE_TEST_LOG"
case "$1" in
  -S)
    src=$2; build=$4; prefix=""
    for arg in "$@"; do case "$arg" in -DSUPERFRIENDO_PREFIX=*) prefix=${arg#*=} ;; esac; done
    mkdir -p "$build"
    : > "$build/CMakeCache.txt"
    : > "$build/compile_commands.json"
    for file in "$src"/consumer/replay.c "$src"/consumer/recording.c "$src"/consumer/sha256.c \
      "$src"/consumer/expect.c "$src"/consumer/audio_stats.c "$src"/consumer/tests/contract.c "$src"/replay.c \
      "$src"/recording.c "$src"/sha256.c "$src"/expect.c "$src"/tests/contract.c; do
      [ -f "$file" ] || continue
      printf '{"directory":"%s","command":"clang -fsanitize=address,undefined -fno-sanitize-recover=all -c %s","file":"%s"}\n' \
        "$src" "$file" "$file" >> "$build/compile_commands.json"
    done
    if [ -n "$prefix" ]; then printf '%s/lib/libsuperfriendo.a\n' "$prefix" > "$build/imported-location.txt"; fi ;;
  --install) mkdir -p "$4" ;;
  --build) ;;
  *) exit 2 ;;
esac
CMAKE
chmod +x "$T/bin/cmake"
run_case() {
  local name=$1 receipt=$2 run=$3 tree=$4 out="$T/$1" rc=0 src=${5:-$ROOT} probe=${6:-OFF}
  mkdir -p "$out/fixtures" "$out/lib-san"
  : > "$out/fixtures/diag-l0.bin"
  : > "$out/lib-san/CMakeCache.txt"
  printf '%s\n' "$receipt" > "$out/.superfriendo-relocate-receipt"
  [ "$name" != missing-build ] || rm "$out/lib-san/CMakeCache.txt"
  PATH="$T/bin:$PATH" REUSE_TEST_LOG="$out/cmake.log" CHECK_OUT="$out" CHECK_BUILD_ID=fixture \
    CHECK_RUN_ID="$run" CHECK_TREE_SHA256="$tree" SUPERFRIENDO_SRC_ROOT="$src" SUPERFRIENDO_POISON_PROBE="$probe" \
    /bin/bash "$RELOCATE_TEST_SCRIPT" --control > "$out/result" 2>&1 || rc=$?
  [ "$rc" = 1 ] && grep -q '^FAIL-REASON: relocate.not-under-prefix ' "$out/result"
  if [ "$name" = same-run ]; then
    grep -Fq -- "--build $out/lib-san" "$out/cmake.log" || {
      echo 'CASE relocate-reuse.same-run FAIL rebuilt instead of checking the bound build'; return 1;
    }
    if grep -Fq -- "--build $out/relocate-control/lib-san" "$out/cmake.log"; then exit 1; fi
  else
    grep -Fq -- "--build $out/relocate-control/lib-san" "$out/cmake.log"
  fi
  echo "CASE relocate-reuse.$name ok"
}
run_case same-run 'run1 tree1' run1 tree1
run_case different-run 'run1 tree1' run2 tree1
run_case different-tree 'run1 tree1' run1 tree2
run_case standalone ' ' '' ''
run_case missing-build 'run1 tree1' run1 tree1
mkdir -p "$T/other-source/consumer/tests"
: > "$T/other-source/CMakeLists.txt"
: > "$T/other-source/consumer/CMakeLists.txt"
: > "$T/other-source/consumer/replay.c"
: > "$T/other-source/consumer/recording.c"
: > "$T/other-source/consumer/sha256.c"
: > "$T/other-source/consumer/expect.c"
: > "$T/other-source/consumer/audio_stats.c"
: > "$T/other-source/consumer/tests/contract.c"
run_case different-source 'run1 tree1' run1 tree1 "$T/other-source"
run_case poison-probe 'run1 tree1' run1 tree1 "$ROOT" ON

# The retired Rust tracer must never trigger a Cargo/toolchain prompt from the
# canonical relocated-build helper.
rust_out="$T/rust-request"
mkdir -p "$rust_out/fixtures"
: > "$rust_out/fixtures/diag-l0.bin"
rust_rc=0
PATH="$T/bin:$PATH" REUSE_TEST_LOG="$rust_out/cmake.log" CHECK_OUT="$rust_out" \
  CHECK_BUILD_ID=fixture SUPERFRIENDO_CORE_IMPL=rust /bin/bash "$RELOCATE_TEST_SCRIPT" \
  > "$rust_out/result" 2>&1 || rust_rc=$?
[ "$rust_rc" = 2 ] && grep -Fq 'SUPERFRIENDO_CORE_IMPL must be c (C17 with CMake)' "$rust_out/result" && \
  [ ! -e "$rust_out/cmake.log" ] || {
    echo 'CASE relocate-reuse.rust-request FAIL did not refuse before tool/build invocation'
    exit 1
  }
echo 'CASE relocate-reuse.rust-request ok'
