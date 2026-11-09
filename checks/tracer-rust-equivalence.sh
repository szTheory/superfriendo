#!/bin/bash
# checks/tracer-rust-equivalence.sh - same header, same consumer, same recording: C17 and Rust give the same three
# digests (FND-08 evidence; D-02, D-19, research Pitfall 14). Lane tracer-rust only.
# Two fresh CHECK_OUT directories under CHECK_OUT/equivalence/ (c and rust). In each: checks/gen-l0-repro.sh and
# checks/build-relocate.sh (XKQ_CORE_IMPL=c and rust; the Rust build sources scripts/lib/rust-env.sh and cargo
# writes only under that directory). In the Rust directory the same six consumer-side checks then run unchanged:
# l0-replay, l0-controls, consumer-ctest, refusal-twin, alloc-injection, seed-determinism. The C directory also runs
# l0-replay, whose digest lines are the reference. Output lines:
#   EQUIV digest.progress|digest.video|digest.audio same|differs
#   SUBCHECK ID pass|fail                       (six ids; a fail prints the tail of its log)
#   consumer_edits=N                            files changed under consumer/ and include/ since the
#                                               thresholds_commit recorded in LANGUAGE-DECISION.md (it predates
#                                               all Rust work; the working tree counts too)
# Failures: rust.digest-mismatch (a digest differs), rust.subcheck ID (a sub-check failed), one FAIL-REASON line.
# `--control` compares the Rust digests against a C run whose recording used a DIFFERENT seed (the power-on derived
# digest.progress must differ) and must fail with rust.digest-mismatch; no sub-check runs in control mode.
# Exit: 0 pass, 1 mismatch or sub-check failure, 2 environment (missing toolchain: run scripts/bootstrap-rust.sh).
# Stock macOS bash 3.2. Call it with /bin/bash.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: tracer-rust-equivalence.sh [--control]" >&2; exit 2 ;;
esac

if [ ! -x "$ROOT/.toolchain/cargo/bin/cargo" ]; then
  echo "ENV: the pinned Rust toolchain is not installed under .toolchain/ (no Rust toolchain is ever auto-installed)" >&2
  echo "run: /bin/bash scripts/bootstrap-rust.sh" >&2
  exit 2
fi

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
EQ="$CHECK_OUT/equivalence"
CDIR="$EQ/c"
RDIR="$EQ/rust"
rm -rf "$EQ"
mkdir -p "$CDIR" "$RDIR" || exit 2

REC="$ROOT/fixtures/l0/good.xkqr"
EXP="$ROOT/fixtures/l0/expect-good.txt"
[ -f "$REC" ] && [ -f "$EXP" ] || { echo "ENV: fixtures/l0/good.xkqr or expect-good.txt is missing" >&2; exit 2; }

# Standalone runs need a build id; the runner exports it.
if [ -z "${CHECK_BUILD_ID:-}" ]; then
  TH=$(/bin/bash scripts/tree-hash.sh) || exit 2
  CHECK_BUILD_ID=$(printf '%s' "${TH%% *}" | cut -c1-16)
  export CHECK_BUILD_ID
fi

stage() {  # stage DIR IMPL : generate the content and build the relocated consumer for one implementation
  local dir=$1 impl=$2
  if ! CHECK_OUT="$dir" /bin/bash checks/gen-l0-repro.sh > "$dir/gen.log" 2>&1; then
    tail -n 8 "$dir/gen.log" >&2
    echo "ENV: gen-l0-repro failed for $impl, log $dir/gen.log" >&2
    exit 2
  fi
  CHECK_OUT="$dir" XKQ_CORE_IMPL="$impl" /bin/bash checks/build-relocate.sh > "$dir/build.log" 2>&1
  local rc=$?
  if [ "$rc" != 0 ]; then
    tail -n 12 "$dir/build.log" >&2
    echo "ENV: build-relocate failed for $impl (exit $rc), log $dir/build.log" >&2
    exit 2
  fi
}

echo "tracer-rust-equivalence: building C17 and Rust variants under $EQ (relocated prefix, sanitized consumer)"
stage "$CDIR" c
stage "$RDIR" rust

digest_of() {  # digest_of FILE KIND : the 64-hex value of digest.KIND= in FILE (empty when absent)
  sed -n "s/^digest\\.$2=\\([0-9a-f]\\{64\\}\\) (repeatability observation)\$/\\1/p" "$1" | head -n 1
}

# l0-replay outputs: Rust always, the reference C run (normal) or a different-seed C run (control).
CHECK_OUT="$RDIR" /bin/bash checks/l0-replay.sh > "$RDIR/sub-l0-replay.log" 2>&1
RRC=$?
if [ "$CONTROL" = 1 ]; then
  ORIG_SEED=$(sed -n 's/^seed=//p' "$REC")
  NEW_SEED=fedcba9876543210
  [ "$ORIG_SEED" != "$NEW_SEED" ] || { echo "ENV: the good recording already uses the control seed" >&2; exit 2; }
  awk -v s="$NEW_SEED" '/^seed=/ { print "seed=" s; next } { print }' "$REC" > "$CDIR/other-seed.xkqr" || exit 2
  cmp -s "$REC" "$CDIR/other-seed.xkqr" && { echo "ENV: the seed substitution changed nothing" >&2; exit 2; }
  ASAN_OPTIONS=abort_on_error=1 "$CDIR/consumer-build/xkq-replay" --content "$CDIR/fixtures/diag-l0.bin" \
    --recording "$CDIR/other-seed.xkqr" --expect "$EXP" > "$CDIR/sub-l0-replay.log" 2>&1
  CRC=$?
else
  CHECK_OUT="$CDIR" /bin/bash checks/l0-replay.sh > "$CDIR/sub-l0-replay.log" 2>&1
  CRC=$?
fi
if [ "$RRC" != 0 ] || [ "$CRC" != 0 ]; then
  echo "tracer-rust-equivalence: l0-replay exit rust=$RRC c=$CRC" >&2
  [ "$RRC" = 0 ] || tail -n 8 "$RDIR/sub-l0-replay.log" >&2
  [ "$CRC" = 0 ] || tail -n 8 "$CDIR/sub-l0-replay.log" >&2
fi

NDIFF=0
FIRST_BAD=""
for kind in progress video audio; do
  rv=$(digest_of "$RDIR/sub-l0-replay.log" "$kind")
  cv=$(digest_of "$CDIR/sub-l0-replay.log" "$kind")
  if [ -n "$rv" ] && [ "$rv" = "$cv" ]; then
    echo "EQUIV digest.$kind same"
  else
    echo "EQUIV digest.$kind differs"
    NDIFF=$((NDIFF + 1))
    [ -n "$FIRST_BAD" ] || FIRST_BAD="digest.$kind"
  fi
done

SUBBAD=""
if [ "$CONTROL" = 0 ]; then
  for sub in l0-replay l0-controls consumer-ctest refusal-twin alloc-injection seed-determinism; do
    if [ "$sub" = l0-replay ]; then
      rc=$RRC
    else
      CHECK_OUT="$RDIR" XKQ_CORE_IMPL=rust /bin/bash "checks/$sub.sh" > "$RDIR/sub-$sub.log" 2>&1
      rc=$?
    fi
    if [ "$rc" = 0 ]; then
      echo "SUBCHECK $sub pass"
    else
      echo "SUBCHECK $sub fail"
      tail -n 6 "$RDIR/sub-$sub.log" | sed 's/^/  | /'
      [ -n "$SUBBAD" ] || SUBBAD=$sub
    fi
  done
fi

TC=$(sed -n 's/^thresholds_commit=//p' ".planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md" | head -n 1)
case "$TC" in
  [0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]*) ;;
  *) echo "ENV: no thresholds_commit in LANGUAGE-DECISION.md" >&2; exit 2 ;;
esac
EDITS=$(git diff --name-only "$TC" -- consumer include 2>/dev/null | grep -c .)
echo "consumer_edits=$EDITS (files changed under consumer/ and include/ since thresholds_commit $TC)"

if [ "$NDIFF" != 0 ]; then
  if [ "$CONTROL" = 1 ] && [ "$FIRST_BAD" = digest.progress ] && [ "$NDIFF" = 1 ]; then
    echo "FAIL-REASON: rust.digest-mismatch the Rust digests differ from a C17 run with a different seed (control: only digest.progress, the power-on derived digest, differs)"
  else
    echo "FAIL-REASON: rust.digest-mismatch $NDIFF digest(s) differ between the Rust and C17 builds, first $FIRST_BAD"
  fi
  exit 1
fi
if [ "$CONTROL" = 1 ]; then
  echo "FAIL-REASON: rust.control-no-difference a different seed produced identical digests, so the equality comparison cannot fail"
  exit 1
fi
if [ -n "$SUBBAD" ]; then
  echo "FAIL-REASON: rust.subcheck $SUBBAD failed on the Rust build, log $RDIR/sub-$SUBBAD.log"
  exit 1
fi
echo "tracer-rust-equivalence: digest.progress, digest.video and digest.audio equal between C17 and Rust; six sub-checks passed on the Rust build; consumer_edits=$EDITS"
