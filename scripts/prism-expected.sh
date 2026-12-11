#!/bin/bash
# scripts/prism-expected.sh - derive (or verify) the committed expected values of the "Prism Pad" scenario.
# Usage: prism-expected.sh --write | --check | --selftest | --events RUN OUTFILE | --end RUN
# The values come only from tools/prism-model.c (the authored game rules) applied to
# fixtures/prism-pad/{consts.inc,inputs.spec,assets.spec}. No emulator, ROM or cc65 is involved, so this
# runs anywhere the C17 compiler does. --check fails (exit 1, FAIL-REASON: scenario.expected-stale) when a
# committed fixtures/prism-pad/expected-RUN.expect differs from what the model derives now.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
PD=${PRISM_DIR:-$ROOT/fixtures/prism-pad}   # PRISM_DIR is a test seam for the controls
CC=${CC:-clang}
RUNS="short wm hd m7"

command -v "$CC" >/dev/null 2>&1 || { echo "prism-expected: C17 compiler is unavailable: $CC" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-prism-expected.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
"$CC" -std=c17 -O2 -Wall -Wextra -Werror -pedantic -o "$T/model" "$ROOT/tools/prism-model.c" || exit 2
model() { "$T/model" "$PD/consts.inc" "$PD/inputs.spec" "$PD/assets.spec" "$@"; }

# Hand-derived probes (09-05 Task 2), written from the 09-04 contract and inputs.spec before the model had the
# stage machine; an event at M is first seen by NMI M+1, the stage-1 update runs at every NMI from entry on.
selftest() {
  bad=0
  want() { # RUN MODE LINE
    if ! model "$1" "$2" | grep -Fxq -- "$3"; then echo "FAIL-REASON: prism.selftest-mismatch $1 $2: $3" >&2; bad=1; fi
  }
  want wm trace "nmi=5 stage=0 wipe=0 preset=0 pad=0000"
  want wm trace "nmi=6 stage=1 wipe=4 preset=0 pad=1000"
  want wm trace "nmi=7 stage=1 wipe=8 preset=0 pad=0000"
  want wm trace "nmi=67 stage=1 wipe=248 preset=0 pad=0000"
  want wm trace "nmi=68 stage=1 wipe=252 preset=0 pad=0000"
  want wm trace "nmi=71 stage=2 wipe=252 preset=0 pad=1000"
  want hd trace "nmi=4 stage=1 wipe=4 preset=0 pad=1000"
  want hd trace "nmi=6 stage=1 wipe=12 preset=0 pad=0000"
  want hd trace "nmi=7 stage=2 wipe=12 preset=0 pad=1000"
  want hd trace "nmi=10 stage=3 wipe=12 preset=0 pad=1000"
  want m7 trace "nmi=13 stage=4 wipe=12 preset=0 pad=1000"
  want m7 trace "nmi=21 stage=4 wipe=12 preset=1 pad=0080"
  want m7 trace "nmi=31 stage=4 wipe=12 preset=2 pad=0080"
  want m7 trace "nmi=41 stage=4 wipe=12 preset=3 pad=0080"
  want m7 trace "nmi=42 stage=4 wipe=12 preset=3 pad=0000"
  w() { want "$1" expect "assert wram-$2 guest.wram.$3.2 == $4"; }
  # wm end state: frame 80 stage 2 wipe 252 preset 0; TM 1 TS 2 TMW 0 CGWSEL 34 CGADSUB 65 BGMODE 1 HDMA 0
  w wm frame 1f42 80; w wm stage 1f44 2; w wm wipe 1f46 252; w wm preset 1f48 0; w wm pad 1f4a 0; w wm prev 1f4c 0
  w wm sh-tm 1f4e 1; w wm sh-ts 1f50 2; w wm sh-tmw 1f52 0; w wm sh-cgwsel 1f54 34; w wm sh-cgadsub 1f56 65
  w wm sh-bgmode 1f58 1; w wm sh-hdma 1f6c 0; w wm sh-m7sel 1f5a 0
  want wm expect "assert input-events progress.events_applied == 4"
  # hd end state: frame 18 stage 3 wipe 12; TM 0 TS 0 TMW 0 CGWSEL 0 CGADSUB 32 BGMODE 1 HDMA 1
  w hd frame 1f42 18; w hd stage 1f44 3; w hd wipe 1f46 12; w hd sh-tm 1f4e 0; w hd sh-ts 1f50 0; w hd sh-tmw 1f52 0
  w hd sh-cgwsel 1f54 0; w hd sh-cgadsub 1f56 32; w hd sh-bgmode 1f58 1; w hd sh-hdma 1f6c 1
  want hd expect "assert input-events progress.events_applied == 6"
  # m7 end state: frame 50 stage 4 wipe 12 preset 3; mode 7 registers of preset 3 (HOFS $1FC0 = 8128)
  w m7 frame 1f42 50; w m7 stage 1f44 4; w m7 wipe 1f46 12; w m7 preset 1f48 3; w m7 sh-tm 1f4e 1; w m7 sh-ts 1f50 0
  w m7 sh-tmw 1f52 0; w m7 sh-cgwsel 1f54 0; w m7 sh-cgadsub 1f56 0; w m7 sh-bgmode 1f58 7; w m7 sh-m7sel 1f5a 128
  w m7 sh-m7a 1f5c 256; w m7 sh-m7b 1f5e 0; w m7 sh-m7c 1f60 0; w m7 sh-m7d 1f62 256; w m7 sh-m7x 1f64 0
  w m7 sh-m7y 1f66 0; w m7 sh-hofs 1f68 8128; w m7 sh-vofs 1f6a 0; w m7 sh-hdma 1f6c 0
  want m7 expect "assert input-events progress.events_applied == 14"
  [ "$bad" = 0 ] || exit 1
}

case "${1:-}" in
  --write)
    for r in $RUNS; do
      model "$r" expect > "$PD/expected-$r.expect" || exit $?
    done ;;
  --check)
    bad=0
    for r in $RUNS; do
      model "$r" expect > "$T/$r.expect" || exit $?
      if ! cmp -s "$T/$r.expect" "$PD/expected-$r.expect"; then
        echo "FAIL-REASON: scenario.expected-stale expected-$r.expect differs from the model's derivation" >&2
        bad=1
      fi
      # EXPECT_MAX_ASSERTS (consumer/expect.h): the replay concatenates the state file and the pixel file
      sc=$(grep -c '^assert ' "$PD/expected-$r.expect"); pc=0
      [ -f "$PD/expected-$r-pixels.expect" ] && pc=$(grep -c '^assert ' "$PD/expected-$r-pixels.expect")
      echo "prism-expected: $r asserts state=$sc pixels=$pc total=$((sc + pc)) (limit 64)"
      if [ $((sc + pc)) -gt 64 ]; then
        echo "FAIL-REASON: scenario.expect-too-large $r has $((sc + pc)) asserts, above the 64 limit" >&2
        bad=1
      fi
      # concatenated replay expectation: EXPECT_MAX_FILE and EXPECT_MAX_LINE (consumer/expect.h)
      cat "$PD/expected-$r.expect" > "$T/$r.cat"
      if [ -f "$PD/expected-$r-pixels.expect" ]; then
        cat "$PD/expected-$r-pixels.expect" >> "$T/$r.cat"
        # pixel file shape: every line is blank, a comment, or `assert NAME video.fN.px(X,Y) == 0xhhhh` (lowercase
        # hex only: consumer/expect.c rejects uppercase), with distinct names and unique frame/pixel pairs
        if ! awk '
          /^#/ || /^$/ { next }
          /^assert [A-Za-z0-9_-]+ video\.f[0-9]+\.px\([0-9]+,[0-9]+\) == 0x[0-9a-f][0-9a-f][0-9a-f][0-9a-f]$/ {
            if (seen_n[$2]++) { print "duplicate name " $2; bad = 1 }
            if (seen_p[$3]++) { print "duplicate pixel " $3; bad = 1 }
            next }
          { print "bad line " NR ": " $0; bad = 1 }
          END { exit bad }' "$PD/expected-$r-pixels.expect" >&2; then
          echo "FAIL-REASON: scenario.pixels-malformed expected-$r-pixels.expect" >&2
          bad=1
        fi
      fi
      if [ "$(wc -c < "$T/$r.cat" | tr -d ' ')" -gt 16384 ]; then
        echo "FAIL-REASON: scenario.expect-too-large $r concatenation is above 16384 bytes" >&2
        bad=1
      fi
      if [ "$(awk 'length > 256' "$T/$r.cat" | wc -l | tr -d ' ')" != 0 ]; then
        echo "FAIL-REASON: scenario.expect-too-large $r has a line above 256 characters" >&2
        bad=1
      fi
    done
    [ "$bad" = 0 ] || exit 1 ;;
  --selftest) selftest ;;
  --events)
    [ $# -eq 3 ] || exit 2
    model "$2" events > "$3" || exit $? ;;
  --end)
    [ $# -eq 2 ] || exit 2
    model "$2" end || exit $? ;;
  *) echo "usage: prism-expected.sh --write|--check|--selftest|--events RUN OUTFILE|--end RUN" >&2; exit 2 ;;
esac
exit 0
