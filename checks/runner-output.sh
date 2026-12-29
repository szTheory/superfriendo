#!/bin/bash
# checks/runner-output.sh - installed superfriendo-run raw-output proof (Phase 4, plan 01).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/phase04-runner}
TREE_HASH=$(/bin/bash scripts/tree-hash.sh) || exit 2
TREE_HASH=${TREE_HASH%% *}
TREE_BUILD_ID=$(printf '%s' "$TREE_HASH" | cut -c1-16)
if [ -n "${CHECK_TREE_SHA256:-}" ] && [ "$CHECK_TREE_SHA256" != "$TREE_HASH" ]; then
  echo 'FAIL-REASON: runner.output current tree differs from the check-run identity' >&2
  exit 2
fi
CHECK_TREE_SHA256=${CHECK_TREE_SHA256:-$TREE_HASH}
if [ -n "${CHECK_BUILD_ID:-}" ] && [ "$CHECK_BUILD_ID" != "$TREE_BUILD_ID" ]; then
  echo 'FAIL-REASON: runner.output build id differs from the current source tree' >&2
  exit 2
fi
CHECK_BUILD_ID=${CHECK_BUILD_ID:-$TREE_BUILD_ID}
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL CHECK_BUILD_ID CHECK_TREE_SHA256
MODE=${1:---selftest}
case "$MODE" in
  --happy-path|--selftest|--control|--tdd) ;;
  *) echo 'usage: runner-output.sh [--happy-path|--selftest|--control|--tdd]' >&2; exit 2 ;;
esac

TARGET_TEST='installed S0 replay publishes separate progress, raw video, and raw audio after guest PASS'
WORK="$CHECK_OUT/runner-output"
LOG="$WORK/setup.log"
S0_DIR="$CHECK_OUT/fixtures/s0"
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
RUNNER="$CHECK_OUT/prefix-moved/bin/superfriendo-run"
EXPORT_BIN="$CHECK_OUT/consumer-build/superfriendo-stream-export"
PROFILE="$CHECK_OUT/prefix-moved/share/superfriendo/profiles/s0-ntsc-lorom.profile"
PACKAGE_MANIFEST="$CHECK_OUT/prefix-moved/share/superfriendo/package.sha256"
REUSE_CURRENT_PREREQUISITES=0

current_row_pass() {
  [ -n "${CHECK_RUN_ID:-}" ] && [ -f "${CHECK_RESULTS:-}" ] && \
    awk -F'\t' -v run="$CHECK_RUN_ID" -v id="$1" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"
}

if [ -n "${CHECK_RUN_ID:-}" ] && [ -f "$CHECK_OUT/.superfriendo-relocate-receipt" ] && \
   [ "$(cat "$CHECK_OUT/.superfriendo-relocate-receipt")" = "$CHECK_RUN_ID $CHECK_TREE_SHA256" ] && \
   current_row_pass gen-l0-repro && current_row_pass build-relocate && \
   current_row_pass s0-source && current_row_pass s0-replay; then
  if [ -s "$CHECK_OUT/fixtures/diag-l0.bin" ] && \
     [ -x "$CHECK_OUT/consumer-build/superfriendo-replay" ] && \
     [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-pass.sfc" ] && \
     [ -x "$RUNNER" ] && [ -s "$PROFILE" ] && \
     [ -s "$CHECK_OUT/prefix-moved/bin/sha256.vectors" ]; then
    S0_DIR="$CHECK_OUT/fixtures/s0-source/run-a"
    REUSE_CURRENT_PREREQUISITES=1
  fi
fi

mkdir -p "$WORK" "$S0_DIR" || exit 2
RUN_BASE=$(mktemp -d "$WORK/run.XXXXXX") || exit 2
OUT="$RUN_BASE/happy-output"

fail() { echo "FAIL-REASON: runner.output $*"; exit 1; }
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | cut -d' ' -f1
  else
    return 2
  fi
}
manifest_value() {
  awk -F= -v wanted="$2" '$1 == wanted { n++; value=substr($0, index($0, "=") + 1) } END { if (n == 1) print value }' "$1"
}
is_complete_output() {
  local directory=$1 name
  for name in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
    [ -s "$directory/$name" ] || return 1
  done
  [ "$(manifest_value "$directory/run.manifest" semantic_verdict)" = PASS ]
}
assert_no_success_digest() {
  if printf '%s\n' "$1" | grep -q '^digest\.'; then
    fail "$2 emitted a success digest for an incomplete run"
  fi
}
assert_failure_output() {
  local label=$1 output=$2 status=$3 reason=$4 destination=$5
  [ "$status" = 1 ] || fail "$label exited $status instead of execution/output failure 1"
  printf '%s\n' "$output" | grep -q "^FAIL-REASON: output\\.$reason" || \
    fail "$label did not report FAIL-REASON: output.$reason"
  [ ! -e "$destination/run.manifest" ] || fail "$label published a completion marker"
  assert_no_success_digest "$output" "$label"
}
run_test_consumer_failure() {
  local name=$1 reason=$2 destination="$RUN_BASE/failure-$1"
  shift 2
  local output status
  output=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --output-dir "$destination" "$@" 2>&1)
  status=$?
  assert_failure_output "$name" "$output" "$status" "$reason" "$destination"
}
run_installed_failure() {
  local name=$1 reason=$2 expectation=$3 assertion=$4 destination="$RUN_BASE/failure-$1"
  local output status
  output=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$expectation" --profile-record "$INSTALLED_PROFILE" --package-manifest "$PACKAGE_MANIFEST" \
    --output-dir "$destination" 2>&1)
  status=$?
  [ "$status" = 1 ] || fail "$name exited $status instead of semantic failure 1"
  printf '%s\n' "$output" | grep -q "^FAIL-REASON: s0\\.$reason" || \
    fail "$name did not report FAIL-REASON: s0.$reason"
  printf '%s\n' "$output" | grep -Fqx "ASSERT-FAIL $assertion" || fail "$name did not fail assertion $assertion"
  [ ! -e "$destination/run.manifest" ] || fail "$name published a completion marker"
  assert_no_success_digest "$output" "$name"
}
assert_output_refusal() {
  local label=$1 destination=$2 output status
  output=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --package-manifest "$PACKAGE_MANIFEST" \
    --output-dir "$destination" 2>&1)
  status=$?
  [ "$status" = 2 ] || fail "$label did not refuse with usage/refusal exit 2"
  printf '%s\n' "$output" | grep -q '^REFUSED: output.destination' || fail "$label did not identify destination refusal"
  assert_no_success_digest "$output" "$label"
}
plant_missing_manifest_control() {
  local destination="$RUN_BASE/control-output" name
  mkdir "$destination" || fail 'could not create the owned missing-manifest control directory'
  for name in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
    cp "$OUT/$name" "$destination/$name" || fail "could not copy clean twin $name"
  done
  is_complete_output "$destination" || fail 'the clean twin failed completion validation before fault injection'
  rm "$destination/run.manifest" || fail 'could not plant the missing-completion fault'
  if is_complete_output "$destination"; then
    fail 'the completion validator accepted a run with its manifest removed'
  fi
  echo 'runner-output: planted missing-manifest control was rejected'
}
if [ "$REUSE_CURRENT_PREREQUISITES" = 0 ]; then
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh >"$LOG" 2>&1 || {
    cat "$LOG" >&2
    echo 'FAIL-REASON: runner.output prerequisite gen-l0-repro failed'
    exit 2
  }
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/s0-source.sh >>"$LOG" 2>&1 || {
    cat "$LOG" >&2
    echo 'FAIL-REASON: runner.output prerequisite s0-source failed'
    exit 2
  }
  /bin/bash scripts/gen-s0.sh "$S0_DIR" >>"$LOG" 2>&1 || {
    cat "$LOG" >&2
    echo 'FAIL-REASON: runner.output original S0 generator failed'
    exit 2
  }
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/build-relocate.sh >>"$LOG" 2>&1 || {
    cat "$LOG" >&2
    echo 'FAIL-REASON: runner.output moved-prefix build failed'
    exit 2
  }
else
  echo "runner-output: reusing installed package and S0 source from current run $CHECK_RUN_ID" >"$LOG"
fi
CHECK_OUT="$CHECK_OUT" /bin/bash checks/s0-replay.sh --frame-tap >"$WORK/frame-tap.tap" 2>&1 || {
  cat "$WORK/frame-tap.tap" >&2
  echo 'FAIL-REASON: runner.output established S0 frame-tap did not pass'
  exit 2
}

CONTENT="$S0_DIR/diag-s0-pass.sfc"
RECORDING="$S0_DIR/frame-red.xkqr"
EXPECTATION="$S0_DIR/frame-red.expect"
INSTALLED_PROFILE="$PROFILE"
[ -s "$CONTENT" ] && [ -s "$RECORDING" ] && [ -s "$EXPECTATION" ] || {
  echo 'FAIL-REASON: runner.output frame-tap source artifacts are missing' >&2
  exit 2
}

if [ -x "$RUNNER" ]; then
  run_out=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --package-manifest "$PACKAGE_MANIFEST" \
    --output-dir "$OUT" --audio-stats 2>&1)
  run_rc=$?
else
  [ "$MODE" = --tdd ] || fail 'installed bin/superfriendo-run is missing from the moved prefix'
  # RED-phase baseline: the existing replay reaches the real guest assertion but has no raw-output path.
  run_out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$CONTENT" --recording "$RECORDING" \
    --profile s0-ntsc-lorom --expect "$EXPECTATION" 2>&1)
  run_rc=$?
fi

guest_pass=0
if [ "$run_rc" = 0 ] && printf '%s\n' "$run_out" | grep -Fqx 'ASSERT-OK guest-verdict'; then
  guest_pass=1
fi
missing=''
for name in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
  [ -s "$OUT/$name" ] || missing="$missing $name"
done

if [ -x "$RUNNER" ]; then
  [ -x "$EXPORT_BIN" ] || fail 'build-tree superfriendo-stream-export is missing from the consumer build'
fi
if [ -x "$RUNNER" ] && [ "$guest_pass" = 1 ] && [ -z "$missing" ]; then
  audio_lines=$(printf '%s\n' "$run_out" | grep -c '^AUDIO-STATS ' || true)
  [ "$audio_lines" = 1 ] || fail "the installed runner printed $audio_lines AUDIO-STATS lines instead of exactly one"
  AUDIO_STATS_LINE=$(printf '%s\n' "$run_out" | grep '^AUDIO-STATS ')
  [ "$AUDIO_STATS_LINE" = 'AUDIO-STATS frames=149 dc_offset_milli=0 clip_fraction_ppm=0 nonuniform=0 rms=0 peak=0' ] || \
    fail "the installed runner AUDIO-STATS line differs from the S0 frame-tap line: $AUDIO_STATS_LINE"
  EXPORT_STATS_LINE=$(ASAN_OPTIONS=abort_on_error=1 "$EXPORT_BIN" stats "$OUT" 2>&1)
  if [ "$EXPORT_STATS_LINE" != "$AUDIO_STATS_LINE" ]; then
    printf 'runner AUDIO-STATS: %s\n' "$AUDIO_STATS_LINE" >&2
    printf 'stream-export stats: %s\n' "$EXPORT_STATS_LINE" >&2
    fail 'runner.output audio-stats line differs from stream-export stats'
  fi
fi

if [ "$MODE" = --tdd ]; then
  printf 'TAP version 13\n1..1\n'
  if [ "$guest_pass" = 1 ] && [ -z "$missing" ]; then
    printf 'ok 1 - %s\n' "$TARGET_TEST"
    exit 0
  fi
  printf 'not ok 1 - %s\n' "$TARGET_TEST"
  printf '# expected: guest PASS and nonempty progress.tsv, video.raw, audio.s16le, streams.tsv, run.manifest\n'
  printf '# actual: installed-runner=%s exit=%s guest-pass=%s missing:%s\n' \
    "$([ -x "$RUNNER" ] && echo yes || echo no)" "$run_rc" "$guest_pass" "$missing"
  while IFS= read -r line; do printf '# %s\n' "$line"; done <<< "$run_out"
  exit 1
fi

if [ "$MODE" != --control ]; then printf '%s\n' "$run_out"; fi
if [ "$guest_pass" != 1 ]; then
  echo 'FAIL-REASON: runner.output guest PASS assertion was not observed'
  exit 1
fi
if [ -n "$missing" ]; then
  echo "FAIL-REASON: runner.output completed replay is missing raw observations:$missing"
  exit 1
fi
is_complete_output "$OUT" || fail 'the clean twin failed its completion-marker check'
printf '%s\n' "$run_out" | grep -q '^FAULT:' && fail 'a successful run printed a FAULT line'
[ ! -e "$OUT/fault.tsv" ] && [ ! -e "$OUT/fault-trace.tsv" ] || \
  fail 'a successful run wrote a fault artifact'

[ -x "$RUNNER" ] || fail 'the positive result did not invoke installed bin/superfriendo-run'
[ ! -e "$CHECK_OUT/p1" ] || fail 'the positive result used the original package prefix instead of the moved prefix'
[ -s "$CHECK_OUT/prefix-moved/bin/sha256.vectors" ] || fail 'installed SHA-256 startup vectors are missing'
selftest_out=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --sha256-selftest-only 2>&1)
selftest_rc=$?
[ "$selftest_rc" = 0 ] && printf '%s\n' "$selftest_out" | grep -Eq '^sha256-selftest: [1-9][0-9]* vectors ok$' || \
  fail 'the relocated runner did not pass its SHA-256 startup self-test'
[ "$(printf '%s\n' "$run_out" | grep -Fxc 'ASSERT-OK guest-verdict')" = 1 ] || \
  fail 'the installed runner did not report exactly one semantic guest PASS assertion'
expected_assertions=$(grep '^assert ' "$EXPECTATION" | awk '{ print $2 }' | tr '\n' ' ')
actual_assertions=$(printf '%s\n' "$run_out" | awk '$1 == "ASSERT-OK" { printf "%s ", $2 }')
[ "$actual_assertions" = "$expected_assertions" ] || fail 'installed runner assertions differ from the hand-derived frame-tap expectations'
printf '%s\n' "$run_out" | grep -q '^ASSERT-FAIL ' && fail 'an installed runner semantic assertion failed'
[ "$(printf '%s\n' "$run_out" | grep -Ec '^digest\.(progress|video|audio)=[0-9a-f]{64} \(repeatability observation\)$')" = 3 ] || \
  fail 'semantic PASS did not produce three separate replay digests'

VIDEO_BYTES=$(wc -c < "$OUT/video.raw" | tr -d '[:space:]')
AUDIO_BYTES=$(wc -c < "$OUT/audio.s16le" | tr -d '[:space:]')
PROGRESS_ROWS=$(awk 'NR > 1 { n++ } END { print n + 0 }' "$OUT/progress.tsv")
AUDIO_FORMAT=$(awk '$1 == "#define" && $2 == "SUPERFRIENDO_AUDIO_FORMAT_S16LE_STEREO" { value = $3; n++ }
  END { if (n != 1) exit 1; print value }' include/superfriendo/superfriendo.h) || fail 'public S16LE stereo format constant is missing or duplicated'
# Audio row 72 is the frame-boundary advance, clock 98678 to 98810, and the only advance without a sample:
# floor(t*4000/2684659) is 147 at both clocks. Every other audio row carries samples.
STREAM_ROWS=$(awk -F '\t' -v expected_audio_format="$AUDIO_FORMAT" '
  NR == 1 {
    expected = "stream\tindex\toffset\tbytes\tmaster_clock\twidth\theight\tstride\tformat\tfield\tregion\trate\tchannels\tsamples\tprogress_frames\tevents_applied\tlatch_xor\tscratch_lo\tscratch_hi\taudio_samples_total\ttime_consumed"
    header_nf = NF
    for (i = 1; i <= NF; i++) column[$i] = i
    if ($0 != expected || NF != 21 || column["format"] != 9 || column["rate"] != 12 ||
        column["channels"] != 13 || column["samples"] != 14 || column["time_consumed"] != 21) schema_bad = 1
    next
  }
  {
    if (NF != header_nf) { schema_bad = 1; width_mismatches++ }
    if (NF > max_row_nf) max_row_nf = NF
    stream = $(column["stream"])
    if (stream == "progress") p++
    else if (stream == "video") v++
    else if (stream == "audio") {
      a++
      if ($(column["format"]) != expected_audio_format || $(column["rate"]) != 32000 ||
          $(column["channels"]) != 2 || $(column["samples"]) < 0 ||
          ($(column["index"]) == 72) != ($(column["samples"]) == 0)) schema_bad = 1
    } else bad++
  }
  END { printf "%d %d %d %d %d %d %d %d\n", p + 0, v + 0, a + 0, bad + 0,
       header_nf + 0, max_row_nf + 0, width_mismatches + 0, schema_bad + 0 }
' "$OUT/streams.tsv")
[ "$VIDEO_BYTES" = 114688 ] || fail "raw video geometry is not 256x224x2 bytes: $VIDEO_BYTES"
[ "$AUDIO_BYTES" = 596 ] || fail "raw counted-silence sample count is not 149 S16LE stereo frames: $AUDIO_BYTES"
[ "$PROGRESS_ROWS" = 74 ] || fail "progress.tsv does not contain the 74 ordered advance observations: $PROGRESS_ROWS"
[ "$STREAM_ROWS" = '74 1 74 0 21 21 0 0' ] || fail "streams.tsv header, row widths, or descriptor row counts differ: $STREAM_ROWS"
awk -F '\t' 'NR == 2 { if ($1 != 0 || $2 != 1400 || $3 != 0 || $4 != 0 || $8 != 2 || $9 != 1400) exit 1 }
  NR == 75 { if ($1 != 73 || $2 != 100020 || $3 != 1 || $4 != 1 || $8 != 149 || $9 != 1210) exit 1 }
  END { if (NR != 75) exit 1 }' "$OUT/progress.tsv" || fail 'progress.tsv first or final ordered machine-progress observation differs'
awk -F '\t' -v expected_audio_format="$AUDIO_FORMAT" '
  NR == 1 { for (i = 1; i <= NF; i++) column[$i] = i; next }
  $(column["stream"]) == "video" {
    if ($(column["index"]) != 0 || $(column["offset"]) != 0 || $(column["bytes"]) != 114688 ||
        $(column["master_clock"]) != 98810 || $(column["width"]) != 256 || $(column["height"]) != 224 ||
        $(column["stride"]) != 512 || $(column["format"]) != 1 || $(column["field"]) != 0 ||
        $(column["region"]) != 1 || $(column["time_consumed"]) != 98801) exit 1
    n++
  }
  $(column["stream"]) == "audio" {
    samples += $(column["samples"])
    if ($(column["format"]) != expected_audio_format || $(column["rate"]) != 32000 ||
        $(column["channels"]) != 2 || $(column["samples"]) < 0 ||
        ($(column["index"]) == 72) != ($(column["samples"]) == 0)) exit 1
  }
  END { if (n != 1 || samples != 149) exit 1 }
' "$OUT/streams.tsv" || \
  fail 'streams.tsv public video/audio descriptors differ from the hand-derived S0 expectations'
awk -F '\t' '
  BEGIN { progress_offset = 107 }
  NR == 1 { for (i = 1; i <= NF; i++) column[$i] = i; next }
  $(column["stream"]) == "progress" {
    row_index = $(column["index"]); offset = $(column["offset"]); bytes = $(column["bytes"])
    if (row_index != progress_index || offset != progress_offset || bytes <= 0) exit 1
    if (progress_index == 0 && (offset != 107 || bytes != 69)) exit 1
    if (progress_index == 73 && (offset != 5366 || bytes != 74)) exit 1
    progress_offset += bytes
    progress_index++
  }
  $(column["stream"]) == "audio" {
    row_index = $(column["index"]); offset = $(column["offset"]); bytes = $(column["bytes"])
    if (row_index != audio_index || offset != audio_offset || bytes != $(column["samples"]) * 4) exit 1
    audio_offset += bytes
    audio_index++
  }
  END { if (progress_index != 74 || progress_offset != 5440 || audio_index != 74 || audio_offset != 596) exit 1 }
' "$OUT/streams.tsv" || fail 'streams.tsv progress/audio offsets are not contiguous byte ranges'
od -An -v -tu1 "$OUT/audio.s16le" | awk '{ for (i = 1; i <= NF; i++) if ($i != 0) exit 1; n += NF }
  END { if (n != 596) exit 1 }' || fail 'the raw S16LE bytes of this APU-silent recording are not 149 zero stereo frames'

for file in progress.tsv video.raw audio.s16le streams.tsv; do
  case "$file" in
    progress.tsv) expected_bytes=$(wc -c < "$OUT/$file" | tr -d '[:space:]') ;;
    video.raw) expected_bytes=114688 ;;
    audio.s16le) expected_bytes=596 ;;
    streams.tsv) expected_bytes=$(wc -c < "$OUT/$file" | tr -d '[:space:]') ;;
  esac
  [ "$(manifest_value "$OUT/run.manifest" "$file.bytes")" = "$expected_bytes" ] || fail "$file byte count differs from run.manifest"
  expected_hash=$(manifest_value "$OUT/run.manifest" "$file.sha256")
  actual_hash=$(sha256_of "$OUT/$file") || fail 'no SHA-256 command is available for independent raw-file checking'
  [ -n "$expected_hash" ] && [ "$actual_hash" = "$expected_hash" ] || fail "$file SHA-256 differs from run.manifest"
  case "$file" in
    video.raw) [ "$actual_hash" = 236a0beee81016fff117933bb6c7edfde3d37a223efc339110b65e0cf6f8fbc5 ] || fail 'raw video bytes differ from the frame-tap observation hash' ;;
    audio.s16le) [ "$actual_hash" = 1d6abd4f83637b8431cc34623aa7c24f1e6e313c8e4b26bac9a429e4825634f3 ] || fail 'raw counted-silence bytes differ from the frame-tap observation hash' ;;
  esac
done
[ "$(manifest_value "$OUT/run.manifest" semantic_verdict)" = PASS ] || fail 'run.manifest is not semantic PASS'
[ "$(manifest_value "$OUT/run.manifest" build_id)" = "$CHECK_BUILD_ID" ] || fail 'installed runner build id differs from the independent consumer build id'
[ "$(manifest_value "$OUT/run.manifest" profile)" = s0-ntsc-lorom ] || fail 'run.manifest profile identity differs'
[ "$(manifest_value "$OUT/run.manifest" profile_record_sha256)" = "$(sha256_of "$INSTALLED_PROFILE")" ] || \
  fail 'run.manifest profile hash does not identify the installed profile record'
[ "$(manifest_value "$OUT/run.manifest" content_sha256)" = "$(sha256_of "$CONTENT")" ] || \
  fail 'run.manifest content hash does not identify the original generated diagnostic'
[ "$(manifest_value "$OUT/run.manifest" recording_sha256)" = "$(sha256_of "$RECORDING")" ] || \
  fail 'run.manifest recording hash does not identify the frame-tap recording'
[ "$(manifest_value "$OUT/run.manifest" expectation_sha256)" = "$(sha256_of "$EXPECTATION")" ] || \
  fail 'run.manifest expectation hash does not identify the hand-derived assertions'
[ "$(manifest_value "$OUT/run.manifest" hardware_accuracy)" = model-not-qualified ] || \
  fail 'run.manifest changed the unqualified hardware-accuracy stance'
[ "$(manifest_value "$OUT/run.manifest" profile_scoped_claims)" = none ] || \
  fail 'run.manifest made a profile-scoped accuracy claim'
[ "$(manifest_value "$OUT/run.manifest" audio)" = dsp-model-native-32khz ] || \
  fail 'run.manifest changed the audio label (DSP model, native 32 kHz)'
[ "$(manifest_value "$OUT/run.manifest" ipl)" = clean-room-original ] || fail 'run.manifest changed the IPL label (clean-room original, not the Nintendo IPL)'
case "$(cat "$OUT/run.manifest")" in *"$CHECK_OUT"*) fail 'run.manifest contains a host output path' ;; esac

if [ "$MODE" = --control ]; then
  plant_missing_manifest_control || fail 'missing-manifest control failed before its detector assertion'
  echo 'FAIL-REASON: runner.output control detected missing completion manifest'
  exit 1
fi

if [ "$MODE" = --selftest ]; then
  plant_missing_manifest_control || fail 'selftest missing-manifest control failed'

  REPEAT_OUT="$RUN_BASE/repeat-output"
  repeat_out=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --package-manifest "$PACKAGE_MANIFEST" \
    --output-dir "$REPEAT_OUT" --audio-stats 2>&1)
  repeat_rc=$?
  [ "$repeat_rc" = 0 ] || fail 'fresh-directory repeat did not complete successfully'
  is_complete_output "$REPEAT_OUT" || fail 'fresh-directory repeat is missing a completion marker or stream'
  for file in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
    cmp -s "$OUT/$file" "$REPEAT_OUT/$file" || fail "$file differs in a fresh-directory repeat"
  done
  repeat_audio_lines=$(printf '%s\n' "$repeat_out" | grep -c '^AUDIO-STATS ' || true)
  [ "$repeat_audio_lines" = 1 ] || fail "the fresh-directory repeat printed $repeat_audio_lines AUDIO-STATS lines instead of exactly one"
  [ "$(printf '%s\n' "$repeat_out" | grep '^AUDIO-STATS ')" = "$AUDIO_STATS_LINE" ] || \
    fail 'the fresh-directory repeat AUDIO-STATS line differs from the first run'

  EXISTING_OUT="$RUN_BASE/existing-output"
  mkdir "$EXISTING_OUT" || fail 'could not create the existing-destination control'
  for file in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
    printf 'caller-owned sentinel %s\n' "$file" > "$EXISTING_OUT/$file"
    cp "$EXISTING_OUT/$file" "$RUN_BASE/existing-$file.expected" || fail "could not snapshot existing $file"
  done
  assert_output_refusal existing-directory "$EXISTING_OUT"
  for file in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
    cmp -s "$RUN_BASE/existing-$file.expected" "$EXISTING_OUT/$file" || fail "existing destination $file sentinel changed"
  done

  SYMLINK_TARGET="$RUN_BASE/symlink-target"
  SYMLINK_OUT="$RUN_BASE/symlink-output"
  mkdir "$SYMLINK_TARGET" || fail 'could not create the symlink target'
  for file in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
    printf 'symlink target sentinel %s\n' "$file" > "$SYMLINK_TARGET/$file"
    cp "$SYMLINK_TARGET/$file" "$RUN_BASE/symlink-$file.expected" || fail "could not snapshot symlink $file"
  done
  ln -s "$SYMLINK_TARGET" "$SYMLINK_OUT" || fail 'could not create the symlink-destination control'
  assert_output_refusal symlink-destination "$SYMLINK_OUT"
  [ -L "$SYMLINK_OUT" ] || fail 'symlink destination was replaced'
  for file in progress.tsv video.raw audio.s16le streams.tsv run.manifest; do
    cmp -s "$RUN_BASE/symlink-$file.expected" "$SYMLINK_TARGET/$file" || fail "symlink target $file sentinel changed"
  done

  test_flags_out=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --test-output-failure short-write 2>&1)
  test_flags_rc=$?
  [ "$test_flags_rc" = 2 ] && printf '%s\n' "$test_flags_out" | grep -q '^usage:' || \
    fail 'the installed runner exposed a test-only I/O fault flag'

  BAD_GUEST_EXPECTATION="$RUN_BASE/wrong-guest.expect"
  sed 's/guest.report.verdict == 0x600d/guest.report.verdict == 0x0000/' "$EXPECTATION" > "$BAD_GUEST_EXPECTATION"
  cmp -s "$EXPECTATION" "$BAD_GUEST_EXPECTATION" && fail 'wrong-guest control did not change the expectation'
  run_installed_failure wrong-guest assertions "$BAD_GUEST_EXPECTATION" guest-verdict
  BAD_VIDEO_EXPECTATION="$RUN_BASE/missing-video.expect"
  sed 's/video.frames == 1/video.frames == 2/' "$EXPECTATION" > "$BAD_VIDEO_EXPECTATION"
  cmp -s "$EXPECTATION" "$BAD_VIDEO_EXPECTATION" && fail 'missing-observation control did not change the expectation'
  run_installed_failure missing-video-observation assertions "$BAD_VIDEO_EXPECTATION" video-count

  run_test_consumer_failure open file-open --test-output-failure open
  run_test_consumer_failure short-write file-write --test-output-failure short-write
  run_test_consumer_failure flush file-flush --test-output-failure flush
  run_test_consumer_failure close file-close --test-output-failure close
  run_test_consumer_failure overflow offset-overflow --test-output-failure overflow
  run_test_consumer_failure cleanup cleanup --test-output-failure cleanup
  [ -s "$RUN_BASE/failure-cleanup/.progress.tsv.stage" ] || fail 'cleanup fault did not leave the injected partial stage'
  rm -rf "$RUN_BASE/failure-cleanup"

  ZERO_OUT="$RUN_BASE/zero-length-audio-output"
  zero_out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --output-dir "$ZERO_OUT" \
    --test-output-zero-length-audio 2>&1)
  zero_rc=$?
  [ "$zero_rc" = 0 ] || fail 'zero-length audio append probe failed'
  printf '%s\n' "$zero_out" | grep -q '^OUTPUT-TEST zero-length audio append accepted bytes=0 samples=0 data=NULL$' || \
    fail 'zero-length audio append probe did not report the empty-chunk case'
  is_complete_output "$ZERO_OUT" || fail 'zero-length audio probe did not produce a complete twin'
  for file in progress.tsv video.raw audio.s16le streams.tsv; do
    cmp -s "$OUT/$file" "$ZERO_OUT/$file" || fail "zero-length audio probe changed published $file"
  done
  [ "$(head -n 1 "$OUT/run.manifest")" = superfriendo-run-manifest-v1 ] || fail 'installed run lost its package-bound manifest format'
  [ "$(head -n 1 "$ZERO_OUT/run.manifest")" = superfriendo-unbound-run-manifest-v1 ] || \
    fail 'source-consumer run did not use its distinct unbound manifest format'
  for key in progress video audio; do
    [ "$(manifest_value "$OUT/run.manifest" "replay_digest.$key")" = \
      "$(manifest_value "$ZERO_OUT/run.manifest" "replay_digest.$key")" ] || \
      fail "zero-length audio probe changed replay_digest.$key"
  done

  INTERRUPT_OUT="$RUN_BASE/interrupted-output"
  INTERRUPT_READY="$RUN_BASE/interrupted.ready"
  INTERRUPT_LOG="$RUN_BASE/interrupted.log"
  ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --output-dir "$INTERRUPT_OUT" \
    --test-output-block-after-begin "$INTERRUPT_READY" > "$INTERRUPT_LOG" 2>&1 &
  interrupt_pid=$!
  interrupt_wait=0
  while [ ! -e "$INTERRUPT_READY" ] && [ "$interrupt_wait" -lt 200 ]; do
    sleep 0.05
    interrupt_wait=$((interrupt_wait + 1))
  done
  if [ ! -e "$INTERRUPT_READY" ]; then
    kill -TERM "$interrupt_pid" 2>/dev/null || true
    wait "$interrupt_pid" 2>/dev/null || true
    fail 'interrupt control did not reach its post-begin barrier'
  fi
  kill -TERM "$interrupt_pid" || fail 'could not interrupt the test consumer at the post-begin barrier'
  wait "$interrupt_pid" 2>/dev/null
  interrupt_rc=$?
  [ "$interrupt_rc" != 0 ] || fail 'interrupted test consumer exited successfully'
  [ ! -e "$INTERRUPT_OUT/run.manifest" ] || fail 'interrupted output published a completion marker'
  assert_no_success_digest "$(cat "$INTERRUPT_LOG")" interrupted-run

  CONCURRENT_OUT="$RUN_BASE/concurrent-output"
  CONCURRENT_A="$RUN_BASE/concurrent-a.log"
  CONCURRENT_B="$RUN_BASE/concurrent-b.log"
  ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --package-manifest "$PACKAGE_MANIFEST" \
    --output-dir "$CONCURRENT_OUT" > "$CONCURRENT_A" 2>&1 &
  concurrent_a=$!
  ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --package-manifest "$PACKAGE_MANIFEST" \
    --output-dir "$CONCURRENT_OUT" > "$CONCURRENT_B" 2>&1 &
  concurrent_b=$!
  wait "$concurrent_a"
  concurrent_a_rc=$?
  wait "$concurrent_b"
  concurrent_b_rc=$?
  if [ "$concurrent_a_rc" = 0 ] && [ "$concurrent_b_rc" != 0 ]; then
    owner_log=$CONCURRENT_A
    refused_log=$CONCURRENT_B
    refused_rc=$concurrent_b_rc
  elif [ "$concurrent_b_rc" = 0 ] && [ "$concurrent_a_rc" != 0 ]; then
    owner_log=$CONCURRENT_B
    refused_log=$CONCURRENT_A
    refused_rc=$concurrent_a_rc
  else
    fail "same-directory writers did not have exactly one owner (exit $concurrent_a_rc / $concurrent_b_rc)"
  fi
  [ "$refused_rc" = 2 ] || fail 'the competing same-directory writer did not exit as a refusal'
  printf '%s\n' "$(cat "$refused_log")" | grep -q '^REFUSED: output.destination' || \
    fail 'the competing writer did not report an owned-destination refusal'
  assert_no_success_digest "$(cat "$refused_log")" competing-writer
  is_complete_output "$CONCURRENT_OUT" || fail 'the exclusive owner did not publish a complete run'
  printf '%s\n' "$(cat "$owner_log")" | grep -Fqx 'ASSERT-OK guest-verdict' || \
    fail 'the exclusive owner did not complete the semantic guest assertion'

  echo 'runner-output: installed-runner, output-failure, interruption, overwrite, concurrency, and repeatability controls passed'
else
  echo 'runner-output: installed S0 frame-tap produced separate completed observations'
fi
