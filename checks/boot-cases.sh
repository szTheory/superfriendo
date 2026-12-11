#!/bin/bash
# checks/boot-cases.sh - the owner-local boot-envelope core cases run completely (plan 23-02; BOOT-03/04;
# plan 32-01 adds the live-guest cases GUEST-01/02/04).
# Builds the normal, wrong-handshake, wrong-upload, frame-control, wrong-register, tile16, tile16-control, mosaic,
# mosaic-control, live and live-control ROMs with the PINNED cc65, builds the superfriendo-boot-cases binary sanitized
# (ASan+UBSan) with -DSUPERFRIENDO_BOOT_CASES, lists its boot.* cases, diffs the sorted names against
# checks/boot-cases.expected (no auto-bless), and runs every boot case with ASAN_OPTIONS=abort_on_error=1 and the
# SUPERFRIENDO_BOOT_ROM / SUPERFRIENDO_BOOT_WRONG_HANDSHAKE / SUPERFRIENDO_BOOT_WRONG_UPLOAD / SUPERFRIENDO_BOOT_FRAME_CONTROL / SUPERFRIENDO_BOOT_WRONG_REGISTER /
# SUPERFRIENDO_BOOT_TILE16 / SUPERFRIENDO_BOOT_TILE16_CONTROL / SUPERFRIENDO_BOOT_MOSAIC / SUPERFRIENDO_BOOT_MOSAIC_CONTROL / SUPERFRIENDO_BOOT_LIVE /
# SUPERFRIENDO_BOOT_LIVE_CONTROL paths exported. The required
# superfriendo-core-tests target and checks/core-tests.expected are NOT touched: the boot ROM needs the owner-local
# pinned cc65, which the install-free required lane must not require.
# Lane: owner-local. When the pinned prefix is absent this exits 2 with the install command: it never passes
# and never skips quietly. --control requires every case to FAIL when its intended ROM is swapped for
# another (the assertions are not vacuous), then ends with boot.cases-control-detected (exit 1). Reasons:
#   boot.cases-inventory boot.cases-failed boot.cases-build boot.cases-control-detected
#   boot.cases-control-missed
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/boot-cases"
ROMS="$W/roms"
EXPECTED=checks/boot-cases.expected

CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1; shift ;;
    *) echo "usage: boot-cases.sh [--control]" >&2; exit 2 ;;
  esac
done
[ -f "$EXPECTED" ] || { echo "ENV: $EXPECTED is missing" >&2; exit 2; }
mkdir -p "$W" "$ROMS" || exit 2

# ---- pinned cc65 gate: absent means exit 2 with the install command, never a skip
/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --verify >/dev/null 2>"$W/cc65-verify.err"
vrc=$?
if [ "$vrc" != 0 ]; then
  cat "$W/cc65-verify.err" >&2
  echo "ENV: the pinned cc65 is not usable (exit $vrc); install it with: /bin/bash scripts/cc65-toolchain.sh --install" >&2
  exit 2
fi

# ---- build the ROMs with the pinned cc65
build_roms() {
  local v
  for v in boot boot-wrong-handshake boot-wrong-upload boot-frame-control boot-wrong-register boot-tile16 boot-tile16-control boot-mosaic boot-mosaic-control boot-live boot-live-control; do
    /bin/bash "$ROOT/scripts/build-boot.sh" --out "$ROMS/$v" --variant "$v" > "$W/build-$v.log" 2>&1 || {
      cat "$W/build-$v.log"
      echo "FAIL-REASON: boot.cases-build the $v ROM failed to build" >&2
      return 1
    }
  done
  NORMAL="$ROMS/boot/boot-guest.sfc"
  WH="$ROMS/boot-wrong-handshake/boot-guest.sfc"
  WU="$ROMS/boot-wrong-upload/boot-guest.sfc"
  FC="$ROMS/boot-frame-control/boot-guest.sfc"
  WR="$ROMS/boot-wrong-register/boot-guest.sfc"
  TL="$ROMS/boot-tile16/boot-guest.sfc"
  TLC="$ROMS/boot-tile16-control/boot-guest.sfc"
  MO="$ROMS/boot-mosaic/boot-guest.sfc"
  MOC="$ROMS/boot-mosaic-control/boot-guest.sfc"
  LIVE="$ROMS/boot-live/boot-guest.sfc"
  LC="$ROMS/boot-live-control/boot-guest.sfc"
  for v in "$NORMAL" "$WH" "$WU" "$FC" "$WR" "$TL" "$TLC" "$MO" "$MOC" "$LIVE" "$LC"; do
    [ -f "$v" ] || { echo "FAIL-REASON: boot.cases-build missing ROM $v" >&2; return 1; }
  done
}

# ---- build the sanitized superfriendo-boot-cases binary into its own build dir
build_cases_bin() {
  local b="$CHECK_OUT/boot-cases-build"
  command -v cmake >/dev/null 2>&1 || { echo "ENV: cmake not found; install CMake 3.25 or newer" >&2; return 2; }
  cmake -S "$ROOT" -B "$b" -DSUPERFRIENDO_BUILD_TESTS=ON -DSUPERFRIENDO_SANITIZE=ON \
    -DCMAKE_C_FLAGS="-ffile-prefix-map=$CHECK_OUT=check-out" > "$W/cmake.log" 2>&1 || {
    tail -n 15 "$W/cmake.log" >&2
    echo "FAIL-REASON: boot.cases-build cmake configure failed" >&2
    return 1
  }
  cmake --build "$b" --target superfriendo-boot-cases >> "$W/cmake.log" 2>&1 || {
    tail -n 15 "$W/cmake.log" >&2
    echo "FAIL-REASON: boot.cases-build cmake build failed" >&2
    return 1
  }
  BIN="$b/tests/core/superfriendo-boot-cases"
  [ -x "$BIN" ] || { echo "FAIL-REASON: boot.cases-build superfriendo-boot-cases was not produced" >&2; return 1; }
}

# ---- run one case with the ROM paths exported; prints its output and returns its exit code
run_case() {  # NAME
  ASAN_OPTIONS=abort_on_error=1 SUPERFRIENDO_BOOT_ROM="$NORMAL" SUPERFRIENDO_BOOT_WRONG_HANDSHAKE="$WH" \
    SUPERFRIENDO_BOOT_WRONG_UPLOAD="$WU" SUPERFRIENDO_BOOT_FRAME_CONTROL="$FC" SUPERFRIENDO_BOOT_WRONG_REGISTER="$WR" \
    SUPERFRIENDO_BOOT_TILE16="$TL" SUPERFRIENDO_BOOT_TILE16_CONTROL="$TLC" SUPERFRIENDO_BOOT_MOSAIC="$MO" SUPERFRIENDO_BOOT_MOSAIC_CONTROL="$MOC" \
    SUPERFRIENDO_BOOT_LIVE="$LIVE" SUPERFRIENDO_BOOT_LIVE_CONTROL="$LC" \
    "$BIN" case "$1" --root "$ROOT" > "$W/case.out" 2>&1
  local rc=$?
  cat "$W/case.out"
  return "$rc"
}

build_roms || exit 1
build_cases_bin || exit $?

"$BIN" list > "$W/list.out" 2> "$W/list.err" || { cat "$W/list.err"; echo "FAIL-REASON: boot.cases-list the list subcommand failed"; exit 1; }
grep '^boot[.]' "$W/list.out" | sort > "$W/actual.names"
grep -v -e '^#' -e '^[[:space:]]*$' "$EXPECTED" | sort > "$W/expected.names"
if ! diff "$W/expected.names" "$W/actual.names" > "$W/inventory.diff"; then
  echo "inventory diff (< expected, > executed):"
  cat "$W/inventory.diff"
  echo "FAIL-REASON: boot.cases-inventory the boot case names differ from $EXPECTED"
  exit 1
fi

if [ "$CONTROL" = 0 ]; then
  N=0
  while IFS= read -r name; do
    [ -n "$name" ] || continue
    if ! run_case "$name"; then
      grep -q '^FAIL-REASON: ' "$W/case.out" || echo "FAIL-REASON: boot.cases-failed $name crashed"
      exit 1
    fi
    grep -q "^CASE $name ok\$" "$W/case.out" || { echo "FAIL-REASON: boot.cases-failed $name did not report ok"; exit 1; }
    N=$((N + 1))
  done < "$W/actual.names"
  echo "boot-cases: $N cases match $EXPECTED; none skipped"
  exit 0
fi

# ---- --control: every baseline passes, then every swapped ROM pairing must fail
for name in boot.handshake boot.handshake-control boot.upload-control boot.frame boot.frame-control boot.wrong-register boot.frame-tile16 boot.frame-tile16-control boot.frame-mosaic boot.frame-mosaic-control boot.live-audio boot.live-report boot.live-frame boot.live-frame-control; do
  run_case "$name" >/dev/null 2>&1 || { echo "FAIL-REASON: boot.cases-control-baseline $name does not pass on its intended ROM"; exit 2; }
done

expect_fail() {  # NAME VAR VALUE : run NAME with VAR overridden; it must fail with its own reason
  local name=$1 var=$2 val=$3
  env "SUPERFRIENDO_BOOT_ROM=$NORMAL" "SUPERFRIENDO_BOOT_WRONG_HANDSHAKE=$WH" "SUPERFRIENDO_BOOT_WRONG_UPLOAD=$WU" \
    "SUPERFRIENDO_BOOT_FRAME_CONTROL=$FC" "SUPERFRIENDO_BOOT_WRONG_REGISTER=$WR" "SUPERFRIENDO_BOOT_TILE16=$TL" \
    "SUPERFRIENDO_BOOT_TILE16_CONTROL=$TLC" "SUPERFRIENDO_BOOT_MOSAIC=$MO" "SUPERFRIENDO_BOOT_MOSAIC_CONTROL=$MOC" \
    "SUPERFRIENDO_BOOT_LIVE=$LIVE" "SUPERFRIENDO_BOOT_LIVE_CONTROL=$LC" \
    ASAN_OPTIONS=abort_on_error=1 "$var=$val" "$BIN" case "$name" --root "$ROOT" > "$W/ctl.out" 2>&1
  local rc=$?
  # Prefix the nested case output so its own FAIL-REASON lines cannot be read as this control's
  # token (the runner takes the first FAIL-REASON line as the control's reason).
  awk '{ print "  | " $0 }' "$W/ctl.out"
  # Require the failure to be the intended case's own assertion (the runner prefixes every case
  # failure with `coretest.<case>`); any other FAIL-REASON (load/refusal, a different case) does
  # not prove the swapped-ROM assertion is non-vacuous.
  if [ "$rc" -ne 0 ] && grep -q "^FAIL-REASON: coretest\\.$name " "$W/ctl.out"; then
    echo "BOOT-CASE-CONTROL $name with $var=$val ok"
  else
    echo "FAIL-REASON: boot.cases-control-missed $name with $var=$val did not fail"
    exit 2
  fi
}
# BOOT-03 handshake controls
expect_fail boot.handshake SUPERFRIENDO_BOOT_ROM "$WH"
expect_fail boot.handshake SUPERFRIENDO_BOOT_ROM "$WU"
expect_fail boot.handshake-control SUPERFRIENDO_BOOT_WRONG_HANDSHAKE "$NORMAL"
expect_fail boot.upload-control SUPERFRIENDO_BOOT_WRONG_UPLOAD "$NORMAL"
# BOOT-04 frame controls: the normal frame case must fail on each wrong scene, and each control case must
# fail on the normal scene (so a wrong layer, wrong register or wrong TM really changes the asserted pixel).
expect_fail boot.frame SUPERFRIENDO_BOOT_ROM "$FC"
expect_fail boot.frame SUPERFRIENDO_BOOT_ROM "$WR"
expect_fail boot.frame-control SUPERFRIENDO_BOOT_FRAME_CONTROL "$NORMAL"
expect_fail boot.wrong-register SUPERFRIENDO_BOOT_WRONG_REGISTER "$NORMAL"
# BOOT-01/02/03 variant controls: each positive variant case must fail on its changed-register control and the
# base scene, and each control case must fail on the positive variant. Each variant case checks its pixels
# before its scene shadows, so every swap fails on a pixel assertion and so proves the pixels are non-vacuous.
expect_fail boot.frame-tile16 SUPERFRIENDO_BOOT_TILE16 "$TLC"
expect_fail boot.frame-tile16 SUPERFRIENDO_BOOT_TILE16 "$NORMAL"
expect_fail boot.frame-tile16-control SUPERFRIENDO_BOOT_TILE16_CONTROL "$TL"
expect_fail boot.frame-mosaic SUPERFRIENDO_BOOT_MOSAIC "$MOC"
expect_fail boot.frame-mosaic SUPERFRIENDO_BOOT_MOSAIC "$NORMAL"
expect_fail boot.frame-mosaic-control SUPERFRIENDO_BOOT_MOSAIC_CONTROL "$MO"
# GUEST-01/02/04 live controls: the live cases must fail on the control ROM and on the base ROM, and the
# control case must fail on the live ROM, so the live motion/colour/shadow assertions are non-vacuous.
expect_fail boot.live-frame SUPERFRIENDO_BOOT_LIVE "$LC"
expect_fail boot.live-frame SUPERFRIENDO_BOOT_LIVE "$NORMAL"
expect_fail boot.live-report SUPERFRIENDO_BOOT_LIVE "$LC"
expect_fail boot.live-report SUPERFRIENDO_BOOT_LIVE "$NORMAL"
expect_fail boot.live-frame-control SUPERFRIENDO_BOOT_LIVE_CONTROL "$LIVE"
# GUEST-03/05 live audio: the DSP driver's register state must fail on the muted control ROM and on the
# base ROM (whose shadow is the base extended block), so the audio assertions are non-vacuous.
expect_fail boot.live-audio SUPERFRIENDO_BOOT_LIVE "$LC"
expect_fail boot.live-audio SUPERFRIENDO_BOOT_LIVE "$NORMAL"
echo "FAIL-REASON: boot.cases-control-detected every case fails when its intended ROM is swapped for another"
exit 1
