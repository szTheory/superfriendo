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
EMPTY_NOTICE_SHA256=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
SDK_RELATIVE=.tools/wasi-sdk-27.0
SDK_DIR="$ROOT/$SDK_RELATIVE"
REVIEW_STAGE_RELATIVE=.tools/.wasi-sdk-27.0-review-pending
REVIEW_STAGE="$ROOT/$REVIEW_STAGE_RELATIVE"
SDK_RECORD="$ROOT/docs/decisions/phase4-second-target.md"
ARCHIVE_HELPER="$ROOT/scripts/wasm-archive.py"
NOTICE_SOURCE_BASIS="$ROOT/docs/decisions/phase4-wasi-license-basis.tsv"
[ -f "$NOTICE_SOURCE_BASIS" ] && [ ! -L "$NOTICE_SOURCE_BASIS" ] || exit 2
NOTICE_SOURCE_BASIS_SHA256=$(shasum -a 256 "$NOTICE_SOURCE_BASIS" | awk '{ print $1 }') || exit 2
[[ "$NOTICE_SOURCE_BASIS_SHA256" =~ ^[0-9a-f]{64}$ ]] || exit 2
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
  # NOTE (G10, 2026-12-03): project_license=unselected below is the FROZEN approval-time text of the owner-approved record, not the current licence
  # (current: Apache-2.0, asserted by checks/check-ledger.sh; docs/decisions/G10-licence.md). The record is never rewritten to match.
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
    "license_source_basis_sha256=$NOTICE_SOURCE_BASIS_SHA256" \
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

notice_receipt_check() {
  local file=$1 expected_archive=$2 expected_inventory=$3 expected_entries=$4 line key status
  status=$(sed -n 's/^archive_notice_review_status=//p' "$file")
  if [ "$status" = pending ]; then
    reason=archive_notice_review_required
    return 1
  fi
  for line in \
    'archive_notice_review_status=reviewed' \
    "archive_notice_review_archive_sha256=$expected_archive" \
    "archive_notice_review_inventory_sha256=$expected_inventory" \
    "archive_notice_review_inventory_entries=$expected_entries" \
    "archive_notice_review_source_basis_sha256=$NOTICE_SOURCE_BASIS_SHA256" \
    'archive_notice_review_outcome=matched' \
    'archive_notice_review_unexpected=none' \
    'archive_notice_review_attribution=executor-direct'; do
    key=${line%%=*}
    if ! record_field_exact "$file" "$key" "$line"; then
      reason=archive_notice_receipt_mismatch
      return 1
    fi
  done
  if [ "$(awk -F= '$1 == "archive_notice_review_date" { count++ } END { print count + 0 }' "$file")" -ne 1 ] ||
     ! grep -Eq '^archive_notice_review_date=[0-9]{4}-[0-9]{2}-[0-9]{2}$' "$file"; then
    reason=archive_notice_receipt_mismatch
    return 1
  fi
  reason=""
  return 0
}

approval_fingerprint() {
  local file=$1
  awk -F= '
    $1 == "format" || $1 == "decision" || $1 == "owner_reply" ||
    $1 == "decision_date" || $1 == "owner_reply_attribution" ||
    $1 == "approval_scope" || $1 == "archive_url" ||
    $1 == "archive_sha256" || $1 == "archive_bytes" ||
    $1 == "install_path" || $1 == "disk_ceiling_bytes" ||
    $1 == "global_path_changes" || $1 == "automatic_updates" ||
    $1 == "authorized_action" || $1 == "target_execution_authority" ||
    $1 == "project_license" || $1 == "license_review_ack" ||
    $1 == "license_source_basis_sha256" || $1 == "archive_notice_inspection" { print }
  ' "$file" | LC_ALL=C sort | shasum -a 256 | awk '{ print $1 }'
}

helper_result() {
  local output=$1
  reason=$(printf '%s\n' "$output" | sed -n 's/^FAIL-REASON: wasm\.//p' | tail -n 1)
  [ -n "$reason" ] || reason=archive_inspection
}

archive_check() {
  local archive=$1 expected_sha=$2 disk_ceiling=$3 manifest=$4 notices=$5 archive_bytes actual_sha output allow_empty_notices=0
  reason=""
  [ -f "$archive" ] && [ ! -L "$archive" ] || { reason=archive_missing; return 1; }
  archive_bytes=$(wc -c < "$archive" | tr -d '[:space:]')
  case "$archive_bytes" in ''|*[!0-9]*) reason=archive_size; return 1 ;; esac
  [ "$archive_bytes" -le "$SDK_DISK_CEILING" ] || { reason=archive_footprint; return 1; }
  actual_sha=$(shasum -a 256 "$archive" 2>/dev/null | awk '{ print $1 }')
  [ "$actual_sha" = "$expected_sha" ] || { reason=archive_digest; return 1; }
  if [ "$expected_sha" = "$SDK_SHA256" ] && approval_record_check "$SDK_RECORD"; then
    allow_empty_notices=1
  fi
  if [ "$allow_empty_notices" = 1 ]; then
    output=$(python3 "$ARCHIVE_HELPER" inspect "$archive" "$SDK_ARCHIVE_ROOT" "$disk_ceiling" "$manifest" "$notices" --allow-empty-notices 2>&1) || {
      echo "$output" >&2
      helper_result "$output"
      return 1
    }
  else
    output=$(python3 "$ARCHIVE_HELPER" inspect "$archive" "$SDK_ARCHIVE_ROOT" "$disk_ceiling" "$manifest" "$notices" 2>&1) || {
      echo "$output" >&2
      helper_result "$output"
      return 1
    }
  fi
  printf '%s\n' "$output"
}

tree_inventory() {
  local tree=$1 disk_ceiling=$2 manifest=$3 notices=$4 output allow_empty_notices=${5:-0}
  if [ "$allow_empty_notices" = 1 ]; then
    output=$(python3 "$ARCHIVE_HELPER" inventory "$tree" "$SDK_ARCHIVE_ROOT" "$disk_ceiling" "$manifest" "$notices" --allow-empty-notices 2>&1) || {
      echo "$output" >&2
      helper_result "$output"
      return 1
    }
  else
    output=$(python3 "$ARCHIVE_HELPER" inventory "$tree" "$SDK_ARCHIVE_ROOT" "$disk_ceiling" "$manifest" "$notices" 2>&1) || {
      echo "$output" >&2
      helper_result "$output"
      return 1
    }
  fi
  printf '%s\n' "$output"
}

tree_verify() {
  local tree=$1 manifest=$2 output
  output=$(python3 "$ARCHIVE_HELPER" verify "$tree" "$SDK_ARCHIVE_ROOT" "$SDK_DISK_CEILING" "$manifest" 2>&1) || {
    echo "$output" >&2
    helper_result "$output"
    return 1
  }
  printf '%s\n' "$output"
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

sdk_install_validate() {
  local sdk_path=$1 record=$2 provenance manifest archive record_hash archive_bytes archive_hash
  local tree_output manifest_hash notice_hash notice_entries compiler_path linker_path allow_empty_notices=0
  provenance="$sdk_path/.superfriendo-install-provenance"
  manifest="$sdk_path/.superfriendo-sdk-manifest.tsv"
  archive="$sdk_path/.superfriendo-sdk-archive.tar.gz"
  reason=""
  approval_record_check "$record" || return 1
  [ ! -L "$sdk_path" ] && [ -d "$sdk_path" ] || { reason=provenance_root; return 1; }
  for file in "$provenance" "$manifest" "$archive"; do
    [ -f "$file" ] && [ ! -L "$file" ] || { reason=provenance_missing; return 1; }
  done
  record_hash=$(approval_fingerprint "$record")
  for line in \
    'format=superfriendo-wasi-sdk-install-v1' \
    "archive_sha256=$SDK_SHA256" \
    "archive_bytes=$SDK_BYTES" \
    "source_basis_sha256=$NOTICE_SOURCE_BASIS_SHA256" \
    "approval_fingerprint=$record_hash"; do
    key=${line%%=*}
    if ! record_field_exact "$provenance" "$key" "$line"; then
      reason=provenance_mismatch
      return 1
    fi
  done
  archive_bytes=$(wc -c < "$archive" | tr -d '[:space:]')
  [ "$archive_bytes" = "$SDK_BYTES" ] || { reason=provenance_archive_size; return 1; }
  archive_hash=$(shasum -a 256 "$archive" | awk '{ print $1 }')
  [ "$archive_hash" = "$SDK_SHA256" ] || { reason=provenance_archive_digest; return 1; }
  if [ "$(sed -n 's/^archive_notice_review_inventory_entries=//p' "$record")" = 0 ]; then
    notice_receipt_check "$record" "$SDK_SHA256" "$EMPTY_NOTICE_SHA256" 0 || return 1
    allow_empty_notices=1
  fi
  if [ "$allow_empty_notices" = 1 ]; then
    tree_output=$(python3 "$ARCHIVE_HELPER" verify-bundle "$sdk_path" "$SDK_ARCHIVE_ROOT" "$SDK_DISK_CEILING" "$manifest" "$archive" --allow-empty-notices 2>&1) || {
      helper_result "$tree_output"
      return 1
    }
  else
    tree_output=$(python3 "$ARCHIVE_HELPER" verify-bundle "$sdk_path" "$SDK_ARCHIVE_ROOT" "$SDK_DISK_CEILING" "$manifest" "$archive" 2>&1) || {
      helper_result "$tree_output"
      return 1
    }
  fi
  manifest_hash=$(printf '%s\n' "$tree_output" | sed -n 's/^MANIFEST_SHA256=//p')
  notice_hash=$(printf '%s\n' "$tree_output" | sed -n 's/^NOTICE_INVENTORY_SHA256=//p')
  notice_entries=$(printf '%s\n' "$tree_output" | sed -n 's/^NOTICE_INVENTORY_ENTRIES=//p')
  for line in \
    "manifest_sha256=$manifest_hash" \
    "notice_inventory_sha256=$notice_hash" \
    "notice_inventory_entries=$notice_entries"; do
    key=${line%%=*}
    if ! record_field_exact "$provenance" "$key" "$line"; then
      reason=provenance_mismatch
      return 1
    fi
  done
  notice_receipt_check "$record" "$SDK_SHA256" "$notice_hash" "$notice_entries" || return 1
  compiler_path=$(python3 "$ARCHIVE_HELPER" resolve-tool "$sdk_path" "$SDK_ARCHIVE_ROOT" bin/clang 2>&1) || {
    helper_result "$compiler_path"
    return 1
  }
  linker_path=$(python3 "$ARCHIVE_HELPER" resolve-tool "$sdk_path" "$SDK_ARCHIVE_ROOT" bin/wasm-ld 2>&1) || {
    helper_result "$linker_path"
    return 1
  }
  [ -d "$sdk_path/share/wasi-sysroot" ] && [ ! -L "$sdk_path/share/wasi-sysroot" ] || {
    reason=provenance_sysroot
    return 1
  }
  reason=""
  return 0
}

sdk_tools_preflight() {
  local sdk_path=$1 record=$2 compiler_path linker_path
  if ! approval_record_check "$record"; then
    echo "MISSING wasi-sdk-approval reason=wasm.$reason"
    PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
    return 1
  fi
  if ! sdk_install_validate "$sdk_path" "$record"; then
    echo "MISSING wasi-sdk-provenance reason=wasm.$reason"
    PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
    return 1
  fi
  compiler_path=$(python3 "$ARCHIVE_HELPER" resolve-tool "$sdk_path" "$SDK_ARCHIVE_ROOT" bin/clang) || {
    echo "MISSING wasi-clang reason=wasm.tool_type"
    PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
    return 1
  }
  linker_path=$(python3 "$ARCHIVE_HELPER" resolve-tool "$sdk_path" "$SDK_ARCHIVE_ROOT" bin/wasm-ld) || {
    echo "MISSING wasi-wasm-ld reason=wasm.tool_type"
    PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
    return 1
  }
  tool_state wasi-clang "$compiler_path" || return 1
  # Invoke the approved alias so LLD selects the WebAssembly driver by argv[0].
  tool_state wasi-wasm-ld "$sdk_path/bin/wasm-ld" || return 1
  echo "PRESENT wasi-sysroot $sdk_path/share/wasi-sysroot"
  echo "VERSION wasi-clang=$("$compiler_path" --version 2>/dev/null | sed -n '1p')"
  echo "VERSION wasi-ld=$("$sdk_path/bin/wasm-ld" --version 2>/dev/null | sed -n '1p')"
}

sdk_preflight() {
  local missing=0 sdk_path cmake_path cmake_version wasmtime_path wasmtime_version python_path python_version
  PREFLIGHT_MISSING=0
  echo "WASI toolchain preflight (no build or target execution)"
  if [ -n "${SUPERFRIENDO_WASI_SDK:-}" ] && [ "$SUPERFRIENDO_WASI_SDK" != "$SDK_DIR" ]; then
    echo "MISSING sdk_path exact approved path is $SDK_DIR (requested $SUPERFRIENDO_WASI_SDK)"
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
  # The approved SDK supplies wasm-ld; Homebrew's absent alias is informational.
  if [ ! -x "$LLVM_BIN/wasm-ld" ]; then echo "INFO native-LLVM-wasm-ld absent; SDK linker required"; fi
  python_path=$(command -v python3 2>/dev/null || echo /usr/bin/python3)
  if tool_state python3-archive-inspection "$python_path"; then
    python_version=$("$python_path" -c 'import sys; print("%d.%d.%d" % sys.version_info[:3])' 2>/dev/null)
    if ! awk -v version="$python_version" 'BEGIN { split(version, v, "."); exit ! (v[1] > 3 || (v[1] == 3 && v[2] >= 8)) }'; then
      echo "MISSING python3-archive-inspection need=3.8+ found=$python_version"
      PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1))
    else
      echo "VERSION python3-archive-inspection $python_version (stdlib only)"
    fi
  fi
  wasmtime_path=$(command -v wasmtime 2>/dev/null || echo /usr/bin/wasmtime)
  if tool_state wasmtime "$wasmtime_path"; then
    wasmtime_version=$("$wasmtime_path" --version 2>/dev/null)
    case "$wasmtime_version" in
      "wasmtime 50.0.1 "*) echo "VERSION $wasmtime_version" ;;
      *) echo "MISSING wasmtime-version need=50.0.1 found=$wasmtime_version"; PREFLIGHT_MISSING=$((PREFLIGHT_MISSING + 1)) ;;
    esac
  fi
  sdk_tools_preflight "$sdk_path" "$SDK_RECORD" || true
  if [ -x "$LLVM_BIN/clang" ]; then
    "$LLVM_BIN/clang" --version 2>/dev/null | sed -n '1p' | sed 's/^/VERSION llvm-clang /'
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
  local missing=0 decision_count decision_status replay_count replay_status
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
  replay_count=$(awk -F= '$1 == "replay_status" { count++ } END { print count + 0 }' "$SDK_RECORD")
  replay_status=$(sed -n 's/^replay_status=//p' "$SDK_RECORD")
  [ "$replay_count" = 1 ] || missing=1
  case "$replay_status" in not-executed|passed) ;; *) missing=1 ;; esac
  grep -Fq 'target_execution_authority=not-granted' "$SDK_RECORD" || missing=1
  # frozen approval-time literal of the owner-approved SDK record (see the G10 note above)
  grep -Fq 'project_license=unselected' "$SDK_RECORD" || missing=1
  grep -Fq 'license_review_ack=' "$SDK_RECORD" || missing=1
  grep -Fq 'archive_notice_inspection=inspection-required-before-install' "$SDK_RECORD" || missing=1
  record_field_exact "$SDK_RECORD" license_source_basis_sha256 "license_source_basis_sha256=$NOTICE_SOURCE_BASIS_SHA256" || missing=1
  grep -Fq 'CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY' cmake/wasm32-wasip1.cmake || missing=1
  grep -Fq 'CMAKE_C_COMPILER_TARGET wasm32-wasip1' cmake/wasm32-wasip1.cmake || missing=1
  grep -Fq 'superfriendo-run consumer/replay.c consumer/recording.c consumer/sha256.c consumer/expect.c' CMakeLists.txt || missing=1
  grep -Fq 'wasi-libc LICENSE at the SDK' "$SDK_RECORD" || missing=1
  grep -Fq 'compiler-rt LICENSE.TXT at the same commit' "$SDK_RECORD" || missing=1
  if [ "$missing" -ne 0 ]; then
    reason=plan_static
    return 1
  fi
  echo "PIN version=$SDK_VERSION archive=$SDK_ARCHIVE bytes=$SDK_BYTES sha256=$SDK_SHA256"
  echo "INSTALL path=$SDK_RELATIVE disk_ceiling_bytes=$SDK_DISK_CEILING global_path_changes=none auto_updates=none"
  echo "AUTHORITY decision=$decision_status; old Rust G1 and G4 do not authorize this acquisition"
  echo "RESULT=proposal-check-pass; plan_check=non-executing; replay_status=$replay_status"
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
    def directory(path):
        info = tarfile.TarInfo(path.rstrip("/") + "/")
        info.type = tarfile.DIRTYPE
        info.mode = 0o755
        info.mtime = 0
        output.addfile(info)
    def regular(path, data, mode=0o644):
        info = tarfile.TarInfo(path)
        info.mode = mode
        info.size = len(data)
        info.mtime = 0
        output.addfile(info, io.BytesIO(data))
    def symlink(path, target):
        info = tarfile.TarInfo(path)
        info.type = tarfile.SYMTYPE
        info.linkname = target
        info.mtime = 0
        output.addfile(info)
    directory(root)
    directory(root + "/bin")
    directory(root + "/share")
    directory(root + "/share/wasi-sysroot")
    directory(root + "/share/wasi-sysroot/include")
    directory(root + "/share/wasi-sysroot/include/wasi")
    if kind != "missing-notice":
        regular(root + "/LICENSE", b"synthetic original fixture notice\n")
    tool = b'#!/bin/sh\nif [ -n "${SUPERFRIENDO_SYNTHETIC_MARKER:-}" ]; then touch "$SUPERFRIENDO_SYNTHETIC_MARKER"; fi\necho synthetic-original-tool\n'
    linker = b'#!/bin/sh\nif [ -n "${SUPERFRIENDO_SYNTHETIC_MARKER:-}" ]; then touch "$SUPERFRIENDO_SYNTHETIC_MARKER"; fi\ncase "$(basename "$0")" in lld) echo "lld is a generic driver" >&2; exit 1 ;; wasm-ld) echo synthetic-wasm-ld ;; *) echo unexpected-linker-alias >&2; exit 2 ;; esac\n'
    regular(root + "/bin/clang-real", tool, 0o755)
    regular(root + "/bin/lld", linker, 0o755)
    if kind == "clean":
        directory(root + "/a")
        symlink(root + "/a/link", "..")
        symlink(root + "/bin/header-alias", "../a/link/share/wasi-sysroot/../wasi-sysroot/include/wasi/api.h")
        symlink(root + "/bin/clang", "clang-chain")
        symlink(root + "/bin/clang-chain", "clang-real")
        symlink(root + "/bin/wasm-ld", "lld-chain")
        symlink(root + "/bin/lld-chain", "lld")
    else:
        symlink(root + "/bin/clang", "clang-real")
        symlink(root + "/bin/wasm-ld", "lld")
    regular(root + "/share/wasi-sysroot/include/wasi/api.h", b"synthetic header marker\n")
    regular(root + "/share/wasi-sysroot/include/wasi/version.h", b"synthetic unreferenced header\n")
    if kind == "path":
        regular(root + "/../../outside", b"escape")
    elif kind == "symlink":
        symlink(root + "/bin/escape", "../../outside")
    elif kind == "symlink-chain-escape":
        symlink(root + "/bin/escape-a", "escape-b")
        symlink(root + "/bin/escape-b", "../../outside")
    elif kind == "symlink-directory-parent-escape":
        directory(root + "/a")
        symlink(root + "/a/link", "..")
        regular(root + "/outside", b"contained decoy\n")
        symlink(root + "/bin/alias", "../a/link/../../outside")
    elif kind == "symlink-cycle":
        symlink(root + "/bin/cycle-a", "cycle-b")
        symlink(root + "/bin/cycle-b", "cycle-a")
    elif kind == "symlink-missing":
        symlink(root + "/bin/missing-alias", "missing-target")
    elif kind == "hardlink":
        info = tarfile.TarInfo(root + "/bin/linked-license")
        info.type = tarfile.LNKTYPE
        info.linkname = root + "/LICENSE"
        info.mtime = 0
        output.addfile(info)
    elif kind == "duplicate":
        regular(root + "/bin/clang-real", b"duplicate path\n", 0o755)
    elif kind == "special":
        info = tarfile.TarInfo(root + "/bin/device")
        info.type = tarfile.FIFOTYPE
        info.mtime = 0
        output.addfile(info)
    elif kind == "large":
        regular(root + "/large.dat", b"X" * 8192)
PY
}

expect_archive_refusal() {
  local label=$1 wanted=$2 archive=$3 digest=$4 ceiling=$5 prefix=$6
  if archive_check "$archive" "$digest" "$ceiling" "$prefix.manifest" "$prefix.notices"; then
    echo "CONTROL $label undetected (archive unexpectedly passed)"
    return 1
  fi
  if [ "$reason" != "$wanted" ]; then
    echo "CONTROL $label wrong-reason expected=wasm.$wanted got=wasm.$reason"
    return 1
  fi
  echo "CONTROL $label detected (wasm.$reason)"
}

write_synthetic_record() {
  local file=$1 decision=$2 license_ack=$3 archive_sha=$4 notice_sha=$5 notice_entries=$6 notice_status=$7
  cat > "$file" <<EOF
format=phase4-second-target-proposal-v1
decision=$decision
owner_reply=synthetic control only
decision_date=2026-11-12
owner_reply_attribution=owner-direct
approval_scope=archive-and-path-disk-only
archive_url=$SDK_URL
archive_sha256=$archive_sha
archive_bytes=$SDK_BYTES
install_path=$SDK_RELATIVE
disk_ceiling_bytes=$SDK_DISK_CEILING
global_path_changes=none
automatic_updates=none
authorized_action=download-and-install-this-archive-only
target_execution_authority=not-granted
project_license=unselected
license_review_ack=$license_ack
license_source_basis_sha256=$NOTICE_SOURCE_BASIS_SHA256
archive_notice_inspection=inspection-required-before-install
archive_notice_review_status=$notice_status
archive_notice_review_archive_sha256=$archive_sha
archive_notice_review_inventory_sha256=$notice_sha
archive_notice_review_inventory_entries=$notice_entries
archive_notice_review_source_basis_sha256=$NOTICE_SOURCE_BASIS_SHA256
archive_notice_review_outcome=matched
archive_notice_review_unexpected=none
archive_notice_review_attribution=executor-direct
archive_notice_review_date=2026-11-12
EOF
}

preflight_refusal_control() {
  local label=$1 root=$2 record=$3 marker=$4 wanted=$5
  PREFLIGHT_MISSING=0
  if sdk_tools_preflight "$root" "$record"; then
    echo "CONTROL fake-$label undetected (preflight passed)"
    return 1
  fi
  [ "$reason" = "$wanted" ] || {
    echo "CONTROL fake-$label wrong-reason expected=wasm.$wanted got=wasm.$reason"
    return 1
  }
  [ ! -e "$marker" ] || {
    echo "CONTROL fake-$label executed SDK compiler (marker created)"
    return 1
  }
  echo "CONTROL fake-$label refused before SDK execution (wasm.$reason)"
}

selftest_plan() {
  local scratch clean_archive clean_sha bad_sha pending_record rejected_record approved_record
  local license_record pin_record wrong_notice_record target archive digest kind output
  local notice_sha notice_entries fake_root marker
  scratch=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-wasi-plan.XXXXXX") || { fail selftest_setup; return 1; }
  SELFTEST_SCRATCH=$scratch
  trap 'rm -rf "$SELFTEST_SCRATCH"' EXIT HUP INT TERM
  clean_archive="$scratch/clean.tar.gz"
  write_synthetic_archive "$clean_archive" clean || { fail selftest_archive; return 1; }
  clean_sha=$(shasum -a 256 "$clean_archive" | awk '{ print $1 }')
  archive_check "$clean_archive" "$clean_sha" "$SDK_DISK_CEILING" "$scratch/clean.manifest" "$scratch/clean.notices" || {
    echo "FAIL-REASON: wasm.synthetic-clean-$reason"
    return 1
  }
  mkdir "$scratch/extract" || { fail selftest_extract; return 1; }
  tar -xzf "$clean_archive" -C "$scratch/extract" || { fail selftest_extract; return 1; }
  output=$(tree_inventory "$scratch/extract/$SDK_ARCHIVE_ROOT" "$SDK_DISK_CEILING" "$scratch/tree.manifest" "$scratch/tree.notices") || {
    echo "FAIL-REASON: wasm.synthetic-tree-$reason"
    return 1
  }
  cmp -s "$scratch/clean.manifest" "$scratch/tree.manifest" || { fail synthetic_manifest_mismatch; return 1; }
  cmp -s "$scratch/clean.notices" "$scratch/tree.notices" || { fail synthetic_notice_mismatch; return 1; }
  notice_sha=$(printf '%s\n' "$output" | sed -n 's/^NOTICE_INVENTORY_SHA256=//p')
  notice_entries=$(printf '%s\n' "$output" | sed -n 's/^NOTICE_INVENTORY_ENTRIES=//p')
  echo "CONTROL clean-synthetic-archive internal tool alias chains accepted; notice inventory bound ($notice_sha, entries=$notice_entries)"

  bad_sha=0000000000000000000000000000000000000000000000000000000000000000
  expect_archive_refusal digest archive_digest "$clean_archive" "$bad_sha" "$SDK_DISK_CEILING" "$scratch/digest" || return 1
  for kind in path symlink symlink-chain-escape symlink-directory-parent-escape symlink-cycle symlink-missing hardlink duplicate special missing-notice; do
    archive="$scratch/$kind.tar.gz"
    write_synthetic_archive "$archive" "$kind" || { fail selftest_archive; return 1; }
    digest=$(shasum -a 256 "$archive" | awk '{ print $1 }')
    case "$kind" in
      path) expect_archive_refusal path archive_path "$archive" "$digest" "$SDK_DISK_CEILING" "$scratch/path" || return 1 ;;
      symlink|symlink-chain-escape|symlink-directory-parent-escape) expect_archive_refusal "$kind" archive_link_escape "$archive" "$digest" "$SDK_DISK_CEILING" "$scratch/$kind" || return 1 ;;
      symlink-cycle) expect_archive_refusal symlink-cycle archive_link_cycle "$archive" "$digest" "$SDK_DISK_CEILING" "$scratch/$kind" || return 1 ;;
      symlink-missing) expect_archive_refusal symlink-missing archive_link_missing_target "$archive" "$digest" "$SDK_DISK_CEILING" "$scratch/$kind" || return 1 ;;
      hardlink|special) expect_archive_refusal "$kind" archive_link_or_special "$archive" "$digest" "$SDK_DISK_CEILING" "$scratch/$kind" || return 1 ;;
      duplicate) expect_archive_refusal duplicate archive_duplicate_member "$archive" "$digest" "$SDK_DISK_CEILING" "$scratch/$kind" || return 1 ;;
      missing-notice) expect_archive_refusal notice archive_notice "$archive" "$digest" "$SDK_DISK_CEILING" "$scratch/$kind" || return 1 ;;
    esac
  done
  archive="$scratch/missing-notice.tar.gz"
  digest=$(shasum -a 256 "$archive" | awk '{ print $1 }')
  if output=$(python3 "$ARCHIVE_HELPER" inspect "$archive" "$SDK_ARCHIVE_ROOT" "$SDK_DISK_CEILING" \
      "$scratch/empty-notice.manifest.tsv" "$scratch/empty-notice.notices.tsv" --allow-empty-notices 2>&1); then
    case "$output" in *"NOTICE_INVENTORY_ENTRIES=0"*)
      echo "CONTROL empty-notices requires explicit pin-bound opt-in (synthetic digest=$digest)" ;;
      *) echo "CONTROL empty-notices missing zero-entry receipt"; return 1 ;;
    esac
  else
    echo "CONTROL empty-notices explicit inspection failed: $output"
    return 1
  fi
  expect_archive_refusal unapproved-empty-notices archive_notice "$archive" "$digest" "$SDK_DISK_CEILING" "$scratch/unapproved-empty" || return 1

  archive="$scratch/large.tar.gz"
  write_synthetic_archive "$archive" large || { fail selftest_archive; return 1; }
  digest=$(shasum -a 256 "$archive" | awk '{ print $1 }')
  expect_archive_refusal footprint archive_footprint "$archive" "$digest" 1 "$scratch/large" || return 1

  pending_record="$scratch/pending-record.md"
  printf '%s\n' 'decision=pending' 'owner_reply=none' > "$pending_record"
  if approval_record_check "$pending_record"; then
    echo "CONTROL absent-authority undetected"
    return 1
  fi
  [ "$reason" = authority_pending ] || { echo "CONTROL absent-authority wrong reason wasm.$reason"; return 1; }
  echo "CONTROL absent-authority detected (wasm.$reason)"

  approved_record="$scratch/approved-record.md"
  write_synthetic_record "$approved_record" approved acknowledged-unselected-project-license "$SDK_SHA256" "$notice_sha" "$notice_entries" reviewed
  approval_record_check "$approved_record" && notice_receipt_check "$approved_record" "$SDK_SHA256" "$notice_sha" "$notice_entries" || {
    echo "CONTROL synthetic-approval-baseline failed (wasm.$reason)"
    return 1
  }
  echo "CONTROL synthetic-approval-baseline accepted with independent pin and notice receipt"

  pin_record="$scratch/wrong-pin-record.md"
  sed "s/^archive_sha256=$SDK_SHA256$/archive_sha256=$bad_sha/" "$approved_record" > "$pin_record"
  if approval_record_check "$pin_record"; then
    echo "CONTROL authority-pin undetected"
    return 1
  fi
  [ "$reason" = authority_scope_mismatch ] || { echo "CONTROL authority-pin wrong reason wasm.$reason"; return 1; }
  echo "CONTROL authority-pin detected (wasm.$reason)"

  license_record="$scratch/license-mismatch-record.md"
  sed 's/^license_review_ack=acknowledged-unselected-project-license$/license_review_ack=pending/' "$approved_record" > "$license_record"
  if approval_record_check "$license_record"; then
    echo "CONTROL authority-license undetected"
    return 1
  fi
  [ "$reason" = authority_scope_mismatch ] || { echo "CONTROL authority-license wrong reason wasm.$reason"; return 1; }
  echo "CONTROL authority-license detected from passing baseline (wasm.$reason)"

  wrong_notice_record="$scratch/wrong-notice-record.md"
  sed "s/^archive_notice_review_inventory_sha256=$notice_sha$/archive_notice_review_inventory_sha256=$bad_sha/" "$approved_record" > "$wrong_notice_record"
  if notice_receipt_check "$wrong_notice_record" "$SDK_SHA256" "$notice_sha" "$notice_entries"; then
    echo "CONTROL notice-receipt-mismatch undetected"
    return 1
  fi
  [ "$reason" = archive_notice_receipt_mismatch ] || { echo "CONTROL notice-receipt-mismatch wrong reason wasm.$reason"; return 1; }
  echo "CONTROL notice-receipt-mismatch detected from passing baseline (wasm.$reason)"

  target="$scratch/no-output"
  if approval_record_check "$pending_record" && mkdir -p "$target"; then
    echo "CONTROL absent-authority-output undetected"
    return 1
  fi
  [ ! -e "$target" ] || { echo "CONTROL absent-authority-output created a path"; return 1; }
  echo "CONTROL absent-authority-output detected (no output created)"

  fake_root="$scratch/fake-sdk"
  mkdir -p "$fake_root/bin" "$fake_root/share/wasi-sysroot"
  marker="$scratch/fake-compiler-ran"
  printf '#!/bin/sh\ntouch %s\necho synthetic\n' "$marker" > "$fake_root/bin/clang-real"
  printf '#!/bin/sh\ntouch %s\necho synthetic\n' "$marker" > "$fake_root/bin/lld-real"
  chmod +x "$fake_root/bin/clang-real" "$fake_root/bin/lld-real"
  ln -s clang-real "$fake_root/bin/clang"
  ln -s lld-real "$fake_root/bin/wasm-ld"
  : > "$fake_root/.superfriendo-sdk-manifest.tsv"
  : > "$fake_root/.superfriendo-sdk-archive.tar.gz"
  printf '%s\n' 'format=superfriendo-wasi-sdk-install-v1' 'archive_sha256=wrong' > "$fake_root/.superfriendo-install-provenance"
  preflight_refusal_control pending "$fake_root" "$pending_record" "$marker" authority_pending || return 1
  rejected_record="$scratch/rejected-record.md"
  printf '%s\n' 'decision=declined' 'owner_reply=synthetic control only' > "$rejected_record"
  preflight_refusal_control rejected "$fake_root" "$rejected_record" "$marker" authority_declined || return 1
  preflight_refusal_control wrong-provenance "$fake_root" "$approved_record" "$marker" provenance_mismatch || return 1
  python3 "$ROOT/scripts/tests/wasm-toolchain-transaction.py" "$ROOT" "$clean_archive" "$approved_record" || { fail transaction_control; return 1; }
  echo "SELFTEST_RESULT=PASS synthetic-only; internal aliases accepted; no real SDK download, installation, SDK tool, or target run"
  trap - EXIT HUP INT TERM
  rm -rf "$scratch"
}

install_approved() (
  local scratch tools_dir_created=0 created=0 keep=0 archive_moved=0 archive archive_bytes actual_sha
  local extract_dir sdk_root tree_output manifest_hash notice_hash notice_entries footprint_kb
  local record_hash line key compiler_path linker_path
  approval_record_check "$SDK_RECORD" || { fail "$reason"; return 1; }
  if [ -e "$SDK_DIR" ] || [ -L "$SDK_DIR" ]; then
    sdk_install_validate "$SDK_DIR" "$SDK_RECORD" || { fail "$reason"; return 1; }
    echo "INSTALL_RESULT=already-installed; verified owned package, no download or tool execution"
    return 0
  fi
  if [ -L "$ROOT/.tools" ] || { [ -e "$ROOT/.tools" ] && [ ! -d "$ROOT/.tools" ]; }; then
    fail tools_directory_unsafe; return 1
  fi
  if [ ! -e "$ROOT/.tools" ]; then
    mkdir -m 700 "$ROOT/.tools" || { fail tools_directory_create; return 1; }
    tools_dir_created=1
  fi
  scratch=$REVIEW_STAGE
  if [ -L "$scratch" ] || { [ -e "$scratch" ] && [ ! -d "$scratch" ]; }; then
    fail staging_unsafe; return 1
  fi
  record_hash=$(approval_fingerprint "$SDK_RECORD")
  if [ -d "$scratch" ]; then
    for line in 'format=superfriendo-wasi-sdk-stage-v1' "archive_sha256=$SDK_SHA256" \
      "archive_bytes=$SDK_BYTES" "approval_fingerprint=$record_hash"; do
      key=${line%%=*}
      if [ -L "$scratch/owner.tsv" ] || ! record_field_exact "$scratch/owner.tsv" "$key" "$line"; then
        fail staging_unowned; return 1
      fi
    done
  else
    mkdir -m 700 "$scratch" || { fail staging_create; return 1; }
    created=1
    printf '%s\n' 'format=superfriendo-wasi-sdk-stage-v1' "archive_sha256=$SDK_SHA256" \
      "archive_bytes=$SDK_BYTES" "approval_fingerprint=$record_hash" > "$scratch/owner.tsv" || return 1
  fi
  cleanup_install_stage() {
    # A failed finalization remains resumable without another download.
    if [ "$archive_moved" = 1 ] && [ -d "$sdk_root" ] && [ ! -e "$archive" ] &&
       [ -f "$sdk_root/.superfriendo-sdk-archive.tar.gz" ] && [ ! -L "$sdk_root/.superfriendo-sdk-archive.tar.gz" ]; then
      mv "$sdk_root/.superfriendo-sdk-archive.tar.gz" "$archive" || true
    fi
    if [ "${created:-0}" = 1 ] && [ "${keep:-0}" = 0 ]; then rm -rf "$scratch"; fi
    if [ "${tools_dir_created:-0}" = 1 ]; then rmdir "$ROOT/.tools" 2>/dev/null || true; fi
  }
  trap cleanup_install_stage EXIT HUP INT TERM
  archive="$scratch/$SDK_ARCHIVE"
  extract_dir="$scratch/extract"
  sdk_root="$extract_dir/$SDK_ARCHIVE_ROOT"
  if [ "$created" = 1 ]; then
    echo "DOWNLOAD source=$SDK_URL bytes=$SDK_BYTES (exact owner record passed)"
    curl --disable --fail --location --silent --show-error --proto '=https' --proto-redir '=https' \
      --tlsv1.2 --connect-timeout 30 --max-time 600 --max-filesize "$SDK_BYTES" \
      --output "$archive" "$SDK_URL" || { fail download; return 1; }
  fi
  [ -f "$archive" ] && [ ! -L "$archive" ] || { fail archive_missing; return 1; }
  archive_bytes=$(wc -c < "$archive" | tr -d '[:space:]')
  [ "$archive_bytes" = "$SDK_BYTES" ] || { fail archive_size; return 1; }
  actual_sha=$(shasum -a 256 "$archive" | awk '{ print $1 }')
  [ "$actual_sha" = "$SDK_SHA256" ] || { fail archive_digest; return 1; }
  archive_check "$archive" "$SDK_SHA256" "$SDK_DISK_CEILING" \
    "$scratch/archive.manifest.tsv" "$scratch/archive.notices.tsv" || { fail "$reason"; return 1; }
  if [ ! -e "$extract_dir" ] && [ ! -L "$extract_dir" ]; then
    mkdir "$extract_dir" || { fail extraction_create; return 1; }
    tar -xzf "$archive" --no-same-owner --no-same-permissions -C "$extract_dir" || { fail archive_extract; return 1; }
  elif [ -L "$extract_dir" ] || [ ! -d "$extract_dir" ]; then
    fail staging_extract_unsafe; return 1
  elif [ ! -d "$sdk_root" ] || [ -L "$sdk_root" ]; then
    fail staging_extract_incomplete; return 1
  fi
  tree_output=$(tree_inventory "$sdk_root" "$SDK_DISK_CEILING" \
    "$scratch/current.manifest.tsv" "$scratch/current.notices.tsv" 1) || { fail "$reason"; return 1; }
  cmp -s "$scratch/archive.manifest.tsv" "$scratch/current.manifest.tsv" && \
    cmp -s "$scratch/archive.notices.tsv" "$scratch/current.notices.tsv" || { fail staging_changed; return 1; }
  manifest_hash=$(printf '%s\n' "$tree_output" | sed -n 's/^MANIFEST_SHA256=//p')
  notice_hash=$(printf '%s\n' "$tree_output" | sed -n 's/^NOTICE_INVENTORY_SHA256=//p')
  notice_entries=$(printf '%s\n' "$tree_output" | sed -n 's/^NOTICE_INVENTORY_ENTRIES=//p')
  footprint_kb=$(du -sk "$scratch" | awk '{ print $1 }')
  case "$footprint_kb" in ''|*[!0-9]*) fail footprint_measure; return 1 ;; esac
  [ "$((footprint_kb * 1024))" -le "$SDK_DISK_CEILING" ] || { fail archive_footprint; return 1; }
  # Preserve a verified, owned transaction for actual notice inspection; no tool has run.
  keep=1
  if ! notice_receipt_check "$SDK_RECORD" "$SDK_SHA256" "$notice_hash" "$notice_entries"; then
    echo "INSPECTION_PENDING stage=$REVIEW_STAGE_RELATIVE inventory_sha256=$notice_hash entries=$notice_entries"
    echo "Read every actual notice in $scratch/current.notices.tsv against $NOTICE_SOURCE_BASIS; unexpected terms remain stopped."
    fail "$reason"; return 1
  fi
  compiler_path=$(python3 "$ARCHIVE_HELPER" resolve-tool "$sdk_root" "$SDK_ARCHIVE_ROOT" bin/clang) || { fail tool_type; return 1; }
  linker_path=$(python3 "$ARCHIVE_HELPER" resolve-tool "$sdk_root" "$SDK_ARCHIVE_ROOT" bin/wasm-ld) || { fail tool_type; return 1; }
  [ -d "$sdk_root/share/wasi-sysroot" ] && [ ! -L "$sdk_root/share/wasi-sysroot" ] || { fail provenance_sysroot; return 1; }
  mv "$archive" "$sdk_root/.superfriendo-sdk-archive.tar.gz" || { fail provenance_archive; return 1; }
  archive_moved=1
  cp "$scratch/current.manifest.tsv" "$sdk_root/.superfriendo-sdk-manifest.tsv" || { fail provenance_manifest; return 1; }
  printf '%s\n' 'format=superfriendo-wasi-sdk-install-v1' "archive_sha256=$SDK_SHA256" \
    "archive_bytes=$SDK_BYTES" "source_basis_sha256=$NOTICE_SOURCE_BASIS_SHA256" \
    "approval_fingerprint=$record_hash" "manifest_sha256=$manifest_hash" \
    "notice_inventory_sha256=$notice_hash" "notice_inventory_entries=$notice_entries" \
    > "$sdk_root/.superfriendo-install-provenance" || { fail provenance_write; return 1; }
  footprint_kb=$(du -sk "$scratch" | awk '{ print $1 }')
  [ "$((footprint_kb * 1024))" -le "$SDK_DISK_CEILING" ] || { fail archive_footprint; return 1; }
  sdk_install_validate "$sdk_root" "$SDK_RECORD" || { fail "$reason"; return 1; }
  mv "$sdk_root" "$SDK_DIR" || { fail install_move; return 1; }
  # Promotion follows notice reconciliation. Revalidate the moved bytes before any SDK execution.
  sdk_tools_preflight "$SDK_DIR" "$SDK_RECORD" || { fail "$reason"; return 1; }
  echo "INSTALL_RESULT=PASS path=$SDK_RELATIVE; inspected pinned tools only; no target build or replay"
  rm -rf "$scratch"
  trap - EXIT HUP INT TERM
)

case "${1:-}" in
  --plan-check) plan_check ;;
  --preflight) sdk_preflight ;;
  --validate-installed)
    if sdk_install_validate "$SDK_DIR" "$SDK_RECORD"; then
      echo 'VALIDATION_RESULT=PASS approved pinned installation; no SDK tool executed'
    else
      fail "$reason"
      exit 1
    fi
    ;;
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
    echo "usage: scripts/wasm-toolchain.sh --plan-check|--preflight|--validate-installed|--approval-check|--selftest-plan|--install-approved" >&2
    exit 2
    ;;
esac
