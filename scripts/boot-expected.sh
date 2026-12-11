#!/bin/bash
# scripts/boot-expected.sh - derive (or verify) the committed expected values of the boot-envelope guest.
# Usage: boot-expected.sh --write [VARIANT] | --check | --check-recording VARIANT | --selftest |
#        --end [VARIANT] | --trace [VARIANT]
# The values come only from tools/boot-model.c (the authored constants, recording parameters and palette)
# applied to fixtures/boot/{consts.inc,inputs.spec,assets.spec}. No emulator, ROM or cc65 is involved, so
# this runs anywhere the C17 compiler does. --check fails (exit 1, FAIL-REASON: boot.expected-stale) when a
# committed fixtures/boot/expected-boot.expect differs from what the model derives now; it also enforces the
# hand-derived expected-boot-pixels.expect shape and the concatenation limits (boot.pixels-malformed,
# boot.expect-too-large), and verifies that the committed fixtures/boot/boot.xkqr header binds to the
# fixtures/boot/rom.sha256 pin, the 32768-byte ROM, the canonical seed/profile/time_unit and the model end
# (FAIL-REASON: boot.recording-binding).
# --trace prints the model's hand-checkable trace for a variant; --selftest checks hand-derived probes over it.
# BOOT_DIR is a test seam for the controls (default fixtures/boot).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
BD=${BOOT_DIR:-$ROOT/fixtures/boot}
CC=${CC:-clang}
VARIANT=boot
VARIANTS="boot boot-tile16 boot-mosaic"

# pin_for VARIANT: the committed ROM-pin filename of a variant (base rom.sha256, others rom-<short>.sha256)
pin_for() {
  case "$1" in
    boot) echo rom.sha256 ;;
    boot-tile16) echo rom-tile16.sha256 ;;
    boot-mosaic) echo rom-mosaic.sha256 ;;
    boot-live) echo rom-live.sha256 ;;
    boot-live-control) echo rom-live-control.sha256 ;;
    *) echo "rom-$1.sha256" ;;
  esac
}

command -v "$CC" >/dev/null 2>&1 || { echo "boot-expected: C17 compiler is unavailable: $CC" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-boot-expected.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$T/model" "$ROOT/tools/boot-model.c" || exit 2
model() { "$T/model" "$BD/consts.inc" "$BD/inputs.spec" "$BD/assets.spec" "$@"; }

# check_limits FILE: enforce the consumer/expect.h limits (64 asserts, 16384 bytes, 256 chars/line).
check_limits() {
  local f=$1 n bytes long bad=0
  n=$(grep -c '^assert ' "$f")
  bytes=$(wc -c < "$f" | tr -d ' ')
  long=$(awk 'length > 256' "$f" | wc -l | tr -d ' ')
  [ "$n" -le 64 ] || { echo "FAIL-REASON: boot.expect-too-large $f has $n asserts, above the 64 limit" >&2; bad=1; }
  [ "$bytes" -le 16384 ] || { echo "FAIL-REASON: boot.expect-too-large $f is $bytes bytes, above 16384" >&2; bad=1; }
  [ "$long" = 0 ] || { echo "FAIL-REASON: boot.expect-too-large $f has $long lines above 256 characters" >&2; bad=1; }
  return "$bad"
}

# check_pixels VARIANT: the hand-derived pixel file has the exact consumer/expect.h pixel grammar (every
# non-comment line is `assert NAME video.fN.px(X,Y) == 0xhhhh`, lowercase hex only), with unique names and
# unique frame/pixel pairs; and the expected-<variant>.expect + pixel-file concatenation stays within the
# replay limits (64 asserts, 16384 bytes, 256 characters per line). Returns 1 and prints a FAIL-REASON on
# any violation.
check_pixels() {
  local v=$1 pf="$BD/expected-$1-pixels.expect" catf="$T/$1.cat" bad=0 n bytes long sc pc
  if [ ! -f "$pf" ]; then
    echo "FAIL-REASON: boot.pixels-missing expected-$v-pixels.expect is missing" >&2
    return 1
  fi
  if ! awk '
    /^#/ || /^$/ { next }
    /^assert [A-Za-z0-9_-]+ video\.f[0-9]+\.px\([0-9]+,[0-9]+\) == 0x[0-9a-f][0-9a-f][0-9a-f][0-9a-f]$/ {
      if (seen_n[$2]++) { print "duplicate name " $2; bad = 1 }
      if (seen_p[$3]++) { print "duplicate pixel " $3; bad = 1 }
      next }
    { print "bad line " NR ": " $0; bad = 1 }
    END { exit bad }' "$pf" >&2; then
    echo "FAIL-REASON: boot.pixels-malformed expected-$v-pixels.expect" >&2
    bad=1
  fi
  cat "$BD/expected-$v.expect" "$pf" > "$catf" || return 1
  sc=$(grep -c '^assert ' "$BD/expected-$v.expect")
  pc=$(grep -c '^assert ' "$pf")
  n=$(grep -c '^assert ' "$catf")
  bytes=$(wc -c < "$catf" | tr -d ' ')
  long=$(awk 'length > 256' "$catf" | wc -l | tr -d ' ')
  [ "$n" -le 64 ] || { echo "FAIL-REASON: boot.expect-too-large $v concatenation has $n asserts, above the 64 limit" >&2; bad=1; }
  [ "$bytes" -le 16384 ] || { echo "FAIL-REASON: boot.expect-too-large $v concatenation is $bytes bytes, above 16384" >&2; bad=1; }
  [ "$long" = 0 ] || { echo "FAIL-REASON: boot.expect-too-large $v concatenation has $long lines above 256 characters" >&2; bad=1; }
  [ "$bad" = 0 ] && echo "boot-expected: $v asserts state=$sc pixels=$pc total=$n (limit 64)"
  return "$bad"
}

# check_recording VARIANT: the committed recording's header binds to the variant ROM pin, size and model
# end, and its timing parameters are the canonical ones the model's PHASE0/frame arithmetic is transcribed
# for. A seed change would invalidate the frame count, so the seed, profile and time unit are pinned here:
# the scheduled row then rejects a recording the model was not derived for.
check_recording() {
  local v=$1 rec="$BD/$1.xkqr" pin="$BD/$(pin_for "$1")" want end bad=0 line
  if [ ! -f "$rec" ]; then echo "FAIL-REASON: boot.recording-binding $v.xkqr is missing" >&2; return 1; fi
  if [ ! -f "$pin" ]; then echo "FAIL-REASON: boot.recording-binding $(pin_for "$v") is missing" >&2; return 1; fi
  want=$(cut -d' ' -f1 "$pin")
  end=$(model "$v" end) || return 1
  line=$(sed -n '1p' "$rec")
  [ "$line" = "XKQR 1" ] || { echo "FAIL-REASON: boot.recording-binding $v line 1 is not 'XKQR 1'" >&2; bad=1; }
  grep -Fxq "content_sha256=$want" "$rec" || { echo "FAIL-REASON: boot.recording-binding $v content_sha256 does not name the ROM pin" >&2; bad=1; }
  grep -Fxq "content_size=32768" "$rec" || { echo "FAIL-REASON: boot.recording-binding $v content_size is not 32768" >&2; bad=1; }
  grep -Fxq "seed=0123456789abcdef" "$rec" || { echo "FAIL-REASON: boot.recording-binding $v seed is not the canonical 0123456789abcdef" >&2; bad=1; }
  grep -Fxq "profile=s0-ntsc-lorom" "$rec" || { echo "FAIL-REASON: boot.recording-binding $v profile is not s0-ntsc-lorom" >&2; bad=1; }
  grep -Fxq "time_unit=master-clock" "$rec" || { echo "FAIL-REASON: boot.recording-binding $v time_unit is not master-clock" >&2; bad=1; }
  grep -Fxq "end=$end" "$rec" || { echo "FAIL-REASON: boot.recording-binding $v end is not the model end $end" >&2; bad=1; }
  return "$bad"
}

# check_variant VARIANT: the committed expected-<variant>.expect equals the model's derivation, and the
# limits, pixel grammar and recording binding hold for that variant.
check_variant() {
  local v=$1 bad=0
  model "$v" expect > "$T/$v.expect" || exit 1
  if ! cmp -s "$T/$v.expect" "$BD/expected-$v.expect"; then
    echo "FAIL-REASON: boot.expected-stale expected-$v.expect differs from the model's derivation" >&2
    bad=1
  fi
  check_limits "$BD/expected-$v.expect" || bad=1
  check_pixels "$v" || bad=1
  check_recording "$v" || bad=1
  return "$bad"
}

# selftest: hand-derived probes (23-03 Task 2), written from docs/apu/ipl-clean-room.md and consts.inc before
# the model's trace was trusted. They pin the documented signature $AA/$BB, the $CC first command, the 18-byte
# payload and its execute command 19, the four ack immediates, the pass verdict and the 7-frame/6-last-frame
# timing model, plus the wrong-handshake (bit 0) and wrong-upload (bit 2) variant verdicts and failure bits.
# A differing line prints FAIL-REASON: boot.selftest-mismatch naming the probe.
selftest() {
  local bad=0
  want() { # VARIANT LINE
    if ! model "$1" trace | grep -Fxq -- "$2"; then
      echo "FAIL-REASON: boot.selftest-mismatch $1: $2" >&2
      bad=1
    fi
  }
  want boot "variant=boot"
  want boot "signature=bbaa"          # SIG1<<8 | SIG0 = $BBAA
  want boot "command=cc"              # CMD_FIRST = $CC
  want boot "index_count=18"          # SPC_PAYLOAD_LEN
  want boot "payload_len=18"          # the model input; the base guest writes EXT_INDEX = 18
  want boot "exec_command=19"         # SPC_EXEC_CMD = last index + 2 = 18 + 1
  want boot "ack=5aa5c33c"            # the four MOV A,#imm immediates of the payload
  want boot "verdict=600d"            # VERDICT_PASS
  want boot "failure_bits=0000"
  want boot "frames=7"                # 1 + (end - 98801) / 357368 at end=2371177
  want boot "last_frame=6"            # frames - 1
  want boot-wrong-handshake "verdict=dead"
  want boot-wrong-handshake "failure_bits=0001"   # FAIL_SIG
  want boot-wrong-upload "verdict=dead"
  want boot-wrong-upload "failure_bits=0004"      # FAIL_INDEX
  # Plan 02/04 live probes: hand-derived from the measured mapping. frames 121, last video frame 120, and the
  # shadow at snes_frame_id N is N - LIVE_GUEST_ORIGIN (1), so the last sampled guest frame (N = 121) is 120;
  # x = (120 & 63) * 4 = 224; phase = 120 >> 4 = 7. Plan 04 adds the 137-byte DSP driver (execute command 138)
  # and its shadow values: FLG $20, DIR $02, MVOL $40, pitch 901, note 69, one key-on and no key-off.
  want boot-live "variant=boot-live"
  want boot-live "verdict=600d"
  want boot-live "failure_bits=0000"
  want boot-live "payload_len=137"    # the 137-byte DSP driver (the live guest no longer echoes EXT_INDEX)
  want boot-live "exec_command=138"
  want boot-live "frames=121"
  want boot-live "last_frame=120"
  want boot-live "live_last_guest=120"
  want boot-live "live_shadow_x=224"
  want boot-live "live_shadow_y=63"
  want boot-live "live_shadow_phase=7"
  want boot-live "live_shadow_flg=20"
  want boot-live "live_shadow_dir=02"
  want boot-live "live_shadow_mvol=40"
  want boot-live "live_shadow_pitch=901"
  want boot-live "live_shadow_note=69"
  want boot-live "live_shadow_kon=1"
  want boot-live "live_shadow_koff=0"
  [ "$bad" = 0 ] || exit 1
}

case "${1:-}" in
  --write)
    [ $# -le 2 ] || exit 2
    if [ $# -eq 2 ]; then
      VARIANT=$2
      model "$VARIANT" expect > "$BD/expected-$VARIANT.expect" || exit 1
      check_limits "$BD/expected-$VARIANT.expect" || exit 1
    else
      for v in $VARIANTS; do
        model "$v" expect > "$BD/expected-$v.expect" || exit 1
        check_limits "$BD/expected-$v.expect" || exit 1
      done
    fi ;;
  --check)
    bad=0
    if [ $# -eq 2 ]; then
      check_variant "$2" || bad=1
    else
      for v in $VARIANTS; do check_variant "$v" || bad=1; done
    fi
    [ "$bad" = 0 ] || exit 1 ;;
  --check-recording)
    # the recording half of --check, for a variant with no committed expected-<v>.expect (the muted
    # boot-live-control): bind the COMMITTED recording's content hash, size, seed, profile, time unit
    # and end to the pin and the model without requiring an expectation file.
    [ $# -eq 2 ] || exit 2
    check_recording "$2" || exit 1 ;;
  --selftest)
    selftest ;;
  --trace)
    [ $# -le 2 ] || exit 2
    [ $# -eq 2 ] && VARIANT=$2
    model "$VARIANT" trace || exit 1 ;;
  --end)
    [ $# -le 2 ] || exit 2
    [ $# -eq 2 ] && VARIANT=$2
    model "$VARIANT" end || exit 1 ;;
  *) echo "usage: boot-expected.sh --write [VARIANT]|--check [VARIANT]|--check-recording VARIANT|--selftest|--trace [VARIANT]|--end [VARIANT]" >&2; exit 2 ;;
esac
exit 0
