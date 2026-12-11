#!/bin/bash
# checks/boot-live.sh - the live-guest evidence row (plans 32-02/32-03; GUEST-01/02/04/05).
# Usage: boot-live.sh                     full owner-local replay + dense video/audio analysis
#        boot-live.sh --control           the full row's negative controls
#        boot-live.sh --offline [--control]   install-free required preflight (Plan 02)
#
# Full mode (owner-local; needs the pinned cc65 prefix, exits 2 with the install command when absent,
# never a skip): builds boot, boot-live and boot-live-control with scripts/build-boot.sh, verifies
# their pins, checks the model-derived live expectation and hand-derived pixels, replays the live
# recording twice through the sanitized installed consumer (every assert ASSERT-OK, no ASSERT-FAIL,
# identical report fields/named pixels/digests), captures video.raw/audio.s16le for the live, base and
# control runs through --output-dir, and runs tools/boot-live-analyze: every live frame's motion,
# colour, consecutive difference and 64-frame period, the live audio's authored thresholds (first non-zero,
# non-zero count, RMS floor, Goertzel fundamental), and silent audio for the base and control runs.
#
# --control mutates one thing at a time; each must be caught with its own reason: the default audio
# contract still refusing the sounding guest (s0.audio-nonsilent, the negative control for the owner-
# authorized --allow-nonsilent-audio opt-in), the live expectation on the static/muted control ROM
# (ASSERT-FAIL of the shadow), a reduced-end recording (ASSERT-FAIL video-frames), a perturbed measured
# LIVE_GUEST_ORIGIN (live.video-motion), a truncated video.raw (live.video-size), a truncated audio.s16le
# (live.audio-size), one flipped byte of the silent audio (live.audio-silent) and a removed authored audio
# threshold (live.audio-missing). The control ends with live.control-detected (exit 1); a missed mutation
# is live.control-missed (exit 2).
#
# --offline (Plan 02, required lane, no cc65): the committed live expectation and pixel file equal the
# model's derivation, the two live ROM pins are well-formed, the live recording binds to its pin, the
# three base ROM pins are unmodified in the working tree and the index, and the boot-assets blob
# regenerates byte-identically to its ledger row. --offline --control mutates one live expectation and
# requires live.expected-stale.
# Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
BD="$ROOT/fixtures/boot"

OFFLINE=0 CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --offline) OFFLINE=1; shift ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: boot-live.sh [--offline] [--control]" >&2; exit 2 ;;
  esac
done

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-boot-live.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

# ============================ install-free preflight (Plan 02) ============================
if [ "$OFFLINE" = 1 ]; then
  if [ "$CONTROL" = 1 ]; then
    rm -rf "$T/mut"; mkdir -p "$T/mut" && cp "$BD"/* "$T/mut/" || exit 2
    # mutate only the live frame-count expectation; the model derivation still says 121
    sed 's/video\.frames == 121/video.frames == 120/' "$BD/expected-boot-live.expect" \
      > "$T/mut/expected-boot-live.expect" || exit 2
    BOOT_DIR="$T/mut" /bin/bash "$ROOT/scripts/boot-expected.sh" --check boot-live > "$T/ctl.out" 2>&1
    if grep -q '^FAIL-REASON: boot.expected-stale' "$T/ctl.out"; then
      echo "FAIL-REASON: live.expected-stale the mutated live expectation was rejected"
      exit 1
    fi
    echo "FAIL-REASON: live.control-missed the mutated live expectation was not rejected"
    exit 2
  fi

  bad=0
  # (1) the model-derived live expectation, its hand-derived pixel file and the recording binding
  /bin/bash "$ROOT/scripts/boot-expected.sh" --check boot-live || bad=1

  # (2) the two live ROM pins: 81-byte '<64-hex>  boot-guest.sfc' lines
  for pin in rom-live.sha256 rom-live-control.sha256; do
    f="$BD/$pin"
    if [ ! -f "$f" ]; then
      echo "FAIL-REASON: live.pin-missing $pin is missing" >&2
      bad=1
      continue
    fi
    n=$(wc -c < "$f" | tr -d '[:space:]')
    if [ "$n" != 81 ] || ! grep -Eq '^[0-9a-f]{64}  boot-guest\.sfc$' "$f"; then
      echo "FAIL-REASON: live.pin-malformed $pin is not an 81-byte '<64-hex>  boot-guest.sfc' pin" >&2
      bad=1
    fi
  done

  # (3) the three base pins are unchanged in the working tree and the index
  for pin in fixtures/boot/rom.sha256 fixtures/boot/rom-tile16.sha256 fixtures/boot/rom-mosaic.sha256; do
    if ! git diff --quiet -- "$pin" || ! git diff --cached --quiet -- "$pin"; then
      echo "FAIL-REASON: live.base-pin-changed $pin differs from HEAD" >&2
      bad=1
    fi
  done

  # (4) the shared boot-assets blob regenerates byte-identically to its ledger row
  ledger_sha=$(awk -F'\t' '$1 == "boot-assets" { print $4 }' fixtures/LEDGER.tsv)
  if [ -z "$ledger_sha" ]; then
    echo "FAIL-REASON: live.ledger-row the boot-assets row is missing from fixtures/LEDGER.tsv" >&2
    bad=1
  fi
  mkdir -p "$T/a" "$T/b" || exit 2
  /bin/bash "$ROOT/scripts/gen-boot-assets.sh" "$T/a/boot-assets.bin" >/dev/null 2>&1 \
    || { echo "FAIL-REASON: live.assets-gen the boot-assets generator failed" >&2; bad=1; }
  /bin/bash "$ROOT/scripts/gen-boot-assets.sh" "$T/b/boot-assets.bin" >/dev/null 2>&1 \
    || { echo "FAIL-REASON: live.assets-gen the boot-assets generator failed" >&2; bad=1; }
  if [ -f "$T/a/boot-assets.bin" ] && [ -f "$T/b/boot-assets.bin" ]; then
    cmp -s "$T/a/boot-assets.bin" "$T/b/boot-assets.bin" \
      || { echo "FAIL-REASON: live.assets-nonrepro two boot-assets builds differ" >&2; bad=1; }
    got=$(shasum -a 256 "$T/a/boot-assets.bin" | cut -d' ' -f1)
    [ "$got" = "$ledger_sha" ] \
      || { echo "FAIL-REASON: live.assets-hash boot-assets sha256 $got differs from the ledger $ledger_sha" >&2; bad=1; }
  fi
  # (5) the separate 9-byte BRR block regenerates byte-identically and is never appended to boot-assets.bin
  if [ -f "$T/a/boot-brr.bin" ] && [ -f "$T/b/boot-brr.bin" ]; then
    cmp -s "$T/a/boot-brr.bin" "$T/b/boot-brr.bin" \
      || { echo "FAIL-REASON: live.brr-nonrepro two boot-brr.bin builds differ" >&2; bad=1; }
    [ "$(wc -c < "$T/a/boot-brr.bin" | tr -d '[:space:]')" = 9 ] \
      || { echo "FAIL-REASON: live.brr-size boot-brr.bin is not 9 bytes" >&2; bad=1; }
  else
    echo "FAIL-REASON: live.brr-missing the generator wrote no boot-brr.bin" >&2
    bad=1
  fi

  [ "$bad" = 0 ] || exit 1
  echo "boot-live --offline: live expectation, live pins, base pins and boot-assets blob verified with no cc65"
  exit 0
fi

# ============================ full owner-local row (Plan 03) ============================
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/boot-live"
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
TOOL="$W/boot-live-analyze"
CC=${CC:-clang}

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

# Compile the analysis tool with strict warnings. macOS links libSystem (cos/sqrt) without -lm; a
# platform that needs libm is retried once with -lm, so the check is not macOS-only by accident.
if ! "$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TOOL" tools/boot-live-analyze.c 2>"$W/tool-build.err"; then
  "$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$TOOL" tools/boot-live-analyze.c -lm \
    >>"$W/tool-build.err" 2>&1 \
    || { cat "$W/tool-build.err"; echo "FAIL-REASON: live.tool-build the analysis tool did not compile"; exit 1; }
fi
"$TOOL" selftest > "$W/selftest.out" 2>&1 \
  || { cat "$W/selftest.out"; echo "FAIL-REASON: live.tool-selftest the analysis tool selftest failed"; exit 1; }
echo "BOOT-LIVE analysis tool: $(tail -n 1 "$W/selftest.out")"

# pin_for VARIANT: the committed ROM-pin filename.
pin_for() {
  case "$1" in
    boot) echo rom.sha256 ;;
    boot-live) echo rom-live.sha256 ;;
    boot-live-control) echo rom-live-control.sha256 ;;
    *) echo "rom-$1.sha256" ;;
  esac
}

build_variant() {
  local v=$1 pin rom want got
  /bin/bash "$ROOT/scripts/build-boot.sh" --out "$W/$v" --variant "$v" >"$W/$v-build.log" 2>&1 \
    || { cat "$W/$v-build.log"; echo "FAIL-REASON: live.build $v did not build"; return 1; }
  rom="$W/$v/boot-guest.sfc"
  pin="$BD/$(pin_for "$v")"
  want=$(cut -d' ' -f1 "$pin")
  got=$(shasum -a 256 "$rom" | cut -d' ' -f1)
  [ "$want" = "$got" ] || { echo "FAIL-REASON: live.rom-hash $v built $got, pinned $want"; return 1; }
  return 0
}

# replay CONTENT RECORDING EXPECT [EXTRA...] : prints the run; sets OUT and RC.
replay() {
  local content=$1 rec=$2 exp=$3
  shift 3
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$content" --recording "$rec" \
    --profile s0-ntsc-lorom --expect "$exp" "$@" 2>&1)
  RC=$?
}

# live_core: build the three variants, check the live expectation, prove the default audio contract still
# refuses the sounding guest, then replay the live recording twice with the owner-authorized opt-in and
# prove every assertion holds and a second run reproduces the report fields, named pixels and digests.
live_core() {
  local v n ok catf first_report first_asserts first_digest
  for v in boot boot-live boot-live-control; do build_variant "$v" || return 1; done
  /bin/bash "$ROOT/scripts/boot-expected.sh" --check boot-live || return 1
  catf="$W/live-all.expect"
  cat "$BD/expected-boot-live.expect" "$BD/expected-boot-live-pixels.expect" > "$catf" || return 1
  # Negative control for the opt-in: the default is still strict, so the deliberately sounding live guest
  # is refused with s0.audio-nonsilent. The flag below is the only relaxation, and it skips only that check.
  replay "$W/boot-live/boot-guest.sfc" "$BD/boot-live.xkqr" "$catf"
  if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: s0.audio-nonsilent'; then
    echo "BOOT-LIVE strict default refuses the sounding guest: s0.audio-nonsilent"
  else
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: live.audio-default-not-strict the sounding guest was not refused with s0.audio-nonsilent (exit $RC)"
    return 1
  fi
  replay "$W/boot-live/boot-guest.sfc" "$BD/boot-live.xkqr" "$catf" --allow-nonsilent-audio
  n=$(grep -c '^assert ' "$catf"); ok=$(printf '%s\n' "$OUT" | grep -c '^ASSERT-OK ')
  if [ "$RC" != 0 ] || [ "$ok" != "$n" ] || printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL'; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: live.report-wrong the live recording: $ok of $n assertions held (exit $RC)"; return 1
  fi
  echo "BOOT-LIVE live report and pixels $ok/$n assertions held"
  first_report=$(printf '%s\n' "$OUT" | grep -E '^(guest\.report\.|progress\.|video\.frames=)')
  first_asserts=$(printf '%s\n' "$OUT" | grep '^ASSERT-OK ')
  first_digest=$(printf '%s\n' "$OUT" | grep '^digest\.')
  [ -n "$first_digest" ] || { echo "FAIL-REASON: live.digest-unstable the first live run emitted no digest lines"; return 1; }
  replay "$W/boot-live/boot-guest.sfc" "$BD/boot-live.xkqr" "$catf" --allow-nonsilent-audio
  if [ "$RC" != 0 ]; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: live.idempotency a second live run exited $RC"; return 1
  fi
  [ "$(printf '%s\n' "$OUT" | grep -E '^(guest\.report\.|progress\.|video\.frames=)')" = "$first_report" ] \
    || { echo "FAIL-REASON: live.idempotency a second live run changed a report field"; return 1; }
  [ "$(printf '%s\n' "$OUT" | grep '^ASSERT-OK ')" = "$first_asserts" ] \
    || { echo "FAIL-REASON: live.idempotency a second live run changed an assertion or named pixel"; return 1; }
  [ "$(printf '%s\n' "$OUT" | grep '^digest\.')" = "$first_digest" ] \
    || { echo "FAIL-REASON: live.digest-unstable a second live run changed a digest"; return 1; }
  echo "BOOT-LIVE second live run reproduces the report fields and named pixels; digests equal (repeatability observation only)"
  return 0
}

# capture VARIANT RECORDING EXPECT [EXTRA...]: run the sanitized consumer with --output-dir and require it
# passes. An S0 recording always needs a passing --expect, so the live expectation, the committed base pair
# and a minimal control expectation are supplied; a failing expectation would abort the output directory.
# The live capture passes --allow-nonsilent-audio (owner option A); the silent base and control do not.
capture() {
  local v=$1 rec=$2 exp=$3 out="$W/out-$1"
  shift 3
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$W/$v/boot-guest.sfc" --recording "$rec" \
    --profile s0-ntsc-lorom --expect "$exp" --profile-record profiles/s0-ntsc-lorom.profile \
    --output-dir "$out" "$@" 2>&1)
  RC=$?
  if [ "$RC" != 0 ]; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: live.capture the $v --output-dir run exited $RC"; return 1
  fi
  for f in video.raw audio.s16le; do
    [ -f "$out/$f" ] || { echo "FAIL-REASON: live.capture the $v run wrote no $f"; return 1; }
  done
  return 0
}

# analyze: the dense per-frame video rules on the live capture, the authored LIVE_AUDIO_* tone assertion on
# the live capture, and the silence rules on the base and control captures.
analyze() {
  local trace frames
  trace=$(/bin/bash "$ROOT/scripts/boot-expected.sh" --trace boot-live) || return 1
  frames=$(printf '%s\n' "$trace" | sed -n 's/^frames=//p')
  [ -n "$frames" ] || { echo "FAIL-REASON: live.frame-model the model did not report frames for boot-live"; return 1; }
  OUT=$("$TOOL" video "$BD/consts.inc" "$BD/inputs.spec" "$W/out-boot-live/video.raw" --frames "$frames" 2>&1)
  RC=$?
  if [ "$RC" != 0 ]; then
    printf '%s\n' "$OUT"
    echo "FAIL-REASON: live.video-analysis the live video.raw failed the dense per-frame rules"; return 1
  fi
  echo "BOOT-LIVE $OUT"
  # the live capture must carry the authored tone: sample count, non-zero count, RMS floor and Goertzel.
  # Require the positive result, not merely exit 0: a missing authored threshold is a refusal
  # (live.audio-missing), never a deferred pass, so skipped evidence stays visible.
  OUT=$("$TOOL" audio "$BD/consts.inc" "$W/out-boot-live/audio.s16le" --mode assert 2>&1)
  RC=$?
  case "$OUT" in
    audio.assert=ok*) ;;
    *)
      printf '%s\n' "$OUT"
      echo "FAIL-REASON: live.audio-assert the live capture did not run the authored LIVE_AUDIO_* thresholds (exit $RC)"
      return 1 ;;
  esac
  echo "BOOT-LIVE live audio: $OUT"
  for v in boot boot-live-control; do
    OUT=$("$TOOL" audio "$BD/consts.inc" "$W/out-$v/audio.s16le" --mode silent 2>&1)
    RC=$?
    if [ "$RC" != 0 ]; then
      printf '%s\n' "$OUT"
      echo "FAIL-REASON: live.audio-silent the $v capture is not silent"; return 1
    fi
    echo "BOOT-LIVE $v audio silent: $OUT"
  done
  return 0
}

# The control output run needs a passing expectation that does not claim live behaviour: the shared
# report fields and the frame count only. The control's own static/muted state is asserted by
# checks/boot-cases.sh; this file exists only so the S0 consumer publishes video.raw/audio.s16le.
write_control_expect() {
  cat > "$W/control.expect" <<'EOF'
# Minimal passing expectation for the boot-live-control --output-dir capture (plan 32-03).
# The control ROM keeps the base report and the 121-frame loop; its live assertions are proved to FAIL
# by this script's --control and its static/muted state by checks/boot-cases.sh.
assert report-version guest.report.version == 1
assert report-verdict guest.report.verdict == 0x600d
assert video-frames video.frames == 121
EOF
}

full_row() {
  live_core || return 1
  write_control_expect || return 1
  cat "$BD/expected-boot.expect" "$BD/expected-boot-pixels.expect" > "$W/base-all.expect" || return 1
  capture boot-live "$BD/boot-live.xkqr" "$W/live-all.expect" --allow-nonsilent-audio || return 1
  capture boot "$BD/boot.xkqr" "$W/base-all.expect" || return 1
  capture boot-live-control "$BD/boot-live-control.xkqr" "$W/control.expect" || return 1
  analyze || return 1
  echo "boot-live: the live guest replays through the integrated core with model-derived report/shadow and hand-derived pixels, is idempotent, every published frame satisfies the motion, colour, difference and 64-frame period rules, the live audio carries the authored tone under the owner-authorized opt-in, and the base and control captures are silent. Model-level evidence only; no hardware, accuracy or compatibility claim"
  return 0
}

if [ "$CONTROL" = 0 ]; then
  full_row || exit 1
  exit 0
fi

# ============================ full-row controls ============================
# Baseline: the unmutated row must pass before any mutation can be attributed.
full_row > "$W/full.out" 2>&1 \
  || { cat "$W/full.out"; echo "FAIL-REASON: live.control-baseline the unmutated full row does not pass"; exit 2; }
caught() { echo "BOOT-LIVE-CONTROL $1 ok reason=$2"; }
missed() { printf '%s\n' "$OUT"; echo "FAIL-REASON: live.control-missed $1 was not detected as $2"; exit 2; }

# (0) the default audio contract must still refuse the sounding guest; the opt-in flag is opt-in only
replay "$W/boot-live/boot-guest.sfc" "$BD/boot-live.xkqr" "$W/live-all.expect"
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: s0.audio-nonsilent'; then
  caught default-audio-strict s0.audio-nonsilent
else
  missed default-audio-strict s0.audio-nonsilent
fi

# (1) the live expectation must fail on the static/muted control ROM (its shadow never advances)
replay "$W/boot-live-control/boot-guest.sfc" "$BD/boot-live-control.xkqr" "$W/live-all.expect"
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL live-frame' \
   && printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL live-'; then
  caught control-rom live.shadow-static
else
  missed control-rom live.shadow-static
fi

# (2) a changed-input recording (one fewer frame) must fail the frame count
end=$(/bin/bash "$ROOT/scripts/boot-expected.sh" --end boot-live) || exit 2
short_end=$((end - 357368))
sed "s/^end=[0-9][0-9]*\$/end=$short_end/" "$BD/boot-live.xkqr" > "$W/short.xkqr" || exit 2
cmp -s "$BD/boot-live.xkqr" "$W/short.xkqr" \
  && { echo "FAIL-REASON: live.control-baseline reduced-end mutation changed nothing"; exit 2; }
replay "$W/boot-live/boot-guest.sfc" "$W/short.xkqr" "$W/live-all.expect" --allow-nonsilent-audio
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL video-frames'; then
  caught reduced-end-recording live.frame-count
else
  missed reduced-end-recording live.frame-count
fi

# (3) a perturbed measured guest->video offset must fail the per-frame video mapping. LIVE_GUEST_ORIGIN
# is the quantity that maps a 0-based video index to the guest frame it publishes (LIVE_FIRST_VIDEO_FRAME
# only chooses the first analysed index), so raising it by one shifts every expected frame.
frames=$(/bin/bash "$ROOT/scripts/boot-expected.sh" --trace boot-live | sed -n 's/^frames=//p')
[ -n "$frames" ] || { echo "FAIL-REASON: live.frame-model the model did not report frames"; exit 2; }
rm -rf "$T/pert"; mkdir -p "$T/pert" || exit 2
cp "$BD/consts.inc" "$BD/inputs.spec" "$T/pert/" || exit 2
origin=$(sed -n 's/^LIVE_GUEST_ORIGIN = \([0-9][0-9]*\)$/\1/p' "$BD/consts.inc")
[ -n "$origin" ] || { echo "FAIL-REASON: live.frame-model LIVE_GUEST_ORIGIN is missing from consts.inc"; exit 2; }
sed "s/^LIVE_GUEST_ORIGIN = [0-9][0-9]*\$/LIVE_GUEST_ORIGIN = $((origin + 1))/" \
  "$BD/consts.inc" > "$T/pert/consts.inc" || exit 2
cmp -s "$BD/consts.inc" "$T/pert/consts.inc" \
  && { echo "FAIL-REASON: live.control-baseline perturbed-origin mutation changed nothing"; exit 2; }
OUT=$("$TOOL" video "$T/pert/consts.inc" "$T/pert/inputs.spec" "$W/out-boot-live/video.raw" --frames "$frames" 2>&1)
RC=$?
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -Eq '^FAIL-REASON: live\.video-(motion|colour)'; then
  caught perturbed-offset live.video-motion
else
  missed perturbed-offset live.video-motion
fi

# (4) a truncated video.raw must be refused before indexing
vsize=$(wc -c < "$W/out-boot-live/video.raw" | tr -d '[:space:]')
head -c $((vsize - 1)) "$W/out-boot-live/video.raw" > "$W/short-video.raw" || exit 2
OUT=$("$TOOL" video "$BD/consts.inc" "$BD/inputs.spec" "$W/short-video.raw" --frames "$frames" 2>&1)
RC=$?
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: live.video-size'; then
  caught truncated-video live.video-size
else
  missed truncated-video live.video-size
fi

# (5) a truncated audio.s16le (not a whole number of 4-byte samples) must be refused before indexing
asize=$(wc -c < "$W/out-boot/audio.s16le" | tr -d '[:space:]')
head -c $((asize - 3)) "$W/out-boot/audio.s16le" > "$W/short-audio.s16le" || exit 2
OUT=$("$TOOL" audio "$BD/consts.inc" "$W/short-audio.s16le" --mode silent 2>&1)
RC=$?
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: live.audio-size'; then
  caught truncated-audio live.audio-size
else
  missed truncated-audio live.audio-size
fi

# (6) one flipped byte of the silent base audio must be refused as non-silence
cp "$W/out-boot/audio.s16le" "$W/flipped-audio.s16le" || exit 2
printf '\001' | dd of="$W/flipped-audio.s16le" bs=1 seek=100 conv=notrunc 2>/dev/null
cmp -s "$W/out-boot/audio.s16le" "$W/flipped-audio.s16le" \
  && { echo "FAIL-REASON: live.control-baseline flipped-audio mutation changed nothing"; exit 2; }
OUT=$("$TOOL" audio "$BD/consts.inc" "$W/flipped-audio.s16le" --mode silent 2>&1)
RC=$?
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: live.audio-silent'; then
  caught flipped-audio live.audio-silent
else
  missed flipped-audio live.audio-silent
fi

# (7) a missing authored audio threshold must be refused (live.audio-missing), never a deferred pass
rm -rf "$T/miss"; mkdir -p "$T/miss" || exit 2
sed '/^LIVE_AUDIO_RMS_FLOOR[[:space:]]*=/d' "$BD/consts.inc" > "$T/miss/consts.inc" || exit 2
cmp -s "$BD/consts.inc" "$T/miss/consts.inc" \
  && { echo "FAIL-REASON: live.control-baseline missing-threshold mutation changed nothing"; exit 2; }
OUT=$("$TOOL" audio "$T/miss/consts.inc" "$W/out-boot-live/audio.s16le" --mode assert 2>&1)
RC=$?
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -q '^FAIL-REASON: live.audio-missing'; then
  caught missing-threshold live.audio-missing
else
  missed missing-threshold live.audio-missing
fi

echo "FAIL-REASON: live.control-detected the strict default audio refusal, the static control ROM, a reduced-end recording, a perturbed measured origin, truncated/mutated video and audio, and a missing authored audio threshold were each rejected with their own reason"
exit 1
