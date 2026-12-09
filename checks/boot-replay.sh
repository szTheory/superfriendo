#!/bin/bash
# checks/boot-replay.sh - the original boot-envelope guest replays through the integrated core with SEMANTIC
# assertions (BOOT-04, rung L4: "this build, this recording, N frames").
# Usage: boot-replay.sh [--control]
# Lane: owner-local (the ROM is generated-build-only: it needs the pinned cc65 prefix from
# scripts/cc65-toolchain.sh --install; absent -> exit 2 with the install command, never a skip).
# Runs, through the sanitized installed consumer (xkq-replay, built once per tree state by consumer_ensure in
# scripts/lib/consumer-stamp.sh and shared with checks/scenario-replay.sh and checks/prism-replay.sh):
#   the committed fixtures/boot/boot.xkqr recording with expected-boot.expect concatenated with
#   expected-boot-pixels.expect (model-derived report fields plus hand-derived pixels on the model-derived last
#   static frame); every assert line must produce ASSERT-OK and no ASSERT-FAIL; the pixel file must assert only
#   the model-derived last frame (frames-1); a second run must reproduce the report fields and named pixels and
#   have the same three digest.* lines (repeatability only, never accuracy).
# Every expected value comes from tools/boot-model.c or by-hand arithmetic, never from an emulator run.
# --control mutates one thing at a time; each must be caught with its own reason: boot.pixel-wrong (a wrong
# hand-derived pixel), boot.verdict-guard (an expectation with no semantic guest assertion), boot.expect-refused
# (a malformed guest.wram field), boot.content (a changed ROM byte). The control ends with
# boot.replay-control-detected (exit 1). Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/boot-replay"
BD="$ROOT/fixtures/boot"
REPLAY="$CHECK_OUT/consumer-build/xkq-replay"
CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: boot-replay.sh [--control]" >&2; exit 2 ;;
esac

/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --verify >/dev/null 2>"$CHECK_OUT/cc65-verify.err"
vrc=$?
if [ "$vrc" != 0 ]; then
  cat "$CHECK_OUT/cc65-verify.err" >&2
  echo "ENV: the pinned cc65 is not usable (exit $vrc); install it with: /bin/bash scripts/cc65-toolchain.sh --install" >&2
  exit 2
fi
. "$ROOT/scripts/lib/consumer-stamp.sh"
consumer_ensure || exit $?
[ -x "$REPLAY" ] || { echo "ENV: $REPLAY is missing" >&2; exit 2; }

rm -rf "$W"; mkdir -p "$W" || exit 2
/bin/bash "$ROOT/scripts/build-boot.sh" --out "$W/a" >"$W/build.log" 2>&1 || { cat "$W/build.log"; exit 1; }
ROM="$W/a/boot-guest.sfc"
want=$(cut -d' ' -f1 "$BD/rom.sha256")
got=$(shasum -a 256 "$ROM" | cut -d' ' -f1)
[ "$want" = "$got" ] || { echo "FAIL-REASON: boot.rom-hash built $got, pinned $want"; exit 1; }
/bin/bash "$ROOT/scripts/boot-expected.sh" --check || exit 1

cat "$BD/expected-boot.expect" "$BD/expected-boot-pixels.expect" > "$W/boot-all.expect" || exit 2

# replay CONTENT RECORDING EXPECT [EXTRA...] : prints the run; sets OUT and RC
replay() {
  local content=$1 rec=$2 exp=$3
  shift 3
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$content" --recording "$rec" \
    --profile s0-ntsc-lorom --expect "$exp" "$@" 2>&1)
  RC=$?
}
count_asserts() { grep -c '^assert ' "$1"; }

core_checks() {
  local n ok trace frames last pixframes first_report first_asserts first_digest
  replay "$ROM" "$BD/boot.xkqr" "$W/boot-all.expect"
  n=$(count_asserts "$W/boot-all.expect"); ok=$(printf '%s\n' "$OUT" | grep -c '^ASSERT-OK ')
  if [ "$RC" != 0 ] || [ "$ok" != "$n" ] || printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL'; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: boot.report-wrong the boot recording: $ok of $n assertions held (exit $RC)"; return 1
  fi
  echo "BOOT-REPLAY report and pixels $ok/$n assertions held"
  # The pixel file must assert only the model-derived last static frame, never an early frame: frames and
  # last_frame come from the model trace (tools/boot-model.c), not from the run.
  trace=$(/bin/bash "$ROOT/scripts/boot-expected.sh" --trace boot) || return 1
  frames=$(printf '%s\n' "$trace" | sed -n 's/^frames=//p')
  last=$(printf '%s\n' "$trace" | sed -n 's/^last_frame=//p')
  [ -n "$frames" ] && [ -n "$last" ] || { echo "FAIL-REASON: boot.frame-model the model did not report frames and last_frame"; return 1; }
  [ "$last" = "$((frames - 1))" ] || { echo "FAIL-REASON: boot.frame-model last_frame $last is not frames-1 ($frames)"; return 1; }
  pixframes=$(sed -n 's/^assert [^ ]* video\.f\([0-9][0-9]*\)\.px(.*/\1/p' "$BD/expected-boot-pixels.expect" | sort -u | tr '\n' ' ')
  [ "$pixframes" = "$last " ] || { echo "FAIL-REASON: boot.frame-model pixel file asserts frame(s) '$pixframes', the model's last frame is $last"; return 1; }
  echo "BOOT-REPLAY pixel file asserts only the model-derived last frame $last of $frames"
  # Idempotency: a second run must reproduce the report fields, the named pixels and the digests.
  first_report=$(printf '%s\n' "$OUT" | grep -E '^(guest\.report\.|progress\.|video\.frames=)')
  first_asserts=$(printf '%s\n' "$OUT" | grep '^ASSERT-OK ')
  first_digest=$(printf '%s\n' "$OUT" | grep '^digest\.')
  [ -n "$first_digest" ] || { echo "FAIL-REASON: boot.digest-unstable the first run emitted no digest lines"; return 1; }
  replay "$ROM" "$BD/boot.xkqr" "$W/boot-all.expect"
  if [ "$RC" != 0 ]; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: boot.idempotency a second run exited $RC"; return 1
  fi
  [ "$(printf '%s\n' "$OUT" | grep -E '^(guest\.report\.|progress\.|video\.frames=)')" = "$first_report" ] \
    || { echo "FAIL-REASON: boot.idempotency a second run changed a report field"; return 1; }
  [ "$(printf '%s\n' "$OUT" | grep '^ASSERT-OK ')" = "$first_asserts" ] \
    || { echo "FAIL-REASON: boot.idempotency a second run changed an assertion or named pixel"; return 1; }
  [ "$(printf '%s\n' "$OUT" | grep '^digest\.')" = "$first_digest" ] \
    || { echo "FAIL-REASON: boot.digest-unstable a second boot run changed a digest"; return 1; }
  echo "BOOT-REPLAY second run reproduces the report fields and named pixels; digests equal (repeatability observation only)"
  return 0
}

if [ "$CONTROL" = 0 ]; then
  core_checks || exit 1
  echo "boot-replay: original boot-envelope guest (profile s0-ntsc-lorom model, ROM $want) replays the committed recording with model-derived report and hand-derived pixel assertions; digests are repeatability only; no hardware, accuracy or compatibility claim"
  exit 0
fi

# ---- controls: each mutation must be caught with its own reason
core_checks >"$W/ctl-base.out" 2>&1 || { cat "$W/ctl-base.out"; echo "FAIL-REASON: boot.control-baseline the unmutated replay does not pass"; exit 2; }
caught() { echo "BOOT-CONTROL $1 ok reason=$2"; }
missed() { printf '%s\n' "$OUT"; echo "FAIL-REASON: boot.control-missed $1 was not detected as $2"; exit 2; }

# (1) a wrong hand-derived pixel: advance the last hex digit of the first pixel assertion
name=$(awk '/^assert [A-Za-z0-9_-]+ video\.f/ { print $2; exit }' "$BD/expected-boot-pixels.expect")
[ -n "$name" ] || { echo "FAIL-REASON: boot.control-baseline no pixel assertion in expected-boot-pixels.expect"; exit 2; }
awk -v n="$name" '
  BEGIN { d = "0123456789abcdef" }
  $1 == "assert" && $2 == n && !done {
    c = substr($0, length($0)); i = index(d, c)
    $0 = substr($0, 1, length($0) - 1) substr(d, (i % 16) + 1, 1); done = 1 }
  { print }' "$BD/expected-boot-pixels.expect" > "$W/m1-pixels.expect"
cat "$BD/expected-boot.expect" "$W/m1-pixels.expect" > "$W/m1.expect"
cmp -s "$W/boot-all.expect" "$W/m1.expect" && { echo "FAIL-REASON: boot.control-baseline mutation 1 changed nothing"; exit 2; }
replay "$ROM" "$BD/boot.xkqr" "$W/m1.expect"
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -Fqx "ASSERT-FAIL $name"; then caught wrong-pixel boot.pixel-wrong; else missed wrong-pixel boot.pixel-wrong; fi

# (2) an expectation with no semantic guest assertion is refused
printf 'assert progress-only progress.ticks >= 2000000\n' > "$W/m2.expect"
replay "$ROM" "$BD/boot.xkqr" "$W/m2.expect" --expect-refusal expect.guest-verdict
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.guest-verdict'; then caught no-semantic-assertion boot.verdict-guard; else missed no-semantic-assertion boot.verdict-guard; fi

# (3) a guest.wram field the grammar must refuse: address past 128 KiB, width 5, uppercase hex, no width
for bad in 'guest.wram.20000.2' 'guest.wram.1f44.5' 'guest.wram.1F44.2' 'guest.wram.1f44'; do
  printf 'assert w %s == 1\n' "$bad" > "$W/m3.expect"
  replay "$ROM" "$BD/boot.xkqr" "$W/m3.expect" --expect-refusal expect.syntax
  if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.syntax'; then :; else missed "bad-field:$bad" boot.expect-refused; fi
done
caught bad-wram-field boot.expect-refused

# (4) a changed ROM byte is refused by the recording's content hash
cp "$ROM" "$W/m4.sfc" || exit 2
printf '\377' | dd of="$W/m4.sfc" bs=1 seek=100 conv=notrunc 2>/dev/null
cmp -s "$ROM" "$W/m4.sfc" && { echo "FAIL-REASON: boot.control-baseline mutation 4 changed nothing"; exit 2; }
replay "$W/m4.sfc" "$BD/boot.xkqr" "$W/boot-all.expect" --expect-refusal recording.content-hash
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: recording.content-hash'; then caught changed-rom boot.content; else missed changed-rom boot.content; fi

echo "FAIL-REASON: boot.replay-control-detected four mutations (wrong pixel, missing semantic assertion, malformed guest.wram field, changed ROM) were each rejected with their own reason"
exit 1
