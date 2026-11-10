#!/bin/bash
# Exercise the real relocation wrapper's same-run reuse selection. A minimal
# CMake driver records build dirs and resolves the deliberately wrong prefix;
# real compiler/install/smoke behavior is covered by build-relocate and both
# independent identity mini lanes in the required lane.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
T=$(mktemp -d "${TMPDIR:-/tmp}/xkq-relocate-reuse.XXXXXX")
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
    for arg in "$@"; do case "$arg" in -DXKQ_PREFIX=*) prefix=${arg#*=} ;; esac; done
    mkdir -p "$build"
    : > "$build/CMakeCache.txt"
    if [ -n "$prefix" ]; then printf '%s/lib/libxkq.a\n' "$prefix" > "$build/imported-location.txt"; fi ;;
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
  printf '%s\n' "$receipt" > "$out/.xkq-relocate-receipt"
  [ "$name" != missing-build ] || rm "$out/lib-san/CMakeCache.txt"
  PATH="$T/bin:$PATH" REUSE_TEST_LOG="$out/cmake.log" CHECK_OUT="$out" CHECK_BUILD_ID=fixture \
    CHECK_RUN_ID="$run" CHECK_TREE_SHA256="$tree" XKQ_SRC_ROOT="$src" XKQ_POISON_PROBE="$probe" \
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
mkdir -p "$T/other-source/consumer"
: > "$T/other-source/CMakeLists.txt"
: > "$T/other-source/consumer/CMakeLists.txt"
run_case different-source 'run1 tree1' run1 tree1 "$T/other-source"
run_case poison-probe 'run1 tree1' run1 tree1 "$ROOT" ON
