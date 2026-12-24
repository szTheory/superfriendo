#!/bin/bash
# checks/build-relocate.sh - relocated-prefix proof (D-01, research Pitfall 7).
# Builds and installs the plain library (CHECK_OUT/prefix-plain) and the sanitized library
# (CHECK_OUT/p1), MOVES p1 to CHECK_OUT/prefix-moved, builds the C consumer superfriendo-contract from the
# moved prefix only (find_package NO_DEFAULT_PATH), requires the imported library to lie under
# the moved prefix (relocate.not-under-prefix) and runs its smoke subcommand under ASan+UBSan
# (relocate.smoke). `--control` COPIES p1 instead of moving it and points the consumer at the
# original p1, so the under-prefix assertion must fail with relocate.not-under-prefix.
# Env (plan 01-07, used only by checks/poison-differential.sh): SUPERFRIENDO_POISON_PROBE=ON builds the poison probe
# variant (the facade skips its block zeroing, D-37b; the plain identity build is skipped), default OFF
# (production, D-07); SUPERFRIENDO_SRC_ROOT names the source tree to build from (default: the repo root).
# Needs CHECK_OUT/fixtures/diag-l0.bin from checks/gen-l0-repro.sh. Never sets detect_leaks=1
# (LeakSanitizer is unsupported on macOS; the counting allocator is the leak oracle).
set -u
LC_ALL=C; export LC_ALL
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner
if [ -z "${CHECK_BUILD_ID:-}" ]; then      # standalone default: first 16 hex of the tree hash
  TH=$(/bin/bash scripts/tree-hash.sh) || exit 2
  CHECK_BUILD_ID=$(printf '%s' "${TH%% *}" | cut -c1-16)
fi

PROBE=${SUPERFRIENDO_POISON_PROBE:-OFF}
case "$PROBE" in
  ON|OFF) ;;
  *) echo "SUPERFRIENDO_POISON_PROBE must be ON or OFF, got '$PROBE'" >&2; exit 2 ;;
esac
IMPL=${SUPERFRIENDO_CORE_IMPL:-c}
case "$IMPL" in
  c) ;;
  *) echo "SUPERFRIENDO_CORE_IMPL must be c (C17 with CMake), got '$IMPL'" >&2; exit 2 ;;
esac
SRC=${SUPERFRIENDO_SRC_ROOT:-$ROOT}
[ -f "$SRC/CMakeLists.txt" ] && [ -f "$SRC/consumer/CMakeLists.txt" ] || { echo "ENV: SUPERFRIENDO_SRC_ROOT '$SRC' holds no superfriendo source tree" >&2; exit 2; }
SRC=$(cd "$SRC" && pwd -P) || { echo "ENV: SUPERFRIENDO_SRC_ROOT '$SRC' cannot be resolved" >&2; exit 2; }

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: build-relocate.sh [--control]" >&2; exit 2 ;;
esac

command -v cmake >/dev/null 2>&1 || { echo "ENV: cmake not found; install CMake 3.25 or newer" >&2; exit 2; }
command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run checks/gen-l0-repro.sh first" >&2; exit 2; }

if [ "$CONTROL" = 1 ]; then W="$CHECK_OUT/relocate-control"; else W="$CHECK_OUT"; fi
mkdir -p "$W" || exit 2
SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"
# Output-directory independence (D-24): map the work dir out of every object and give archive
# members no mtime, so the plain libsuperfriendo.a is byte-identical across two output directories.
PMFLAGS="-ffile-prefix-map=$CHECK_OUT=check-out"
ZERO_AR_DATE=1; export ZERO_AR_DATE

step() {  # step LOGNAME FAIL-TOKEN CMD... : run quietly, show the log tail on failure
  local log="$W/$1.log" reason=$2
  shift 2
  if ! "$@" > "$log" 2>&1; then
    tail -n 15 "$log" >&2
    echo "FAIL-REASON: $reason $1 failed, log $log"
    exit 1
  fi
}

current_row_pass() {
  [ -n "${CHECK_RUN_ID:-}" ] && [ -f "${CHECK_RESULTS:-}" ] && \
    awk -F'\t' -v run="$CHECK_RUN_ID" -v id="$1" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"
}

sanitized_translation_unit() {
  local compile_db=$1 source=$2
  # found < 1: the source must be compiled at least once (audio_stats.c is compiled into both
  # superfriendo-replay and superfriendo-stream-export, so it has two entries); every entry that
  # exists must carry non-recovering ASan+UBSan (bad). A missing source or any unsanitized entry
  # still fails.
  awk -v wanted="$source" '
    /"command":/ { command = $0 }
    /"file":/ && index($0, wanted) {
      found++
      if (command !~ /-fsanitize=address,undefined/ || command !~ /-fno-sanitize-recover=all/) bad = 1
    }
    END { if (found < 1 || bad) exit 1 }
  ' "$compile_db"
}

# installed-runner.sh supplies this exact moved package for its copy/original-prefix control,
# avoiding a second sanitized package build. Direct --control calls without it retain the
# independent build-and-copy path below.
if [ "$CONTROL" = 1 ] && [ -n "${SUPERFRIENDO_CONTROL_SOURCE_PREFIX:-}" ]; then
  CONTROL_SOURCE=$(cd "$SUPERFRIENDO_CONTROL_SOURCE_PREFIX" 2>/dev/null && pwd -P) || {
    echo "FAIL-REASON: relocate.not-under-prefix missing same-run source package '$SUPERFRIENDO_CONTROL_SOURCE_PREFIX'"
    exit 1
  }
  [ "$CONTROL_SOURCE" = "$CHECK_OUT/prefix-moved" ] && [ -x "$CONTROL_SOURCE/bin/superfriendo-run" ] && \
    [ -s "$CONTROL_SOURCE/share/superfriendo/package.sha256" ] || {
      echo 'FAIL-REASON: relocate.not-under-prefix source package is not the current moved install'
      exit 1
    }
  rm -rf "$W/p1" "$W/prefix-moved" "$W/consumer-build"
  cp -R "$CONTROL_SOURCE" "$W/p1" || exit 2
  cp -R "$W/p1" "$W/prefix-moved" || exit 2
  step control-consumer-configure relocate.build cmake -S "$SRC/consumer" -B "$W/consumer-build" \
    -DSUPERFRIENDO_PREFIX="$W/p1" -DSUPERFRIENDO_BUILD_ID="$CHECK_BUILD_ID" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_C_FLAGS="$SAN $PMFLAGS"
  LOC=$(cat "$W/consumer-build/imported-location.txt" 2>/dev/null)
  case "$LOC" in
    "$W/prefix-moved"/*) echo 'FAIL-REASON: relocate.not-under-prefix copied/original-prefix control unexpectedly resolved under moved prefix'; exit 1 ;;
    "$W/p1"/*) echo "FAIL-REASON: relocate.not-under-prefix copied prefix remains at original path ($LOC)"; exit 1 ;;
    *) echo "FAIL-REASON: relocate.not-under-prefix control imported unexpected path '$LOC'"; exit 1 ;;
  esac
fi

# Library builds: plain (identity artifact) and sanitized (test lane), clean build dirs every run.
# A successful positive check may lend its sanitized CMake build to its control
# within this exact runner invocation. Reconfigure and rebuild it normally before
# a SEPARATE install: CMake still checks dependencies and flags, and the control
# still exercises the copy/wrong-prefix refusal. Never reuse across runs/trees or
# for alternate sources, poison probes, or standalone feedback checks.
SAN_BUILD="$W/lib-san"
RECEIPT="$CHECK_OUT/.superfriendo-relocate-receipt"
WANT_RECEIPT="${CHECK_RUN_ID:-} ${CHECK_TREE_SHA256:-}"
if [ "$CONTROL" = 1 ] && [ "$PROBE" = OFF ] && [ "$SRC" = "$ROOT" ] && [ "$IMPL" = c ] &&
   [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ] &&
   [ -f "$CHECK_OUT/lib-san/CMakeCache.txt" ] && [ -f "$RECEIPT" ] &&
   [ "$(cat "$RECEIPT")" = "$WANT_RECEIPT" ]; then
  SAN_BUILD="$CHECK_OUT/lib-san"
  echo "build-relocate: same-run sanitized build; reconfigure/rebuild before separate control install"
fi
[ "$CONTROL" != 0 ] || rm -f "$RECEIPT"
rm -rf "$W/lib-plain" "$W/lib-san" "$W/consumer-build" "$W/p1" "$W/prefix-moved" "$W/prefix-plain"
if [ "$CONTROL" = 0 ] && [ "$PROBE" = OFF ]; then
  step plain-configure relocate.build cmake -S "$SRC" -B "$W/lib-plain" -DCMAKE_C_FLAGS="$PMFLAGS" -DSUPERFRIENDO_POISON_PROBE=OFF -DSUPERFRIENDO_CORE_IMPL="$IMPL" -DSUPERFRIENDO_BUILD_ID="$CHECK_BUILD_ID"
  step plain-build relocate.build cmake --build "$W/lib-plain"
  step plain-install relocate.build cmake --install "$W/lib-plain" --prefix "$W/prefix-plain"
fi
echo "build-relocate: library configure SUPERFRIENDO_SANITIZE=ON -DSUPERFRIENDO_POISON_PROBE=$PROBE SUPERFRIENDO_CORE_IMPL=$IMPL"
step san-configure relocate.build cmake -S "$SRC" -B "$SAN_BUILD" -DSUPERFRIENDO_SANITIZE=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_C_FLAGS="$PMFLAGS" -DSUPERFRIENDO_POISON_PROBE="$PROBE" -DSUPERFRIENDO_CORE_IMPL="$IMPL" -DSUPERFRIENDO_BUILD_ID="$CHECK_BUILD_ID"
step san-build relocate.build cmake --build "$SAN_BUILD"
for source in replay.c recording.c sha256.c expect.c audio_stats.c; do
  if ! sanitized_translation_unit "$SAN_BUILD/compile_commands.json" "$SRC/consumer/$source"; then
    echo "FAIL-REASON: relocate.sanitizer-runner $source was not compiled with non-recovering ASan+UBSan"
    exit 1
  fi
done
step san-install relocate.build cmake --install "$SAN_BUILD" --prefix "$W/p1"

if [ "$CONTROL" = 1 ]; then
  cp -R "$W/p1" "$W/prefix-moved" || exit 2     # a COPY: the original prefix still exists
  CONSUMER_PREFIX="$W/p1"
else
  mv "$W/p1" "$W/prefix-moved" || exit 2        # a MOVE: the original prefix is gone
  [ ! -e "$W/p1" ] || { echo "FAIL-REASON: relocate.not-under-prefix p1 still exists after the move"; exit 1; }
  CONSUMER_PREFIX="$W/prefix-moved"
fi

if [ "$CONTROL" = 0 ] && [ "$PROBE" = OFF ] && [ "$SRC" = "$ROOT" ] && [ "$IMPL" = c ] && \
   current_row_pass gen-l0-repro && current_row_pass s0-source; then
  S0_BASE="$CHECK_OUT/fixtures/s0-source/run-a"
  [ -s "$S0_BASE/diag-s0-pass.sfc" ] && [ -s "$S0_BASE/diag-s0-fail.sfc" ] || {
    echo 'FAIL-REASON: relocate.consumer-fixtures current passing s0-source row has no PASS/FAIL images'
    exit 1
  }
  step consumer-configure relocate.build cmake -S "$SRC/consumer" -B "$W/consumer-build" \
    -DSUPERFRIENDO_PREFIX="$CONSUMER_PREFIX" -DSUPERFRIENDO_BUILD_ID="$CHECK_BUILD_ID" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_C_FLAGS="$SAN $PMFLAGS" -DSUPERFRIENDO_CONTENT="$FIX" \
    -DSUPERFRIENDO_S0_CONTENT="$S0_BASE/diag-s0-pass.sfc" \
    -DSUPERFRIENDO_S0_OTHER_CONTENT="$S0_BASE/diag-s0-fail.sfc"
else
  step consumer-configure relocate.build cmake -S "$SRC/consumer" -B "$W/consumer-build" \
    -DSUPERFRIENDO_PREFIX="$CONSUMER_PREFIX" -DSUPERFRIENDO_BUILD_ID="$CHECK_BUILD_ID" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_C_FLAGS="$SAN $PMFLAGS"
fi
LOC=$(cat "$W/consumer-build/imported-location.txt" 2>/dev/null)
case "$LOC" in
  "$W/prefix-moved"/*) ;;
  *) echo "FAIL-REASON: relocate.not-under-prefix imported library is '$LOC', expected under $W/prefix-moved"
     exit 1 ;;
esac
step consumer-build relocate.build cmake --build "$W/consumer-build"
for source in tests/contract.c replay.c stream_export.c admission.c observe.c audio_stats.c; do
  if ! sanitized_translation_unit "$W/consumer-build/compile_commands.json" "$SRC/consumer/$source"; then
    echo "FAIL-REASON: relocate.sanitizer-consumer $source was not compiled with non-recovering ASan+UBSan"
    exit 1
  fi
done

ASAN_OPTIONS=abort_on_error=1 "$W/consumer-build/superfriendo-contract" smoke --content "$FIX" > "$W/smoke.out" 2>&1
RC=$?
cat "$W/smoke.out"
if [ "$RC" != 0 ] || ! grep -qx 'SMOKE ticks=64 frames=16 events=0 video_frames=16 live_bytes=0' "$W/smoke.out"; then
  echo "FAIL-REASON: relocate.smoke exit $RC or unexpected SMOKE line"
  exit 1
fi
echo "build-relocate: consumer built from the moved prefix ($LOC) and smoke passed under ASan+UBSan"
if [ "$CONTROL" = 0 ] && [ "$PROBE" = OFF ] && [ "$SRC" = "$ROOT" ] && [ "$IMPL" = c ] &&
   [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ]; then
  printf '%s\n' "$WANT_RECEIPT" > "$RECEIPT" || exit 2
fi
