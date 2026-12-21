#!/bin/bash
# checks/libretro-link.sh - first proof that the normal relocated superfriendo package can back an arm64 module.
set -u
LC_ALL=C
export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
# Ambient frame-export values must never write files during the export-set audit.
unset SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565

MODE=full
CONTROL=0
PREPARE_DIR=
case "${1:-}" in
  "") [ "$#" -eq 0 ] || { echo 'usage: libretro-link.sh [--control] | --probe-only [--control] | --prepare DIRECTORY' >&2; exit 2; } ;;
  --control)
    [ "$#" -eq 1 ] || { echo 'usage: libretro-link.sh [--control] | --probe-only [--control] | --prepare DIRECTORY' >&2; exit 2; }
    CONTROL=1
    ;;
  --probe-only)
    MODE=probe
    case "${2:-}" in
      "") ;;
      --control) CONTROL=1 ;;
      *) echo 'usage: libretro-link.sh [--control] | --probe-only [--control] | --prepare DIRECTORY' >&2; exit 2 ;;
    esac
    [ "$#" -le 2 ] || { echo 'usage: libretro-link.sh [--control] | --probe-only [--control] | --prepare DIRECTORY' >&2; exit 2; }
    ;;
  --prepare)
    MODE=prepare
    [ "$#" -eq 2 ] && [ -n "${2:-}" ] || { echo 'usage: libretro-link.sh --prepare DIRECTORY' >&2; exit 2; }
    PREPARE_DIR=$2
    ;;
  *) echo 'usage: libretro-link.sh [--control] | --probe-only [--control] | --prepare DIRECTORY' >&2; exit 2 ;;
esac

HOST=$(uname -s 2>/dev/null || true)
ARCH=$(uname -m 2>/dev/null || true)
case "$HOST/$ARCH" in
  Darwin/arm64)
    HOST_KIND=darwin
    MODULE_SUFFIX=.dylib
    ARCH_FLAG=-DCMAKE_OSX_ARCHITECTURES=arm64
    REQUIRED_TOOLS='cmake clang lipo nm otool'
    ;;
  Linux/x86_64)
    HOST_KIND=linux
    MODULE_SUFFIX=.so
    ARCH_FLAG=
    REQUIRED_TOOLS='cmake clang nm readelf'
    ;;
  *)
    echo "ENV: libretro.link supports Darwin/arm64 and Linux/x86_64 (found '$HOST/$ARCH')" >&2
    exit 2
    ;;
esac

for command_name in $REQUIRED_TOOLS; do
  command -v "$command_name" >/dev/null 2>&1 || {
    echo "ENV: libretro.link requires '$command_name' for $HOST/$ARCH" >&2
    exit 2
  }
done
if command -v shasum >/dev/null 2>&1; then
  HASH_TOOL=shasum
elif command -v sha256sum >/dev/null 2>&1; then
  HASH_TOOL=sha256sum
else
  echo 'ENV: libretro.link requires shasum or sha256sum' >&2
  exit 2
fi

PIN_HEADER="$ROOT/libretro/third_party/libretro.h"
PIN_README="$ROOT/libretro/third_party/README.md"
EXPECTED_PIN_SHA=469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da
EXPECTED_PIN_REV=ae22debd425c33fe355ac2e51d9a140d7e8b3fa6
[ -f "$PIN_HEADER" ] && [ -f "$PIN_README" ] || {
  echo 'ENV: libretro.link pinned header or provenance record is missing' >&2
  exit 2
}
if [ "$HASH_TOOL" = shasum ]; then
  ACTUAL_PIN_SHA=$(shasum -a 256 "$PIN_HEADER" | awk '{print $1}') || exit 2
else
  ACTUAL_PIN_SHA=$(sha256sum "$PIN_HEADER" | awk '{print $1}') || exit 2
fi
if [ "$ACTUAL_PIN_SHA" != "$EXPECTED_PIN_SHA" ] ||
   ! grep -Fq "$EXPECTED_PIN_REV" "$PIN_README" ||
   ! grep -Fq 'MIT' "$PIN_README" ||
   ! grep -Fq '`libretro-common` implementation' "$PIN_README" ||
   ! grep -Fq 'runtime library' "$PIN_README"; then
  echo 'FAIL-REASON: libretro.link-header-pin' >&2
  exit 1
fi

TASK_OWNED_WORK=1
if [ "$MODE" = prepare ]; then
  [ -d "$PREPARE_DIR" ] || { echo 'ENV: libretro.link --prepare requires an existing empty directory' >&2; exit 2; }
  WORK=$(cd "$PREPARE_DIR" && pwd -P) || { echo 'ENV: libretro.link could not resolve prepare directory' >&2; exit 2; }
  [ -z "$(ls -A "$WORK")" ] || { echo 'ENV: libretro.link --prepare directory must be empty' >&2; exit 2; }
  case "$WORK/" in
    "$ROOT/"*) echo 'ENV: libretro.link --prepare directory must be outside the source tree' >&2; exit 2 ;;
  esac
  TASK_OWNED_WORK=0
elif [ -n "${CHECK_OUT:-}" ]; then
  mkdir -p "$CHECK_OUT" || { echo 'ENV: libretro.link could not create CHECK_OUT' >&2; exit 2; }
  CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || { echo 'ENV: libretro.link could not resolve CHECK_OUT' >&2; exit 2; }
  case "$CHECK_OUT" in
    /|"$ROOT") echo 'ENV: libretro.link CHECK_OUT cannot be a filesystem root or the source root' >&2; exit 2 ;;
  esac
  case "$ROOT/" in
    "$CHECK_OUT/"*) echo 'ENV: libretro.link CHECK_OUT cannot contain the source tree' >&2; exit 2 ;;
  esac
  WORK=$(mktemp -d "$CHECK_OUT/libretro-link.XXXXXX") || {
    echo 'ENV: libretro.link could not create task-owned CHECK_OUT directory' >&2
    exit 2
  }
else
  TEMP_BASE=${TMPDIR:-/tmp}
  [ -d "$TEMP_BASE" ] || { echo 'ENV: libretro.link temporary base is unavailable' >&2; exit 2; }
  WORK=$(mktemp -d "$TEMP_BASE/superfriendo-libretro-link.XXXXXX") || {
    echo 'ENV: libretro.link could not create task-owned temporary directory' >&2
    exit 2
  }
fi

cleanup() {
  status=$?
  trap - EXIT
  if [ "${TASK_OWNED_WORK:-0}" = 1 ] && [ -n "${WORK:-}" ] && [ -d "$WORK" ]; then
    rm -rf "$WORK" || status=2
  fi
  if [ "${TASK_OWNED_WORK:-0}" = 1 ] && [ -n "${WORK:-}" ] && [ -e "$WORK" ]; then
    echo 'CLEANUP-ERROR: task-owned libretro link directory remains' >&2
    status=2
  elif [ "${TASK_OWNED_WORK:-0}" = 1 ]; then
    echo 'CLEANUP: task-owned libretro link directory removed'
  else
    echo "PRESERVED: caller-owned prepared directory $WORK"
  fi
  exit "$status"
}
trap cleanup EXIT

WORK=$(cd "$WORK" && pwd -P) || { echo 'ENV: libretro.link could not canonicalize task-owned directory' >&2; exit 2; }

CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-4}
export CMAKE_BUILD_PARALLEL_LEVEL
ROOT_BUILD="$WORK/root-build"
STAGED="$WORK/original-prefix"
MOVED="$WORK/moved-prefix"
PROBE_BUILD="$WORK/probe-build"
MODULE_BUILD="$WORK/module-build"
CONTROL_BUILD="$WORK/control-build"
mkdir -p "$WORK" || { echo 'ENV: libretro.link workspace setup failed' >&2; exit 2; }

run_logged() {
  log_name=$1
  shift
  if "$@" >"$WORK/$log_name.log" 2>&1; then
    return 0
  fi
  echo "STEP-FAILED: $log_name" >&2
  tail -n 24 "$WORK/$log_name.log" >&2
  return 1
}

echo "libretro-link: building the normal root package for $ARCH"
if ! run_logged root-configure cmake -S "$ROOT" -B "$ROOT_BUILD" \
    $ARCH_FLAG -DCMAKE_EXPORT_COMPILE_COMMANDS=ON; then
  echo 'FAIL-REASON: libretro.link-root-configure-failed' >&2
  exit 1
fi
if ! run_logged root-build cmake --build "$ROOT_BUILD" --target superfriendo-run; then
  echo 'FAIL-REASON: libretro.link-root-build-failed' >&2
  exit 1
fi
if ! run_logged root-install cmake --install "$ROOT_BUILD" --prefix "$STAGED"; then
  echo 'FAIL-REASON: libretro.link-root-install-failed' >&2
  exit 1
fi
for package_file in \
  "$STAGED/lib/cmake/superfriendo/superfriendoConfig.cmake" \
  "$STAGED/lib/libsuperfriendo.a" \
  "$STAGED/include/superfriendo/superfriendo.h" \
  "$STAGED/bin/superfriendo-run"; do
  [ -f "$package_file" ] || {
    echo 'FAIL-REASON: libretro.link-installed-package-incomplete' >&2
    exit 1
  }
done
[ ! -e "$MOVED" ] || { echo 'ENV: libretro.link moved prefix unexpectedly exists' >&2; exit 2; }
mv "$STAGED" "$MOVED" || { echo 'ENV: libretro.link could not relocate normal install' >&2; exit 2; }
[ ! -e "$STAGED" ] && [ -f "$MOVED/lib/libsuperfriendo.a" ] || {
  echo 'FAIL-REASON: libretro.link-relocation-failed' >&2
  exit 1
}

echo "libretro-link: pin revision=$EXPECTED_PIN_REV sha256=$ACTUAL_PIN_SHA"
if [ "$MODE" = probe ]; then
  CONSUMER_BUILD=$PROBE_BUILD
  if ! run_logged probe-configure cmake -S "$ROOT/libretro" -B "$CONSUMER_BUILD" \
      -DSUPERFRIENDO_PREFIX="$MOVED" -DSUPERFRIENDO_LIBRETRO_PROBE_ONLY=ON \
      $ARCH_FLAG -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -Usuperfriendo_DIR; then
    echo 'FAIL-REASON: libretro.link-probe-configure-failed' >&2
    exit 1
  fi
else
  CONSUMER_BUILD=$MODULE_BUILD
  MOCK_OPTION=OFF
  [ "$MODE" = prepare ] && MOCK_OPTION=ON
  if ! run_logged module-configure cmake -S "$ROOT/libretro" -B "$CONSUMER_BUILD" \
      -DSUPERFRIENDO_PREFIX="$MOVED" -DSUPERFRIENDO_LIBRETRO_BUILD_TESTS="$MOCK_OPTION" \
      $ARCH_FLAG -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -Usuperfriendo_DIR; then
    echo 'FAIL-REASON: libretro.link-product-configure-failed' >&2
    exit 1
  fi
fi

PACKAGE_EVIDENCE="$CONSUMER_BUILD/package-evidence.txt"
[ -s "$PACKAGE_EVIDENCE" ] || { echo 'FAIL-REASON: libretro.link-package-evidence-missing' >&2; exit 1; }
CONFIG_PATH=$(sed -n 's/^config=//p' "$PACKAGE_EVIDENCE")
ARCHIVE_PATH=$(sed -n 's/^archive=//p' "$PACKAGE_EVIDENCE")
INCLUDE_PATH=$(sed -n 's/^include=//p' "$PACKAGE_EVIDENCE")
[ -n "$CONFIG_PATH" ] && [ -n "$ARCHIVE_PATH" ] && [ -n "$INCLUDE_PATH" ] || {
  echo 'FAIL-REASON: libretro.link-package-evidence-invalid' >&2
  exit 1
}
for resolved_path in "$CONFIG_PATH" "$ARCHIVE_PATH" "$INCLUDE_PATH"; do
  case "$resolved_path" in
    "$MOVED"/*) ;;
    *) echo 'FAIL-REASON: libretro.link-not-under-moved-prefix' >&2; exit 1 ;;
  esac
  case "$resolved_path" in
    "$ROOT"/*) echo 'FAIL-REASON: libretro.link-source-tree-import' >&2; exit 1 ;;
  esac
done
echo "PACKAGE-IMPORT: config=$CONFIG_PATH"
echo "PACKAGE-IMPORT: archive=$ARCHIVE_PATH"
echo "PACKAGE-IMPORT: include=$INCLUDE_PATH"

if [ "$MODE" = probe ]; then
  MODULE_TARGET=superfriendo_libretro_link_probe
  MODULE_NAME="superfriendo_libretro_link_probe$MODULE_SUFFIX"
else
  MODULE_TARGET=superfriendo_libretro
  MODULE_NAME="superfriendo_libretro$MODULE_SUFFIX"
fi
LINK_LOG="$WORK/module-link.log"
if ! cmake --build "$CONSUMER_BUILD" --target "$MODULE_TARGET" --verbose >"$LINK_LOG" 2>&1; then
  LINK_LINE=$(awk -v module="$MODULE_NAME" '$0 ~ module && /libsuperfriendo\.a/ { line=$0 } END { print line }' "$LINK_LOG")
  if [ "$MODE" = probe ]; then
    echo 'LINK-PROBE-FAILED: normal installed archive was not changed; inspect this exact input before any package decision.' >&2
  fi
  echo "BUILD-INPUT: cmake --build $CONSUMER_BUILD --target $MODULE_TARGET --verbose" >&2
  [ -z "$LINK_LINE" ] || echo "LINK-COMMAND: $LINK_LINE" >&2
  tail -n 60 "$LINK_LOG" >&2
  echo 'FAIL-REASON: libretro.link-module-link-failed' >&2
  exit 1
fi

MODULE="$CONSUMER_BUILD/$MODULE_NAME"
[ -s "$MODULE" ] || { echo 'FAIL-REASON: libretro.link-module-missing' >&2; exit 1; }
LINK_LINE=$(awk -v module="$MODULE_NAME" '$0 ~ module && /libsuperfriendo\.a/ { line=$0 } END { print line }' "$LINK_LOG")
[ -n "$LINK_LINE" ] || { echo 'FAIL-REASON: libretro.link-command-not-recorded' >&2; exit 1; }
case "$LINK_LINE" in
  *"$MOVED/lib/libsuperfriendo.a"*) ;;
  *) echo 'FAIL-REASON: libretro.link-command-used-unexpected-archive' >&2; exit 1 ;;
esac
echo "LINK-COMMAND: $LINK_LINE"

if [ "$HOST_KIND" = darwin ]; then
  if ! lipo "$MODULE" -verify_arch arm64 >/dev/null 2>&1; then
    echo 'FAIL-REASON: libretro.link-module-not-arm64' >&2
    exit 1
  fi
  MODULE_ARCH=$(lipo "$MODULE" -info 2>&1) || { echo 'FAIL-REASON: libretro.link-lipo-failed' >&2; exit 1; }
else
  ELF_HEADER=$(readelf -h "$MODULE" 2>&1) || { echo 'FAIL-REASON: libretro.link-readelf-failed' >&2; exit 1; }
  if ! printf '%s\n' "$ELF_HEADER" | grep -Eq 'Class:[[:space:]]+ELF64$'; then
    echo 'FAIL-REASON: libretro.link-module-not-elf64' >&2
    exit 1
  fi
  if ! printf '%s\n' "$ELF_HEADER" | grep -Eq 'Machine:[[:space:]]+Advanced Micro Devices X86-64$'; then
    echo 'FAIL-REASON: libretro.link-module-not-x86-64' >&2
    exit 1
  fi
  MODULE_ARCH='ELF64, Advanced Micro Devices X86-64'
fi
echo "MODULE-ARCH: $MODULE_ARCH"
if [ "$MODE" = probe ]; then
  if [ "$HOST_KIND" = darwin ]; then
    if ! nm -gU "$MODULE" >"$WORK/module-symbols.txt" 2>&1 ||
       ! grep -Eq '(^|[[:space:]])_superfriendo_libretro_link_probe$' "$WORK/module-symbols.txt"; then
      echo 'FAIL-REASON: libretro.link-probe-export-missing' >&2
      cat "$WORK/module-symbols.txt" >&2
      exit 1
    fi
    echo 'PROBE-EXPORT: _superfriendo_libretro_link_probe'
  else
    if ! nm -D --defined-only "$MODULE" >"$WORK/module-symbols.txt" 2>&1 ||
       ! grep -Eq '(^|[[:space:]])superfriendo_libretro_link_probe$' "$WORK/module-symbols.txt"; then
      echo 'FAIL-REASON: libretro.link-probe-export-missing' >&2
      cat "$WORK/module-symbols.txt" >&2
      exit 1
    fi
    echo 'PROBE-EXPORT: superfriendo_libretro_link_probe'
  fi
else
  if [ ! -f "$ROOT/checks/libretro-exports.expected" ]; then
    echo 'FAIL-REASON: libretro.link-export-list-missing' >&2
    exit 1
  fi
  grep '^_retro_' "$ROOT/checks/libretro-exports.expected" | sort >"$WORK/expected-exports.txt"
  if [ "$HOST_KIND" = linux ]; then
    sed 's/^_//' "$WORK/expected-exports.txt" | sort >"$WORK/expected-exports.elf.txt"
    mv "$WORK/expected-exports.elf.txt" "$WORK/expected-exports.txt"
  fi
  if [ "$HOST_KIND" = darwin ]; then
    if ! nm -gU "$MODULE" >"$WORK/module-symbols.txt" 2>&1; then
      echo 'FAIL-REASON: libretro.link-symbol-inspection-failed' >&2
      exit 1
    fi
  else
    if ! nm -D --defined-only "$MODULE" >"$WORK/module-symbols.txt" 2>&1; then
      echo 'FAIL-REASON: libretro.link-symbol-inspection-failed' >&2
      exit 1
    fi
  fi
  awk '{print $NF}' "$WORK/module-symbols.txt" | sort >"$WORK/actual-exports.txt"
  if ! diff -u "$WORK/expected-exports.txt" "$WORK/actual-exports.txt" >"$WORK/export-diff.txt"; then
    echo 'FAIL-REASON: libretro.link-product-exports' >&2
    cat "$WORK/export-diff.txt" >&2
    exit 1
  fi
  if [ "$HOST_KIND" = darwin ]; then
    if ! otool -L "$MODULE" >"$WORK/module-libraries.txt" 2>&1; then
      echo 'FAIL-REASON: libretro.link-dependency-inspection-failed' >&2
      exit 1
    fi
    MODULE_DEPENDENCIES=$(sed '1d' "$WORK/module-libraries.txt" | awk 'NF {print $1}')
    if [ "$MODULE_DEPENDENCIES" != /usr/lib/libSystem.B.dylib ]; then
      echo 'FAIL-REASON: libretro.link-product-nonsystem-dependency' >&2
      printf '%s\n' "$MODULE_DEPENDENCIES" >&2
      exit 1
    fi
    if otool -l "$MODULE" 2>/dev/null | grep -Eq 'LC_RPATH'; then
      echo 'FAIL-REASON: libretro.link-product-rpath' >&2
      exit 1
    fi
    echo 'PRODUCT-DEPENDENCIES: /usr/lib/libSystem.B.dylib only'
  else
    if ! readelf -d "$MODULE" >"$WORK/module-dynamic.txt" 2>&1; then
      echo 'FAIL-REASON: libretro.link-dependency-inspection-failed' >&2
      exit 1
    fi
    MODULE_DEPENDENCIES=$(sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' "$WORK/module-dynamic.txt" | sort)
    if [ "$MODULE_DEPENDENCIES" != libc.so.6 ]; then
      echo 'FAIL-REASON: libretro.link-product-nonsystem-dependency' >&2
      printf '%s\n' "$MODULE_DEPENDENCIES" >&2
      exit 1
    fi
    if grep -Eq '\((RPATH|RUNPATH)\)' "$WORK/module-dynamic.txt"; then
      echo 'FAIL-REASON: libretro.link-product-rpath' >&2
      exit 1
    fi
    echo 'PRODUCT-DEPENDENCIES: libc.so.6 only'
  fi
  echo 'PRODUCT-EXPORTS: exact 25 pinned retro_* symbols'
fi
if [ "$HOST_KIND" = darwin ]; then
  if ! nm -u "$MODULE" >"$WORK/module-undefined.txt" 2>&1; then
    echo 'FAIL-REASON: libretro.link-symbol-inspection-failed' >&2
    exit 1
  fi
  UNDEFINED_PATTERN='(^|[[:space:]])_superfriendo_'
else
  if ! nm -D --undefined-only "$MODULE" >"$WORK/module-undefined.txt" 2>&1; then
    echo 'FAIL-REASON: libretro.link-symbol-inspection-failed' >&2
    exit 1
  fi
  UNDEFINED_PATTERN='(^|[[:space:]])superfriendo_'
fi
if grep -Eq "$UNDEFINED_PATTERN" "$WORK/module-undefined.txt"; then
  echo 'FAIL-REASON: libretro.link-unresolved-superfriendo-symbol' >&2
  cat "$WORK/module-undefined.txt" >&2
  exit 1
fi

if [ "$MODE" = probe ]; then
  LOADER="$CONSUMER_BUILD/superfriendo_link_probe_loader"
  if ! run_logged probe-loader-build cmake --build "$CONSUMER_BUILD" --target superfriendo_link_probe_loader; then
    echo 'FAIL-REASON: libretro.link-loader-build-failed' >&2
    exit 1
  fi
  [ -x "$LOADER" ] || { echo 'FAIL-REASON: libretro.link-loader-missing' >&2; exit 1; }
  if ! "$LOADER" "$MODULE" >"$WORK/probe-load.log" 2>&1; then
    cat "$WORK/probe-load.log" >&2
    echo 'FAIL-REASON: libretro.link-module-load-or-facade-call-failed' >&2
    exit 1
  fi
  cat "$WORK/probe-load.log"
else
  if ! "$MOVED/bin/superfriendo-run" --sha256-selftest-only >"$WORK/relocated-runner-start.log" 2>&1; then
    cat "$WORK/relocated-runner-start.log" >&2
    echo 'FAIL-REASON: libretro.link-relocated-runner-start' >&2
    exit 1
  fi
  cat "$WORK/relocated-runner-start.log"
  if [ "$MODE" = prepare ]; then
    if ! run_logged mock-build cmake --build "$CONSUMER_BUILD" --target superfriendo_libretro_mock; then
      echo 'FAIL-REASON: libretro.link-mock-build-failed' >&2
      exit 1
    fi
    [ -x "$CONSUMER_BUILD/superfriendo_libretro_mock" ] || { echo 'FAIL-REASON: libretro.link-mock-missing' >&2; exit 1; }
  fi
  if [ "$MODE" = prepare ]; then
    echo "PREPARED: prefix=$MOVED module=$MODULE mock=$CONSUMER_BUILD/superfriendo_libretro_mock"
  else
    echo "PRODUCT: $ARCH superfriendo_libretro$MODULE_SUFFIX linked from the relocated normal package"
  fi
fi

if [ "$CONTROL" = 1 ]; then
  [ ! -e "$STAGED" ] || { echo 'ENV: libretro.link-control original prefix was not absent' >&2; exit 2; }
  if cmake -S "$ROOT/libretro" -B "$CONTROL_BUILD" \
      -DSUPERFRIENDO_PREFIX="$STAGED" -DSUPERFRIENDO_LIBRETRO_PROBE_ONLY=ON \
      $ARCH_FLAG -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -Usuperfriendo_DIR \
      >"$WORK/control-configure.log" 2>&1; then
    echo 'FAIL-REASON: libretro.link-control-not-detected' >&2
    exit 1
  fi
  if grep -Fq 'Could not find a package configuration file provided by "superfriendo"' \
      "$WORK/control-configure.log"; then
    echo 'CONTROL: fresh consumer refused the absent original prefix at superfriendo package discovery'
    echo 'FAIL-REASON: libretro.link-control-detected'
    exit 1
  fi
  echo 'CONTROL-INVALID: wrong-prefix configure failed for an unrelated reason' >&2
  tail -n 30 "$WORK/control-configure.log" >&2
  exit 2
fi

if [ "$MODE" = probe ]; then
  echo "PASS: normal $ARCH installed archive linked and loaded from the relocated prefix"
else
  echo "PASS: optional $ARCH Libretro module linked from the relocated normal package"
fi
