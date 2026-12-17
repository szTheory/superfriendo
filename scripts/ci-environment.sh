#!/bin/bash
# Explicit tool preflight for the hosted required lane. It never installs tools.
set -u
LC_ALL=C; export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

reason=""
fail() {
  reason=$1
  echo "FAIL-REASON: ci.environment.$reason" >&2
  return 1
}

usage() {
  echo "usage: ci-environment.sh --check [--report PATH] | --selftest" >&2
  exit 2
}

version_line() {
  "$1" --version 2>&1 | sed -n '1p'
}

version_is_21_1_8() {
  printf '%s\n' "$1" | grep -Eq '(^|[^0-9])21\.1\.8([^0-9]|$)'
}

absolute_path() {
  case "$1" in /*) return 0 ;; *) return 1 ;; esac
}

executable_file() {
  [ -f "$1" ] && [ -x "$1" ]
}

directory_path() {
  [ -d "$1" ]
}

same_path() {
  [ "$1" = "$2" ]
}

cmake_is_3_31_or_newer() {
  awk -v version="$1" 'BEGIN {
    if (version !~ /^[0-9]+\.[0-9]+(\.[0-9]+)?$/) exit 1
    split(version, v, ".")
    exit ! (v[1] > 3 || (v[1] == 3 && v[2] >= 31))
  }'
}

# BASH_VERSION is "MAJOR.MINOR.PATCH(...)-release"; any bash >= 3.2 is accepted on Linux.
bash_at_least_3_2() {
  awk -v version="$1" 'BEGIN {
    split(version, v, ".")
    major = v[1] + 0
    minor = v[2] + 0
    exit ! (major > 3 || (major == 3 && minor >= 2))
  }'
}

check_environment() {
  local report=${1:-} bash_line cmake_line clang_line llvm_line node_line wasmtime_line wasmtime_on_path arch os cmake_version host clang_on_path
  local tool path key value tmp

  [ -x /bin/bash ] || { fail bash_missing; return 1; }

  os=$(uname -s 2>/dev/null) || { fail uname_missing; return 1; }
  arch=$(uname -m 2>/dev/null) || { fail uname_missing; return 1; }
  case "$os" in
    Darwin)
      host=macos
      case "$BASH_VERSION" in
        3.2.*) bash_line="/bin/bash $BASH_VERSION" ;;
        *) fail bash_version; return 1 ;;
      esac
      for tool in cmake clang node git awk sort shasum python3; do
        command -v "$tool" >/dev/null 2>&1 || { fail "tool_missing_$tool"; return 1; }
      done
      cmake_line=$(version_line cmake)
      cmake_version=$(printf '%s\n' "$cmake_line" | awk 'NR == 1 { print $3 }')
      clang_line=$(clang --version 2>&1 | sed -n '1p')
      node_line=$(node --version 2>&1 | sed -n '1p')
      printf '%s\n' "$clang_line" | grep -Fq 'Apple clang version' || { fail apple_clang; return 1; }
      node -e 'if (typeof WebAssembly !== "object") process.exit(1)' >/dev/null 2>&1 || { fail node_wasm; return 1; }
      cmake_is_3_31_or_newer "$cmake_version" || { fail cmake_version; return 1; }
      ;;
    Linux)
      host=linux
      [ "$arch" = x86_64 ] || { fail host_arch; return 1; }
      bash_at_least_3_2 "$BASH_VERSION" || { fail bash_version; return 1; }
      bash_line="/bin/bash $BASH_VERSION"
      for tool in cmake node git awk sort python3; do
        command -v "$tool" >/dev/null 2>&1 || { fail "tool_missing_$tool"; return 1; }
      done
      command -v sha256sum >/dev/null 2>&1 || command -v shasum >/dev/null 2>&1 || { fail tool_missing_sha256; return 1; }
      cmake_line=$(version_line cmake)
      cmake_version=$(printf '%s\n' "$cmake_line" | awk 'NR == 1 { print $3 }')
      cmake_is_3_31_or_newer "$cmake_version" || { fail cmake_version; return 1; }
      node_line=$(node --version 2>&1 | sed -n '1p')
      node -e 'if (typeof WebAssembly !== "object") process.exit(1)' >/dev/null 2>&1 || { fail node_wasm; return 1; }
      clang_on_path=$(command -v clang 2>/dev/null) || { fail clang_path_missing; return 1; }
      clang_line=$(clang --version 2>&1 | sed -n '1p')
      ;;
    *)
      fail host_os; return 1 ;;
  esac

  [ -n "${WASMTIME:-}" ] || { fail wasmtime_unset; return 1; }
  absolute_path "$WASMTIME" || { fail wasmtime_not_absolute; return 1; }
  executable_file "$WASMTIME" || { fail wasmtime_missing; return 1; }
  wasmtime_line=$("$WASMTIME" --version 2>&1) || { fail wasmtime_broken; return 1; }
  [ "$wasmtime_line" = 'wasmtime 50.0.1 (c307ec81d 2026-10-29)' ] || { fail wasmtime_version; return 1; }
  wasmtime_on_path=$(command -v wasmtime 2>/dev/null) || { fail wasmtime_path_missing; return 1; }
  same_path "$wasmtime_on_path" "$WASMTIME" || { fail wasmtime_path_mismatch; return 1; }

  [ -n "${PURITY_LLVM:-}" ] || { fail purity_llvm_unset; return 1; }
  absolute_path "$PURITY_LLVM" || { fail purity_llvm_not_absolute; return 1; }
  directory_path "$PURITY_LLVM" || { fail purity_llvm_dir; return 1; }
  for tool in clang llvm-nm llvm-size llvm-objdump; do
    path="$PURITY_LLVM/$tool"
    executable_file "$path" || { fail "llvm_tool_missing_$tool"; return 1; }
  done
  llvm_line=$("$PURITY_LLVM/clang" --version 2>&1 | sed -n '1p')
  version_is_21_1_8 "$llvm_line" || { fail llvm_version; return 1; }
  for tool in llvm-nm llvm-size llvm-objdump; do
    "$PURITY_LLVM/$tool" --version >/dev/null 2>&1 || { fail "llvm_tool_broken_$tool"; return 1; }
  done
  # Linux: the clang on PATH must be the pinned toolchain, not a distro clang of another version.
  if [ "$host" = linux ]; then
    same_path "$clang_on_path" "$PURITY_LLVM/clang" || { fail clang_path_mismatch; return 1; }
  fi

  echo "CI-ENV os=$os arch=$arch"
  echo "CI-ENV host=$host"
  echo "CI-ENV $bash_line"
  echo "CI-ENV $cmake_line"
  echo "CI-ENV $clang_line"
  echo "CI-ENV llvm=$llvm_line path=$PURITY_LLVM"
  echo "CI-ENV $wasmtime_line path=$WASMTIME"
  echo "CI-ENV $node_line"
  if [ -n "$report" ]; then
    case "$report" in
      /*) ;;
      *) fail report_not_absolute; return 1 ;;
    esac
    mkdir -p "${report%/*}" || { fail report_directory; return 1; }
    tmp="$report.tmp.$$"
    umask 077
    {
      echo 'format=superfriendo-ci-environment-v1'
      echo "host=$host"
      echo "os=$os"
      echo "arch=$arch"
      echo "bash=$BASH_VERSION"
      echo "cmake=$cmake_line"
      if [ "$host" = macos ]; then
        echo "apple_clang=$clang_line"
      else
        echo "clang=$clang_line"
      fi
      echo "llvm21=$llvm_line"
      echo "purity_llvm=$PURITY_LLVM"
      echo "wasmtime=$wasmtime_line"
      echo "wasmtime_path=$WASMTIME"
      echo "node=$node_line"
    } > "$tmp" || { rm -f "$tmp"; fail report_write; return 1; }
    mv "$tmp" "$report" || { rm -f "$tmp"; fail report_write; return 1; }
  fi
  reason=""
  return 0
}

MODE=""
REPORT="${CI_ENV_REPORT:-}"
while [ $# -gt 0 ]; do
  case "$1" in
    --check) [ -z "$MODE" ] || usage; MODE=check; shift ;;
    --report) [ $# -ge 2 ] || usage; REPORT=$2; shift 2 ;;
    --selftest) [ -z "$MODE" ] || usage; MODE=selftest; shift ;;
    *) usage ;;
  esac
done

case "$MODE" in
  check) check_environment "$REPORT" ;;
  selftest)
    absolute_path /usr/bin/clang || { echo 'FAIL-REASON: ci.environment.selftest_absolute_path'; exit 1; }
    absolute_path relative/tool && { echo 'FAIL-REASON: ci.environment.selftest_relative_path'; exit 1; }
    executable_file /bin/bash || { echo 'FAIL-REASON: ci.environment.selftest_executable'; exit 1; }
    executable_file /definitely/missing/tool && { echo 'FAIL-REASON: ci.environment.selftest_missing_executable'; exit 1; }
    directory_path /tmp || { echo 'FAIL-REASON: ci.environment.selftest_directory'; exit 1; }
    directory_path /definitely/missing/directory && { echo 'FAIL-REASON: ci.environment.selftest_missing_directory'; exit 1; }
    same_path /opt/tool /opt/tool || { echo 'FAIL-REASON: ci.environment.selftest_same_path'; exit 1; }
    same_path /opt/tool /different/tool && { echo 'FAIL-REASON: ci.environment.selftest_path_mismatch'; exit 1; }
    version_is_21_1_8 'Homebrew clang version 21.1.8' || exit 1
    version_is_21_1_8 'Apple clang version 21.1.8' || exit 1
    version_is_21_1_8 'clang version 21.1.80' && { echo 'FAIL-REASON: ci.environment.selftest_version_prefix'; exit 1; }
    cmake_is_3_31_or_newer 3.31.0 || { echo 'FAIL-REASON: ci.environment.selftest_cmake_minimum'; exit 1; }
    cmake_is_3_31_or_newer 4.4.5 || { echo 'FAIL-REASON: ci.environment.selftest_cmake_major'; exit 1; }
    cmake_is_3_31_or_newer 3.30.9 && { echo 'FAIL-REASON: ci.environment.selftest_cmake_prefix'; exit 1; }
    bash_at_least_3_2 '3.2.57(1)-release' || { echo 'FAIL-REASON: ci.environment.selftest_bash32'; exit 1; }
    bash_at_least_3_2 '5.2.21(1)-release' || { echo 'FAIL-REASON: ci.environment.selftest_bash5'; exit 1; }
    bash_at_least_3_2 '3.1.0(1)-release' && { echo 'FAIL-REASON: ci.environment.selftest_bash31'; exit 1; }
    echo 'ci-environment: version and minimum controls pass; no environment probe or install performed'
    ;;
  *) usage ;;
esac
