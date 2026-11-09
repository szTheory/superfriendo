#!/bin/bash
# checks/l0-replay.sh - the good input recording replays end to end (RUN-02, ROADMAP SC2).
# Runs the relocated, sanitized consumer xkq-replay (built by checks/build-relocate.sh from the
# MOVED install prefix) on fixtures/l0/good.xkqr and the generated diag-l0 content, and asserts
# the counts that follow from the recording and from the spec: progress.ticks equals the
# recording `end`, progress.frames equals end / ticks_per_frame (4, fixtures/l0/diag-l0.spec),
# progress.events_applied equals the number of event lines, video.frames and audio.chunks equal
# frames, and the audio samples the consumer received equal the core's own counter and
# frames * 400 / 3 (the spec's audio_num/audio_den). Failures print `FAIL-REASON: l0.FIELD`.
# `--control` replays a content variant with ticks_per_frame 8 (a recording whose content
# hash is rewritten to match) and must fail with l0.frames.
# Needs CHECK_OUT/consumer-build/xkq-replay and CHECK_OUT/fixtures/diag-l0.bin (exit 2 otherwise).
# Never sets detect_leaks=1 (LeakSanitizer is unsupported on macOS; the consumer counts allocator calls).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: l0-replay.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
BIN="$CHECK_OUT/consumer-build/xkq-replay"
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
REC="$ROOT/fixtures/l0/good.xkqr"
TPF=4   # ticks_per_frame of the generated content (fixtures/l0/diag-l0.spec)
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }
[ -f "$REC" ] || { echo "ENV: $REC is missing" >&2; exit 2; }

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

END=$(awk -F= '$1 == "end" { print $2 }' "$REC")
EVENTS=$(grep -c '^at=' "$REC")
case "$END" in ''|*[!0-9]*) echo "ENV: cannot read end from $REC" >&2; exit 2 ;; esac
EXPECT_FRAMES=$((END / TPF))
EXPECT_SAMPLES=$((EXPECT_FRAMES * 400 / 3))

CONTENT=$FIX
RUNREC=$REC
if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-l0replay.XXXXXX") || exit 2
  trap 'rm -rf "$D"' EXIT
  cp "$FIX" "$D/variant.bin" || exit 2
  printf '\010' | dd of="$D/variant.bin" bs=1 seek=10 conv=notrunc 2>/dev/null   # ticks_per_frame 4 -> 8
  VH=$(sha256_of "$D/variant.bin")
  awk -v h="$VH" '/^content_sha256=/ { print "content_sha256=" h; next } { print }' "$REC" > "$D/variant.xkqr" || exit 2
  CONTENT="$D/variant.bin"
  RUNREC="$D/variant.xkqr"
fi

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --content "$CONTENT" --recording "$RUNREC" 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ]; then
  echo "FAIL-REASON: l0.run xkq-replay exited $RC"
  exit 1
fi

field() { printf '%s\n' "$OUT" | awk -F= -v k="$1" '$1 == k { print $2 }'; }
expect() {  # expect FIELD WANT
  local got
  got=$(field "$1")
  if [ "$got" != "$2" ]; then
    echo "FAIL-REASON: l0.$3 $1 is '$got', expected '$2'"
    exit 1
  fi
}
expect progress.ticks "$END" ticks
expect progress.frames "$EXPECT_FRAMES" frames
expect progress.events_applied "$EVENTS" events
expect video.frames "$EXPECT_FRAMES" video
expect audio.chunks "$EXPECT_FRAMES" audio
expect audio.samples_total "$EXPECT_SAMPLES" samples
expect progress.audio_samples_total "$EXPECT_SAMPLES" samples

# D-19: exactly three separate digests, each labelled a repeatability observation, no combined one.
DIGEST_LINES=$(printf '%s\n' "$OUT" | grep '^digest\.')
DIGEST_OK=$(printf '%s\n' "$DIGEST_LINES" | grep -Ec '^digest\.(progress|video|audio)=[0-9a-f]{64} \(repeatability observation\)$')
DIGEST_KINDS=$(printf '%s\n' "$DIGEST_LINES" | sed 's/=.*//' | sort | tr '\n' ' ')
if [ "$DIGEST_OK" != 3 ] || [ "$DIGEST_KINDS" != "digest.audio digest.progress digest.video " ]; then
  echo "FAIL-REASON: l0.digest-lines expected exactly digest.progress, digest.video and digest.audio (repeatability observation), got: $DIGEST_KINDS"
  exit 1
fi

if [ "$CONTROL" = 1 ]; then
  echo "FAIL-REASON: l0.control the variant content passed every assertion"
  exit 1
fi
echo "l0-replay: good.xkqr replayed through the moved-prefix consumer: ticks=$END frames=$EXPECT_FRAMES events=$EVENTS"
