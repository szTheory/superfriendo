#!/bin/bash
# checks/libretro-contract.sh - compare the exact optional module with a public-facade oracle.
set -u
LC_ALL=C
export LC_ALL

CONTROL=0
CASE=
if [ "${1:-}" = --control ]; then
  [ "$#" -eq 1 ] || { echo 'usage: libretro-contract.sh [--control]' >&2; exit 2; }
  CONTROL=1
elif [ "${1:-}" = --case ]; then
  [ "$#" -eq 2 ] || { echo 'usage: libretro-contract.sh [--case lifecycle|outputs]' >&2; exit 2; }
  case "$2" in
    lifecycle|outputs) CASE=$2 ;;
    *) echo 'usage: libretro-contract.sh [--case lifecycle|outputs]' >&2; exit 2 ;;
  esac
elif [ "$#" -ne 0 ]; then
  echo 'usage: libretro-contract.sh [--control] | [--case lifecycle|outputs]' >&2
  exit 2
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
for command_name in cmake clang lipo nm otool awk grep sed sort diff mktemp shasum; do
  command -v "$command_name" >/dev/null 2>&1 || {
    echo "ENV: libretro.contract requires '$command_name'" >&2
    exit 2
  }
done
[ -f "$ROOT/libretro/third_party/libretro.h" ] &&
[ -f "$ROOT/libretro/third_party/README.md" ] &&
[ -f "$ROOT/libretro/xkq_libretro.c" ] &&
[ -f "$ROOT/libretro/tests/mock_frontend.c" ] &&
[ -f "$ROOT/scripts/lib/ensure-s0-fixtures.sh" ] || {
  echo 'ENV: libretro.contract required source inputs are missing' >&2
  exit 2
}

TASK_OWNED_WORK=1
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
  WORK=$(mktemp -d "$TEMP_BASE/xkq-libretro-contract.XXXXXX") || {
    echo 'ENV: libretro.contract could not create task-owned temporary directory' >&2
    exit 2
  }
fi

cleanup() {
  status=$?
  trap - EXIT
  if [ "${TASK_OWNED_WORK:-0}" = 1 ] && [ -n "${WORK:-}" ] && [ -d "$WORK" ]; then
    rm -rf "$WORK" || status=2
  fi
  if [ -n "${WORK:-}" ] && [ -e "$WORK" ]; then
    echo 'CLEANUP-ERROR: task-owned libretro contract directory remains' >&2
    status=2
  else
    echo 'CLEANUP: task-owned libretro contract directory removed'
  fi
  exit "$status"
}
trap cleanup EXIT
WORK=$(cd "$WORK" && pwd -P) || { echo 'ENV: libretro.contract could not canonicalize task-owned directory' >&2; exit 2; }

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
PREPARED="$WORK/prepared"
mkdir "$PREPARED" || { echo 'ENV: libretro.contract could not create package preparation directory' >&2; exit 2; }

echo 'libretro-contract: preparing the normal relocated package and exact optional module'
if ! CHECK_OUT="$WORK" /bin/bash "$ROOT/checks/libretro-link.sh" --prepare "$PREPARED"; then
  echo 'FAIL-REASON: libretro.contract-package-preparation' >&2
  exit 1
fi
PREFIX="$PREPARED/moved-prefix"
MODULE="$PREPARED/module-build/xkq_libretro.dylib"
FAULT_MODULE="$PREPARED/module-build/xkq_libretro_fault.dylib"
MOCK="$PREPARED/module-build/xkq_libretro_mock"
RUNNER="$PREFIX/bin/xkq-run"
PROFILE="$PREFIX/share/xkq/profiles/s0-ntsc-lorom.profile"
MANIFEST="$PREFIX/share/xkq/package.sha256"
for prepared_file in "$MODULE" "$FAULT_MODULE" "$MOCK" "$RUNNER" "$PROFILE" "$MANIFEST"; do
  [ -f "$prepared_file" ] || { echo 'FAIL-REASON: libretro.contract-prepared-input-missing' >&2; exit 1; }
done
MODULE_SHA=$(shasum -a 256 "$MODULE" | awk '{print $1}') || exit 2
PACKAGE_MANIFEST_SHA=$(shasum -a 256 "$MANIFEST" | awk '{print $1}') || exit 2
printf 'ARTIFACT-IDENTITY: module_sha256=%s package_manifest_sha256=%s fixture_sha256=%s fixture_bytes=%s header_revision=%s header_sha256=%s\n' \
  "$MODULE_SHA" "$PACKAGE_MANIFEST_SHA" "$CONTENT_SHA" "$CONTENT_SIZE" \
  'ae22debd425c33fe355ac2e51d9a140d7e8b3fa6' '469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da'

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
  printf '%s\n' "$OUTPUT_RESULT" | grep -Fq 'CONTROL: wrong-format refusal result=descriptor output-unchanged=pass' || {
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

echo 'PASS: moved headless runner and exact module independently reproduced the S0 diagnostic signals'
