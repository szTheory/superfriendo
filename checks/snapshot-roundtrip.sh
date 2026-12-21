#!/bin/bash
# checks/snapshot-roundtrip.sh - STA-01 round trip through the installed-shape runner (plan 11-03).
#
# What it proves: for original diagnostic guests, a snapshot taken at a chunk boundary of the runner's own grid plus a
# resumed replay of the remainder gives the same final snapshot, progress rows, video bytes, audio bytes and guest
# verdict as the straight-through run, at five capture points that each show their property in the snapshot payload.
# Four points use the silent S0 PASS guest and remain count-only; the fifth (tone620) uses the original non-silent APU
# guest (fixtures/s0/diag-s0-tone.spec) and proves the straight-through and resumed audio bytes are nonzero, the snapshot
# payload's audio_ring section is nonzero, and the resumed tail is nonzero (tone_tail_check), so its audio comparison is
# not a constant of zeros. What it does not prove: hardware accuracy or compatibility, any waveform-fidelity claim (the
# tone point proves nonzero bytes replay identically, not a specific waveform), cross-version compatibility, or the WASI
# second target. Whole-run SHA digests of a resumed run are never compared with the straight-through run (the digest
# contexts cannot resume).
#
# Usage: snapshot-roundtrip.sh [--control]. Exit 0 pass, 1 failure (last line FAIL-REASON: TOKEN), 2 environment.
# --control: runs the controls and ends with exactly `FAIL-REASON: snapshot.roundtrip-differs` (exit 1) when EVERY
# scenario failed for its own reason; any other outcome carries another token.
#
# Hand derivation (seed 0123456789abcdef; the runner grid is 1364 master clocks per advance call, input lookahead 256,
# each call starting from the ACTUAL clock after an instruction overshoot, so chunk n ends at 1364 n plus the
# accumulated overshoot, about 5 clocks per chunk here):
#   first frame: phase0 258567, so the first partial interval is 1364*262 - 258567 = 98801 clocks and the first frame
#     completes inside chunk 73 (72*1364 = 98208 < 98801 <= 73*1364 = 99572); the next frame needs 357368 more clocks,
#     so 98801 + 357368 = 456169 is inside a 470000 run.
#   DMA window: the transcript transfer moves dma_event_bytes = 0x1800 = 6144 bytes at 8 clocks per byte = 49152 clocks
#     (fixtures/s0/diag-s0.spec:66). A chunk end c is inside the window iff start < c < start + 49152. Chunk 20 ends at
#     about 27300..27400, below 49152, so the right inequality holds for any start >= 0; the left one needs the guest to
#     begin the transfer in its first 20 chunks, which the payload property (snes_dma_active = 1) proves, it is not
#     derived. The window is 36 chunks long, so a late start still leaves chunk 20 inside it.
#   mid-frame: chunk 60 ends at about 81840..82140, before the first frame (98801) and after the transcript transfer
#     (it ends before start + 49152 < 54000 for any start inside chunk 3) so no DMA is active; the guest has written
#     INIDISP = 0x0F by then (display on, brightness 15; tools/gen-s0.c:532), which the payload property proves.
#   queued unapplied input: an event at clock 1619 is queued at the top of chunk 1 (1619 <= 1364 + 256 = 1620) and is
#     applied only when the clock reaches 1619; chunk 1 ends at 1400 here (one instruction overshoot of 36), so it is
#     still queued and snes_input_count = 1, with 2 audio samples already counted (progress row 0).
#   after a frame: chunk 100 ends at about 136400..136900, after the first frame, so the sidecar audio_boundary_clock
#     is 98801 (the time_consumed of frame 0, an independent figure of checks/s0-replay.sh frame-red) and the resumed
#     tail completes frame 1 at 456169.
#   tone620: the frame clock is guest-independent, so the first frame completes at 98801 clocks, frame 2 at 456169 and
#     frame 3 at 813537 (98801 + 2 * 357368), all before chunk 620 ends near 845680. The APU guest's note is present by
#     the end of frame 3 (the core case apu.ipl-upload-note runs exactly three frames and requires the hand-derived
#     note), so the ring and the resumed tail are nonzero without any assumption about the first nonzero sample's exact
#     clock. The straight-through run end 900000 leaves the capture point after frame 3 and before the end.
# Payload field offsets: section bases from consumer/state_layout.h plus the word position inside the section from the
# write order (dma_control: pending_mask +0, active +4; pad_input: buttons +0, head +4, count +8; ppu_registers:
# inidisp +0), checked against the SNAP_O_* macros of c/core/snap.inc by the preflight. The snapshot header is 64 bytes.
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
  *) echo "usage: snapshot-roundtrip.sh [--control]" >&2; exit 2 ;;
esac

# The declared control list; the preflight requires a function ctl_NAME for each (and no other).
CONTROLS="omitted-field wrong-content flipped-bytes recording-mismatch capture-point-empty next-event-tampered tone-silent tone-tail-silent field-swap"

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
# The non-silent tone fixture is its own ledger-bound family; ensure it before the cheap preflight.
# shellcheck source=lib/ensure-tone-fixtures.sh
. "$ROOT/scripts/lib/ensure-tone-fixtures.sh" || exit 2
ensure_tone_fixtures "$CHECK_OUT" "$ROOT" || exit $?
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
L0="$CHECK_OUT/fixtures/diag-l0.bin"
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
     [ -x "$REPLAY" ] && [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-pass.sfc" ] && \
     [ -s "$CHECK_OUT/fixtures/s0-source/run-a/diag-s0-fail.sfc" ]; then
    S0_DIR="$CHECK_OUT/fixtures/s0-source/run-a"
    REUSE=1
  fi
fi
if [ "$REUSE" = 0 ]; then
  if [ -n "${CHECK_RUN_ID:-}" ]; then
    # In the lane the edges guarantee reuse; never rebuild over files other rows read.
    echo "ENV: the lane prerequisites (gen-l0-repro, build-relocate, s0-source) are not current for this run" >&2
    exit 2
  fi
  CHECK_OUT="$CHECK_OUT" /bin/bash checks/gen-l0-repro.sh || exit $?
  /bin/bash scripts/gen-s0.sh "$S0_DIR" || exit 2
  CHECK_OUT="$CHECK_OUT" CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/build-relocate.sh || exit $?
fi
PASS_IMG="$S0_DIR/diag-s0-pass.sfc"
FAIL_IMG="$S0_DIR/diag-s0-fail.sfc"
TONE_IMG="$CHECK_OUT/fixtures/s0-tone/diag-s0-tone.sfc"
PROFILE="$CHECK_OUT/prefix-moved/share/superfriendo/profiles/s0-ntsc-lorom.profile"
# The four silent points never change these; the tone point sets both before its runs and restores them.
# RUN_AUDIO_OPT is expanded unquoted: empty contributes no argument, a set value word-splits (an empty
# array would abort under /bin/bash 3.2 `set -u`).
RUN_CONTENT="$PASS_IMG"
RUN_AUDIO_OPT=""

# ---- preflight: cheap deterministic setup mistakes, before any costly work ----
preflight() {
  local sum total name off want hdr fn
  /bin/bash -n "$0" || { echo "FAIL-REASON: snapshot.preflight script syntax"; return 1; }
  [ -x "$REPLAY" ] && [ -s "$PASS_IMG" ] && [ -s "$FAIL_IMG" ] && [ -s "$TONE_IMG" ] && [ -s "$PROFILE" ] || {
    echo "ENV: runner, S0 images, tone image or profile record missing under $CHECK_OUT" >&2; return 2; }
  sum=$(awk -F'[{},]' '/^    \{"/ { gsub(/[ u]/, "", $4); s += $4 } END { print s + 0 }' consumer/state_layout.h)
  total=$(sed -n 's/^#define SUPERFRIENDO_S0_SNAPSHOT_BYTES \([0-9]*\)u.*/\1/p' include/superfriendo/superfriendo.h)
  [ -n "$total" ] && [ "$sum" = "$((total - 68))" ] || {
    echo "FAIL-REASON: snapshot.preflight layout sections sum to $sum, expected $((total - 68))"; return 1; }
  for name in "snes_dma_active dma_control 4" "snes_dma_pending_mask dma_control 0" "snes_input_count pad_input 8" \
              "snes_ppu_inidisp ppu_registers 0"; do
    set -- $name
    want=$(sed -n "s/^#define SNAP_O_$1 \([0-9]*\)u.*/\1/p" c/core/snap.inc)
    off=$(( $(sec_off "$2") + $3 ))
    [ -n "$want" ] && [ "$want" = "$off" ] || {
      echo "FAIL-REASON: snapshot.preflight offset of $1 is $off by layout, $want in snap.inc"; return 1; }
  done
  want=$(sed -n 's/^#define SNAP_FILE_INPUT_COUNT_AT \([0-9]*\)u.*/\1/p' consumer/replay.c)
  off=$(( $(snap_o snes_input_count) + 64 ))
  [ -n "$want" ] && [ "$want" = "$off" ] || {
    echo "FAIL-REASON: snapshot.preflight consumer/replay.c SNAP_FILE_INPUT_COUNT_AT is '$want', 64 + SNAP_O_snes_input_count is $off"; return 1; }
  hdr=$(sed -n 's/^#define SUPERFRIENDO_S0_SNAPSHOT_BYTES \([0-9]*\)u.*/\1/p' include/superfriendo/superfriendo.h)
  [ "$hdr" = 528476 ] || { echo "FAIL-REASON: snapshot.preflight snapshot size $hdr is not the derived 528476"; return 1; }
  for name in $CONTROLS; do
    fn="ctl_$(printf '%s' "$name" | tr '-' '_')"
    [ "$(type -t "$fn")" = function ] || { echo "FAIL-REASON: snapshot.preflight control $name has no function $fn"; return 1; }
  done
  for fn in $(sed -n 's/^ctl_\([a-z_]*\)() {.*/\1/p' "$0" | tr '_' '-'); do
    case " $CONTROLS " in *" $fn "*) ;; *) echo "FAIL-REASON: snapshot.preflight implemented control $fn is not declared"; return 1 ;; esac
  done
  return 0
}

# ---- helpers ----
sec_off() {  # sec_off NAME : payload offset of a layout section
  grep -F "{\"$1\"," consumer/state_layout.h | sed 's/^[^,]*, *\([0-9]*\)u.*/\1/'
}
snap_o() {  # snap_o NAME : payload offset of a serialized word, read by NAME from the single source c/core/snap.inc (never typed here)
  sed -n "s/^#define SNAP_O_$1 \([0-9]*\)u.*/\1/p" c/core/snap.inc
}
u32_at() {  # u32_at FILE OFFSET : little-endian word (decimal)
  od -An -tu1 -j "$2" -N4 "$1" | awk 'NR == 1 { print $1 + 256 * $2 + 65536 * $3 + 16777216 * $4 }'
}
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
  else echo "ENV: no sha256 tool" >&2; exit 2; fi
}
row_field() {  # row_field PROGRESS.TSV ROW COLUMN
  awk -F'\t' -v k="$2" -v c="$3" 'NR > 1 && $1 == k { print $c; exit }' "$1"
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
mkexpect() {  # the guest-report expectations hand-derived from the guest for pad value 0x0a52 (s0-replay frame-red)
  printf 'assert guest-verdict guest.report.verdict == 0x600d\nassert dma-completion guest.report.ppu_tile_result == 1\nassert guest-manual guest.report.manual_input == 0x0a52\nassert guest-auto guest.report.auto_input == 0x0a52\nassert input-events progress.events_applied == 1\n' > "$WORK/$1.expect" || exit 2
}
mktoneexpect() {  # the APU guest's authored WRAM handshake (tests/core/core_tests.c apu.ipl-upload-note); blob length from the spec
  local blob_len execute_echo
  blob_len=$(awk -F'=' '$1 == "apu_blob_hex" { print length($2) / 2; exit }' "$ROOT/fixtures/s0/diag-s0-tone.spec")
  [ -n "$blob_len" ] || { echo 'ENV: the tone spec has no apu_blob_hex line' >&2; exit 2; }
  execute_echo=$(printf '0x%02x' $((blob_len + 1)))
  printf 'assert guest-wram-10 guest.wram.10.1 == 0xaa\nassert guest-wram-11 guest.wram.11.1 == 0xbb\nassert guest-wram-12 guest.wram.12.1 == 0xcc\nassert guest-wram-13 guest.wram.13.1 == %s\nassert guest-wram-14 guest.wram.14.1 == 0x5a\nassert guest-wram-15 guest.wram.15.1 == 0xa5\nassert guest-wram-16 guest.wram.16.1 == 1\nassert audio-nonzero audio.nonzero_total >= 1\n' \
    "$execute_echo" > "$WORK/$1.expect" || exit 2
}
# runner BIN OUTLOG ARGS... : run, log stdout and stderr, return the exit code
runner() {
  local bin=$1 log=$2
  shift 2
  ASAN_OPTIONS=abort_on_error=1 "$bin" "$@" > "$log" 2>&1
}
# two-line comparison record
DIFFS=""
diff_note() { DIFFS="$DIFFS $1"; }

# compare_resume AOUT ALOG ASNAP_N ASNAP_END N BOUT BLOG BSNAP_N BSNAP_END : sets DIFFS; returns 1 if any differ
compare_resume() {
  local ao=$1 al=$2 an=$3 ae=$4 n=$5 bo=$6 bl=$7 bn=$8 be=$9 f frames off k
  DIFFS=""
  cmp -s "$ae" "$be" || diff_note final-snapshot
  cmp -s "$an" "$bn" || diff_note idempotence-snapshot
  awk -F'\t' -v n="$n" 'NR > 1 && $1 + 0 >= n' "$ao/progress.tsv" > "$bo/.a.tail"
  awk -F'\t' 'NR > 1' "$bo/progress.tsv" > "$bo/.b.tail"
  [ -s "$bo/.b.tail" ] || diff_note progress-tail-empty
  cmp -s "$bo/.a.tail" "$bo/.b.tail" || diff_note progress-rows
  f=$(row_field "$ao/progress.tsv" "$((n - 1))" 3)
  k=$(row_field "$ao/progress.tsv" "$((n - 1))" 8)
  tail -c "+$((4 * k + 1))" "$ao/audio.s16le" > "$bo/.a.audio"
  cmp -s "$bo/.a.audio" "$bo/audio.s16le" || diff_note audio-bytes
  off=$(awk -F'\t' -v f="$f" '$1 == "video" && $2 == f { print $3; exit }' "$ao/streams.tsv")
  if [ -n "$off" ]; then
    tail -c "+$((off + 1))" "$ao/video.raw" > "$bo/.a.video"
  else
    : > "$bo/.a.video"
  fi
  cmp -s "$bo/.a.video" "$bo/video.raw" || diff_note video-bytes
  for k in progress. video.frames= audio.chunks= audio.samples_total= audio.bytes_total= guest.report.; do
    grep "^$k" "$al" > "$bo/.a.lines" 2>/dev/null
    grep "^$k" "$bl" > "$bo/.b.lines" 2>/dev/null
    { [ -s "$bo/.a.lines" ] && cmp -s "$bo/.a.lines" "$bo/.b.lines"; } || diff_note "final-lines:$k"
  done
  [ -z "$DIFFS" ]
}

# capture_property KIND SNAPSHOT AOUT N : the property of the capture point read from the payload (token on failure)
capture_property() {
  local kind=$1 snap=$2 ao=$3 n=$4 d i hdr=64 v w
  case "$kind" in
    dma)
      v=$(u32_at "$snap" $((hdr + $(snap_o snes_dma_active))))
      w=$(u32_at "$snap" $((hdr + $(snap_o snes_dma_pending_mask))))
      [ "$v" = 1 ] && [ "$w" != 0 ] || { echo "capture-point $kind: snes_dma_active=$v pending_mask=$w"; return 1; } ;;
    midframe)
      v=$(row_field "$ao/progress.tsv" "$((n - 1))" 3)
      w=$(row_field "$ao/progress.tsv" "$((n - 2))" 3)
      d=$(u32_at "$snap" $((hdr + $(snap_o snes_ppu_inidisp))))
      i=$(u32_at "$snap" $((hdr + $(snap_o snes_dma_active))))
      [ "$v" = "$w" ] && [ "$d" = 15 ] && [ "$i" = 0 ] || {
        echo "capture-point $kind: frames=$v previous=$w inidisp=$d dma_active=$i"; return 1; } ;;
    queued)
      # offsets are read BY NAME from c/core/snap.inc; the hand-derived value is exactly one queued event (the pad90 recording has
      # one event, queued at the top of chunk 1 and not yet applied), so a read of a neighbouring word of another meaning fails
      v=$(u32_at "$snap" $((hdr + $(snap_o snes_input_count))))
      w=$(row_field "$ao/progress.tsv" "$((n - 1))" 8)
      [ "$v" = 1 ] && [ "$w" -ge 1 ] || { echo "capture-point $kind: snes_input_count=$v audio_samples_total=$w"; return 1; } ;;
    afterframe)
      v=$(row_field "$ao/progress.tsv" "$((n - 1))" 3)
      w=$(sed -n 's/^audio_boundary_clock=//p' "$snap.sidecar")
      [ "$v" -ge 1 ] && [ "$w" = 98801 ] || { echo "capture-point $kind: frames=$v audio_boundary_clock=$w"; return 1; } ;;
    tone)
      # (a) the snapshot payload's audio_ring section (offset and length from consumer/state_layout.h) is nonzero:
      # the restored machine resumes with a sounding ring, not a constant of zeros.
      if ! dd if="$snap" bs=1 skip=$((hdr + $(sec_off audio_ring))) count=32768 2>/dev/null |
           od -An -v -tu1 | awk '{ for (i = 1; i <= NF; i++) if ($i != 0) { found = 1; exit } } END { exit !found }'; then
        echo "capture-point $kind: snapshot audio_ring section is all zero"; return 1
      fi
      # (b) the straight-through audio bytes up to 4 * audio_samples_total(row N-1) contain a nonzero byte.
      w=$(row_field "$ao/progress.tsv" "$((n - 1))" 8)
      if ! head -c "$((4 * w))" "$ao/audio.s16le" | od -An -v -tu1 |
           awk '{ for (i = 1; i <= NF; i++) if ($i != 0) { found = 1; exit } } END { exit !found }'; then
        echo "capture-point $kind: straight-through audio has no nonzero byte"; return 1
      fi ;;
  esac
  return 0
}

# tone_tail_check BO : the resumed run's audio.s16le is the tail the comparison uses; require one nonzero byte.
# Prints FAIL-REASON: snapshot.tone-silent and returns 1 when every byte is zero (the tail control exercises
# the same emitting branch).
tone_tail_check() {
  local bo=$1
  if od -An -v -tu1 "$bo/audio.s16le" |
       awk '{ for (i = 1; i <= NF; i++) if ($i != 0) { found = 1; exit } } END { exit !found }'; then
    return 0
  fi
  echo "FAIL-REASON: snapshot.tone-silent"
  return 1
}

# ---- scenario runs ----
# straight RUNNER REC EXPECT OUTDIR LOG SNAP_ARGS... : the straight-through run, with or without capture options
straight() {
  local bin=$1 rec=$2 exp=$3 out=$4 log=$5
  shift 5
  # RUN_AUDIO_OPT is unquoted on purpose (empty contributes nothing, a set value word-splits).
  runner "$bin" "$log" --content "$RUN_CONTENT" --recording "$WORK/$rec.xkqr" --expect "$WORK/$exp.expect" \
    --profile-record "$PROFILE" --output-dir "$out" $RUN_AUDIO_OPT "$@"
}
# resume RUNNER REC EXPECT SNAPSHOT OUTDIR LOG N BN BEND : resume with its own idempotence and final snapshots
resume() {
  local bin=$1 rec=$2 exp=$3 snap=$4 out=$5 log=$6 n=$7 bn=$8 be=$9
  runner "$bin" "$log" --content "$RUN_CONTENT" --recording "$WORK/$rec.xkqr" --expect "$WORK/$exp.expect" \
    --profile-record "$PROFILE" --output-dir "$out" $RUN_AUDIO_OPT --resume "$snap" \
    --snapshot-at "$n" --snapshot-out "$bn" --snapshot-at end --snapshot-out "$be"
}
fail_run() {  # fail_run WHAT LOG : show the runner's own failure lines, then the token
  grep -E '^(FAIL-REASON|REFUSED|ASSERT-FAIL)' "$2" | head -n 5
  echo "FAIL-REASON: snapshot.roundtrip-differs the $1 run failed (log $2)"
  exit 1
}

# run_point NAME REC EXPECT KIND N A_OUT A_LOG ASNAP_N ASNAP_END : resume from the snapshot at chunk N and compare
run_point() {
  local name=$1 rec=$2 exp=$3 kind=$4 n=$5 ao=$6 al=$7 an=$8 ae=$9 bo bl bn be msg
  bo="$WORK/$name-b"
  bl="$WORK/$name-b.log"
  bn="$WORK/$name-b-n.xkqs"
  be="$WORK/$name-b-end.xkqs"
  msg=$(capture_property "$kind" "$an" "$ao" "$n") || {
    echo "$msg"; echo "FAIL-REASON: snapshot.capture-point-empty"; exit 1; }
  resume "$REPLAY" "$rec" "$exp" "$an" "$bo" "$bl" "$n" "$bn" "$be" || fail_run "resumed ($name)" "$bl"
  compare_resume "$ao" "$al" "$an" "$ae" "$n" "$bo" "$bl" "$bn" "$be" || {
    echo "point $name differs:$DIFFS"; echo "FAIL-REASON: snapshot.roundtrip-differs point $name:$DIFFS"; exit 1; }
  # The tone point's resumed audio must not be a constant of zeros (the comparison alone would accept that).
  if [ "$kind" = tone ]; then
    msg=$(tone_tail_check "$bo") || { echo "$msg"; exit 1; }
  fi
  for k in $(sed -n 's/^assert \([a-z-]*\) .*/\1/p' "$WORK/$exp.expect"); do
    grep -Fqx "ASSERT-OK $k" "$bl" || { echo "FAIL-REASON: snapshot.semantic point $name: assertion $k not satisfied after resume"; exit 1; }
  done
  echo "point $name ok: chunk $n ($kind), resumed rows $(awk 'NR > 1' "$bo/progress.tsv" | wc -l | tr -d ' '), final snapshot equal, idempotent"
}

# plain_equal BIN REC EXPECT AOUT : the run without capture options equals the capturing run in every raw stream
plain_equal() {
  local po="$WORK/$2-plain" pl="$WORK/$2-plain.log" f
  straight "$1" "$2" "$3" "$po" "$pl" || fail_run "plain ($2)" "$pl"
  for f in progress.tsv video.raw audio.s16le streams.tsv; do
    cmp -s "$po/$f" "$4/$f" || { echo "FAIL-REASON: snapshot.perturbed capture changed $f of run $2"; exit 1; }
  done
  grep '^digest\.' "$pl" > "$po/.d1"
  grep '^digest\.' "$WORK/$2-a.log" > "$po/.d2"
  [ -s "$po/.d1" ] && cmp -s "$po/.d1" "$po/.d2" || { echo "FAIL-REASON: snapshot.perturbed digests of run $2 differ with capture"; exit 1; }
}

# ---- controls ----
# Every control prints `control NAME: <how it failed>`; a scenario that does not fail is snapshot.control-passed.
mark_control() { echo "control $1: $2"; }
control_passed() { echo "FAIL-REASON: snapshot.control-passed $1"; exit 1; }

count_occurrences() {  # count_occurrences FILE TEXT : exact, literal
  awk -v old="$2" 'BEGIN { n = 0 } { s = $0; while ((i = index(s, old)) > 0) { n++; s = substr(s, i + length(old)) } } END { print n }' "$1"
}
substitute() {  # substitute FILE OLD NEW OUT : replace the first literal occurrence per line
  awk -v old="$2" -v new="$3" '{ i = index($0, old); if (i > 0) print substr($0, 1, i - 1) new substr($0, i + length(old)); else print $0 }' "$1" > "$4"
}
plant() {  # plant FILE OLD NEW : exactly one occurrence else ENV; 1 when nothing changed
  local n
  n=$(count_occurrences "$1" "$2") || exit 2
  [ "$n" = 1 ] || { echo "ENV: plant text found $n times in ${1#$PLANT/} (the source drifted): $2" >&2; exit 2; }
  substitute "$1" "$2" "$3" "$1.new" || exit 2
  if cmp -s "$1" "$1.new"; then rm -f "$1.new"; return 1; fi
  mv "$1.new" "$1" || exit 2
}

# ctl_omitted_field: the display brightness register omitted on BOTH the write and the read side of a copy of the core
ctl_omitted_field() {
  local RD CF1 CF2 obj bin d a b
  PLANT="$WORK/plant"
  mkdir -p "$PLANT/obj" || exit 2
  cp -R c include "$PLANT/" || exit 2
  plant "$PLANT/c/core/sys.c" 'at = sched_put32(dst, at, s->snes_ppu_inidisp);' 'at = sched_put32(dst, at, 0u);' ||
    { echo "FAIL-REASON: snapshot.control-misapplied the write-side plant did not change c/core/sys.c"; exit 1; }
  plant "$PLANT/c/core/snap.inc" 's->snes_ppu_inidisp = snap_get32(src, at); at += 4u;' 'at += 4u;' ||
    { echo "FAIL-REASON: snapshot.control-misapplied the read-side plant did not change c/core/snap.inc"; exit 1; }
  RD=$(clang -print-resource-dir 2>/dev/null) || { echo "ENV: clang -print-resource-dir failed" >&2; exit 2; }
  CF1="-fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2 -fsanitize=address,undefined -fno-sanitize-recover=all"
  CF2="-ffreestanding -fno-builtin -nostdinc -isystem $RD/include -mgeneral-regs-only"
  clang $CF1 $CF2 -c "$PLANT/c/core/sys.c" -o "$PLANT/obj/sys.o" > "$PLANT/sys.log" 2>&1 &
  a=$!
  clang $CF1 $CF2 -c "$PLANT/c/core/l0_core.c" -o "$PLANT/obj/l0.o" > "$PLANT/l0.log" 2>&1 &
  b=$!
  clang $CF1 -I"$PLANT/include" -c "$PLANT/c/facade/facade.c" -o "$PLANT/obj/facade.o" > "$PLANT/facade.log" 2>&1 || {
    tail -n 12 "$PLANT/facade.log" >&2; echo "FAIL-REASON: snapshot.control-build planted facade failed"; exit 1; }
  wait "$a" || { tail -n 12 "$PLANT/sys.log" >&2; echo "FAIL-REASON: snapshot.control-build planted sys.c failed"; exit 1; }
  wait "$b" || { tail -n 12 "$PLANT/l0.log" >&2; echo "FAIL-REASON: snapshot.control-build l0_core.c failed"; exit 1; }
  obj="$CHECK_OUT/consumer-build/CMakeFiles/superfriendo-replay.dir"
  bin="$PLANT/superfriendo-replay"
  # the consumer objects are the lane's own sanitized ones; only the core and facade are rebuilt from the copy
  clang -fsanitize=address,undefined "$PLANT/obj/sys.o" "$PLANT/obj/l0.o" "$PLANT/obj/facade.o" \
    "$obj/replay.c.o" "$obj/recording.c.o" "$obj/sha256.c.o" "$obj/expect.c.o" "$obj/audio_stats.c.o" \
    -o "$bin" > "$PLANT/link.log" 2>&1 || {
      tail -n 12 "$PLANT/link.log" >&2; echo "FAIL-REASON: snapshot.control-build planted runner link failed"; exit 1; }
  cp "$CHECK_OUT/consumer-build/sha256.vectors" "$PLANT/" || exit 2
  d="$WORK/ctl-plant"
  straight "$bin" mid120 pad "$d-a" "$d-a.log" --snapshot-at 60 --snapshot-out "$d-a-n.xkqs" --snapshot-at end --snapshot-out "$d-a-end.xkqs" ||
    fail_run "planted straight-through" "$d-a.log"
  resume "$bin" mid120 pad "$d-a-n.xkqs" "$d-b" "$d-b.log" 60 "$d-b-n.xkqs" "$d-b-end.xkqs" || {
    mark_control omitted-field "the planted resumed run itself failed: $(grep -m1 '^FAIL-REASON' "$d-b.log")"
    return 0; }
  if compare_resume "$d-a" "$d-a.log" "$d-a-n.xkqs" "$d-a-end.xkqs" 60 "$d-b" "$d-b.log" "$d-b-n.xkqs" "$d-b-end.xkqs"; then
    control_passed omitted-field
  fi
  case "$DIFFS" in
    *video-bytes*|*audio-bytes*|*progress-rows*) ;;
    *) echo "FAIL-REASON: snapshot.control-passed omitted-field: only the file comparisons caught it:$DIFFS"; exit 1 ;;
  esac
  mark_control omitted-field "the stream comparison caught the omission on both sides (differs:$DIFFS)"
}

# ctl_wrong_content: another image is refused by the runner gate, and by the core when the sidecar is also forged
ctl_wrong_content() {
  local d="$WORK/ctl-content" out rc
  mkrec other120 "$FAIL_IMG" 120000 47352 0a52
  # layer 1: other content with the matching recording, original sidecar
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$FAIL_IMG" --recording "$WORK/other120.xkqr" \
    --expect "$WORK/pad.expect" --profile-record "$PROFILE" --output-dir "$d-1" --resume "$A_N" 2>&1)
  rc=$?
  [ "$rc" = 2 ] && printf '%s\n' "$out" | grep -Fqx 'REFUSED: resume.content-sha256' || control_passed "wrong-content layer 1 (rc $rc)"
  [ ! -e "$d-1" ] || { echo "FAIL-REASON: snapshot.control-passed wrong-content: an output directory exists after the refusal"; exit 1; }
  # layer 2: the sidecar forged to the other image and recording, so the runner gates pass and the core refuses
  cp "$A_N" "$d.xkqs" || exit 2
  sed -e "s/^content_sha256=.*/content_sha256=$(sha256_of "$FAIL_IMG")/" \
      -e "s/^recording_sha256=.*/recording_sha256=$(sha256_of "$WORK/other120.xkqr")/" "$A_N.sidecar" > "$d.xkqs.sidecar" || exit 2
  cmp -s "$A_N.sidecar" "$d.xkqs.sidecar" && { echo "FAIL-REASON: snapshot.control-misapplied the forged sidecar equals the original"; exit 1; }
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$FAIL_IMG" --recording "$WORK/other120.xkqr" \
    --expect "$WORK/pad.expect" --profile-record "$PROFILE" --output-dir "$d-2" --resume "$d.xkqs" 2>&1)
  rc=$?
  [ "$rc" = 2 ] && printf '%s\n' "$out" | grep -Fqx 'REFUSED: snapshot.content' || control_passed "wrong-content layer 2 (rc $rc)"
  mark_control wrong-content "runner gate resume.content-sha256, then core gate snapshot.content with a forged sidecar"
}

# ctl_flipped_bytes: one flipped byte per region; the layout predicts snapshot.crc for every one (CRC-32C covers header and
# payload, the trailer holds it); the runner gate fires first unless the sidecar hash is recomputed
ctl_flipped_bytes() {
  local d="$WORK/ctl-flip" hdr=64 size off name v nv out rc
  size=$(wc -c < "$A_N" | tr -d '[:space:]')
  for name in "header:44" "wram:$((hdr + $(sec_off wram) + 100))" "vram:$((hdr + $(sec_off vram) + 7))" \
              "aram:$((hdr + $(sec_off aram) + 1000))" "trailer:$((size - 1))"; do
    off=${name#*:}
    name=${name%%:*}
    cp "$A_N" "$d-$name.xkqs" || exit 2
    v=$(od -An -tu1 -j "$off" -N1 "$A_N" | awk 'NR == 1 { print $1 }')
    nv=$((v ^ 16))
    printf "\\$(printf '%03o' "$nv")" | dd of="$d-$name.xkqs" bs=1 seek="$off" conv=notrunc 2>/dev/null || exit 2
    cmp -s "$A_N" "$d-$name.xkqs" && { echo "FAIL-REASON: snapshot.control-misapplied the $name flip did not change the file"; exit 1; }
    cp "$A_N.sidecar" "$d-$name.xkqs.sidecar" || exit 2
    out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS_IMG" --recording "$WORK/mid120.xkqr" --expect "$WORK/pad.expect" \
      --profile-record "$PROFILE" --output-dir "$d-$name-o1" --resume "$d-$name.xkqs" 2>&1)
    rc=$?
    [ "$rc" = 2 ] && printf '%s\n' "$out" | grep -Fqx 'REFUSED: resume.snapshot-sha256' || control_passed "flip $name without sidecar update (rc $rc)"
    sed "s/^snapshot_sha256=.*/snapshot_sha256=$(sha256_of "$d-$name.xkqs")/" "$A_N.sidecar" > "$d-$name.xkqs.sidecar" || exit 2
    out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS_IMG" --recording "$WORK/mid120.xkqr" --expect "$WORK/pad.expect" \
      --profile-record "$PROFILE" --output-dir "$d-$name-o2" --resume "$d-$name.xkqs" 2>&1)
    rc=$?
    [ "$rc" = 2 ] && printf '%s\n' "$out" | grep -Fqx 'REFUSED: snapshot.crc' || control_passed "flip $name with sidecar update (rc $rc): $(printf '%s' "$out" | grep -m1 REFUSED)"
  done
  mark_control flipped-bytes "5 regions: resume.snapshot-sha256 without the sidecar update, snapshot.crc from the core with it"
}

# ctl_recording_mismatch: a changed event time, and a different trailing event (tail only), are both refused
ctl_recording_mismatch() {
  local d="$WORK/ctl-rec" out rc
  mkrec ctl-time "$PASS_IMG" 120000 47353 0a52
  mkrec ctl-tail "$PASS_IMG" 120000 47352 0a52 119000 0001
  for r in ctl-time ctl-tail; do
    out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS_IMG" --recording "$WORK/$r.xkqr" --expect "$WORK/pad.expect" \
      --profile-record "$PROFILE" --output-dir "$d-$r" --resume "$A_N" 2>&1)
    rc=$?
    [ "$rc" = 2 ] && printf '%s\n' "$out" | grep -Fqx 'REFUSED: resume.recording-sha256' || control_passed "recording $r (rc $rc)"
  done
  mark_control recording-mismatch "changed event time and changed trailing event: resume.recording-sha256"
}

# ctl_capture_point_empty: the property checks fail where the property is absent
ctl_capture_point_empty() {
  capture_property dma "$A_N" "$A_OUT" 60 > /dev/null 2>&1 && control_passed "capture-point-empty (dma on a mid-frame snapshot)"
  capture_property queued "$A_N" "$A_OUT" 60 > /dev/null 2>&1 && control_passed "capture-point-empty (queued input on a mid-frame snapshot)"
  capture_property afterframe "$A_N" "$A_OUT" 60 > /dev/null 2>&1 && control_passed "capture-point-empty (after-frame on a mid-frame snapshot)"
  mark_control capture-point-empty "dma, queued-input and after-frame properties refused on a snapshot that lacks them"
}

# ctl_next_event_tampered: a lowered resume cursor (a self-consistent sidecar edit: the sidecar is not integrity protected beyond
# the three SHA-256 equalities, so the runner must derive the cursor, not trust it). Hand derivation: pad90 holds ONE event at 1619,
# queued at the top of chunk 1, so the chunk 1 snapshot has events_applied 0, snes_input_count 1 and the honest cursor 1; the
# edited cursor 0 would queue the same event a second time (events_applied 2 at the end instead of 1). The untampered sidecar
# resumes (exit 0), the tampered one must be REFUSED: resume.accumulator next_event with exit 2 and no output directory.
ctl_next_event_tampered() {
  local d="$WORK/ctl-nxt" out rc
  straight "$REPLAY" pad90 pad "$d-a" "$d-a.log" --snapshot-at 1 --snapshot-out "$d-1.xkqs" ||
    fail_run "straight-through (next-event control)" "$d-a.log"
  capture_property queued "$d-1.xkqs" "$d-a" 1 > /dev/null || { echo "FAIL-REASON: snapshot.control-misapplied the pad90 chunk 1 snapshot has no queued event"; exit 1; }
  grep -Fqx 'next_event=1' "$d-1.xkqs.sidecar" || { echo "FAIL-REASON: snapshot.control-misapplied the honest cursor is not 1"; exit 1; }
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS_IMG" --recording "$WORK/pad90.xkqr" --expect "$WORK/pad.expect" \
    --profile-record "$PROFILE" --output-dir "$d-ok" --resume "$d-1.xkqs" 2>&1)
  rc=$?
  [ "$rc" = 0 ] || { echo "FAIL-REASON: snapshot.control-baseline the untampered pad90 resume exits $rc"; exit 1; }
  cp "$d-1.xkqs" "$d-t.xkqs" || exit 2
  sed 's/^next_event=1$/next_event=0/' "$d-1.xkqs.sidecar" > "$d-t.xkqs.sidecar" || exit 2
  cmp -s "$d-1.xkqs.sidecar" "$d-t.xkqs.sidecar" && { echo "FAIL-REASON: snapshot.control-misapplied the tampered sidecar equals the original"; exit 1; }
  out=$(ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$PASS_IMG" --recording "$WORK/pad90.xkqr" --expect "$WORK/pad.expect" \
    --profile-record "$PROFILE" --output-dir "$d-t" --resume "$d-t.xkqs" 2>&1)
  rc=$?
  [ "$rc" = 2 ] && printf '%s\n' "$out" | grep -Fqx 'REFUSED: resume.accumulator next_event' || control_passed "next-event-tampered (rc $rc)"
  [ ! -e "$d-t" ] || { echo "FAIL-REASON: snapshot.control-passed next-event-tampered: an output directory exists after the refusal"; exit 1; }
  mark_control next-event-tampered "a lowered sidecar cursor (1 to 0) is refused: resume.accumulator next_event"
}

# ctl_tone_silent: the tone capture property refuses the silent mid120 snapshot. In run_point the same failing
# branch emits FAIL-REASON: snapshot.capture-point-empty; here the property must fail for its own reason.
ctl_tone_silent() {
  local out
  out=$(capture_property tone "$A_N" "$A_OUT" 60 2>&1) && control_passed "tone-silent (the tone property passed on the silent mid120 snapshot)"
  printf '%s\n' "$out" | grep -q '^capture-point tone:' ||
    { echo "FAIL-REASON: snapshot.control-misapplied the tone property failed for another reason: $out"; exit 1; }
  mark_control tone-silent "the tone property refused the all-zero mid120 snapshot (run_point maps this branch to snapshot.capture-point-empty)"
}

# ctl_tone_tail_silent: the resumed-tail check refuses the silent mid120 tail that the --control baseline already produced.
ctl_tone_tail_silent() {
  local out
  out=$(tone_tail_check "$WORK/ctl-base-b" 2>&1) && control_passed "tone-tail-silent (the silent mid120 resumed tail passed)"
  printf '%s\n' "$out" | grep -Fqx 'FAIL-REASON: snapshot.tone-silent' ||
    { echo "FAIL-REASON: snapshot.control-misapplied the tail check failed for another reason: $out"; exit 1; }
  mark_control tone-tail-silent "the silent mid120 resumed tail is refused: snapshot.tone-silent"
}

# ctl_field_swap: a same-size swap of two SNAP_O_* values in a copy of snap.inc must fail the core compile through
# the per-field static-assert guard. Both fields are 4-byte words, so sizeof cannot see the swap.
ctl_field_swap() {
  local PLANT RD CF1 CF2 log
  PLANT="$WORK/plant-swap"
  rm -rf "$PLANT"
  mkdir -p "$PLANT/obj" || exit 2
  cp -R c include "$PLANT/" || exit 2
  plant "$PLANT/c/core/snap.inc" '#define SNAP_O_snes_dma_active 312856u' '#define SNAP_O_snes_dma_active 312860u' ||
    { echo "FAIL-REASON: snapshot.control-misapplied the first swap plant did not change snap.inc"; exit 1; }
  plant "$PLANT/c/core/snap.inc" '#define SNAP_O_snes_dma_channel 312860u' '#define SNAP_O_snes_dma_channel 312856u' ||
    { echo "FAIL-REASON: snapshot.control-misapplied the second swap plant did not change snap.inc"; exit 1; }
  RD=$(clang -print-resource-dir 2>/dev/null) || { echo "ENV: clang -print-resource-dir failed" >&2; exit 2; }
  CF1="-fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2 -fsanitize=address,undefined -fno-sanitize-recover=all"
  CF2="-ffreestanding -fno-builtin -nostdinc -isystem $RD/include -mgeneral-regs-only"
  log="$PLANT/sys.log"
  if clang $CF1 $CF2 -c "$PLANT/c/core/sys.c" -o "$PLANT/obj/sys.o" > "$log" 2>&1; then
    control_passed field-swap
  fi
  grep -Fq 'serialized field offset/order changed' "$log" ||
    { echo "FAIL-REASON: snapshot.control-misapplied the field-swap compile failed without the offset/order guard: $(tail -n 5 "$log")"; exit 1; }
  mark_control field-swap "a same-size swap of two SNAP_O_* values is refused by the static-assert guard"
}

# ---- main ----
preflight
rc=$?
[ "$rc" = 0 ] || exit "$rc"
WORK=$(mktemp -d "$CHECK_OUT/snapshot-roundtrip.XXXXXX") || exit 2
cleanup() { [ "${KEEP:-0}" = 1 ] || rm -rf "$WORK"; }
trap 'rc=$?; [ "$rc" = 0 ] || echo "snapshot-roundtrip: work files kept at $WORK" >&2; [ "$rc" != 0 ] || cleanup' EXIT

mkrec mid120 "$PASS_IMG" 120000 47352 0a52
mkrec pad90 "$PASS_IMG" 90000 1619 0a52
mkrec long470 "$PASS_IMG" 470000 47352 0a52
mkexpect pad

# recording mid120: capture points mid-frame (60) and inside the DMA window (20), one straight-through run
A_OUT="$WORK/mid120-a"
A_LOG="$WORK/mid120-a.log"
straight "$REPLAY" mid120 pad "$A_OUT" "$A_LOG" --snapshot-at 20 --snapshot-out "$WORK/mid120-20.xkqs" \
  --snapshot-at 60 --snapshot-out "$WORK/mid120-60.xkqs" --snapshot-at end --snapshot-out "$WORK/mid120-end.xkqs" ||
  fail_run "straight-through (mid120)" "$A_LOG"
A_N="$WORK/mid120-60.xkqs"

if [ "$CONTROL" = 0 ]; then
  plain_equal "$REPLAY" mid120 pad "$A_OUT"
  run_point dma20 mid120 pad dma 20 "$A_OUT" "$A_LOG" "$WORK/mid120-20.xkqs" "$WORK/mid120-end.xkqs"
  run_point mid60 mid120 pad midframe 60 "$A_OUT" "$A_LOG" "$WORK/mid120-60.xkqs" "$WORK/mid120-end.xkqs"
  # recording pad90: unapplied input is still queued at chunk 1
  B_OUT="$WORK/pad90-a"
  straight "$REPLAY" pad90 pad "$B_OUT" "$WORK/pad90-a.log" --snapshot-at 1 --snapshot-out "$WORK/pad90-1.xkqs" \
    --snapshot-at end --snapshot-out "$WORK/pad90-end.xkqs" || fail_run "straight-through (pad90)" "$WORK/pad90-a.log"
  plain_equal "$REPLAY" pad90 pad "$B_OUT"
  run_point queued1 pad90 pad queued 1 "$B_OUT" "$WORK/pad90-a.log" "$WORK/pad90-1.xkqs" "$WORK/pad90-end.xkqs"
  # recording long470: after the first frame, with a second frame in the resumed tail
  C_OUT="$WORK/long470-a"
  straight "$REPLAY" long470 pad "$C_OUT" "$WORK/long470-a.log" --snapshot-at 100 --snapshot-out "$WORK/long470-100.xkqs" \
    --snapshot-at end --snapshot-out "$WORK/long470-end.xkqs" || fail_run "straight-through (long470)" "$WORK/long470-a.log"
  plain_equal "$REPLAY" long470 pad "$C_OUT"
  run_point after100 long470 pad afterframe 100 "$C_OUT" "$WORK/long470-a.log" "$WORK/long470-100.xkqs" "$WORK/long470-end.xkqs"
  # recording tone900: the original non-silent APU guest. The tone expect file carries the authored handshake
  # assertions, and --allow-nonsilent-audio (owner option A, 2026-12-10) is the only relaxation: it skips only
  # the per-byte S0 silence gate for this deliberately sounding guest, on the straight-through AND resumed runs
  # (the gate applies to every chunk of a resumed run too).
  mkrec tone900 "$TONE_IMG" 900000 47352 0a52
  mktoneexpect tone
  RUN_CONTENT="$TONE_IMG"
  RUN_AUDIO_OPT="--allow-nonsilent-audio"
  D_OUT="$WORK/tone900-a"
  straight "$REPLAY" tone900 tone "$D_OUT" "$WORK/tone900-a.log" --snapshot-at 620 --snapshot-out "$WORK/tone-620.xkqs" \
    --snapshot-at end --snapshot-out "$WORK/tone-end.xkqs" || fail_run "straight-through (tone900)" "$WORK/tone900-a.log"
  plain_equal "$REPLAY" tone900 tone "$D_OUT"
  run_point tone620 tone900 tone tone 620 "$D_OUT" "$WORK/tone900-a.log" "$WORK/tone-620.xkqs" "$WORK/tone-end.xkqs"
  RUN_CONTENT="$PASS_IMG"
  RUN_AUDIO_OPT=""
  echo "SNAPSHOT-ROUNDTRIP ok points=5 (dma20 mid60 queued1 after100 tone620) streams=progress,video,audio final-snapshot idempotence perturbation=none"
  exit 0
fi

# ---- --control ----
# the clean path first: the control is only meaningful when the unplanted comparison passes at the same point
capture_property midframe "$A_N" "$A_OUT" 60 > /dev/null || { echo "FAIL-REASON: snapshot.capture-point-empty control baseline"; exit 1; }
resume "$REPLAY" mid120 pad "$A_N" "$WORK/ctl-base-b" "$WORK/ctl-base-b.log" 60 "$WORK/ctl-base-n.xkqs" "$WORK/ctl-base-end.xkqs" ||
  fail_run "baseline resumed" "$WORK/ctl-base-b.log"
compare_resume "$A_OUT" "$A_LOG" "$A_N" "$WORK/mid120-end.xkqs" 60 "$WORK/ctl-base-b" "$WORK/ctl-base-b.log" \
  "$WORK/ctl-base-n.xkqs" "$WORK/ctl-base-end.xkqs" || { echo "FAIL-REASON: snapshot.control-baseline the clean comparison differs:$DIFFS"; exit 1; }
echo "control baseline: the clean comparison at chunk 60 passes"
for c in $CONTROLS; do
  "ctl_$(printf '%s' "$c" | tr '-' '_')"
done
trap - EXIT
cleanup
echo "FAIL-REASON: snapshot.roundtrip-differs"
exit 1
