#!/bin/bash
# checks/libretro-boot.sh - the exact Libretro module loads the original boot-envelope guest through the
# relocated package and delivers the guest report, machine progress, video frame, input mask and audio
# stream as separate observations (BOOT-05, plan 24-05 task 1). The refused-load live-session property and
# the six changed-input controls expand in task 2.
# Usage: libretro-boot.sh
# Lane: owner-local (rung L4).
# Prerequisites: the pinned cc65 prefix (scripts/cc65-toolchain.sh --verify; absent -> exit 2 with the
# install command, never a skip), CMake, and a C17 compiler. The prepared package, module, fault module and
# mock live under a mktemp directory outside the repository; libretro-link.sh refuses a source-tree prefix.
# Reasons: libretro.boot-rom-build libretro.boot-rom-hash libretro.boot-package-preparation
#          libretro.boot-prepared-input-missing libretro.boot-mock-positive libretro.boot-guest-evidence
#          libretro.boot-status-evidence libretro.boot-video-evidence libretro.boot-input-evidence
#          libretro.boot-audio-evidence libretro.boot-tested-module-changed
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
BD="$ROOT/fixtures/boot"

TEMP_BASE=${TMPDIR:-/tmp}
[ -d "$TEMP_BASE" ] || { echo 'ENV: libretro.boot temporary base is unavailable' >&2; exit 2; }
W=$(mktemp -d "$TEMP_BASE/xkq-libretro-boot.XXXXXX") || {
  echo 'ENV: libretro.boot could not create a task-owned temporary directory' >&2
  exit 2
}
cleanup() {
  status=$?
  trap - EXIT
  if [ -n "${W:-}" ] && [ -d "$W" ]; then
    rm -rf "$W" || status=2
  fi
  if [ -n "${W:-}" ] && [ -e "$W" ]; then
    echo 'CLEANUP-ERROR: task-owned libretro boot directory remains' >&2
    status=2
  else
    echo 'CLEANUP: task-owned libretro boot directory removed'
  fi
  exit "$status"
}
trap cleanup EXIT

# ---- pinned cc65 gate: absent means exit 2 with the install command, never a skip
/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --verify >/dev/null 2>"$W/cc65-verify.err"
vrc=$?
if [ "$vrc" != 0 ]; then
  cat "$W/cc65-verify.err" >&2
  echo "ENV: the pinned cc65 is not usable (exit $vrc); install it with: /bin/bash scripts/cc65-toolchain.sh --install" >&2
  exit 2
fi

# ---- build the pinned ROM and verify its identity and the committed expectations
if ! /bin/bash "$ROOT/scripts/build-boot.sh" --out "$W/a" >"$W/build.log" 2>&1; then
  cat "$W/build.log" >&2
  echo 'FAIL-REASON: libretro.boot-rom-build' >&2
  exit 1
fi
ROM="$W/a/boot-guest.sfc"
want=$(cut -d' ' -f1 "$BD/rom.sha256")
got=$(shasum -a 256 "$ROM" | cut -d' ' -f1)
[ "$want" = "$got" ] || { echo "FAIL-REASON: libretro.boot-rom-hash built $got, pinned $want" >&2; exit 1; }
/bin/bash "$ROOT/scripts/boot-expected.sh" --check || exit 1

# ---- prepare the relocated package, exact module and mock outside the source tree
PREPARED="$W/prepared"
mkdir -p "$PREPARED" || { echo 'ENV: libretro.boot could not create the preparation directory' >&2; exit 2; }
echo 'libretro-boot: preparing the relocated package and exact optional module'
if ! CHECK_OUT="$W" /bin/bash "$ROOT/checks/libretro-link.sh" --prepare "$PREPARED"; then
  echo 'FAIL-REASON: libretro.boot-package-preparation' >&2
  exit 1
fi
MODULE="$PREPARED/module-build/xkq_libretro.dylib"
FAULT_MODULE="$PREPARED/module-build/xkq_libretro_fault.dylib"
MOCK="$PREPARED/module-build/xkq_libretro_mock"
for prepared_file in "$MODULE" "$FAULT_MODULE" "$MOCK"; do
  [ -f "$prepared_file" ] || { echo 'FAIL-REASON: libretro.boot-prepared-input-missing' >&2; exit 1; }
done
MODULE_SHA=$(shasum -a 256 "$MODULE" | awk '{print $1}') || exit 2
MODULE_SIZE=$(wc -c <"$MODULE" | tr -d '[:space:]') || exit 2

# ---- run the exact module over the boot ROM and require all five signal markers
if MOCK_RESULT=$("$MOCK" --case boot "$MODULE" "$FAULT_MODULE" "$ROM" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-mock-positive' >&2
  exit 1
fi
boot_index=1
for boot_signal in guest status video input audio; do
  printf '%s\n' "$MOCK_RESULT" | grep -Fqx "ok $boot_index - libretro.boot-$boot_signal" || {
    echo "FAIL-REASON: libretro.boot-$boot_signal-evidence" >&2
    exit 1
  }
  boot_index=$((boot_index + 1))
done

# ---- the tested module identity is unchanged by the case
MODULE_SHA_AFTER=$(shasum -a 256 "$MODULE" | awk '{print $1}') || exit 2
MODULE_SIZE_AFTER=$(wc -c <"$MODULE" | tr -d '[:space:]') || exit 2
if [ "$MODULE_SHA_AFTER" != "$MODULE_SHA" ] || [ "$MODULE_SIZE_AFTER" != "$MODULE_SIZE" ]; then
  echo 'FAIL-REASON: libretro.boot-tested-module-changed' >&2
  exit 1
fi
echo "PASS: exact module delivered the boot-envelope guest report, progress, frame, input and audio from the relocated package (module sha256=$MODULE_SHA bytes=$MODULE_SIZE)"
exit 0
