#!/bin/bash
# scripts/release.sh - the release orchestrator (REL-01..03). Stock macOS bash 3.2.
#
# One platform per invocation. It builds the root package, installs it, MOVES the prefix,
# builds the Libretro module from libretro/ against the moved prefix through the existing
# checks/libretro-link.sh --prepare seam, stages the pair, injects the tag version into the
# staged .info, runs every artifact assertion, writes SHA256SUMS-<short> and one
# ARTIFACT-IDENTITY record.
#
# Options:
#   --check                 side-effect-free preflight; builds nothing, allows a dirty tree
#   --platform P            linux-x86_64 | macos-arm64 (default: this host)
#   --out DIR               output directory (default: build/release; must be empty or absent)
#   --version V             display_version to inject (default: $GITHUB_REF_NAME, else 0.0.0-local)
#   --native                force a native build
#   --container             force the digest-pinned bookworm container
#   --control NAME          run a helper negative control: asset-set | exports
#   --assets PATH           asset-set file (default: checks/release-assets.expected)
#   --exports PATH          export-list file (default: checks/libretro-exports.expected)
#
# Exit: 0 pass, 1 a release.<token> finding, 2 environment or usage.
# No tag, release, publication or push. No new dependency. No in-tree module link.
set -u
LC_ALL=C
export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

usage() {
  echo "usage: scripts/release.sh [--check] [--platform linux-x86_64|macos-arm64] [--out DIR]" >&2
  echo "                        [--version V] [--native|--container] [--control asset-set|exports]" >&2
  echo "                        [--assets PATH] [--exports PATH]" >&2
  exit 2
}

CHECK=0
CONTROL=
PLATFORM=
OUT=build/release
VERSION=
VERSION_SET=0
FORCE_NATIVE=0
FORCE_CONTAINER=0
ASSETS_FILE=checks/release-assets.expected
EXPORTS_FILE=checks/libretro-exports.expected

while [ $# -gt 0 ]; do
  case "$1" in
    --check) CHECK=1; shift ;;
    --platform) [ $# -ge 2 ] || usage; PLATFORM=$2; shift 2 ;;
    --out) [ $# -ge 2 ] || usage; OUT=$2; shift 2 ;;
    --version) [ $# -ge 2 ] || usage; VERSION=$2; VERSION_SET=1; shift 2 ;;
    --native) FORCE_NATIVE=1; shift ;;
    --container) FORCE_CONTAINER=1; shift ;;
    --control) [ $# -ge 2 ] || usage; CONTROL=$2; shift 2 ;;
    --assets) [ $# -ge 2 ] || usage; ASSETS_FILE=$2; shift 2 ;;
    --exports) [ $# -ge 2 ] || usage; EXPORTS_FILE=$2; shift 2 ;;
    *) usage ;;
  esac
done

[ "$FORCE_NATIVE" = 1 ] && [ "$FORCE_CONTAINER" = 1 ] && usage
case "$CONTROL" in ''|asset-set|exports) ;; *) usage ;; esac

[ -f scripts/lib/release-assert.sh ] || { echo 'ENV: scripts/lib/release-assert.sh is missing' >&2; exit 2; }
# shellcheck source=lib/release-assert.sh
. scripts/lib/release-assert.sh

HOST=$(uname -s 2>/dev/null || true)
ARCH=$(uname -m 2>/dev/null || true)

if [ -z "$PLATFORM" ]; then
  case "$HOST/$ARCH" in
    Darwin/arm64) PLATFORM=macos-arm64 ;;
    Linux/x86_64) PLATFORM=linux-x86_64 ;;
    *) echo "ENV: release.sh cannot default a platform on $HOST/$ARCH" >&2; exit 2 ;;
  esac
fi
case "$PLATFORM" in linux-x86_64|macos-arm64) ;; *) usage ;; esac

if [ "$VERSION_SET" = 0 ]; then
  # GITHUB_REF_NAME is the tag name on a tag push (already a valid version) but `<PR#>/merge`
  # on a pull_request event, which fails the version shape below and took the whole required
  # lane down on every PR. Adopt it only when it already matches the shape; otherwise fall back
  # to the local placeholder so the side-effect-free preflight runs on every event.
  case "${GITHUB_REF_NAME:-}" in
    ''|*[!0-9A-Za-z._-]*) VERSION=0.0.0-local ;;
    *) VERSION=$GITHUB_REF_NAME ;;
  esac
fi
case "$VERSION" in
  ''|*[!0-9A-Za-z._-]*)
    echo "ENV: --version must match ^[0-9A-Za-z._-]+\$ (got '$VERSION')" >&2
    exit 2
    ;;
esac

if command -v shasum >/dev/null 2>&1; then
  HASH_TOOL=shasum
elif command -v sha256sum >/dev/null 2>&1; then
  HASH_TOOL=sha256sum
else
  echo 'ENV: release.sh requires shasum or sha256sum' >&2
  exit 2
fi

CONTAINER_RUNTIME=
find_runtime() {
  CONTAINER_RUNTIME=
  if command -v docker >/dev/null 2>&1; then
    CONTAINER_RUNTIME=docker
  elif command -v podman >/dev/null 2>&1; then
    CONTAINER_RUNTIME=podman
  fi
}

require_commands() {  # NAME...
  local command_name
  for command_name in "$@"; do
    command -v "$command_name" >/dev/null 2>&1 || {
      echo "ENV: release.sh requires '$command_name' for $HOST/$ARCH" >&2
      return 2
    }
  done
  return 0
}

version_le() {  # A B : true when A <= B under sort -V (Linux only)
  [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -n 1)" = "$2" ]
}

decide_mode() {  # sets MODE and DECISION; returns 2 on an impossible platform/host pair
  MODE=
  DECISION=
  if [ "$FORCE_NATIVE" = 1 ]; then
    case "$PLATFORM:$HOST/$ARCH" in
      macos-arm64:Darwin/arm64|linux-x86_64:Linux/x86_64)
        MODE=native; DECISION="native (forced)"; return 0 ;;
      *)
        echo "ENV: --native cannot build $PLATFORM on $HOST/$ARCH" >&2
        return 2 ;;
    esac
  fi
  if [ "$FORCE_CONTAINER" = 1 ]; then
    case "$PLATFORM" in
      linux-x86_64) MODE=container; DECISION="container (forced)"; return 0 ;;
      *)
        echo "ENV: --container cannot build $PLATFORM" >&2
        return 2 ;;
    esac
  fi
  case "$PLATFORM:$HOST/$ARCH" in
    macos-arm64:Darwin/arm64)
      MODE=native; DECISION=native ;;
    linux-x86_64:Darwin/arm64)
      MODE=container; DECISION="container (cross-build from macOS)" ;;
    linux-x86_64:Linux/x86_64)
      GLIBC=$(ldd --version 2>/dev/null | awk 'NR==1 {print $NF}')
      if [ -n "$GLIBC" ] && version_le "$GLIBC" 2.33; then
        MODE=native; DECISION="native (glibc $GLIBC <= 2.33)"
      else
        MODE=container; DECISION="container (host glibc ${GLIBC:-unknown} > 2.33)"
      fi ;;
    *)
      echo "ENV: release.sh supports linux-x86_64 and macos-arm64 on Darwin/arm64 or Linux/x86_64 (found $PLATFORM on $HOST/$ARCH)" >&2
      return 2 ;;
  esac
  return 0
}

# ---------------------------------------------------------------------------------------------
# --check: side-effect-free input and environment preflight. Builds nothing; allows a dirty tree.
# ---------------------------------------------------------------------------------------------
if [ "$CHECK" = 1 ]; then
  decide_mode || exit $?

  INFO=libretro/superfriendo_libretro.info
  [ -f "$INFO" ] || { echo "ENV: $INFO is missing" >&2; exit 2; }
  if grep -Ev '^[[:space:]]*$|^[A-Za-z0-9_]+ = ".*"$' "$INFO" | grep -q .; then
    echo 'FAIL-REASON: release.info (a line is not key = "value")' >&2
    exit 1
  fi
  SENTINELS=$(grep -c '@VERSION@' "$INFO" 2>/dev/null || true)
  case "$SENTINELS" in ''|*[!0-9]*) SENTINELS=0 ;; esac
  if [ "$SENTINELS" -ne 1 ]; then
    echo "FAIL-REASON: release.info (found $SENTINELS @VERSION@ sentinels, expected 1)" >&2
    exit 1
  fi
  OTHER_TOKENS=$(grep -E '@[A-Za-z0-9_]+@' "$INFO" | grep -v '@VERSION@' | grep -c . || true)
  case "$OTHER_TOKENS" in ''|*[!0-9]*) OTHER_TOKENS=0 ;; esac
  if [ "$OTHER_TOKENS" -ne 0 ]; then
    echo "FAIL-REASON: release.info (found $OTHER_TOKENS non-version @TOKEN@ lines)" >&2
    exit 1
  fi
  DISPLAY_VERSIONS=$(grep -c '^display_version = ' "$INFO" 2>/dev/null || true)
  case "$DISPLAY_VERSIONS" in ''|*[!0-9]*) DISPLAY_VERSIONS=0 ;; esac
  if [ "$DISPLAY_VERSIONS" -ne 1 ]; then
    echo "FAIL-REASON: release.info (found $DISPLAY_VERSIONS display_version lines, expected 1)" >&2
    exit 1
  fi
  for info_line in \
    'corename = "Superfriendo"' \
    'systemid = "super_nes"' \
    'manufacturer = "Nintendo"' \
    'display_name = "Superfriendo [Preview]"' \
    'license = "Apache-2.0"' \
    'supported_extensions = "sfc|smc"'; do
    if ! grep -Fqx "$info_line" "$INFO"; then
      echo "FAIL-REASON: release.info (missing exact line: $info_line)" >&2
      exit 1
    fi
  done
  for info_key in display_name authors supported_extensions corename manufacturer categories \
      systemname systemid license permissions display_version supports_no_game is_experimental \
      savestate savestate_features cheats libretro_saves needs_fullpath description notes; do
    if ! grep -Eq "^$info_key = \"" "$INFO"; then
      echo "FAIL-REASON: release.info (missing required key: $info_key)" >&2
      exit 1
    fi
  done

  release_assert_export_count "$EXPORTS_FILE" || exit $?
  release_assert_assets "$ASSETS_FILE" || exit $?

  case "$MODE" in
    native)
      case "$PLATFORM" in
        macos-arm64) require_commands cmake clang nm otool lipo python3 make || exit $? ;;
        linux-x86_64) require_commands cmake clang nm readelf python3 make || exit $? ;;
      esac ;;
    container)
      find_runtime
      if [ -z "$CONTAINER_RUNTIME" ] && [ "$FORCE_CONTAINER" = 1 ]; then
        echo 'ENV: release.container-missing (docker or podman required)' >&2
        exit 2
      fi ;;
  esac

  echo "release-check: platform=$PLATFORM decision=$DECISION runtime=${CONTAINER_RUNTIME:-missing}"
  echo 'PASS: release preflight inputs are valid'
  exit 0
fi

# ---------------------------------------------------------------------------------------------
# --control: helper-level negative controls; no build and no container.
# ---------------------------------------------------------------------------------------------
if [ -n "$CONTROL" ]; then
  CONTROL_DIR=$(mktemp -d "${TMPDIR:-/tmp}/sf-release-control.XXXXXX") || exit 2
  trap 'rm -rf "$CONTROL_DIR"' EXIT
  case "$CONTROL" in
    asset-set)
      grep -v -e '^#' -e '^[[:space:]]*$' "$ASSETS_FILE" \
        | sed '1s|.*|libsuperfriendo-linux-x86_64.so.wrong|' >"$CONTROL_DIR/assets"
      if release_assert_assets "$CONTROL_DIR/assets" >/dev/null 2>"$CONTROL_DIR/err"; then
        echo 'CONTROL-INVALID: asset-set control was accepted' >&2
        exit 2
      fi
      if ! grep -q 'FAIL-REASON: release.asset-set' "$CONTROL_DIR/err"; then
        echo 'CONTROL-INVALID: asset-set control failed with the wrong token' >&2
        cat "$CONTROL_DIR/err" >&2
        exit 2
      fi
      echo 'FAIL-REASON: release.asset-set'
      exit 1 ;;
    exports)
      case "$PLATFORM" in
        linux-x86_64)
          grep '^_retro_' "$EXPORTS_FILE" | sed 's/^_//' | sort | sed '$d' >"$CONTROL_DIR/actual" ;;
        *)
          grep '^_retro_' "$EXPORTS_FILE" | sort | sed '$d' >"$CONTROL_DIR/actual" ;;
      esac
      if release_assert_exports "$CONTROL_DIR/actual" "$EXPORTS_FILE" "$PLATFORM" >/dev/null 2>"$CONTROL_DIR/err"; then
        echo 'CONTROL-INVALID: exports control was accepted' >&2
        exit 2
      fi
      if ! grep -q 'FAIL-REASON: release.exports' "$CONTROL_DIR/err"; then
        echo 'CONTROL-INVALID: exports control failed with the wrong token' >&2
        cat "$CONTROL_DIR/err" >&2
        exit 2
      fi
      echo 'FAIL-REASON: release.exports'
      exit 1 ;;
  esac
fi

# ---------------------------------------------------------------------------------------------
# Build path.
# ---------------------------------------------------------------------------------------------
if [ -n "$(git status --porcelain 2>/dev/null)" ]; then
  echo 'FAIL-REASON: release.dirty-tree' >&2
  exit 1
fi

decide_mode || exit $?

case "$OUT" in
  /*) ;;
  *) OUT="$ROOT/$OUT" ;;
esac
if [ -e "$OUT" ]; then
  [ -d "$OUT" ] || { echo "ENV: --out is not a directory: $OUT" >&2; exit 2; }
  if [ -n "$(ls -A "$OUT" 2>/dev/null)" ]; then
    echo "ENV: --out is not empty: $OUT (remove it or pass a fresh --out)" >&2
    exit 2
  fi
fi
mkdir -p "$OUT" || { echo "ENV: release.sh could not create --out: $OUT" >&2; exit 2; }
OUT=$(cd "$OUT" && pwd -P) || { echo "ENV: release.sh could not resolve --out: $OUT" >&2; exit 2; }

WORK=$(mktemp -d "${TMPDIR:-/tmp}/sf-release.XXXXXX") || {
  echo 'ENV: release.sh could not create a task-owned scratch directory' >&2
  exit 2
}
case "$WORK/" in
  "$ROOT/"*)
    echo 'ENV: release.sh scratch directory resolved inside the source tree' >&2
    exit 2 ;;
esac
WORK=$(cd "$WORK" && pwd -P) || exit 2

BASE_IMAGE=debian:bookworm-slim
CONTAINER_NAME=
TASK_TAG=
IMAGE_REF=
PULLED_IMAGE=0
cleanup() {
  status=$?
  trap - EXIT
  if [ -n "$CONTAINER_NAME" ] && [ -n "$CONTAINER_RUNTIME" ]; then
    "$CONTAINER_RUNTIME" rm -f "$CONTAINER_NAME" >/dev/null 2>&1 || true
  fi
  if [ -n "$TASK_TAG" ] && [ -n "$CONTAINER_RUNTIME" ]; then
    "$CONTAINER_RUNTIME" rmi "$TASK_TAG" >/dev/null 2>&1 || true
  fi
  if [ "$PULLED_IMAGE" = 1 ] && [ -n "$CONTAINER_RUNTIME" ]; then
    # This invocation pulled the base image, so remove its tag first and then the digest
    # reference. Removing the digest alone usually fails while the tag still points at the
    # image. A pre-existing shared image (PULLED_IMAGE=0) is never touched.
    "$CONTAINER_RUNTIME" rmi "$BASE_IMAGE" >/dev/null 2>&1 || true
    if [ -n "$IMAGE_REF" ]; then
      "$CONTAINER_RUNTIME" rmi "$IMAGE_REF" >/dev/null 2>&1 || true
    fi
    # Report (but do not fail the already-verified build) if either reference still resolves.
    if "$CONTAINER_RUNTIME" image inspect "$BASE_IMAGE" >/dev/null 2>&1 \
       || { [ -n "$IMAGE_REF" ] && "$CONTAINER_RUNTIME" image inspect "$IMAGE_REF" >/dev/null 2>&1; }; then
      echo "ENV: release.container-cleanup (a pulled image reference still resolves)" >&2
    fi
  fi
  if [ -n "$WORK" ] && [ -d "$WORK" ]; then
    rm -rf "$WORK" || status=2
  fi
  exit "$status"
}
trap cleanup EXIT

if [ "$MODE" = container ]; then
  find_runtime
  if [ -z "$CONTAINER_RUNTIME" ]; then
    echo 'ENV: release.container-missing (docker or podman required)' >&2
    exit 2
  fi
  IMAGE_NAME=$BASE_IMAGE
  if "$CONTAINER_RUNTIME" image inspect "$IMAGE_NAME" >/dev/null 2>&1; then
    PREEXISTED=1
  else
    PREEXISTED=0
  fi
  if [ "$PREEXISTED" = 0 ]; then
    if ! "$CONTAINER_RUNTIME" pull --platform linux/amd64 "$IMAGE_NAME" >/dev/null 2>&1; then
      echo 'ENV: release.container-pull' >&2
      exit 2
    fi
    PULLED_IMAGE=1
  fi
  IMAGE_REF=$("$CONTAINER_RUNTIME" inspect --format '{{index .RepoDigests 0}}' "$IMAGE_NAME" 2>/dev/null)
  case "$IMAGE_REF" in
    *@sha256:*) ;;
    *) echo 'ENV: release.container-digest (could not resolve a digest)' >&2; exit 2 ;;
  esac
  DIGEST_HEX=${IMAGE_REF#*@sha256:}
  SHORT_DIGEST=$(printf '%s' "$DIGEST_HEX" | cut -c1-12)
  TASK_TAG="superfriendo-release:bookworm-$SHORT_DIGEST"
  if ! "$CONTAINER_RUNTIME" tag "$IMAGE_REF" "$TASK_TAG" >/dev/null 2>&1; then
    echo 'ENV: release.container-tag' >&2
    exit 2
  fi
  CONTAINER_NAME="superfriendo-release-$$"
  echo "release: building $PLATFORM in $IMAGE_REF (preexisting=$PREEXISTED, $DECISION)"
  "$CONTAINER_RUNTIME" run --rm --name "$CONTAINER_NAME" --platform linux/amd64 \
    -e CC=clang \
    -e SUPERFRIENDO_VERSION="$VERSION" \
    -e SUPERFRIENDO_CONTAINER_IMAGE="$IMAGE_REF" \
    -e GIT_OPTIONAL_LOCKS=0 \
    -v "$ROOT:/src:ro" -v "$OUT:/out" -w /src \
    "$TASK_TAG" /bin/bash -c '
set -eu
export DEBIAN_FRONTEND=noninteractive
apt-get update >/dev/null
apt-get install -y --no-install-recommends cmake clang binutils python3 make libc6-dev git >/dev/null
git config --global --add safe.directory /src
exec /bin/bash /src/scripts/release.sh --platform linux-x86_64 --out /out --version "$SUPERFRIENDO_VERSION" --native
'
  rc=$?
  if [ "$rc" -ne 0 ]; then
    exit "$rc"
  fi
  if [ ! -s "$OUT/ARTIFACT-IDENTITY.txt" ]; then
    echo 'ENV: release.identity-missing (container build wrote no ARTIFACT-IDENTITY.txt)' >&2
    exit 2
  fi
  exit 0
fi

echo "release: building $PLATFORM natively ($DECISION)"
case "$PLATFORM" in
  macos-arm64) require_commands cmake clang nm otool lipo python3 make || exit $? ;;
  linux-x86_64) require_commands cmake clang nm readelf python3 make || exit $? ;;
esac

ZERO_AR_DATE=1
export ZERO_AR_DATE
CFLAGS="${CFLAGS:-} -ffile-prefix-map=$ROOT=. -ffile-prefix-map=$WORK=."
export CFLAGS

PREPARED="$WORK/prepared"
mkdir -p "$PREPARED" || exit 2
PREPARE_LOG="$WORK/prepare.log"
echo 'release: preparing the relocated package and module through checks/libretro-link.sh --prepare'
/bin/bash "$ROOT/checks/libretro-link.sh" --prepare "$PREPARED" >"$PREPARE_LOG" 2>&1
rc=$?
if [ "$rc" -ne 0 ]; then
  tail -n 40 "$PREPARE_LOG" >&2
  exit "$rc"
fi
if ! grep -q '^PREPARED: ' "$PREPARE_LOG"; then
  echo 'ENV: release.prepare-line-missing' >&2
  exit 2
fi
PREPARED_LINE=$(grep '^PREPARED: ' "$PREPARE_LOG" | tail -n 1)
PREFIX=$(printf '%s\n' "$PREPARED_LINE" | sed -n 's/^PREPARED: prefix=\([^ ]*\).*/\1/p')
MODULE_PATH=$(printf '%s\n' "$PREPARED_LINE" | sed -n 's/.* module=\([^ ]*\).*/\1/p')
if [ -z "$PREFIX" ] || [ ! -f "$PREFIX/share/superfriendo/package.sha256" ]; then
  echo 'ENV: release.prepare-prefix (the PREPARED line carries no usable prefix)' >&2
  exit 2
fi
if [ -z "$MODULE_PATH" ] || [ ! -s "$MODULE_PATH" ]; then
  echo 'ENV: release.prepare-module (the PREPARED line carries no usable module)' >&2
  exit 2
fi

case "$PLATFORM" in
  linux-x86_64) SUFFIX=.so; SHORT=linux ;;
  macos-arm64) SUFFIX=.dylib; SHORT=macos ;;
esac
STAGED_MODULE="$OUT/libsuperfriendo-$PLATFORM$SUFFIX"
STAGED_INFO="$OUT/libsuperfriendo-$PLATFORM.info"

cp "$MODULE_PATH" "$STAGED_MODULE" || {
  echo 'ENV: release.stage-module' >&2
  exit 2
}
if ! sed "s/@VERSION@/$VERSION/g" "$ROOT/libretro/superfriendo_libretro.info" >"$STAGED_INFO.tmp.$$"; then
  echo 'ENV: release.stage-info' >&2
  exit 2
fi
mv "$STAGED_INFO.tmp.$$" "$STAGED_INFO" || {
  echo 'ENV: release.stage-info' >&2
  exit 2
}

ACTUAL="$WORK/actual-exports"
case "$PLATFORM" in
  macos-arm64)
    nm -gU "$STAGED_MODULE" | awk '{print $NF}' | sort >"$ACTUAL" || {
      echo 'FAIL-REASON: release.exports (nm -gU failed)' >&2
      exit 1
    } ;;
  linux-x86_64)
    nm -D --defined-only "$STAGED_MODULE" | awk '{print $NF}' | sort >"$ACTUAL" || {
      echo 'FAIL-REASON: release.exports (nm -D failed)' >&2
      exit 1
    } ;;
esac

release_assert_export_count "$EXPORTS_FILE" || exit $?
release_assert_exports "$ACTUAL" "$EXPORTS_FILE" "$PLATFORM" || exit $?
release_assert_dependencies "$STAGED_MODULE" "$PLATFORM" || exit $?
case "$PLATFORM" in
  macos-arm64) release_assert_install_name "$STAGED_MODULE" || exit $? ;;
  linux-x86_64) release_assert_glibc "$STAGED_MODULE" GLIBC_2.33 || exit $? ;;
esac
release_assert_api_version "$STAGED_MODULE" || exit $?
release_assert_info "$STAGED_INFO" "$VERSION" || exit $?
release_assert_assets "$ASSETS_FILE" || exit $?

SUMS="$OUT/SHA256SUMS-$SHORT"
{
  printf '%s  %s\n' "$(release_sha256 "$STAGED_MODULE")" "libsuperfriendo-$PLATFORM$SUFFIX"
  printf '%s  %s\n' "$(release_sha256 "$STAGED_INFO")" "libsuperfriendo-$PLATFORM.info"
} >"$SUMS" || {
  echo 'ENV: release.sha256sums' >&2
  exit 2
}
if command -v sha256sum >/dev/null 2>&1; then
  (cd "$OUT" && sha256sum --check --strict "SHA256SUMS-$SHORT") || {
    echo 'FAIL-REASON: release.sha256sums' >&2
    exit 1
  }
else
  (cd "$OUT" && shasum -a 256 -c "SHA256SUMS-$SHORT") || {
    echo 'FAIL-REASON: release.sha256sums' >&2
    exit 1
  }
fi

MODULE_SHA=$(release_sha256 "$STAGED_MODULE") || exit 2
MODULE_SIZE=$(wc -c <"$STAGED_MODULE" | tr -d '[:space:]') || exit 2
INFO_SHA=$(release_sha256 "$STAGED_INFO") || exit 2
PACKAGE_MANIFEST_SHA=$(release_sha256 "$PREFIX/share/superfriendo/package.sha256") || exit 2
TH=$(/bin/bash "$ROOT/scripts/tree-hash.sh") || {
  echo 'ENV: release.tree-hash' >&2
  exit 2
}
TREE_HASH=${TH%% *}
WORKTREE=${TH##*worktree=}
SOURCE_COMMIT=$(git -C "$ROOT" rev-parse HEAD 2>/dev/null) || {
  echo 'ENV: release.source-commit' >&2
  exit 2
}
CMAKE_VERSION=$(cmake --version 2>/dev/null | awk 'NR==1 {print $3}')
COMPILER_RAW=$(clang --version 2>/dev/null | head -n 1)
COMPILER_VERSION=$(printf '%s' "$COMPILER_RAW" | sed -n 's/.*clang version \([0-9][0-9.]*\).*/\1/p')
case "$COMPILER_RAW" in
  *"Apple clang version"*) COMPILER="apple-clang-${COMPILER_VERSION:-unknown}" ;;
  *"clang version"*) COMPILER="clang-${COMPILER_VERSION:-unknown}" ;;
  *) COMPILER=$(printf '%s' "$COMPILER_RAW" | sed 's/[^A-Za-z0-9._-]/_/g') ;;
esac
CONTAINER_IMAGE="${SUPERFRIENDO_CONTAINER_IMAGE:-none}"

IDENTITY="platform=$PLATFORM module_sha256=$MODULE_SHA module_size=$MODULE_SIZE info_sha256=$INFO_SHA package_manifest_sha256=$PACKAGE_MANIFEST_SHA tree_hash=$TREE_HASH worktree=$WORKTREE source_commit=$SOURCE_COMMIT compiler=$COMPILER cmake_version=$CMAKE_VERSION container_image=$CONTAINER_IMAGE"
printf 'ARTIFACT-IDENTITY: %s\n' "$IDENTITY"
printf 'ARTIFACT-IDENTITY: %s\n' "$IDENTITY" >"$OUT/ARTIFACT-IDENTITY.txt" || {
  echo 'ENV: release.identity-write' >&2
  exit 2
}
echo "PASS: staged $PLATFORM pair, SHA256SUMS-$SHORT and ARTIFACT-IDENTITY from one relocated package"
