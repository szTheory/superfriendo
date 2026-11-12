#!/bin/bash
# checks/package-manifest.sh - installed package and run evidence proof (Phase 4, plan 02).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/phase04-package}
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

MODE=${1:---selftest}
[ "$MODE" = --selftest ] || { echo 'usage: package-manifest.sh --selftest' >&2; exit 2; }
fail() { echo "FAIL-REASON: package.manifest $*"; exit 1; }
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | cut -d' ' -f1
  else
    return 2
  fi
}
PACKAGE_REASON=""
PACKAGE_CONFIG_FRAGMENT=""
expected_payload() {
  case "$1" in
    1) echo bin/sha256.vectors ;;
    2) echo bin/xkq-run ;;
    3) echo include/xkq/xkq.h ;;
    4) echo "$PACKAGE_CONFIG_FRAGMENT" ;;
    5) echo lib/cmake/xkq/xkqConfig.cmake ;;
    6) echo lib/libxkq.a ;;
    7) echo share/xkq/docs/decisions/G4-first-profile.md ;;
    8) echo share/xkq/profiles/s0-ntsc-lorom.profile ;;
    9) echo share/xkq/source-identity.tsv ;;
    *) return 1 ;;
  esac
}
package_manifest_validate() {
  local prefix=$1 manifest="$1/share/xkq/package.sha256" actual expected path hash line index=0 count=0
  local before="" export_path export_count=0
  PACKAGE_REASON=""
  [ -f "$manifest" ] && [ ! -L "$manifest" ] || { PACKAGE_REASON=inventory; return 1; }
  PACKAGE_CONFIG_FRAGMENT=""
  for export_path in "$prefix"/lib/cmake/xkq/xkqConfig-*.cmake; do
    [ -f "$export_path" ] || continue
    [ ! -L "$export_path" ] || { PACKAGE_REASON=inventory; return 1; }
    path=${export_path##*/}
    case "$path" in xkqConfig-noconfig.cmake|xkqConfig-[A-Za-z0-9_-]*.cmake) ;; *) PACKAGE_REASON=inventory; return 1 ;; esac
    PACKAGE_CONFIG_FRAGMENT="lib/cmake/xkq/$path"
    export_count=$((export_count + 1))
  done
  [ "$export_count" -eq 1 ] || { PACKAGE_REASON=inventory; return 1; }
  if (cd "$prefix" && find . -type l -print | grep -q .); then PACKAGE_REASON=inventory; return 1; fi
  actual=$(cd "$prefix" && find . -type f ! -path './share/xkq/package.sha256' -print | sed 's#^\./##' | LC_ALL=C sort) || {
    PACKAGE_REASON=inventory; return 1;
  }
  expected=""
  for index in 1 2 3 4 5 6 7 8 9; do
    path=$(expected_payload "$index") || { PACKAGE_REASON=inventory; return 1; }
    expected="${expected}${path}"$'\n'
  done
  expected=$(printf '%s' "$expected" | LC_ALL=C sort) || { PACKAGE_REASON=inventory; return 1; }
  [ "$actual" = "$expected" ] || { PACKAGE_REASON=inventory; return 1; }
  index=0
  IFS= read -r line < "$manifest" || { PACKAGE_REASON=format; return 1; }
  [ "$line" = 'format=xkq-package-manifest-v1' ] || { PACKAGE_REASON=format; return 1; }
  while IFS= read -r line; do
    [ -n "$line" ] || { PACKAGE_REASON=format; return 1; }
    case "$line" in *$'\t'*) ;; *) PACKAGE_REASON=format; return 1 ;; esac
    hash=${line%%$'\t'*}
    path=${line#*$'\t'}
    [ "${#hash}" -eq 64 ] || { PACKAGE_REASON=format; return 1; }
    case "$hash" in *[!0-9a-f]*) PACKAGE_REASON=format; return 1 ;; esac
    case "$path" in
      ''|/*|../*|*/../*|*/..|./*|*/./*|*//*|*\\*|*[!A-Za-z0-9._/-]*) PACKAGE_REASON=path; return 1 ;;
    esac
    index=$((index + 1))
    expected=$(expected_payload "$index") || { PACKAGE_REASON=order; return 1; }
    [ "$path" = "$expected" ] || {
      if [ -n "$before" ] && [ "$path" = "$before" ]; then PACKAGE_REASON=duplicate
      else PACKAGE_REASON=order; fi
      return 1
    }
    before=$path
    [ -f "$prefix/$path" ] && [ ! -L "$prefix/$path" ] || { PACKAGE_REASON=inventory; return 1; }
    actual=$(sha256_of "$prefix/$path") || { PACKAGE_REASON=hash-tool; return 1; }
    [ "$hash" = "$actual" ] || { PACKAGE_REASON=digest; return 1; }
    count=$((count + 1))
  done < <(tail -n +2 "$manifest")
  [ "$count" -eq 9 ] || { PACKAGE_REASON=inventory; return 1; }
  [ -s "$prefix/share/xkq/source-identity.tsv" ] || { PACKAGE_REASON=identity; return 1; }
  grep -q '^format=xkq-source-identity-v1$' "$prefix/share/xkq/source-identity.tsv" || {
    PACKAGE_REASON=identity; return 1;
  }
  for path in source_commit source_tree_sha256 worktree build_id compiler target cmake_version \
      flags_sha256 profile_sha256 fixture_id fixture_ledger_sha256 fixture_content_sha256; do
    [ "$(awk -F= -v key="$path" '$1 == key { n++; value=substr($0, index($0, "=") + 1) } END { if (n == 1) print value }' \
      "$prefix/share/xkq/source-identity.tsv")" ] || { PACKAGE_REASON=identity; return 1; }
  done
  for path in "$ROOT" "$WORK" "$prefix" /Users/ /private/tmp/; do
    [ -n "$path" ] || continue
    if grep -qF -- "$path" "$prefix/share/xkq/source-identity.tsv"; then PACKAGE_REASON=path-leak; return 1; fi
  done
  [ "$(awk -F= '$1 == "worktree" { print $2 }' "$prefix/share/xkq/source-identity.tsv")" = dirty ] || \
    [ "$(awk -F= '$1 == "worktree" { print $2 }' "$prefix/share/xkq/source-identity.tsv")" = clean ] || {
      PACKAGE_REASON=identity; return 1;
    }
  return 0
}
control_variant() {
  local label=$1 expected_reason=$2 variant="$WORK/control-$1"
  shift 2
  rm -rf "$variant"
  cp -R "$MOVED" "$variant" || fail "could not create $label control copy"
  "$@" "$variant" || fail "could not apply $label control"
  if package_manifest_validate "$variant"; then fail "$label control was accepted"
  fi
  [ "$PACKAGE_REASON" = "$expected_reason" ] || fail "$label control failed at $PACKAGE_REASON instead of $expected_reason"
  echo "CONTROL $label rejected package.$PACKAGE_REASON"
}
append_byte() { printf 'x' >> "$1/bin/xkq-run"; }
append_library_byte() { printf 'x' >> "$1/lib/libxkq.a"; }
remove_header() { rm "$1/include/xkq/xkq.h"; }
add_extra_payload() { printf 'extra\n' > "$1/share/xkq/unexpected.txt"; }
escape_manifest_path() {
  local prefix=$1 manifest="$1/share/xkq/package.sha256" first_hash
  first_hash=$(sed -n '2s/\([0-9a-f]\{64\}\).*/\1/p' "$manifest")
  { sed -n '1p' "$manifest"; printf '%s\t../outside\n' "$first_hash"; sed -n '3,$p' "$manifest"; } > "$manifest.tmp"
  mv "$manifest.tmp" "$manifest"
}
duplicate_manifest_entry() {
  local prefix=$1 manifest="$1/share/xkq/package.sha256"
  { sed -n '1,2p' "$manifest"; sed -n '2p' "$manifest"; sed -n '4,$p' "$manifest"; } > "$manifest.tmp"
  mv "$manifest.tmp" "$manifest"
}
reorder_manifest_entries() {
  local prefix=$1 manifest="$1/share/xkq/package.sha256"
  { sed -n '1p' "$manifest"; sed -n '3p' "$manifest"; sed -n '2p' "$manifest"; sed -n '4,$p' "$manifest"; } > "$manifest.tmp"
  mv "$manifest.tmp" "$manifest"
}

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
WORK="$CHECK_OUT/package-manifest"
mkdir -p "$WORK" || exit 2
LOG="$WORK/setup.log"

# The predecessor producer supplies the original generated S0 content, recording and expectation.
PREREQ_OUT="$WORK/prerequisite"
if ! CHECK_OUT="$PREREQ_OUT" /bin/bash checks/runner-output.sh --happy-path >"$LOG" 2>&1; then
  tail -n 25 "$LOG" >&2
  echo 'ENV: package.manifest could not prepare the original installed S0 workload' >&2
  exit 2
fi
S0_DIR="$PREREQ_OUT/fixtures/s0-source/run-a"
CONTENT="$S0_DIR/diag-s0-pass.sfc"
RECORDING="$PREREQ_OUT/fixtures/s0/frame-red.xkqr"
EXPECTATION="$PREREQ_OUT/fixtures/s0/frame-red.expect"
[ -s "$CONTENT" ] && [ -s "$RECORDING" ] && [ -s "$EXPECTATION" ] || {
  echo 'ENV: package.manifest original S0 workload files are incomplete' >&2
  exit 2
}

TREE_HASH=$(/bin/bash scripts/tree-hash.sh) || exit 2
TREE_HASH=${TREE_HASH%% *}
BUILD_ID=$(printf '%s' "$TREE_HASH" | cut -c1-16)
BUILD="$WORK/build"
STAGED="$WORK/install-staged"
MOVED="$WORK/install-moved"
CMAKE_CONFIG_ARG=""
if [ -n "${XKQ_PACKAGE_TEST_CONFIG:-}" ]; then
  case "$XKQ_PACKAGE_TEST_CONFIG" in
    Release|Debug|RelWithDebInfo|MinSizeRel) CMAKE_CONFIG_ARG="-DCMAKE_BUILD_TYPE=$XKQ_PACKAGE_TEST_CONFIG" ;;
    *) echo 'ENV: package.manifest test config is not a known CMake configuration' >&2; exit 2 ;;
  esac
fi
rm -rf "$BUILD" "$STAGED" "$MOVED"
if [ -n "$CMAKE_CONFIG_ARG" ]; then
  cmake -S "$ROOT" -B "$BUILD" -DXKQ_BUILD_ID="$BUILD_ID" "$CMAKE_CONFIG_ARG" >"$WORK/configure.log" 2>&1
else
  cmake -S "$ROOT" -B "$BUILD" -DXKQ_BUILD_ID="$BUILD_ID" >"$WORK/configure.log" 2>&1
fi
if [ "$?" -ne 0 ]; then
  tail -n 25 "$WORK/configure.log" >&2
  echo 'ENV: package.manifest CMake configure failed' >&2
  exit 2
fi
if ! cmake --build "$BUILD" --target xkq-run >"$WORK/build.log" 2>&1; then
  tail -n 25 "$WORK/build.log" >&2
  echo 'ENV: package.manifest xkq-run build failed' >&2
  exit 2
fi
if ! cmake --install "$BUILD" --prefix "$STAGED" >"$WORK/install.log" 2>&1; then
  tail -n 25 "$WORK/install.log" >&2
  echo 'ENV: package.manifest install failed' >&2
  exit 2
fi
[ -d "$STAGED" ] && [ ! -e "$MOVED" ] || { echo 'ENV: package.manifest staged prefix is invalid' >&2; exit 2; }
mv "$STAGED" "$MOVED" || exit 2
[ ! -e "$STAGED" ] && [ -x "$MOVED/bin/xkq-run" ] || { echo 'ENV: package.manifest prefix did not move cleanly' >&2; exit 2; }

# Baseline the real moved installed runner before checking the new package contract.
BASELINE_OUT="$WORK/baseline-run"
rm -rf "$BASELINE_OUT"
if ! "$MOVED/bin/xkq-run" --content "$CONTENT" --recording "$RECORDING" --expect "$EXPECTATION" \
    --profile-record "$MOVED/share/xkq/profiles/s0-ntsc-lorom.profile" --output-dir "$BASELINE_OUT" \
    >"$WORK/baseline-run.log" 2>&1; then
  cat "$WORK/baseline-run.log" >&2
  echo 'ENV: package.manifest clean installed runner did not complete the original S0 replay' >&2
  exit 2
fi
[ "$(grep -c '^ASSERT-OK ' "$WORK/baseline-run.log")" -gt 0 ] || fail 'installed baseline did not report semantic assertions'
PACKAGE_MANIFEST="$MOVED/share/xkq/package.sha256"
package_manifest_validate "$MOVED" || fail "moved installed package rejected at package.$PACKAGE_REASON"
echo 'PASS actual moved payload inventory hashes and source identity'

SECOND="$WORK/install-second"
cp -R "$MOVED" "$SECOND" || exit 2
package_manifest_validate "$SECOND" || fail "identical second prefix rejected at package.$PACKAGE_REASON"
cmp -s "$PACKAGE_MANIFEST" "$SECOND/share/xkq/package.sha256" || fail 'manifest bytes changed when the same package moved to another prefix'
echo 'PASS stable manifest bytes across relocated destinations'

control_variant changed-runner digest append_byte
control_variant changed-library digest append_library_byte
control_variant missing-header inventory remove_header
control_variant extra-payload inventory add_extra_payload
control_variant escaping-path path escape_manifest_path
control_variant duplicate-entry duplicate duplicate_manifest_entry
control_variant reordered-entry order reorder_manifest_entries

if ! grep -Eq '^package_manifest_sha256=[0-9a-f]{64}$' "$BASELINE_OUT/run.manifest"; then
  fail 'real installed-runner completion record does not bind the package manifest bytes'
fi

echo 'package-manifest: complete installed package and bound run evidence passed'
