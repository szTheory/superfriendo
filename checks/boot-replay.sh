#!/bin/bash
# checks/boot-replay.sh - the original boot-envelope guest variants replay through the integrated core with
# SEMANTIC assertions (BOOT-01/BOOT-02/BOOT-04, rung L4: "this build, this recording, N frames").
# Usage: boot-replay.sh [--control]
# Lane: owner-local (the ROMs are generated-build-only: they need the pinned cc65 prefix from
# scripts/cc65-toolchain.sh --install; absent -> exit 2 with the install command, never a skip).
# Runs, through the sanitized installed consumer (superfriendo-replay, built once per tree state by consumer_ensure in
# scripts/lib/consumer-stamp.sh and shared with checks/scenario-replay.sh and checks/prism-replay.sh), the
# positive variants boot, boot-tile16 and boot-mosaic. For each variant:
#   the committed fixtures/boot/<variant>.xkqr recording with expected-<variant>.expect concatenated with
#   expected-<variant>-pixels.expect (model-derived report fields plus hand-derived pixels on the
#   model-derived last static frame); every assert line must produce ASSERT-OK and no ASSERT-FAIL; the pixel
#   file must assert only the model-derived last frame (frames-1); a second run must reproduce the report
#   fields and named pixels and have the same three digest.* lines (repeatability only, never accuracy).
# Every expected value comes from tools/boot-model.c or by-hand arithmetic, never from an emulator run.
# --control mutates one thing at a time; each must be caught with its own reason: boot.pixel-wrong (a wrong
# hand-derived pixel, per variant), boot.verdict-guard (an expectation with no semantic guest assertion),
# boot.expect-refused (a malformed guest.wram field), boot.content (a changed ROM byte, per variant). The
# control ends with boot.replay-control-detected (exit 1). Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/boot-replay"
BD="$ROOT/fixtures/boot"
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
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

# The positive variants share the same recording end and 7-frame window; each has its own pin, recording,
# expected state file and hand-derived pixel file.
VARIANTS="boot boot-tile16 boot-mosaic"

# pin_for VARIANT: the committed ROM-pin filename (base rom.sha256, others rom-<short>.sha256).
pin_for() {
  case "$1" in
    boot) echo rom.sha256 ;;
    boot-tile16) echo rom-tile16.sha256 ;;
    boot-mosaic) echo rom-mosaic.sha256 ;;
  esac
}

# build_variant VARIANT: build the variant ROM into $W/<variant> and verify its committed pin.
build_variant() {
  local v=$1 pin rom want got
  /bin/bash "$ROOT/scripts/build-boot.sh" --out "$W/$v" --variant "$v" >"$W/$v-build.log" 2>&1 \
    || { cat "$W/$v-build.log"; return 1; }
  rom="$W/$v/boot-guest.sfc"
  pin="$BD/$(pin_for "$v")"
  want=$(cut -d' ' -f1 "$pin")
  got=$(shasum -a 256 "$rom" | cut -d' ' -f1)
  [ "$want" = "$got" ] || { echo "FAIL-REASON: boot.rom-hash $v built $got, pinned $want"; return 1; }
  return 0
}

# replay CONTENT RECORDING EXPECT [EXTRA...] : prints the run; sets OUT and RC
replay() {
  local content=$1 rec=$2 exp=$3
  shift 3
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$content" --recording "$rec" \
    --profile s0-ntsc-lorom --expect "$exp" "$@" 2>&1)
  RC=$?
}
count_asserts() { grep -c '^assert ' "$1"; }

# core_checks VARIANT ROM: replay the variant recording against its concatenated expected pair, prove every
# assertion holds, prove the pixel file asserts only the model-derived last frame, and prove a second run is
# byte-identical (report fields, named pixels, digests).
core_checks() {
  local v=$1 rom=$2 n ok trace frames last pixframes first_report first_asserts first_digest
  local catf="$W/$v-all.expect"
  cat "$BD/expected-$v.expect" "$BD/expected-$v-pixels.expect" > "$catf" || return 1
  replay "$rom" "$BD/$v.xkqr" "$catf"
  n=$(count_asserts "$catf"); ok=$(printf '%s\n' "$OUT" | grep -c '^ASSERT-OK ')
  if [ "$RC" != 0 ] || [ "$ok" != "$n" ] || printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL'; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: boot.report-wrong the $v recording: $ok of $n assertions held (exit $RC)"; return 1
  fi
  echo "BOOT-REPLAY $v report and pixels $ok/$n assertions held"
  # The pixel file must assert only the model-derived last static frame, never an early frame: frames and
  # last_frame come from the model trace (tools/boot-model.c), not from the run.
  trace=$(/bin/bash "$ROOT/scripts/boot-expected.sh" --trace "$v") || return 1
  frames=$(printf '%s\n' "$trace" | sed -n 's/^frames=//p')
  last=$(printf '%s\n' "$trace" | sed -n 's/^last_frame=//p')
  [ -n "$frames" ] && [ -n "$last" ] || { echo "FAIL-REASON: boot.frame-model the model did not report frames and last_frame for $v"; return 1; }
  [ "$last" = "$((frames - 1))" ] || { echo "FAIL-REASON: boot.frame-model $v last_frame $last is not frames-1 ($frames)"; return 1; }
  pixframes=$(sed -n 's/^assert [^ ]* video\.f\([0-9][0-9]*\)\.px(.*/\1/p' "$BD/expected-$v-pixels.expect" | sort -u | tr '\n' ' ')
  [ "$pixframes" = "$last " ] || { echo "FAIL-REASON: boot.frame-model $v pixel file asserts frame(s) '$pixframes', the model's last frame is $last"; return 1; }
  echo "BOOT-REPLAY $v pixel file asserts only the model-derived last frame $last of $frames"
  # Idempotency: a second run must reproduce the report fields, the named pixels and the digests.
  first_report=$(printf '%s\n' "$OUT" | grep -E '^(guest\.report\.|progress\.|video\.frames=)')
  first_asserts=$(printf '%s\n' "$OUT" | grep '^ASSERT-OK ')
  first_digest=$(printf '%s\n' "$OUT" | grep '^digest\.')
  [ -n "$first_digest" ] || { echo "FAIL-REASON: boot.digest-unstable the first $v run emitted no digest lines"; return 1; }
  replay "$rom" "$BD/$v.xkqr" "$catf"
  if [ "$RC" != 0 ]; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: boot.idempotency a second $v run exited $RC"; return 1
  fi
  [ "$(printf '%s\n' "$OUT" | grep -E '^(guest\.report\.|progress\.|video\.frames=)')" = "$first_report" ] \
    || { echo "FAIL-REASON: boot.idempotency a second $v run changed a report field"; return 1; }
  [ "$(printf '%s\n' "$OUT" | grep '^ASSERT-OK ')" = "$first_asserts" ] \
    || { echo "FAIL-REASON: boot.idempotency a second $v run changed an assertion or named pixel"; return 1; }
  [ "$(printf '%s\n' "$OUT" | grep '^digest\.')" = "$first_digest" ] \
    || { echo "FAIL-REASON: boot.digest-unstable a second $v run changed a digest"; return 1; }
  echo "BOOT-REPLAY $v second run reproduces the report fields and named pixels; digests equal (repeatability observation only)"
  return 0
}

if [ "$CONTROL" = 0 ]; then
  for v in $VARIANTS; do
    build_variant "$v" || exit 1
    /bin/bash "$ROOT/scripts/boot-expected.sh" --check "$v" || exit 1
    core_checks "$v" "$W/$v/boot-guest.sfc" || exit 1
  done
  echo "boot-replay: original boot-envelope guest variants (boot, boot-tile16, boot-mosaic; profile s0-ntsc-lorom model) replay their committed recordings with model-derived report and hand-derived pixel assertions; digests are repeatability only; no hardware, accuracy or compatibility claim"
  exit 0
fi

# ---- controls: each mutation must be caught with its own reason
for v in $VARIANTS; do
  build_variant "$v" || exit 2
  core_checks "$v" "$W/$v/boot-guest.sfc" >"$W/ctl-base-$v.out" 2>&1 \
    || { cat "$W/ctl-base-$v.out"; echo "FAIL-REASON: boot.control-baseline $v the unmutated replay does not pass"; exit 2; }
done
caught() { echo "BOOT-CONTROL $1 ok reason=$2"; }
missed() { printf '%s\n' "$OUT"; echo "FAIL-REASON: boot.control-missed $1 was not detected as $2"; exit 2; }

# (1) a wrong hand-derived pixel per variant: advance the last hex digit of the first pixel assertion
for v in $VARIANTS; do
  name=$(awk '/^assert [A-Za-z0-9_-]+ video\.f/ { print $2; exit }' "$BD/expected-$v-pixels.expect")
  [ -n "$name" ] || { echo "FAIL-REASON: boot.control-baseline $v has no pixel assertion in expected-$v-pixels.expect"; exit 2; }
  awk -v n="$name" '
    BEGIN { d = "0123456789abcdef" }
    $1 == "assert" && $2 == n && !done {
      c = substr($0, length($0)); i = index(d, c)
      $0 = substr($0, 1, length($0) - 1) substr(d, (i % 16) + 1, 1); done = 1 }
    { print }' "$BD/expected-$v-pixels.expect" > "$W/m1-$v-pixels.expect"
  cat "$BD/expected-$v.expect" "$W/m1-$v-pixels.expect" > "$W/m1-$v.expect"
  cmp -s "$W/$v-all.expect" "$W/m1-$v.expect" && { echo "FAIL-REASON: boot.control-baseline $v wrong-pixel mutation changed nothing"; exit 2; }
  replay "$W/$v/boot-guest.sfc" "$BD/$v.xkqr" "$W/m1-$v.expect"
  if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -Fqx "ASSERT-FAIL $name"; then caught "wrong-pixel:$v" boot.pixel-wrong; else missed "wrong-pixel:$v" boot.pixel-wrong; fi
done

# (2) an expectation with no semantic guest assertion is refused (grammar control, base recording)
printf 'assert progress-only progress.ticks >= 2000000\n' > "$W/m2.expect"
replay "$W/boot/boot-guest.sfc" "$BD/boot.xkqr" "$W/m2.expect" --expect-refusal expect.guest-verdict
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.guest-verdict'; then caught no-semantic-assertion boot.verdict-guard; else missed no-semantic-assertion boot.verdict-guard; fi

# (3) a guest.wram field the grammar must refuse: address past 128 KiB, width 5, uppercase hex, no width
for bad in 'guest.wram.20000.2' 'guest.wram.1f44.5' 'guest.wram.1F44.2' 'guest.wram.1f44'; do
  printf 'assert w %s == 1\n' "$bad" > "$W/m3.expect"
  replay "$W/boot/boot-guest.sfc" "$BD/boot.xkqr" "$W/m3.expect" --expect-refusal expect.syntax
  if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.syntax'; then :; else missed "bad-field:$bad" boot.expect-refused; fi
done
caught bad-wram-field boot.expect-refused

# (4) a changed ROM byte is refused by the recording's content hash, per variant
for v in $VARIANTS; do
  cp "$W/$v/boot-guest.sfc" "$W/m4-$v.sfc" || exit 2
  printf '\377' | dd of="$W/m4-$v.sfc" bs=1 seek=100 conv=notrunc 2>/dev/null
  cmp -s "$W/$v/boot-guest.sfc" "$W/m4-$v.sfc" && { echo "FAIL-REASON: boot.control-baseline $v changed-ROM mutation changed nothing"; exit 2; }
  replay "$W/m4-$v.sfc" "$BD/$v.xkqr" "$W/$v-all.expect" --expect-refusal recording.content-hash
  if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: recording.content-hash'; then caught "changed-rom:$v" boot.content; else missed "changed-rom:$v" boot.content; fi
done

echo "FAIL-REASON: boot.replay-control-detected per-variant wrong pixels and changed ROMs, plus a missing semantic assertion and a malformed guest.wram field, were each rejected with their own reason"
exit 1
