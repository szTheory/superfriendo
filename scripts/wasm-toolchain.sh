#!/bin/bash
# Bounded WASI SDK proposal, preflight, and approval-gated local installer.
# Bash 3.2 compatible. No target build or replay is performed by this script.
set -u
LC_ALL=C; export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

SDK_VERSION=27.0
SDK_ARCHIVE_ROOT=wasi-sdk-27.0-arm64-macos
SDK_ARCHIVE=wasi-sdk-27.0-arm64-macos.tar.gz
SDK_URL=https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-27/wasi-sdk-27.0-arm64-macos.tar.gz
SDK_SHA256=055c3dc2766772c38e71a05d353e35c322c7b2c6458a36a26a836f9808a550f8
SDK_BYTES=113649205
SDK_DISK_CEILING=2147483648
SDK_RELATIVE=.tools/wasi-sdk-27.0
SDK_DIR="$ROOT/$SDK_RELATIVE"
SDK_RECORD="$ROOT/docs/decisions/phase4-second-target.md"
LLVM_BIN=${PURITY_LLVM:-/opt/homebrew/opt/llvm@21/bin}

reason=""

fail() {
  reason=$1
  echo "FAIL-REASON: wasm.$reason" >&2
  return 1
}

exact_line_count() {
  local file=$1 line=$2
  awk -v wanted="$line" '$0 == wanted { count++ } END { print count + 0 }' "$file"
}

record_field_exact() {
  local file=$1 key=$2 line=$3 field_count exact_count
  field_count=$(awk -F= -v wanted="$key" '$1 == wanted { count++ } END { print count + 0 }' "$file")
  exact_count=$(exact_line_count "$file" "$line")
  [ "$field_count" -eq 1 ] && [ "$exact_count" -eq 1 ]
}

approval_record_check() {
  local file=$1 decision_count reply_count reply date_count line key
  if [ ! -f "$file" ] || [ -L "$file" ]; then
    reason=authority_missing
    return 1
  fi
  decision_count=$(awk -F= '$1 == "decision" { count++ } END { print count + 0 }' "$file")
  if [ "$decision_count" -ne 1 ]; then
    reason=authority_record_ambiguous
    return 1
  fi
  if grep -Fxq 'decision=pending' "$file" || grep -Fxq 'decision=declined' "$file"; then
    reason=authority_pending
    grep -Fxq 'decision=declined' "$file" && reason=authority_declined
    return 1
  fi
  if ! grep -Fxq 'decision=approved' "$file"; then
    reason=authority_not_approved
    return 1
  fi
  reply_count=$(awk -F= '$1 == "owner_reply" { count++ } END { print count + 0 }' "$file")
  reply=$(sed -n 's/^owner_reply=//p' "$file")
  date_count=$(awk -F= '$1 == "decision_date" { count++ } END { print count + 0 }' "$file")
  if [ "$reply_count" -ne 1 ] || [ -z "$reply" ] ||
     [ "$reply" = none ] || [ "$reply" = pending ] ||
     [ "$reply" = "not recorded" ] || [ "$date_count" -ne 1 ] ||
     ! grep -Eq '^decision_date=[0-9]{4}-[0-9]{2}-[0-9]{2}$' "$file"; then
    reason=authority_scope_mismatch
    return 1
  fi
  for line in \
    'format=phase4-second-target-proposal-v1' \
    'owner_reply_attribution=owner-direct' \
    'approval_scope=archive-and-path-disk-only' \
    "archive_url=$SDK_URL" \
    "archive_sha256=$SDK_SHA256" \
    "archive_bytes=$SDK_BYTES" \
    "install_path=$SDK_RELATIVE" \
    "disk_ceiling_bytes=$SDK_DISK_CEILING" \
    'global_path_changes=none' \
    'automatic_updates=none' \
    'authorized_action=download-and-install-this-archive-only' \
    'target_execution_authority=not-granted' \
    'project_license=unselected' \
    'license_review_ack=acknowledged-unselected-project-license' \
    'archive_notice_inspection=inspection-required-before-install'; do
    key=${line%%=*}
    if ! record_field_exact "$file" "$key" "$line"; then
      reason=authority_scope_mismatch
      return 1
    fi
  done
  reason=""
  return 0
}

safe_member_path() {
  local member=$1 normalized
  normalized=${member%/}
  [ -n "$normalized" ] || { reason=archive_path; return 1; }
  case "$normalized" in
    /*|./*|../*|*/../*|*/..|*/./*|*/.|*//*|*\\*|*:*) reason=archive_path; return 1 ;;
  esac
  case "$normalized" in
    *[!A-Za-z0-9._+/-]*) reason=archive_path; return 1 ;;
  esac
  case "$normalized" in
    "$SDK_ARCHIVE_ROOT"|"$SDK_ARCHIVE_ROOT"/*) ;;
    *) reason=archive_path; return 1 ;;
  esac
  return 0
}

archive_check() {
  local archive=$1 expected_sha=$2 disk_ceiling=$3 archive_bytes members member normalized
  local member_count unique_count verbose stats count expanded_bytes estimate license_bytes license_text actual_sha normalized_members
  reason=""
  [ -f "$archive" ] && [ ! -L "$archive" ] || { reason=archive_missing; return 1; }
  archive_bytes=$(wc -c < "$archive" | tr -d '[:space:]')
  case "$archive_bytes" in ''|*[!0-9]*) reason=archive_size; return 1 ;; esac
  [ "$archive_bytes" -le "$SDK_DISK_CEILING" ] || { reason=archive_footprint; return 1; }
  actual_sha=$(shasum -a 256 "$archive" 2>/dev/null | awk '{ print $1 }')
  [ "$actual_sha" = "$expected_sha" ] || { reason=archive_digest; return 1; }

  members=$(tar -tzf "$archive" 2>/dev/null) || { reason=archive_read; return 1; }
  [ -n "$members" ] || { reason=archive_empty; return 1; }
  while IFS= read -r member; do
    safe_member_path "$member" || return 1
  done <<< "$members"
  normalized_members=$(printf '%s\n' "$members" | sed 's:/*$::' | LC_ALL=C sort) || { reason=archive_read; return 1; }
  unique_count=$(printf '%s\n' "$normalized_members" | uniq | wc -l | tr -d '[:space:]')
  member_count=$(printf '%s\n' "$normalized_members" | wc -l | tr -d '[:space:]')
  [ "$unique_count" = "$member_count" ] || { reason=archive_duplicate_member; return 1; }
  [ "$member_count" -le 50000 ] || { reason=archive_footprint; return 1; }
  printf '%s\n' "$normalized_members" | grep -Fxq "$SDK_ARCHIVE_ROOT/LICENSE" || {
    reason=archive_notice
    return 1
  }

  verbose=$(tar -tvzf "$archive" 2>/dev/null) || { reason=archive_read; return 1; }
  stats=$(printf '%s\n' "$verbose" | awk -v license_path="$SDK_ARCHIVE_ROOT/LICENSE" '
    function month(value) {
      return value ~ /^(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)$/
    }
    {
      kind = substr($0, 1, 1)
      if (kind != "-" && kind != "d") bad_type = 1
      date_index = 0
      for (i = 2; i < NF; i++) {
        if ($i ~ /^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]$/ || month($i)) {
          date_index = i
          break
        }
      }
      if (date_index == 0 || $(date_index - 1) !~ /^[0-9]+$/) {
        bad = 1
      } else {
        size = $(date_index - 1) + 0
        total += size
        if ($NF == license_path) license_size = size
        if (size > 2147483648 || total > 2147483648) bad = 1
      }
      count++
    }
    END {
      if (bad_type) {
        print "link-or-special"
        exit 0
      }
      if (bad || count == 0) exit 1
      print count " " total " " license_size
    }
  ') || { reason=archive_metadata; return 1; }
  [ "$stats" != link-or-special ] || { reason=archive_link_or_special; return 1; }
  count=${stats%% *}
  stats=${stats#* }
  expanded_bytes=${stats%% *}
  license_bytes=${stats#* }
  case "$count:$expanded_bytes:$license_bytes" in *[!0-9:]*|:*|*::*|*:) reason=archive_metadata; return 1 ;; esac
  [ "$license_bytes" -le 1048576 ] || { reason=archive_notice; return 1; }
  [ "$count" = "$member_count" ] || { reason=archive_metadata; return 1; }
  estimate=$((archive_bytes + expanded_bytes + member_count * 4096))
  [ "$estimate" -le "$disk_ceiling" ] || { reason=archive_footprint; return 1; }

  license_text=$(tar -xOf "$archive" "$SDK_ARCHIVE_ROOT/LICENSE" 2>/dev/null) || {
    reason=archive_notice
    return 1
  }
  case "$license_text" in *Apache*|*APACHE*) ;;
    *) reason=archive_notice; return 1 ;;
  esac
  case "$license_text" in *"LLVM Exceptions"*|*"LLVM exception"*|*"LLVM Exception"*) ;;
    *) reason=archive_notice; return 1 ;;
  esac
  return 0
}

tool_state() {
  local label=$1 path=$2
  if [ -x "$path" ] && [ ! -d "$path" ]; then
    echo "PRESENT $label $path"
    return 0
  fi
  echo "MISSING $label $path"
  PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
  return 1
}

sdk_preflight() {
  local missing=0 sdk_path cmake_path cmake_version wasmtime_path wasmtime_version
  PREFLIGHT_MISSING=0
  echo "WASI toolchain preflight (no build or target execution)"
  if [ -n "${XKQ_WASI_SDK:-}" ] && [ "$XKQ_WASI_SDK" != "$SDK_DIR" ]; then
    echo "MISSING sdk_path exact approved path is $SDK_DIR (requested $XKQ_WASI_SDK)"
    PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
    sdk_path=$SDK_DIR
  else
    sdk_path=$SDK_DIR
    echo "SDK_PATH $sdk_path"
  fi
  if [ -L "$sdk_path" ]; then
    echo "MISSING sdk-path symlink refused: $sdk_path"
    PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
  fi

  tool_state native-clang "$(command -v clang 2>/dev/null || echo /usr/bin/clang)" || true
  cmake_path=$(command -v cmake 2>/dev/null || echo /usr/bin/cmake)
  if tool_state cmake "$cmake_path"; then
    cmake_version=$("$cmake_path" --version 2>/dev/null | awk 'NR == 1 { print $3 }')
    if ! awk -v version="$cmake_version" 'BEGIN { split(version, v, "."); exit ! (v[1] > 3 || (v[1] == 3 && v[2] >= 31)) }'; then
      echo "MISSING cmake-wasi-platform-version need=3.31+ found=$cmake_version"
      PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
    else
      echo "VERSION cmake $cmake_version"
    fi
  fi
  tool_state llvm-clang "$LLVM_BIN/clang" || true
  tool_state llvm-nm "$LLVM_BIN/llvm-nm" || true
  tool_state llvm-wasm-ld "$LLVM_BIN/wasm-ld" || true
  wasmtime_path=$(command -v wasmtime 2>/dev/null || echo /usr/bin/wasmtime)
  if tool_state wasmtime "$wasmtime_path"; then
    wasmtime_version=$("$wasmtime_path" --version 2>/dev/null)
    case "$wasmtime_version" in
      "wasmtime 50.0.1 "*) echo "VERSION $wasmtime_version" ;;
      *) echo "MISSING wasmtime-version need=50.0.1 found=$wasmtime_version"; PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1)) ;;
    esac
  fi
  tool_state wasi-clang "$sdk_path/bin/clang" || true
  tool_state wasi-wasm-ld "$sdk_path/bin/wasm-ld" || true
  if [ -L "$sdk_path/bin/clang" ] || [ -L "$sdk_path/bin/wasm-ld" ]; then
    echo "MISSING wasi-tool-symlink refused"
    PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
  fi
  if [ -d "$sdk_path/share/wasi-sysroot" ] && [ ! -L "$sdk_path/share/wasi-sysroot" ]; then
    echo "PRESENT wasi-sysroot $sdk_path/share/wasi-sysroot"
  else
    echo "MISSING wasi-sysroot $sdk_path/share/wasi-sysroot"
    PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
  fi
  if [ -x "$LLVM_BIN/clang" ]; then
    "$LLVM_BIN/clang" --version 2>/dev/null | sed -n '1p' | sed 's/^/VERSION llvm-clang /'
  fi
  if [ -x "$sdk_path/bin/clang" ]; then
    "$sdk_path/bin/clang" --version 2>/dev/null | sed -n '1p' | sed 's/^/VERSION wasi-clang /'
  fi
  missing=$PREFLIGHT_MISSING
  if [ "$missing" -ne 0 ]; then
    echo "PREFLIGHT_RESULT=missing-tools count=$missing"
    reason=prerequisite_missing
    return 1
  fi
  echo "PREFLIGHT_RESULT=tools-present; this does not execute a replay"
}

plan_check() {
  local missing=0 decision_count decision_status
  echo "WASI SDK proposal static check (no download, install, build, or target execution)"
  grep -Fq "archive_url=$SDK_URL" "$SDK_RECORD" || missing=1
  grep -Fq "archive_sha256=$SDK_SHA256" "$SDK_RECORD" || missing=1
  grep -Fq "archive_bytes=$SDK_BYTES" "$SDK_RECORD" || missing=1
  grep -Fq "install_path=$SDK_RELATIVE" "$SDK_RECORD" || missing=1
  grep -Fq "disk_ceiling_bytes=$SDK_DISK_CEILING" "$SDK_RECORD" || missing=1
  decision_count=$(awk -F= '$1 == "decision" { count++ } END { print count + 0 }' "$SDK_RECORD")
  decision_status=$(sed -n 's/^decision=//p' "$SDK_RECORD")
  [ "$decision_count" = 1 ] || missing=1
  case "$decision_status" in pending|approved|declined) ;; *) missing=1 ;; esac
  grep -Fq 'target_execution_authority=not-granted' "$SDK_RECORD" || missing=1
  grep -Fq 'project_license=unselected' "$SDK_RECORD" || missing=1
  grep -Fq 'license_review_ack=' "$SDK_RECORD" || missing=1
  grep -Fq 'archive_notice_inspection=inspection-required-before-install' "$SDK_RECORD" || missing=1
  grep -Fq 'CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY' cmake/wasm32-wasip1.cmake || missing=1
  grep -Fq 'CMAKE_C_COMPILER_TARGET wasm32-wasip1' cmake/wasm32-wasip1.cmake || missing=1
  grep -Fq 'xkq-run consumer/replay.c consumer/recording.c consumer/sha256.c consumer/expect.c' CMakeLists.txt || missing=1
  grep -Fq 'wasi-libc LICENSE at the SDK' "$SDK_RECORD" || missing=1
  grep -Fq 'compiler-rt LICENSE.TXT at the same commit' "$SDK_RECORD" || missing=1
  if [ "$missing" -ne 0 ]; then
    reason=plan_static
    return 1
  fi
  echo "PIN version=$SDK_VERSION archive=$SDK_ARCHIVE bytes=$SDK_BYTES sha256=$SDK_SHA256"
  echo "INSTALL path=$SDK_RELATIVE disk_ceiling_bytes=$SDK_DISK_CEILING global_path_changes=none auto_updates=none"
  echo "AUTHORITY decision=pending; old Rust G1 and G4 do not authorize this acquisition"
  echo "RESULT=proposal-check-pass; target_execution=not-run"
}

write_synthetic_archive() {
  local archive=$1 kind=$2
  python3 - "$archive" "$kind" <<'PY'
import io
import sys
import tarfile

archive, kind = sys.argv[1:]
root = "wasi-sdk-27.0-arm64-macos"
with tarfile.open(archive, "w:gz") as output:
    def regular(path, data):
        info = tarfile.TarInfo(path)
        info.mode = 0o644
        info.size = len(data)
        info.mtime = 0
        output.addfile(info, io.BytesIO(data))
    if kind != "missing-notice":
        regular(root + "/LICENSE", b"Apache License Version 2.0; LLVM Exceptions\n")
    regular(root + "/bin/clang", b"synthetic clang marker\n")
    regular(root + "/bin/wasm-ld", b"synthetic linker marker\n")
    regular(root + "/share/wasi-sysroot/include/wasi/api.h", b"synthetic header marker\n")
    if kind == "path":
        regular(root + "/../../outside", b"escape")
    elif kind == "symlink":
        info = tarfile.TarInfo(root + "/bin/escape")
        info.type = tarfile.SYMTYPE
        info.linkname = "../../outside"
        info.mtime = 0
        output.addfile(info)
    elif kind == "hardlink":
        info = tarfile.TarInfo(root + "/bin/linked-license")
        info.type = tarfile.LNKTYPE
        info.linkname = root + "/LICENSE"
        info.mtime = 0
        output.addfile(info)
    elif kind == "large":
        regular(root + "/large.dat", b"X" * 8192)
PY
}

expect_archive_refusal() {
  local label=$1 wanted=$2 archive=$3 digest=$4 ceiling=$5
  if archive_check "$archive" "$digest" "$ceiling"; then
    echo "CONTROL $label undetected (archive unexpectedly passed)"
    return 1
  fi
  if [ "$reason" != "$wanted" ]; then
    echo "CONTROL $label wrong-reason expected=wasm.$wanted got=wasm.$reason"
    return 1
  fi
  echo "CONTROL $label detected (wasm.$reason)"
}

selftest_plan() {
  local scratch clean_archive clean_sha bad_sha pending_record wrong_scope_record target archive digest kind
  scratch=$(mktemp -d "${TMPDIR:-/tmp}/xkq-wasi-plan.XXXXXX") || { fail selftest_setup; return 1; }
  SELFTEST_SCRATCH=$scratch
  trap 'rm -rf "$SELFTEST_SCRATCH"' EXIT HUP INT TERM
  clean_archive="$scratch/clean.tar.gz"
  write_synthetic_archive "$clean_archive" clean || { fail selftest_archive; return 1; }
  clean_sha=$(shasum -a 256 "$clean_archive" | awk '{ print $1 }')
  archive_check "$clean_archive" "$clean_sha" "$SDK_DISK_CEILING" || {
    echo "FAIL-REASON: wasm.synthetic-clean-$reason"
    return 1
  }
  echo "CONTROL clean-synthetic-archive detected (accepted under $scratch only)"

  bad_sha=0000000000000000000000000000000000000000000000000000000000000000
  expect_archive_refusal digest archive_digest "$clean_archive" "$bad_sha" "$SDK_DISK_CEILING" || return 1
  for kind in path symlink hardlink missing-notice; do
    archive="$scratch/$kind.tar.gz"
    write_synthetic_archive "$archive" "$kind" || { fail selftest_archive; return 1; }
    digest=$(shasum -a 256 "$archive" | awk '{ print $1 }')
    case "$kind" in
      path) expect_archive_refusal path archive_path "$archive" "$digest" "$SDK_DISK_CEILING" || return 1 ;;
      symlink) expect_archive_refusal symlink archive_link_or_special "$archive" "$digest" "$SDK_DISK_CEILING" || return 1 ;;
      hardlink) expect_archive_refusal hardlink archive_link_or_special "$archive" "$digest" "$SDK_DISK_CEILING" || return 1 ;;
      missing-notice) expect_archive_refusal notice archive_notice "$archive" "$digest" "$SDK_DISK_CEILING" || return 1 ;;
    esac
  done
  archive="$scratch/large.tar.gz"
  write_synthetic_archive "$archive" large || { fail selftest_archive; return 1; }
  digest=$(shasum -a 256 "$archive" | awk '{ print $1 }')
  expect_archive_refusal footprint archive_footprint "$archive" "$digest" 1 || return 1

  pending_record="$scratch/pending-record.md"
  printf '%s\n' 'decision=pending' 'owner_reply=none' > "$pending_record"
  if approval_record_check "$pending_record"; then
    echo "CONTROL absent-authority undetected"
    return 1
  fi
  [ "$reason" = authority_pending ] || { echo "CONTROL absent-authority wrong reason wasm.$reason"; return 1; }
  echo "CONTROL absent-authority detected (wasm.$reason)"

  wrong_scope_record="$scratch/wrong-scope-record.md"
  cat > "$wrong_scope_record" <<EOF
format=phase4-second-target-proposal-v1
decision=approved
owner_reply=synthetic control only
decision_date=2026-11-12
owner_reply_attribution=owner-direct
approval_scope=archive-and-path-disk-only
archive_url=$SDK_URL
archive_sha256=0000000000000000000000000000000000000000000000000000000000000000
archive_bytes=$SDK_BYTES
install_path=$SDK_RELATIVE
disk_ceiling_bytes=$SDK_DISK_CEILING
global_path_changes=none
automatic_updates=none
authorized_action=download-and-install-this-archive-only
target_execution_authority=not-granted
project_license=unselected
license_review_ack=acknowledged-unselected-project-license
archive_notice_inspection=inspection-required-before-install
EOF
  if approval_record_check "$wrong_scope_record"; then
    echo "CONTROL authority-pin undetected"
    return 1
  fi
  [ "$reason" = authority_scope_mismatch ] || { echo "CONTROL authority-pin wrong reason wasm.$reason"; return 1; }
  echo "CONTROL authority-pin detected (wasm.$reason)"

  sed 's/^license_review_ack=.*/license_review_ack=pending/' "$wrong_scope_record" > "$scratch/license-mismatch-record.md"
  if approval_record_check "$scratch/license-mismatch-record.md"; then
    echo "CONTROL authority-license undetected"
    return 1
  fi
  [ "$reason" = authority_scope_mismatch ] || { echo "CONTROL authority-license wrong reason wasm.$reason"; return 1; }
  echo "CONTROL authority-license detected (wasm.$reason)"

  target="$scratch/no-output"
  if approval_record_check "$pending_record" && mkdir -p "$target"; then
    echo "CONTROL absent-authority-output undetected"
    return 1
  fi
  [ ! -e "$target" ] || { echo "CONTROL absent-authority-output created a path"; return 1; }
  echo "CONTROL absent-authority-output detected (no output created)"
  echo "SELFTEST_RESULT=PASS synthetic-only; no SDK download, installation, compiler, or target run"
  trap - EXIT HUP INT TERM
  rm -rf "$scratch"
}

install_approved() {
  local scratch tools_dir_created=0 archive archive_bytes actual_sha extract_dir sdk_root footprint_kb footprint_bytes measured_total
  approval_record_check "$SDK_RECORD" || { fail "$reason"; return 1; }
  if [ -e "$SDK_DIR" ] || [ -L "$SDK_DIR" ]; then
    fail destination_exists
    return 1
  fi
  if [ -L "$ROOT/.tools" ] || { [ -e "$ROOT/.tools" ] && [ ! -d "$ROOT/.tools" ]; }; then
    fail tools_directory_unsafe
    return 1
  fi
  if [ ! -e "$ROOT/.tools" ]; then
    mkdir "$ROOT/.tools" || { fail tools_directory_create; return 1; }
    tools_dir_created=1
  fi
  scratch=$(mktemp -d "$ROOT/.tools/.wasi-sdk-27.0-stage-XXXXXX") || {
    [ "$tools_dir_created" = 0 ] || rmdir "$ROOT/.tools" 2>/dev/null || true
    fail staging_create
    return 1
  }
  cleanup_install_stage() {
    [ -z "${scratch:-}" ] || rm -rf "$scratch"
    if [ "${tools_dir_created:-0}" = 1 ] && [ -d "$ROOT/.tools" ]; then
      rmdir "$ROOT/.tools" 2>/dev/null || true
    fi
  }
  trap cleanup_install_stage EXIT HUP INT TERM
  archive="$scratch/$SDK_ARCHIVE"
  echo "DOWNLOAD source=$SDK_URL bytes=$SDK_BYTES (only after exact owner record passed)"
  curl --fail --location --silent --show-error --proto '=https' --tlsv1.2 \
    --max-filesize "$SDK_BYTES" --output "$archive" "$SDK_URL" || {
    fail download
    return 1
  }
  archive_bytes=$(wc -c < "$archive" | tr -d '[:space:]')
  [ "$archive_bytes" = "$SDK_BYTES" ] || { fail archive_size; return 1; }
  actual_sha=$(shasum -a 256 "$archive" | awk '{ print $1 }')
  [ "$actual_sha" = "$SDK_SHA256" ] || { fail archive_digest; return 1; }
  archive_check "$archive" "$SDK_SHA256" "$SDK_DISK_CEILING" || { fail "$reason"; return 1; }

  extract_dir="$scratch/extract"
  mkdir "$extract_dir" || { fail extraction_create; return 1; }
  tar -xzf "$archive" --no-same-owner --no-same-permissions -C "$extract_dir" || {
    fail archive_extract
    return 1
  }
  sdk_root="$extract_dir/$SDK_ARCHIVE_ROOT"
  if [ ! -x "$sdk_root/bin/clang" ] || [ -L "$sdk_root/bin/clang" ] ||
     [ ! -x "$sdk_root/bin/wasm-ld" ] || [ -L "$sdk_root/bin/wasm-ld" ] ||
     [ ! -d "$sdk_root/share/wasi-sysroot" ] || [ -L "$sdk_root/share/wasi-sysroot" ] ||
     [ ! -f "$sdk_root/LICENSE" ] || [ -L "$sdk_root/LICENSE" ]; then
    fail archive_required_tool_or_notice
    return 1
  fi
  footprint_kb=$(du -sk "$sdk_root" | awk '{ print $1 }')
  case "$footprint_kb" in ''|*[!0-9]*) fail footprint_measure; return 1 ;; esac
  footprint_bytes=$((footprint_kb * 1024))
  measured_total=$((footprint_bytes + archive_bytes))
  [ "$measured_total" -le "$SDK_DISK_CEILING" ] || { fail archive_footprint; return 1; }
  mv "$sdk_root" "$SDK_DIR" || { fail install_move; return 1; }
  echo "INSTALLED path=$SDK_RELATIVE archive_bytes=$archive_bytes extracted_du_bytes=$footprint_bytes combined_du_bytes=$measured_total ceiling_bytes=$SDK_DISK_CEILING"
  echo "VERSION wasi-clang=$($SDK_DIR/bin/clang --version 2>/dev/null | sed -n '1p')"
  echo "VERSION wasi-ld=$($SDK_DIR/bin/wasm-ld --version 2>/dev/null | sed -n '1p')"
  echo "NOTICE_FILES=$(
    tar -tzf "$archive" | sed 's:/*$::' | grep -E '(^|/)(LICENSE[^/]*|NOTICE[^/]*|COPYING[^/]*)$' | LC_ALL=C sort
  )"
  echo "INSTALL_RESULT=PASS local tool installation only; no target build or replay was run"
  trap - EXIT HUP INT TERM
  cleanup_install_stage
  scratch=""
}

case "${1:-}" in
  --plan-check) plan_check ;;
  --preflight) sdk_preflight ;;
  --approval-check)
    if approval_record_check "$SDK_RECORD"; then
      echo "APPROVAL_RESULT=PASS exact owner record present; acquisition still requires --install-approved"
    else
      fail "$reason"
      exit 1
    fi
    ;;
  --selftest-plan) selftest_plan ;;
  --install-approved) install_approved ;;
  *)
    echo "usage: scripts/wasm-toolchain.sh --plan-check|--preflight|--approval-check|--selftest-plan|--install-approved" >&2
    exit 2
    ;;
esac
