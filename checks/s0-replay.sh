#!/bin/bash
# checks/s0-replay.sh - installed, relocated consumer proof for the S0 guest report.
# The default guest stage reuses the established generated L0 prerequisite, builds original
# S0 images from source and installs/moves the library before invoking only superfriendo-contract.
# --control proves the positive audio oracle is active, then requires missing/truncated/count
# mutations to be rejected distinctly before checking the guest-failure negative control.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
START_SECONDS=$SECONDS
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

CONTROL=0
TAP_MODE=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  --frame-tap) TAP_MODE=1 ;;
  *) echo "usage: s0-replay.sh [--control|--frame-tap]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/superfriendo-contract"
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
L0="$CHECK_OUT/fixtures/diag-l0.bin"
S0_DIR="$CHECK_OUT/fixtures/s0"
REUSE_CURRENT_PREREQUISITES=0
current_row_pass() {
  [ -n "${CHECK_RUN_ID:-}" ] && [ -f "${CHECK_RESULTS:-}" ] && \
    awk -F'\t' -v run="$CHECK_RUN_ID" -v id="$1" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"
}
if [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ] && \
   current_row_pass gen-l0-repro && current_row_pass build-relocate && current_row_pass s0-source; then
  CURRENT_TREE=$(/bin/bash scripts/tree-hash.sh) || exit 2
  if [ "${CURRENT_TREE%% *}" = "$CHECK_TREE_SHA256" ] && \
     [ -s "$CHECK_OUT/fixtures/diag-l0.bin" ] && \
     [ -x "$CHECK_OUT/consumer-build/superfriendo-contract" ] && \
     [ -x "$CHECK_OUT/consumer-build/superfriendo-replay" ] && \
     [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-pass.sfc" ] && \
     [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-fail.sfc" ]; then
    S0_DIR="$CHECK_OUT/fixtures/s0-source/run-a"
    REUSE_CURRENT_PREREQUISITES=1
  fi
fi
PASS="$S0_DIR/diag-s0-pass.sfc"
FAIL="$S0_DIR/diag-s0-fail.sfc"
COPIER="$S0_DIR/diag-s0-copier.sfc"
NONPOW2="$S0_DIR/diag-s0-nonpow2.sfc"
AMBIG="$S0_DIR/diag-s0-region-ambiguous.sfc"
REGION_0D="$S0_DIR/diag-s0-region-0d.sfc"
TRUNCATED="$S0_DIR/diag-s0-truncated.sfc"
UNSUPPORTED_CHIP="$S0_DIR/diag-s0-unsupported-chip.sfc"
UNSUPPORTED_SRAM="$S0_DIR/diag-s0-unsupported-sram.sfc"
# Independent candidate times for seed 0123456789abcdef: V-Blank=46969,
# auto-read start=46969+384, and publication=46969+4608.
S0_VBLANK_CLOCK=46969
S0_AUTO_START=$((S0_VBLANK_CLOCK + 384))
S0_AUTO_END=$((S0_VBLANK_CLOCK + 4608))

if [ "$CONTROL" = 0 ] && [ "$TAP_MODE" = 0 ]; then
  if [ "$REUSE_CURRENT_PREREQUISITES" = 0 ]; then
    CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh || exit $?
    /bin/bash scripts/gen-s0.sh "$S0_DIR" || exit 2
    CHECK_OUT="$CHECK_OUT" CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/build-relocate.sh || exit $?
  fi
fi

# Cartridge guest images (plan 12-03): ensured UNGUARDED, outside the REUSE_CURRENT_PREREQUISITES block and outside the
# CONTROL condition, because the lane runs this row with REUSE_CURRENT_PREREQUISITES=1 (the S0 images are reused and the
# guarded block above never builds a cart image). The images come from CHECK_OUT, ledger-verified, never from the tree.
. "$ROOT/scripts/lib/ledger.sh" || exit 2
. "$ROOT/scripts/lib/ensure-s0-fixtures.sh" || exit 2
ensure_cart_fixtures "$CHECK_OUT" "$ROOT" || { echo 'FAIL-REASON: s0.cart-fixtures'; exit 2; }
CART_DIR="$CHECK_OUT/fixtures/cart-source/run-a"
[ -f "$CART_DIR/diag-hirom-pass.sfc" ] || { echo "ENV: $CART_DIR/diag-hirom-pass.sfc is missing" >&2; exit 2; }
[ -f "$CART_DIR/diag-sram-pass.sfc" ] || { echo "ENV: $CART_DIR/diag-sram-pass.sfc is missing" >&2; exit 2; }
[ -f "$CART_DIR/diag-sram-fail.sfc" ] || { echo "ENV: $CART_DIR/diag-sram-fail.sfc is missing" >&2; exit 2; }
[ -f "$CART_DIR/diag-hirom-fail.sfc" ] || { echo "ENV: $CART_DIR/diag-hirom-fail.sfc is missing" >&2; exit 2; }
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run checks/s0-replay.sh first" >&2; exit 2; }
[ -x "$REPLAY" ] || { echo "ENV: $REPLAY is missing; run checks/s0-replay.sh first" >&2; exit 2; }
[ -f "$L0" ] || { echo "ENV: $L0 is missing; run checks/s0-replay.sh first" >&2; exit 2; }
[ -f "$PASS" ] && [ -f "$FAIL" ] || { echo "ENV: generated S0 guests are missing; run checks/s0-replay.sh first" >&2; exit 2; }

# Derive additional loader refusals from the original source-owned PASS diagnostic. These mutations
# alter only the generated header bytes used by the loader; no external cartridge content is read.
dd if="$PASS" of="$TRUNCATED" bs=1 count=128 2>/dev/null || exit 2
cp "$PASS" "$UNSUPPORTED_CHIP" || exit 2
printf '\001' | dd of="$UNSUPPORTED_CHIP" bs=1 seek=32726 conv=notrunc 2>/dev/null || exit 2
cp "$PASS" "$UNSUPPORTED_SRAM" || exit 2
printf '\001' | dd of="$UNSUPPORTED_SRAM" bs=1 seek=32728 conv=notrunc 2>/dev/null || exit 2

# Build hash-bound recordings from the generated source-owned guests and exercise the installed
# headless runner. These records are output artifacts, never committed fixtures.
sha256_of() {  # sha256_of FILE : lowercase hex digest
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | cut -d' ' -f1
  else
    echo "ENV: no sha256 tool (shasum or sha256sum)" >&2
    exit 2
  fi
}

write_s0_recording() {  # write_s0_recording CONTENT STEM [END]
  local content=$1 stem=$2 end=${3:-12000} digest size
  digest=$(sha256_of "$content") || exit 2
  size=$(wc -c < "$content" | tr -d '[:space:]')
  printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=%s\n---\n' \
    "$digest" "$size" "$end" > "$S0_DIR/$stem.xkqr" || exit 2
}

write_s0_pad_recording() {  # write_s0_pad_recording CONTENT STEM END AT STATE
  local content=$1 stem=$2 end=$3 at=$4 state=$5
  write_s0_recording "$content" "$stem" "$end"
  printf 'at=%s port=0 state=%04x\n' "$at" "$state" >> "$S0_DIR/$stem.xkqr" || exit 2
}

run_installed_frame_tap() {
  # Independent candidate arithmetic for seed 0123456789abcdef: phase0 is 258567;
  # the first partial interval is 1364*262 - 258567 = 98801 master clocks.
  local out rc guest_ok=0 frame_ok=0
  write_s0_pad_recording "$PASS" frame-red 100000 "$((S0_AUTO_START - 1))" 0x0a52
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\nassert frame-count progress.frames == 1\nassert video-count video.frames == 1\nassert frame-width video.f0.w == 256\nassert frame-height video.f0.h == 224\n' \
    > "$S0_DIR/frame-red.expect" || exit 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/frame-red.xkqr" \
    --profile s0-ntsc-lorom --expect "$S0_DIR/frame-red.expect" 2>&1)
  rc=$?
  printf 'TAP version 13\n1..2\n'
  if printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK guest-verdict'; then
    guest_ok=1
    printf 'ok 1 - s0.guest-verdict\n'
  else
    printf 'not ok 1 - s0.guest-verdict\n'
  fi
  if [ "$rc" = 0 ] && printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK frame-count' && \
     printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK video-count' && \
     printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK frame-width' && \
     printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK frame-height' && \
     printf '%s\n' "$out" | grep -Fqx 'video.frame.0 width=256 height=224 stride=512 format=1 field=0 region=1 time_consumed=98801 bytes=114688'; then
    frame_ok=1
    printf 'ok 2 - s0.first-frame\n'
  else
    printf 'not ok 2 - s0.first-frame\n'
  fi
  printf '# installed-runner-exit=%s\n' "$rc"
  while IFS= read -r line; do printf '# %s\n' "$line"; done <<< "$out"
  [ "$guest_ok" = 1 ] && [ "$frame_ok" = 1 ]
}

if [ "$TAP_MODE" = 1 ]; then
  run_installed_frame_tap
  exit $?
fi

run_headless_guest() {  # run_headless_guest NAME CONTENT EXPECTATION EXPECTED(pass|fail)
  local name=$1 content=$2 expectation=$3 want=$4 out rc digest_lines digest_kinds
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$content" --recording "$S0_DIR/$name.xkqr" \
    --profile s0-ntsc-lorom --expect "$expectation" 2>&1)
  rc=$?
  printf '%s\n' "$out"
  printf '%s\n' "$out" > "$S0_DIR/$name.stdout" || return 2
  if [ "$want" = pass ]; then
    if [ "$rc" != 0 ] || [ "$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2)" != \
         "$(grep '^assert ' "$expectation" | cut -d' ' -f2)" ] || printf '%s\n' "$out" | grep -q '^ASSERT-FAIL '; then
      echo "FAIL-REASON: s0.assertions headless $name guest PASS was not asserted"
      return 1
    fi
    digest_lines=$(printf '%s\n' "$out" | grep '^digest\.' || true)
    digest_kinds=$(printf '%s\n' "$digest_lines" | sed 's/=.*//' | sort | tr '\n' ' ')
    if [ "$(printf '%s\n' "$digest_lines" | grep -Ec '^digest\.(progress|video|audio)=[0-9a-f]{64} \(repeatability observation\)$')" != 3 ] || \
       [ "$digest_kinds" != 'digest.audio digest.progress digest.video ' ]; then
      echo "FAIL-REASON: s0.digest-lines headless $name did not emit three separate observation digests"
      return 1
    fi
    if [ "$name" = headless-pass ] && \
       { ! printf '%s\n' "$out" | grep -qx 'progress.frames=0' || ! printf '%s\n' "$out" | grep -qx 'video.frames=0'; }; then
      echo "FAIL-REASON: s0.no-frame the short replay exposed a frame before the first wrap"
      return 1
    fi
    if ! printf '%s\n' "$out" | grep -qx 'ipl=clean-room-original' || \
       ! printf '%s\n' "$out" | grep -qx 'audio=dsp-model-native-32khz' || \
       ! printf '%s\n' "$out" | grep -qx 'apu-port-shortcut=none'; then
      echo "FAIL-REASON: s0.labels headless $name omitted diagnostic-only model labels"
      return 1
    fi
    LAST_ASSERT=$(printf '%s\n' "$out" | grep -n '^ASSERT-' | tail -n 1 | cut -d: -f1)
    FIRST_DIGEST=$(printf '%s\n' "$out" | grep -n '^digest\.' | head -n 1 | cut -d: -f1)
    if [ -z "$FIRST_DIGEST" ] || [ -z "$LAST_ASSERT" ] || [ "$LAST_ASSERT" -ge "$FIRST_DIGEST" ]; then
      echo "FAIL-REASON: s0.digest-lines headless $name printed a digest before its guest assertions"
      return 1
    fi
    echo "HEADLESS $name ok guest=PASS digests=progress,video,audio"
    return 0
  fi
  if [ "$rc" != 1 ] || ! printf '%s\n' "$out" | grep -qx 'FAIL-REASON: s0.assertions' || \
     printf '%s\n' "$out" | grep -q '^digest\.'; then
    echo "FAIL-REASON: s0.assertions headless $name guest FAIL did not stop before success digests"
    return 1
  fi
  echo "HEADLESS $name ok guest=FAIL no-success-digests"
}

run_headless_frame_intervals() {
  # Independent candidate arithmetic: phase0=258567, field=1364*262=357368;
  # frame boundaries are 98801 and 456169. floor(t*4000/2684659) gives cumulative
  # 147 and 679 at those boundaries and 744 at the observed progress clock 500008.
  local rec="$S0_DIR/frame-intervals.xkqr" exp="$S0_DIR/frame-intervals.expect" out rc
  write_s0_pad_recording "$PASS" frame-intervals 500000 "$((S0_AUTO_START - 1))" 0x0a52
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\nassert frame-count progress.frames == 2\nassert video-count video.frames == 2\nassert frame0-width video.f0.w == 256\nassert frame0-height video.f0.h == 224\nassert frame1-width video.f1.w == 256\nassert frame1-height video.f1.h == 224\nassert cumulative-progress-audio progress.audio_samples_total == 744\nassert cumulative-audio-chunks audio.samples_total == 744\n' > "$exp" || exit 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$rec" \
    --profile s0-ntsc-lorom --expect "$exp" 2>&1)
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 0 ] || [ "$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2)" != \
       "$(grep '^assert ' "$exp" | cut -d' ' -f2)" ] || printf '%s\n' "$out" | grep -q '^ASSERT-FAIL '; then
    echo "FAIL-REASON: s0.assertions the two-frame metadata expectations failed"
    return 1
  fi
  if ! printf '%s\n' "$out" | grep -Fqx \
      'video.frame.0 width=256 height=224 stride=512 format=1 field=0 region=1 time_consumed=98801 bytes=114688' || \
     ! printf '%s\n' "$out" | grep -Fqx \
      'video.frame.1 width=256 height=224 stride=512 format=1 field=0 region=1 time_consumed=357368 bytes=114688'; then
    echo "FAIL-REASON: s0.frame-metadata exact boundary interval or descriptor differed from the independent expectation"
    return 1
  fi
  if ! printf '%s\n' "$out" | grep -Fqx \
      'audio.frame.0 observed=147 expected=147 observed_cumulative=147 expected_cumulative=147 interval_clocks=98801 boundary_clock=98801 progress_ticks=98816 progress_samples=147 after_boundary_samples=0 overshoot_clocks=15' || \
     ! printf '%s\n' "$out" | grep -Fqx \
      'audio.frame.1 observed=532 expected=532 observed_cumulative=679 expected_cumulative=679 interval_clocks=357368 boundary_clock=456169 progress_ticks=456184 progress_samples=679 after_boundary_samples=0 overshoot_clocks=15' || \
     ! printf '%s\n' "$out" | grep -Fqx 'audio.bytes_total=2976'; then
    echo "FAIL-REASON: s0.audio-count frame-boundary, cumulative byte or exact-silence evidence differed"
    return 1
  fi
  echo 'HEADLESS frame-intervals ok frames=2 first=98801 subsequent=357368 clocks region=NTSC'
}

run_zero_audio_chunk() {
  local exp="$S0_DIR/zero-audio.expect" out rc marker marker_count
  # Request one clock beyond the passing 500,000-clock replay. Instruction-atomic
  # progress ends at 500,008, before the independent 745th-sample boundary at 500,018.
  write_s0_pad_recording "$PASS" zero-audio 500001 "$((S0_AUTO_START - 1))" 0x0a52
  printf 'assert zero-guest guest.report.verdict == 0x600d\nassert zero-progress progress.audio_samples_total == 744\nassert zero-total audio.samples_total == 744\nassert zero-chunks audio.chunks >= 1\n' \
    > "$exp" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/zero-audio.xkqr" \
    --profile s0-ntsc-lorom --expect "$exp" 2>&1)
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 0 ] || [ "$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2)" != \
       "$(grep '^assert ' "$exp" | cut -d' ' -f2)" ] || \
     ! printf '%s\n' "$out" | grep -Fqx 'audio.bytes_total=2976' || \
     ! printf '%s\n' "$out" | grep -Eq '^audio.zero-chunk chunk=[0-9]+ samples=0 bytes=0 time_consumed=[0-9]+ ticks=[0-9]+$'; then
    echo 'FAIL-REASON: s0.audio-count zero-sample advance did not return one valid empty chunk after the completed diagnostic'
    return 1
  fi
  echo 'S0-AUDIO zero-sample advance ok guest=PASS empty-chunk=observed'

  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/zero-audio.xkqr" \
    --profile s0-ntsc-lorom --expect "$exp" --test-audio-mutation zero-null 2>&1)
  rc=$?
  marker='AUDIO-OBSERVED zero-null data=NULL bytes=0 samples=0 accepted=1'
  marker_count=$(printf '%s\n' "$out" | grep -Fxc "$marker" || true)
  if [ "$rc" != 0 ] || [ "$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2)" != \
       "$(grep '^assert ' "$exp" | cut -d' ' -f2)" ] || \
     ! printf '%s\n' "$out" | grep -Fqx 'audio.bytes_total=2976' || \
     ! printf '%s\n' "$out" | grep -Eq '^audio.zero-chunk chunk=[0-9]+ samples=0 bytes=0 time_consumed=[0-9]+ ticks=[0-9]+$' || \
     [ "$marker_count" != 1 ]; then
    printf '%s\n' "$out"
    echo 'FAIL-REASON: s0.audio-count valid zero-sample chunk with NULL payload was rejected or not observed'
    return 1
  fi
  printf '%s\n' "$marker"
  echo 'S0-AUDIO-CONTROL zero-null ok reason=zero-sample-null-payload'
}

run_audio_controls() {
  local mutation reason out rc
  for mutation in missing truncated count nonsilent; do
    reason="s0.audio-$mutation"
    out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/frame-intervals.xkqr" \
      --profile s0-ntsc-lorom --expect "$S0_DIR/frame-intervals.expect" \
      --test-audio-mutation "$mutation" 2>&1)
    rc=$?
    if [ "$rc" != 1 ] || ! printf '%s\n' "$out" | grep -Fqx "FAIL-REASON: $reason" || \
       printf '%s\n' "$out" | grep -q '^digest\.'; then
      printf '%s\n' "$out" | sed '/^FAIL-REASON: /d' >&2
      echo "FAIL-REASON: s0.assertions audio oracle did not reject injected $mutation output (expected $reason)"
      return 1
    fi
    printf 'S0-AUDIO-CONTROL %s ok reason=%s\n' "$mutation" "$reason"
  done

  # The audio instrument must not be combinable with the silence-gate mutation: usage refusal, exit 2, no AUDIO-STATS line.
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/frame-intervals.xkqr" \
    --profile s0-ntsc-lorom --expect "$S0_DIR/frame-intervals.expect" \
    --test-audio-mutation nonsilent --audio-stats 2>&1)
  rc=$?
  if [ "$rc" != 2 ] || ! printf '%s\n' "$out" | grep -q '^usage:' || \
     printf '%s\n' "$out" | grep -q '^AUDIO-STATS '; then
    printf '%s\n' "$out" >&2
    echo 'FAIL-REASON: s0.assertions audio-stats plus mutation was not refused with usage exit 2'
    return 1
  fi
  echo 'S0-AUDIO-CONTROL nonsilent-audio-stats-refused ok'
}

run_headless_video_guest() {  # NAME CONTENT VERDICT
  local name=$1 content=$2 verdict=$3 output_stem="graphics-$1" exp out rc
  write_s0_pad_recording "$content" "$output_stem" 500000 "$((S0_AUTO_START - 1))" 0x0a52
  exp="$S0_DIR/$output_stem.expect"
  if [ "$name" = pass ]; then
    printf 'assert guest-verdict guest.report.verdict == 0x%s\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\nassert video-count video.frames == 2\nassert frame-width video.f1.w == 256\nassert frame-height video.f1.h == 224\nassert ppu-green video.f0.px(0,0) == 0x03e0\nassert pass-p video.f1.px(3,0) == 0x03e0\nassert pass-a video.f1.px(9,1) == 0x03e0\nassert pass-s video.f1.px(18,0) == 0x03e0\nassert cpu-oracle video.f1.px(33,0) == 0x03e0\nassert pass-background video.f1.px(7,0) == 0\n' \
      "$verdict" > "$exp" || return 2
  else
    printf 'assert guest-verdict guest.report.verdict == 0x%s\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\nassert video-count video.frames == 2\nassert frame-width video.f1.w == 256\nassert frame-height video.f1.h == 224\nassert fail-f video.f1.px(3,0) == 0x001f\nassert fail-i video.f1.px(18,0) == 0x001f\nassert fail-l video.f1.px(27,6) == 0x001f\nassert cpu-oracle video.f1.px(33,0) == 0x001f\nassert fail-background video.f1.px(7,0) == 0\n' \
      "$verdict" > "$exp" || return 2
  fi
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$content" --recording "$S0_DIR/$output_stem.xkqr" \
    --profile s0-ntsc-lorom --expect "$exp" 2>&1)
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 0 ] || [ "$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2)" != \
       "$(grep '^assert ' "$exp" | cut -d' ' -f2)" ] || printf '%s\n' "$out" | grep -q '^ASSERT-FAIL '; then
    echo "FAIL-REASON: s0.assertions $name guest verdict or raw-pixel expectations failed"
    return 1
  fi
  if ! printf '%s\n' "$out" | grep -Fqx \
      'video.frame.0 width=256 height=224 stride=512 format=1 field=0 region=1 time_consumed=98801 bytes=114688' || \
     ! printf '%s\n' "$out" | grep -Fqx \
      'video.frame.1 width=256 height=224 stride=512 format=1 field=0 region=1 time_consumed=357368 bytes=114688'; then
    echo "FAIL-REASON: s0.frame-metadata $name raw dimensions, stride or byte count differed"
    return 1
  fi
  if [ "$name" = fail ]; then
    printf '%s\n' "$out" > "$S0_DIR/headless-fail-report.stdout" || return 2
  fi
  echo "HEADLESS graphics-$name ok verdict=0x$verdict raw-pixels=independently-asserted"
}

run_wrong_video_glyph_control() {
  local exp="$S0_DIR/graphics-wrong-glyph.expect" out rc
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert wrong-glyph video.f1.px(3,0) == 0x001f\n' > "$exp" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/graphics-pass.xkqr" \
    --profile s0-ntsc-lorom --expect "$exp" 2>&1)
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 1 ] || ! printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK guest-verdict' || \
     ! printf '%s\n' "$out" | grep -Fqx 'ASSERT-FAIL wrong-glyph' || \
     ! printf '%s\n' "$out" | grep -Fqx 'assert-detail wrong-glyph video.f1.px(3,0) got 992 expected == 31' || \
     ! printf '%s\n' "$out" | grep -Fqx 'FAIL-REASON: s0.assertions' || printf '%s\n' "$out" | grep -q '^digest\.'; then
    echo 'FAIL-REASON: s0.video-control wrong expected glyph did not fail independently of the PASS report'
    return 1
  fi
  echo 'S0-CONTROL wrong-video-glyph ok guest=PASS video=wrong-color-rejected'
}

run_dma_controls() {
  local control_dir="$S0_DIR/dma-count-control" exp out rc bad_content
  write_s0_pad_recording "$PASS" dma-held 50000 "$((S0_AUTO_START - 1))" 0x0a52
  exp="$S0_DIR/dma-held.expect"
  printf 'assert dma-not-resumed guest.report.verdict == 0\nassert dma-held-time progress.ticks >= 50000\nassert dma-input-event progress.events_applied == 1\n' > "$exp" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/dma-held.xkqr" \
    --profile s0-ntsc-lorom --expect "$exp" 2>&1)
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 0 ] || ! printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK dma-not-resumed' || \
     ! printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK dma-held-time' || \
     ! printf '%s\n' "$out" | grep -Fqx 'ASSERT-OK dma-input-event'; then
    echo 'FAIL-REASON: s0.assertions CPU resumed before the guest DMA hold completed'
    return 1
  fi
  printf 'assert dma-time-too-short progress.ticks >= 60000\n' >> "$exp" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/dma-held.xkqr" \
    --profile s0-ntsc-lorom --expect "$exp" 2>&1)
  rc=$?
  if [ "$rc" != 1 ] || ! printf '%s\n' "$out" | grep -Fqx 'ASSERT-FAIL dma-time-too-short' || \
     ! printf '%s\n' "$out" | grep -Fqx 'FAIL-REASON: s0.assertions'; then
    echo 'FAIL-REASON: s0.assertions DMA time control did not reject its impossible threshold'
    return 1
  fi
  echo 'S0-CONTROL dma-time ok guest-held-before-pass=1 wrong-threshold-rejected=1'

  mkdir -p "$control_dir/images" || return 2
  sed 's/^dma_expected_tile_bytes=64$/dma_expected_tile_bytes=63/' \
    "$ROOT/fixtures/s0/diag-s0.spec" > "$control_dir/diag-s0-count-control.spec" || return 2
  clang -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$control_dir/gen-s0" \
    "$ROOT/tools/gen-s0.c" || return 2
  "$control_dir/gen-s0" "$control_dir/diag-s0-count-control.spec" "$control_dir/images" || return 2
  bad_content="$control_dir/images/diag-s0-pass.sfc"
  [ -f "$bad_content" ] || { echo 'ENV: DMA count control guest image is missing' >&2; return 2; }
  write_s0_pad_recording "$bad_content" dma-count-control 90000 "$((S0_AUTO_START - 1))" 0x0a52
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\n' \
    > "$control_dir/expect" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$bad_content" \
    --recording "$S0_DIR/dma-count-control.xkqr" --profile s0-ntsc-lorom \
    --expect "$control_dir/expect" 2>&1)
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 1 ] || \
     ! printf '%s\n' "$out" | grep -Fqx 'ASSERT-FAIL guest-verdict' || \
     ! printf '%s\n' "$out" | grep -Fqx 'assert-detail guest-verdict guest.report.verdict got 57005 expected == 24589' || \
     ! printf '%s\n' "$out" | grep -Fqx 'FAIL-REASON: s0.assertions' || printf '%s\n' "$out" | grep -q '^digest\.'; then
    echo 'FAIL-REASON: s0.assertions DMA count control did not reject the guest at runtime'
    return 1
  fi
  echo 'S0-CONTROL dma-count ok wrong-expected-count=63 guest-fail=1 reason=s0.assertions'
}

run_pad_capture_case() {  # NAME STEM AT STATE VERDICT FAILURES MANUAL AUTO EVENTS
  local name=$1 stem=$2 at=$3 state=$4 verdict=$5 failures=$6 manual=$7 auto=$8 events=$9
  local exp="$S0_DIR/$stem.expect" out rc ids
  write_s0_pad_recording "$PASS" "$stem" 90000 "$at" "$state"
  printf 'assert guest-verdict guest.report.verdict == 0x%s\nassert guest-failures guest.report.failure_bits == %s\nassert guest-manual guest.report.manual_input == 0x%s\nassert guest-auto guest.report.auto_input == 0x%s\nassert input-events progress.events_applied == %s\n' \
    "$verdict" "$failures" "$manual" "$auto" "$events" > "$exp" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/$stem.xkqr" \
    --profile s0-ntsc-lorom --expect "$exp" 2>&1)
  rc=$?
  ids=$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2 || true)
  if [ "$rc" != 0 ] || [ "$ids" != "$(grep '^assert ' "$exp" | cut -d' ' -f2)" ] || \
     printf '%s\n' "$out" | grep -q '^ASSERT-FAIL ' || printf '%s\n' "$out" | grep -q '^FAIL-REASON: ' || \
     [ "$(printf '%s\n' "$out" | grep -Ec '^digest\.(progress|video|audio)=[0-9a-f]{64} \(repeatability observation\)$')" != 3 ]; then
    printf '%s\n' "$out"
    echo "FAIL-REASON: s0.pad-input $name expected guest=$verdict failure=$failures manual=$manual auto=$auto events=$events"
    return 1
  fi
  printf 'S0-INPUT %s at=%s state=%s guest=%s manual=%s auto=%s events=%s\n' \
    "$name" "$at" "$state" "$verdict" "$manual" "$auto" "$events"
}

run_pad_input_controls() {
  local expect="$S0_DIR/pad-capture.expect" out rc
  run_pad_capture_case auto-before-start pad-auto-before "$((S0_AUTO_START - 1))" 0x0a52 600d 0 0a52 0a52 1 || return $?
  run_pad_capture_case auto-at-start pad-auto-at "$S0_AUTO_START" 0x0a52 600d 0 0a52 0a52 1 || return $?
  run_pad_capture_case auto-after-start pad-auto-after "$((S0_AUTO_START + 1))" 0x0a52 dead 1 0a52 0000 1 || return $?
  run_pad_capture_case busy-before-end pad-busy-before "$((S0_AUTO_END - 1))" 0x0123 dead 1 0123 0000 1 || return $?
  run_pad_capture_case busy-at-end pad-busy-at "$S0_AUTO_END" 0x0123 dead 1 0123 0000 1 || return $?
  run_pad_capture_case busy-after-end pad-busy-after "$((S0_AUTO_END + 1))" 0x0123 dead 1 0123 0000 1 || return $?
  run_pad_capture_case wrong-state pad-wrong-state "$((S0_AUTO_START - 1))" 0x0a50 dead 1 0a50 0a50 1 || return $?

  write_s0_recording "$PASS" pad-absent 90000
  printf 'assert guest-verdict guest.report.verdict == 0xdead\nassert guest-failures guest.report.failure_bits == 1\nassert guest-manual guest.report.manual_input == 0\nassert guest-auto guest.report.auto_input == 0\nassert input-events progress.events_applied == 0\n' \
    > "$expect" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/pad-absent.xkqr" \
    --profile s0-ntsc-lorom --expect "$expect" 2>&1)
  rc=$?
  if [ "$rc" != 0 ] || [ "$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2)" != \
       "$(grep '^assert ' "$expect" | cut -d' ' -f2)" ]; then
    printf '%s\n' "$out"
    echo 'FAIL-REASON: s0.pad-input absent input was not rejected by the guest captures'
    return 1
  fi
  echo 'S0-INPUT absent-event guest=dead manual=0000 auto=0000 events=0'

  # The first advance requests target 1364. At=1365 is accepted from the
  # runner's 256-clock input lookahead and the whole guest later reports it.
  write_s0_pad_recording "$PASS" pad-lookahead 90000 1365 0x0a52
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\n' \
    > "$expect" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/pad-lookahead.xkqr" \
    --profile s0-ntsc-lorom --expect "$expect" 2>&1)
  rc=$?
  if [ "$rc" != 0 ] || [ "$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2)" != \
       "$(grep '^assert ' "$expect" | cut -d' ' -f2)" ]; then
    printf '%s\n' "$out"
    echo 'FAIL-REASON: s0.pad-input lookahead event did not reach both guest capture paths'
    return 1
  fi
  echo 'S0-INPUT lookahead at=1365 first-requested-target=1364 guest=600d manual=0a52 auto=0a52 events=1'

  # end=1366 leaves one instruction-atomic advance from requested target 1364;
  # the event at 1365 is inside its actual overshoot, with a zero-initialized report.
  write_s0_pad_recording "$PASS" pad-overshoot 1366 1365 0x0001
  printf 'assert pre-capture guest.report.verdict == 0\nassert input-events progress.events_applied == 1\nassert overshot progress.ticks >= 1366\nassert overshoot-delta progress.time_consumed >= 1366\n' \
    > "$expect" || return 2
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$S0_DIR/pad-overshoot.xkqr" \
    --profile s0-ntsc-lorom --expect "$expect" 2>&1)
  rc=$?
  if [ "$rc" != 0 ] || [ "$(printf '%s\n' "$out" | grep '^ASSERT-OK ' | cut -d' ' -f2)" != \
       "$(grep '^assert ' "$expect" | cut -d' ' -f2)" ]; then
    printf '%s\n' "$out"
    echo 'FAIL-REASON: s0.pad-input event did not apply during the requested-target overshoot'
    return 1
  fi
  printf '%s\n' "$out" | grep -E '^(recording.requested_end|progress.(ticks|events_applied|time_consumed)|ASSERT-OK)'
  echo 'S0-INPUT overshoot at=1365 requested-end=1366 actual-progress-proven=1 events=1'
}

run_s0_expected_failure() {  # CASE REASON [OTHER_CONTENT]
  local case_name=$1 reason=$2 other_content=${3:-} out rc
  if [ -n "$other_content" ]; then
    out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$case_name" --content "$PASS" \
      --other-content "$other_content" --expect-fail "$reason" 2>&1)
  else
    out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$case_name" --content "$PASS" \
      --expect-fail "$reason" 2>&1)
  fi
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 0 ] || ! printf '%s\n' "$out" | grep -Fq "EXPECTED-FAIL: $reason " || \
     printf '%s\n' "$out" | grep -q '^FAIL-REASON:'; then
    echo "FAIL-REASON: s0.controls $case_name did not reach expected rejection reason=$reason"
    return 1
  fi
  printf 'S0-CONTROL %s ok reason=%s\n' "$case_name" "$reason"
}

# run_s0_cart_expected_failure NAME REASON CONTENT [OTHER]: like run_s0_expected_failure for a case that is fed its own
# image (the cart cases are not S0 PASS-image cases). The optional OTHER argument is for plan 12-05.
run_s0_cart_expected_failure() {
  local case_name=$1 reason=$2 content=$3 other_content=${4:-} out rc
  if [ -n "$other_content" ]; then
    out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$case_name" --content "$content" \
      --other-content "$other_content" --expect-fail "$reason" 2>&1)
  else
    out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$case_name" --content "$content" \
      --expect-fail "$reason" 2>&1)
  fi
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 0 ] || ! printf '%s\n' "$out" | grep -Fq "EXPECTED-FAIL: $reason " || \
     printf '%s\n' "$out" | grep -q '^FAIL-REASON:'; then
    echo "FAIL-REASON: s0.controls $case_name did not reach expected rejection reason=$reason"
    return 1
  fi
  printf 'S0-CONTROL %s ok reason=%s\n' "$case_name" "$reason"
}

if [ "$CONTROL" = 1 ]; then
  # Establish a non-vacuous positive oracle with real audio/frame observations before mutations.
  run_headless_frame_intervals || exit 2
  run_zero_audio_chunk || exit 2
  run_audio_controls || exit 2
  run_s0_expected_failure stream-alias-control s0.view-state || exit 2
  run_s0_expected_failure state-change-control s0.assertions "$FAIL" || exit 2
  run_s0_expected_failure allocation-create-skipped-control s0.assertions || exit 2
  run_s0_expected_failure allocation-load-skipped-control s0.assertions "$FAIL" || exit 2
  run_s0_expected_failure create-cart-profiles-old-supported-control s0.assertions || exit 2
  run_s0_cart_expected_failure hirom-guest-wrong-expectation-control s0.assertions "$CART_DIR/diag-hirom-fail.sfc" || exit 2
  run_s0_cart_expected_failure sram-power-cycle-wrong-expectation-control s0.assertions "$CART_DIR/diag-sram-pass.sfc" || exit 2
  run_s0_cart_expected_failure sram-wrong-size-files-wrong-id-control s0.assertions "$CART_DIR/diag-sram-pass.sfc" || exit 2
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-guest --content "$FAIL" --expect pass 2>&1)
  RC=$?
  printf '%s\n' "$OUT"
  if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: s0.assertions '; then
    echo "S0-CONTROL guest-fail-wrong-expectation ok reason=s0.assertions"
    exit 1
  fi
  echo "FAIL-REASON: s0.assertions impossible PASS expectation was accepted or failed for the wrong reason"
  exit 2
fi

write_s0_pad_recording "$PASS" headless-pass 90000 "$((S0_AUTO_START - 1))" 0x0a52
write_s0_pad_recording "$FAIL" headless-fail 90000 "$((S0_AUTO_START - 1))" 0x0a52
printf 'assert report-version guest.report.version == 1\nassert guest-verdict guest.report.verdict == 0x600d\nassert guest-failures guest.report.failure_bits == 0\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\nassert guest-event-order guest.report.event_flags == 2\nassert guest-nmi-count guest.report.nmi_count == 1\nassert guest-irq-count guest.report.irq_count == 1\nassert requested-progress progress.ticks >= 90000\n' \
  > "$S0_DIR/headless-pass.expect" || exit 2
cp "$S0_DIR/headless-pass.expect" "$S0_DIR/headless-fail.expect" || exit 2
run_headless_guest headless-pass "$PASS" "$S0_DIR/headless-pass.expect" pass || exit 1
run_headless_guest headless-fail "$FAIL" "$S0_DIR/headless-fail.expect" fail || exit 1
run_headless_frame_intervals || exit 1
run_zero_audio_chunk || exit 1
run_headless_video_guest pass "$PASS" 600d || exit 1
run_headless_video_guest fail "$FAIL" dead || exit 1
run_wrong_video_glyph_control || exit 1
run_dma_controls || exit 1
run_pad_input_controls || exit 1

run_refusal_control() {  # run_refusal_control NAME REASON RECORDING EXPECTATION_PATH_OR_DASH
  local name=$1 reason=$2 recording=$3 expectation=$4 out rc
  if [ "$expectation" = "-" ]; then
    out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$recording" \
      --profile s0-ntsc-lorom --expect-refusal "$reason" 2>&1)
  else
    out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" --recording "$recording" \
      --profile s0-ntsc-lorom --expect "$expectation" --expect-refusal "$reason" 2>&1)
  fi
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 0 ] || ! printf '%s\n' "$out" | grep -Fqx "REFUSED: $reason" || \
     printf '%s\n' "$out" | grep -q '^digest\.'; then
    echo "FAIL-REASON: s0.controls $name expected refusal=$reason exit=0"
    return 1
  fi
  printf 'S0-CONTROL %s ok refusal=%s\n' "$name" "$reason"
}

run_assertion_control() {  # run_assertion_control NAME EXPECTATION FAILED_ASSERTION
  local name=$1 expectation=$2 failed=$3 out rc
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS" \
    --recording "$S0_DIR/headless-pass.xkqr" --profile s0-ntsc-lorom --expect "$expectation" 2>&1)
  rc=$?
  printf '%s\n' "$out"
  if [ "$rc" != 1 ] || ! printf '%s\n' "$out" | grep -Fqx "ASSERT-FAIL $failed" || \
     ! printf '%s\n' "$out" | grep -Fqx 'FAIL-REASON: s0.assertions' || \
     printf '%s\n' "$out" | grep -q '^digest\.'; then
    echo "FAIL-REASON: s0.controls $name expected failed assertion=$failed with no digests"
    return 1
  fi
  printf 'S0-CONTROL %s ok assertion=%s\n' "$name" "$failed"
}

write_s0_recording "$PASS" control-base 90000
BASE_REC="$S0_DIR/control-base.xkqr"
PASS_EXP="$S0_DIR/headless-pass.expect"
sed 's/^time_unit=master-clock$/time_unit=tick/' "$BASE_REC" > "$S0_DIR/control-unit.xkqr" || exit 2
run_refusal_control unit-mismatch recording.profile "$S0_DIR/control-unit.xkqr" "$PASS_EXP" || exit 1
sed 's/^profile=s0-ntsc-lorom$/profile=diag-l0/' "$BASE_REC" > "$S0_DIR/control-profile.xkqr" || exit 2
run_refusal_control profile-mismatch recording.profile "$S0_DIR/control-profile.xkqr" "$PASS_EXP" || exit 1
sed 's/^content_sha256=.*/content_sha256=0000000000000000000000000000000000000000000000000000000000000000/' \
  "$BASE_REC" > "$S0_DIR/control-hash.xkqr" || exit 2
run_refusal_control content-hash recording.content-hash "$S0_DIR/control-hash.xkqr" "$PASS_EXP" || exit 1
{
  cat "$BASE_REC"
  printf 'at=100 port=0 state=0001\nat=99 port=0 state=0002\n'
} > "$S0_DIR/control-order.xkqr" || exit 2
run_refusal_control out-of-order recording.time-order "$S0_DIR/control-order.xkqr" "$PASS_EXP" || exit 1
{
  cat "$BASE_REC"
  printf 'at=100 port=0 state=0001\nat=100 port=0 state=0002\n'
} > "$S0_DIR/control-equal.xkqr" || exit 2
run_refusal_control equal-timestamp recording.time-order "$S0_DIR/control-equal.xkqr" "$PASS_EXP" || exit 1
{
  cat "$BASE_REC"
  printf 'at=90000 port=0 state=0001\n'
} > "$S0_DIR/control-end.xkqr" || exit 2
run_refusal_control exclusive-end recording.after-end "$S0_DIR/control-end.xkqr" "$PASS_EXP" || exit 1
run_refusal_control missing-expectation expect.missing "$BASE_REC" - || exit 1
: > "$S0_DIR/control-empty.expect" || exit 2
run_refusal_control empty-expectation expect.syntax "$BASE_REC" "$S0_DIR/control-empty.expect" || exit 1
printf 'not-an-assertion\n' > "$S0_DIR/control-malformed.expect" || exit 2
run_refusal_control malformed-expectation expect.syntax "$BASE_REC" "$S0_DIR/control-malformed.expect" || exit 1
printf 'assert progress-only progress.ticks >= 12000\n' > "$S0_DIR/control-no-verdict.expect" || exit 2
run_refusal_control missing-guest-verdict expect.guest-verdict "$BASE_REC" "$S0_DIR/control-no-verdict.expect" || exit 1
sed 's/guest.report.verdict == 0x600d/guest.report.verdict == 0x600c/' "$PASS_EXP" \
  > "$S0_DIR/control-impossible.expect" || exit 2
run_assertion_control impossible-guest-verdict "$S0_DIR/control-impossible.expect" guest-verdict || exit 1
sed 's/guest.report.event_flags == 2/guest.report.event_flags == 3/' "$PASS_EXP" \
  > "$S0_DIR/control-event-order.expect" || exit 2
run_assertion_control corrupted-event-order "$S0_DIR/control-event-order.expect" guest-event-order || exit 1
echo 'S0-CONTROLS ok parser=12 pad-boundary=8 lookahead=1 overshoot=1'

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" smoke --content "$L0" 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -qx 'SMOKE ticks=64 frames=16 events=0 video_frames=16 live_bytes=0'; then
  echo "FAIL-REASON: s0.assertions the retained L0 consumer smoke failed"
  exit 1
fi

for CASE in s0_profile read_report_unsupported_l0; do
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" case "$CASE" --content "$L0" 2>&1)
  RC=$?
  printf '%s\n' "$OUT"
  if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -qx "CASE $CASE ok"; then
    echo "FAIL-REASON: s0.assertions installed contract case $CASE did not pass"
    exit 1
  fi
done

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-guest --content "$PASS" --expect pass 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -Eq '^GUEST-RESULT=PASS version=1 verdict=600d failure_bits=0000 master_clocks=[0-9]+$'; then
  echo "FAIL-REASON: s0.assertions the good guest did not report its actual PASS word"
  exit 1
fi

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-guest --content "$REGION_0D" --expect pass 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -Eq '^GUEST-RESULT=PASS version=1 verdict=600d failure_bits=0000 master_clocks=[0-9]+$'; then
  echo "FAIL-REASON: s0.assertions the declared-NTSC 0x0d guest did not report its actual PASS word"
  exit 1
fi

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-guest --content "$FAIL" --expect fail 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -Eq '^GUEST-RESULT=FAIL version=1 verdict=dead failure_bits=0001 master_clocks=[0-9]+$' ||
   printf '%s\n' "$OUT" | grep -q '^GUEST-RESULT=PASS'; then
  echo "FAIL-REASON: s0.assertions the failing guest did not report its actual FAIL word"
  exit 1
fi

run_s0_case() {
  CASE_NAME=$1
  OTHER_CONTENT=$2
  if [ -n "$OTHER_CONTENT" ]; then
    OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$CASE_NAME" --content "$PASS" --other-content "$OTHER_CONTENT" 2>&1)
  else
    OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$CASE_NAME" --content "$PASS" 2>&1)
  fi
  RC=$?
  printf '%s\n' "$OUT"
  if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -qx "CASE s0-$CASE_NAME ok"; then
    echo "FAIL-REASON: s0.assertions installed S0 contract case $CASE_NAME did not pass"
    exit 1
  fi
}

for CASE_NAME in report-before-load report-size-query report-null-capacity report-undersized report-idempotent copy-immutability \
  allocation-create fresh-repeat-poison snapshot-roundtrip snapshot-size-query snapshot-too-small snapshot-null-rules snapshot-l0-unsupported snapshot-before-load restore-before-load restore-flip-regions restore-refusal-twin snapshot-no-allocation \
  trace-read-before-load trace-read-window; do
  run_s0_case "$CASE_NAME" ""
done
run_s0_case copier-admitted "$COPIER"
run_s0_case refusal-nonpow2 "$NONPOW2"
run_s0_case refusal-region-ambiguous "$AMBIG"
run_s0_case refusal-truncated "$TRUNCATED"
run_s0_case refusal-unsupported-chip "$UNSUPPORTED_CHIP"
run_s0_case refusal-sram "$UNSUPPORTED_SRAM"
run_s0_case restore-wrong-content "$FAIL"
run_s0_case instance-isolation "$FAIL"
run_s0_case allocation-load "$FAIL"
run_s0_case reload-success "$FAIL"
run_s0_case create-cart-profiles ""

# run_s0_cart_case NAME CONTENT [OTHER]: the installed consumer runs a cart case on its own image (plan 12-03; 12-05 reuses it).
run_s0_cart_case() {
  CASE_NAME=$1
  CART_CONTENT=$2
  OTHER_CONTENT=${3:-}
  if [ -n "$OTHER_CONTENT" ]; then
    OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$CASE_NAME" --content "$CART_CONTENT" --other-content "$OTHER_CONTENT" 2>&1)
  else
    OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" s0-case "$CASE_NAME" --content "$CART_CONTENT" 2>&1)
  fi
  RC=$?
  printf '%s\n' "$OUT"
  if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -qx "CASE s0-$CASE_NAME ok"; then
    echo "FAIL-REASON: s0.assertions installed cart contract case $CASE_NAME did not pass"
    exit 1
  fi
}
run_s0_cart_case hirom-guest-pass "$CART_DIR/diag-hirom-pass.sfc"
run_s0_cart_case hirom-guest-fail "$CART_DIR/diag-hirom-fail.sfc"
run_s0_cart_case hirom-under-lorom "$CART_DIR/diag-hirom-pass.sfc"
# plan 12-05: the SRAM guest, power cycle and file refusals through the facade (battery profile s0-ntsc-lorom-sram)
run_s0_cart_case sram-power-cycle "$CART_DIR/diag-sram-pass.sfc"
run_s0_cart_case sram-reload-same-machine "$CART_DIR/diag-sram-pass.sfc"
run_s0_cart_case sram-no-import "$CART_DIR/diag-sram-pass.sfc"
run_s0_cart_case sram-flipped-byte "$CART_DIR/diag-sram-pass.sfc"
run_s0_cart_case sram-fail-twin "$CART_DIR/diag-sram-pass.sfc" "$CART_DIR/diag-sram-fail.sfc"
run_s0_cart_case sram-wrong-size-files "$CART_DIR/diag-sram-pass.sfc"
run_s0_cart_case sram-facade-status "$CART_DIR/diag-sram-pass.sfc" "$PASS"
run_s0_cart_case sram-snapshot-refused "$CART_DIR/diag-sram-pass.sfc" "$PASS"

ELAPSED_SECONDS=$((SECONDS - START_SECONDS))
echo "s0-replay: moved-prefix consumer read guest-owned PASS/FAIL, isolated/repeated S0 state, all refusals and allocator twins; L0 smoke remains green elapsed=${ELAPSED_SECONDS}s"

# The enclosing required runner owns the run id and source-tree hash. The sidecar is only emitted
# after every assertion/control above has passed, and identity-validate later cross-checks it against
# this run's completed row log and generated inputs. Standalone runs retain their fresh prerequisites
# but do not mint a current-run identity artifact without a runner-owned identity.
if [ -n "${CHECK_RUN_ID:-}" ] || [ -n "${CHECK_TREE_SHA256:-}" ]; then
  [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ] && [ -f "${CHECK_RESULTS:-}" ] || {
    echo 'FAIL-REASON: s0.identity missing runner-owned run, tree, or results identity'
    exit 1
  }
  CURRENT_TREE=$(/bin/bash scripts/tree-hash.sh) || exit 2
  [ "${CURRENT_TREE%% *}" = "$CHECK_TREE_SHA256" ] || {
    echo 'FAIL-REASON: s0.identity source tree changed during the current run'
    exit 1
  }
  for row in gen-l0-repro build-relocate s0-source; do
    if ! awk -F'\t' -v run="$CHECK_RUN_ID" -v id="$row" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"; then
      echo "FAIL-REASON: s0.identity missing passing same-run prerequisite $row"
      exit 1
    fi
  done
  RUN_LOG="$(dirname "$CHECK_OUT")/$CHECK_RUN_ID/logs/s0-replay.log"
  [ -s "$RUN_LOG" ] || { echo 'FAIL-REASON: s0.identity current-run replay log is missing'; exit 1; }
  profile_value() {
    awk -F= -v key="$1" '$1 == key { print substr($0, index($0, "=") + 1); exit }' \
      "$ROOT/profiles/s0-ntsc-lorom.profile"
  }
  recording_value() {
    awk -F= -v key="$1" '$1 == key { print substr($0, index($0, "=") + 1); exit }' \
      "$S0_DIR/headless-pass.xkqr"
  }
  log_ids() {
    case "$1" in
      assertions) grep '^ASSERT-OK ' "$RUN_LOG" | awk '{ print $2 }' | LC_ALL=C sort -u | paste -sd, - ;;
      cases) sed -n 's/^CASE s0-\([^ ]*\) ok$/\1/p' "$RUN_LOG" | LC_ALL=C sort -u | paste -sd, - ;;
      controls) grep -E '^S0-(CONTROL|AUDIO-CONTROL) [^ ]+ ok([[:space:]]|$)' "$RUN_LOG" | awk '{ print $2 }' | LC_ALL=C sort -u | paste -sd, - ;;
      *) return 2 ;;
    esac
  }
  ASSERTION_IDS=$(log_ids assertions)
  CASE_IDS=$(log_ids cases)
  CONTROL_IDS=$(log_ids controls)
  [ -n "$ASSERTION_IDS" ] && [ -n "$CASE_IDS" ] && [ -n "$CONTROL_IDS" ] || {
    echo 'FAIL-REASON: s0.identity executed assertion, case, or control set is empty'
    exit 1
  }
  INVENTORY_FILE=${CHECK_INVENTORY:-checks/inventory.tsv}
  expected_ids() {
    awk -F'\t' -v key="# s0-replay-$1" '$1 == key { print $2; exit }' "$INVENTORY_FILE"
  }
  [ "$ASSERTION_IDS" = "$(expected_ids assertions)" ] && \
    [ "$CASE_IDS" = "$(expected_ids cases)" ] && \
    [ "$CONTROL_IDS" = "$(expected_ids controls)" ] || {
    echo 'FAIL-REASON: s0.identity executed assertion, case, or control IDs differ from the inventory contract'
    exit 1
  }
  # s0-profile executes after s0-replay in the inventory; its identity is joined by the final validator.
  awk -F'\t' -v run="$CHECK_RUN_ID" -v row=s0-source \
    '$1 == run && $2 == row && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
     END { exit !found }' "$CHECK_RESULTS" || {
    echo 'FAIL-REASON: s0.identity same-run evidence row s0-source is not passing'
    exit 1
  }
  TMP_EVIDENCE="$CHECK_OUT/s0-run-evidence.tsv.tmp.$$"
  EVIDENCE="$CHECK_OUT/s0-run-evidence.tsv"
  {
    echo 's0.schema=1'
    echo "s0.run_id=$CHECK_RUN_ID"
    echo "s0.source_tree_sha256=$CHECK_TREE_SHA256"
    echo "s0.fixture_dir=${S0_DIR#"$CHECK_OUT"/}"
    echo "s0.profile_sha256=$(sha256_of "$ROOT/profiles/s0-ntsc-lorom.profile")"
    echo "s0.spec_sha256=$(sha256_of "$ROOT/fixtures/s0/diag-s0.spec")"
    echo "s0.generator_sha256=$(sha256_of "$ROOT/tools/gen-s0.c")"
    echo "s0.generator_wrapper_sha256=$(sha256_of "$ROOT/scripts/gen-s0.sh")"
    echo "s0.report_schema_sha256=$(sha256_of "$ROOT/consumer/replay.c")"
    echo "s0.recording_sha256=$(sha256_of "$S0_DIR/headless-pass.xkqr")"
    echo "s0.recording_content_sha256=$(sha256_of "$PASS")"
    echo "s0.recording_seed=$(recording_value seed)"
    echo "s0.recording_profile=$(recording_value profile)"
    echo "s0.recording_time_unit=$(recording_value time_unit)"
    echo "s0.recording_end=$(recording_value end)"
    echo "s0.guest_pass_verdict=$(awk -F= '$1 == "guest.report.verdict" { print $2; exit }' "$S0_DIR/headless-pass.stdout")"
    echo "s0.guest_fail_verdict=$(awk -F= '$1 == "guest.report.verdict" { print $2; exit }' "$S0_DIR/headless-fail-report.stdout")"
    echo "s0.report_version=$(awk -F= '$1 == "guest.report.version" { print $2; exit }' "$S0_DIR/headless-pass.stdout")"
    echo "s0.digest_progress=$(grep -m 1 '^digest.progress=' "$S0_DIR/headless-pass.stdout" | sed 's/^digest\.progress=\([0-9a-f]*\) .*/\1/')"
    echo "s0.digest_video=$(grep -m 1 '^digest.video=' "$S0_DIR/headless-pass.stdout" | sed 's/^digest\.video=\([0-9a-f]*\) .*/\1/')"
    echo "s0.digest_audio=$(grep -m 1 '^digest.audio=' "$S0_DIR/headless-pass.stdout" | sed 's/^digest\.audio=\([0-9a-f]*\) .*/\1/')"
    for image in pass fail copier nonpow2 region_ambiguous truncated unsupported_chip unsupported_sram; do
      case "$image" in
        pass) file=diag-s0-pass.sfc ;;
        fail) file=diag-s0-fail.sfc ;;
        copier) file=diag-s0-copier.sfc ;;
        nonpow2) file=diag-s0-nonpow2.sfc ;;
        region_ambiguous) file=diag-s0-region-ambiguous.sfc ;;
        truncated) file=diag-s0-truncated.sfc ;;
        unsupported_chip) file=diag-s0-unsupported-chip.sfc ;;
        unsupported_sram) file=diag-s0-unsupported-sram.sfc ;;
      esac
      echo "s0.image_${image}_sha256=$(sha256_of "$S0_DIR/$file")"
    done
    for field in id region hardware_revision cartridge_mapping enhancement_chips sram peripherals video_width video_height \
      c3_choice c4_timestamp_domain c4_input_order c4_capture_point c4_auto_poll_start_offset_master \
      c4_auto_poll_busy_end_offset_master c4_busy_interval c4_auto_poll_repeat_rule power_on_phase beam_phase_mapping \
      smp_master_ratio_numerator smp_master_ratio_denominator dsp_smp_ratio_numerator dsp_smp_ratio_denominator \
      sample_numerator sample_denominator sample_epoch_master_clock sample_initial_remainder audio_phase_mapping \
      apu_shortcut ipl_source owner_confirmed profile_scoped_claims; do
      echo "s0.profile_$field=$(profile_value "$field")"
    done
    echo "s0.assertions_ids=$ASSERTION_IDS"
    echo "s0.controls_ids=$CONTROL_IDS"
    echo "s0.cases_ids=$CASE_IDS"
    echo "s0.assertions_count=$(grep -c '^ASSERT-OK ' "$RUN_LOG")"
    echo "s0.controls_count=$(grep -Ec '^S0-(CONTROL|AUDIO-CONTROL) [^ ]+ ok([[:space:]]|$)' "$RUN_LOG")"
    echo "s0.cases_count=$(grep -c '^CASE s0-' "$RUN_LOG")"
  } > "$TMP_EVIDENCE" || { rm -f "$TMP_EVIDENCE"; exit 2; }
  LC_ALL=C sort "$TMP_EVIDENCE" > "$EVIDENCE" || { rm -f "$TMP_EVIDENCE"; exit 2; }
  rm -f "$TMP_EVIDENCE"
  [ -s "$EVIDENCE" ] || { echo 'FAIL-REASON: s0.identity evidence sidecar is empty'; exit 1; }
  if ! grep -Fqx 's0.guest_pass_verdict=600d' "$EVIDENCE" ||
     ! grep -Fqx 's0.guest_fail_verdict=dead' "$EVIDENCE" ||
     ! grep -Fqx 's0.report_version=1' "$EVIDENCE"; then
    rm -f "$EVIDENCE"
    echo 'FAIL-REASON: s0.identity observed guest verdict evidence is incomplete'
    exit 1
  fi
  echo "S0-EVIDENCE run=$CHECK_RUN_ID tree=${CHECK_TREE_SHA256:0:16} assertions=$(grep -m 1 '^s0.assertions_count=' "$EVIDENCE" | cut -d= -f2) cases=$(grep -m 1 '^s0.cases_count=' "$EVIDENCE" | cut -d= -f2) controls=$(grep -m 1 '^s0.controls_count=' "$EVIDENCE" | cut -d= -f2)"
fi
