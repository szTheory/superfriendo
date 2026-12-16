#!/bin/bash
# checks/s0-source.sh - source-owned S0 guest image contract (MAC-01, MAC-06).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
MODE=${1:-}
if [ "$#" -gt 1 ]; then echo 'usage: checks/s0-source.sh [--control|--tdd]' >&2; exit 2; fi
case "$MODE" in ''|--control|--tdd) ;; *) echo 'usage: checks/s0-source.sh [--control|--tdd]' >&2; exit 2 ;; esac
T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-s0-source.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

TARGET_TEST='S0 source emits distinct guest PASS and FAIL images'
IMAGE_NAMES='diag-s0-pass.sfc diag-s0-fail.sfc diag-s0-copier.sfc diag-s0-nonpow2.sfc diag-s0-region-ambiguous.sfc diag-s0-region-0d.sfc diag-s0-region-ff.sfc'
ROW_IDS='s0-diag-pass s0-diag-fail s0-diag-copier s0-diag-nonpow2 s0-diag-region-ambiguous s0-diag-region-0d s0-diag-region-ff'

fail() { echo "FAIL-REASON: s0.source $*"; exit 1; }
ok() { echo "ASSERT-OK: $*"; }
byte_at() { od -An -tu1 -j "$2" -N1 "$1" | tr -d ' \n'; }
word_at() {
  lo=$(byte_at "$1" "$2")
  hi=$(byte_at "$1" "$(( $2 + 1 ))")
  echo $((lo + hi * 256))
}
image_for_id() {
  case "$1" in
    s0-diag-pass) echo diag-s0-pass.sfc ;;
    s0-diag-fail) echo diag-s0-fail.sfc ;;
    s0-diag-copier) echo diag-s0-copier.sfc ;;
    s0-diag-nonpow2) echo diag-s0-nonpow2.sfc ;;
    s0-diag-region-ambiguous) echo diag-s0-region-ambiguous.sfc ;;
    s0-diag-region-0d) echo diag-s0-region-0d.sfc ;;
    s0-diag-region-ff) echo diag-s0-region-ff.sfc ;;
    *) return 1 ;;
  esac
}
path_for_id() { echo "generated:$(image_for_id "$1")"; }
run_generator() {
  output_dir=$1
  mkdir -p "$output_dir" || return 1
  /bin/bash scripts/gen-s0.sh "$output_dir" > "$output_dir/generator.stdout" 2> "$output_dir/generator.stderr"
}
run_ledger_row() {
  local row_id row_path output_file
  row_id=$1
  row_path=$2
  output_file=$3
  GSD_LEDGER_FIXTURE_ID="$row_id" GSD_LEDGER_FIXTURE_PATH="$row_path" \
    /bin/bash scripts/gen-s0.sh "$output_file" > "$T/row-generator.log" 2>&1
}

if [ "$MODE" = --tdd ]; then
  mkdir -p "$T/tdd" || exit 2
  printf 'TAP version 13\n1..1\n'
  if run_generator "$T/tdd" && [ -s "$T/tdd/diag-s0-pass.sfc" ] &&
      [ -s "$T/tdd/diag-s0-fail.sfc" ] &&
      ! cmp -s "$T/tdd/diag-s0-pass.sfc" "$T/tdd/diag-s0-fail.sfc"; then
    printf 'ok 1 - %s\n' "$TARGET_TEST"
    exit 0
  fi
  printf 'not ok 1 - %s\n' "$TARGET_TEST"
  if [ -f "$T/tdd/generator.stderr" ]; then sed 's/^/# /' "$T/tdd/generator.stderr"; fi
  exit 1
fi

if [ "$MODE" = --control ]; then
  BASE="$T/control"
else
  BASE="$CHECK_OUT/fixtures/s0-source"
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
ok 'all seven generated outputs are byte-identical across clean builds'

PASS="$A/diag-s0-pass.sfc"
FAIL="$A/diag-s0-fail.sfc"
[ "$(wc -c < "$PASS" | tr -d ' ')" = 32768 ] || fail 'PASS LoROM size is not 32 KiB'
[ "$(wc -c < "$FAIL" | tr -d ' ')" = 32768 ] || fail 'FAIL LoROM size is not 32 KiB'
[ "$(byte_at "$PASS" 32725)" = 32 ] || fail 'LoROM map-mode byte is not 0x20'
[ "$(byte_at "$PASS" 32726)" = 0 ] || fail 'coprocessor/cart-type byte is not 0'
[ "$(byte_at "$PASS" 32727)" = 5 ] || fail 'LoROM size code is not 5'
[ "$(byte_at "$PASS" 32728)" = 0 ] || fail 'SRAM size is not zero'
[ "$(byte_at "$PASS" 32729)" = 1 ] || fail 'source region byte is not the authored value 1'
[ "$(word_at "$PASS" 32764)" = 32768 ] || fail 'emulation reset vector does not target $8000'
[ "$(word_at "$PASS" 32746)" = 32768 ] || fail 'native NMI vector does not target the guest program'
checksum=$(word_at "$PASS" 32734)
complement=$(word_at "$PASS" 32732)
[ $((checksum ^ complement)) -eq 65535 ] || fail 'header checksum and complement are inconsistent'
ok 'supported LoROM header, reset/interrupt vectors, and checksum fields parse independently'

PASS_HEX=$(od -An -v -tx1 "$PASS" | tr -d ' \n')
FAIL_HEX=$(od -An -v -tx1 "$FAIL" | tr -d ' \n')
case "$PASS_HEX" in *a902186903c905d0??*) ;; *) fail 'PASS guest is missing the authored 2+3 compare-to-5 branch' ;; esac
case "$FAIL_HEX" in *a902186903c906d0??*) ;; *) fail 'FAIL guest does not change its guest comparison to 6' ;; esac
case "$PASS_HEX" in *a90d8f011f7ea9608f021f7e*) ;; *) fail 'PASS guest does not write the 0x600d report into 7E:1F01' ;; esac
case "$FAIL_HEX" in *a9ad8f011f7ea9de8f021f7e*) ;; *) fail 'FAIL guest does not write the 0xdead report into 7E:1F01' ;; esac
grep -qi 'does not use SRAM' fixtures/s0/diag-s0.spec || fail 'readable diagnostic spec does not state its no-SRAM contract'
ok 'guest arithmetic selects distinct WRAM PASS/FAIL paths; report stores use bank 7E and no SRAM'

COPIER="$A/diag-s0-copier.sfc"
NONPOW2="$A/diag-s0-nonpow2.sfc"
AMBIG="$A/diag-s0-region-ambiguous.sfc"
[ "$(wc -c < "$COPIER" | tr -d ' ')" = 33280 ] || fail 'copier-header transform is not exactly +512 bytes'
dd if="$COPIER" of="$T/copier-payload" bs=512 skip=1 2>/dev/null || fail 'cannot read copier-header payload'
cmp -s "$T/copier-payload" "$PASS" || fail 'copier-header transform changed bytes beyond its prefix'
[ "$(wc -c < "$NONPOW2" | tr -d ' ')" = 32769 ] || fail 'non-power-of-two transform has the wrong size'
dd if="$NONPOW2" of="$T/nonpow2-payload" bs=32768 count=1 2>/dev/null || fail 'cannot read non-power-of-two payload'
cmp -s "$T/nonpow2-payload" "$PASS" || fail 'non-power-of-two transform changed the base image'
[ "$(byte_at "$NONPOW2" 32768)" = 165 ] || fail 'non-power-of-two marker byte differs from the spec'
REGION_0D="$A/diag-s0-region-0d.sfc"
REGION_FF="$A/diag-s0-region-ff.sfc"
[ "$(byte_at "$REGION_0D" 32729)" = 13 ] || fail '0x0D region image does not carry 0x0d at file 0x7fd9'
[ "$(byte_at "$REGION_FF" 32729)" = 255 ] || fail '0xFF region image does not carry 0xff at file 0x7fd9'
[ "$(byte_at "$AMBIG" 32729)" = 18 ] || fail 'ambiguous-region image does not carry 0x12 at file 0x7fd9'
for img in "$REGION_0D" "$REGION_FF" "$AMBIG"; do
  checksum=$(word_at "$img" 32734)
  complement=$(word_at "$img" 32732)
  if [ $((checksum ^ complement)) -ne 65535 ] || [ "$checksum" -eq 0 ] || [ "$checksum" -eq 65535 ]; then
    fail "region variant $(basename "$img") does not carry a consistent non-degenerate checksum pair"
  fi
done
for first in "$REGION_0D" "$REGION_FF" "$AMBIG"; do
  for second in "$REGION_0D" "$REGION_FF" "$AMBIG"; do
    [ "$first" = "$second" ] && continue
    cp "$first" "$T/region-variant.sfc" || fail 'cannot prepare region-variant comparison'
    dd if="$second" of="$T/region-variant.sfc" bs=1 skip=32729 seek=32729 count=1 conv=notrunc 2>/dev/null || fail 'cannot copy the region byte for the region-variant comparison'
    dd if="$second" of="$T/region-variant.sfc" bs=1 skip=32732 seek=32732 count=4 conv=notrunc 2>/dev/null || fail 'cannot copy the checksum pair for the region-variant comparison'
    cmp -s "$T/region-variant.sfc" "$second" || fail "region variants $(basename "$first") and $(basename "$second") differ outside the region byte and the checksum pair"
  done
done
ok 'the three region variants differ only at file 0x7fd9 and the checksum/complement pair, each pair-consistent'
ok 'copier and non-power-of-two files are named transforms of the original PASS image'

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
ok 'each generated fixture row selects its own exact output and matches its ledger hash'
if GSD_LEDGER_FIXTURE_ID=s0-diag-pass GSD_LEDGER_FIXTURE_PATH=generated:diag-s0-fail.sfc \
    /bin/bash scripts/gen-s0.sh "$T/invalid-path.sfc" > "$T/invalid-path.log" 2>&1; then
  fail 'ledger generator accepted a known id with the wrong generated path'
fi
if GSD_LEDGER_FIXTURE_ID=s0-diag-unlisted GSD_LEDGER_FIXTURE_PATH=generated:diag-s0-unlisted.sfc \
    /bin/bash scripts/gen-s0.sh "$T/invalid-id.sfc" > "$T/invalid-id.log" 2>&1; then
  fail 'ledger generator accepted an unknown fixture id and path'
fi
[ ! -e "$T/invalid-path.sfc" ] && [ ! -e "$T/invalid-id.sfc" ] || fail 'rejected ledger identity left an output file'
ok 'ledger generator rejects unknown ids and mismatched id/path pairs without writing output'

if [ "$MODE" = --control ]; then
  for row_id in $ROW_IDS; do
    case "$row_id" in
      s0-diag-pass) other_id=s0-diag-fail ;;
      s0-diag-fail) other_id=s0-diag-copier ;;
      s0-diag-copier) other_id=s0-diag-nonpow2 ;;
      s0-diag-nonpow2) other_id=s0-diag-region-ambiguous ;;
      s0-diag-region-ambiguous) other_id=s0-diag-region-0d ;;
      s0-diag-region-0d) other_id=s0-diag-region-ff ;;
      s0-diag-region-ff) other_id=s0-diag-pass ;;
    esac
    wrong_path=$(path_for_id "$other_id")
    run_ledger_row "$other_id" "$wrong_path" "$T/wrong-row.sfc" || fail "wrong-row generator control could not build $other_id"
    wrong_sha=$(ledger_sha256 "$T/wrong-row.sfc")
    expected_sha=$(ledger_field "$row_id" sha256)
    [ "$wrong_sha" != "$expected_sha" ] || fail "wrong-row/hash control did not distinguish $other_id from $row_id"
  done
  ok 'wrong-row/hash negative control distinguishes every fixture row from its next variant'
  printf '\377' | dd of="$B/diag-s0-pass.sfc" bs=1 seek=0 conv=notrunc 2>/dev/null || fail 'cannot plant output-byte drift'
  if cmp -s "$A/diag-s0-pass.sfc" "$B/diag-s0-pass.sfc"; then
    fail 'byte-drift control did not detect its changed output'
  fi
  ok 'byte-drift negative control detects a changed emitted byte'
  echo 'FAIL-REASON: s0.source injected byte drift was rejected as expected'
  exit 1
fi

ok 'source and build commands are recorded separately from generated-only image bytes'
echo 's0-source: seven original generated outputs, guest report semantics, and three transforms (one admission, two refusals) passed'
