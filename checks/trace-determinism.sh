#!/bin/bash
# checks/trace-determinism.sh - DBG-01 trace mode of the installed-shape runner (plan 11-06).
#
# What it proves, for the original diag-s0-pass guest only: (1) two trace runs of the same input are byte-identical; (2) the file
# is well formed (header, identity, step order, record counts, ovf marker, chunk labels, footer); (3) the first step lines equal
# text derived by hand from the guest source; (4) at every chunk end the ticks, events and frames columns equal the rows of a
# normal run of the same recording, including the chunk where a frame completes; (5) at the hashed chunk ends the state_sha256
# equals the payload hash of a --snapshot-at taken by the normal run; (6) a step with more than 32 records is marked ovf=1 and
# keeps exactly the last 32 and a step of exactly 32 is not marked; (7) a run past the step cap (and exactly at it)  is refused trace.cap and leaves no file; (8) a resumed trace is refused
# trace.resume. What it does not prove: anything about hardware, accuracy, cycle accuracy or another emulator (the trace is a
# model artifact), per-instruction behaviour (a step is one advance(1) call), traces of other guests, or the WASI target.
#
# Usage: trace-determinism.sh [--control]. Exit 0 pass, 1 failure (last line FAIL-REASON: TOKEN), 2 environment.
# --control: builds seven planted runners (two at a time) (a trace writer that drops the ovf marker, prints the step's start clock in the ticks
# column, hashes the wrong slice, and ignores the cap, marks a 32-record step, counts it in the footer, admits cap + 1 steps), requires the matching check to fail for each, and ends with exactly
# `FAIL-REASON: trace.determinism-differs` (exit 1) when every plant was caught by its own check.
#
# Hand derivation (seed 0123456789abcdef; the recording is the PASS guest, end 110000, one pad event at 47352; see
# checks/snapshot-roundtrip.sh for the 98801 first frame and the 1364-clock grid):
#   The guest (tools/gen-s0.c emit_guest) starts SEI ($78), CLD ($D8), LDX #$FF ($A2 $FF), TXS ($9A), then clears 32 report bytes
#   with LDA #$00 ($A9 $00) and STA long ($8F lo hi bank) to $7E:1F00 upward. Reset enters at $00:8000.
#   Step 0 is the reset sequence of the 65816, seven bus cycles: six accesses of 8 master clocks (slow region) and one internal
#   cycle of 6, 6*8 + 6 = 54 clocks, 7 records, kind cpu (no DMA byte), no chunk end (54 < 1364). Its record values depend on
#   the seeded power-on state, so only its columns before `chunk` are asserted.
#   Every later step is one instruction. Instruction cycle counts (65816 datasheet): SEI, CLD, TXS 2 cycles (opcode fetch, one
#   internal cycle); LDX # and LDA # 2 cycles (opcode, operand); STA long 5 cycles (opcode, three operand bytes, one data write).
#   A fetch or write in the slow region (ROM at $00:8000-$FFFF with MEMSEL 0, WRAM) costs 8 clocks; an internal cycle costs 6.
#   Pin byte (bit0 VDA, bit1 VPA, bit3 write, bits 4-6 E M X, all three set in emulation mode): opcode fetch VDA|VPA|EMX = $73,
#   operand fetch VPA|EMX = $72, internal cycle EMX = $70, data write VDA|write|EMX = $79. Value word: value | has_value $100 |
#   driven $FF0000, so a fetched byte V reads 00FF01VV; an internal cycle has no value (00000000).
#   Clock and start times: step 1 SEI starts at 54: fetch 54 (hex 36), internal 62 (3E), end 68. Step 2 CLD 68 (44), 76 (4C), end 82.
#   Step 3 LDX #$FF 82 (52), operand 90 (5A), end 98. Step 4 TXS 98 (62), 106 (6A), end 112. Step 5 LDA #$00 112 (70), 120 (78),
#   end 128. Step 6 STA $7E1F00 128 (80), 136 (88), 144 (90), 152 (98), write 160 (A0), end 168. Step 7 LDA #$00 168 (A8), 176 (B0),
#   end 184. Step 8 STA $7E1F01 184 (B8), 192 (C0), 200 (C8), 208 (D0), write 216 (D8), end 224. Addresses are $00:8000 upward
#   (an internal cycle shows the next address), the STA operands are lo, hi, bank = 00, 1F, 7E, then the write goes to 7E:1F00.
#   DMA: the guest's event transfer moves 0x1800 = 6144 bytes (fixtures/s0/diag-s0.spec), one byte per advance(1) call, so a run
#   of this length holds at least 6144 steps of kind dma (two records each); the call that starts the transfer runs the 4-cycle
#   store to $420B first, so it holds 4 + 2 = 6 records, kind mixed, and its fourth record is the write: pins $79, address 00420B.
#   Chunk ends: chunk N is progress row N-1 of the normal run (index column); chunks 20, 40, 60, 80 are hashed (K = 20), and chunk
#   73 is where the first frame completes (98801 lies in chunk 73: 72*1364 = 98208 < 98801 <= 73*1364 = 99572 for the 1364-clock
#   grid, shifted by accumulated overshoot), so chunk 80 follows a frame-stop chunk.
#   Overflow: with `--test-trace-step-units 200` a call spends 200 clocks, 25 DMA bytes at 8 clocks, 50 records, more than 32.
#   Boundaries (plan 11-09, verifier W3): with `--test-trace-step-units 128` a DMA call spends 128 clocks, 16 bytes at 8 clocks, exactly
#   32 records: the limit itself, which must print ovf=0 and must not count in the footer ovf_steps (the check is `records > 32`).
#   The step cap is tested BEFORE each step, so a run of exactly N steps passes with cap N and is refused with cap N - 1 (at the step
#   with index N - 1); N is read from the footer of the default trace and the two caps are derived from it, not typed.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
CMAKE_BUILD_PARALLEL_LEVEL=4
export CMAKE_BUILD_PARALLEL_LEVEL

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: trace-determinism.sh [--control]" >&2; exit 2 ;;
esac

# The declared checks and plants; the preflight requires a function chk_NAME for each check and plant_NAME for each plant.
CHECKS="determinism format anchor progress state-hash kinds ovf cap resume ovf-boundary cap-exact"
PLANTS="ovf-dropped ticks-from-start hash-slice cap-removed ovf-col-ge ovf-count-ge cap-gt"
# Plants added by plan 11-09 are caught by their own boundary check only, so the control runs that check alone (one or two trace runs).
SUBSET_PLANTS="ovf-col-ge ovf-count-ge cap-gt"
HASH_EVERY=20

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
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
     [ -x "$REPLAY" ] && [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-pass.sfc" ]; then
    S0_DIR="$CHECK_OUT/fixtures/s0-source/run-a"
    REUSE=1
  fi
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
  [ -x "$REPLAY" ] && [ -s "$PASS_IMG" ] && [ -s "$PROFILE" ] || {
    echo "ENV: runner, S0 image or profile record missing under $CHECK_OUT" >&2; return 2; }
  [ "$(sed -n 's/^#define TRACE_PAYLOAD_BYTES \([0-9]*\)u.*/\1/p' consumer/trace.h)" = 528408 ] &&
    [ "$(sed -n 's/^#define TRACE_PAYLOAD_OFFSET \([0-9]*\)u.*/\1/p' consumer/trace.h)" = 64 ] &&
    [ "$(sed -n 's/^#define SUPERFRIENDO_S0_SNAPSHOT_BYTES \([0-9]*\)u.*/\1/p' include/superfriendo/superfriendo.h)" = 528476 ] || {
    echo "FAIL-REASON: trace.preflight payload slice constants disagree with the derived 64 + 528408 + 4 = 528476"; return 1; }
  for name in $CHECKS; do
    fn="chk_$(printf '%s' "$name" | tr '-' '_')"
    [ "$(type -t "$fn")" = function ] || { echo "FAIL-REASON: trace.preflight check $name has no function $fn"; return 1; }
  done
  for name in $PLANTS; do
    fn="plant_$(printf '%s' "$name" | tr '-' '_')"
    [ "$(type -t "$fn")" = function ] || { echo "FAIL-REASON: trace.preflight plant $name has no function $fn"; return 1; }
  done
  for fn in $(sed -n 's/^chk_\([a-z_]*\)() {.*/\1/p' "$0" | tr '_' '-'); do
    case " $CHECKS " in *" $fn "*) ;; *) echo "FAIL-REASON: trace.preflight implemented check $fn is not declared"; return 1 ;; esac
  done
  return 0
}

# ---- helpers ----
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
  else echo "ENV: no sha256 tool" >&2; exit 2; fi
}
sha256_stdin() {
  if command -v shasum >/dev/null 2>&1; then shasum -a 256 | cut -d' ' -f1
  else sha256sum | cut -d' ' -f1; fi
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
mkexpect() {  # the guest-report expectations hand-derived for pad value 0x0a52 (s0-replay frame-red)
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\n' > "$WORK/$1.expect" || exit 2
}
# trace_run BIN OUT LOG [ARGS...] : one trace run of the 110000 recording; returns the runner's exit code
trace_run() {
  local bin=$1 out=$2 log=$3
  shift 3
  ASAN_OPTIONS=abort_on_error=1 "$bin" --content "$PASS_IMG" --recording "$WORK/long110.xkqr" --profile s0-ntsc-lorom \
    --trace "$out" "$@" > "$log" 2>&1
}
FAILS=""
fail_check() { FAILS="$FAILS $1"; echo "check $1 FAILED: $2"; }

# chunk-end payload hash of a snapshot file: domain superfriendo-state-v0 plus NUL, then bytes 64 .. 64 + 528408
payload_hash() {
  { printf 'superfriendo-state-v0\0'; tail -c +65 "$1" | head -c 528408; } | sha256_stdin
}

# ---- the checks; each takes the trace binary to test and records failures through fail_check ----
# chk_format TRACEFILE : header, identity, step order, record counts, ovf marker, chunk labels, hash schedule, footer
chk_format() {
  local msg
  msg=$(awk -F'\t' '
    function bad(m) { print "line " NR ": " m; failed = 1; exit }
    NR == 1 { if ($0 != "superfriendo-trace-v0") bad("version line"); next }
    NR == 2 {
      if (NF != 7 || $1 !~ /^content_sha256=[0-9a-f]{64}$/ || $2 !~ /^recording_sha256=[0-9a-f]{64}$/ || $3 != "profile=s0-ntsc-lorom" ||
          $4 != "chunk=1364" || $5 != "lookahead=256" || $6 !~ /^cap=[0-9]+$/ || $7 !~ /^hash_every=[0-9]+$/) bad("identity line")
      split($7, h, "="); every = h[2] + 0; next
    }
    NR == 3 { if ($0 != "step\tclock\tkind\tticks\tevents\tframes\trecords\tovf\tchunk\tstate_sha256\trec") bad("column header"); next }
    done { bad("a line after the footer") }
    $1 == "end" {
      if (NF != 5 || $2 != "steps=" step || $3 != "chunks=" chunks || $4 != "ovf_steps=" ovf_steps || $5 != "ticks=" prev) bad("footer")
      done = 1; next
    }
    {
      if (NF != 11) bad("column count " NF)
      if ($1 != step) bad("step " $1 " where " step " was expected")
      if ($2 != prev) bad("clock " $2 " is not the previous ticks " prev)
      if ($3 != "idle" && $3 != "cpu" && $3 != "dma" && $3 != "mixed") bad("kind " $3)
      if ($4 + 0 <= $2 + 0) bad("ticks do not advance")
      if ($7 !~ /^[0-9]+$/ || $8 != (($7 + 0 > 32) ? 1 : 0)) bad("ovf marker " $8 " for " $7 " records")
      n = ($11 == "-") ? 0 : split($11, r, ",")
      want = ($7 + 0 > 32) ? 32 : $7 + 0
      if (n != want) bad("rec list has " n " entries, " want " expected")
      for (i = 1; i <= n; i++) if (r[i] !~ /^[0-9a-f]+:[0-9a-f]{8}:[0-9a-f]{8}:[0-9a-f]+:[0-9a-f]+$/) bad("record syntax " r[i])
      if ($9 != "-") {
        chunks++
        if ($9 != chunks) bad("chunk label " $9 " where " chunks " was expected")
        if (every > 0 && chunks % every == 0) { if ($10 !~ /^[0-9a-f]{64}$/) bad("missing state hash at chunk " chunks) }
        else if ($10 != "-") bad("unscheduled state hash at chunk " chunks)
      } else if ($10 != "-") bad("state hash inside a chunk")
      if ($7 + 0 > 32) ovf_steps++
      prev = $4; step++
    }
    BEGIN { step = 0; prev = 0; chunks = 0; ovf_steps = 0; done = 0 }
    END { if (!failed && !done) print "no footer line" }
  ' "$1")
  [ -z "$msg" ]
  local rc=$?
  [ "$rc" = 0 ] || FORMAT_MSG=$msg
  return $rc
}

chk_determinism() {  # chk_determinism BIN : two trace runs of one input are byte-identical (cmp)
  local bin=$1 a="$WORK/$TAG-det-a.trace" b="$WORK/$TAG-det-b.trace"
  rm -f "$a" "$b"
  trace_run "$bin" "$a" "$WORK/$TAG-det-a.log" --trace-hash-every "$HASH_EVERY" || { fail_check determinism "the first run failed: $(grep -m1 -E '^(FAIL-REASON|REFUSED)' "$WORK/$TAG-det-a.log")"; return; }
  trace_run "$bin" "$b" "$WORK/$TAG-det-b.log" --trace-hash-every "$HASH_EVERY" || { fail_check determinism "the second run failed"; return; }
  cmp -s "$a" "$b" || { fail_check determinism "two runs of the same input differ"; return; }
  TRACE="$a"
  CAP_N=$(tail -n 1 "$a" | awk -F'\t' '{ sub(/^steps=/, "", $2); print $2 }')
  FORMAT_MSG=""
  chk_format "$TRACE" || fail_check format "$FORMAT_MSG"
}

# the hand-derived anchor: columns 1-10 of step 0, and the full lines of steps 1 to 8 (derivation in the header)
ANCHOR='0	0	cpu	54	0	0	7	0	-	-
1	54	cpu	68	0	0	2	0	-	-	36:73008000:00ff0178:8:0,3e:70008001:00000000:6:0
2	68	cpu	82	0	0	2	0	-	-	44:73008001:00ff01d8:8:0,4c:70008002:00000000:6:0
3	82	cpu	98	0	0	2	0	-	-	52:73008002:00ff01a2:8:0,5a:72008003:00ff01ff:8:0
4	98	cpu	112	0	0	2	0	-	-	62:73008004:00ff019a:8:0,6a:70008005:00000000:6:0
5	112	cpu	128	0	0	2	0	-	-	70:73008005:00ff01a9:8:0,78:72008006:00ff0100:8:0
6	128	cpu	168	0	0	5	0	-	-	80:73008007:00ff018f:8:0,88:72008008:00ff0100:8:0,90:72008009:00ff011f:8:0,98:7200800a:00ff017e:8:0,a0:797e1f00:00ff0100:8:0
7	168	cpu	184	0	0	2	0	-	-	a8:7300800b:00ff01a9:8:0,b0:7200800c:00ff0100:8:0
8	184	cpu	224	0	0	5	0	-	-	b8:7300800d:00ff018f:8:0,c0:7200800e:00ff0101:8:0,c8:7200800f:00ff011f:8:0,d0:72008010:00ff017e:8:0,d8:797e1f01:00ff0100:8:0'
chk_anchor() {
  local got="$WORK/$TAG-anchor.got" want="$WORK/$TAG-anchor.want"
  printf '%s\n' "$ANCHOR" > "$want"
  awk -F'\t' 'NR == 4 { print $1 "\t" $2 "\t" $3 "\t" $4 "\t" $5 "\t" $6 "\t" $7 "\t" $8 "\t" $9 "\t" $10; next }
              NR >= 5 && NR <= 12 { print }' "$TRACE" > "$got"
  cmp -s "$got" "$want" || fail_check anchor "the first lines differ from the hand-derived text: $(diff "$want" "$got" | head -n 3 | tr '\n' ' ')"
}

chk_progress() {  # chunk ends of the trace equal the rows of the normal run (ticks, events, frames), every chunk
  local want="$WORK/$TAG-prog.want" got="$WORK/$TAG-prog.got" rows frames
  awk -F'\t' 'NR > 1 { print $1 + 1 "\t" $2 "\t" $4 "\t" $3 }' "$NORMAL/progress.tsv" > "$want"
  awk -F'\t' 'NR > 3 && $1 != "end" && $9 != "-" { print $9 "\t" $4 "\t" $5 "\t" $6 }' "$TRACE" > "$got"
  rows=$(wc -l < "$want" | tr -d ' ')
  frames=$(awk -F'\t' '$4 > 0' "$want" | wc -l | tr -d ' ')
  [ "$rows" -gt 80 ] && [ "$frames" -ge 1 ] || { fail_check progress "the normal run has $rows chunks and $frames frame rows (expected more than 80 and at least 1)"; return; }
  cmp -s "$want" "$got" || fail_check progress "chunk-end columns differ from the normal run: $(diff "$want" "$got" | head -n 3 | tr '\n' ' ')"
}

chk_state_hash() {  # the hashed chunk ends equal the payload hash of the normal run's --snapshot-at files
  local n got want
  for n in 20 40 60 80; do
    want=$(payload_hash "$WORK/normal-$n.xkqs")
    got=$(awk -F'\t' -v n="$n" 'NR > 3 && $9 == n { print $10 }' "$TRACE")
    [ "$got" = "$want" ] || { fail_check state-hash "chunk $n: trace $got, snapshot payload $want"; return; }
  done
}

chk_kinds() {  # the kind rule, from the guest: at least 6144 dma steps of two records, a mixed start step with the $420B store
  local dma mixed bad first
  dma=$(awk -F'\t' 'NR > 3 && $3 == "dma"' "$TRACE" | wc -l | tr -d ' ')
  mixed=$(awk -F'\t' 'NR > 3 && $3 == "mixed"' "$TRACE" | wc -l | tr -d ' ')
  bad=$(awk -F'\t' 'NR > 3 && $3 == "dma" && ($7 != 2 || $8 != 0)' "$TRACE" | wc -l | tr -d ' ')
  first=$(awk -F'\t' 'NR > 3 && $3 == "mixed" { split($11, r, ","); print $7 " " r[4]; exit }' "$TRACE")
  case "$first" in
    "6 "*:7900420b:*) ;;
    *) fail_check kinds "the first mixed step is '$first', derived: 6 records with the \$420B write as the fourth"; return ;;
  esac
  [ "$dma" -ge 6144 ] && [ "$mixed" -ge 1 ] && [ "$bad" = 0 ] || fail_check kinds "dma=$dma mixed=$mixed dma-steps-not-two-records=$bad"
}

chk_ovf() {  # a 200-clock step is 25 DMA bytes, 50 records: ovf=1, 32 listed; the default trace has no ovf step
  local bin=$1 out="$WORK/$TAG-ovf.trace" n bad foot
  rm -f "$out"
  trace_run "$bin" "$out" "$WORK/$TAG-ovf.log" --test-trace-step-units 200 --trace-hash-every 1000 || {
    fail_check ovf "the 200-unit run failed: $(grep -m1 -E '^(FAIL-REASON|REFUSED)' "$WORK/$TAG-ovf.log")"; return; }
  FORMAT_MSG=""
  chk_format "$out" || { fail_check ovf "format of the 200-unit trace: $FORMAT_MSG"; return; }
  n=$(awk -F'\t' 'NR > 3 && $8 == 1' "$out" | wc -l | tr -d ' ')
  bad=$(awk -F'\t' 'NR > 3 && $3 == "dma" && $9 == "-" && $7 != 50' "$out" | wc -l | tr -d ' ')
  foot=$(tail -n 1 "$out" | awk -F'\t' '{ print $4 }')
  [ "$n" -ge 100 ] && [ "$bad" = 0 ] && [ "$foot" = "ovf_steps=$n" ] || {
    fail_check ovf "ovf steps $n (expected at least 100), mid-chunk dma steps without 50 records $bad, footer $foot"; return; }
  [ "$(tail -n 1 "$TRACE" | awk -F'\t' '{ print $4 }')" = "ovf_steps=0" ] || fail_check ovf "the default trace reports an ovf step"
}

chk_cap() {  # a run with more steps than the cap is refused trace.cap, exit 2, and leaves neither the file nor its stage file
  local bin=$1 out="$WORK/$TAG-cap.trace" rc
  rm -f "$out" "$out.stage"
  trace_run "$bin" "$out" "$WORK/$TAG-cap.log" --trace-cap 10
  rc=$?
  [ "$rc" = 2 ] && grep -Fqx 'REFUSED: trace.cap' "$WORK/$TAG-cap.log" && [ ! -e "$out" ] && [ ! -e "$out.stage" ] ||
    fail_check cap "cap 10 gave rc $rc, $(grep -m1 -E '^(FAIL-REASON|REFUSED)' "$WORK/$TAG-cap.log"), file present: $([ -e "$out" ] && echo yes || echo no)"
}

chk_ovf_boundary() {  # a 128-clock step is 16 DMA bytes, exactly 32 records: ovf=0 and not counted; the format check enforces both
  local bin=$1 out="$WORK/$TAG-ovf32.trace" n bad foot
  rm -f "$out"
  trace_run "$bin" "$out" "$WORK/$TAG-ovf32.log" --test-trace-step-units 128 --trace-hash-every 1000 || {
    fail_check ovf-boundary "the 128-unit run failed: $(grep -m1 -E '^(FAIL-REASON|REFUSED)' "$WORK/$TAG-ovf32.log")"; return; }
  FORMAT_MSG=""
  chk_format "$out" || { fail_check ovf-boundary "format of the 128-unit trace: $FORMAT_MSG"; return; }
  n=$(awk -F'\t' 'NR > 3 && $1 != "end" && $7 == 32 && $8 == 0' "$out" | wc -l | tr -d ' ')
  bad=$(awk -F'\t' 'NR > 3 && $3 == "dma" && $9 == "-" && $7 != 32' "$out" | wc -l | tr -d ' ')
  foot=$(tail -n 1 "$out" | awk -F'\t' '{ print $4 }')
  [ "$n" -ge 100 ] && [ "$bad" = 0 ] && [ "$foot" = "ovf_steps=0" ] || {
    fail_check ovf-boundary "steps with exactly 32 records and ovf=0: $n (expected at least 100), mid-chunk dma steps without 32 records $bad, footer $foot (expected ovf_steps=0)"; return; }
}

chk_cap_exact() {  # a run of exactly N steps: cap N passes with N steps, cap N - 1 is refused trace.cap and leaves no file
  local bin=$1 pass="$WORK/$TAG-capN.trace" refuse="$WORK/$TAG-capN1.trace" rc_pass rc_refuse pid foot
  case "$CAP_N" in ''|*[!0-9]*) fail_check cap-exact "the step count of the default trace is unknown ($CAP_N)"; return ;; esac
  [ "$CAP_N" -gt 100 ] || { fail_check cap-exact "the default trace has only $CAP_N steps"; return; }
  rm -f "$pass" "$refuse" "$pass.stage" "$refuse.stage"
  trace_run "$bin" "$refuse" "$WORK/$TAG-capN1.log" --trace-cap $((CAP_N - 1)) &
  pid=$!
  trace_run "$bin" "$pass" "$WORK/$TAG-capN.log" --trace-cap "$CAP_N"
  rc_pass=$?
  wait "$pid"
  rc_refuse=$?
  foot=$(tail -n 1 "$pass" 2> /dev/null | awk -F'\t' '{ print $2 }')
  [ "$rc_pass" = 0 ] && [ "$foot" = "steps=$CAP_N" ] && grep -Fqx "trace.steps=$CAP_N" "$WORK/$TAG-capN.log" || {
    fail_check cap-exact "cap $CAP_N (exactly the run's steps) gave rc $rc_pass, footer '$foot'"; return; }
  [ "$rc_refuse" = 2 ] && grep -Fqx 'REFUSED: trace.cap' "$WORK/$TAG-capN1.log" && [ ! -e "$refuse" ] && [ ! -e "$refuse.stage" ] ||
    fail_check cap-exact "cap $((CAP_N - 1)) (one below the run's steps) gave rc $rc_refuse, file present: $([ -e "$refuse" ] && echo yes || echo no)"
}

chk_resume() {  # a resumed trace is refused trace.resume (exit 2) before anything is read or written
  local bin=$1 out="$WORK/$TAG-resume.trace" rc
  rm -f "$out"
  trace_run "$bin" "$out" "$WORK/$TAG-resume.log" --resume "$WORK/normal-20.xkqs"
  rc=$?
  [ "$rc" = 2 ] && grep -Fqx 'REFUSED: trace.resume' "$WORK/$TAG-resume.log" && [ ! -e "$out" ] && [ ! -e "$out.stage" ] ||
    fail_check resume "rc $rc, $(grep -m1 -E '^(FAIL-REASON|REFUSED)' "$WORK/$TAG-resume.log")"
}

# all_checks BIN TAG : every check with the trace binary BIN; failures accumulate in FAILS
all_checks() {
  local bin=$1 boundary=${3:-1}
  TAG=$2
  FAILS=""
  TRACE=""
  chk_determinism "$bin"
  if [ -n "$TRACE" ] && [ -s "$TRACE" ]; then
    chk_anchor
    chk_progress
    chk_state_hash
    chk_kinds
  else
    for c in anchor progress state-hash kinds; do fail_check "$c" "no trace file to read"; done
  fi
  chk_ovf "$bin"
  chk_cap "$bin"
  chk_resume "$bin"
  # the two boundary checks run in the lane and on the clean baseline; the four older plants are caught by their own earlier checks, so
  # they skip these (two more trace runs each), and the three newer plants run only the boundary check that catches them (subset_checks)
  if [ "$boundary" = 1 ]; then
    chk_ovf_boundary "$bin"
    chk_cap_exact "$bin"
  fi
}

# subset_checks BIN TAG CHECK... : only the named boundary checks (CAP_N comes from the baseline trace)
subset_checks() {
  local bin=$1 c
  TAG=$2
  shift 2
  FAILS=""
  for c in "$@"; do
    case "$c" in
      ovf-boundary) chk_ovf_boundary "$bin" ;;
      cap-exact) chk_cap_exact "$bin" ;;
    esac
  done
}

# ---- controls: planted trace writers ----
control_passed() { echo "FAIL-REASON: trace.control-passed $1"; exit 1; }
count_occurrences() {  # count_occurrences FILE TEXT : exact, literal
  awk -v old="$2" 'BEGIN { n = 0 } { s = $0; while ((i = index(s, old)) > 0) { n++; s = substr(s, i + length(old)) } } END { print n }' "$1"
}
substitute() {  # substitute FILE OLD NEW OUT : replace the first literal occurrence per line
  awk -v old="$2" -v new="$3" '{ i = index($0, old); if (i > 0) print substr($0, 1, i - 1) new substr($0, i + length(old)); else print $0 }' "$1" > "$4"
}
plant() {  # plant FILE OLD NEW : exactly one occurrence else ENV (the source drifted); 1 when nothing changed
  local n
  n=$(count_occurrences "$1" "$2") || exit 2
  [ "$n" = 1 ] || { echo "ENV: plant text found $n times in ${1#$PLANT/} (the source drifted): $2" >&2; exit 2; }
  substitute "$1" "$2" "$3" "$1.new" || exit 2
  if cmp -s "$1" "$1.new"; then rm -f "$1.new"; return 1; fi
  mv "$1.new" "$1" || exit 2
}
plant_ovf_dropped() {  # the ovf column always prints 0
  plant "$1/consumer/trace.h" 'r > (uint64_t)TRACE_RING_RECORDS ? 1u : 0u,' '0u,'
}
plant_ticks_from_start() {  # the ticks column prints the step's start clock
  plant "$1/consumer/trace.h" 'clock0, kind, p.ticks, p.events_applied' 'clock0, kind, clock0, p.events_applied'
}
plant_hash_slice() {  # the state hash covers the snapshot header too
  plant "$1/consumer/trace.h" 'sha256_update(&c, buf + TRACE_PAYLOAD_OFFSET, TRACE_PAYLOAD_BYTES);' 'sha256_update(&c, buf, TRACE_PAYLOAD_BYTES);'
}
plant_cap_removed() {  # the cap is never reached
  plant "$1/consumer/trace.h" 'if (step >= opt->cap) {' 'if (step >= opt->cap + 1000000u) {'
}
plant_ovf_col_ge() {  # the ovf column marks a step with exactly 32 records
  plant "$1/consumer/trace.h" 'r > (uint64_t)TRACE_RING_RECORDS ? 1u : 0u,' 'r >= (uint64_t)TRACE_RING_RECORDS ? 1u : 0u,'
}
plant_ovf_count_ge() {  # the footer counts a step with exactly 32 records as an overflow step
  plant "$1/consumer/trace.h" 'if (r > (uint64_t)TRACE_RING_RECORDS) ovf_steps += 1u;' 'if (r >= (uint64_t)TRACE_RING_RECORDS) ovf_steps += 1u;'
}
plant_cap_gt() {  # the cap admits one step more than it names
  plant "$1/consumer/trace.h" 'if (step >= opt->cap) {' 'if (step > opt->cap) {'
}
# expected failing check per plant
plant_expect() {
  case "$1" in
    ovf-dropped) echo ovf ;;
    ticks-from-start) echo anchor ;;
    hash-slice) echo state-hash ;;
    cap-removed) echo cap ;;
    ovf-col-ge|ovf-count-ge) echo ovf-boundary ;;
    cap-gt) echo cap-exact ;;
  esac
}

build_planted() {  # build_planted NAME : a runner from a temp copy of consumer/ with the plant applied; planted source only
  local name=$1 d fn obj
  d="$PLANTROOT/$name"
  mkdir -p "$d/consumer" "$d/obj" || exit 2
  cp consumer/*.c consumer/*.h "$d/consumer/" || exit 2
  PLANT="$d"
  fn="plant_$(printf '%s' "$name" | tr '-' '_')"
  "$fn" "$d" || { echo "FAIL-REASON: trace.control-misapplied the $name plant did not change consumer/trace.h"; exit 1; }
  obj="$CHECK_OUT/consumer-build/CMakeFiles/superfriendo-replay.dir"
  (
    /usr/bin/cc -DSUPERFRIENDO_BUILD_ID=\"planted\" -DSUPERFRIENDO_REPLAY_TESTS=1 -I"$d/consumer" -isystem "$CHECK_OUT/prefix-moved/include" \
      -fsanitize=address,undefined -fno-sanitize-recover=all -std=c17 -Wall -Wextra -fwrapv \
      -o "$d/obj/replay.o" -c "$d/consumer/replay.c" > "$d/compile.log" 2>&1 &&
    /usr/bin/cc -fsanitize=address,undefined -fno-sanitize-recover=all "$d/obj/replay.o" "$obj/recording.c.o" "$obj/sha256.c.o" \
      "$obj/expect.c.o" "$obj/audio_stats.c.o" -o "$d/superfriendo-replay" "$CHECK_OUT/prefix-moved/lib/libsuperfriendo.a" > "$d/link.log" 2>&1 &&
    cp "$CHECK_OUT/consumer-build/sha256.vectors" "$d/"
  ) || { tail -n 8 "$d/compile.log" "$d/link.log" 2>/dev/null >&2; echo "FAIL-REASON: trace.control-build the $name runner failed to build"; return 1; }
}

# ---- main ----
preflight
rc=$?
[ "$rc" = 0 ] || exit "$rc"
WORK=$(mktemp -d "$CHECK_OUT/trace-determinism.XXXXXX") || exit 2
PLANTROOT="$WORK/plants"
cleanup() { [ "${KEEP:-0}" = 1 ] || rm -rf "$WORK"; }
trap 'rc=$?; [ "$rc" = 0 ] || echo "trace-determinism: work files kept at $WORK" >&2; [ "$rc" != 0 ] || cleanup' EXIT

mkrec long110 "$PASS_IMG" 110000 47352 0a52
mkexpect pad

# The normal run of the same recording with four snapshots (chunks 20, 40, 60, 80), made once with the lane's own runner.
NORMAL="$WORK/normal"
ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS_IMG" --recording "$WORK/long110.xkqr" --expect "$WORK/pad.expect" \
  --profile-record "$PROFILE" --output-dir "$NORMAL" \
  --snapshot-at 20 --snapshot-out "$WORK/normal-20.xkqs" --snapshot-at 40 --snapshot-out "$WORK/normal-40.xkqs" \
  --snapshot-at 60 --snapshot-out "$WORK/normal-60.xkqs" --snapshot-at 80 --snapshot-out "$WORK/normal-80.xkqs" > "$WORK/normal.log" 2>&1 || {
    grep -E '^(FAIL-REASON|REFUSED|ASSERT-FAIL)' "$WORK/normal.log" | head -n 5
    echo "FAIL-REASON: trace.normal-run the normal run failed (log $WORK/normal.log)"; exit 1; }

if [ "$CONTROL" = 0 ]; then
  all_checks "$REPLAY" lane
  if [ -n "$FAILS" ]; then
    echo "FAIL-REASON: trace.determinism-differs checks failed:$FAILS"
    exit 1
  fi
  steps=$(tail -n 1 "$TRACE" | awk -F'\t' '{ print $2 }')
  echo "TRACE-DETERMINISM ok $steps chunks=82 hash_every=$HASH_EVERY checks=$CHECKS"
  exit 0
fi

# ---- --control ----
# the clean path first: a control means nothing unless the unplanted trace passes every check
all_checks "$REPLAY" base
[ -z "$FAILS" ] || { echo "FAIL-REASON: trace.control-baseline the clean trace fails:$FAILS"; exit 1; }
echo "control baseline: the unplanted trace passes every check"
# compile the planted runners two at a time (weight 2 in checks/dag.tsv): each is one compile of replay.c and one link
set -- $PLANTS
while [ "$#" -ge 1 ]; do
  first=$1
  second=""
  shift
  [ "$#" -ge 1 ] && { second=$1; shift; }
  build_planted "$first" > "$WORK/build-$first.log" 2>&1 &
  pid_first=$!
  pid_second=""
  if [ -n "$second" ]; then
    build_planted "$second" > "$WORK/build-$second.log" 2>&1 &
    pid_second=$!
  fi
  wait "$pid_first" || { cat "$WORK/build-$first.log"; exit 1; }
  [ -z "$pid_second" ] || wait "$pid_second" || { cat "$WORK/build-$second.log"; exit 1; }
done
for p in $PLANTS; do
  want=$(plant_expect "$p")
  case " $SUBSET_PLANTS " in
    *" $p "*) subset_checks "$PLANTROOT/$p/superfriendo-replay" "plant-$p" "$want" > "$WORK/plant-$p.out" 2>&1 ;;
    *) all_checks "$PLANTROOT/$p/superfriendo-replay" "plant-$p" 0 > "$WORK/plant-$p.out" 2>&1 ;;
  esac
  case " $FAILS " in
    *" $want "*) echo "control $p: caught by check $want (all failed:$FAILS)" ;;
    *) cat "$WORK/plant-$p.out"; control_passed "$p: expected check $want to fail, failed:${FAILS:- none}" ;;
  esac
done
trap - EXIT
cleanup
echo "FAIL-REASON: trace.determinism-differs"
exit 1
