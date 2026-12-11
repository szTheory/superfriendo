#!/bin/bash
# checks/l0-replay.sh - the good input recording replays end to end and is JUDGED (RUN-02, ROADMAP SC2).
# Runs the relocated, sanitized consumer superfriendo-replay (built by checks/build-relocate.sh from the
# MOVED install prefix) on fixtures/l0/good.xkqr and the generated diag-l0 content with
# `--expect fixtures/l0/expect-good.txt`. The hand-derived assertions in that file judge the run
# (progress ticks, frames and events, the latch xor, video size and pixels, audio counts, silence
# and tone); no count is compared here, so a defect prints exactly one FAIL-REASON line
# (l0.assertions, printed by the consumer). This script requires: exit 0; one `ASSERT-OK ID` line
# per assert line of the expectation file, in file order, and no `ASSERT-FAIL`; all of them
# BEFORE the first `digest.` line (D-19: the semantic judgement comes first); then exactly three
# digest lines, digest.progress, digest.video and digest.audio, each ending
# `(repeatability observation)`, and no other `digest.` line (l0.digest-lines).
# `--control` replays a content variant with ticks_per_frame 8 (a recording whose content
# hash is rewritten to match) and must fail with l0.assertions.
# Needs CHECK_OUT/consumer-build/superfriendo-replay and CHECK_OUT/fixtures/diag-l0.bin (exit 2 otherwise).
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
BIN="$CHECK_OUT/consumer-build/superfriendo-replay"
FIX="$CHECK_OUT/fixtures/diag-l0.bin"
REC="$ROOT/fixtures/l0/good.xkqr"
EXP="$ROOT/fixtures/l0/expect-good.txt"
[ -x "$BIN" ] || { echo "ENV: $BIN is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
[ -f "$FIX" ] || { echo "ENV: $FIX is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }
[ -f "$EXP" ] || { echo "ENV: $EXP is missing" >&2; exit 2; }
[ -f "$REC" ] || { echo "ENV: $REC is missing" >&2; exit 2; }

run_audio_shape_controls() {
  local exp="$CHECK_OUT/l0-audio-shape.expect" mutation reason out rc reason_count
  printf 'assert claimed-total audio.samples_total >= 1\nassert claimed-chunk audio.f0.samples >= 1\n' \
    > "$exp" || return 2
  for mutation in channels format truncated extra max-count; do
    case "$mutation" in
      channels) reason=l0.audio-channels ;;
      format) reason=l0.audio-format ;;
      truncated|max-count) reason=l0.audio-truncated ;;
      extra) reason=l0.audio-count ;;
    esac
    out=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --content "$FIX" --recording "$REC" --expect "$exp" \
      --test-audio-mutation "$mutation" 2>&1)
    rc=$?
    reason_count=$(printf '%s\n' "$out" | grep -c '^FAIL-REASON: ' || true)
    if [ "$rc" != 1 ] || [ "$reason_count" != 1 ] || \
       ! printf '%s\n' "$out" | grep -Fqx "FAIL-REASON: $reason" || \
       printf '%s\n' "$out" | grep -q '^digest\.' || \
       printf '%s\n' "$out" | grep -q '^ASSERT-OK claimed-'; then
      printf '%s\n' "$out" | sed '/^FAIL-REASON: /d' >&2
      rm -f "$exp"
      echo "FAIL-REASON: l0.audio-control mutation=$mutation did not stop before observations with reason=$reason"
      return 1
    fi
    printf 'L0-AUDIO-CONTROL %s ok reason=%s\n' "$mutation" "$reason"
  done
  rm -f "$exp"
}

run_audio_shape_controls || exit $?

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

CONTENT=$FIX
RUNREC=$REC
if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-l0replay.XXXXXX") || exit 2
  trap 'rm -rf "$D"' EXIT
  cp "$FIX" "$D/variant.bin" || exit 2
  printf '\010' | dd of="$D/variant.bin" bs=1 seek=10 conv=notrunc 2>/dev/null   # ticks_per_frame 4 -> 8
  VH=$(sha256_of "$D/variant.bin")
  awk -v h="$VH" '/^content_sha256=/ { print "content_sha256=" h; next } { print }' "$REC" > "$D/variant.xkqr" || exit 2
  CONTENT="$D/variant.bin"
  RUNREC="$D/variant.xkqr"
fi

OUT=$(ASAN_OPTIONS=abort_on_error=1 "$BIN" --content "$CONTENT" --recording "$RUNREC" --expect "$EXP" 2>&1)
RC=$?
printf '%s\n' "$OUT"
if [ "$RC" != 0 ]; then
  # the consumer prints its own single FAIL-REASON (l0.assertions, facade.*, ...); add one only if absent
  printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: ' || echo "FAIL-REASON: l0.run superfriendo-replay exited $RC"
  exit 1
fi

# One ASSERT-OK per assert line of the expectation file, in order, no ASSERT-FAIL, all before the digests.
WANT_IDS=$(grep '^assert ' "$EXP" | cut -d' ' -f2)
GOT_IDS=$(printf '%s\n' "$OUT" | grep '^ASSERT-OK ' | cut -d' ' -f2)
if [ -z "$WANT_IDS" ] || [ "$WANT_IDS" != "$GOT_IDS" ] || printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL '; then
  echo "FAIL-REASON: l0.assertions the ASSERT-OK lines do not match the assert lines of expect-good.txt"
  exit 1
fi
LAST_ASSERT=$(printf '%s\n' "$OUT" | grep -n '^ASSERT-' | tail -n 1 | cut -d: -f1)
FIRST_DIGEST=$(printf '%s\n' "$OUT" | grep -n '^digest\.' | head -n 1 | cut -d: -f1)
if [ -z "$FIRST_DIGEST" ] || [ "$LAST_ASSERT" -ge "$FIRST_DIGEST" ]; then
  echo "FAIL-REASON: l0.digest-lines a digest line was printed before the last assertion"
  exit 1
fi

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
echo "l0-replay: good.xkqr replayed through the moved-prefix consumer, $(printf '%s\n' "$WANT_IDS" | grep -c .) hand-derived assertions held, three digests observed"
