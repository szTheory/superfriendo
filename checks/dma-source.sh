#!/bin/bash
# checks/dma-source.sh - source-owned DMA address-adjust fixture contract (Phase 63, plan 63-01; DMAD-01..04, EVID-01..03).
# Proves the separate DMA fixture family: two clean builds of the three 32 KiB images are byte-identical; the LoROM
# header, reset vector and checksum pair parse independently; each image's declared $4300 control byte reads back at
# its declared offset from fixtures/dma/dma-diag.spec; every generated row is bound to its ledger id, path and sha256;
# the generator rejects a known id with the wrong path and an unknown id without writing output. `--control` maps each
# row to a different row, plants a byte in the second build and requires the expected FAIL-REASON: dma.source line.
# Never reads a full 32 KiB image with od: the byte checks use od -j/-N on one byte, dd and cmp.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
MODE=${1:-}
if [ "$#" -gt 1 ]; then echo 'usage: checks/dma-source.sh [--control]' >&2; exit 2; fi
case "$MODE" in ''|--control) ;; *) echo 'usage: checks/dma-source.sh [--control]' >&2; exit 2 ;; esac
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-dma-source.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

SPEC='fixtures/dma/dma-diag.spec'
IMAGE_NAMES='diag-dma-fixed-vram.sfc diag-dma-fixed-oam.sfc diag-dma-decrement.sfc'
ROW_IDS='dma-diag-fixed-vram dma-diag-fixed-oam dma-diag-decrement'

fail() { echo "FAIL-REASON: dma.source $*"; exit 1; }
ok() { echo "ASSERT-OK: $*"; }
byte_at() { od -An -tu1 -j "$2" -N1 "$1" | tr -d ' \n'; }
word_at() {
  lo=$(byte_at "$1" "$2")
  hi=$(byte_at "$1" "$(( $2 + 1 ))")
  echo $((lo + hi * 256))
}
spec_value() {  # spec_value KEY : the declared value of `KEY=VALUE` in the DMA spec
  sed -n "s/^$1=//p" "$SPEC" | head -n 1
}
spec_number() {  # spec_number KEY : the declared value normalized to decimal (0x hex or decimal)
  v=$(spec_value "$1")
  [ -n "$v" ] || fail "spec key $1 is missing"
  echo $((v))
}
image_for_id() {
  case "$1" in
    dma-diag-fixed-vram) echo diag-dma-fixed-vram.sfc ;;
    dma-diag-fixed-oam) echo diag-dma-fixed-oam.sfc ;;
    dma-diag-decrement) echo diag-dma-decrement.sfc ;;
    *) return 1 ;;
  esac
}
path_for_id() { echo "generated:$(image_for_id "$1")"; }
control_offset_for_id() {
  case "$1" in
    dma-diag-fixed-vram) spec_number fixed_vram_control_offset ;;
    dma-diag-fixed-oam) spec_number fixed_oam_control_offset ;;
    dma-diag-decrement) spec_number decrement_control_offset ;;
    *) return 1 ;;
  esac
}
control_value_for_id() {
  case "$1" in
    dma-diag-fixed-vram) spec_number fixed_vram_control_value ;;
    dma-diag-fixed-oam) spec_number fixed_oam_control_value ;;
    dma-diag-decrement) spec_number decrement_control_value ;;
    *) return 1 ;;
  esac
}
run_generator() {
  output_dir=$1
  mkdir -p "$output_dir" || return 1
  /bin/bash scripts/gen-dma.sh "$output_dir" > "$output_dir/generator.stdout" 2> "$output_dir/generator.stderr"
}
run_ledger_row() {
  local row_id row_path output_file
  row_id=$1
  row_path=$2
  output_file=$3
  GSD_LEDGER_FIXTURE_ID="$row_id" GSD_LEDGER_FIXTURE_PATH="$row_path" \
    /bin/bash scripts/gen-dma.sh "$output_file" > "$T/row-generator.log" 2>&1
}

if [ "$MODE" = --control ]; then
  BASE="$T/control"
else
  BASE="$CHECK_OUT/fixtures/dma-source"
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
ok 'all three generated DMA outputs are byte-identical across clean builds'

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

for row_id in $ROW_IDS; do
  name=$(image_for_id "$row_id") || fail "unknown fixture row id $row_id"
  offset=$(control_offset_for_id "$row_id") || fail "no declared control offset for $row_id"
  value=$(control_value_for_id "$row_id") || fail "no declared control value for $row_id"
  actual=$(byte_at "$A/$name" "$offset")
  [ "$actual" = "$value" ] || fail "$name declared control byte at offset $offset is $actual, spec says $value"
done
ok 'each image carries its declared $4300 control byte at its declared offset'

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
ok 'each generated DMA fixture row selects its own exact output and matches its ledger hash'
if GSD_LEDGER_FIXTURE_ID=dma-diag-fixed-vram GSD_LEDGER_FIXTURE_PATH=generated:diag-dma-fixed-oam.sfc \
    /bin/bash scripts/gen-dma.sh "$T/invalid-path.sfc" > "$T/invalid-path.log" 2>&1; then
  fail 'ledger generator accepted a known id with the wrong generated path'
fi
if GSD_LEDGER_FIXTURE_ID=dma-diag-unlisted GSD_LEDGER_FIXTURE_PATH=generated:diag-dma-unlisted.sfc \
    /bin/bash scripts/gen-dma.sh "$T/invalid-id.sfc" > "$T/invalid-id.log" 2>&1; then
  fail 'ledger generator accepted an unknown fixture id and path'
fi
[ ! -e "$T/invalid-path.sfc" ] && [ ! -e "$T/invalid-id.sfc" ] || fail 'rejected ledger identity left an output file'
ok 'ledger generator rejects unknown ids and mismatched id/path pairs without writing output'

if [ "$MODE" = --control ]; then
  for row_id in $ROW_IDS; do
    case "$row_id" in
      dma-diag-fixed-vram) other_id=dma-diag-fixed-oam ;;
      dma-diag-fixed-oam) other_id=dma-diag-decrement ;;
      dma-diag-decrement) other_id=dma-diag-fixed-vram ;;
    esac
    wrong_path=$(path_for_id "$other_id")
    run_ledger_row "$other_id" "$wrong_path" "$T/wrong-row.sfc" || fail "wrong-row generator control could not build $other_id"
    wrong_sha=$(ledger_sha256 "$T/wrong-row.sfc")
    expected_sha=$(ledger_field "$row_id" sha256)
    [ "$wrong_sha" != "$expected_sha" ] || fail "wrong-row/hash control did not distinguish $other_id from $row_id"
  done
  ok 'wrong-row/hash negative control distinguishes every DMA fixture row from its next variant'
  printf '\377' | dd of="$B/diag-dma-fixed-vram.sfc" bs=1 seek=0 conv=notrunc 2>/dev/null || fail 'cannot plant output-byte drift'
  if cmp -s "$A/diag-dma-fixed-vram.sfc" "$B/diag-dma-fixed-vram.sfc"; then
    fail 'byte-drift control did not detect its changed output'
  fi
  ok 'byte-drift negative control detects a changed emitted byte'
  echo 'FAIL-REASON: dma.source injected byte drift was rejected as expected'
  exit 1
fi

echo 'dma-source: three original generated DMA outputs, LoROM headers, declared control bytes and ledger binding passed'
