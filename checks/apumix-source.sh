#!/bin/bash
# checks/apumix-source.sh - source-owned apu-mix fixture contract (Phase 74, plan 74-01; AUD-02).
# Proves the separate apu-mix fixture family: two clean builds of the three 32 KiB images are byte-identical; the LoROM
# header, reset vector and checksum pair parse independently; the dense BRR blocks carry the declared $C3 header and the
# 7,6,5,4,3,2,1,1 data nibbles; sparse differs from dense only at the declared KON offset and muted only at the declared
# MVOL L/R offsets; every generated row is bound to its ledger id, path and sha256; the generator rejects a known id with
# the wrong path and an unknown id without writing output. The producer also observes the relocated runner: dense prints
# frames=127790 peak=32511 clip_fraction_ppm=0, sparse prints peak=16002, muted prints the exact zero AUDIO-STATS line.
# `--control` maps each row to a different row, feeds a mutated peak=32510 line to the same matcher and requires it to be
# rejected, plants a byte in the second build and requires the expected FAIL-REASON: apumix.source line.
#
# The dense observation runs with --profile-record/--output-dir and --audio-only: 240 frames of video exceed the runner's
# 16 MiB per-stream output buffer, so --audio-only skips the video stream (video.raw stays 0 bytes with no streams.tsv
# video rows) while the audio export fits; the check asserts audio.s16le is exactly 511160 bytes and keeps the AUDIO-STATS
# token checks, exercising the opt-in flag the owner-local isolation evidence relies on. The sparse and muted four-frame
# runs keep the tone-proof --profile-record/--output-dir form. Never reads a full 32 KiB image with od: the byte checks use
# od -j/-N on one byte, dd and cmp.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
MODE=${1:-}
if [ "$#" -gt 1 ]; then echo 'usage: checks/apumix-source.sh [--control]' >&2; exit 2; fi
case "$MODE" in ''|--control) ;; *) echo 'usage: checks/apumix-source.sh [--control]' >&2; exit 2 ;; esac
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-apumix-source.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

SPEC='fixtures/apu-mix/apu-mix.spec'
IMAGE_NAMES='apumix-dense.sfc apumix-sparse.sfc apumix-muted.sfc'
ROW_IDS='apumix-dense apumix-sparse apumix-muted'

fail() { echo "FAIL-REASON: apumix.source $*"; exit 1; }
ok() { echo "ASSERT-OK: $*"; }
byte_at() { od -An -tu1 -j "$2" -N1 "$1" | tr -d ' \n'; }
word_at() {
  lo=$(byte_at "$1" "$2")
  hi=$(byte_at "$1" "$(( $2 + 1 ))")
  echo $((lo + hi * 256))
}
spec_value() {  # spec_value KEY : the declared value of `KEY=VALUE` in the apu-mix spec
  sed -n "s/^$1=//p" "$SPEC" | head -n 1
}
spec_number() {  # spec_number KEY : the declared value normalized to decimal (0x hex or decimal)
  v=$(spec_value "$1")
  [ -n "$v" ] || fail "spec key $1 is missing"
  echo $((v))
}
image_for_id() {
  case "$1" in
    apumix-dense) echo apumix-dense.sfc ;;
    apumix-sparse) echo apumix-sparse.sfc ;;
    apumix-muted) echo apumix-muted.sfc ;;
    *) return 1 ;;
  esac
}
path_for_id() { echo "generated:$(image_for_id "$1")"; }
run_generator() {
  output_dir=$1
  mkdir -p "$output_dir" || return 1
  /bin/bash scripts/gen-apumix.sh "$output_dir" > "$output_dir/generator.stdout" 2> "$output_dir/generator.stderr"
}
run_ledger_row() {
  local row_id row_path output_file
  row_id=$1
  row_path=$2
  output_file=$3
  GSD_LEDGER_FIXTURE_ID="$row_id" GSD_LEDGER_FIXTURE_PATH="$row_path" \
    /bin/bash scripts/gen-apumix.sh "$output_file" > "$T/row-generator.log" 2>&1
}
# blob_region_diff_offsets A B : the 0-based blob-relative offsets that differ, as a sorted comma-joined list ending
# in a comma (e.g. `560,`). The comparison is restricted to the declared blob region so the header checksum bytes,
# which follow every data change, are not counted.
blob_region_diff_offsets() {
  local a=$1 b=$2 off len
  off=$(spec_number blob_file_offset)
  len=$(spec_number blob_bytes)
  dd if="$a" of="$T/diff-a.bin" bs=1 skip="$off" count="$len" 2>/dev/null || return 1
  dd if="$b" of="$T/diff-b.bin" bs=1 skip="$off" count="$len" 2>/dev/null || return 1
  cmp -l "$T/diff-a.bin" "$T/diff-b.bin" | awk '{print $1-1}' | sort -n | tr '\n' ','
}
# has_token LOG TOKEN : 0 when the AUDIO-STATS log carries TOKEN as a whole space-delimited field (so a token at the end
# of the line still matches, and a longer number with the same prefix does not).
has_token() {
  grep -Eq "(^|[[:space:]])$2([[:space:]]|$)" "$1"
}
sha256_of() {
  if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
  else echo "ENV: no sha256 tool" >&2; exit 2; fi
}

if [ "$MODE" = --control ]; then
  BASE="$T/control"
else
  BASE="$CHECK_OUT/fixtures/apumix-source"
  mkdir -p "$BASE" || exit 2
fi
A="$BASE/run-a"
B="$BASE/run-b"
run_generator "$A" || fail 'generator failed on first build'
run_generator "$B" || fail 'generator failed on second build'

for name in $IMAGE_NAMES; do
  [ -s "$A/$name" ] || fail "missing generated output $name"
  [ -s "$B/$name" ] || fail "missing second generated output $name"
  cmp -s "$A/$name" "$B/$name" || fail "two clean builds differ for $name"
done
ok 'all three generated apu-mix outputs are byte-identical across clean builds'

for name in $IMAGE_NAMES; do
  img="$A/$name"
  [ "$(wc -c < "$img" | tr -d ' ')" = 32768 ] || fail "$name is not 32 KiB"
  [ "$(byte_at "$img" 32725)" = 32 ] || fail "$name LoROM map-mode byte is not 0x20"
  [ "$(byte_at "$img" 32726)" = 0 ] || fail "$name cartridge-type byte is not 0"
  [ "$(byte_at "$img" 32727)" = 5 ] || fail "$name ROM size code is not 5"
  [ "$(byte_at "$img" 32728)" = 0 ] || fail "$name SRAM size is not zero"
  [ "$(byte_at "$img" 32729)" = 1 ] || fail "$name region byte is not the authored value 1"
  [ "$(word_at "$img" 32764)" = 32768 ] || fail "$name reset vector does not target \$8000"
  checksum=$(word_at "$img" 32734)
  complement=$(word_at "$img" 32732)
  [ $((checksum ^ complement)) -eq 65535 ] || fail "$name header checksum and complement are inconsistent"
done
ok 'the three LoROM headers, reset vectors and checksum pairs parse independently'

blob_off=$(spec_number blob_file_offset)
blob_len=$(spec_number blob_bytes)
brr_off=$(spec_number brr_block_offset)
brr_data=$(spec_number brr_data_offset)
brr_bytes=$(spec_number brr_block_bytes)
kon_off=$(spec_number kon_offset)
mvol_l=$(spec_number mvol_l_offset)
mvol_r=$(spec_number mvol_r_offset)
dense_kon=$(spec_number dense_kon)
sparse_kon=$(spec_number sparse_kon)
muted_kon=$(spec_number muted_kon)
dense_mvol=$(spec_number dense_mvol)
muted_mvol=$(spec_number muted_mvol)
dense="$A/apumix-dense.sfc"

voice=0
for nibble in 7 6 5 4 3 2 1 1; do
  at=$((blob_off + brr_off + voice * brr_bytes))
  [ "$(byte_at "$dense" "$at")" = 195 ] || fail "dense voice $voice BRR header is not 0xC3 (range 12, filter 0, loop+end)"
  at=$((blob_off + brr_data + voice * brr_bytes))
  want=$((nibble * 17))
  [ "$(byte_at "$dense" "$at")" = "$want" ] || fail "dense voice $voice BRR data byte is not the repeated nibble $nibble"
  voice=$((voice + 1))
done
ok 'the dense BRR blocks carry the $C3 header and the 7,6,5,4,3,2,1,1 data nibbles'

[ "$(byte_at "$dense" "$((blob_off + kon_off))")" = "$dense_kon" ] || fail 'dense KON byte is not dense_kon'
[ "$(byte_at "$A/apumix-sparse.sfc" "$((blob_off + kon_off))")" = "$sparse_kon" ] || fail 'sparse KON byte is not sparse_kon'
[ "$(byte_at "$A/apumix-muted.sfc" "$((blob_off + kon_off))")" = "$muted_kon" ] || fail 'muted KON byte is not muted_kon'
[ "$(byte_at "$dense" "$((blob_off + mvol_l))")" = "$dense_mvol" ] || fail 'dense MVOL L byte is not dense_mvol'
[ "$(byte_at "$dense" "$((blob_off + mvol_r))")" = "$dense_mvol" ] || fail 'dense MVOL R byte is not dense_mvol'
[ "$(byte_at "$A/apumix-muted.sfc" "$((blob_off + mvol_l))")" = "$muted_mvol" ] || fail 'muted MVOL L byte is not muted_mvol'
[ "$(byte_at "$A/apumix-muted.sfc" "$((blob_off + mvol_r))")" = "$muted_mvol" ] || fail 'muted MVOL R byte is not muted_mvol'
ok 'each image carries its declared KON and MVOL variant bytes at the declared blob offsets'

got=$(blob_region_diff_offsets "$A/apumix-sparse.sfc" "$dense") || fail 'cannot diff sparse against dense'
[ "$got" = "$kon_off," ] || fail "sparse differs from dense in [$got], declared KON offset $kon_off"
got=$(blob_region_diff_offsets "$A/apumix-muted.sfc" "$dense") || fail 'cannot diff muted against dense'
if [ "$mvol_l" -lt "$mvol_r" ]; then
  want="$mvol_l,$mvol_r,"
else
  want="$mvol_r,$mvol_l,"
fi
[ "$got" = "$want" ] || fail "muted differs from dense in [$got], declared MVOL offsets [$want]"
ok 'sparse and muted differ from dense only in the declared KON and MVOL byte offsets'

. "$ROOT/scripts/lib/ledger.sh"
for row_id in $ROW_IDS; do
  name=$(image_for_id "$row_id") || fail "unknown fixture row id $row_id"
  row_path=$(path_for_id "$row_id")
  [ "$(ledger_field "$row_id" path)" = "$row_path" ] || fail "ledger row path is not bound to $row_id"
  output="$T/$row_id.sfc"
  run_ledger_row "$row_id" "$row_path" "$output" || fail "ledger generator rejected valid row $row_id"
  cmp -s "$output" "$A/$name" || fail "ledger row $row_id selected the wrong generated image"
  expected_sha=$(ledger_field "$row_id" sha256)
  actual_sha=$(ledger_sha256 "$output")
  [ -n "$expected_sha" ] && [ "$actual_sha" = "$expected_sha" ] || fail "ledger hash does not bind $row_id to $name"
done
ok 'each generated apu-mix fixture row selects its own exact output and matches its ledger hash'
if GSD_LEDGER_FIXTURE_ID=apumix-dense GSD_LEDGER_FIXTURE_PATH=generated:apumix-sparse.sfc \
    /bin/bash scripts/gen-apumix.sh "$T/invalid-path.sfc" > "$T/invalid-path.log" 2>&1; then
  fail 'ledger generator accepted a known id with the wrong generated path'
fi
if GSD_LEDGER_FIXTURE_ID=apumix-unlisted GSD_LEDGER_FIXTURE_PATH=generated:apumix-unlisted.sfc \
    /bin/bash scripts/gen-apumix.sh "$T/invalid-id.sfc" > "$T/invalid-id.log" 2>&1; then
  fail 'ledger generator accepted an unknown fixture id and path'
fi
[ ! -e "$T/invalid-path.sfc" ] && [ ! -e "$T/invalid-id.sfc" ] || fail 'rejected ledger identity left an output file'
ok 'ledger generator rejects unknown ids and mismatched id/path pairs without writing output'

if [ "$MODE" = --control ]; then
  for row_id in $ROW_IDS; do
    case "$row_id" in
      apumix-dense) other_id=apumix-sparse ;;
      apumix-sparse) other_id=apumix-muted ;;
      apumix-muted) other_id=apumix-dense ;;
    esac
    wrong_path=$(path_for_id "$other_id")
    run_ledger_row "$other_id" "$wrong_path" "$T/wrong-row.sfc" || fail "wrong-row generator control could not build $other_id"
    wrong_sha=$(ledger_sha256 "$T/wrong-row.sfc")
    expected_sha=$(ledger_field "$row_id" sha256)
    [ "$wrong_sha" != "$expected_sha" ] || fail "wrong-row/hash control did not distinguish $other_id from $row_id"
  done
  ok 'wrong-row/hash negative control distinguishes every apu-mix fixture row from its next variant'
  printf 'AUDIO-STATS frames=127790 dc_offset_milli=32325178 clip_fraction_ppm=0 nonuniform=2 rms=32418 peak=32510\n' \
    > "$T/mutated-stats.log" || fail 'cannot write the mutated AUDIO-STATS line'
  if has_token "$T/mutated-stats.log" 'peak=32511'; then
    fail 'the AUDIO-STATS token matcher accepted a mutated peak=32510'
  fi
  ok 'the AUDIO-STATS token matcher rejects a mutated peak=32510'
  printf '\377' | dd of="$B/apumix-dense.sfc" bs=1 seek=0 conv=notrunc 2>/dev/null || fail 'cannot plant output-byte drift'
  if cmp -s "$A/apumix-dense.sfc" "$B/apumix-dense.sfc"; then
    fail 'byte-drift control did not detect its changed output'
  fi
  ok 'byte-drift negative control detects a changed emitted byte'
  echo 'FAIL-REASON: apumix.source injected byte drift was rejected as expected'
  exit 1
fi

REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
PROFILE="$CHECK_OUT/prefix-moved/share/superfriendo/profiles/s0-ntsc-lorom.profile"
[ -x "$REPLAY" ] && [ -s "$PROFILE" ] || {
  echo "ENV: the relocated runner or profile record is missing under $CHECK_OUT" >&2
  exit 2
}
# blob_len already came from spec_number (which fails on a missing key) and printf emits at least 0x00, so the execute
# echo is always derivable; no separate guard is needed.
exec_echo=$(printf '0x%02x' $(( (blob_len + 1) & 0xFF )))

observe() {  # observe IMAGE END FRAMES NAME MODE(profile|output|audio-only)
  local img=$1 end=$2 frames=$3 name=$4 mode=$5 work digest size rc
  work="$T/observe-$name"
  mkdir -p "$work" || fail "cannot create $work"
  digest=$(sha256_of "$img") || fail "no sha256 tool"
  size=$(wc -c < "$img" | tr -d '[:space:]')
  printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=%s\n---\n' \
    "$digest" "$size" "$end" > "$work/recording.xkqr" || fail "cannot write the recording for $name"
  {
    printf 'assert frame-count progress.frames == %s\n' "$frames"
    printf 'assert guest-wram-10 guest.wram.10.1 == 0xaa\n'
    printf 'assert guest-wram-11 guest.wram.11.1 == 0xbb\n'
    printf 'assert guest-wram-12 guest.wram.12.1 == 0xcc\n'
    printf 'assert guest-wram-13 guest.wram.13.1 == %s\n' "$exec_echo"
    printf 'assert guest-wram-14 guest.wram.14.1 == 0x5a\n'
    printf 'assert guest-wram-15 guest.wram.15.1 == 0xa5\n'
    printf 'assert guest-wram-16 guest.wram.16.1 == 1\n'
  } > "$work/expect.txt" || fail "cannot write the expect file for $name"
  case "$mode" in
    output)
      ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$img" --recording "$work/recording.xkqr" \
        --expect "$work/expect.txt" --profile-record "$PROFILE" --output-dir "$work/out" \
        --allow-nonsilent-audio --audio-stats > "$work/log" 2>&1 ;;
    audio-only)
      ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$img" --recording "$work/recording.xkqr" \
        --expect "$work/expect.txt" --profile-record "$PROFILE" --output-dir "$work/out" --audio-only \
        --allow-nonsilent-audio --audio-stats > "$work/log" 2>&1 ;;
    *)
      ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$img" --recording "$work/recording.xkqr" \
        --expect "$work/expect.txt" --profile s0-ntsc-lorom \
        --allow-nonsilent-audio --audio-stats > "$work/log" 2>&1 ;;
  esac
  rc=$?
  [ "$rc" = 0 ] || {
    grep -E '^(FAIL-REASON|REFUSED|ASSERT-FAIL)' "$work/log" | head -n 5
    fail "the relocated runner failed for $name (exit $rc)"
  }
}

observe "$A/apumix-dense.sfc" 85768320 240 dense audio-only
has_token "$T/observe-dense/log" 'frames=127790' || fail 'the dense AUDIO-STATS line is missing frames=127790'
has_token "$T/observe-dense/log" 'peak=32511' || fail 'the dense AUDIO-STATS line is missing peak=32511'
has_token "$T/observe-dense/log" 'clip_fraction_ppm=0' || fail 'the dense AUDIO-STATS line is missing clip_fraction_ppm=0'
audio_bytes=$(wc -c < "$T/observe-dense/out/audio.s16le" | tr -d '[:space:]')
[ "$audio_bytes" = 511160 ] || fail "the dense --audio-only export is $audio_bytes bytes, not the locked 511160"
video_bytes=$(wc -c < "$T/observe-dense/out/video.raw" | tr -d '[:space:]')
[ "$video_bytes" = 0 ] || fail "the dense --audio-only export wrote $video_bytes video bytes, expected the video stream to be skipped"
video_rows=$(grep -c '^video' "$T/observe-dense/out/streams.tsv" || true)
[ "$video_rows" = 0 ] || fail "the dense --audio-only streams.tsv carries $video_rows video rows"
ok 'the dense --audio-only run prints frames=127790 peak=32511 clip_fraction_ppm=0 and exports exactly 511160 audio bytes with no video stream'

observe "$A/apumix-sparse.sfc" 1500000 4 sparse output
has_token "$T/observe-sparse/log" 'peak=16002' || fail 'the sparse AUDIO-STATS line is missing peak=16002'
ok 'the sparse image prints peak=16002'

observe "$A/apumix-muted.sfc" 1500000 4 muted output
grep -Fqx 'AUDIO-STATS frames=2234 dc_offset_milli=0 clip_fraction_ppm=0 nonuniform=0 rms=0 peak=0' "$T/observe-muted/log" ||
  fail 'the muted image does not print the exact zero AUDIO-STATS line'
ok 'the muted image prints the exact zero AUDIO-STATS line'

echo 'apumix-source: three original generated apu-mix outputs, LoROM headers, declared KON/MVOL deltas, ledger binding and the dense/sparse/muted runner observations passed'
