#!/bin/bash
# checks/scenario-replay.sh - the original "Frog Hop" scenario replays through the integrated core with
# SEMANTIC assertions (PPU-02, rung L4: "this build, this recording, N frames").
# Usage: scenario-replay.sh [--control]
# Lane: owner-local (the ROM is generated-build-only: it needs the pinned cc65 prefix from
# scripts/cc65-toolchain.sh --install; absent -> exit 2 with the install command, never a skip).
# Runs, through the sanitized installed consumer (xkq-replay from the relocated prefix):
#   short.xkqr with fixtures/scenario/expected-short.expect (model-derived WRAM state block via
#             guest.wram.ADDR.WIDTH, report fields, event count);
#   full.xkqr  with expected-full.expect + expected-pixels.expect (model-derived WRAM state plus hand-derived
#             pixel colours at named frames, from assets.spec) and a second run whose three digests must
#             equal the first (repeatability only, never accuracy);
#   a boundary pair: end=REC_MAX_END (100000000) is accepted and runs, end=REC_MAX_END+1 is refused
#             recording.limit.
# Every expected value comes from tools/scenario-model.c or by-hand arithmetic, never from an emulator run.
# --control mutates one thing at a time; each must be caught with its own reason: scenario.wram-wrong (a wrong
# WRAM value), scenario.pixel-wrong (a wrong pixel), scenario.input-dropped (one input event removed from the
# recording changes the semantic state), scenario.expect-refused (a malformed or out-of-range guest.wram field),
# scenario.verdict-guard (an S0 expectation with no semantic guest assertion), scenario.content (a changed ROM
# byte). The control ends with scenario.replay-control-detected (exit 1).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/scenario-replay"
SC="$ROOT/fixtures/scenario"
REPLAY="$CHECK_OUT/consumer-build/xkq-replay"
CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: scenario-replay.sh [--control]" >&2; exit 2 ;;
esac

/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --verify >/dev/null 2>"$CHECK_OUT/cc65-verify.err"
vrc=$?
if [ "$vrc" != 0 ]; then
  cat "$CHECK_OUT/cc65-verify.err" >&2
  echo "ENV: the pinned cc65 is not usable (exit $vrc); install it with: /bin/bash scripts/cc65-toolchain.sh --install" >&2
  exit 2
fi
if [ ! -x "$REPLAY" ] || [ ! -f "$CHECK_OUT/fixtures/diag-l0.bin" ]; then
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh || exit $?
fi
# Always rebuild the consumer: a stale xkq-replay without guest.wram would only fail later and less clearly.
CHECK_OUT="$CHECK_OUT" /bin/bash checks/build-relocate.sh >"$CHECK_OUT/scenario-replay-build.log" 2>&1 || {
  cat "$CHECK_OUT/scenario-replay-build.log"; exit 2; }
[ -x "$REPLAY" ] || { echo "ENV: $REPLAY is missing" >&2; exit 2; }

rm -rf "$W"; mkdir -p "$W" || exit 2
/bin/bash "$ROOT/scripts/build-scenario.sh" --out "$W/a" >"$W/build.log" 2>&1 || { cat "$W/build.log"; exit 1; }
ROM="$W/a/frog-hop.sfc"
want=$(cut -d' ' -f1 "$SC/rom.sha256")
got=$(shasum -a 256 "$ROM" | cut -d' ' -f1)
[ "$want" = "$got" ] || { echo "FAIL-REASON: scenario.rom-hash built $got, pinned $want"; exit 1; }
/bin/bash "$ROOT/scripts/scenario-expected.sh" --check || exit 1

cat "$SC/expected-full.expect" "$SC/expected-pixels.expect" > "$W/full-all.expect" || exit 2

# replay CONTENT RECORDING EXPECT [EXTRA...] : prints the run; sets RC
replay() {
  local content=$1 rec=$2 exp=$3
  shift 3
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$content" --recording "$rec" \
    --profile s0-ntsc-lorom --expect "$exp" "$@" 2>&1)
  RC=$?
}
count_asserts() { grep -c '^assert ' "$1"; }

core_checks() {
  local n ok
  replay "$ROM" "$W/a/short.xkqr" "$SC/expected-short.expect"
  n=$(count_asserts "$SC/expected-short.expect"); ok=$(printf '%s\n' "$OUT" | grep -c '^ASSERT-OK ')
  if [ "$RC" != 0 ] || [ "$ok" != "$n" ] || printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL'; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: scenario.wram-wrong short recording: $ok of $n assertions held (exit $RC)"; return 1
  fi
  echo "SCENARIO-REPLAY short $ok/$n assertions held"
  replay "$ROM" "$W/a/full.xkqr" "$W/full-all.expect"
  n=$(count_asserts "$W/full-all.expect"); ok=$(printf '%s\n' "$OUT" | grep -c '^ASSERT-OK ')
  if [ "$RC" != 0 ] || [ "$ok" != "$n" ] || printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL'; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: scenario.wram-wrong full recording: $ok of $n assertions held (exit $RC)"; return 1
  fi
  FIRST=$(printf '%s\n' "$OUT" | grep '^digest\.')
  echo "SCENARIO-REPLAY full $ok/$n assertions held (WRAM state block and pixels)"
  replay "$ROM" "$W/a/full.xkqr" "$W/full-all.expect"
  if [ "$RC" != 0 ] || [ "$(printf '%s\n' "$OUT" | grep '^digest\.')" != "$FIRST" ]; then
    echo "FAIL-REASON: scenario.digest-unstable a second full run changed a digest"; return 1
  fi
  echo "SCENARIO-REPLAY digests equal on a second run (repeatability observation only)"
  # boundary: REC_MAX_END accepted and run, REC_MAX_END+1 refused
  sed 's/^end=.*/end=100000000/' "$W/a/full.xkqr" > "$W/end-max.xkqr" || return 2
  printf 'assert magic guest.wram.1f40.2 == 17992\nassert ticks progress.ticks >= 100000000\nassert events progress.events_applied == 9\n' > "$W/end-max.expect"
  replay "$ROM" "$W/end-max.xkqr" "$W/end-max.expect"
  if [ "$RC" != 0 ] || [ "$(printf '%s\n' "$OUT" | grep -c '^ASSERT-OK ')" != 3 ]; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: scenario.boundary end=100000000 was not accepted and run"; return 1
  fi
  sed 's/^end=.*/end=100000001/' "$W/a/full.xkqr" > "$W/end-over.xkqr" || return 2
  replay "$ROM" "$W/end-over.xkqr" "$W/end-max.expect" --expect-refusal recording.limit
  if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: recording.limit'; then
    echo "FAIL-REASON: scenario.boundary end=100000001 was not refused recording.limit"; return 1
  fi
  echo "SCENARIO-REPLAY boundary end=100000000 accepted, end=100000001 refused recording.limit"
  return 0
}

if [ "$CONTROL" = 0 ]; then
  core_checks || exit 1
  echo "scenario-replay: original scenario Frog Hop (profile s0-ntsc-lorom model, ROM $want) replays the short and full recordings with model-derived WRAM and hand-derived pixel assertions; no hardware, accuracy or compatibility claim"
  exit 0
fi

# ---- controls: each mutation must be caught with its own reason
core_checks >"$W/ctl-base.out" 2>&1 || { cat "$W/ctl-base.out"; echo "FAIL-REASON: scenario.control-baseline the unmutated replay does not pass"; exit 2; }
caught() { echo "SCENARIO-CONTROL $1 ok reason=$2"; }
missed() { printf '%s\n' "$OUT"; echo "FAIL-REASON: scenario.control-missed $1 was not detected as $2"; exit 2; }

# (1) a wrong WRAM value (px 218 -> 219): the semantic oracle must fail on wram-px
sed 's/^assert wram-px guest.wram.1f44.2 == 218$/assert wram-px guest.wram.1f44.2 == 219/' "$W/full-all.expect" > "$W/m1.expect"
cmp -s "$W/full-all.expect" "$W/m1.expect" && { echo "FAIL-REASON: scenario.control-baseline mutation 1 changed nothing"; exit 2; }
replay "$ROM" "$W/a/full.xkqr" "$W/m1.expect"
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -Fqx 'ASSERT-FAIL wram-px'; then caught wrong-wram scenario.wram-wrong; else missed wrong-wram scenario.wram-wrong; fi

# (2) a wrong pixel (one colour bit)
sed 's/^assert f62-frog-green video.f62.px(124,177) == 0x2306$/assert f62-frog-green video.f62.px(124,177) == 0x2307/' "$W/full-all.expect" > "$W/m2.expect"
cmp -s "$W/full-all.expect" "$W/m2.expect" && { echo "FAIL-REASON: scenario.control-baseline mutation 2 changed nothing"; exit 2; }
replay "$ROM" "$W/a/full.xkqr" "$W/m2.expect"
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -Fqx 'ASSERT-FAIL f62-frog-green'; then caught wrong-pixel scenario.pixel-wrong; else missed wrong-pixel scenario.pixel-wrong; fi

# (3) one input event removed from the recording: the unchanged expectation must now fail semantically
awk '/^at=/ && !done { done = 1; next } { print }' "$W/a/full.xkqr" > "$W/m3.xkqr"
cmp -s "$W/a/full.xkqr" "$W/m3.xkqr" && { echo "FAIL-REASON: scenario.control-baseline mutation 3 changed nothing"; exit 2; }
replay "$ROM" "$W/m3.xkqr" "$W/full-all.expect"
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -Fqx 'ASSERT-FAIL wram-px'; then caught dropped-input scenario.input-dropped; else missed dropped-input scenario.input-dropped; fi

# (4) a guest.wram field the grammar must refuse: address past 128 KiB, and width 5
for bad in 'guest.wram.20000.2' 'guest.wram.1f44.5' 'guest.wram.1F44.2' 'guest.wram.1f44'; do
  printf 'assert w %s == 1\n' "$bad" > "$W/m4.expect"
  replay "$ROM" "$W/a/short.xkqr" "$W/m4.expect" --expect-refusal expect.syntax
  if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.syntax'; then :; else missed "bad-field:$bad" scenario.expect-refused; fi
done
caught bad-wram-field scenario.expect-refused

# (5) an S0 expectation without any semantic guest assertion is still refused
printf 'assert progress-only progress.ticks >= 990000\n' > "$W/m5.expect"
replay "$ROM" "$W/a/short.xkqr" "$W/m5.expect" --expect-refusal expect.guest-verdict
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.guest-verdict'; then caught no-semantic-assertion scenario.verdict-guard; else missed no-semantic-assertion scenario.verdict-guard; fi

# (6) a changed ROM byte is refused by the recording's content hash
cp "$ROM" "$W/m6.sfc" || exit 2
printf '\377' | dd of="$W/m6.sfc" bs=1 seek=100 conv=notrunc 2>/dev/null
replay "$W/m6.sfc" "$W/a/short.xkqr" "$SC/expected-short.expect" --expect-refusal recording.content-hash
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: recording.content-hash'; then caught changed-rom scenario.content; else missed changed-rom scenario.content; fi

echo "FAIL-REASON: scenario.replay-control-detected six mutations (WRAM value, pixel, dropped input, bad guest.wram field, missing semantic assertion, changed ROM) were each rejected with their own reason"
exit 1
