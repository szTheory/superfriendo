#!/bin/bash
# checks/runner-output.sh - installed xkq-run raw-output proof (Phase 4, plan 01).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/phase04-runner}
if [ -z "${CHECK_BUILD_ID:-}" ]; then
  TREE_ID=$(/bin/bash scripts/tree-hash.sh) || exit 2
  TREE_ID=${TREE_ID%% *}
  CHECK_BUILD_ID=$(printf '%s' "$TREE_ID" | cut -c1-16)
fi
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL
export CHECK_BUILD_ID
MODE=${1:---selftest}
case "$MODE" in
  --happy-path|--selftest|--control|--tdd) ;;
  *) echo 'usage: runner-output.sh [--happy-path|--selftest|--control|--tdd]' >&2; exit 2 ;;
esac

TARGET_TEST='installed S0 replay publishes separate progress, raw video, and raw audio after guest PASS'
WORK="$CHECK_OUT/runner-output"
LOG="$WORK/setup.log"
PASS="$CHECK_OUT/fixtures/s0/frame-red-content.sfc"
S0_DIR="$CHECK_OUT/fixtures/s0"
REPLAY="$CHECK_OUT/consumer-build/xkq-replay"
RUNNER="$CHECK_OUT/prefix-moved/bin/xkq-run"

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
CHECK_OUT="$CHECK_OUT" /bin/bash checks/s0-replay.sh --frame-tap >"$WORK/frame-tap.tap" 2>&1 || {
  cat "$WORK/frame-tap.tap" >&2
  echo 'FAIL-REASON: runner.output established S0 frame-tap did not pass'
  exit 2
}

CONTENT="$S0_DIR/diag-s0-pass.sfc"
RECORDING="$S0_DIR/frame-red.xkqr"
EXPECTATION="$S0_DIR/frame-red.expect"
INSTALLED_PROFILE="$CHECK_OUT/prefix-moved/share/xkq/profiles/s0-ntsc-lorom.profile"
[ -s "$CONTENT" ] && [ -s "$RECORDING" ] && [ -s "$EXPECTATION" ] || {
  echo 'FAIL-REASON: runner.output frame-tap source artifacts are missing' >&2
  exit 2
}

if [ -x "$RUNNER" ]; then
  run_out=$(ASAN_OPTIONS=abort_on_error=1 "$RUNNER" --content "$CONTENT" --recording "$RECORDING" \
    --expect "$EXPECTATION" --profile-record "$INSTALLED_PROFILE" --output-dir "$OUT" 2>&1)
  run_rc=$?
else
  [ "$MODE" = --tdd ] || fail 'installed bin/xkq-run is missing from the moved prefix'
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

printf '%s\n' "$run_out"
if [ "$guest_pass" != 1 ]; then
  echo 'FAIL-REASON: runner.output guest PASS assertion was not observed'
  exit 1
fi
if [ -n "$missing" ]; then
  echo "FAIL-REASON: runner.output completed replay is missing raw observations:$missing"
  exit 1
fi

[ -x "$RUNNER" ] || fail 'the positive result did not invoke installed bin/xkq-run'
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
STREAM_ROWS=$(awk -F '\t' 'NR > 1 { if ($1 == "progress") p++; else if ($1 == "video") v++; else if ($1 == "audio") a++; else bad++ }
  END { printf "%d %d %d %d\n", p + 0, v + 0, a + 0, bad + 0 }' "$OUT/streams.tsv")
[ "$VIDEO_BYTES" = 114688 ] || fail "raw video geometry is not 256x224x2 bytes: $VIDEO_BYTES"
[ "$AUDIO_BYTES" = 596 ] || fail "raw counted-silence sample count is not 149 S16LE stereo frames: $AUDIO_BYTES"
[ "$PROGRESS_ROWS" = 74 ] || fail "progress.tsv does not contain the 74 ordered advance observations: $PROGRESS_ROWS"
[ "$STREAM_ROWS" = '74 1 74 0' ] || fail "streams.tsv descriptor row counts differ: $STREAM_ROWS"
awk -F '\t' 'NR == 2 { if ($1 != 0 || $2 != 1400 || $3 != 0 || $4 != 0 || $8 != 2 || $9 != 1400) exit 1 }
  NR == 75 { if ($1 != 73 || $2 != 100004 || $3 != 1 || $4 != 1 || $8 != 149 || $9 != 1188) exit 1 }
  END { if (NR != 75) exit 1 }' "$OUT/progress.tsv" || fail 'progress.tsv first or final ordered machine-progress observation differs'
awk -F '\t' '$1 == "video" { if ($2 != 0 || $3 != 0 || $4 != 114688 || $5 != 98816 ||
  $6 != 256 || $7 != 224 || $8 != 512 || $9 != 1 || $10 != 0 || $11 != 1 || $21 != 98801) exit 1; n++ }
  $1 == "audio" { samples += $15; if ($12 != 32000 || $13 != 2 || $14 != 1 || $15 <= 0) exit 1 }
  END { if (n != 1 || samples != 149) exit 1 }' "$OUT/streams.tsv" || \
  fail 'streams.tsv public video/audio descriptors differ from the hand-derived S0 expectations'
od -An -v -tu1 "$OUT/audio.s16le" | awk '{ for (i = 1; i <= NF; i++) if ($i != 0) exit 1; n += NF }
  END { if (n != 596) exit 1 }' || fail 'silent-count-model raw S16LE bytes are not 149 zero stereo frames'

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
[ "$(manifest_value "$OUT/run.manifest" audio)" = silent-count-model ] || \
  fail 'run.manifest changed the silent-count audio limitation'
[ "$(manifest_value "$OUT/run.manifest" ipl)" = not-executed ] || fail 'run.manifest says protected IPL was executed'
case "$(cat "$OUT/run.manifest")" in *"$CHECK_OUT"*) fail 'run.manifest contains a host output path' ;; esac
echo 'runner-output: installed S0 frame-tap produced separate completed observations'
