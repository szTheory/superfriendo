#!/bin/bash
# checks/size-source.sh - source-owned size-and-mapping fixture contract (Phase 55, plan 55-02; SIZE-01, SIZE-02, SIZE-04).
# Proves the separate size-fixture family: two clean builds of the 3 MiB two-power-sum image, the 3 MiB + 512 copier
# image and the 3.5 MiB three-power image are byte-identical; the header, vectors, checksum pair and the two tag bytes
# parse independently; the copier image is the base plus a 512-byte prefix; the shape image is the base plus zero
# padding; every generated row is bound to its ledger id, path and sha256; the generator rejects a known id with the
# wrong path and an unknown id without writing output. `--control` maps each row to a different row and plants a byte
# in the second build, and requires the expected FAIL-REASON: size.source line. Never reads a full 3 MiB image with
# od: the byte checks use od -j/-N on one byte, dd and cmp.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
MODE=${1:-}
if [ "$#" -gt 1 ]; then echo 'usage: checks/size-source.sh [--control]' >&2; exit 2; fi
case "$MODE" in ''|--control) ;; *) echo 'usage: checks/size-source.sh [--control]' >&2; exit 2 ;; esac
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-size-source.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

IMAGE_NAMES='diag-size-3m.sfc diag-size-3m-copier.sfc diag-size-shape.sfc'
ROW_IDS='size-diag-3m size-diag-3m-copier size-diag-shape'

fail() { echo "FAIL-REASON: size.source $*"; exit 1; }
ok() { echo "ASSERT-OK: $*"; }
byte_at() { od -An -tu1 -j "$2" -N1 "$1" | tr -d ' \n'; }
word_at() {
  lo=$(byte_at "$1" "$2")
  hi=$(byte_at "$1" "$(( $2 + 1 ))")
  echo $((lo + hi * 256))
}
image_for_id() {
  case "$1" in
    size-diag-3m) echo diag-size-3m.sfc ;;
    size-diag-3m-copier) echo diag-size-3m-copier.sfc ;;
    size-diag-shape) echo diag-size-shape.sfc ;;
    *) return 1 ;;
  esac
}
path_for_id() { echo "generated:$(image_for_id "$1")"; }
run_generator() {
  output_dir=$1
  mkdir -p "$output_dir" || return 1
  /bin/bash scripts/gen-size.sh "$output_dir" > "$output_dir/generator.stdout" 2> "$output_dir/generator.stderr"
}
run_ledger_row() {
  local row_id row_path output_file
  row_id=$1
  row_path=$2
  output_file=$3
  GSD_LEDGER_FIXTURE_ID="$row_id" GSD_LEDGER_FIXTURE_PATH="$row_path" \
    /bin/bash scripts/gen-size.sh "$output_file" > "$T/row-generator.log" 2>&1
}

if [ "$MODE" = --control ]; then
  BASE="$T/control"
else
  BASE="$CHECK_OUT/fixtures/size-source"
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
ok 'all three generated size outputs are byte-identical across clean builds'

BASE_IMG="$A/diag-size-3m.sfc"
COPIER="$A/diag-size-3m-copier.sfc"
SHAPE="$A/diag-size-shape.sfc"
[ "$(wc -c < "$BASE_IMG" | tr -d ' ')" = 3145728 ] || fail 'base image is not the 3 MiB two-power sum'
[ "$(byte_at "$BASE_IMG" 32725)" = 32 ] || fail 'LoROM map-mode byte is not 0x20'
[ "$(byte_at "$BASE_IMG" 32726)" = 0 ] || fail 'cartridge-type byte is not 0'
[ "$(byte_at "$BASE_IMG" 32727)" = 12 ] || fail 'ROM size code is not 12 (declared 4 MiB)'
[ "$(byte_at "$BASE_IMG" 32728)" = 0 ] || fail 'SRAM size is not zero'
[ "$(byte_at "$BASE_IMG" 32729)" = 1 ] || fail 'region byte is not the authored value 1'
[ "$(word_at "$BASE_IMG" 32764)" = 32768 ] || fail 'reset vector does not target $8000'
[ "$(byte_at "$BASE_IMG" 0)" = 120 ] || fail 'guest entry is not SEI at file 0x0000'
[ "$(byte_at "$BASE_IMG" 1)" = 24 ] || fail 'guest entry is not CLC at file 0x0001'
[ "$(byte_at "$BASE_IMG" 2)" = 251 ] || fail 'guest entry is not XCE at file 0x0002'
checksum=$(word_at "$BASE_IMG" 32734)
complement=$(word_at "$BASE_IMG" 32732)
[ $((checksum ^ complement)) -eq 65535 ] || fail 'header checksum and complement are inconsistent'
ok 'supported LoROM header, reset vector, guest entry and checksum pair parse independently'

[ "$(byte_at "$BASE_IMG" 1081344)" = 167 ] || fail 'discriminator tag is missing at file 0x108000'
[ "$(byte_at "$BASE_IMG" 2129920)" = 179 ] || fail 'top-mirror tag is missing at file 0x208000'
[ "$(byte_at "$BASE_IMG" 32768)" = 90 ] || fail 'the byte a naive mask would read (file 0x008000) is not the fill'
grep -qi 'does not use SRAM' fixtures/size/diag-size.spec || fail 'readable size spec does not state its no-SRAM contract'
ok 'the discriminator and top-mirror tags sit at their file offsets and the naive-mask alternative is the fill'

[ "$(wc -c < "$COPIER" | tr -d ' ')" = 3146240 ] || fail 'copier transform is not exactly +512 bytes'
dd if="$COPIER" of="$T/copier-payload" bs=512 skip=1 2>/dev/null || fail 'cannot read copier payload'
cmp -s "$T/copier-payload" "$BASE_IMG" || fail 'copier transform changed bytes beyond its prefix'
[ "$(wc -c < "$SHAPE" | tr -d ' ')" = 3670016 ] || fail 'shape transform has the wrong size'
dd if="$SHAPE" of="$T/shape-head" bs=1048576 count=3 2>/dev/null || fail 'cannot read the shape head'
cmp -s "$T/shape-head" "$BASE_IMG" || fail 'shape transform changed the base image'
dd if="$SHAPE" of="$T/shape-tail" bs=1048576 skip=3 2>/dev/null || fail 'cannot read the shape tail'
[ "$(tr -d '\000' < "$T/shape-tail" | wc -c | tr -d ' ')" = 0 ] || fail 'shape padding is not all zero bytes'
ok 'the copier image is the base plus a 512-byte prefix and the shape image is the base plus zero padding'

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
ok 'each generated size fixture row selects its own exact output and matches its ledger hash'
if GSD_LEDGER_FIXTURE_ID=size-diag-3m GSD_LEDGER_FIXTURE_PATH=generated:diag-size-3m-copier.sfc \
    /bin/bash scripts/gen-size.sh "$T/invalid-path.sfc" > "$T/invalid-path.log" 2>&1; then
  fail 'ledger generator accepted a known id with the wrong generated path'
fi
if GSD_LEDGER_FIXTURE_ID=size-diag-unlisted GSD_LEDGER_FIXTURE_PATH=generated:diag-size-unlisted.sfc \
    /bin/bash scripts/gen-size.sh "$T/invalid-id.sfc" > "$T/invalid-id.log" 2>&1; then
  fail 'ledger generator accepted an unknown fixture id and path'
fi
[ ! -e "$T/invalid-path.sfc" ] && [ ! -e "$T/invalid-id.sfc" ] || fail 'rejected ledger identity left an output file'
ok 'ledger generator rejects unknown ids and mismatched id/path pairs without writing output'

if [ "$MODE" = --control ]; then
  for row_id in $ROW_IDS; do
    case "$row_id" in
      size-diag-3m) other_id=size-diag-3m-copier ;;
      size-diag-3m-copier) other_id=size-diag-shape ;;
      size-diag-shape) other_id=size-diag-3m ;;
    esac
    wrong_path=$(path_for_id "$other_id")
    run_ledger_row "$other_id" "$wrong_path" "$T/wrong-row.sfc" || fail "wrong-row generator control could not build $other_id"
    wrong_sha=$(ledger_sha256 "$T/wrong-row.sfc")
    expected_sha=$(ledger_field "$row_id" sha256)
    [ "$wrong_sha" != "$expected_sha" ] || fail "wrong-row/hash control did not distinguish $other_id from $row_id"
  done
  ok 'wrong-row/hash negative control distinguishes every size fixture row from its next variant'
  printf '\377' | dd of="$B/diag-size-3m.sfc" bs=1 seek=0 conv=notrunc 2>/dev/null || fail 'cannot plant output-byte drift'
  if cmp -s "$A/diag-size-3m.sfc" "$B/diag-size-3m.sfc"; then
    fail 'byte-drift control did not detect its changed output'
  fi
  ok 'byte-drift negative control detects a changed emitted byte'
  echo 'FAIL-REASON: size.source injected byte drift was rejected as expected'
  exit 1
fi

echo 'size-source: three original generated outputs, two-part tag mapping, copier strip and three-power refusal transforms passed'
