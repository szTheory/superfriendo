#!/bin/bash
# consumer/tests/bad-recordings.sh OUTDIR GOOD.xkqr
# Writes one recording per refusal id, OUTDIR/ID.xkqr, each a copy of the good recording with
# exactly ONE mutation (plan 01-05, D-18). CMake runs this at configure time; every file is
# then replayed by a CTest case that expects exactly `REFUSED: recording.ID`.
# Line numbers of fixtures/l0/good.xkqr: 1 magic, 2 profile, 3 time_unit, 4 content_sha256,
# 5 content_size, 6 seed, 7 end, 8 ---, 9..12 events (at=0, at=6, at=22, at=40).
set -u
LC_ALL=C; export LC_ALL
[ $# -eq 2 ] || { echo "usage: bad-recordings.sh OUTDIR GOOD.xkqr" >&2; exit 2; }
OUT=$1
GOOD=$2
[ -f "$GOOD" ] || { echo "bad-recordings.sh: $GOOD not found" >&2; exit 2; }
[ "$(sed -n 1p "$GOOD")" = "XKQR 1" ] || { echo "bad-recordings.sh: $GOOD is not an XKQR 1 file" >&2; exit 2; }
[ "$(wc -l < "$GOOD" | tr -d ' ')" = 12 ] || { echo "bad-recordings.sh: $GOOD no longer has the 12 expected lines" >&2; exit 2; }
mkdir -p "$OUT" || exit 2
rm -f "$OUT"/*.xkqr

mut() {  # mut ID AWK-PROGRAM : write OUT/ID.xkqr as the good file passed through the awk program
  awk "$2" "$GOOD" > "$OUT/$1.xkqr" || exit 2
  if cmp -s "$GOOD" "$OUT/$1.xkqr"; then
    echo "bad-recordings.sh: mutation $1 did not change the file" >&2
    exit 2
  fi
}

mut magic        'NR == 1 { print "SUPERFRIENDOX 1"; next } { print }'
mut version      'NR == 1 { print "XKQR 2"; next } { print }'
mut crlf         'NR == 3 { printf "%s\r\n", $0; next } { print }'
mut key-unknown  '{ print } NR == 7 { print "author=x" }'
mut key-duplicate '{ print } NR == 6 { print }'
mut key-order    'NR == 2 { held = $0; next } NR == 3 { print; print held; next } { print }'
mut key-missing  'NR == 6 { next } { print }'
mut hex-case     'NR == 11 { print "at=22 port=0 state=00A0"; next } { print }'
mut seed         'NR == 6 { print "seed=0123456789abcde"; next } { print }'
mut time-order   'NR == 11 { print "at=3 port=0 state=0080"; next } { print }'
mut after-end    'NR == 12 { print "at=65 port=0 state=0000"; next } { print }'
# Boundary: at == end (64). The tick `end` never runs, so the event could never be applied; it is
# refused with the same id as at > end. The name carries a .SUFFIX the CTest wrapper strips to the id.
mut after-end.at-end 'NR == 12 { print "at=64 port=0 state=0000"; next } { print }'
mut profile      'NR == 2 { print "profile=other-l0"; next } { print }'
mut content-hash 'NR == 4 { c = substr($0, 16, 1); r = (c == "0") ? "1" : "0"; print substr($0, 1, 15) r substr($0, 17); next } { print }'
mut content-size 'NR == 5 { print "content_size=33"; next } { print }'
mut limit        'NR == 7 { print "end=100000001"; next } { print }'
mut trailing     '{ print } END { print "garbage" }'
mut syntax       'NR == 9 { print "at=x port=0 state=0000"; next } { print }'
mut port         'NR == 9 { print "at=0 port=1 state=0000"; next } { print }'
echo "bad-recordings.sh: wrote $(ls "$OUT" | wc -l | tr -d ' ') recordings to $OUT"
