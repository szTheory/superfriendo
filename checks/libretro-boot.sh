#!/bin/bash
# checks/libretro-boot.sh - the exact Libretro module loads the original boot-envelope guest through the
# relocated package and delivers the guest report, machine progress, video frame, input mask and audio
# stream as separate observations, with a refused load leaving a live session intact and a per-signal
# changed-input control (BOOT-05, plan 24-05). The 121-frame boot-live guest (motion, colour, non-silent
# audio) and its static/muted boot-live-control are proven through the same exact module (W-1, plan 38-01).
# Usage: libretro-boot.sh [--control]
# Lane: owner-local (rung L4).
# Prerequisites: the pinned cc65 prefix (scripts/cc65-toolchain.sh --verify; absent -> exit 2 with the
# install command, never a skip), CMake, and a C17 compiler. The prepared package, module, fault module and
# mock live under a mktemp directory outside the repository; an in-repo scratch directory is refused with
# exit 2, and libretro-link.sh --prepare refuses a source-tree prepare directory.
# Reasons: libretro.boot-rom-build libretro.boot-rom-hash libretro.boot-package-preparation
#          libretro.boot-prepared-input-missing libretro.boot-mock-positive libretro.boot-guest-evidence
#          libretro.boot-status-evidence libretro.boot-video-evidence libretro.boot-input-evidence
#          libretro.boot-audio-evidence libretro.boot-refused-load-evidence libretro.boot-tested-module-changed
#          libretro.boot-frame-export-evidence
#          libretro.boot-frame-export-missing libretro.boot-frame-export-short
#          libretro.boot-frame-export-format libretro.boot-frame-export-vacuous
#          libretro.boot-frame-export-refused libretro.boot-frame-export-control-missed
#          libretro.boot-export-at
#          libretro.boot-export-at-missing libretro.boot-export-at-unreached
#          libretro.boot-export-at-malformed libretro.boot-export-at-refused-relative
#          libretro.boot-export-at-refused-repo libretro.boot-export-at-refused-symlink
#          libretro.boot-export-at-short libretro.boot-export-at-format
#          libretro.boot-audio-export
#          libretro.boot-audio-export-missing libretro.boot-audio-export-short
#          libretro.boot-audio-export-format libretro.boot-audio-export-refused
#          libretro.boot-audio-export-cap libretro.boot-audio-export-reject
#          libretro.boot-audio-isolation
#          libretro.boot-fault-line
#          libretro.boot-fault-absence
#          libretro.boot-unset-identity
#          libretro.boot-save-state
#          libretro.boot-save-state-setup
#          libretro.boot-save-state-tone libretro.boot-save-state-tone-setup
#          libretro.boot-save-state-tone-state libretro.boot-save-state-tone-audio
#          libretro.boot-save-state-tone-reload
#          libretro.boot-live-control
#          libretro.boot-live-colour libretro.boot-live-motion libretro.boot-live-tone
#          libretro.boot-control-not-detected libretro.boot-control-detected
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
# Ambient frame-export values must never write files during this check; only the export cases set them.
unset SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565
unset SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_AT
# Ambient audio-export values must never write a stream during this check either.
unset SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_S16LE
unset SUPERFRIENDO_LIBRETRO_AUDIO_EXPORT_RUNS
BD="$ROOT/fixtures/boot"
CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: libretro-boot.sh [--control]" >&2; exit 2 ;;
esac

TEMP_BASE=${TMPDIR:-/tmp}
[ -d "$TEMP_BASE" ] || { echo 'ENV: libretro.boot temporary base is unavailable' >&2; exit 2; }
W=$(mktemp -d "$TEMP_BASE/superfriendo-libretro-boot.XXXXXX") || {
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
  elif [ "${CONTROL_DETECTED:-0}" != 1 ]; then
    echo 'CLEANUP: task-owned libretro boot directory removed'
  fi
  if [ "${CONTROL_DETECTED:-0}" = 1 ]; then
    echo 'FAIL-REASON: libretro.boot-control-detected every boot signal, frame-export, frame-at, audio-export, save-state and live control failed for its intended reason'
  fi
  exit "$status"
}
trap cleanup EXIT

# ---- the scratch directory must be outside the repository (the row prepares and builds there)
W_REAL=$(cd "$W" && pwd -P) || { echo 'ENV: libretro.boot could not resolve its scratch directory' >&2; exit 2; }
case "$W_REAL/" in
  "$ROOT/"*) echo 'ENV: libretro.boot scratch must be outside the repository' >&2; exit 2 ;;
esac
W=$W_REAL

# The non-silent tone fixture is its own ledger-bound family (quick task 261217-081); generate it into scratch.
# shellcheck source=../scripts/lib/ensure-tone-fixtures.sh
. "$ROOT/scripts/lib/ensure-tone-fixtures.sh" || exit 2
ensure_tone_fixtures "$W" "$ROOT" || exit $?
TONE_IMG="$W/fixtures/s0-tone/diag-s0-tone.sfc"

# ---- pinned cc65 gate: absent means exit 2 with the install command, never a skip
/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --verify >/dev/null 2>"$W/cc65-verify.err"
vrc=$?
if [ "$vrc" != 0 ]; then
  cat "$W/cc65-verify.err" >&2
  echo "ENV: the pinned cc65 is not usable (exit $vrc); install it with: /bin/bash scripts/cc65-toolchain.sh --install" >&2
  exit 2
fi

# ---- build the pinned variant ROMs and verify their identity and the committed expectations
# The positive variants boot, boot-tile16, boot-mosaic and boot-live each have their own ROM pin; the exact
# module must deliver every one of them. The live guest (W-1) runs 121 frames; the base variants run 7. The
# static/muted boot-live-control ROM is built too (it has a recording but no expected-<v>.expect file).
# Controls stay ROM-only (boot-cases.sh).
VARIANTS="boot boot-tile16 boot-mosaic boot-live"
BUILD_VARIANTS="$VARIANTS boot-live-control"
pin_for() {
  case "$1" in
    boot) echo rom.sha256 ;;
    boot-tile16) echo rom-tile16.sha256 ;;
    boot-mosaic) echo rom-mosaic.sha256 ;;
    boot-live) echo rom-live.sha256 ;;
    boot-live-control) echo rom-live-control.sha256 ;;
  esac
}
for v in $BUILD_VARIANTS; do
  /bin/bash "$ROOT/scripts/build-boot.sh" --out "$W/$v" --variant "$v" >"$W/$v-build.log" 2>&1
  build_rc=$?
  if [ "$build_rc" -ne 0 ]; then
    cat "$W/$v-build.log" >&2
    if [ "$build_rc" -eq 2 ]; then
      echo 'ENV: libretro.boot ROM build could not run (missing C17 compiler or pinned cc65)' >&2
      exit 2
    fi
    echo "FAIL-REASON: libretro.boot-rom-build variant=$v" >&2
    exit 1
  fi
  vrom="$W/$v/boot-guest.sfc"
  want=$(cut -d' ' -f1 "$BD/$(pin_for "$v")")
  got=$(shasum -a 256 "$vrom" | cut -d' ' -f1)
  [ "$want" = "$got" ] || { echo "FAIL-REASON: libretro.boot-rom-hash $v built $got, pinned $want" >&2; exit 1; }
done
ROM="$W/boot/boot-guest.sfc"
/bin/bash "$ROOT/scripts/boot-expected.sh" --check
expected_rc=$?
if [ "$expected_rc" -eq 2 ]; then
  echo 'ENV: libretro.boot expected-data check could not run (missing C17 compiler)' >&2
  exit 2
fi
[ "$expected_rc" -eq 0 ] || exit 1
# The live expectation, pixel file and recording binding gate the 121-frame live run (W-1).
/bin/bash "$ROOT/scripts/boot-expected.sh" --check boot-live
live_expected_rc=$?
if [ "$live_expected_rc" -eq 2 ]; then
  echo 'ENV: libretro.boot live expected-data check could not run (missing C17 compiler)' >&2
  exit 2
fi
[ "$live_expected_rc" -eq 0 ] || exit 1
# The muted control has no expected-<v>.expect file; its committed recording still binds to the pin and model.
/bin/bash "$ROOT/scripts/boot-expected.sh" --check-recording boot-live-control
control_rec_rc=$?
if [ "$control_rec_rc" -eq 2 ]; then
  echo 'ENV: libretro.boot control recording check could not run (missing C17 compiler)' >&2
  exit 2
fi
[ "$control_rec_rc" -eq 0 ] || exit 1

# ---- prepare the relocated package, exact module and mock outside the source tree
PREPARED="$W/prepared"
mkdir -p "$PREPARED" || { echo 'ENV: libretro.boot could not create the preparation directory' >&2; exit 2; }
echo 'libretro-boot: preparing the relocated package and exact optional module'
CHECK_OUT="$W" /bin/bash "$ROOT/checks/libretro-link.sh" --prepare "$PREPARED"
link_rc=$?
if [ "$link_rc" -eq 2 ]; then
  echo 'ENV: libretro.boot package preparation could not run (missing tool or non-arm64 host)' >&2
  exit 2
fi
if [ "$link_rc" -ne 0 ]; then
  echo 'FAIL-REASON: libretro.boot-package-preparation' >&2
  exit 1
fi
MODULE="$PREPARED/module-build/superfriendo_libretro.dylib"
FAULT_MODULE="$PREPARED/module-build/superfriendo_libretro_fault.dylib"
MOCK="$PREPARED/module-build/superfriendo_libretro_mock"
for prepared_file in "$MODULE" "$FAULT_MODULE" "$MOCK"; do
  [ -f "$prepared_file" ] || { echo 'FAIL-REASON: libretro.boot-prepared-input-missing' >&2; exit 1; }
done
MODULE_SHA=$(shasum -a 256 "$MODULE" | awk '{print $1}') || exit 2
MODULE_SIZE=$(wc -c <"$MODULE" | tr -d '[:space:]') || exit 2

# ---- run the exact module over each positive variant and require all six signal markers per variant
for v in $VARIANTS; do
  echo "libretro-boot: variant=$v"
  if MOCK_RESULT=$("$MOCK" --case "$v" "$MODULE" "$FAULT_MODULE" "$W/$v/boot-guest.sfc" 2>&1); then
    printf '%s\n' "$MOCK_RESULT"
  else
    printf '%s\n' "$MOCK_RESULT" >&2
    echo "FAIL-REASON: libretro.boot-mock-positive variant=$v" >&2
    exit 1
  fi
  boot_index=1
  for boot_signal in guest status video input audio refused-load; do
    printf '%s\n' "$MOCK_RESULT" | grep -Fqx "ok $boot_index - libretro.boot-$boot_signal" || {
      echo "FAIL-REASON: libretro.boot-$boot_signal-evidence variant=$v" >&2
      exit 1
    }
    boot_index=$((boot_index + 1))
  done
done

# ---- static/muted control (W-1): the control ROM runs the same 121-frame session through the exact module.
# It must reproduce the direct-core report/progress/input/audio-count and whole last frame, deliver silence,
# and show no colour step or motion (the static OBJ pixel is unchanged across the frame pairs).
echo "libretro-boot: case=boot-live-control"
if MOCK_RESULT=$("$MOCK" --case boot-live-control "$MODULE" "$FAULT_MODULE" "$W/boot-live-control/boot-guest.sfc" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-live-control' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-live-control' || {
  echo 'FAIL-REASON: libretro.boot-live-control' >&2
  exit 1
}

# ---- save-state parity (VHA): the exact module returns 528476 for a loaded ROM-only LoROM machine,
# serializes the superfriendo-save-v1 header, refuses every reachable bad save state without changing the machine,
# and a serialize/unserialize round trip at an advance boundary reproduces four following frames' video
# and audio digests exactly. The battery profile keeps its raw SAVE_RAM route and is refused a snapshot.
if MOCK_RESULT=$("$MOCK" --case boot-save-state "$MODULE" "$FAULT_MODULE" "$ROM" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-save-state' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-save-state' || {
  echo 'FAIL-REASON: libretro.boot-save-state' >&2
  exit 1
}

# ---- non-silent tone save-state case (quick task 261217-081): the original APU guest through the exact module.
# Nonzero reference audio, the full post-restore serialized-byte identity, and post-reset ring zero with three-frame
# parity to a fresh load. The three state|audio|reload controls are proven in --control mode below.
if MOCK_RESULT=$("$MOCK" --case boot-save-state-tone "$MODULE" "$FAULT_MODULE" "$TONE_IMG" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-save-state-tone' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-save-state-tone' || {
  echo 'FAIL-REASON: libretro.boot-save-state-tone' >&2
  exit 1
}

# ---- frame export (OBS-01/OBS-02): the exact module writes frame 6 as a header plus 114,688 RGB565
# bytes into task-owned scratch; the mock validates the file, header, named pixels and both conversion
# paths. $ROM is the already-pinned base variant ROM built above.
mkdir -p "$W/export" || { echo 'ENV: libretro.boot could not create the export directory' >&2; exit 2; }
if MOCK_RESULT=$("$MOCK" --case boot-export "$MODULE" "$FAULT_MODULE" "$ROM" \
    "$W/export/frame.rgb565" "$W/refused/frame.rgb565" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-frame-export-evidence' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-frame-export' || {
  echo 'FAIL-REASON: libretro.boot-frame-export-evidence' >&2
  exit 1
}

# ---- frame-at export (CAP-01): the exact module writes each listed real-frame ordinal as the same
# 32-byte-header RGB565 file the legacy writer produces (3 -> frame 2, 7 -> frame 6), and no file for an
# unlisted ordinal.
mkdir -p "$W/export-at" || { echo 'ENV: libretro.boot could not create the export-at directory' >&2; exit 2; }
if MOCK_RESULT=$("$MOCK" --case boot-export-at "$MODULE" "$FAULT_MODULE" "$ROM" \
    "$W/export-at/frame" "3,7" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-export-at' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-export-at' || {
  echo 'FAIL-REASON: libretro.boot-export-at' >&2
  exit 1
}

# ---- audio export (CAP-02): the exact module appends one bounded raw S16LE stereo stream, capped at seven
# delivery runs, into task-owned scratch and finalises it on unload. The mock validates the file shape,
# the exact bytes of all seven frames, the cap line and unchanged delivery.
mkdir -p "$W/audio-export" || { echo 'ENV: libretro.boot could not create the audio-export directory' >&2; exit 2; }
if MOCK_RESULT=$("$MOCK" --case boot-audio-export "$MODULE" "$FAULT_MODULE" "$ROM" \
    "$W/audio-export/audio.s16le" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-audio-export' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-audio-export' || {
  echo 'FAIL-REASON: libretro.boot-audio-export' >&2
  exit 1
}

# ---- audio-isolation validity (AUD-04): the parameterized audio-isolation mock case over the boot guest at
# 7 runs and its hand-derived 3,341-sample total (98,801 + 6*357,368 = 2,243,009 clocks; floor(2,243,009 *
# 4000 / 2,684,659) = 3,341 stereo frames = 13,364 bytes). The dense 241-run isolation is an owner-local
# evidence run, not this row; this cheap call keeps the shared case from rotting.
mkdir -p "$W/audio-isolation" || { echo 'ENV: libretro.boot could not create the audio-isolation directory' >&2; exit 2; }
if MOCK_RESULT=$("$MOCK" --case audio-isolation "$MODULE" "$FAULT_MODULE" "$ROM" \
    "$W/audio-isolation/audio.s16le" 7 3341 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-audio-isolation' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.audio-isolation' || {
  echo 'FAIL-REASON: libretro.boot-audio-isolation' >&2
  exit 1
}
# Size-refusal control: EXPECTED_SAMPLES 3340 is one short of the hand-derived 3,341, so the case must exit 1
# with its own reason. The mock's raw FAIL-REASON is captured, never printed, so a passing run leaves no
# FAIL-REASON line for the inventory runner to mistake for a failure.
mkdir -p "$W/audio-isolation-size" || { echo 'ENV: libretro.boot could not create the audio-isolation-size directory' >&2; exit 2; }
AUDIO_ISOLATION_CONTROL=$("$MOCK" --case audio-isolation "$MODULE" "$FAULT_MODULE" "$ROM" \
  "$W/audio-isolation-size/audio.s16le" 7 3340 2>&1)
CONTROL_STATUS=$?
if [ "$CONTROL_STATUS" -ne 1 ] ||
   ! printf '%s\n' "$AUDIO_ISOLATION_CONTROL" | grep -Fqx 'FAIL-REASON: libretro.audio-isolation'; then
  echo 'FAIL-REASON: libretro.boot-control-not-detected signal=audio-isolation-size' >&2
  exit 1
fi
echo 'CONTROL: libretro.audio-isolation-size detected'

# ---- fault line (CAP-03): the exact module emits one deterministic superfriendo:fault line on the first fault
# through the shared record guard, and the pure formatter produces the exact bytes. The real advance-failure
# branch is not reachable without a guest fault, so the case drives the same guard/format/emit helper through
# the fault module's test-only hook.
if MOCK_RESULT=$("$MOCK" --case boot-fault-line "$MODULE" "$FAULT_MODULE" "$ROM" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-fault-line' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-fault-line' || {
  echo 'FAIL-REASON: libretro.boot-fault-line' >&2
  exit 1
}

# ---- fault absence (CAP-03): a clean run with every capture variable unset emits no superfriendo:fault line. This is
# the negative assertion beside the positive fault-line case.
if MOCK_RESULT=$("$MOCK" --case boot-fault-absence "$MODULE" "$FAULT_MODULE" "$ROM" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-fault-absence' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-fault-absence' || {
  echo 'FAIL-REASON: libretro.boot-fault-absence' >&2
  exit 1
}

# ---- unset identity (CAP-04): with every capture variable unset, a boot session writes no file, emits no
# capture or fault line, and delivers the standard video/audio/log sequence. A second session whose frame-at
# target is refused makes the same nonzero number of allocation attempts, proving the capture surface adds no
# allocation when unset. Identity is behavioural; no .dylib hash is compared.
mkdir -p "$W/unset-identity" || { echo 'ENV: libretro.boot could not create the unset-identity directory' >&2; exit 2; }
if MOCK_RESULT=$("$MOCK" --case boot-unset-identity "$MODULE" "$FAULT_MODULE" "$ROM" "$W/unset-identity" 2>&1); then
  printf '%s\n' "$MOCK_RESULT"
else
  printf '%s\n' "$MOCK_RESULT" >&2
  echo 'FAIL-REASON: libretro.boot-unset-identity' >&2
  exit 1
fi
printf '%s\n' "$MOCK_RESULT" | grep -Fqx 'ok 1 - libretro.boot-unset-identity' || {
  echo 'FAIL-REASON: libretro.boot-unset-identity' >&2
  exit 1
}

# ---- the tested module identity is unchanged by the case
MODULE_SHA_AFTER=$(shasum -a 256 "$MODULE" | awk '{print $1}') || exit 2
MODULE_SIZE_AFTER=$(wc -c <"$MODULE" | tr -d '[:space:]') || exit 2
if [ "$MODULE_SHA_AFTER" != "$MODULE_SHA" ] || [ "$MODULE_SIZE_AFTER" != "$MODULE_SIZE" ]; then
  echo 'FAIL-REASON: libretro.boot-tested-module-changed' >&2
  exit 1
fi

# ---- control mode: each signal must fail for its own reason, proving the assertion is not vacuous.
# `refused-load` flips the expected refusal codes; `refused-load-session` keeps them correct and corrupts one
# captured observation, so the live-session comparison itself must fail (both report libretro.boot-refused-load).
if [ "$CONTROL" = 1 ]; then
  for control_name in guest status video input audio refused-load refused-load-session; do
    case "$control_name" in
      refused-load-session) expect_reason=libretro.boot-refused-load ;;
      *) expect_reason=libretro.boot-$control_name ;;
    esac
    echo "libretro-boot: running the $control_name changed-expectation control"
    CONTROL_RESULT=$("$MOCK" --case boot-control "$MODULE" "$FAULT_MODULE" "$ROM" "$control_name" 2>&1)
    CONTROL_STATUS=$?
    # Print the per-signal evidence as CONTROL lines: the runner takes the first FAIL-REASON token from
    # the control log, so the only FAIL-REASON line must be the final control-detected token (the
    # libretro-contract convention). The raw mock output is still grepped below.
    printf '%s\n' "$CONTROL_RESULT" | sed 's/^FAIL-REASON: /CONTROL: /'
    if [ "$CONTROL_STATUS" -ne 1 ] ||
       ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx "FAIL-REASON: $expect_reason"; then
      echo "FAIL-REASON: libretro.boot-control-not-detected signal=$control_name" >&2
      exit 1
    fi
  done
  # Frame-export controls (OBS-02): each mutation runs in its own directory, so the positive case's
  # $W/export/frame.rgb565 is never visible and the missing control's absence assertion is unambiguous.
  for export_control in missing short format vacuous refused; do
    echo "libretro-boot: running the $export_control frame-export control"
    mkdir -p "$W/export-controls/$export_control" || {
      echo 'ENV: libretro.boot could not create an export-control directory' >&2
      exit 2
    }
    CONTROL_RESULT=$("$MOCK" --case boot-export-control "$MODULE" "$FAULT_MODULE" "$ROM" \
      "$W/export-controls/$export_control/frame.rgb565" "$export_control" 2>&1)
    CONTROL_STATUS=$?
    printf '%s\n' "$CONTROL_RESULT" | sed 's/^FAIL-REASON: /CONTROL: /'
    if [ "$CONTROL_STATUS" -ne 1 ] ||
       ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx \
         "FAIL-REASON: libretro.boot-frame-export-$export_control"; then
      echo "FAIL-REASON: libretro.boot-control-not-detected signal=frame-export-$export_control" >&2
      exit 1
    fi
  done
  # Frame-at controls (CAP-01): each bad request runs in its own directory. missing/unreached/malformed
  # must leave no file (malformed adds no capture log line); refused-relative/-repo/-symlink must be
  # refused before any create with delivery unchanged; short/format must fail the size/pixel assertions.
  for export_at_control in missing unreached malformed refused-relative refused-repo refused-symlink short format; do
    echo "libretro-boot: running the $export_at_control frame-at export control"
    mkdir -p "$W/export-at-controls/$export_at_control" || {
      echo 'ENV: libretro.boot could not create a frame-at control directory' >&2
      exit 2
    }
    CONTROL_RESULT=$("$MOCK" --case boot-export-at-control "$MODULE" "$FAULT_MODULE" "$ROM" \
      "$W/export-at-controls/$export_at_control/frame" "$export_at_control" 2>&1)
    CONTROL_STATUS=$?
    printf '%s\n' "$CONTROL_RESULT" | sed 's/^FAIL-REASON: /CONTROL: /'
    if [ "$CONTROL_STATUS" -ne 1 ] ||
       ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx \
         "FAIL-REASON: libretro.boot-export-at-$export_at_control"; then
      echo "FAIL-REASON: libretro.boot-control-not-detected signal=export-at-$export_at_control" >&2
      exit 1
    fi
  done
  # Audio-export controls (CAP-02): each control runs in its own directory. missing must leave no file and
  # no audio-export log line; short/format must fail the size/byte assertions; refused must be refused
  # before any create with delivery unchanged; cap must keep and finalise exactly the first two runs;
  # reject must keep the raw bytes although the frontend accepted nothing.
  for audio_control in missing short format refused cap reject; do
    echo "libretro-boot: running the $audio_control audio-export control"
    mkdir -p "$W/audio-export-controls/$audio_control" || {
      echo 'ENV: libretro.boot could not create an audio-export control directory' >&2
      exit 2
    }
    CONTROL_RESULT=$("$MOCK" --case boot-audio-export-control "$MODULE" "$FAULT_MODULE" "$ROM" \
      "$W/audio-export-controls/$audio_control/audio.s16le" "$audio_control" 2>&1)
    CONTROL_STATUS=$?
    printf '%s\n' "$CONTROL_RESULT" | sed 's/^FAIL-REASON: /CONTROL: /'
    if [ "$CONTROL_STATUS" -ne 1 ] ||
       ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx \
         "FAIL-REASON: libretro.boot-audio-export-$audio_control"; then
      echo "FAIL-REASON: libretro.boot-control-not-detected signal=audio-export-$audio_control" >&2
      exit 1
    fi
  done
  # Save-state controls (VHA): each mode flips exactly one expected value so the case must fail for its
  # own reason. A control that breaks setup exits 2, so it is never counted as detected.
  for save_state_control in size roundtrip battery refusal no-session; do
    echo "libretro-boot: running the $save_state_control save-state control"
    CONTROL_RESULT=$("$MOCK" --case boot-save-state-control "$MODULE" "$FAULT_MODULE" "$ROM" \
      "$save_state_control" 2>&1)
    CONTROL_STATUS=$?
    printf '%s\n' "$CONTROL_RESULT" | sed 's/^FAIL-REASON: /CONTROL: /'
    if [ "$CONTROL_STATUS" -ne 1 ] ||
       ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx \
         "FAIL-REASON: libretro.boot-save-state-$save_state_control"; then
      echo "FAIL-REASON: libretro.boot-control-not-detected signal=save-state-$save_state_control" >&2
      exit 1
    fi
  done
  # Tone save-state controls (261217-081): each mode flips exactly one expected value (state|audio|reload), so it
  # must fail with its own token; a control that breaks setup exits 2 and is never counted as detected.
  for tone_control in state audio reload; do
    echo "libretro-boot: running the $tone_control tone save-state control"
    CONTROL_RESULT=$("$MOCK" --case boot-save-state-tone-control "$MODULE" "$FAULT_MODULE" "$TONE_IMG" \
      "$tone_control" 2>&1)
    CONTROL_STATUS=$?
    printf '%s\n' "$CONTROL_RESULT" | sed 's/^FAIL-REASON: /CONTROL: /'
    if [ "$CONTROL_STATUS" -ne 1 ] ||
       ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx \
         "FAIL-REASON: libretro.boot-save-state-tone-$tone_control"; then
      echo "FAIL-REASON: libretro.boot-control-not-detected signal=save-state-tone-$tone_control" >&2
      exit 1
    fi
  done
  # Live controls (W-1): against the live ROM, each of live-colour/live-motion/live-tone flips exactly one
  # live expectation so the case must fail for its own named reason. The boot-live-control-control case runs
  # the static/muted control ROM with one equality inverted, so it must fail as libretro.boot-live-control.
  for live_control in live-colour live-motion live-tone; do
    echo "libretro-boot: running the $live_control live control"
    CONTROL_RESULT=$("$MOCK" --case boot-control "$MODULE" "$FAULT_MODULE" \
      "$W/boot-live/boot-guest.sfc" "$live_control" 2>&1)
    CONTROL_STATUS=$?
    printf '%s\n' "$CONTROL_RESULT" | sed 's/^FAIL-REASON: /CONTROL: /'
    if [ "$CONTROL_STATUS" -ne 1 ] ||
       ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx "FAIL-REASON: libretro.boot-$live_control"; then
      echo "FAIL-REASON: libretro.boot-control-not-detected signal=$live_control" >&2
      exit 1
    fi
  done
  echo "libretro-boot: running the boot-live-control-control"
  CONTROL_RESULT=$("$MOCK" --case boot-live-control-control "$MODULE" "$FAULT_MODULE" \
    "$W/boot-live-control/boot-guest.sfc" 2>&1)
  CONTROL_STATUS=$?
  printf '%s\n' "$CONTROL_RESULT" | sed 's/^FAIL-REASON: /CONTROL: /'
  if [ "$CONTROL_STATUS" -ne 1 ] ||
     ! printf '%s\n' "$CONTROL_RESULT" | grep -Fqx "FAIL-REASON: libretro.boot-live-control"; then
    echo 'FAIL-REASON: libretro.boot-control-not-detected signal=boot-live-control-control' >&2
    exit 1
  fi
  CONTROL_DETECTED=1
  exit 1
fi

echo "PASS: exact module delivered the boot-envelope guest report, progress, frame, input, audio, refused-load property, the 121-frame live guest's motion, colour and non-silent audio, the static/muted live control, ROM-only LoROM save-state round-trip parity and refusals, and the non-silent tone save-state byte-identity/post-reset parity case from the relocated package (module sha256=$MODULE_SHA bytes=$MODULE_SIZE)"
exit 0
