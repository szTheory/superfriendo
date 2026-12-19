#!/bin/bash
# scripts/lib/release-assert.sh - sourced by scripts/release.sh and the release rows (a helper, not a check).
#
# Every function returns 0 on success, 1 with `FAIL-REASON: release.<token>` on stderr when the
# artifact rule fails, and 2 with `ENV:` on stderr when a required input or host tool is absent.
# Sourcing this file has no side effect and never exits the caller.
#
# release_assert_exports ACTUAL_FILE EXPECTED_FILE PLATFORM   -> release.exports
# release_assert_export_count EXPECTED_FILE                   -> release.exports-count
# release_assert_dependencies MODULE PLATFORM                 -> release.dependencies
# release_assert_install_name MODULE                          -> release.install-name
# release_assert_glibc MODULE MAX                             -> release.glibc
# release_assert_api_version MODULE                           -> release.api-version
# release_assert_info STAGED_INFO VERSION                     -> release.info
# release_assert_assets EXPECTED_FILE                         -> release.asset-set
# release_sha256 FILE                                         -> prints the digest (portable)
#
# bash 3.2: no associative arrays, no namerefs, no mapfile, no ${x,,}.
LC_ALL=C
export LC_ALL

release_sha256() {  # FILE -> 64-hex digest on stdout
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | cut -d' ' -f1
  else
    return 2
  fi
}

release_assert_exports() {  # ACTUAL_FILE EXPECTED_FILE PLATFORM
  local actual=$1 expected=$2 platform=$3 tmp
  [ -f "$actual" ] || { echo 'ENV: release.exports actual symbol list is missing' >&2; return 2; }
  [ -f "$expected" ] || { echo 'ENV: release.exports expected symbol list is missing' >&2; return 2; }
  tmp=$(mktemp -d "${TMPDIR:-/tmp}/sf-release-exports.XXXXXX") || {
    echo 'ENV: release.exports could not create a temporary directory' >&2
    return 2
  }
  grep '^_retro_' "$expected" >"$tmp/expected" || true
  case "$platform" in
    linux-x86_64) sed 's/^_//' "$tmp/expected" | sort >"$tmp/expected.sorted" ;;
    *) sort "$tmp/expected" >"$tmp/expected.sorted" ;;
  esac
  sort "$actual" >"$tmp/actual.sorted"
  if ! diff -u "$tmp/expected.sorted" "$tmp/actual.sorted" >"$tmp/export-diff"; then
    echo 'FAIL-REASON: release.exports' >&2
    cat "$tmp/export-diff" >&2
    rm -rf "$tmp"
    return 1
  fi
  rm -rf "$tmp"
  return 0
}

release_assert_export_count() {  # EXPECTED_FILE
  local expected=$1 count
  [ -f "$expected" ] || { echo 'ENV: release.exports-count expected symbol list is missing' >&2; return 2; }
  count=$(grep -c '^_retro_' "$expected" 2>/dev/null || true)
  case "$count" in ''|*[!0-9]*) count=0 ;; esac
  if [ "$count" -ne 25 ]; then
    echo "FAIL-REASON: release.exports-count (found $count, expected 25)" >&2
    return 1
  fi
  return 0
}

release_assert_dependencies() {  # MODULE PLATFORM
  local module=$1 platform=$2 deps
  [ -s "$module" ] || { echo 'ENV: release.dependencies module is missing' >&2; return 2; }
  case "$platform" in
    macos-arm64)
      command -v otool >/dev/null 2>&1 || { echo 'ENV: release.dependencies requires otool' >&2; return 2; }
      deps=$(otool -L "$module" 2>/dev/null | sed '1d' | awk 'NF {print $1}') || {
        echo 'FAIL-REASON: release.dependencies (otool -L failed)' >&2
        return 1
      }
      if [ "$deps" != /usr/lib/libSystem.B.dylib ]; then
        echo 'FAIL-REASON: release.dependencies' >&2
        printf '%s\n' "$deps" >&2
        return 1
      fi
      if otool -l "$module" 2>/dev/null | grep -Eq 'LC_RPATH'; then
        echo 'FAIL-REASON: release.dependencies (LC_RPATH present)' >&2
        return 1
      fi
      ;;
    linux-x86_64)
      command -v readelf >/dev/null 2>&1 || { echo 'ENV: release.dependencies requires readelf' >&2; return 2; }
      deps=$(readelf -d "$module" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | sort) || {
        echo 'FAIL-REASON: release.dependencies (readelf -d failed)' >&2
        return 1
      }
      if [ "$deps" != libc.so.6 ]; then
        echo 'FAIL-REASON: release.dependencies' >&2
        printf '%s\n' "$deps" >&2
        return 1
      fi
      if readelf -d "$module" 2>/dev/null | grep -Eq '\((RPATH|RUNPATH)\)'; then
        echo 'FAIL-REASON: release.dependencies (RPATH/RUNPATH present)' >&2
        return 1
      fi
      ;;
    *)
      echo "ENV: release.dependencies does not know platform '$platform'" >&2
      return 2
      ;;
  esac
  return 0
}

release_assert_install_name() {  # MODULE
  local module=$1 install_name otool_out
  [ -s "$module" ] || { echo 'ENV: release.install-name module is missing' >&2; return 2; }
  command -v otool >/dev/null 2>&1 || { echo 'ENV: release.install-name requires otool' >&2; return 2; }
  # Capture otool's own status first: a pipeline reports the last element's status, so the old
  # `||` branch was unreachable and a failed inspection passed as an empty install name.
  otool_out=$(otool -D "$module" 2>/dev/null) || {
    echo 'FAIL-REASON: release.install-name (otool -D failed)' >&2
    return 1
  }
  install_name=$(printf '%s\n' "$otool_out" | sed '1d' | awk 'NF {print; exit}')
  # A MODULE target may carry no LC_ID_DYLIB at all (otool -D prints only the header).
  # That is a bare install name; anything containing a path separator is not.
  case "$install_name" in
    */*)
      echo 'FAIL-REASON: release.install-name' >&2
      printf '%s\n' "$install_name" >&2
      return 1
      ;;
  esac
  return 0
}

release_assert_glibc() {  # MODULE MAX (for example GLIBC_2.33 or 2.33)
  local module=$1 max=$2 found newest version_info
  [ -s "$module" ] || { echo 'ENV: release.glibc module is missing' >&2; return 2; }
  command -v readelf >/dev/null 2>&1 || { echo 'ENV: release.glibc requires readelf' >&2; return 2; }
  case "$max" in
    GLIBC_*) ;;
    *) max="GLIBC_$max" ;;
  esac
  # Capture readelf's own status before the pipeline; a pipeline reports sort's status, so the
  # old `||` branch was unreachable. A failed inspection must fail, not pass silently.
  version_info=$(readelf --version-info "$module" 2>/dev/null) || {
    echo 'FAIL-REASON: release.glibc (readelf --version-info failed)' >&2
    return 1
  }
  found=$(printf '%s\n' "$version_info" | sed -n 's/.*Name: \(GLIBC_[0-9][0-9.]*\).*/\1/p' | sort -u)
  # The released module is dynamically linked to libc, so no GLIBC_* reference means the
  # inspection did not actually read version information; treat that as a failure.
  if [ -z "$found" ]; then
    echo 'FAIL-REASON: release.glibc (no GLIBC version references found)' >&2
    return 1
  fi
  newest=$(printf '%s\n' "$found" | sort -V | tail -n 1)
  if [ "$(printf '%s\n%s\n' "$newest" "$max" | sort -V | tail -n 1)" != "$max" ]; then
    echo "FAIL-REASON: release.glibc (max $newest exceeds $max)" >&2
    return 1
  fi
  return 0
}

release_assert_api_version() {  # MODULE
  local module=$1 out
  [ -s "$module" ] || { echo 'ENV: release.api-version module is missing' >&2; return 2; }
  command -v python3 >/dev/null 2>&1 || { echo 'ENV: release.api-version requires python3' >&2; return 2; }
  out=$(python3 -I -c 'import ctypes,sys; print(ctypes.CDLL(sys.argv[1]).retro_api_version())' "$module" 2>&1) || {
    echo 'FAIL-REASON: release.api-version (module load failed)' >&2
    printf '%s\n' "$out" >&2
    return 1
  }
  if [ "$out" != 1 ]; then
    echo "FAIL-REASON: release.api-version (got '$out', expected 1)" >&2
    return 1
  fi
  return 0
}

release_assert_info() {  # STAGED_INFO VERSION
  local info=$1 version=$2 line count
  [ -s "$info" ] || { echo 'ENV: release.info staged .info is missing or empty' >&2; return 2; }
  if grep -q '@VERSION@' "$info"; then
    echo 'FAIL-REASON: release.info (@VERSION@ sentinel remains)' >&2
    return 1
  fi
  count=$(grep -c '^display_version = ' "$info" 2>/dev/null || true)
  case "$count" in ''|*[!0-9]*) count=0 ;; esac
  if [ "$count" -ne 1 ]; then
    echo "FAIL-REASON: release.info (found $count display_version lines, expected 1)" >&2
    return 1
  fi
  if ! grep -Fqx "display_version = \"$version\"" "$info"; then
    echo "FAIL-REASON: release.info (display_version is not \"$version\")" >&2
    return 1
  fi
  for line in \
    'corename = "Superfriendo"' \
    'systemid = "super_nes"' \
    'manufacturer = "Nintendo"' \
    'display_name = "Superfriendo [Preview]"' \
    'license = "Apache-2.0"' \
    'supported_extensions = "sfc|smc"'; do
    if ! grep -Fqx "$line" "$info"; then
      echo "FAIL-REASON: release.info (missing exact line: $line)" >&2
      return 1
    fi
  done
  return 0
}

release_assert_assets() {  # EXPECTED_FILE
  local expected=$1 tmp count name
  [ -f "$expected" ] || { echo 'ENV: release.asset-set expected asset list is missing' >&2; return 2; }
  tmp=$(mktemp -d "${TMPDIR:-/tmp}/sf-release-assets.XXXXXX") || {
    echo 'ENV: release.asset-set could not create a temporary directory' >&2
    return 2
  }
  grep -v -e '^#' -e '^[[:space:]]*$' "$expected" | LC_ALL=C sort >"$tmp/names"
  count=$(wc -l <"$tmp/names" | tr -d '[:space:]')
  if [ "$count" -ne 7 ]; then
    echo "FAIL-REASON: release.asset-set (found $count names, expected 7)" >&2
    cat "$tmp/names" >&2
    rm -rf "$tmp"
    return 1
  fi
  for name in \
    libsuperfriendo-linux-x86_64.so \
    libsuperfriendo-linux-x86_64.info \
    libsuperfriendo-macos-arm64.dylib \
    libsuperfriendo-macos-arm64.info \
    SHA256SUMS \
    LICENSE \
    NOTICE; do
    if ! grep -Fqx "$name" "$tmp/names"; then
      echo "FAIL-REASON: release.asset-set (missing $name)" >&2
      rm -rf "$tmp"
      return 1
    fi
  done
  if grep -Eiq '(^|[-_])(notes|readme|changelog)([._-]|$)|\.md$' "$tmp/names"; then
    echo 'FAIL-REASON: release.asset-set (notes or markdown asset present)' >&2
    cat "$tmp/names" >&2
    rm -rf "$tmp"
    return 1
  fi
  rm -rf "$tmp"
  return 0
}
