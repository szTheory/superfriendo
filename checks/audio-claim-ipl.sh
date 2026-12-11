#!/bin/bash
# checks/audio-claim-ipl.sh - every audio claim carries the IPL fidelity line (plan 07-03; APU-02; owner decision G9
# option (a), docs/decisions/phase6-7-owner-batch-2026-12-02.md). Stock bash 3.2 and awk only.
# An audio claim is a claims/*.claim file (any status) whose id starts with apu-, audio-, spc700-, dsp- or ipl-, or
# one of whose `evidence=` ids starts with one of those prefixes, or whose `statement=` line contains one of the
# words apu, spc700, dsp, brr, ipl or smp (case-insensitive, word-bounded). Each such claim must contain, as a whole
# line, exactly
#   not_tested=IPL fidelity: original clean-room boot routine implementing the documented upload protocol only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent.
# A missing line, a line with any altered word, or a duplicate-free near miss is `audio-claim.ipl-fidelity-missing`.
# Usage: audio-claim-ipl.sh [--claims-dir DIR] [--control]. Exit 0 clean, 1 finding, 2 environment.
#   --control  copies the live claims into a temp dir and applies three planted defects, each of which must be
#              rejected with the token (a) the live audio claim with the line deleted, (b) the line with one word
#              changed, (c) a synthetic audio claim (id audio-planted) without any line; it also requires the
#              unchanged copy plus a synthetic NON-audio claim to pass. Then it prints the first rejection and exits 1.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

LINE='not_tested=IPL fidelity: original clean-room boot routine implementing the documented upload protocol only. Not byte-equivalent to the Nintendo IPL; boot timing and post-boot state are not claimed equivalent.'
CLAIMS=claims
CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --claims-dir) [ $# -ge 2 ] || { echo "usage: audio-claim-ipl.sh [--claims-dir DIR] [--control]" >&2; exit 2; }; CLAIMS=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: audio-claim-ipl.sh [--claims-dir DIR] [--control]" >&2; exit 2 ;;
  esac
done

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-audioclaim.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

# scan DIR : prints `PATH audio-claim.ipl-fidelity-missing` per violating claim, then `AUDIO n=N`; returns 1 on a violation
scan() {
  local dir=$1 f n=0 bad=0 is
  for f in "$dir"/*.claim; do
    [ -f "$f" ] || continue
    is=$(awk '
      /^id=/ { v = substr($0, 4); if (v ~ /^(apu|audio|spc700|dsp|ipl)-/) hit = 1 }
      /^evidence=/ { v = substr($0, 10); if (v ~ /^(apu|audio|spc700|dsp|ipl)-/) hit = 1 }
      /^statement=/ { s = " " tolower(substr($0, 11)) " "; gsub(/[^a-z0-9]+/, " ", s)
                      if (s ~ / (apu|spc700|dsp|brr|ipl|smp) /) hit = 1 }
      END { print hit ? 1 : 0 }' "$f")
    [ "$is" = 1 ] || continue
    n=$((n + 1))
    if ! grep -Fxq -- "$LINE" "$f"; then
      echo "$f audio-claim.ipl-fidelity-missing"
      bad=$((bad + 1))
    fi
  done
  echo "AUDIO n=$n"
  [ "$bad" = 0 ]
}

if [ "$CONTROL" = 0 ]; then
  [ -d "$CLAIMS" ] || { echo "ENV: $CLAIMS is not a directory" >&2; exit 2; }
  if scan "$CLAIMS" > "$T/out"; then cat "$T/out"; exit 0; fi
  cat "$T/out"
  echo "FAIL-REASON: audio-claim.ipl-fidelity-missing"
  exit 1
fi

[ -d claims ] || { echo "ENV: claims is not a directory" >&2; exit 2; }
FIRST=""
expect_reject() {  # NAME DIR
  if scan "$2" > "$T/ctl.out"; then
    echo "FAIL-REASON: audio-claim.control-misfire $1 was accepted"
    exit 1
  fi
  grep -q 'audio-claim.ipl-fidelity-missing' "$T/ctl.out" || { echo "FAIL-REASON: audio-claim.control-misfire $1 gave no token"; exit 1; }
  [ -n "$FIRST" ] || FIRST="FAIL-REASON: audio-claim.ipl-fidelity-missing"
  echo "control $1: rejected"
}
mk() { rm -rf "$T/$1"; mkdir -p "$T/$1" && cp claims/*.claim "$T/$1/"; }

# the unchanged claims plus a non-audio claim must pass (the rejection below is not over-matching)
mk base || exit 2
printf 'id=l0-planted\nstatus=current\nstatement=the harness reports a planted failure\n' > "$T/base/l0-planted.claim"
scan "$T/base" > "$T/base.out" || { cat "$T/base.out"; echo "FAIL-REASON: audio-claim.control-misfire the unchanged claims were rejected"; exit 1; }
grep -q '^AUDIO n=[1-9]' "$T/base.out" || { echo "FAIL-REASON: audio-claim.control-misfire no audio claim was recognised"; exit 1; }

# (a) the line deleted
mk a || exit 2
grep -Fvx -- "$LINE" claims/apu-spc700-001.claim > "$T/a/apu-spc700-001.claim"
cmp -s claims/apu-spc700-001.claim "$T/a/apu-spc700-001.claim" && { echo "FAIL-REASON: audio-claim.control-misfire (a) changed nothing"; exit 1; }
expect_reject deleted-line "$T/a"
# (b) one word changed
mk b || exit 2
sed 's/clean-room boot routine/clean-room boot program/' claims/apu-spc700-001.claim > "$T/b/apu-spc700-001.claim"
cmp -s claims/apu-spc700-001.claim "$T/b/apu-spc700-001.claim" && { echo "FAIL-REASON: audio-claim.control-misfire (b) changed nothing"; exit 1; }
expect_reject altered-word "$T/b"
# (c) a synthetic audio claim without the line
mk c || exit 2
printf 'id=audio-planted\nstatus=current\nstatement=the planted claim\n' > "$T/c/audio-planted.claim"
expect_reject synthetic-audio-claim "$T/c"
echo "$FIRST"
exit 1
