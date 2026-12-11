#!/bin/bash
# checks/libretro-contract.sh - compare the exact optional module with a public-facade oracle.
set -u
LC_ALL=C
export LC_ALL

CONTROL=0
CASE=
PREFLIGHT=
RETAIN_TESTED=0
RETAIN_DIR=
if [ "${1:-}" = --control ]; then
  [ "$#" -eq 1 ] || { echo 'usage: libretro-contract.sh [--control]' >&2; exit 2; }
  CONTROL=1
elif [ "${1:-}" = --case ]; then
  { [ "$#" -eq 2 ] || [ "$#" -eq 4 ]; } || {
    echo 'usage: libretro-contract.sh [--case lifecycle|outputs|sram [--retain-tested PRIVATE_DIR]]' >&2
    exit 2
  }
  case "$2" in
    lifecycle|outputs|sram) CASE=$2 ;;
    *) echo 'usage: libretro-contract.sh [--case lifecycle|outputs|sram [--retain-tested PRIVATE_DIR]]' >&2; exit 2 ;;
  esac
  if [ "$#" -eq 4 ]; then
    [ "$CASE" = sram ] && [ "$3" = --retain-tested ] && [ -n "$4" ] || {
      echo 'usage: libretro-contract.sh [--case lifecycle|outputs|sram [--retain-tested PRIVATE_DIR]]' >&2
      exit 2
    }
    RETAIN_TESTED=1
    RETAIN_DIR=$4
  fi
elif [ "${1:-}" = --preflight-sram ]; then
  [ "$#" -eq 1 ] || { echo 'usage: libretro-contract.sh [--preflight-sram]' >&2; exit 2; }
  PREFLIGHT=sram
elif [ "${1:-}" = --preflight-sram-control ]; then
  [ "$#" -eq 1 ] || { echo 'usage: libretro-contract.sh [--preflight-sram-control]' >&2; exit 2; }
  PREFLIGHT=sram-control
elif [ "$#" -ne 0 ]; then
  echo 'usage: libretro-contract.sh [--control] | [--case lifecycle|outputs|sram [--retain-tested PRIVATE_DIR]] | [--preflight-sram|--preflight-sram-control]' >&2
  exit 2
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
# Ambient capture values must never write files or perturb the SRAM/lifecycle/outputs cases.
unset SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565
unset SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT
unset SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE
unset SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS
validate_retention_root() {
  local path=$1 require_empty=${2:-1} resolved owner mode current_uid acl_listing
  case "$path" in
    /*) ;;
    *) echo 'ENV: libretro.contract retention directory must be an absolute canonical path' >&2; return 1 ;;
  esac
  [ -d "$path" ] && [ ! -L "$path" ] || {
    echo 'ENV: libretro.contract retention directory must be an existing nonsymlink directory' >&2
    return 1
  }
  resolved=$(cd "$path" 2>/dev/null && pwd -P) || {
    echo 'ENV: libretro.contract retention directory could not be resolved' >&2
    return 1
  }
  [ "$resolved" = "$path" ] || {
    echo 'ENV: libretro.contract retention directory path is not canonical' >&2
    return 1
  }
  [ "$resolved" != / ] || { echo 'ENV: libretro.contract retention directory cannot be a filesystem root' >&2; return 1; }
  case "$resolved/" in
    "$ROOT/"*) echo 'ENV: libretro.contract retention directory must be outside the source tree' >&2; return 1 ;;
  esac
  if [ "$require_empty" = 1 ]; then
    [ -z "$(ls -A "$resolved" 2>/dev/null)" ] || {
      echo 'ENV: libretro.contract retention directory must be empty' >&2
      return 1
    }
  fi
  owner=$(stat -f '%u' "$resolved" 2>/dev/null) || {
    echo 'ENV: libretro.contract cannot inspect retention directory owner' >&2
    return 1
  }
  mode=$(stat -f '%Lp' "$resolved" 2>/dev/null) || {
    echo 'ENV: libretro.contract cannot inspect retention directory mode' >&2
    return 1
  }
  current_uid=$(id -u) || return 1
  [ "$owner" = "$current_uid" ] || {
    echo 'ENV: libretro.contract retention directory must be owned by the invoking user' >&2
    return 1
  }
  [ "$mode" = 700 ] || {
    echo 'ENV: libretro.contract retention directory mode must be 0700' >&2
    return 1
  }
  acl_listing=$(LC_ALL=C ls -lde "$resolved" 2>/dev/null) || {
    echo 'ENV: libretro.contract cannot inspect retention directory ACL' >&2
    return 1
  }
  if printf '%s\n' "$acl_listing" | LC_ALL=C awk 'NR > 1 && /^[[:space:]]*[0-9]+:/ { found = 1 } END { exit !found }'; then
    echo 'ENV: libretro.contract retention directory must not have an extended ACL' >&2
    return 1
  fi
}

if [ "$RETAIN_TESTED" = 1 ]; then
  command -v stat >/dev/null 2>&1 || { echo 'ENV: libretro.contract retention requires stat' >&2; exit 2; }
  validate_retention_root "$RETAIN_DIR" || exit 2
fi

RETAIN_SOURCE_REVISION=
RETAIN_SOURCE_BASELINE=e66d9ca4ebf95808e2e89a3fad45c90f599243c6
verify_retention_provenance() {
  local current_revision dirty_paths ignored_paths ignored_build_inputs
  local source_paths=(CMakeLists.txt cmake c include libretro profiles)
  git cat-file -e "$RETAIN_SOURCE_BASELINE^{commit}" 2>/dev/null || {
    echo 'FAIL-REASON: libretro.contract-retention-baseline-missing' >&2
    return 1
  }
  if ! git diff --quiet "$RETAIN_SOURCE_BASELINE" HEAD -- "${source_paths[@]}"; then
    echo 'FAIL-REASON: libretro.contract-retention-source-closure-changed' >&2
    return 1
  fi
  dirty_paths=$(git status --porcelain --untracked-files=all -- "${source_paths[@]}") || {
    echo 'FAIL-REASON: libretro.contract-retention-source-status' >&2
    return 1
  }
  [ -z "$dirty_paths" ] || {
    echo 'FAIL-REASON: libretro.contract-retention-source-dirty' >&2
    return 1
  }
  ignored_paths=$(git ls-files --others --ignored --exclude-standard -- "${source_paths[@]}") || {
    echo 'FAIL-REASON: libretro.contract-retention-source-inventory' >&2
    return 1
  }
  ignored_build_inputs=$(printf '%s\n' "$ignored_paths" | grep -Ev '(^|/)\.DS_Store$' || true)
  [ -z "$ignored_build_inputs" ] || {
    echo 'FAIL-REASON: libretro.contract-retention-ignored-source-input' >&2
    return 1
  }
  current_revision=$(git rev-parse --verify HEAD) || {
    echo 'FAIL-REASON: libretro.contract-retention-source-revision' >&2
    return 1
  }
  RETAIN_SOURCE_REVISION=$current_revision
}
if [ "$RETAIN_TESTED" = 1 ]; then
  verify_retention_provenance || exit 2
fi

for command_name in cmake clang lipo nm otool awk grep sed sort diff mktemp shasum; do
  command -v "$command_name" >/dev/null 2>&1 || {
    echo "ENV: libretro.contract requires '$command_name'" >&2
    exit 2
  }
done
[ -f "$ROOT/libretro/third_party/libretro.h" ] &&
[ -f "$ROOT/libretro/third_party/README.md" ] &&
[ -f "$ROOT/libretro/superfriendo_libretro.c" ] &&
[ -f "$ROOT/libretro/tests/mock_frontend.c" ] &&
[ -f "$ROOT/scripts/lib/ensure-s0-fixtures.sh" ] || {
  echo 'ENV: libretro.contract required source inputs are missing' >&2
  exit 2
}

TASK_OWNED_WORK=1
TASK_STAGING=
TASK_STAGING_INODE=
OUTPUT_CAPTURE_ACTIVE=0
if [ -n "${CHECK_OUT:-}" ]; then
  mkdir -p "$CHECK_OUT" || { echo 'ENV: libretro.contract could not create CHECK_OUT' >&2; exit 2; }
  CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || { echo 'ENV: libretro.contract could not resolve CHECK_OUT' >&2; exit 2; }
  case "$CHECK_OUT" in
    /|"$ROOT") echo 'ENV: libretro.contract CHECK_OUT cannot be a filesystem root or the source root' >&2; exit 2 ;;
  esac
  case "$ROOT/" in
    "$CHECK_OUT/"*) echo 'ENV: libretro.contract CHECK_OUT cannot contain the source tree' >&2; exit 2 ;;
  esac
  WORK=$(mktemp -d "$CHECK_OUT/libretro-contract.XXXXXX") || {
    echo 'ENV: libretro.contract could not create task-owned CHECK_OUT directory' >&2
    exit 2
  }
else
  TEMP_BASE=${TMPDIR:-/tmp}
  [ -d "$TEMP_BASE" ] || { echo 'ENV: libretro.contract temporary base is unavailable' >&2; exit 2; }
  WORK=$(mktemp -d "$TEMP_BASE/superfriendo-libretro-contract.XXXXXX") || {
    echo 'ENV: libretro.contract could not create task-owned temporary directory' >&2
    exit 2
  }
fi

cleanup() {
  status=$?
  trap - EXIT
  if [ "${OUTPUT_CAPTURE_ACTIVE:-0}" = 1 ]; then
    exec 1>&3 2>&4
    OUTPUT_CAPTURE_ACTIVE=0
  fi
  if [ -n "${TASK_STAGING:-}" ] && [ -e "$TASK_STAGING" ]; then
    staging_owner=$(stat -f '%u' "$TASK_STAGING" 2>/dev/null || true)
    staging_mode=$(stat -f '%Lp' "$TASK_STAGING" 2>/dev/null || true)
    staging_inode=$(stat -f '%i' "$TASK_STAGING" 2>/dev/null || true)
    if validate_retention_root "$RETAIN_DIR" 0 >/dev/null 2>&1 &&
       [ "$TASK_STAGING" = "$RETAIN_DIR/.candidate-staging.$$" ] &&
       [ -d "$TASK_STAGING" ] && [ ! -L "$TASK_STAGING" ] &&
       [ "$staging_owner" = "$(id -u)" ] && [ "$staging_mode" = 700 ] &&
       [ -n "$TASK_STAGING_INODE" ] && [ "$staging_inode" = "$TASK_STAGING_INODE" ]; then
      rm -rf "$TASK_STAGING" || status=2
    else
      echo 'CLEANUP-ERROR: retained candidate staging custody changed; staging preserved' >&2
      status=2
    fi
  fi
  if [ "${TASK_OWNED_WORK:-0}" = 1 ] && [ -n "${WORK:-}" ] && [ -d "$WORK" ]; then
    rm -rf "$WORK" || status=2
  fi
  if [ -n "${TASK_STAGING:-}" ] && [ -e "$TASK_STAGING" ]; then
    echo 'CLEANUP-ERROR: retained candidate staging directory remains' >&2
    status=2
  elif [ -n "${WORK:-}" ] && [ -e "$WORK" ]; then
    echo 'CLEANUP-ERROR: task-owned libretro contract directory remains' >&2
    status=2
  elif [ "${RETAIN_TESTED:-0}" = 1 ]; then
    if [ "$status" -eq 0 ]; then
      echo 'CLEANUP: task-owned libretro contract directory removed'
    else
      echo 'FAIL: retained SRAM contract failed; unpublished staging and private diagnostics were cleaned' >&2
    fi
  else
    echo 'CLEANUP: task-owned libretro contract directory removed'
  fi
  exit "$status"
}
trap cleanup EXIT
WORK=$(cd "$WORK" && pwd -P) || { echo 'ENV: libretro.contract could not canonicalize task-owned directory' >&2; exit 2; }
if [ "$RETAIN_TESTED" = 1 ]; then
  chmod 700 "$WORK" || { echo 'ENV: libretro.contract could not secure task-owned retention diagnostics' >&2; exit 2; }
  exec 3>&1 4>&2
  exec >"$WORK/contract-output.log" 2>&1 || { echo 'ENV: libretro.contract could not secure private contract output' >&2; exit 2; }
  OUTPUT_CAPTURE_ACTIVE=1
fi
TMPDIR="$WORK"
export TMPDIR

# Cheap source and fixture identity preparation precedes package builds.
. "$ROOT/scripts/lib/ensure-s0-fixtures.sh"
FIXTURE_ROOT="$WORK/fixture-scratch"
if ! ensure_s0_fixtures "$FIXTURE_ROOT" "$ROOT"; then
  echo 'FAIL-REASON: libretro.contract-fixture-generation' >&2
  exit 1
fi
CONTENT="$FIXTURE_ROOT/fixtures/s0-source/run-a/diag-s0-pass.sfc"
[ -s "$CONTENT" ] || { echo 'FAIL-REASON: libretro.contract-pass-fixture-missing' >&2; exit 1; }
CONTENT_SHA=$(shasum -a 256 "$CONTENT" | awk '{print $1}') || exit 2
CONTENT_SIZE=$(wc -c < "$CONTENT" | tr -d '[:space:]')
if ! ensure_cart_fixtures "$FIXTURE_ROOT" "$ROOT"; then
  echo 'FAIL-REASON: libretro.contract-sram-fixture-generation' >&2
  exit 1
fi
SRAM_FIXTURE_DIR="$FIXTURE_ROOT/fixtures/cart-source/run-a"
SRAM_PASS="$SRAM_FIXTURE_DIR/diag-sram-pass.sfc"
SRAM_FAIL="$SRAM_FIXTURE_DIR/diag-sram-fail.sfc"
SRAM_CASES="$WORK/sram-cases.tsv"
printf '%s\n' blank_guest_write reset_span admission_refusals available_memory active_load_refused \
  host_capture fresh_restore reset_guest session_isolation fail_twin wrong_size \
  facade_view_contract reset_allocation_refused \
  >"$SRAM_CASES" || exit 2

preflight_sram_cases() {
  local case_source=$1 case_manifest=$2 case_name count total=0 declarations
  [ -f "$case_source" ] && [ -f "$case_manifest" ] || {
    echo 'FAIL-REASON: libretro.contract-sram-case-input-missing' >&2
    return 1
  }
  while IFS= read -r case_name; do
    [ -n "$case_name" ] || continue
    count=$(grep -Fxc "SUPERFRIENDO_SRAM_CASE($case_name);" "$case_source" || true)
    if [ "$count" != 1 ]; then
      echo "FAIL-REASON: libretro.contract-sram-case-inventory case=$case_name declarations=$count" >&2
      return 1
    fi
    total=$((total + 1))
  done <"$case_manifest"
  [ "$total" -eq 13 ] || {
    echo "FAIL-REASON: libretro.contract-sram-case-manifest count=$total" >&2
    return 1
  }
  declarations=$(grep -Ec '^SUPERFRIENDO_SRAM_CASE\([^()]+\);$' "$case_source" || true)
  [ "$declarations" -eq 13 ] || {
    echo "FAIL-REASON: libretro.contract-sram-case-declarations count=$declarations" >&2
    return 1
  }
  echo "SRAM-CASE-PREFLIGHT: declarations=$total unique=pass"
}

preflight_sram_fixtures() {
  local ledger=$1 fixture_dir=$2 spec=$3 generator=$4 fixture_id image_name row fields
  local row_id path bytes sha kind origin storage source source_rev build_cmd toolchain license redistribution approval source_hash build_hash
  local actual size spec_sha generator_sha
  [ -f "$ledger" ] && [ -f "$spec" ] && [ -f "$generator" ] || {
    echo 'FAIL-REASON: libretro.contract-sram-identity-input-missing' >&2
    return 1
  }
  spec_sha=$(ledger_sha256 "$spec") || return 1
  generator_sha=$(ledger_sha256 "$generator") || return 1
  for fixture_id in cart-sram-pass cart-sram-fail; do
    if [ "$fixture_id" = cart-sram-pass ]; then image_name=diag-sram-pass.sfc; else image_name=diag-sram-fail.sfc; fi
    fields=$(awk -F '\t' -v id="$fixture_id" '$1 == id { count++; row=$0; columns=NF } END { if (count != 1 || columns != 16) exit 1; print row }' "$ledger") || {
      echo "FAIL-REASON: libretro.contract-sram-ledger-unique id=$fixture_id" >&2
      return 1
    }
    IFS=$'\t' read -r row_id path bytes sha kind origin storage source source_rev build_cmd toolchain license redistribution approval source_hash build_hash <<EOF_ROW
$fields
EOF_ROW
    if [ "$row_id" != "$fixture_id" ] || [ "$path" != "generated:$image_name" ] || [ "$bytes" != 32768 ] ||
       [ "$kind" != fixture ] || [ "$origin" != original ] || [ "$storage" != generated-build-only ] ||
       [ "$source" != fixtures/s0/diag-cart.spec ] || [ "$source_rev" != - ] ||
       [ "$build_cmd" != scripts/gen-cart.sh ] || [ "$toolchain" != apple-clang-2100.1.1.101 ] ||
       [ "$license" != Apache-2.0 ] || [ "$redistribution" != repo-internal ] ||
       [ "$approval" != n-a-original ] || [ "$source_hash" != "$spec_sha" ] ||
       [ "$build_hash" != "$generator_sha" ]; then
      echo "FAIL-REASON: libretro.contract-sram-ledger-identity id=$fixture_id" >&2
      return 1
    fi
    [ -s "$fixture_dir/$image_name" ] || {
      echo "FAIL-REASON: libretro.contract-sram-image-missing id=$fixture_id" >&2
      return 1
    }
    size=$(wc -c <"$fixture_dir/$image_name" | tr -d '[:space:]')
    actual=$(ledger_sha256 "$fixture_dir/$image_name") || return 1
    if [ "$size" != "$bytes" ] || [ "$actual" != "$sha" ]; then
      echo "FAIL-REASON: libretro.contract-sram-image-identity id=$fixture_id" >&2
      return 1
    fi
    printf 'SRAM-FIXTURE-IDENTITY: id=%s bytes=%s sha256=%s source=%s source_sha256=%s generator=%s generator_sha256=%s\n' \
      "$fixture_id" "$bytes" "$sha" "$source" "$source_hash" "$build_cmd" "$build_hash"
  done
}

if ! preflight_sram_fixtures "$ROOT/fixtures/LEDGER.tsv" "$SRAM_FIXTURE_DIR" \
    "$ROOT/fixtures/s0/diag-cart.spec" "$ROOT/scripts/gen-cart.sh"; then
  exit 1
fi
if ! preflight_sram_cases "$ROOT/libretro/tests/mock_frontend.c" "$SRAM_CASES"; then
  exit 1
fi
if [ "$PREFLIGHT" = sram ]; then
  echo 'SRAM-PREFLIGHT: fixture-identity=pass case-declarations=pass package-preparation=not-entered'
  exit 0
fi
if [ "$PREFLIGHT" = sram-control ]; then
  CONTROL_CASE_SOURCE="$WORK/sram-missing-case.c"
  CONTROL_CASE_MANIFEST="$WORK/sram-case-control.tsv"
  CONTROL_LEDGER="$WORK/sram-ledger-control.tsv"
  sed '/^SUPERFRIENDO_SRAM_CASE(active_load_refused);$/d' "$ROOT/libretro/tests/mock_frontend.c" \
    >"$CONTROL_CASE_SOURCE" || exit 2
  cp "$SRAM_CASES" "$CONTROL_CASE_MANIFEST" || exit 2
  if reason=$(preflight_sram_cases "$CONTROL_CASE_SOURCE" "$CONTROL_CASE_MANIFEST" 2>&1); then
    echo 'FAIL-REASON: libretro.contract-sram-control-missing-case-not-detected' >&2
    exit 1
  fi
  case "$reason" in
    *'FAIL-REASON: libretro.contract-sram-case-inventory case=active_load_refused declarations=0'*)
      echo 'CONTROL: missing-required-case=detected case=active_load_refused' ;;
    *) printf '%s\n' "$reason" >&2; echo 'FAIL-REASON: libretro.contract-sram-control-missing-case-wrong-reason' >&2; exit 1 ;;
  esac
  awk -F '\t' -v OFS='\t' '$1 == "cart-sram-pass" { $4="0000000000000000000000000000000000000000000000000000000000000000" } { print }' \
    "$ROOT/fixtures/LEDGER.tsv" >"$CONTROL_LEDGER" || exit 2
  if reason=$(preflight_sram_fixtures "$CONTROL_LEDGER" "$SRAM_FIXTURE_DIR" \
      "$ROOT/fixtures/s0/diag-cart.spec" "$ROOT/scripts/gen-cart.sh" 2>&1); then
    echo 'FAIL-REASON: libretro.contract-sram-control-wrong-identity-not-detected' >&2
    exit 1
  fi
  case "$reason" in
    *'FAIL-REASON: libretro.contract-sram-image-identity id=cart-sram-pass'*)
      echo 'CONTROL: wrong-fixture-identity=detected id=cart-sram-pass' ;;
    *) printf '%s\n' "$reason" >&2; echo 'FAIL-REASON: libretro.contract-sram-control-identity-wrong-reason' >&2; exit 1 ;;
  esac
  CONTROL_RETAIN_DIR="$WORK/retention-not-empty"
  mkdir -m 700 "$CONTROL_RETAIN_DIR" || exit 2
  printf '%s\n' 'synthetic-retention-guard' >"$CONTROL_RETAIN_DIR/marker" || exit 2
  control_status=0
  if reason=$(/bin/bash "$ROOT/checks/libretro-contract.sh" --case sram --retain-tested "$CONTROL_RETAIN_DIR" 2>&1); then
    echo 'FAIL-REASON: libretro.contract-sram-control-retention-path-accepted' >&2
    exit 1
  else
    control_status=$?
  fi
  if [ "$control_status" -ne 2 ] ||
     ! printf '%s\n' "$reason" | grep -Fq 'ENV: libretro.contract retention directory must be empty' ||
     printf '%s\n' "$reason" | grep -Fq 'preparing the normal relocated package' ||
     [ "$(ls -A "$CONTROL_RETAIN_DIR")" != marker ]; then
    printf '%s\n' "$reason" >&2
    echo 'FAIL-REASON: libretro.contract-sram-control-retention-path-wrong-reason' >&2
    exit 1
  fi
  echo 'CONTROL: nonempty-retention-path=refused before package preparation and writes'
  CONTROL_RETAIN_ACL_DIR="$WORK/retention-extended-acl"
  mkdir -m 700 "$CONTROL_RETAIN_ACL_DIR" || exit 2
  chmod +a 'everyone allow list,search' "$CONTROL_RETAIN_ACL_DIR" || {
    echo 'FAIL-REASON: libretro.contract-sram-control-retention-acl-setup' >&2
    exit 2
  }
  [ "$(stat -f '%Lp' "$CONTROL_RETAIN_ACL_DIR")" = 700 ] || {
    echo 'FAIL-REASON: libretro.contract-sram-control-retention-acl-mode' >&2
    exit 2
  }
  control_status=0
  if reason=$(/bin/bash "$ROOT/checks/libretro-contract.sh" --case sram --retain-tested "$CONTROL_RETAIN_ACL_DIR" 2>&1); then
    echo 'FAIL-REASON: libretro.contract-sram-control-retention-acl-accepted' >&2
    exit 1
  else
    control_status=$?
  fi
  if [ "$control_status" -ne 2 ] ||
     ! printf '%s\n' "$reason" | grep -Fq 'ENV: libretro.contract retention directory must not have an extended ACL' ||
     printf '%s\n' "$reason" | grep -Fq 'preparing the normal relocated package' ||
     [ -n "$(ls -A "$CONTROL_RETAIN_ACL_DIR")" ]; then
    printf '%s\n' "$reason" >&2
    echo 'FAIL-REASON: libretro.contract-sram-control-retention-acl-wrong-reason' >&2
    exit 1
  fi
  echo 'CONTROL: extended-ACL retention path refused before package preparation and writes'
  chmod -N "$CONTROL_RETAIN_ACL_DIR" || exit 2
  rmdir "$CONTROL_RETAIN_ACL_DIR" || exit 2
  [ ! -e "$WORK/prepared" ] || { echo 'FAIL-REASON: libretro.contract-sram-control-package-preparation-entered' >&2; exit 1; }
  echo 'SRAM-PREFLIGHT-CONTROL: missing-case=detected wrong-identity=detected nonempty-retention=refused acl-retention=refused package-preparation=not-entered'
  exit 0
fi

publish_retained_candidate() {
  local module_sha_after module_size_after manifest_sha_after staged_module_sha staged_module_size
  local staged_manifest_sha fixture_pass_sha fixture_fail_sha fixture_pass_size fixture_fail_size
  verify_retention_provenance || return 1
  validate_retention_root "$RETAIN_DIR" || return 1
  module_sha_after=$(shasum -a 256 "$MODULE" | awk '{print $1}') || return 1
  module_size_after=$(wc -c <"$MODULE" | tr -d '[:space:]') || return 1
  if [ "$module_sha_after" != "$MODULE_SHA" ] || [ "$module_size_after" != "$MODULE_SIZE" ]; then
    echo 'FAIL-REASON: libretro.contract-retention-module-changed-before-copy' >&2
    return 1
  fi
  manifest_sha_after=$(shasum -a 256 "$MANIFEST" | awk '{print $1}') || return 1
  if [ "$manifest_sha_after" != "$PACKAGE_MANIFEST_SHA" ]; then
    echo 'FAIL-REASON: libretro.contract-retention-manifest-changed-before-copy' >&2
    return 1
  fi
  fixture_pass_sha=$(shasum -a 256 "$SRAM_PASS" | awk '{print $1}') || return 1
  fixture_fail_sha=$(shasum -a 256 "$SRAM_FAIL" | awk '{print $1}') || return 1
  fixture_pass_size=$(wc -c <"$SRAM_PASS" | tr -d '[:space:]') || return 1
  fixture_fail_size=$(wc -c <"$SRAM_FAIL" | tr -d '[:space:]') || return 1
  [ "$fixture_pass_size" = 32768 ] && [ "$fixture_fail_size" = 32768 ] || {
    echo 'FAIL-REASON: libretro.contract-retention-fixture-size-changed' >&2
    return 1
  }
  TASK_STAGING="$RETAIN_DIR/.candidate-staging.$$"
  [ ! -e "$TASK_STAGING" ] || {
    echo 'FAIL-REASON: libretro.contract-retention-staging-exists' >&2
    TASK_STAGING=
    return 1
  }
  mkdir -m 700 "$TASK_STAGING" || {
    echo 'FAIL-REASON: libretro.contract-retention-staging-create' >&2
    TASK_STAGING=
    return 1
  }
  TASK_STAGING_INODE=$(stat -f '%i' "$TASK_STAGING") || return 1
  cp -p "$MODULE" "$TASK_STAGING/superfriendo_libretro.dylib" || return 1
  cp -R "$PREFIX" "$TASK_STAGING/moved-prefix" || return 1
  staged_module_sha=$(shasum -a 256 "$TASK_STAGING/superfriendo_libretro.dylib" | awk '{print $1}') || return 1
  staged_module_size=$(wc -c <"$TASK_STAGING/superfriendo_libretro.dylib" | tr -d '[:space:]') || return 1
  staged_manifest_sha=$(shasum -a 256 "$TASK_STAGING/moved-prefix/share/superfriendo/package.sha256" | awk '{print $1}') || return 1
  if [ "$staged_module_sha" != "$MODULE_SHA" ] || [ "$staged_module_size" != "$MODULE_SIZE" ] ||
     [ "$staged_manifest_sha" != "$PACKAGE_MANIFEST_SHA" ]; then
    echo 'FAIL-REASON: libretro.contract-retention-staged-identity' >&2
    return 1
  fi
  {
    printf 'format\t%s\n' 'superfriendo-retained-sram-candidate-v1'
    printf 'contract\t%s\n' 'checks/libretro-contract.sh --case sram'
    printf 'contract_result\t%s\n' PASS
    printf 'sram_contract_case_count\t%s\n' "$expected_index"
    printf 'module_size\t%s\n' "$MODULE_SIZE"
    printf 'module_sha256\t%s\n' "$MODULE_SHA"
    printf 'package_manifest_sha256\t%s\n' "$PACKAGE_MANIFEST_SHA"
    printf 'source_revision\t%s\n' "$RETAIN_SOURCE_REVISION"
    printf 'phase19_verified_revision\t%s\n' "$RETAIN_SOURCE_BASELINE"
    printf 'source_closure\t%s\n' 'CMakeLists.txt,cmake,c,include,libretro,profiles'
    printf 'source_closure_result\t%s\n' 'clean-and-matches-phase19'
    printf 'fixture_cart_sram_pass_size\t%s\n' "$fixture_pass_size"
    printf 'fixture_cart_sram_pass_sha256\t%s\n' "$fixture_pass_sha"
    printf 'fixture_cart_sram_fail_size\t%s\n' "$fixture_fail_size"
    printf 'fixture_cart_sram_fail_sha256\t%s\n' "$fixture_fail_sha"
  } >"$TASK_STAGING/identity.tsv" || return 1
  chmod 600 "$TASK_STAGING/identity.tsv" || return 1
  [ -s "$TASK_STAGING/superfriendo_libretro.dylib" ] &&
    [ -f "$TASK_STAGING/moved-prefix/lib/libsuperfriendo.a" ] &&
    [ -f "$TASK_STAGING/moved-prefix/lib/cmake/superfriendo/superfriendoConfig.cmake" ] &&
    [ -s "$TASK_STAGING/identity.tsv" ] || {
      echo 'FAIL-REASON: libretro.contract-retention-staged-package-incomplete' >&2
      return 1
    }
  [ ! -e "$RETAIN_DIR/candidate" ] || {
    echo 'FAIL-REASON: libretro.contract-retention-destination-appeared' >&2
    return 1
  }
  mv -n "$TASK_STAGING" "$RETAIN_DIR/candidate" || {
    echo 'FAIL-REASON: libretro.contract-retention-publish' >&2
    return 1
  }
  [ ! -e "$TASK_STAGING" ] || {
    echo 'FAIL-REASON: libretro.contract-retention-publish-destination-exists' >&2
    return 1
  }
  TASK_STAGING=
  TASK_STAGING_INODE=
  echo 'RETAINED: tested SRAM candidate and relocated package atomically published'
}

PREPARED="$WORK/prepared"
mkdir "$PREPARED" || { echo 'ENV: libretro.contract could not create package preparation directory' >&2; exit 2; }

echo 'libretro-contract: preparing the normal relocated package and exact optional module'
if ! CHECK_OUT="$WORK" /bin/bash "$ROOT/checks/libretro-link.sh" --prepare "$PREPARED"; then
  echo 'FAIL-REASON: libretro.contract-package-preparation' >&2
  exit 1
fi
PREFIX="$PREPARED/moved-prefix"
MODULE="$PREPARED/module-build/superfriendo_libretro.dylib"
FAULT_MODULE="$PREPARED/module-build/superfriendo_libretro_fault.dylib"
MOCK="$PREPARED/module-build/superfriendo_libretro_mock"
RUNNER="$PREFIX/bin/superfriendo-run"
PROFILE="$PREFIX/share/superfriendo/profiles/s0-ntsc-lorom.profile"
MANIFEST="$PREFIX/share/superfriendo/package.sha256"
for prepared_file in "$MODULE" "$FAULT_MODULE" "$MOCK" "$RUNNER" "$PROFILE" "$MANIFEST"; do
  [ -f "$prepared_file" ] || { echo 'FAIL-REASON: libretro.contract-prepared-input-missing' >&2; exit 1; }
done
MODULE_SHA=$(shasum -a 256 "$MODULE" | awk '{print $1}') || exit 2
MODULE_SIZE=$(wc -c <"$MODULE" | tr -d '[:space:]') || exit 2
PACKAGE_MANIFEST_SHA=$(shasum -a 256 "$MANIFEST" | awk '{print $1}') || exit 2
printf 'ARTIFACT-IDENTITY: module_sha256=%s package_manifest_sha256=%s fixture_sha256=%s fixture_bytes=%s header_revision=%s header_sha256=%s\n' \
  "$MODULE_SHA" "$PACKAGE_MANIFEST_SHA" "$CONTENT_SHA" "$CONTENT_SIZE" \
  'ae22debd425c33fe355ac2e51d9a140d7e8b3fa6' '469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da'

if [ "$CASE" != sram ]; then
RECORDING="$WORK/pass.xkqr"
EXPECTATION="$WORK/pass.expect"
HEADLESS="$WORK/headless-output"
MOCK_OUTPUT="$WORK/mock-output"
mkdir "$MOCK_OUTPUT" || { echo 'ENV: libretro.contract output setup failed' >&2; exit 2; }
printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=500000\n---\nat=0 port=0 state=0a52\n' \
  "$CONTENT_SHA" "$CONTENT_SIZE" >"$RECORDING" || exit 2
printf '%s\n' \
  'assert report-version guest.report.version == 1' \
  'assert guest-verdict guest.report.verdict == 0x600d' \
  'assert guest-failures guest.report.failure_bits == 0' \
  'assert dma-completion guest.report.ppu_tile_result == 1' \
  'assert guest-manual guest.report.manual_input == 0x0a52' \
  'assert guest-auto guest.report.auto_input == 0x0a52' \
  'assert input-events progress.events_applied == 1' \
  'assert guest-event-order guest.report.event_flags == 2' \
  'assert guest-nmi-count guest.report.nmi_count == 1' \
  'assert guest-irq-count guest.report.irq_count == 1' \
  'assert frame-count progress.frames == 2' \
  'assert video-count video.frames == 2' \
  'assert frame0-width video.f0.w == 256' \
  'assert frame0-height video.f0.h == 224' \
  'assert frame1-width video.f1.w == 256' \
  'assert frame1-height video.f1.h == 224' \
  'assert cumulative-progress-audio progress.audio_samples_total == 744' \
  'assert cumulative-audio-chunks audio.samples_total == 744' \
  'assert ppu-green video.f0.px(0,0) == 0x03e0' \
  'assert pass-p video.f1.px(3,0) == 0x03e0' \
  'assert pass-a video.f1.px(9,1) == 0x03e0' \
  'assert pass-s video.f1.px(18,0) == 0x03e0' \
  'assert cpu-oracle video.f1.px(33,0) == 0x03e0' \
  'assert pass-background video.f1.px(7,0) == 0' >"$EXPECTATION" || exit 2

echo 'libretro-contract: running the moved installed headless consumer'
if HEADLESS_RESULT=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" \
    --recording "$RECORDING" --expect "$EXPECTATION" --profile-record "$PROFILE" \
    --package-manifest "$MANIFEST" --output-dir "$HEADLESS" 2>&1); then
  printf '%s\n' "$HEADLESS_RESULT"
else
  printf '%s\n' "$HEADLESS_RESULT" >&2
  echo 'FAIL-REASON: libretro.contract-headless-run' >&2
  exit 1
fi
ASSERTION_COUNT=$(printf '%s\n' "$HEADLESS_RESULT" | grep -c '^ASSERT-OK ' || true)
EXPECTED_COUNT=$(grep -c '^assert ' "$EXPECTATION")
[ "$ASSERTION_COUNT" -eq "$EXPECTED_COUNT" ] || { echo 'FAIL-REASON: libretro.contract-headless-assertions' >&2; exit 1; }
if ! printf '%s\n' "$HEADLESS_RESULT" | grep -Fqx 'video.frame.0 width=256 height=224 stride=512 format=1 field=0 region=1 time_consumed=98801 bytes=114688' ||
   ! printf '%s\n' "$HEADLESS_RESULT" | grep -Fqx 'video.frame.1 width=256 height=224 stride=512 format=1 field=0 region=1 time_consumed=357368 bytes=114688' ||
   ! printf '%s\n' "$HEADLESS_RESULT" | grep -Fqx 'audio.frame.0 observed=147 expected=147 observed_cumulative=147 expected_cumulative=147 interval_clocks=98801 boundary_clock=98801 progress_ticks=98816 progress_samples=147 after_boundary_samples=0 overshoot_clocks=15' ||
   ! printf '%s\n' "$HEADLESS_RESULT" | grep -Fqx 'audio.frame.1 observed=532 expected=532 observed_cumulative=679 expected_cumulative=679 interval_clocks=357368 boundary_clock=456169 progress_ticks=456184 progress_samples=679 after_boundary_samples=0 overshoot_clocks=15' ||
   ! printf '%s\n' "$HEADLESS_RESULT" | grep -Fqx 'audio.bytes_total=2976'; then
  echo 'FAIL-REASON: libretro.contract-headless-boundary-metadata' >&2
  exit 1
fi
[ -s "$HEADLESS/streams.tsv" ] && [ -s "$HEADLESS/video.raw" ] && [ -s "$HEADLESS/audio.s16le" ] || {
  echo 'FAIL-REASON: libretro.contract-headless-stream-files' >&2
  exit 1
}
echo 'HEADLESS-EVIDENCE: guest PASS, two frame intervals, two raw frames, 744 audio samples'

echo 'libretro-contract: loading the exact module and comparing public-facade video/audio oracles'
if MOCK_RESULT=$("$MOCK" "$MODULE" "$CONTENT" "$HEADLESS" "$MOCK_OUTPUT" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.contract-mock-positive' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'PASS: exact module matched the public facade and moved headless output' || {
  echo 'FAIL-REASON: libretro.contract-mock-pass-marker' >&2
  exit 1
}
MOCK_VIDEO_BYTES=$(wc -c <"$MOCK_OUTPUT/mock-video.xrgb" | tr -d '[:space:]')
MOCK_AUDIO_BYTES=$(wc -c <"$MOCK_OUTPUT/mock-audio.s16le" | tr -d '[:space:]')
[ "$MOCK_VIDEO_BYTES" = 458752 ] && [ "$MOCK_AUDIO_BYTES" = 2716 ] || {
  echo 'FAIL-REASON: libretro.contract-captured-buffer-sizes' >&2
  exit 1
}
echo "CAPTURE-EVIDENCE: converted-xrgb-bytes=$MOCK_VIDEO_BYTES accepted-audio-prefix-bytes=$MOCK_AUDIO_BYTES"
fi

if [ -z "$CASE" ] || [ "$CASE" = lifecycle ]; then
  echo 'libretro-contract: checking transactional lifecycle and allocation recovery on exact and fault modules'
  if LIFECYCLE_RESULT=$("$MOCK" --case lifecycle "$MODULE" "$FAULT_MODULE" "$CONTENT" 2>&1); then
    printf '%s\n' "$LIFECYCLE_RESULT"
  else
    printf '%s\n' "$LIFECYCLE_RESULT" >&2
    echo 'FAIL-REASON: libretro.contract-lifecycle' >&2
    exit 1
  fi
  printf '%s\n' "$LIFECYCLE_RESULT" | grep -Fqx 'ok 1 - lifecycle.reentry_keeps_session' &&
  printf '%s\n' "$LIFECYCLE_RESULT" | grep -Fqx 'ok 2 - lifecycle.reset_reload_reinit' &&
  printf '%s\n' "$LIFECYCLE_RESULT" | grep -Fqx 'ok 3 - lifecycle.refusals_are_transactional' &&
  printf '%s\n' "$LIFECYCLE_RESULT" | grep -Fqx 'ok 4 - lifecycle.allocation_failures_recover' || {
    echo 'FAIL-REASON: libretro.contract-lifecycle-evidence' >&2
    exit 1
  }
fi

if [ -z "$CASE" ] || [ "$CASE" = outputs ]; then
  echo 'libretro-contract: checking exact-module backlog and isolated video/audio vectors'
  if OUTPUT_RESULT=$("$MOCK" --case outputs "$MODULE" "$FAULT_MODULE" "$CONTENT" 2>&1); then
    printf '%s\n' "$OUTPUT_RESULT"
  else
    printf '%s\n' "$OUTPUT_RESULT" >&2
    echo 'FAIL-REASON: libretro.contract-outputs' >&2
    exit 1
  fi
  printf '%s\n' "$OUTPUT_RESULT" | grep -Fqx 'ok 1 - outputs.backlog_additional_allowance' &&
  printf '%s\n' "$OUTPUT_RESULT" | grep -Fqx 'ok 2 - outputs.synthetic_video_vectors_and_refusals' &&
  printf '%s\n' "$OUTPUT_RESULT" | grep -Fqx 'ok 3 - outputs.variable_signed_audio_and_zero_flush' &&
  printf '%s\n' "$OUTPUT_RESULT" | grep -Fqx 'ok 4 - outputs.audio_wrap_and_capacity_exhaustion' &&
  printf '%s\n' "$OUTPUT_RESULT" | grep -Fqx 'ok 5 - outputs.audio_descriptor_and_overaccept_guards' || {
    echo 'FAIL-REASON: libretro.contract-outputs-evidence' >&2
    exit 1
  }
fi

if [ "$CONTROL" = 1 ]; then
  printf '%s\n' "$LIFECYCLE_RESULT" | grep -Fq 'CONTROL: unsupported-cartridge refusal reason=snes.cartridge-unsupported transactional-recovery=pass' &&
  printf '%s\n' "$LIFECYCLE_RESULT" | grep -Fq 'CONTROL: forced-allocation cleanup ordinals=' &&
  printf '%s\n' "$LIFECYCLE_RESULT" | grep -Fq 'clean-recovery=pass' || {
    echo 'FAIL-REASON: libretro.contract-control-lifecycle-evidence' >&2
    exit 1
  }
  printf '%s\n' "$OUTPUT_RESULT" | grep -Fq 'CONTROL: invalid-video refusals output-unchanged=pass' || {
    echo 'FAIL-REASON: libretro.contract-control-format-evidence' >&2
    exit 1
  }

  echo 'libretro-contract: running the wrong-mask guest assertion control'
  CONTROL_RESULT=$("$MOCK" "$MODULE" "$CONTENT" "$HEADLESS" "$MOCK_OUTPUT" --wrong-mask 2>&1)
  CONTROL_STATUS=$?
  printf '%s\n' "$CONTROL_RESULT"
  if [ "$CONTROL_STATUS" -ne 1 ] ||
     ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx 'FAIL-REASON: libretro.contract-control-detected' ||
     ! printf '%s\n' "$CONTROL_RESULT" | grep -Fq 'CONTROL: wrong-mask reached guest input assertion and callbacks continued'; then
    echo 'FAIL-REASON: libretro.contract-control-not-detected' >&2
    exit 1
  fi

  echo 'libretro-contract: running the swapped-channel named assertion control'
  SWAP_RESULT=$("$MOCK" --control swapped-color "$FAULT_MODULE" 2>&1)
  SWAP_STATUS=$?
  printf '%s\n' "$SWAP_RESULT"
  if [ "$SWAP_STATUS" -ne 1 ] ||
     ! printf '%s\n' "$SWAP_RESULT" | grep -Fq 'CONTROL: swapped-color expected=0x00ff0000' ||
     ! printf '%s\n' "$SWAP_RESULT" | grep -Fqx 'FAIL-REASON: libretro.contract-control-detected'; then
    echo 'FAIL-REASON: libretro.contract-swapped-color-not-detected' >&2
    exit 1
  fi

  echo 'libretro-contract: running the explicit wrong-format refusal control'
  FORMAT_RESULT=$("$MOCK" --control wrong-format "$FAULT_MODULE" 2>&1)
  FORMAT_STATUS=$?
  printf '%s\n' "$FORMAT_RESULT"
  if [ "$FORMAT_STATUS" -ne 1 ] ||
     ! printf '%s\n' "$FORMAT_RESULT" | grep -Fq 'CONTROL: wrong-format-refusal result=descriptor' ||
     ! printf '%s\n' "$FORMAT_RESULT" | grep -Fqx 'FAIL-REASON: libretro.contract-control-detected'; then
    echo 'FAIL-REASON: libretro.contract-format-not-detected' >&2
    exit 1
  fi
  echo 'FAIL-REASON: libretro.contract-control-detected'
  exit 1
fi

if [ -z "$CASE" ] || [ "$CASE" = sram ]; then
  echo 'libretro-contract: checking raw SRAM through the relocated package and exact production module'
  if SRAM_RESULT=$("$MOCK" --case sram "$MODULE" "$FAULT_MODULE" "$CONTENT" "$SRAM_PASS" "$SRAM_FAIL" 2>&1); then
    printf '%s\n' "$SRAM_RESULT"
  else
    printf '%s\n' "$SRAM_RESULT" >&2
    echo 'FAIL-REASON: libretro.contract-sram' >&2
    exit 1
  fi
  expected_index=0
  while IFS= read -r case_name; do
    [ -n "$case_name" ] || continue
    expected_index=$((expected_index + 1))
    expected_line="ok $expected_index - sram.$case_name"
    case_count=$(printf '%s\n' "$SRAM_RESULT" | grep -Ec "^(ok|not ok) $expected_index - sram\\.$case_name([[:space:]]|$)" || true)
    [ "$case_count" -eq 1 ] && printf '%s\n' "$SRAM_RESULT" | grep -Fqx "$expected_line" || {
      echo "FAIL-REASON: libretro.contract-sram-evidence case=$case_name count=$case_count" >&2
      exit 1
    }
  done <"$SRAM_CASES"
  case_count=$(printf '%s\n' "$SRAM_RESULT" | grep -Ec '^(ok|not ok) [0-9]+ - sram\.' || true)
  [ "$case_count" -eq "$expected_index" ] &&
    printf '%s\n' "$SRAM_RESULT" | grep -Fqx "1..$expected_index" || {
      echo 'FAIL-REASON: libretro.contract-sram-case-count' >&2
      exit 1
    }
  MODULE_SHA_AFTER=$(shasum -a 256 "$MODULE" | awk '{print $1}') || exit 2
  MODULE_SIZE_AFTER=$(wc -c <"$MODULE" | tr -d '[:space:]') || exit 2
  if [ "$MODULE_SHA_AFTER" != "$MODULE_SHA" ] || [ "$MODULE_SIZE_AFTER" != "$MODULE_SIZE" ]; then
    echo 'FAIL-REASON: libretro.contract-sram-tested-module-changed' >&2
    exit 1
  fi
  echo 'SRAM-MODULE-IDENTITY: unchanged-before-and-after-contract=pass'
fi

if [ "$CASE" = sram ]; then
  if [ "$RETAIN_TESTED" = 1 ]; then
    publish_retained_candidate || exit 1
    printf '%s\n' 'PASS: exact module SRAM contract cases completed' >&3
  else
    echo 'PASS: exact module SRAM contract cases completed'
  fi
else
  echo 'PASS: moved headless runner and exact module independently reproduced the S0 diagnostic signals'
fi
