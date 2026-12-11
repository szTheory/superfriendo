#!/bin/bash
# checks/prism-replay.sh - the original "Prism Pad" scenario replays through the integrated core with SEMANTIC
# assertions (PPU-04, rung L4: "this build, these recordings, N frames").
# Usage: prism-replay.sh [--control]
# Lane: owner-local (the ROM is generated-build-only: it needs the pinned cc65 prefix from
# scripts/cc65-toolchain.sh --install; absent -> exit 2 with the install command, never a skip).
# Runs, through the sanitized installed consumer (superfriendo-replay, built once per tree state by consumer_ensure in
# scripts/lib/consumer-stamp.sh and shared with checks/scenario-replay.sh):
#   short.xkqr with expected-short.expect (model-derived WRAM state block);
#   wm.xkqr, hd.xkqr, m7.xkqr, each with expected-RUN.expect concatenated with expected-RUN-pixels.expect
#             (model-derived WRAM state plus hand-derived pixel colours); held assertions must equal the number
#             of assert lines of the concatenated file; a second m7 run has three digests equal to the first
#             (repeatability only, never accuracy);
#   a boundary pair: end=REC_MAX_END (100000000) is accepted and runs, end=REC_MAX_END+1 is refused
#             recording.limit; and a 65-assert expectation is refused expect.syntax (limit 64).
# Every expected value comes from tools/prism-model.c or by-hand arithmetic, never from an emulator run.
# --control mutates one thing at a time; each must be caught with its own reason: prism.wram-wrong,
# prism.pixel-wrong (one pixel file each of wm, hd and m7: three runs), prism.input-dropped (the third Start
# event of hd removed, so its HDMA pixels fail), prism.expect-refused (malformed guest.wram fields),
# prism.verdict-guard (an S0 expectation with no semantic assertion), prism.content (a changed ROM byte),
# prism.stamp-stale (a changed consumer source byte forces consumer_ensure to report a rebuild). The control
# ends with prism.replay-control-detected (exit 1). Bash 3.2 compatible.
# Not controlled, by choice (independent verification I1): the held-equals-asserted count guard and the second-m7-run digest
# comparison are defence in depth; a control would need a replay that exits 0 with fewer ASSERT-OK lines than assertions, or a
# non-repeatable replay, and neither can be produced without changing the replay binary.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/prism-replay"
PD="$ROOT/fixtures/prism-pad"
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: prism-replay.sh [--control]" >&2; exit 2 ;;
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
/bin/bash "$ROOT/scripts/build-prism.sh" --out "$W/a" >"$W/build.log" 2>&1 || { cat "$W/build.log"; exit 1; }
ROM="$W/a/prism-pad.sfc"
want=$(cut -d' ' -f1 "$PD/rom.sha256")
got=$(shasum -a 256 "$ROM" | cut -d' ' -f1)
[ "$want" = "$got" ] || { echo "FAIL-REASON: prism.rom-hash built $got, pinned $want"; exit 1; }
/bin/bash "$ROOT/scripts/prism-expected.sh" --check || { echo "FAIL-REASON: prism.expected-stale a committed expected file differs from the model"; exit 1; }

cp "$PD/expected-short.expect" "$W/short-all.expect" || exit 2
for r in wm hd m7; do cat "$PD/expected-$r.expect" "$PD/expected-$r-pixels.expect" > "$W/$r-all.expect" || exit 2; done

# replay CONTENT RECORDING EXPECT [EXTRA...] : prints the run; sets OUT and RC
replay() {
  local content=$1 rec=$2 exp=$3
  shift 3
  OUT=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$content" --recording "$rec" \
    --profile s0-ntsc-lorom --expect "$exp" "$@" 2>&1)
  RC=$?
}
count_asserts() { grep -c '^assert ' "$1"; }

run_full() {  # RUN : replay RUN with its concatenated expectation, all asserts must hold
  local r=$1 n ok tok name
  replay "$ROM" "$W/a/$r.xkqr" "$W/$r-all.expect"
  n=$(count_asserts "$W/$r-all.expect"); ok=$(printf '%s\n' "$OUT" | grep -c '^ASSERT-OK ')
  if [ "$RC" != 0 ] || [ "$ok" != "$n" ] || printf '%s\n' "$OUT" | grep -q '^ASSERT-FAIL'; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    # a failing assertion that is a pixel (named in expected-RUN-pixels.expect) is a pixel mismatch, the token the control uses
    tok=prism.wram-wrong
    if [ -f "$PD/expected-$r-pixels.expect" ]; then
      for name in $(printf '%s\n' "$OUT" | awk '$1 == "ASSERT-FAIL" { print $2 }'); do
        grep -q "^assert $name " "$PD/expected-$r-pixels.expect" && tok=prism.pixel-wrong
      done
    fi
    echo "FAIL-REASON: $tok $r recording: $ok of $n assertions held (exit $RC)"; return 1
  fi
  echo "PRISM-REPLAY $r $ok/$n assertions held"
  return 0
}

core_checks() {
  local r
  for r in short wm hd m7; do run_full "$r" || return 1; done
  FIRST=$(printf '%s\n' "$OUT" | grep '^digest\.')
  replay "$ROM" "$W/a/m7.xkqr" "$W/m7-all.expect"
  if [ "$RC" != 0 ] || [ "$(printf '%s\n' "$OUT" | grep '^digest\.')" != "$FIRST" ] || [ -z "$FIRST" ]; then
    echo "FAIL-REASON: prism.digest-unstable a second m7 run changed a digest"; return 1
  fi
  echo "PRISM-REPLAY digests equal on a second m7 run (repeatability observation only)"
  # boundary: REC_MAX_END accepted and run, REC_MAX_END+1 refused
  sed 's/^end=.*/end=100000000/' "$W/a/short.xkqr" > "$W/end-max.xkqr" || return 2
  printf 'assert magic guest.wram.1f40.2 == 20560\nassert ticks progress.ticks >= 100000000\nassert events progress.events_applied == 0\n' > "$W/end-max.expect"
  replay "$ROM" "$W/end-max.xkqr" "$W/end-max.expect"
  if [ "$RC" != 0 ] || [ "$(printf '%s\n' "$OUT" | grep -c '^ASSERT-OK ')" != 3 ]; then
    printf '%s\n' "$OUT" | grep -E '^(ASSERT-FAIL|assert-detail|FAIL-REASON|REFUSED)'
    echo "FAIL-REASON: prism.boundary end=100000000 was not accepted and run"; return 1
  fi
  sed 's/^end=.*/end=100000001/' "$W/a/short.xkqr" > "$W/end-over.xkqr" || return 2
  replay "$ROM" "$W/end-over.xkqr" "$W/end-max.expect" --expect-refusal recording.limit
  if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: recording.limit'; then
    echo "FAIL-REASON: prism.boundary end=100000001 was not refused recording.limit"; return 1
  fi
  echo "PRISM-REPLAY boundary end=100000000 accepted, end=100000001 refused recording.limit"
  # a 65-assert expectation is refused (EXPECT_MAX_ASSERTS is 64)
  awk 'BEGIN { for (i = 1; i <= 65; i++) printf "assert a%d guest.wram.1f40.2 == 20560\n", i }' > "$W/over64.expect"
  replay "$ROM" "$W/a/short.xkqr" "$W/over64.expect" --expect-refusal expect.syntax
  if [ "$RC" != 0 ] || ! printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.syntax'; then
    echo "FAIL-REASON: prism.boundary a 65-assert expectation was not refused expect.syntax"; return 1
  fi
  echo "PRISM-REPLAY a 65-assert expectation refused expect.syntax"
  return 0
}

if [ "$CONTROL" = 0 ]; then
  core_checks || exit 1
  echo "prism-replay: original scenario Prism Pad (profile s0-ntsc-lorom model, ROM $want) replays four recordings with model-derived WRAM and hand-derived pixel assertions; no hardware, accuracy or compatibility claim"
  exit 0
fi

# ---- controls: each mutation must be caught with its own reason
core_checks >"$W/ctl-base.out" 2>&1 || { cat "$W/ctl-base.out"; echo "FAIL-REASON: prism.control-baseline the unmutated replay does not pass"; exit 2; }
caught() { echo "PRISM-CONTROL $1 ok reason=$2"; }
missed() { printf '%s\n' "$OUT"; echo "FAIL-REASON: prism.control-missed $1 was not detected as $2"; exit 2; }

# (1) a wrong WRAM value (the wm stage word 2 -> 3)
sed 's/^assert wram-stage guest.wram.1f44.2 == 2$/assert wram-stage guest.wram.1f44.2 == 3/' "$W/wm-all.expect" > "$W/m1.expect"
cmp -s "$W/wm-all.expect" "$W/m1.expect" && { echo "FAIL-REASON: prism.control-baseline mutation 1 changed nothing"; exit 2; }
replay "$ROM" "$W/a/wm.xkqr" "$W/m1.expect"
if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -Fqx 'ASSERT-FAIL wram-stage'; then caught wrong-wram prism.wram-wrong; else missed wrong-wram prism.wram-wrong; fi

# (2) a wrong pixel (one colour bit) in each of the wm, hd and m7 pixel files
for r in wm hd m7; do
  name=$(awk '/^assert [A-Za-z0-9_-]+ video\.f/ { print $2; exit }' "$PD/expected-$r-pixels.expect")
  [ -n "$name" ] || { echo "FAIL-REASON: prism.control-baseline no pixel assertion in expected-$r-pixels.expect"; exit 2; }
  cat "$PD/expected-$r.expect" > "$W/m2-$r.expect"
  awk -v n="$name" '
    BEGIN { d = "0123456789abcdef" }
    $1 == "assert" && $2 == n && !done {
      c = substr($0, length($0)); i = index(d, c)
      $0 = substr($0, 1, length($0) - 1) substr(d, (i % 16) + 1, 1); done = 1 }
    { print }' "$PD/expected-$r-pixels.expect" >> "$W/m2-$r.expect"
  cmp -s "$W/$r-all.expect" "$W/m2-$r.expect" && { echo "FAIL-REASON: prism.control-baseline mutation 2 ($r) changed nothing"; exit 2; }
  replay "$ROM" "$W/a/$r.xkqr" "$W/m2-$r.expect"
  if [ "$RC" = 1 ] && printf '%s\n' "$OUT" | grep -Fqx "ASSERT-FAIL $name"; then :; else missed "wrong-pixel:$r" prism.pixel-wrong; fi
done
caught wrong-pixel prism.pixel-wrong

# (3) the third Start event of hd removed: the HDMA stage is never entered, so its pixels must fail
awk '/^at=.* state=0008$/ { s++; if (s == 3) next } { print }' "$W/a/hd.xkqr" > "$W/m3.xkqr"
cmp -s "$W/a/hd.xkqr" "$W/m3.xkqr" && { echo "FAIL-REASON: prism.control-baseline mutation 3 changed nothing"; exit 2; }
replay "$ROM" "$W/m3.xkqr" "$W/hd-all.expect"
hit=0
for name in $(awk '/^assert [A-Za-z0-9_-]+ video\.f/ { print $2 }' "$PD/expected-hd-pixels.expect"); do
  printf '%s\n' "$OUT" | grep -Fqx "ASSERT-FAIL $name" && hit=1
done
if [ "$RC" = 1 ] && [ "$hit" = 1 ]; then caught dropped-input prism.input-dropped; else missed dropped-input prism.input-dropped; fi

# (4) a guest.wram field the grammar must refuse: address past 128 KiB, width 5, uppercase hex, no width
for bad in 'guest.wram.20000.2' 'guest.wram.1f44.5' 'guest.wram.1F44.2' 'guest.wram.1f44'; do
  printf 'assert w %s == 1\n' "$bad" > "$W/m4.expect"
  replay "$ROM" "$W/a/short.xkqr" "$W/m4.expect" --expect-refusal expect.syntax
  if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.syntax'; then :; else missed "bad-field:$bad" prism.expect-refused; fi
done
caught bad-wram-field prism.expect-refused

# (5) an S0 expectation without any semantic guest assertion is still refused
printf 'assert progress-only progress.ticks >= 990000\n' > "$W/m5.expect"
replay "$ROM" "$W/a/short.xkqr" "$W/m5.expect" --expect-refusal expect.guest-verdict
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: expect.guest-verdict'; then caught no-semantic-assertion prism.verdict-guard; else missed no-semantic-assertion prism.verdict-guard; fi

# (6) a changed ROM byte is refused by the recording's content hash
cp "$ROM" "$W/m6.sfc" || exit 2
printf '\377' | dd of="$W/m6.sfc" bs=1 seek=100 conv=notrunc 2>/dev/null
cmp -s "$ROM" "$W/m6.sfc" && { echo "FAIL-REASON: prism.control-baseline mutation 6 changed nothing"; exit 2; }
replay "$W/m6.sfc" "$W/a/short.xkqr" "$PD/expected-short.expect" --expect-refusal recording.content-hash
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -Fqx 'REFUSED: recording.content-hash'; then caught changed-rom prism.content; else missed changed-rom prism.content; fi

# (7) a changed byte in a copy of a consumer source file changes the tree hash, and consumer_ensure then
# reports a rebuild; an unchanged tree reports none. Both polarities are asserted against the real stamp.
[ -f "$CHECK_OUT/consumer-build/.stamp" ] || { echo "FAIL-REASON: prism.control-baseline the consumer stamp is missing"; exit 2; }
SRCF=$(ls consumer/*.c | head -n 1)
rm -rf "$W/tree"; mkdir -p "$W/tree/scripts" "$W/tree/consumer" || exit 2
cp "$ROOT/scripts/tree-hash.sh" "$W/tree/scripts/" && cp "$SRCF" "$W/tree/$SRCF" || exit 2
( cd "$W/tree" && git init -q . ) || { echo "ENV: git init failed in a temp dir" >&2; exit 2; }
h0=$(/bin/bash "$W/tree/scripts/tree-hash.sh" | cut -d' ' -f1) || exit 2
printf '/* changed */\n' >> "$W/tree/$SRCF"
h1=$(/bin/bash "$W/tree/scripts/tree-hash.sh" | cut -d' ' -f1) || exit 2
[ -n "$h0" ] && [ -n "$h1" ] && [ "$h0" != "$h1" ] || { echo "FAIL-REASON: prism.control-baseline a changed source byte did not change the tree hash"; exit 2; }
STAMP=$(cat "$CHECK_OUT/consumer-build/.stamp")
OUT=$(CONSUMER_STAMP_TREE_OVERRIDE="$h1" consumer_ensure 2>&1); RC=$?
if [ "$RC" = 10 ] && printf '%s\n' "$OUT" | grep -Fqx 'CONSUMER-STAMP rebuild-needed' \
   && [ "$(cat "$CHECK_OUT/consumer-build/.stamp")" = "$STAMP" ]; then
  OUT=$(CONSUMER_STAMP_TREE_OVERRIDE="$STAMP" consumer_ensure 2>&1); RC=$?
  if [ "$RC" = 0 ] && [ -z "$OUT" ]; then caught stale-stamp prism.stamp-stale; else missed stale-stamp prism.stamp-stale; fi
else
  missed stale-stamp prism.stamp-stale
fi

echo "FAIL-REASON: prism.replay-control-detected seven mutations (WRAM value, three pixel files, dropped input, bad guest.wram field, missing semantic assertion, changed ROM, stale consumer stamp) were each rejected with their own reason"
exit 1
