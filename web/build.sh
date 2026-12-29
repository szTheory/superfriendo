#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# web/build.sh - build the owner-local SNES web module (libfuturo-snes.mjs and .wasm).
# Usage: build.sh [--verify-source] [--out DIR]      (default out: build/web-snes)
# LIBFUTURO_SOURCE names a clean libfuturo checkout at the pinned commit; its header and browser bridge are compiled
# in place and nothing there is written. --verify-source stops after the source checks. Nothing is built from the
# source checkout until all of them pass, and Docker is not started before that.
# Refusals (FAIL-REASON on stderr, exit 1; a missing checkout is exit 2):
#   web.libfuturo-commit        the checkout is not at the pinned commit
#   web.libfuturo-dirty         the checkout has uncommitted or untracked files
#   web.palette-notice-drift    web/NOTICE-palette.md differs from the checkout's notice
#   web.core-dirty              c/ or include/ has uncommitted or untracked files, so the module would match no commit
#   web.build-output-missing    the build finished without writing both module files
# Bash 3.2 compatible.
set -euo pipefail
LC_ALL=C
export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
PIN=c4bf4345b3b0099f2d3da23cff1f46b856c0ac28
IMAGE=emscripten/emsdk:7.0.0@sha256:6bd7aef93408b10bf7b36642cb7c91119b302f720b9ec2d20439f73cf07fe894
NOTICE=web/NOTICE-palette.md

die() {
  local reason=$1
  echo "FAIL-REASON: $reason" >&2
  exit 1
}

usage() {
  echo "usage: build.sh [--verify-source] [--out DIR]" >&2
  exit 2
}

no_source() {
  {
    echo "build.sh: LIBFUTURO_SOURCE must name a libfuturo git checkout at $PIN:"
    echo "  git clone --no-hardlinks <libfuturo> build/web-libfuturo"
    echo "  git -C build/web-libfuturo checkout --detach $PIN"
    echo "  LIBFUTURO_SOURCE=\"\$PWD/build/web-libfuturo\" web/build.sh"
  } >&2
  exit 2
}

VERIFY_ONLY=0
OUT=$ROOT/build/web-snes
while [ $# -gt 0 ]; do
  case "$1" in
    --verify-source) VERIFY_ONLY=1; shift ;;
    --out) [ $# -ge 2 ] || usage; OUT=$2; shift 2 ;;
    *) usage ;;
  esac
done

# ---- source verification: read-only git commands; --no-optional-locks so no index is refreshed.
[ -n "${LIBFUTURO_SOURCE:-}" ] || no_source
[ -d "$LIBFUTURO_SOURCE" ] || no_source
LF=$(cd "$LIBFUTURO_SOURCE" && pwd -P)
[ "$(git --no-optional-locks -C "$LF" rev-parse --is-inside-work-tree 2>/dev/null || true)" = true ] || no_source
[ "$(git --no-optional-locks -C "$LF" rev-parse HEAD)" = "$PIN" ] || die "web.libfuturo-commit: $LF is not at $PIN"
STATUS=$(git --no-optional-locks -C "$LF" status --porcelain --untracked-files=all)
[ -z "$STATUS" ] || die "web.libfuturo-dirty: $LF"
cmp -s "$ROOT/$NOTICE" "$LF/examples/browser-player/NOTICE-palette.md" ||
  die "web.palette-notice-drift: $NOTICE differs from the libfuturo checkout"
STATUS=$(git --no-optional-locks -C "$ROOT" status --porcelain --untracked-files=all -- c include) ||
  die "web.core-dirty: cannot read the state of c/ and include/"
[ -z "$STATUS" ] || die "web.core-dirty: commit or remove the changes under c/ and include/"
if [ "$VERIFY_ONLY" = 1 ]; then
  echo "web-build: source verified ($LF at $PIN)"
  exit 0
fi

# ---- build: the three core units, the adapter and the checkout's bridge. None of libfuturo's src/*.c is compiled.
HEAD_SHA=$(git -C "$ROOT" rev-parse HEAD)
VERSION=${HEAD_SHA:0:12}
STATUS=$(git --no-optional-locks -C "$ROOT" status --porcelain --untracked-files=all -- c include web)
[ -z "$STATUS" ] || VERSION=$VERSION-dirty

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd -P)
rm -f "$OUT/libfuturo-snes.mjs" "$OUT/libfuturo-snes.wasm"

# The link settings of the Phase 76 speed probe build line, shared with libfuturo's sibling web modules.
LINK_SETTINGS=('-sENVIRONMENT=web,node' -sMODULARIZE=1 -sEXPORT_ES6=1 -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=262144
  '-sEXPORTED_FUNCTIONS=_main,_malloc,_free'
  '-sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAP16,UTF8ToString,stringToUTF8,lengthBytesUTF8')
BUILD=(emcc -O3 -std=c17 -fwrapv -I/sf/include -I/lf/include -DLF_WEB_BUILD=1
  "-DLFWEB_CORE_VERSION=\"$VERSION\"" '-DLFWEB_PROFILE_ID="superfriendo-snes-ntsc-v1"'
  '-DLFWEB_CONFIGURATION_ID="superfriendo-snes-default"' "-DLF_BUILD_ID=\"web-superfriendo-$VERSION\""
  /sf/c/core/l0_core.c /sf/c/core/sys.c /sf/c/facade/facade.c /sf/web/adapter.c /lf/examples/browser-player/bridge.c
  "${LINK_SETTINGS[@]}" -o /out/libfuturo-snes.mjs)
docker run --rm --name "superfriendo-p78-web-$$" --platform linux/amd64 --network none \
  -v "$ROOT:/sf:ro" -v "$LF:/lf:ro" -v "$OUT:/out" "$IMAGE" "${BUILD[@]}"

[ -s "$OUT/libfuturo-snes.mjs" ] && [ -s "$OUT/libfuturo-snes.wasm" ] ||
  die "web.build-output-missing: $OUT"
cp "$ROOT/$NOTICE" "$ROOT/LICENSE" "$ROOT/NOTICE" "$OUT/"
cp "$LF/LICENSE" "$OUT/LICENSE-libfuturo"
echo "web-build: wrote $OUT/libfuturo-snes.mjs and .wasm (core $VERSION)"
