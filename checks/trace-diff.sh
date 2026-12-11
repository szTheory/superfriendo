#!/bin/bash
# checks/trace-diff.sh - DBG-01 first-divergence tool superfriendo-trace-diff (plan 11-07).
#
# What it proves, for the tool consumer/trace_diff.c built in the lane's consumer build (never installed): on two real superfriendo-trace-v0
# traces of the original diag-s0-pass guest (a recording of 400 master clocks, 16 steps) and on copies edited by this script, the tool
# prints exactly the hand-derived result line and exit status for each scenario below: identical inputs give SAME; a planted digit is
# reported at its step and column; a record edit is reported with its record index and sub-field; a shorter trace gives eof (both
# argument orders), a missing footer gives eof, a changed footer value gives footer.KEY; a recording whose one event is a clock later
# diverges at the derived step or, when the shift does not cross a step end, gives SAME; malformed input is refused with a named id and
# exit 2 (never a crash: the tool runs under ASan + UBSan in the lane); --bytes maps the first differing snapshot byte through the
# checked-in section table and the hand-counted anchors hold. What it does not prove: anything about hardware, accuracy or another
# emulator; that the tool EXPLAINS a difference (it compares text); a clean run of every hostile input (only the listed ones); the
# trace writer itself (checks/trace-determinism.sh guards it with controls, not mutants: consumer/replay.c is not a row of
# checks/mutants.tsv, which covers c/** only, ruling DEV2-M7).
#
# Usage: trace-diff.sh [--control]. Exit 0 pass, 1 failure (last line FAIL-REASON: ID), 2 environment.
#
# Hand derivation. The recording is the PASS guest, seed 0123456789abcdef, end = 400, no events (checks/trace-determinism.sh header has
# the step-by-step derivation of the first steps). Step 0 is the reset sequence (0 to 54). Then SEI, CLD, LDX #, TXS take 14, 14, 16 and 14
# clocks (steps 1 to 4, ending at 112), then the guest alternates LDA #$00 (2 bus cycles, 16 clocks) and STA long (5 bus cycles, 40 clocks):
# step 5 + 2k is the LDA of pair k and step 6 + 2k its STA, pair k ends at 168 + 56 k. A step ends a chunk when the clock reaches the
# target 400: pair 4 ends at 392 (steps 13 and 14), step 15 is the LDA of pair 5 from 392 to 408, so the run has steps 0 to 15, 16 step
# lines, one chunk (the last step), ticks 408. A trace file is 3 header lines, 16 step lines and the footer, 20 lines; step S is file line
# S + 4. Clock column of step S: 0, 54, 68, 82, 98, 112, 128, 168, 184, 224, 240 (step 10), 280, 296 (step 12), 336, 352, 392.
#   digit-step   step 7 (clock 168): the step column 7 edited to 8.
#   digit-clock  step 10 (clock 240): the clock column 240 edited to 241; the first differing column is clock.
#   rec-addr     step 6 is STA $7E1F00, five records, the fifth the data write `a0:797e1f00:00ff0100:8:0` (pins $79, address 7e1f00, value
#                00 with has_value and driven set, cost 8, stall 0); record index 4, its address edited to 7e1f01.
#   rec-value    the same record, value word 00ff0100 edited to 00ff0101: sub-field value, 00 against 01.
#   rec-count    the same step with the fifth record removed: the records column is still 5, the list has 4: rec.count a=5 b=4.
#   eof          the trace cut after 15 lines keeps steps 0 to 11 (12 steps); step 12 is the first missing step, its clock is 296 (step 12 is
#                the STA of pair 3: pair 3 starts at 112 + 168 = 280, LDA 280 to 296). A trace with the footer removed ends after step 15:
#                the first missing line is the footer at step index 16. Footer ticks edited from 408 to 409.
#   shift        an event at clock T is applied at the first bus access whose END is at or after T (snes_settle_events(s, start + cost) at
#                every bus read and write, c/core/sys.c). Step 5 is LDA #$00 from 112: opcode fetch 112 to 120, operand fetch 120 to 128, so
#                its end clock is c_5 = 128 and its last access ends there. An event at 128 is applied inside step 5 (events column 1 in
#                the step 5 line); an event at 129 is not (the next access ends at 136, step 6), so the step 5 line shows events 0. First
#                divergence: step 5, clock 112 (its start), field events, a=1 (event at 128) b=0 (event at 129). Step 6 is STA long from 128:
#                its first access ends at 136, so an event at 130 or at 131 is applied at that same access, in step 6, and no column of any
#                step line differs: SAME. The two recordings differ, so the identity line differs in recording_sha256 only and one NOTE
#                line is printed first. This holds with the state hash switched off (--trace-hash-every 1000000, no chunk end is hashed);
#                with the hash on, the chunk-end line of step 15 differs in state_sha256 (the machine state holds the event time), which
#                the shift-hashed scenario asserts by shape because a SHA-256 is not derivable by hand.
#   bounds       (plan 11-09, verifier W5; the reader keeps TD_LINE_LIMIT = 8192 bytes of line plus the LF, at most 32 records)
#                refuse-line-8192: step 3's line (file line 7) padded with `f` to exactly 8192 bytes before the LF is READ whole, so the
#                refusal is the syntax of the (now overlong) last record, stderr `rec column`; refuse-line-8193: 8193 bytes, one more than the
#                limit, refused by the line reader, stderr `line too long`; both print REFUSED: trace.syntax, exit 2. refuse-no-lf: the
#                footer line without its LF is refused (stderr `no line feed`), never read as the end of the file. refuse-33-records:
#                step 6's record list holding 33 records is refused (stderr `rec column`); accept-32-records: 32 records (the limit) read
#                and compared with itself give SAME lines=16. refuse-ovf: the ovf column of step 3 edited to 2 (only 0 and 1 exist).
#                refuse-identity-eq: the identity field `profile=...` edited to `profile:...` is refused (stderr `identity line`).
#   record       step 6 record 4 is `a0:797e1f00:00ff0100:8:0`: t_start a0, w0 797e1f00 (pin 79, address 7e1f00), w1 00ff0100 (value 00,
#                has_value 1 from bit 8, w1_other bits 9 to 15 = 00, driven ff from bits 16 to 23, latch 00 from bits 24 to 31), cost 8, stall 0.
#                One edit per sub-field, in the tool's check order: t_start a1 (a=a0 b=a1); pin 71 (a=79 b=71); w1 00ff0300 sets bit 9, so
#                w1_other 01 against 00 and nothing earlier differs (value, has_value unchanged); w1 00ff0000 clears bit 8: has_value a=1 b=0;
#                00fe0100: driven a=ff b=fe; 01ff0100: latch a=00 b=01; cost 9 (a=8 b=9); stall 1 (a=0 b=1).
#   bytes        snapshot file = 64 header bytes, payload 528408 bytes at file offset 64 (consumer/trace.h, include/superfriendo/superfriendo.h), 4 trailer
#                bytes at 528472. Payload sections (consumer/state_layout.h, hand-counted in its header): ppu_registers at 246372 for 48
#                bytes ends before 246420, where vram starts. File offsets: last byte of ppu_registers 64 + 246419 = 246483 (byte+47), first
#                byte of vram 64 + 246420 = 246484 (byte+0), last header byte 63, first payload byte 64 (clock_block byte+0), trailer
#                start 64 + 528408 = 528472. A copy cut to 528470 bytes differs in length only. A file of 1048577 bytes is over the cap.
#
# --control: builds only the two real traces and the planted-clock copy (not the other inputs: the default run covers every scenario against
# the clean tool), checks that the clean tool passes same and digit-clock, builds a planted tool whose column loop stops after the first
# column (so a changed clock is never seen), requires the digit-clock scenario to fail for it, and ends with exactly `FAIL-REASON: trace.diff-misses` (exit 1).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

MUTANTS_TSV=checks/trace-diff-mutants.tsv
CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: trace-diff.sh [--control]" >&2; exit 2 ;;
esac

# The declared scenarios; the preflight requires a function scn_NAME for each (dashes become underscores) and no other scn_ function.
SCENARIOS="same digit-step digit-clock rec-addr rec-value rec-count eof-b eof-a eof-footer footer-diff shift-diverge shift-same shift-hashed
refuse-version refuse-columns refuse-cols-short refuse-cols-long refuse-hex-g refuse-hex-upper refuse-long refuse-nul refuse-empty
refuse-open refuse-after-footer usage bytes-same bytes-vram bytes-prev bytes-header bytes-payload-first bytes-trailer bytes-length bytes-size
refuse-line-8192 refuse-line-8193 refuse-no-lf refuse-33-records accept-32-records rec-pin rec-w1-other rec-has-value rec-driven rec-latch
rec-cost rec-stall rec-tstart refuse-ovf refuse-identity-eq"

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
TOOL="$CHECK_OUT/consumer-build/superfriendo-trace-diff"
S0_DIR="$CHECK_OUT/fixtures/s0"
REUSE=0
current_row_pass() {
  [ -n "${CHECK_RUN_ID:-}" ] && [ -f "${CHECK_RESULTS:-}" ] && \
    awk -F'\t' -v run="$CHECK_RUN_ID" -v id="$1" \
      '$1 == run && $2 == id && $3 == "PASS" && $4 == 0 && $8 == "PASS" { found = 1 }
       END { exit !found }' "$CHECK_RESULTS"
}
if [ -n "${CHECK_RUN_ID:-}" ] && [ -n "${CHECK_TREE_SHA256:-}" ] && \
   current_row_pass gen-l0-repro && current_row_pass build-relocate && current_row_pass s0-source; then
  CURRENT_TREE=$(/bin/bash scripts/tree-hash.sh) || exit 2
  if [ "${CURRENT_TREE%% *}" = "$CHECK_TREE_SHA256" ] && \
     [ -x "$REPLAY" ] && [ -x "$TOOL" ] && [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-pass.sfc" ]; then
    S0_DIR="$CHECK_OUT/fixtures/s0-source/run-a"
    REUSE=1
  fi
fi
# Standalone development only: reuse a build that already exists under CHECK_OUT when the tool is newer than its source. Never used in the
# lane (CHECK_RUN_ID set), and it says so on the first output line.
if [ "$REUSE" = 0 ] && [ -z "${CHECK_RUN_ID:-}" ] && [ "${TRACE_DIFF_REUSE_BUILD:-0}" = 1 ] && \
   [ -x "$REPLAY" ] && [ -x "$TOOL" ] && [ "$TOOL" -nt consumer/trace_diff.c ] && [ -s "$S0_DIR/diag-s0-pass.sfc" ]; then
  echo "trace-diff: reusing the existing build under $CHECK_OUT (TRACE_DIFF_REUSE_BUILD=1, standalone only)"
  REUSE=1
fi
if [ "$REUSE" = 0 ]; then
  if [ -n "${CHECK_RUN_ID:-}" ]; then
    echo "ENV: the lane prerequisites (gen-l0-repro, build-relocate, s0-source) are not current for this run" >&2
    exit 2
  fi
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh || exit $?
  /bin/bash scripts/gen-s0.sh "$S0_DIR" || exit 2
  CHECK_OUT="$CHECK_OUT" CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/build-relocate.sh || exit $?
fi
PASS_IMG="$S0_DIR/diag-s0-pass.sfc"
PROFILE="$CHECK_OUT/prefix-moved/share/superfriendo/profiles/s0-ntsc-lorom.profile"

# ---- preflight: cheap deterministic setup mistakes, before any costly work ----
preflight() {
  local name fn
  /bin/bash -n "$0" || { echo "FAIL-REASON: trace.preflight script syntax"; return 1; }
  [ -x "$REPLAY" ] && [ -x "$TOOL" ] && [ -s "$PASS_IMG" ] && [ -s "$PROFILE" ] || {
    echo "ENV: runner, trace-diff tool, S0 image or profile record missing under $CHECK_OUT" >&2; return 2; }
  # the section table anchors, hand-counted (see the bytes derivation above), read from the checked-in table
  awk '
    /^    \{"/ {
      gsub(/[{}",]/, " "); name = $1; off = $2 + 0; len = $3 + 0
      if (name == "ppu_registers") { prev_end = off + len }
      if (name == "vram") vram = off
      if (name == "audio_ring") end = off + len
      n++
    }
    END { exit !(prev_end == 246420 && vram == 246420 && end == 528408 && n == 42) }
  ' consumer/state_layout.h || {
    echo "FAIL-REASON: trace.preflight section table anchors (ppu_registers end, vram start 246420, audio_ring end 528408, 42 sections) disagree with the hand count"; return 1; }
  [ "$(sed -n 's/^#define TRACE_PAYLOAD_BYTES \([0-9]*\)u.*/\1/p' consumer/trace.h)" = 528408 ] &&
    [ "$(sed -n 's/^#define TRACE_PAYLOAD_OFFSET \([0-9]*\)u.*/\1/p' consumer/trace.h)" = 64 ] || {
    echo "FAIL-REASON: trace.preflight payload slice constants disagree with the derived 64 + 528408 + 4 = 528476"; return 1; }
  for name in $SCENARIOS; do
    fn="scn_$(printf '%s' "$name" | tr '-' '_')"
    [ "$(type -t "$fn")" = function ] || { echo "FAIL-REASON: trace.preflight scenario $name has no function $fn"; return 1; }
  done
  for fn in $(sed -n 's/^scn_\([a-z_]*\)() {.*/\1/p' "$0" | tr '_' '-'); do
    case " $(echo $SCENARIOS) " in *" $fn "*) ;; *) echo "FAIL-REASON: trace.preflight implemented scenario $fn is not declared"; return 1 ;; esac
  done
  [ -s "$MUTANTS_TSV" ] || { echo "FAIL-REASON: trace.preflight $MUTANTS_TSV is missing"; return 1; }
  awk -F'\t' -v scenarios="$(echo $SCENARIOS)" '
    BEGIN { n = split(scenarios, sc, " "); for (i = 1; i <= n; i++) known[sc[i]] = 1 }
    /^#/ || /^$/ { next }
    { rows++
      if (NF != 4 || $1 == "" || $2 == "" || $3 == "" || $4 == "" || $2 == $3 || ($1 in ids)) { print "row " NR ": malformed, empty or duplicate"; bad = 1; next }
      ids[$1] = 1
      m = split($4, ex, ",")
      for (i = 1; i <= m; i++) if (!(ex[i] in known)) { print "row " NR ": unknown scenario " ex[i]; bad = 1 }
    }
    END { exit (bad || rows < 5) }' "$MUTANTS_TSV" || {
    echo "FAIL-REASON: trace.preflight $MUTANTS_TSV has a malformed row, an unknown scenario or fewer than 5 mutants"; return 1; }
  return 0
}

# ---- helpers ----
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
  else echo "ENV: no sha256 tool" >&2; exit 2; fi
}
mkrec() {  # mkrec STEM CONTENT END [AT STATE]... : an original recording bound to CONTENT
  local stem=$1 content=$2 end=$3 digest size
  shift 3
  digest=$(sha256_of "$content") || exit 2
  size=$(wc -c < "$content" | tr -d '[:space:]')
  printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=%s\n---\n' \
    "$digest" "$size" "$end" > "$WORK/$stem.xkqr" || exit 2
  while [ "$#" -ge 2 ]; do
    printf 'at=%s port=0 state=%s\n' "$1" "$2" >> "$WORK/$stem.xkqr" || exit 2
    shift 2
  done
}
runtrace() {  # runtrace STEM [ARGS...] : trace of recording STEM into STEM.trace with the lane's runner
  local stem=$1
  shift
  rm -f "$WORK/$stem.trace"
  ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS_IMG" --recording "$WORK/$stem.xkqr" --profile s0-ntsc-lorom \
    --trace "$WORK/$stem.trace" "$@" > "$WORK/$stem.log" 2>&1 || {
    grep -m1 -E '^(FAIL-REASON|REFUSED)' "$WORK/$stem.log"
    echo "FAIL-REASON: trace.diff-input the runner failed for $stem (log $WORK/$stem.log)"; exit 1; }
}
edit_line() {  # edit_line SRC LINE OLD NEW DST : replace the first literal OLD in line LINE (awk -v turns \t into TAB), else ENV
  awk -v n="$2" -v old="$3" -v new="$4" '
    NR == n { i = index($0, old); if (i == 0) bad = 1; else $0 = substr($0, 1, i - 1) new substr($0, i + length(old)) }
    { print }
    END { if (bad) exit 3 }' "$1" > "$5" || { echo "ENV: edit_line found no '$3' in line $2 of ${1##*/}" >&2; exit 2; }
  ! cmp -s "$1" "$5" || { echo "ENV: edit_line changed nothing ($3 in line $2)" >&2; exit 2; }
}
plant_byte() {  # plant_byte SRC DST OFFSET : copy with the byte at OFFSET set to 0xa5 (which the original must not hold)
  local orig
  orig=$(od -An -tx1 -j "$3" -N1 "$1" | tr -d ' \n')
  [ "$orig" != a5 ] || { echo "ENV: the byte at $3 already is a5" >&2; exit 2; }
  cp "$1" "$2" || exit 2
  printf '\245' | dd of="$2" bs=1 seek="$3" conv=notrunc 2>/dev/null || exit 2
}
byte_at() { od -An -tx1 -j "$2" -N1 "$1" | tr -d ' \n'; }

# ---- scenarios: each calls expect with the hand-written output text ----
SFAILS=""
ERRDIR=""   # where `expect` keeps stderr; the mutant sweep gives each variant its own directory (set in main)
fail_scn() { SFAILS="$SFAILS $1"; echo "scenario $1 FAILED: $2"; }
expect() {  # expect NAME RC OUT ARGS... : stdout (all lines) and exit status of the tool under test
  local name=$1 want_rc=$2 want_out=$3 got rc
  shift 3
  got=$(ASAN_OPTIONS=abort_on_error=1 "$TOOL" "$@" 2>"$ERRDIR/stderr.$name")
  rc=$?
  if [ "$rc" != "$want_rc" ] || [ "$got" != "$want_out" ]; then
    fail_scn "$name" "exit $rc (expected $want_rc), output '$got' (expected '$want_out')"
  fi
}
expect_err() {  # expect_err NAME RC OUT ERRTEXT ARGS... : as expect, and stderr must contain ERRTEXT (the refusal's own reason)
  local name=$1 want_rc=$2 want_out=$3 want_err=$4 got rc
  shift 4
  got=$(ASAN_OPTIONS=abort_on_error=1 "$TOOL" "$@" 2>"$ERRDIR/stderr.$name")
  rc=$?
  if [ "$rc" != "$want_rc" ] || [ "$got" != "$want_out" ]; then
    fail_scn "$name" "exit $rc (expected $want_rc), output '$got' (expected '$want_out')"
  elif ! grep -Fq "$want_err" "$ERRDIR/stderr.$name"; then
    fail_scn "$name" "stderr '$(head -n 1 "$ERRDIR/stderr.$name")' does not contain '$want_err'"
  fi
}
nl() { printf '%s\n%s' "$1" "$2"; }

scn_same() { expect same 0 'SAME lines=16' "$WORK/a.trace" "$WORK/a2.trace"; }
scn_digit_step() { expect digit-step 1 'DIVERGE step=7 clock=168 field=step a=7 b=8' "$WORK/a.trace" "$WORK/x-step.trace"; }
scn_digit_clock() { expect digit-clock 1 'DIVERGE step=10 clock=240 field=clock a=240 b=241' "$WORK/a.trace" "$WORK/x-clock.trace"; }
scn_rec_addr() { expect rec-addr 1 'DIVERGE step=6 clock=128 field=rec[4].addr a=7e1f00 b=7e1f01' "$WORK/a.trace" "$WORK/x-addr.trace"; }
scn_rec_value() { expect rec-value 1 'DIVERGE step=6 clock=128 field=rec[4].value a=00 b=01' "$WORK/a.trace" "$WORK/x-value.trace"; }
scn_rec_count() { expect rec-count 1 'DIVERGE step=6 clock=128 field=rec.count a=5 b=4' "$WORK/a.trace" "$WORK/x-count.trace"; }
scn_eof_b() { expect eof-b 1 'DIVERGE step=12 clock=296 field=eof a=present b=eof' "$WORK/a.trace" "$WORK/x-cut.trace"; }
scn_eof_a() { expect eof-a 1 'DIVERGE step=12 clock=296 field=eof a=eof b=present' "$WORK/x-cut.trace" "$WORK/a.trace"; }
scn_eof_footer() { expect eof-footer 1 'DIVERGE step=16 clock=- field=eof a=footer b=eof' "$WORK/a.trace" "$WORK/x-nofooter.trace"; }
scn_footer_diff() { expect footer-diff 1 'DIVERGE step=16 clock=- field=footer.ticks a=408 b=409' "$WORK/a.trace" "$WORK/x-footer.trace"; }
scn_shift_diverge() {
  expect shift-diverge 1 "$(nl 'NOTE identity recording_sha256 differs' 'DIVERGE step=5 clock=112 field=events a=1 b=0')" \
    "$WORK/e128.trace" "$WORK/e129.trace"
}
scn_shift_same() {
  expect shift-same 0 "$(nl 'NOTE identity recording_sha256 differs' 'SAME lines=16')" "$WORK/e130.trace" "$WORK/e131.trace"
}
scn_shift_hashed() {  # the same shift with the chunk-end state hash on: step 15 differs in state_sha256 (shape only, a SHA-256 is not derivable)
  local got rc first second
  got=$(ASAN_OPTIONS=abort_on_error=1 "$TOOL" "$WORK/h130.trace" "$WORK/h131.trace" 2>/dev/null)
  rc=$?
  first=$(printf '%s\n' "$got" | sed -n 1p)
  second=$(printf '%s\n' "$got" | sed -n 2p)
  case "$second" in
    'DIVERGE step=15 clock=392 field=state_sha256 a='*' b='*)
      [ "$rc" = 1 ] && [ "$first" = 'NOTE identity recording_sha256 differs' ] && [ "$(printf '%s\n' "$got" | wc -l | tr -d ' ')" = 2 ] && return 0 ;;
  esac
  fail_scn shift-hashed "exit $rc, output '$got'"
}
scn_refuse_version() { expect refuse-version 2 'REFUSED: trace.version' "$WORK/a.trace" "$WORK/x-version.trace"; }
scn_refuse_columns() { expect refuse-columns 2 'REFUSED: trace.columns' "$WORK/a.trace" "$WORK/x-columns.trace"; }
scn_refuse_cols_short() { expect refuse-cols-short 2 'REFUSED: trace.syntax' "$WORK/a.trace" "$WORK/x-short.trace"; }
scn_refuse_cols_long() { expect refuse-cols-long 2 'REFUSED: trace.syntax' "$WORK/a.trace" "$WORK/x-long.trace"; }
scn_refuse_hex_g() { expect refuse-hex-g 2 'REFUSED: trace.syntax' "$WORK/a.trace" "$WORK/x-hexg.trace"; }
scn_refuse_hex_upper() { expect refuse-hex-upper 2 'REFUSED: trace.syntax' "$WORK/a.trace" "$WORK/x-hexup.trace"; }
scn_refuse_long() { expect refuse-long 2 'REFUSED: trace.syntax' "$WORK/a.trace" "$WORK/x-overlong.trace"; }
scn_refuse_nul() { expect refuse-nul 2 'REFUSED: trace.syntax' "$WORK/a.trace" "$WORK/x-nul.trace"; }
scn_refuse_empty() { expect refuse-empty 2 'REFUSED: trace.version' "$WORK/a.trace" "$WORK/x-empty.trace"; }
scn_refuse_open() { expect refuse-open 2 'REFUSED: trace.open' "$WORK/a.trace" "$WORK/no-such-file.trace"; }
scn_refuse_after_footer() { expect refuse-after-footer 2 'REFUSED: trace.syntax' "$WORK/a.trace" "$WORK/x-afterfooter.trace"; }
scn_usage() { expect usage 2 '' ; }
scn_bytes_same() { expect bytes-same 0 'SAME bytes=528476' --bytes "$WORK/s20.xkqs" "$WORK/s20-copy.xkqs"; }
scn_bytes_vram() { expect bytes-vram 1 "DIVERGE offset=246484 section=vram field=byte+0 a=$(byte_at "$WORK/s20.xkqs" 246484) b=a5" --bytes "$WORK/s20.xkqs" "$WORK/y-vram.xkqs"; }
scn_bytes_prev() { expect bytes-prev 1 "DIVERGE offset=246483 section=ppu_registers field=byte+47 a=$(byte_at "$WORK/s20.xkqs" 246483) b=a5" --bytes "$WORK/s20.xkqs" "$WORK/y-prev.xkqs"; }
scn_bytes_header() { expect bytes-header 1 "DIVERGE offset=63 section=header field=byte+63 a=$(byte_at "$WORK/s20.xkqs" 63) b=a5" --bytes "$WORK/s20.xkqs" "$WORK/y-header.xkqs"; }
scn_bytes_payload_first() { expect bytes-payload-first 1 "DIVERGE offset=64 section=clock_block field=byte+0 a=$(byte_at "$WORK/s20.xkqs" 64) b=a5" --bytes "$WORK/s20.xkqs" "$WORK/y-first.xkqs"; }
scn_bytes_trailer() { expect bytes-trailer 1 "DIVERGE offset=528472 section=trailer field=byte+0 a=$(byte_at "$WORK/s20.xkqs" 528472) b=a5" --bytes "$WORK/s20.xkqs" "$WORK/y-trailer.xkqs"; }
scn_bytes_length() { expect bytes-length 1 'DIVERGE field=length a=528476 b=528470' --bytes "$WORK/s20.xkqs" "$WORK/y-cut.xkqs"; }
scn_bytes_size() { expect bytes-size 2 'REFUSED: bytes.size' --bytes "$WORK/y-big.bin" "$WORK/s20.xkqs"; }

scn_refuse_line_8192() { expect_err refuse-line-8192 2 'REFUSED: trace.syntax' 'rec column' "$WORK/a.trace" "$WORK/x-l8192.trace"; }
scn_refuse_line_8193() { expect_err refuse-line-8193 2 'REFUSED: trace.syntax' 'line too long' "$WORK/a.trace" "$WORK/x-l8193.trace"; }
scn_refuse_no_lf() { expect_err refuse-no-lf 2 'REFUSED: trace.syntax' 'no line feed' "$WORK/a.trace" "$WORK/x-nolf.trace"; }
scn_refuse_33_records() { expect_err refuse-33-records 2 'REFUSED: trace.syntax' 'rec column' "$WORK/a.trace" "$WORK/x-rec33.trace"; }
scn_accept_32_records() { expect accept-32-records 0 'SAME lines=16' "$WORK/x-rec32.trace" "$WORK/x-rec32.trace"; }
scn_rec_pin() { expect rec-pin 1 'DIVERGE step=6 clock=128 field=rec[4].pin a=79 b=71' "$WORK/a.trace" "$WORK/x-pin.trace"; }
scn_rec_w1_other() { expect rec-w1-other 1 'DIVERGE step=6 clock=128 field=rec[4].w1_other a=00 b=01' "$WORK/a.trace" "$WORK/x-w1other.trace"; }
scn_rec_has_value() { expect rec-has-value 1 'DIVERGE step=6 clock=128 field=rec[4].has_value a=1 b=0' "$WORK/a.trace" "$WORK/x-hasvalue.trace"; }
scn_rec_driven() { expect rec-driven 1 'DIVERGE step=6 clock=128 field=rec[4].driven a=ff b=fe' "$WORK/a.trace" "$WORK/x-driven.trace"; }
scn_rec_latch() { expect rec-latch 1 'DIVERGE step=6 clock=128 field=rec[4].latch a=00 b=01' "$WORK/a.trace" "$WORK/x-latch.trace"; }
scn_rec_cost() { expect rec-cost 1 'DIVERGE step=6 clock=128 field=rec[4].cost a=8 b=9' "$WORK/a.trace" "$WORK/x-cost.trace"; }
scn_rec_stall() { expect rec-stall 1 'DIVERGE step=6 clock=128 field=rec[4].stall a=0 b=1' "$WORK/a.trace" "$WORK/x-stall.trace"; }
scn_rec_tstart() { expect rec-tstart 1 'DIVERGE step=6 clock=128 field=rec[4].t_start a=a0 b=a1' "$WORK/a.trace" "$WORK/x-tstart.trace"; }
scn_refuse_ovf() { expect_err refuse-ovf 2 'REFUSED: trace.syntax' 'ovf column' "$WORK/a.trace" "$WORK/x-ovf.trace"; }
scn_refuse_identity_eq() { expect_err refuse-identity-eq 2 'REFUSED: trace.syntax' 'identity line' "$WORK/a.trace" "$WORK/x-identity.trace"; }

run_scenarios() {  # run_scenarios TOOL [LIST] : the declared scenarios (or the scenarios of LIST) against TOOL; failures accumulate in SFAILS
  local name
  TOOL=$1
  SFAILS=""
  for name in ${2:-$SCENARIOS}; do
    "scn_$(printf '%s' "$name" | tr '-' '_')"
  done
}

# ---- inputs: two real traces from the lane's runner, then edited copies ----
make_inputs_base() {  # the two real traces and the planted-clock copy: all the --control needs
  mkrec s400 "$PASS_IMG" 400
  runtrace s400 --trace-hash-every 1
  cp "$WORK/s400.trace" "$WORK/a.trace" || exit 2
  mkrec s400b "$PASS_IMG" 400
  runtrace s400b --trace-hash-every 1
  cp "$WORK/s400b.trace" "$WORK/a2.trace" || exit 2
  [ "$(wc -l < "$WORK/a.trace" | tr -d ' ')" = 20 ] || { echo "FAIL-REASON: trace.diff-input the base trace has not the derived 20 lines (3 header, 16 steps, footer)"; exit 1; }
  edit_line "$WORK/a.trace" 14 $'10\t240\t' $'10\t241\t' "$WORK/x-clock.trace"
}
make_inputs() {
  local pad=0a52 n
  make_inputs_base
  for n in 128 129 130 131; do
    mkrec "e$n" "$PASS_IMG" 400 "$n" "$pad"
    runtrace "e$n" --trace-hash-every 1000000
    case "$n" in
      130|131) mkrec "h$n" "$PASS_IMG" 400 "$n" "$pad"; runtrace "h$n" --trace-hash-every 1 ;;
    esac
  done
  edit_line "$WORK/a.trace" 11 $'7\t168\t' $'8\t168\t' "$WORK/x-step.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:' 'a0:797e1f01:' "$WORK/x-addr.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:00ff0100:' 'a0:797e1f00:00ff0101:' "$WORK/x-value.trace"
  edit_line "$WORK/a.trace" 10 ',a0:797e1f00:00ff0100:8:0' '' "$WORK/x-count.trace"
  head -n 15 "$WORK/a.trace" > "$WORK/x-cut.trace" || exit 2
  head -n 19 "$WORK/a.trace" > "$WORK/x-nofooter.trace" || exit 2
  edit_line "$WORK/a.trace" 20 'ticks=408' 'ticks=409' "$WORK/x-footer.trace"
  edit_line "$WORK/a.trace" 1 'superfriendo-trace-v0' 'superfriendo-trace-v1' "$WORK/x-version.trace"
  edit_line "$WORK/a.trace" 3 $'clock\t' $'clk\t' "$WORK/x-columns.trace"
  awk -F'\t' 'NR == 7 { s = $1; for (i = 2; i <= 10; i++) s = s "\t" $i; print s; next } { print }' "$WORK/a.trace" > "$WORK/x-short.trace" || exit 2
  awk 'NR == 7 { print $0 "\textra"; next } { print }' "$WORK/a.trace" > "$WORK/x-long.trace" || exit 2
  edit_line "$WORK/a.trace" 10 '797e1f00' '797e1g00' "$WORK/x-hexg.trace"
  edit_line "$WORK/a.trace" 10 '88:72008008:00ff0100' '88:72008008:00fF0100' "$WORK/x-hexup.trace"
  awk 'NR == 7 { pad = sprintf("%9000s", ""); gsub(/ /, "f", pad); print $0 pad; next } { print }' "$WORK/a.trace" > "$WORK/x-overlong.trace" || exit 2
  { head -n 6 "$WORK/a.trace"; printf '3\0\n'; tail -n +8 "$WORK/a.trace"; } > "$WORK/x-nul.trace" || exit 2
  : > "$WORK/x-empty.trace" || exit 2
  { cat "$WORK/a.trace"; printf 'extra\n'; } > "$WORK/x-afterfooter.trace" || exit 2
  # the bound inputs (plan 11-09): padded lines of exactly 8192 and 8193 bytes, a footer without its LF, 33 and 32 records, ovf=2, identity without `=`
  awk 'NR == 7 { pad = sprintf("%" (8192 - length($0)) "s", ""); gsub(/ /, "f", pad); print $0 pad; next } { print }' "$WORK/a.trace" > "$WORK/x-l8192.trace" || exit 2
  awk 'NR == 7 { pad = sprintf("%" (8193 - length($0)) "s", ""); gsub(/ /, "f", pad); print $0 pad; next } { print }' "$WORK/a.trace" > "$WORK/x-l8193.trace" || exit 2
  [ "$(sed -n 7p "$WORK/x-l8192.trace" | wc -c | tr -d ' ')" = 8193 ] && [ "$(sed -n 7p "$WORK/x-l8193.trace" | wc -c | tr -d ' ')" = 8194 ] || {
    echo "FAIL-REASON: trace.diff-input the padded lines are not 8192 and 8193 bytes (plus the LF)"; exit 1; }
  head -c "$(( $(wc -c < "$WORK/a.trace" | tr -d ' ') - 1 ))" "$WORK/a.trace" > "$WORK/x-nolf.trace" || exit 2
  for n in 32 33; do
    awk -F'\t' -v OFS='\t' -v n="$n" 'NR == 10 { r = "a0:797e1f00:00ff0100:8:0"; l = r; for (i = 2; i <= n; i++) l = l "," r; $11 = l; print; next } { print }' \
      "$WORK/a.trace" > "$WORK/x-rec$n.trace" || exit 2
  done
  awk -F'\t' -v OFS='\t' 'NR == 7 { $8 = "2"; print; next } { print }' "$WORK/a.trace" > "$WORK/x-ovf.trace" || exit 2
  edit_line "$WORK/a.trace" 2 'profile=s0-ntsc-lorom' 'profile:s0-ntsc-lorom' "$WORK/x-identity.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:00ff0100:8:0' 'a1:797e1f00:00ff0100:8:0' "$WORK/x-tstart.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:' 'a0:717e1f00:' "$WORK/x-pin.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:00ff0100:' 'a0:797e1f00:00ff0300:' "$WORK/x-w1other.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:00ff0100:' 'a0:797e1f00:00ff0000:' "$WORK/x-hasvalue.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:00ff0100:' 'a0:797e1f00:00fe0100:' "$WORK/x-driven.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:00ff0100:' 'a0:797e1f00:01ff0100:' "$WORK/x-latch.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:00ff0100:8:0' 'a0:797e1f00:00ff0100:9:0' "$WORK/x-cost.trace"
  edit_line "$WORK/a.trace" 10 'a0:797e1f00:00ff0100:8:0' 'a0:797e1f00:00ff0100:8:1' "$WORK/x-stall.trace"
  cmp -s "$WORK/a.trace" "$WORK/a2.trace" || { echo "FAIL-REASON: trace.diff-input two traces of one recording differ"; exit 1; }
  # the snapshot: the normal run of the lane's PASS recording, one snapshot at chunk 20 (checks/trace-determinism.sh uses the same run)
  mkrec long110 "$PASS_IMG" 110000 47352 "$pad"
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\n' > "$WORK/pad.expect" || exit 2
  ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS_IMG" --recording "$WORK/long110.xkqr" --expect "$WORK/pad.expect" \
    --profile-record "$PROFILE" --output-dir "$WORK/normal" --snapshot-at 20 --snapshot-out "$WORK/s20.xkqs" > "$WORK/normal.log" 2>&1 || {
    grep -E '^(FAIL-REASON|REFUSED|ASSERT-FAIL)' "$WORK/normal.log" | head -n 5
    echo "FAIL-REASON: trace.diff-input the normal run failed (log $WORK/normal.log)"; exit 1; }
  [ "$(wc -c < "$WORK/s20.xkqs" | tr -d ' ')" = 528476 ] || { echo "FAIL-REASON: trace.diff-input the snapshot is not 528476 bytes"; exit 1; }
  cp "$WORK/s20.xkqs" "$WORK/s20-copy.xkqs" || exit 2
  plant_byte "$WORK/s20.xkqs" "$WORK/y-vram.xkqs" 246484
  plant_byte "$WORK/s20.xkqs" "$WORK/y-prev.xkqs" 246483
  plant_byte "$WORK/s20.xkqs" "$WORK/y-header.xkqs" 63
  plant_byte "$WORK/s20.xkqs" "$WORK/y-first.xkqs" 64
  plant_byte "$WORK/s20.xkqs" "$WORK/y-trailer.xkqs" 528472
  head -c 528470 "$WORK/s20.xkqs" > "$WORK/y-cut.xkqs" || exit 2
  head -c 1048577 /dev/zero > "$WORK/y-big.bin" || exit 2
}

# ---- tool mutants and the control: edited temp copies of consumer/trace_diff.c, built plain (no sanitizer) in a temp directory ----
count_occurrences() {  # count_occurrences FILE TEXT : exact, literal
  awk -v old="$2" 'BEGIN { n = 0 } { s = $0; while ((i = index(s, old)) > 0) { n++; s = substr(s, i + length(old)) } } END { print n }' "$1"
}
apply_edit() {  # apply_edit FILE OLD NEW : exactly one occurrence of OLD else ENV (the source drifted); the file must change
  local n
  n=$(count_occurrences "$1" "$2") || exit 2
  [ "$n" = 1 ] || { echo "ENV: edit text found $n times in ${1##*/} (the source drifted): $2" >&2; exit 2; }
  awk -v old="$2" -v new="$3" '{ i = index($0, old); if (i > 0) print substr($0, 1, i - 1) new substr($0, i + length(old)); else print $0 }' "$1" > "$1.new" || exit 2
  if cmp -s "$1" "$1.new"; then rm -f "$1.new"; return 1; fi
  mv "$1.new" "$1" || exit 2
}
build_variant() {  # build_variant NAME OLD NEW : DIR/superfriendo-trace-diff from a copy of the tool source with the one edit; prints the directory
  local d="$VARROOT/$1"
  mkdir -p "$d/consumer" || exit 2
  cp consumer/trace_diff.c consumer/state_layout.h "$d/consumer/" || exit 2
  apply_edit "$d/consumer/trace_diff.c" "$2" "$3" || { echo "FAIL-REASON: trace.control-misapplied the $1 edit did not change the tool source"; exit 1; }
  /usr/bin/cc -std=c17 -O0 -Wall -fwrapv -I"$d/consumer" -o "$d/superfriendo-trace-diff" "$d/consumer/trace_diff.c" > "$d/build.log" 2>&1 || {
    tail -n 8 "$d/build.log" >&2; echo "FAIL-REASON: trace.mutant-build the $1 variant does not compile"; exit 1; }
  printf '%s' "$d/superfriendo-trace-diff"
}
sorted_set() {  # sorted_set LIST : a comma or space separated list as one sorted, space separated line
  printf '%s\n' "$1" | tr ', ' '\n\n' | grep -v '^$' | sort | tr '\n' ' '
}
sweep() {  # every row of the mutant table: it must fail exactly its declared scenarios (the variants are compiled in parallel first)
  local id old new want got bad="" n=0 pids="" pid
  while IFS=$'\t' read -r id old new want; do
    case "$id" in ""|\#*) continue ;; esac
    build_variant "m-$id" "$old" "$new" > "$VARROOT/$id.path" &
    pids="$pids $!"
  done < "$MUTANTS_TSV"
  for pid in $pids; do
    wait "$pid" || exit $?
  done
  # the variants run their scenario lists in parallel (each in its own subshell with its own stderr directory); results are read in table order
  while IFS=$'\t' read -r id old new want; do
    case "$id" in ""|\#*) continue ;; esac
    mkdir -p "$VARROOT/err-$id" || exit 2
    ( ERRDIR="$VARROOT/err-$id"; run_scenarios "$(cat "$VARROOT/$id.path")" > "$WORK/sweep-$id.out" 2>&1; printf '%s' "$SFAILS" > "$VARROOT/$id.fails" ) &
  done < "$MUTANTS_TSV"
  wait
  while IFS=$'\t' read -r id old new want; do
    case "$id" in ""|\#*) continue ;; esac
    [ -f "$VARROOT/$id.fails" ] || { echo "FAIL-REASON: trace.mutant-run the $id variant produced no result"; exit 1; }
    SFAILS=$(cat "$VARROOT/$id.fails")
    got=$(sorted_set "$SFAILS")
    want=$(sorted_set "$want")
    n=$((n + 1))
    if [ "$got" = "$want" ]; then
      echo "mutant $id: failed exactly the declared scenarios: $got"
    else
      echo "mutant $id: failed '$got' but declared '$want'"
      bad="$bad $id"
    fi
  done < "$MUTANTS_TSV"
  TOOL=$REAL_TOOL
  [ -z "$bad" ] || { echo "FAIL-REASON: trace.mutant-mismatch mutants whose failing set differs from the declaration:$bad"; exit 1; }
  echo "mutant sweep: $n mutants, each failed exactly its declared scenario set"
}
control_passed() { echo "FAIL-REASON: trace.control-passed $1"; exit 1; }

# ---- main ----
preflight
rc=$?
[ "$rc" = 0 ] || exit "$rc"
WORK=$(mktemp -d "$CHECK_OUT/trace-diff.XXXXXX") || exit 2
cleanup() { [ "${KEEP:-0}" = 1 ] || rm -rf "$WORK"; }
trap 'rc=$?; [ "$rc" = 0 ] || echo "trace-diff: work files kept at $WORK" >&2; [ "$rc" != 0 ] || cleanup' EXIT

REAL_TOOL=$TOOL
ERRDIR=$WORK
VARROOT="$WORK/variants"
mkdir -p "$VARROOT" || exit 2
if [ "$CONTROL" = 0 ]; then
  make_inputs
  run_scenarios "$REAL_TOOL"
else
  make_inputs_base
  run_scenarios "$REAL_TOOL" "same digit-clock"
fi
if [ "$CONTROL" = 0 ]; then
  if [ -n "$SFAILS" ]; then
    echo "FAIL-REASON: trace.diff-scenarios scenarios failed:$SFAILS"
    exit 1
  fi
  echo "scenarios: all $(echo $SCENARIOS | wc -w | tr -d ' ') passed"
  sweep
  echo "TRACE-DIFF ok scenarios=$(echo $SCENARIOS | wc -w | tr -d ' ') mutants=$(grep -vc -e '^#' -e '^$' "$MUTANTS_TSV")"
  exit 0
fi

# ---- --control: the clean tool passes, a tool that stops comparing after the first column must fail the planted-digit scenario ----
[ -z "$SFAILS" ] || { echo "FAIL-REASON: trace.control-baseline the clean tool fails scenarios:$SFAILS"; exit 1; }
echo "control baseline: the clean tool passes the scenarios the control uses (same, digit-clock)"
planted=$(build_variant planted-first-column-only 'col = 0u; col < 10u;' 'col = 0u; col < 1u;') || exit $?
run_scenarios "$planted" "digit-clock" > "$WORK/planted.out" 2>&1
case " $SFAILS " in
  *" digit-clock "*) echo "control planted-first-column-only: caught by scenario digit-clock (all failed:$SFAILS)" ;;
  *) cat "$WORK/planted.out"; control_passed "planted-first-column-only: expected scenario digit-clock to fail, failed:${SFAILS:- none}" ;;
esac
trap - EXIT
cleanup
echo "FAIL-REASON: trace.diff-misses"
exit 1
