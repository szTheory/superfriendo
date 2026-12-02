#!/bin/bash
# checks/fuzz-parsers.sh - scheduled seeded fuzz of the recording parser, the ROM header validator and facade
# load (plan 10-02, HRD-02; row fuzz-recording-parser). Run it standalone: `/bin/bash checks/fuzz-parsers.sh`
# and `/bin/bash checks/fuzz-parsers.sh --control`; never as part of the whole scheduled lane.
#
# What it is: the in-tree C17 driver tests/fuzz/xkq_fuzz.c (seeded splitmix64, structure-aware mutators over
# original seed inputs) built with direct Apple clang `-fsanitize=address,undefined -fno-sanitize-recover=all`
# into $CHECK_OUT/fuzz (its own directory; never core-tests-build). Core files keep the freestanding flags of
# CMakeLists.txt; the facade, the consumer parser and the driver are hosted. No libFuzzer, no dependency, no
# toolchain pin. It is NOT coverage guided: a clean run proves only that N seeded inputs survived.
# Per input: bounded time (alarm 5 s), refusal ids in a closed allowlist, same refusal on repeat, state unchanged
# after a refused load, no allocation on refusal, live bytes back to baseline after destroy, recording round trip.
# Seeds are original only, built here: fixtures/l0/good.xkqr, the single-mutation files of
# consumer/tests/bad-recordings.sh, a 65-digit content_sha256 variant, the five S0 images of
# ensure_s0_fixtures and the 32-byte diag-l0 content of scripts/gen-l0.sh.
# Reach is shown, not assumed: every allowlist id must have COUNT > 0 at the default seed or be declared
# unreachable by the driver with a reason, else FAIL-REASON: fuzz.reach-gap.
#
# Defaults (override: XKQ_FUZZ_SEED, XKQ_FUZZ_N for every target): seed 20261202; iterations rec 300000,
# header 60000, facade 8000 (the reaching indices and measured seconds are in docs/checks.md).
# Failure reporting: the driver prints `FUZZ-FAIL REASON TARGET SEED INDEX`; a sanitizer abort prints
# `FUZZ-REPRO TARGET SEED INDEX` through __asan_on_error (links with Apple clang 21). Re-run one input with
# `$CHECK_OUT/fuzz/xkq-fuzz TARGET --corpus DIR --seed SEED --only-index INDEX`.
#
# `--control` copies c/, consumer/, include/ and tests/fuzz/ into a mktemp -d directory, plants defects in the
# COPIES of shipped source with the substitute idiom of checks/core-mutants.sh (each old text counted exactly
# once, else ENV: exit 2) and requires the UNMODIFIED driver to die under a sanitizer:
#   header plant   two edits in c/core/sys.c (the minimum-size guard and the truncated-header guard); a power of
#                  two image below 0x7FD6 bytes then makes the mode-byte read run off the heap buffer
#   recording plant one edit in consumer/recording.c (the hex width guard); a content_sha256 value longer than
#                  64 digits then writes past the 64-byte stack array in header_value
# Only the planted translation unit is recompiled (the driver and the other objects come from the same clean
# copy); the driver hands the parser an exactly sized heap buffer through a volatile length. A third scenario
# runs the clean driver with `--selftest-allowlist-drop recording.syntax` and requires FUZZ-FAIL
# fuzz.unknown-refusal (the invariant checker fires); a fourth runs the clean build at the default seed and
# budget and requires FUZZ-OK for all three targets (the abort comes from the plant, not the driver); a further
# scenario runs the clean build at 100 iterations per target and requires FUZZ reach gate FAIL-REASON
# fuzz.reach-gap (the reach gate is live; removing it makes the control report fuzz.control-passed).
# All met: last line `FAIL-REASON: fuzz.planted-oob`, exit 1. A missing abort or a failing clean run:
# `FAIL-REASON: fuzz.control-passed`; a plant that did not change its file: `FAIL-REASON: fuzz.control-misapplied`.
# Exit 0 pass, 1 failure, 2 environment or usage (ENV: when clang is missing). bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: fuzz-parsers.sh [--control]" >&2; exit 2 ;;
esac

SEED=${XKQ_FUZZ_SEED:-20261202}
N_REC=${XKQ_FUZZ_N:-300000}
N_HDR=${XKQ_FUZZ_N:-60000}
N_FAC=${XKQ_FUZZ_N:-8000}

command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
RD=$(clang -print-resource-dir 2>/dev/null) || { echo "ENV: clang -print-resource-dir failed" >&2; exit 2; }
[ -f "$RD/include/stdint.h" ] || { echo "ENV: no compiler resource include directory" >&2; exit 2; }
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
FUZZ="$CHECK_OUT/fuzz"
D=""
cleanup() { [ -z "$D" ] || rm -rf "$D"; }
trap cleanup EXIT

CF_COMMON="-fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2"
CF_SAN="-fsanitize=address,undefined -fno-sanitize-recover=all"
CF_CORE="-ffreestanding -fno-builtin -nostdinc -isystem $RD/include -mgeneral-regs-only"
TUS="sys l0 facade rec sha drv"

# cc_tu NAME SRCROOT OUTDIR: one translation unit to OUTDIR/NAME.o (c/apu/*.c are included by sys.c itself).
cc_tu() {
  case "$1" in
    sys)    clang $CF_COMMON $CF_CORE $CF_SAN -c "$2/c/core/sys.c" -o "$3/sys.o" ;;
    l0)     clang $CF_COMMON $CF_CORE $CF_SAN -c "$2/c/core/l0_core.c" -o "$3/l0.o" ;;
    facade) clang $CF_COMMON $CF_SAN -I"$2/include" -c "$2/c/facade/facade.c" -o "$3/facade.o" ;;
    rec)    clang $CF_COMMON $CF_SAN -c "$2/consumer/recording.c" -o "$3/rec.o" ;;
    sha)    clang $CF_COMMON $CF_SAN -c "$2/consumer/sha256.c" -o "$3/sha.o" ;;
    drv)    clang $CF_COMMON $CF_SAN -c "$2/tests/fuzz/xkq_fuzz.c" -o "$3/drv.o" ;;
  esac
}

# build_all SRCROOT OUTDIR: every translation unit in parallel, then the link to OUTDIR/xkq-fuzz.
build_all() {
  local t
  mkdir -p "$2" || return 2
  for t in $TUS; do
    ( cc_tu "$t" "$1" "$2" > "$2/$t.log" 2>&1; echo $? > "$2/$t.rc" ) &
  done
  wait
  for t in $TUS; do
    [ "$(cat "$2/$t.rc" 2>/dev/null)" = 0 ] || { tail -n 15 "$2/$t.log" >&2; echo "FAIL-REASON: fuzz.build $t failed, log $2/$t.log"; return 1; }
  done
  link_driver "$2" "$2/xkq-fuzz" || return 1
}

# link_driver OBJDIR OUT
link_driver() {
  clang $CF_SAN "$1/sys.o" "$1/l0.o" "$1/facade.o" "$1/rec.o" "$1/sha.o" "$1/drv.o" -o "$2" > "$1/link.log" 2>&1 || {
    tail -n 15 "$1/link.log" >&2
    echo "FAIL-REASON: fuzz.build link failed, log $1/link.log"
    return 1
  }
}

# preflight_allowlist: the driver's id lists against the literals of the sources (a consistency check, not evidence).
preflight_allowlist() {
  local src drv
  src=$( { grep -o '"snes\.[a-z0-9-]*"' c/core/sys.c; grep -o '"content\.[a-z0-9-]*"' c/core/l0_core.c; grep -o '"recording\.[a-z0-9-]*"' consumer/recording.c | grep -v '"recording.h"'; } | sort -u)
  drv=$(grep -o '"\(snes\|content\|recording\)\.[a-z0-9-]*"' tests/fuzz/xkq_fuzz.c | sort -u)
  if [ "$src" != "$drv" ]; then
    echo "FAIL-REASON: fuzz.allowlist-drift the refusal ids of the sources and of tests/fuzz/xkq_fuzz.c differ: $(printf '%s\n%s\n' "$src" "$drv" | sort | uniq -u | tr '\n' ' ')"
    return 1
  fi
}

# make_corpora: original seeds only, generated here (a scheduled row cannot take a dag edge on required rows).
make_corpora() {
  local src out="$FUZZ/seeds"
  rm -rf "$out"
  mkdir -p "$out/rec" "$out/bin" || return 2
  /bin/bash consumer/tests/bad-recordings.sh "$out/rec" fixtures/l0/good.xkqr > /dev/null || { echo "FAIL-REASON: fuzz.corpus bad-recordings.sh failed"; return 1; }
  cp fixtures/l0/good.xkqr "$out/rec/good.xkqr" || return 2
  # a 65-digit content_sha256 value: the parser must refuse it as recording.content-hash
  awk 'NR == 4 { print $0 "0"; next } { print }' fixtures/l0/good.xkqr > "$out/rec/content-hash.hex65.xkqr" || return 2
  . "$ROOT/scripts/lib/ensure-s0-fixtures.sh" || return 2
  ensure_s0_fixtures "$CHECK_OUT" "$ROOT" > "$FUZZ/s0-fixtures.log" 2>&1 || { cat "$FUZZ/s0-fixtures.log"; echo "FAIL-REASON: fuzz.corpus ensure_s0_fixtures failed"; return 1; }
  src="$CHECK_OUT/fixtures/s0-source/run-a"
  cp "$src"/*.sfc "$out/bin/" || return 2
  /bin/bash scripts/gen-l0.sh "$out/bin/diag-l0.bin" > /dev/null 2>&1 || { echo "FAIL-REASON: fuzz.corpus gen-l0.sh failed"; return 1; }
}

# map_failure OUTFILE ERRFILE RC TARGET: print the FAIL-REASON line for a run that did not end in FUZZ-OK.
map_failure() {
  local reason
  reason=$(awk '$1 == "FUZZ-FAIL" { print $2; exit }' "$1")
  if [ -n "$reason" ]; then
    echo "FAIL-REASON: $reason $(grep '^FUZZ-FAIL' "$1" | head -n 1)"
  elif grep -Eq 'ERROR: AddressSanitizer|runtime error:' "$2"; then
    grep -E 'FUZZ-REPRO|ERROR: AddressSanitizer|runtime error:' "$2" | head -n 3 >&2
    echo "FAIL-REASON: fuzz.sanitizer-abort target $4 $(grep '^FUZZ-REPRO' "$2" | head -n 1)"
  else
    tail -n 5 "$2" >&2
    echo "FAIL-REASON: fuzz.driver-failed target $4 exit $3"
  fi
}

# reach_gap OUTFILE: every REACH id has COUNT > 0 or a declared UNREACHED reason (and a declared one is not reached);
# every ACCEPTED count is positive.
reach_gap() {
  awk '
    $1 == "REACH" { c[$3] = $4; seen[$3] = 1 }
    $1 == "UNREACHED" { u[$3] = 1 }
    $1 == "ACCEPTED" { acc++; if ($3 + 0 == 0) { print "no accepted input for " $2; bad = 1 } }
    END {
      for (id in seen) {
        if (c[id] + 0 == 0 && !(id in u)) { print "id never reached and not declared unreachable: " id; bad = 1 }
        if (c[id] + 0 > 0 && (id in u)) { print "id declared unreachable but reached: " id; bad = 1 }
      }
      if (acc == 0) { print "no ACCEPTED line"; bad = 1 }
      exit bad ? 1 : 0
    }' "$1"
}

# run_target BIN TARGET N OUTFILE ERRFILE: one clean run with the fuzz corpus of the target.
run_target() {
  local corpus="$FUZZ/seeds/bin"
  [ "$2" = rec ] && corpus="$FUZZ/seeds/rec"
  "$1" "$2" --seed "$SEED" --iters "$3" --corpus "$corpus" --content "$FUZZ/seeds/bin/diag-l0.bin" > "$4" 2> "$5"
}

clean_runs() {  # clean_runs BIN TAG: the three targets at the default seed and budget
  local t n rc
  for t in rec header facade; do
    case "$t" in rec) n=$N_REC ;; header) n=$N_HDR ;; *) n=$N_FAC ;; esac
    run_target "$1" "$t" "$n" "$FUZZ/$2-$t.out" "$FUZZ/$2-$t.err"
    rc=$?
    if [ "$rc" -ne 0 ] || ! grep -q "^FUZZ-OK $t " "$FUZZ/$2-$t.out"; then
      map_failure "$FUZZ/$2-$t.out" "$FUZZ/$2-$t.err" "$rc" "$t"
      return 1
    fi
    if ! gap=$(reach_gap "$FUZZ/$2-$t.out"); then
      echo "$gap" >&2
      echo "FAIL-REASON: fuzz.reach-gap target $t: $(printf '%s' "$gap" | tr '\n' ';')"
      return 1
    fi
    grep '^FUZZ-OK' "$FUZZ/$2-$t.out"
  done
  return 0
}

mkdir -p "$FUZZ" || exit 2

# ---- preflight (before any compile) ----
/bin/bash -n "$0" 2>/dev/null || { echo "FAIL-REASON: fuzz.preflight script syntax"; exit 1; }
for f in tests/fuzz/xkq_fuzz.c consumer/tests/bad-recordings.sh scripts/gen-l0.sh scripts/lib/ensure-s0-fixtures.sh fixtures/l0/good.xkqr; do
  [ -f "$f" ] || { echo "ENV: $f is missing" >&2; exit 2; }
done
preflight_allowlist || exit 1

if [ "$CONTROL" = 0 ]; then
  START=$SECONDS
  make_corpora || exit $?
  build_all "$ROOT" "$FUZZ/obj" || exit 1
  BIN="$FUZZ/obj/xkq-fuzz"
  "$BIN" rec --corpus "$FUZZ/seeds/rec" --content "$FUZZ/seeds/bin/diag-l0.bin" --check-corpus > "$FUZZ/corpus-check.out" 2>&1 || {
    cat "$FUZZ/corpus-check.out" >&2
    echo "FAIL-REASON: fuzz.corpus the hand expectations on the recording seeds did not hold"
    exit 1
  }
  tail -n 1 "$FUZZ/corpus-check.out"
  clean_runs "$BIN" run || exit 1
  echo "fuzz-parsers: seed=$SEED rec=$N_REC header=$N_HDR facade=$N_FAC wall=$((SECONDS - START))s"
  exit 0
fi

# ---- control ----
START=$SECONDS
D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-fuzz.XXXXXX") || exit 2
mkdir -p "$D/src/tests" || exit 2
cp -R c consumer include "$D/src/" || exit 2
cp -R tests/fuzz "$D/src/tests/fuzz" || exit 2
make_corpora || exit $?

count_occurrences() {  # FILE OLD: occurrences of the exact single-line text OLD in FILE
  OLD_TEXT=$2 awk 'BEGIN { old = ENVIRON["OLD_TEXT"]; n = 0 }
    { s = $0; while ((i = index(s, old)) > 0) { n++; s = substr(s, i + length(old)) } }
    END { print n }' "$1"
}
substitute() {  # FILE OLD NEW OUT: copy FILE to OUT with the one occurrence of OLD replaced by NEW
  OLD_TEXT=$2 NEW_TEXT=$3 awk 'BEGIN { old = ENVIRON["OLD_TEXT"]; new = ENVIRON["NEW_TEXT"] }
    { i = index($0, old); if (i > 0) print substr($0, 1, i - 1) new substr($0, i + length(old)); else print $0 }' "$1" > "$4"
}
# plant FILE OLD NEW: edit the copy in place; ENV exit 2 when OLD is not found exactly once; 1 when nothing changed.
plant() {
  local n
  n=$(count_occurrences "$1" "$2") || exit 2
  [ "$n" = 1 ] || { echo "ENV: plant text found $n times in ${1#$D/src/} (the source drifted): $2" >&2; exit 2; }
  substitute "$1" "$2" "$3" "$1.new" || exit 2
  if cmp -s "$1" "$1.new"; then
    rm -f "$1.new"
    return 1
  fi
  mv "$1.new" "$1" || exit 2
}

FAILED=0
control_fail() {  # control_fail TOKEN MESSAGE
  echo "$2" >&2
  echo "FAIL-REASON: $1"
  exit 1
}

# clean objects from the copy
build_all "$D/src" "$D/clean" || exit 1

# sanitizer_abort NAME TARGET BIN: run the target at the default seed and budget; require death by a sanitizer.
sanitizer_abort() {
  local n rc san idx corpus
  case "$2" in rec) n=$N_REC ;; header) n=$N_HDR ;; *) n=$N_FAC ;; esac
  corpus=bin
  [ "$2" = rec ] && corpus=rec
  { "$3" "$2" --seed "$SEED" --iters "$n" --corpus "$FUZZ/seeds/$corpus" \
      --content "$FUZZ/seeds/bin/diag-l0.bin" > "$D/$1.out" 2> "$D/$1.err"; } 2> /dev/null
  rc=$?
  if [ "$rc" -ne 0 ] && grep -q 'ERROR: AddressSanitizer' "$D/$1.err"; then
    san=AddressSanitizer
  elif [ "$rc" -ne 0 ] && grep -q 'runtime error:' "$D/$1.err"; then
    san=UBSan
  else
    echo "control $1 did not abort (exit $rc)" >&2
    return 1
  fi
  idx=$(awk '$1 == "FUZZ-REPRO" { print $4; exit }' "$D/$1.err")
  echo "control $1 aborted $san after ${idx:-unknown} inputs"
  return 0
}

RESULT=0

# 1. recording plant (one edit)
mkdir -p "$D/obj-rec" && cp "$D"/clean/*.o "$D/obj-rec/" || exit 2
plant "$D/src/consumer/recording.c" 'if (n != want) return 1;' 'if (n == 0u) return 1;' || control_fail fuzz.control-misapplied "the recording plant did not change consumer/recording.c"
cc_tu rec "$D/src" "$D/obj-rec" > "$D/obj-rec/rec.log" 2>&1 || { tail -n 15 "$D/obj-rec/rec.log" >&2; echo "FAIL-REASON: fuzz.build planted recording.c failed"; exit 1; }
link_driver "$D/obj-rec" "$D/obj-rec/xkq-fuzz" || exit 1
sanitizer_abort rec-plant rec "$D/obj-rec/xkq-fuzz" || RESULT=1

# 2. header plant (two edits: the validator is double guarded)
mkdir -p "$D/obj-hdr" && cp "$D"/clean/*.o "$D/obj-hdr/" || exit 2
plant "$D/src/c/core/sys.c" 'if (byte_count < XKQ_SNES_ROM_MIN_BYTES) return "snes.size-too-small";' '(void)0;' || control_fail fuzz.control-misapplied "the header plant (minimum size guard) did not change c/core/sys.c"
plant "$D/src/c/core/sys.c" 'if (0x7FC0u > byte_count || byte_count - 0x7FC0u < 0x40u) return "snes.header-truncated";' '(void)0;' || control_fail fuzz.control-misapplied "the header plant (truncated header guard) did not change c/core/sys.c"
cc_tu sys "$D/src" "$D/obj-hdr" > "$D/obj-hdr/sys.log" 2>&1 || { tail -n 15 "$D/obj-hdr/sys.log" >&2; echo "FAIL-REASON: fuzz.build planted sys.c failed"; exit 1; }
link_driver "$D/obj-hdr" "$D/obj-hdr/xkq-fuzz" || exit 1
sanitizer_abort header-plant header "$D/obj-hdr/xkq-fuzz" || RESULT=1

# 3. the allowlist checker fires (no sanitizer involved)
"$D/clean/xkq-fuzz" rec --seed "$SEED" --iters "$N_REC" --corpus "$FUZZ/seeds/rec" --content "$FUZZ/seeds/bin/diag-l0.bin" \
  --selftest-allowlist-drop recording.syntax > "$D/allow.out" 2> "$D/allow.err"
rc=$?
if [ "$rc" = 1 ] && grep -q '^FUZZ-FAIL fuzz.unknown-refusal ' "$D/allow.out"; then
  echo "control allowlist fired: $(grep '^FUZZ-FAIL' "$D/allow.out" | head -n 1)"
else
  echo "control allowlist did not fire (exit $rc)" >&2
  RESULT=1
fi

# 3b. the reach gate fires (independent verification I2): the clean build at a budget far too small to reach every id must fail
#     fuzz.reach-gap through the same clean_runs path as the real run; removing or bypassing the gate leaves this run green.
if (N_REC=100 N_HDR=100 N_FAC=100; clean_runs "$D/clean/xkq-fuzz" gap > "$D/reachgap.log" 2>&1); then
  echo "control reach gate did not fire at 100 iterations per target" >&2
  RESULT=1
elif grep -q '^FAIL-REASON: fuzz.reach-gap ' "$D/reachgap.log"; then
  echo "control reach gate fired: $(grep '^FAIL-REASON: fuzz.reach-gap ' "$D/reachgap.log" | head -n 1 | cut -c1-120)"
else
  sed 's/^FAIL-REASON:/reach gate run failed:/' "$D/reachgap.log" >&2
  echo "control reach gate run failed for another reason" >&2
  RESULT=1
fi

# 4. the clean build at the same seed and budget passes (the abort above comes from the plants)
if clean_runs "$D/clean/xkq-fuzz" ctl > "$D/clean.log" 2>&1; then
  cat "$D/clean.log"
else
  sed 's/^FAIL-REASON:/clean run failed:/' "$D/clean.log" >&2
  echo "control clean run failed" >&2
  RESULT=1
fi

echo "fuzz-parsers control: wall=$((SECONDS - START))s"
if [ "$RESULT" = 0 ]; then
  echo "FAIL-REASON: fuzz.planted-oob"
else
  echo "FAIL-REASON: fuzz.control-passed"
fi
exit 1
