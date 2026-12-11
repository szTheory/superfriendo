#!/bin/bash
# Private no-advance admission probe through the installed superfriendo package.
set -u
set -o pipefail
LC_ALL=C
export LC_ALL
umask 077

MODE=
PRIVATE_ROOT=
SNAPSHOT=
case "${1:-}" in
  --controls)
    [ "$#" -eq 1 ] || { echo 'usage: phase21-admission.sh --controls | --prepare PRIVATE_ROOT | --probe PRIVATE_ROOT PRIVATE_SNAPSHOT' >&2; exit 2; }
    MODE=controls
    ;;
  --prepare)
    [ "$#" -eq 2 ] && [ -n "${2:-}" ] || { echo 'usage: phase21-admission.sh --controls | --prepare PRIVATE_ROOT | --probe PRIVATE_ROOT PRIVATE_SNAPSHOT' >&2; exit 2; }
    MODE=prepare
    PRIVATE_ROOT=$2
    ;;
  --probe)
    [ "$#" -eq 3 ] && [ -n "${2:-}" ] && [ -n "${3:-}" ] || { echo 'usage: phase21-admission.sh --controls | --prepare PRIVATE_ROOT | --probe PRIVATE_ROOT PRIVATE_SNAPSHOT' >&2; exit 2; }
    MODE=probe
    PRIVATE_ROOT=$2
    SNAPSHOT=$3
    ;;
  *) echo 'usage: phase21-admission.sh --controls | --prepare PRIVATE_ROOT | --probe PRIVATE_ROOT PRIVATE_SNAPSHOT' >&2; exit 2 ;;
esac

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
HOST=$(uname -s 2>/dev/null || true)
ARCH=$(uname -m 2>/dev/null || true)
[ "$HOST" = Darwin ] && [ "$ARCH" = arm64 ] || {
  echo 'ENV: phase21 admission requires macOS arm64' >&2
  exit 2
}
for command_name in cmake clang stat shasum awk grep sed sort mktemp dd; do
  command -v "$command_name" >/dev/null 2>&1 || {
    echo "ENV: phase21 admission requires '$command_name'" >&2
    exit 2
  }
done

TEMP_BASE=${TMPDIR:-/tmp}
[ -d "$TEMP_BASE" ] || { echo 'ENV: phase21 admission temporary base is unavailable' >&2; exit 2; }
TEMP_BASE=$(cd "$TEMP_BASE" && pwd -P) || { echo 'ENV: phase21 admission temporary base cannot be resolved' >&2; exit 2; }
TASK_OWNED_ROOT=0
TASK_ROOT=
FAILURE_STAGE=argument-validation
if [ "$MODE" = controls ]; then
  TASK_ROOT=$(mktemp -d "$TEMP_BASE/superfriendo-phase21-admission.XXXXXX") || {
    echo 'ENV: phase21 admission cannot create task-owned scratch' >&2
    exit 2
  }
  chmod 700 "$TASK_ROOT" || exit 2
  TASK_ROOT=$(cd "$TASK_ROOT" && pwd -P) || exit 2
  printf '%s\n' 'phase21-admission-controls' >"$TASK_ROOT/phase21-owner" || exit 2
  chmod 600 "$TASK_ROOT/phase21-owner" || exit 2
  PRIVATE_ROOT=$TASK_ROOT
  TASK_OWNED_ROOT=1
fi

cleanup() {
  local status=$?
  trap - EXIT
  if [ "$status" -ne 0 ]; then
    case "$FAILURE_STAGE" in
      *[!a-z0-9-]*|'') FAILURE_STAGE=unknown ;;
    esac
    if [ "$TASK_OWNED_ROOT" = 0 ] && [ -n "$PRIVATE_ROOT" ] && [ -d "$PRIVATE_ROOT" ] && [ ! -L "$PRIVATE_ROOT" ]; then
      local failure_record="$PRIVATE_ROOT/admission-controls-diagnostics.tsv"
      local failure_tmp="$PRIVATE_ROOT/.admission-controls-diagnostics.$$"
      if [ ! -e "$failure_record" ] || { [ -f "$failure_record" ] && [ ! -L "$failure_record" ] &&
           [ "$(stat -f '%u' "$failure_record" 2>/dev/null)" = "$(id -u)" ] &&
           [ "$(stat -f '%Lp' "$failure_record" 2>/dev/null)" = 600 ]; }; then
        printf 'stage\t%s\nexit\t%s\n' "$FAILURE_STAGE" "$status" >"$failure_tmp" &&
          chmod 600 "$failure_tmp" && mv -f "$failure_tmp" "$failure_record" || status=2
      fi
    fi
    echo "FAIL-REASON: phase21.admission-stage-$FAILURE_STAGE" >&2
  fi
  if [ "$status" -eq 0 ] && [ "$TASK_OWNED_ROOT" = 0 ] && [ -n "$PRIVATE_ROOT" ] && [ -d "$PRIVATE_ROOT" ]; then
    rm -f "$PRIVATE_ROOT/admission-controls-diagnostics.tsv" \
      "$PRIVATE_ROOT/admission-configure-diagnostics.log" || status=2
  fi
  if [ -n "${CONTROL_WORK:-}" ] && [ -d "$CONTROL_WORK" ]; then
    rm -rf "$CONTROL_WORK" || status=2
  fi
  if [ -n "${CONTROL_WORK:-}" ] && [ -e "$CONTROL_WORK" ]; then
    echo 'CLEANUP-ERROR: phase21 admission control scratch remains' >&2
    status=2
  fi
  if [ "$TASK_OWNED_ROOT" = 1 ] && [ -n "$TASK_ROOT" ] && [ -d "$TASK_ROOT" ]; then
    rm -rf "$TASK_ROOT" || status=2
  fi
  if [ "$TASK_OWNED_ROOT" = 1 ]; then
    if [ -e "$TASK_ROOT" ]; then
      echo 'CLEANUP-ERROR: phase21 admission task root remains' >&2
      status=2
    else
      echo 'CLEANUP: task-owned admission controls scratch removed'
    fi
  fi
  exit "$status"
}
trap cleanup EXIT

validate_root() {
  local path=$1 resolved owner mode marker marker_owner marker_mode marker_lines
  case "$path" in /*) ;; *) echo 'ENV: phase21 admission root must be absolute and canonical' >&2; return 1 ;; esac
  [ -d "$path" ] && [ ! -L "$path" ] || { echo 'ENV: phase21 admission root must be a nonsymlink directory' >&2; return 1; }
  resolved=$(cd "$path" 2>/dev/null && pwd -P) || { echo 'ENV: phase21 admission root cannot be resolved' >&2; return 1; }
  [ "$resolved" = "$path" ] || { echo 'ENV: phase21 admission root path is not canonical' >&2; return 1; }
  case "$resolved/" in "$TEMP_BASE/"*) ;; *) echo 'ENV: phase21 admission root must be under the task temporary base' >&2; return 1 ;; esac
  [ "$resolved" != "$TEMP_BASE" ] && [ "$resolved" != / ] || { echo 'ENV: phase21 admission root cannot be a temporary or filesystem root' >&2; return 1; }
  owner=$(stat -f '%u' "$resolved" 2>/dev/null) || return 1
  mode=$(stat -f '%Lp' "$resolved" 2>/dev/null) || return 1
  [ "$owner" = "$(id -u)" ] && [ "$mode" = 700 ] || { echo 'ENV: phase21 admission root must be invoking-user owned mode 0700' >&2; return 1; }
  marker="$resolved/phase21-owner"
  [ -f "$marker" ] && [ ! -L "$marker" ] || { echo 'ENV: phase21 admission root marker is missing or unsafe' >&2; return 1; }
  marker_owner=$(stat -f '%u' "$marker" 2>/dev/null) || return 1
  marker_mode=$(stat -f '%Lp' "$marker" 2>/dev/null) || return 1
  marker_lines=$(awk 'END { print NR }' "$marker") || return 1
  [ "$marker_owner" = "$(id -u)" ] && [ "$marker_mode" = 600 ] && [ "$marker_lines" = 1 ] && [ -s "$marker" ] || {
    echo 'ENV: phase21 admission root marker must be one owned mode-0600 line' >&2
    return 1
  }
  if LC_ALL=C grep -q '[[:cntrl:]]' "$marker"; then
    echo 'ENV: phase21 admission root marker contains control bytes' >&2
    return 1
  fi
}

validate_root "$PRIVATE_ROOT" || exit 2
PRIVATE_ROOT=$(cd "$PRIVATE_ROOT" && pwd -P) || exit 2
FAILURE_STAGE=preflight

SCREEN="$PRIVATE_ROOT/screen"
RETENTION_ROOT="$PRIVATE_ROOT/candidate-retention"
PREFIX="$RETENTION_ROOT/candidate/moved-prefix"
CANDIDATE="$RETENTION_ROOT/candidate/superfriendo_libretro.dylib"
CANDIDATE_ID="$RETENTION_ROOT/candidate/identity.tsv"
PROBE="$SCREEN/build/superfriendo_phase21_admission"

create_private_dir() {
  local path=$1
  if [ -e "$path" ]; then
    [ -d "$path" ] && [ ! -L "$path" ] || return 1
    [ "$(stat -f '%u' "$path" 2>/dev/null)" = "$(id -u)" ] &&
      [ "$(stat -f '%Lp' "$path" 2>/dev/null)" = 700 ] || return 1
    return 0
  fi
  mkdir -m 700 "$path"
}

write_probe_source() {
  mkdir -m 700 "$SCREEN" || return 1
  cat >"$SCREEN/CMakeLists.txt" <<'EOF_CMAKE'
cmake_minimum_required(VERSION 3.16)
project(superfriendo_phase21_admission C)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
add_executable(superfriendo_phase21_admission admission-probe.c)
find_package(superfriendo CONFIG REQUIRED)
target_link_libraries(superfriendo_phase21_admission PRIVATE superfriendo::superfriendo)
EOF_CMAKE
  cat >"$SCREEN/admission-probe.c" <<'EOF_C'
#define _DARWIN_C_SOURCE 1
#include <superfriendo/superfriendo.h>

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static void *probe_alloc(void *ctx, uint32_t bytes) {
  void *memory = NULL;
  size_t aligned = ((size_t)bytes + 15u) & ~(size_t)15u;
  (void)ctx;
  if (aligned == 0u) aligned = 16u;
  if (posix_memalign(&memory, 16u, aligned) != 0) return NULL;
  return memory;
}

static void probe_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  (void)bytes;
  free(ptr);
}

static int path_is_child(const char *root, const char *path) {
  size_t length = strlen(root);
  return strncmp(root, path, length) == 0 && path[length] == '/' && path[length + 1u] != '\0';
}

static int same_stat(const struct stat *left, const struct stat *right) {
#if defined(__APPLE__)
  return left->st_dev == right->st_dev && left->st_ino == right->st_ino &&
         left->st_size == right->st_size && left->st_mtimespec.tv_sec == right->st_mtimespec.tv_sec &&
         left->st_mtimespec.tv_nsec == right->st_mtimespec.tv_nsec &&
         left->st_ctimespec.tv_sec == right->st_ctimespec.tv_sec &&
         left->st_ctimespec.tv_nsec == right->st_ctimespec.tv_nsec;
#else
  return left->st_dev == right->st_dev && left->st_ino == right->st_ino &&
         left->st_size == right->st_size && left->st_mtim.tv_sec == right->st_mtim.tv_sec &&
         left->st_mtim.tv_nsec == right->st_mtim.tv_nsec && left->st_ctim.tv_sec == right->st_ctim.tv_sec &&
         left->st_ctim.tv_nsec == right->st_ctim.tv_nsec;
#endif
}

static int safe_root(const char *root) {
  struct stat info;
  struct stat marker;
  char resolved[PATH_MAX];
  char temp[PATH_MAX];
  const char *base = getenv("TMPDIR");
  size_t base_length;
  char marker_path[PATH_MAX];
  if (base == NULL || base[0] == '\0') base = "/tmp";
  if (realpath(root, resolved) == NULL || strcmp(root, resolved) != 0 || lstat(root, &info) != 0 ||
      !S_ISDIR(info.st_mode) || S_ISLNK(info.st_mode) || info.st_uid != geteuid() ||
      (info.st_mode & 0777) != 0700 || realpath(base, temp) == NULL) return 0;
  base_length = strlen(temp);
  if (strncmp(resolved, temp, base_length) != 0 || resolved[base_length] != '/') return 0;
  if (snprintf(marker_path, sizeof marker_path, "%s/phase21-owner", root) >= (int)sizeof marker_path ||
      lstat(marker_path, &marker) != 0 || !S_ISREG(marker.st_mode) || S_ISLNK(marker.st_mode) ||
      marker.st_uid != geteuid() || (marker.st_mode & 0777) != 0600 || marker.st_size <= 0 || marker.st_nlink != 1)
    return 0;
  return 1;
}

static int known_snes_reason(const char *reason) {
  static const char *const reasons[] = {
      "snes.size-too-small", "snes.size-over-cap", "snes.copier-prefix", "snes.size-not-power-of-two",
      "snes.header-truncated", "snes.header-ambiguous", "snes.mapping-unsupported", "snes.header-missing",
      "snes.cartridge-unsupported", "snes.sram-unsupported", "snes.sram-type-mismatch",
      "snes.region-ambiguous", "snes.region-not-ntsc", "snes.reset-vector-invalid", "snes.checksum-invalid",
      "snes.declared-size-invalid", "snes.declared-size-mismatch"};
  size_t index;
  if (reason == NULL) return 0;
  for (index = 0u; index < sizeof reasons / sizeof reasons[0]; ++index) {
    if (strcmp(reason, reasons[index]) == 0) return 1;
  }
  return 0;
}

static void emit_blocked(const char *reason) {
  printf("reason\t%s\ndecision\tblocked\n", reason);
}

static void emit_refused(const char *reason) {
  printf("reason\t%s\ndecision\trefused\n", reason);
}

static int read_snapshot(const char *root, const char *snapshot, uint8_t **bytes_out, uint32_t *size_out) {
  char resolved[PATH_MAX];
  struct stat path_info;
  struct stat before;
  struct stat after;
  int fd = -1;
  uint8_t *bytes = NULL;
  size_t offset = 0u;
  size_t size;
  if (realpath(snapshot, resolved) == NULL || strcmp(snapshot, resolved) != 0 || !path_is_child(root, resolved) ||
      lstat(snapshot, &path_info) != 0 || !S_ISREG(path_info.st_mode) || S_ISLNK(path_info.st_mode) ||
      path_info.st_uid != geteuid() || path_info.st_nlink != 1 || path_info.st_size < 0 ||
      path_info.st_size > (off_t)SUPERFRIENDO_S0_MAX_CONTENT_BYTES + 1) return 0;
  fd = open(snapshot, O_RDONLY | O_NOFOLLOW);
  if (fd < 0 || fstat(fd, &before) != 0 || !S_ISREG(before.st_mode) || before.st_uid != geteuid() ||
      before.st_nlink != 1 || before.st_dev != path_info.st_dev || before.st_ino != path_info.st_ino ||
      before.st_size != path_info.st_size) goto failed;
  size = (size_t)before.st_size;
  bytes = (uint8_t *)malloc(size == 0u ? 1u : size);
  if (bytes == NULL) goto failed;
  while (offset < size) {
    ssize_t count = read(fd, bytes + offset, size - offset);
    if (count < 0 && errno == EINTR) continue;
    if (count <= 0) goto failed;
    offset += (size_t)count;
  }
  {
    uint8_t extra;
    ssize_t count;
    do {
      count = read(fd, &extra, 1u);
    } while (count < 0 && errno == EINTR);
    if (count != 0) goto failed;
  }
  if (fstat(fd, &after) != 0 || !same_stat(&before, &after)) goto failed;
  (void)close(fd);
  *bytes_out = bytes;
  *size_out = (uint32_t)size;
  return 1;
failed:
  if (fd >= 0) (void)close(fd);
  free(bytes);
  return 0;
}

int main(int argc, char **argv) {
  uint8_t *bytes = NULL;
  uint32_t byte_count = 0u;
  superfriendo_allocator allocator;
  superfriendo_machine *machine = NULL;
  const char *refusal = NULL;
  superfriendo_status create_status;
  superfriendo_status load_status = SUPERFRIENDO_BAD_STATE;
  superfriendo_status view_status = SUPERFRIENDO_BAD_STATE;
  superfriendo_status trace_status = SUPERFRIENDO_BAD_STATE;
  uint8_t *sram = NULL;
  uint32_t sram_size = 0u;
  uint64_t records = UINT64_MAX;
  uint64_t dma_bytes = UINT64_MAX;
  const char *result_reason = NULL;
  int decision = 0;
  int destroy_ok = 1;
  if (argc != 3 || !safe_root(argv[1])) {
    emit_blocked("phase20.snapshot-failed");
    (void)fprintf(stderr, "probe root validation failed\n");
    return 0;
  }
  if (!read_snapshot(argv[1], argv[2], &bytes, &byte_count)) {
    emit_blocked("phase20.snapshot-failed");
    (void)fprintf(stderr, "probe snapshot identity or bounded read failed\n");
    return 0;
  }
  allocator.ctx = NULL;
  allocator.alloc = probe_alloc;
  allocator.free = probe_free;
  create_status = superfriendo_create("s0-ntsc-lorom-sram", &allocator, &machine, &refusal);
  if (create_status != SUPERFRIENDO_OK || machine == NULL || refusal != NULL) {
    result_reason = "phase20.probe-failed";
    (void)fprintf(stderr, "probe create status=%" PRId32 "\n", create_status);
  } else {
    refusal = NULL;
    load_status = superfriendo_load(machine, bytes, byte_count, UINT64_C(0x2131a55a), &refusal);
    if (load_status == SUPERFRIENDO_UNSUPPORTED) {
      if (known_snes_reason(refusal)) {
        result_reason = refusal;
        decision = 1;
      } else {
        result_reason = "phase20.probe-failed";
        (void)fprintf(stderr, "probe load returned an unrecognized refusal\n");
      }
    } else if (load_status != SUPERFRIENDO_OK || refusal != NULL) {
      result_reason = "phase20.probe-failed";
      (void)fprintf(stderr, "probe load status=%" PRId32 " refusal-state=unexpected\n", load_status);
    } else {
      view_status = superfriendo_sram_view(machine, &sram, &sram_size);
      trace_status = superfriendo_trace_count(machine, &records, &dma_bytes);
      if (trace_status != SUPERFRIENDO_OK || records != 0u || dma_bytes != 0u) {
        result_reason = "phase20.no-advance-unverified";
        (void)fprintf(stderr, "probe trace status=%" PRId32 " records=%" PRIu64 " dma=%" PRIu64 "\n",
                       trace_status, records, dma_bytes);
      } else if (view_status == SUPERFRIENDO_OK && sram != NULL && sram_size > 0u) {
        decision = 2;
      } else if (view_status == SUPERFRIENDO_UNSUPPORTED && sram == NULL && sram_size == 0u) {
        result_reason = "phase21.battery-route-required";
        decision = 1;
        (void)fprintf(stderr,
                       "probe load_status=0 load_refusal=none sram_view_status=2 trace_records=0 dma_bytes=0\n");
      } else {
        result_reason = "phase20.probe-failed";
        (void)fprintf(stderr, "probe SRAM view status=%" PRId32 " extent=%" PRIu32 "\n", view_status, sram_size);
      }
    }
  }
  if (machine != NULL) {
    superfriendo_status destroy_status = superfriendo_destroy(&machine);
    destroy_ok = destroy_status == SUPERFRIENDO_OK && machine == NULL;
    if (!destroy_ok) {
      result_reason = "phase20.probe-failed";
      decision = 0;
      (void)fprintf(stderr, "probe destroy status=%" PRId32 "\n", destroy_status);
    }
  }
  free(bytes);
  if (decision == 2) {
    printf("profile\ts0-ntsc-lorom-sram\nsram-bytes\t%" PRIu32 "\nbus-records\t0\ndma-bytes\t0\ninput-size\t%" PRIu32 "\ndecision\tadmitted\n",
           sram_size, byte_count);
    (void)fprintf(stderr, "probe admitted sram_bytes=%" PRIu32 " bus_records=0 dma_bytes=0\n", sram_size);
  } else if (decision == 1 && result_reason != NULL && known_snes_reason(result_reason)) {
    emit_refused(result_reason);
    (void)fprintf(stderr, "probe refused with a recognized shared-validator reason\n");
  } else if (decision == 1 && result_reason != NULL &&
             strcmp(result_reason, "phase21.battery-route-required") == 0) {
    emit_refused(result_reason);
  } else {
    emit_blocked(result_reason == NULL ? "phase20.probe-failed" : result_reason);
  }
  return destroy_ok ? 0 : 1;
}
EOF_C
  chmod 600 "$SCREEN/CMakeLists.txt" "$SCREEN/admission-probe.c" || return 1
}

hash_file() {
  shasum -a 256 "$1" | awk '{print $1}'
}

size_file() {
  wc -c <"$1" | tr -d '[:space:]'
}

write_snapshot_identity() {
  local identity_dir=$1 file=$2 size digest identity
  mkdir -p "$identity_dir" || return 1
  identity=$(cd "$identity_dir" && pwd -P) || return 1
  [ "$identity" = "$identity_dir" ] && [ ! -L "$identity_dir" ] || return 1
  [ -f "$file" ] && [ ! -L "$file" ] || return 1
  size=$(size_file "$file") || return 1
  digest=$(hash_file "$file") || return 1
  [[ "$digest" =~ ^[0-9a-f]{64}$ ]] || return 1
  {
    printf 'format\t%s\n' 'superfriendo-admission-image-v1'
    printf 'size\t%s\n' "$size"
    printf 'sha256\t%s\n' "$digest"
  } >"$identity_dir/content.identity.tsv.tmp.$$" || return 1
  chmod 600 "$identity_dir/content.identity.tsv.tmp.$$" || return 1
  mv -f "$identity_dir/content.identity.tsv.tmp.$$" "$identity_dir/content.identity.tsv" || return 1
}

read_snapshot_identity() {
  local identity=$1 owner mode fields
  [ -f "$identity" ] && [ ! -L "$identity" ] || return 1
  owner=$(stat -f '%u' "$identity" 2>/dev/null) || return 1
  mode=$(stat -f '%Lp' "$identity" 2>/dev/null) || return 1
  [ "$owner" = "$(id -u)" ] && [ "$mode" = 600 ] || return 1
  fields=$(awk -F '\t' '
    NR == 1 && NF == 2 && $1 == "format" && $2 == "superfriendo-admission-image-v1" { next }
    NR == 2 && NF == 2 && $1 == "size" { size = $2; next }
    NR == 3 && NF == 2 && $1 == "sha256" { digest = $2; next }
    { invalid = 1 }
    END {
      if (NR != 3 || invalid || size !~ /^(0|[1-9][0-9]*)$/ || digest !~ /^[0-9a-f]{64}$/) exit 1
      print size "\t" digest
    }
  ' "$identity") || return 1
  printf '%s\n' "$fields"
}

validate_snapshot_path() {
  local file=$1 resolved parent base owner links size
  case "$file" in /*) ;; *) echo 'ENV: phase21 admission snapshot path must be absolute' >&2; return 1 ;; esac
  [ -f "$file" ] && [ ! -L "$file" ] || { echo 'ENV: phase21 admission snapshot must be a regular nonsymlink file' >&2; return 1; }
  parent=$(cd "$(dirname "$file")" 2>/dev/null && pwd -P) || return 1
  base=$(basename "$file")
  resolved="$parent/$base"
  [ "$resolved" = "$file" ] || { echo 'ENV: phase21 admission snapshot path is not canonical' >&2; return 1; }
  case "$resolved" in "$PRIVATE_ROOT"/*) ;; *) echo 'ENV: phase21 admission snapshot is outside the private root' >&2; return 1 ;; esac
  owner=$(stat -f '%u' "$resolved" 2>/dev/null) || return 1
  links=$(stat -f '%l' "$resolved" 2>/dev/null) || return 1
  size=$(stat -f '%z' "$resolved" 2>/dev/null) || return 1
  [ "$owner" = "$(id -u)" ] && [ "$links" = 1 ] && [ "$size" -le $((4194304 + 1)) ] || {
    echo 'ENV: phase21 admission snapshot ownership, link count, or size is unsafe' >&2
    return 1
  }
}

validate_candidate() {
  local expected_module expected_manifest expected_size actual_module actual_size actual_manifest cache
  [ -s "$CANDIDATE" ] && [ ! -L "$CANDIDATE" ] && [ -s "$CANDIDATE_ID" ] && [ ! -L "$CANDIDATE_ID" ] || return 1
  [ -f "$PREFIX/lib/libsuperfriendo.a" ] && [ -f "$PREFIX/lib/cmake/superfriendo/superfriendoConfig.cmake" ] &&
    [ -f "$PREFIX/share/superfriendo/package.sha256" ] || return 1
  expected_module=$(awk -F '\t' '$1 == "module_sha256" && $2 ~ /^[0-9a-f]{64}$/ { print $2 }' "$CANDIDATE_ID")
  expected_manifest=$(awk -F '\t' '$1 == "package_manifest_sha256" && $2 ~ /^[0-9a-f]{64}$/ { print $2 }' "$CANDIDATE_ID")
  expected_size=$(awk -F '\t' '$1 == "module_size" && $2 ~ /^[1-9][0-9]*$/ { print $2 }' "$CANDIDATE_ID")
  [ "$(awk -F '\t' '$1 == "format" { print $2 }' "$CANDIDATE_ID")" = superfriendo-retained-sram-candidate-v1 ] &&
    [ "$(awk -F '\t' '$1 == "contract_result" { print $2 }' "$CANDIDATE_ID")" = PASS ] &&
    [ "$(awk -F '\t' '$1 == "phase19_verified_revision" { print $2 }' "$CANDIDATE_ID")" = e66d9ca4ebf95808e2e89a3fad45c90f599243c6 ] &&
    [ "$(awk -F '\t' '$1 == "source_closure_result" { print $2 }' "$CANDIDATE_ID")" = clean-and-matches-phase19 ] || return 1
  actual_module=$(hash_file "$CANDIDATE") || return 1
  actual_size=$(size_file "$CANDIDATE") || return 1
  actual_manifest=$(hash_file "$PREFIX/share/superfriendo/package.sha256") || return 1
  [ -n "$expected_module" ] && [ "$actual_module" = "$expected_module" ] &&
    [ -n "$expected_manifest" ] && [ "$actual_manifest" = "$expected_manifest" ] &&
    [ -n "$expected_size" ] && [ "$actual_size" = "$expected_size" ] || return 1
  if [ -x "$PROBE" ]; then
    cache="$SCREEN/build/CMakeCache.txt"
    [ -f "$cache" ] && grep -Fqx "superfriendo_DIR:PATH=$PREFIX/lib/cmake/superfriendo" "$cache" || return 1
  fi
}

record_result() {
  local root=$1 snapshot=$2 output_file=$3 diagnostic_file=$4 identity_file=$5 identity_line input_size input_digest
  local before_size before_digest after_size after_digest result_line decision reason profile extent bus dma raw_tmp
  validate_snapshot_path "$snapshot" || return 1
  identity_line=$(read_snapshot_identity "$identity_file") || {
    echo 'ENV: phase21 admission screened snapshot identity is missing or malformed' >&2
    return 1
  }
  IFS=$'\t' read -r input_size input_digest <<EOF_IDENTITY
$identity_line
EOF_IDENTITY
  before_size=$(size_file "$snapshot") || return 1
  before_digest=$(hash_file "$snapshot") || return 1
  [ "$before_size" = "$input_size" ] && [ "$before_digest" = "$input_digest" ] || {
    echo 'FAIL-REASON: phase21.admission-snapshot-identity-before-read' >&2
    return 1
  }
  raw_tmp="$output_file.raw.$$"
  if ! "$PROBE" "$root" "$snapshot" >"$raw_tmp" 2>>"$diagnostic_file"; then
    rm -f "$raw_tmp"
    echo 'FAIL-REASON: phase21.admission-probe-process' >&2
    return 1
  fi
  after_size=$(size_file "$snapshot") || { rm -f "$raw_tmp"; return 1; }
  after_digest=$(hash_file "$snapshot") || { rm -f "$raw_tmp"; return 1; }
  [ "$after_size" = "$input_size" ] && [ "$after_digest" = "$input_digest" ] || {
    rm -f "$raw_tmp"
    echo 'FAIL-REASON: phase21.admission-snapshot-identity-after-read' >&2
    return 1
  }
  result_line=$(awk -F '\t' '$1 == "decision" { if (NF != 2 || seen++) exit 2; print $2 } END { if (seen != 1) exit 2 }' "$raw_tmp") || {
    rm -f "$raw_tmp"
    echo 'FAIL-REASON: phase21.admission-result-schema' >&2
    return 1
  }
  case "$result_line" in admitted|refused|unknown|blocked) decision=$result_line ;; *) rm -f "$raw_tmp"; return 1 ;; esac
  if [ "$decision" = admitted ]; then
    profile=$(awk -F '\t' '$1 == "profile" && NF == 2 { print $2 }' "$raw_tmp")
    extent=$(awk -F '\t' '$1 == "sram-bytes" && NF == 2 { print $2 }' "$raw_tmp")
    bus=$(awk -F '\t' '$1 == "bus-records" && NF == 2 { print $2 }' "$raw_tmp")
    dma=$(awk -F '\t' '$1 == "dma-bytes" && NF == 2 { print $2 }' "$raw_tmp")
    result_line=$(awk -F '\t' '$1 == "input-size" && NF == 2 { print $2 }' "$raw_tmp")
    [ "$profile" = s0-ntsc-lorom-sram ] && [ "$extent" -gt 0 ] && [ "$bus" = 0 ] && [ "$dma" = 0 ] &&
      [ "$result_line" = "$input_size" ] || { rm -f "$raw_tmp"; return 1; }
    awk -F '\t' 'NF != 2 || seen[$1]++ || $1 !~ /^(profile|sram-bytes|bus-records|dma-bytes|input-size|decision)$/ { exit 1 } END { if (length(seen) != 6) exit 1 }' "$raw_tmp" || {
      rm -f "$raw_tmp"
      echo 'FAIL-REASON: phase21.admission-admitted-schema' >&2
      return 1
    }
    awk -F '\t' -v digest="$input_digest" '$1 == "decision" { print "input-sha256\t" digest } { print }' "$raw_tmp" >"$output_file" || {
      rm -f "$raw_tmp"
      return 1
    }
  else
    reason=$(awk -F '\t' '$1 == "reason" && NF == 2 { print $2 }' "$raw_tmp")
    [ -n "$reason" ] || { rm -f "$raw_tmp"; return 1; }
    awk -F '\t' 'NF != 2 || seen[$1]++ || $1 !~ /^(reason|decision)$/ { exit 1 } END { if (length(seen) != 2) exit 1 }' "$raw_tmp" || {
      rm -f "$raw_tmp"
      echo 'FAIL-REASON: phase21.admission-refusal-schema' >&2
      return 1
    }
    printf 'reason\t%s\ndecision\t%s\n' "$reason" "$decision" >"$output_file" || { rm -f "$raw_tmp"; return 1; }
  fi
  chmod 600 "$output_file" || { rm -f "$raw_tmp"; return 1; }
  rm -f "$raw_tmp" || return 1
  if [ "$decision" = admitted ]; then
    printf 'ADMISSION-RESULT: decision=admitted profile=%s sram-bytes=%s bus-records=%s dma-bytes=%s\n' \
      "$profile" "$extent" "$bus" "$dma"
  else
    printf 'ADMISSION-RESULT: decision=%s reason=%s\n' "$decision" "$reason"
  fi
}

run_control_case() {
  local label=$1 image=$2 expected=$3 result_path=$4 diag_path=$5 output
  FAILURE_STAGE="control-$label-probe"
  write_snapshot_identity "$CONTROL_WORK/screened" "$image" || return 1
  output="$CONTROL_WORK/$label.admission.tsv"
  : >"$diag_path"
  chmod 600 "$diag_path"
  record_result "$PRIVATE_ROOT" "$image" "$output" "$diag_path" \
    "$CONTROL_WORK/screened/content.identity.tsv" >"$CONTROL_WORK/$label.stdout" || return 1
  if [ "$expected" = admitted ]; then
    grep -Fqx $'profile\ts0-ntsc-lorom-sram' "$output" &&
      grep -Fqx $'sram-bytes\t2048' "$output" &&
      grep -Fqx $'bus-records\t0' "$output" &&
      grep -Fqx $'dma-bytes\t0' "$output" &&
      grep -Fqx $'decision\tadmitted' "$output" || return 1
  else
    grep -Fqx $'reason\t'"$expected" "$output" && grep -Fqx $'decision\trefused' "$output" || return 1
  fi
  if [ "$label" = rom-only ]; then
    grep -Fqx 'probe load_status=0 load_refusal=none sram_view_status=2 trace_records=0 dma_bytes=0' "$diag_path" || return 1
  fi
  printf 'ADMISSION-CONTROL: %s=%s\n' "$label" "$expected"
}

prepare_and_control() {
  local control_dir=$1 fixture_root s0_fixture battery_fixture rom_fixture malformed oversize
  local ledger_sha pass_sha module_sha module_size id_manifest mode_lines source_log reason
  local root_poison_sha bad_identity
  CONTROL_WORK=$(mktemp -d "$PRIVATE_ROOT/.phase21-admission-controls.XXXXXX") || return 1
  chmod 700 "$CONTROL_WORK" || return 1
  CONTROL_WORK=$(cd "$CONTROL_WORK" && pwd -P) || return 1
  fixture_root="$CONTROL_WORK/fixtures"
  FAILURE_STAGE=generated-fixtures
  mkdir -m 700 "$fixture_root" || return 1
  # Cheap generated-fixture and retention-refusal checks run before the package build.
  . "$ROOT/scripts/lib/ensure-s0-fixtures.sh" || return 1
  ensure_s0_fixtures "$fixture_root" "$ROOT" >"$CONTROL_WORK/s0-fixtures.log" 2>&1 || return 1
  ensure_cart_fixtures "$fixture_root" "$ROOT" >"$CONTROL_WORK/cart-fixtures.log" 2>&1 || return 1
  s0_fixture="$fixture_root/fixtures/s0-source/run-a/diag-s0-pass.sfc"
  battery_fixture="$fixture_root/fixtures/cart-source/run-a/diag-sram-pass.sfc"
  rom_fixture="$fixture_root/fixtures/s0-source/run-a/diag-s0-pass.sfc"
  [ -s "$s0_fixture" ] && [ -s "$battery_fixture" ] || return 1
  FAILURE_STAGE=fixture-identity
  ledger_sha=$(awk -F '\t' '$1 == "cart-sram-pass" && $3 == 32768 && $5 == "fixture" && $6 == "original" && $7 == "generated-build-only" && $8 == "fixtures/s0/diag-cart.spec" && $10 == "scripts/gen-cart.sh" { print $4 }' "$ROOT/fixtures/LEDGER.tsv")
  pass_sha=$(hash_file "$battery_fixture") || return 1
  [ -n "$ledger_sha" ] && [ "$pass_sha" = "$ledger_sha" ] && [ "$(size_file "$battery_fixture")" = 32768 ] || {
    echo 'FAIL-REASON: phase21.admission-original-fixture-identity' >&2
    return 1
  }
  echo 'ADMISSION-PREFLIGHT: generated original fixtures verified'
  FAILURE_STAGE=retention-path-preflight
  mkdir -m 700 "$CONTROL_WORK/retention-preflight" "$CONTROL_WORK/standalone-preflight" || return 1
  if ! CHECK_OUT="$CONTROL_WORK/retention-preflight" /bin/bash "$ROOT/checks/libretro-contract.sh" --preflight-sram-control \
      >"$CONTROL_WORK/retention-preflight.log" 2>&1; then
    echo 'FAIL-REASON: phase21.admission-retention-preflight' >&2
    return 1
  fi
  grep -Fqx 'SRAM-PREFLIGHT-CONTROL: missing-case=detected wrong-identity=detected nonempty-retention=refused acl-retention=refused package-preparation=not-entered' \
    "$CONTROL_WORK/retention-preflight.log" || return 1
  if ! CHECK_OUT="$CONTROL_WORK/standalone-preflight" /bin/bash "$ROOT/checks/libretro-contract.sh" --preflight-sram \
      >"$CONTROL_WORK/standalone-preflight.log" 2>&1; then
    echo 'FAIL-REASON: phase21.admission-standalone-preflight' >&2
    return 1
  fi
  grep -Fqx 'SRAM-PREFLIGHT: fixture-identity=pass case-declarations=pass package-preparation=not-entered' \
    "$CONTROL_WORK/standalone-preflight.log" || return 1
  echo 'ADMISSION-PREFLIGHT: retention refusal and standalone SRAM checks passed'

  FAILURE_STAGE=outside-root-snapshot-control
  if reason=$(validate_snapshot_path "$ROOT/fixtures/s0/diag-s0.spec" 2>&1); then
    echo 'FAIL-REASON: phase21.admission-outside-root-snapshot-accepted' >&2
    return 1
  fi
  [ "$reason" = 'ENV: phase21 admission snapshot is outside the private root' ] || {
    echo 'FAIL-REASON: phase21.admission-outside-root-snapshot-wrong-reason' >&2
    return 1
  }
  echo 'ADMISSION-CONTROL: outside-root snapshot refused before file read'

  FAILURE_STAGE=probe-source-generation
  if [ ! -e "$SCREEN" ]; then
    write_probe_source || return 1
  else
    [ -d "$SCREEN" ] && [ ! -L "$SCREEN" ] && [ -f "$SCREEN/admission-probe.c" ] &&
      [ -f "$SCREEN/CMakeLists.txt" ] || return 1
  fi
  clang -std=c17 -Wall -Wextra -Werror -fsyntax-only -I"$ROOT/include" "$SCREEN/admission-probe.c" \
    >"$CONTROL_WORK/probe-syntax.log" 2>&1 || {
      echo 'FAIL-REASON: phase21.admission-probe-syntax' >&2
      return 1
    }
  echo 'ADMISSION-PREFLIGHT: C17 probe source syntax passed'

  FAILURE_STAGE=candidate-retention-root
  create_private_dir "$RETENTION_ROOT" || return 1
  if [ ! -e "$CANDIDATE_ID" ]; then
    [ -z "$(ls -A "$RETENTION_ROOT")" ] || return 1
    FAILURE_STAGE=candidate-retention-contract
    if ! /bin/bash "$ROOT/checks/libretro-contract.sh" --case sram --retain-tested "$RETENTION_ROOT" \
        >"$CONTROL_WORK/retention-contract.log" 2>&1; then
      echo 'FAIL-REASON: phase21.admission-retained-contract' >&2
      return 1
    fi
    grep -Fqx 'PASS: exact module SRAM contract cases completed' \
      "$CONTROL_WORK/retention-contract.log" || return 1
  fi
  FAILURE_STAGE=retained-candidate-validation
  validate_candidate || { echo 'FAIL-REASON: phase21.admission-candidate-identity' >&2; return 1; }
  module_sha=$(hash_file "$CANDIDATE") || return 1
  module_size=$(size_file "$CANDIDATE") || return 1
  mode_lines=$(awk -F '\t' '$1 == "module_sha256" { print $2 }' "$CANDIDATE_ID")
  [ "$mode_lines" = "$module_sha" ] || return 1
  echo 'ADMISSION-CONTROL: retained exact SRAM candidate identity verified'

  FAILURE_STAGE=package-configure
  if [ ! -x "$PROBE" ]; then
    if ! cmake -S "$SCREEN" -B "$SCREEN/build" "-Dsuperfriendo_DIR:PATH=$PREFIX/lib/cmake/superfriendo" \
        >"$CONTROL_WORK/probe-configure.log" 2>&1; then
      if [ "$TASK_OWNED_ROOT" = 0 ]; then
        cp "$CONTROL_WORK/probe-configure.log" "$PRIVATE_ROOT/admission-configure-diagnostics.log" || return 1
        chmod 600 "$PRIVATE_ROOT/admission-configure-diagnostics.log" || return 1
      fi
      echo 'FAIL-REASON: phase21.admission-package-configure' >&2
      return 1
    fi
    grep -Fqx "superfriendo_DIR:PATH=$PREFIX/lib/cmake/superfriendo" "$SCREEN/build/CMakeCache.txt" || return 1
    FAILURE_STAGE=package-build
    cmake --build "$SCREEN/build" --target superfriendo_phase21_admission \
      >"$CONTROL_WORK/probe-build.log" 2>&1 || { echo 'FAIL-REASON: phase21.admission-package-build' >&2; return 1; }
  fi
  [ -x "$PROBE" ] || return 1
  validate_candidate || return 1
  echo 'ADMISSION-CONTROL: installed relocated superfriendo package built and linked the probe'

  FAILURE_STAGE=synthetic-fixtures
  mkdir -m 700 "$CONTROL_WORK/screened" || return 1
  : >"$CONTROL_WORK/empty.sfc"
  dd if=/dev/zero of="$CONTROL_WORK/malformed.sfc" bs=32768 count=1 >"$CONTROL_WORK/malformed.dd.log" 2>&1 || return 1
  dd if=/dev/zero of="$CONTROL_WORK/oversize.sfc" bs=1048576 count=4 >"$CONTROL_WORK/oversize.dd.log" 2>&1 || return 1
  printf '\0' >>"$CONTROL_WORK/oversize.sfc" || return 1
  chmod 600 "$CONTROL_WORK/empty.sfc" "$CONTROL_WORK/malformed.sfc" "$CONTROL_WORK/oversize.sfc" || return 1
  FAILURE_STAGE=snapshot-identity-sidecar-control
  write_snapshot_identity "$CONTROL_WORK/screened" "$battery_fixture" || return 1
  bad_identity="$CONTROL_WORK/malformed-content-identity.tsv"
  awk -F '\t' 'NR == 2 { print $0 "\textra"; next } { print }' \
    "$CONTROL_WORK/screened/content.identity.tsv" >"$bad_identity" || return 1
  chmod 600 "$bad_identity" || return 1
  if read_snapshot_identity "$bad_identity" >/dev/null 2>&1; then
    echo 'FAIL-REASON: phase21.admission-extra-identity-field-accepted' >&2
    return 1
  fi
  echo 'ADMISSION-CONTROL: malformed snapshot identity sidecar refused'
  if [ "$TASK_OWNED_ROOT" = 1 ]; then
    FAILURE_STAGE=identity-sidecar-isolation-control
    write_snapshot_identity "$PRIVATE_ROOT/screened" "$CONTROL_WORK/empty.sfc" || return 1
    root_poison_sha=$(hash_file "$PRIVATE_ROOT/screened/content.identity.tsv") || return 1
  fi
  run_control_case battery "$battery_fixture" admitted "$CONTROL_WORK/battery.tsv" "$CONTROL_WORK/battery.diag" || return 1
  if [ "$TASK_OWNED_ROOT" = 1 ]; then
    [ "$(hash_file "$PRIVATE_ROOT/screened/content.identity.tsv")" = "$root_poison_sha" ] || return 1
    echo 'ADMISSION-CONTROL: fixture-identity-sidecar-isolation=pass'
  fi
  run_control_case rom-only "$rom_fixture" phase21.battery-route-required "$CONTROL_WORK/rom.tsv" "$CONTROL_WORK/rom.diag" || return 1
  run_control_case empty "$CONTROL_WORK/empty.sfc" snes.size-too-small "$CONTROL_WORK/empty.tsv" "$CONTROL_WORK/empty.diag" || return 1
  run_control_case malformed "$CONTROL_WORK/malformed.sfc" snes.header-missing "$CONTROL_WORK/malformed.tsv" "$CONTROL_WORK/malformed.diag" || return 1
  run_control_case oversize "$CONTROL_WORK/oversize.sfc" snes.size-over-cap "$CONTROL_WORK/oversize.tsv" "$CONTROL_WORK/oversize.diag" || return 1
  echo 'ADMISSION-CONTROLS: pass original battery, ROM-only, malformed, empty, oversize, retention-path, and package controls'
}

if [ "$MODE" = probe ]; then
  FAILURE_STAGE=probe-root-and-candidate
  validate_candidate || { echo 'FAIL-REASON: phase21.admission-prepared-candidate-invalid' >&2; exit 2; }
  [ -x "$PROBE" ] || { echo 'FAIL-REASON: phase21.admission-prepared-probe-missing' >&2; exit 2; }
  CONTROL_WORK=$(mktemp -d "$PRIVATE_ROOT/.phase21-admission-probe.XXXXXX") || exit 2
  chmod 700 "$CONTROL_WORK" || exit 2
  CONTROL_WORK=$(cd "$CONTROL_WORK" && pwd -P) || exit 2
  DIAGNOSTICS="$PRIVATE_ROOT/probe-diagnostics.log"
  if [ -e "$DIAGNOSTICS" ]; then
    [ -f "$DIAGNOSTICS" ] && [ ! -L "$DIAGNOSTICS" ] &&
      [ "$(stat -f '%u' "$DIAGNOSTICS")" = "$(id -u)" ] && [ "$(stat -f '%Lp' "$DIAGNOSTICS")" = 600 ] || exit 2
  else
    : >"$DIAGNOSTICS" || exit 2
    chmod 600 "$DIAGNOSTICS" || exit 2
  fi
  OUTPUT_TMP="$CONTROL_WORK/admission.tsv"
  record_result "$PRIVATE_ROOT" "$SNAPSHOT" "$OUTPUT_TMP" "$DIAGNOSTICS" \
    "$PRIVATE_ROOT/screened/content.identity.tsv" || exit 1
  chmod 600 "$OUTPUT_TMP" || exit 1
  mv -f "$OUTPUT_TMP" "$PRIVATE_ROOT/admission.tsv" || exit 1
  echo 'ADMISSION-PROBE: private receipt written; guest-advance-calls=0 input-calls=0 frontend-calls=0'
else
  if [ "$MODE" = prepare ] && { [ -e "$SCREEN" ] || [ -e "$RETENTION_ROOT" ]; }; then
    if [ -d "$SCREEN" ] && [ ! -L "$SCREEN" ] && [ -d "$RETENTION_ROOT" ] && [ ! -L "$RETENTION_ROOT" ] &&
       [ -s "$CANDIDATE_ID" ] && [ -f "$SCREEN/CMakeLists.txt" ] && [ -f "$SCREEN/admission-probe.c" ] &&
       validate_candidate; then
      echo 'ADMISSION-PREPARE: resuming verified private candidate and probe source'
    else
      echo 'ENV: phase21 admission prepare destination exists without a verified resumable candidate' >&2
      exit 2
    fi
  fi
  prepare_and_control "$PRIVATE_ROOT" || exit 1
fi
