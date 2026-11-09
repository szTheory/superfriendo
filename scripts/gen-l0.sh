#!/bin/bash
# scripts/gen-l0.sh - writes the 32-byte diag-l0 content to the path in $1 (D-15, D-17, FIX-02).
# The bytes are encoded here with bash printf octal escapes under LC_ALL=C; the readable
# source of the field values is fixtures/l0/diag-l0.spec, and no content bytes are committed.
# Tool ids (bash version, how printf resolves) go to stderr for the identity record.
set -u
LC_ALL=C; export LC_ALL
[ $# -eq 1 ] || { echo "usage: scripts/gen-l0.sh OUTPUT-PATH" >&2; exit 2; }
echo "tool: bash ${BASH_VERSION}" >&2
type printf >&2
# offset 0   magic 'XKQL0' + 3 NUL        (registry content_magic 584b514c30000000)
# offset 8   version 1, kind 1
# offset 10  ticks_per_frame 4, video_w 32, video_h 16, video_h_tall 32      (u16 LE each)
# offset 18  audio_rate 8000, audio_num 400, audio_den 3, amplitude 4096, base_half_period 4
# offset 28  reserved 0 (u32)
printf '\130\113\121\114\060\000\000\000\001\001\004\000\040\000\020\000\040\000\100\037\220\001\003\000\000\020\004\000\000\000\000\000' > "$1" || exit 2
