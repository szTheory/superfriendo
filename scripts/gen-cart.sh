#!/bin/bash
# scripts/gen-cart.sh - build the original cartridge guest images with the existing clang/C17 toolchain.
# Normal use writes every generated-only image under OUTPUT_DIR. The fixture-ledger runner supplies
# GSD_LEDGER_FIXTURE_ID and GSD_LEDGER_FIXTURE_PATH; in that mode this script writes only the exact row's image
# to the requested output file and rejects every id/path pair it does not know.
# `scripts/gen-cart.sh --selftest` runs the generator controls (strict reader, determinism, alias audit, ledger refusal).
# The compile is -O0 on purpose: a byte emitter of a few hundred lines gains nothing from optimisation, and the
# ledger builds each row twice (the strict warning flags stay).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
SPEC="$ROOT/fixtures/s0/diag-cart.spec"
CC=${CC:-clang}

if [ ! -f "$SPEC" ]; then
  echo 'gen-cart: cartridge spec is missing' >&2
  exit 2
fi
if ! command -v "$CC" >/dev/null 2>&1; then
  echo "gen-cart: C17 compiler is unavailable: $CC" >&2
  exit 2
fi

TMP=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-gen-cart.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
"$CC" -std=c17 -O0 -Wall -Wextra -Werror -pedantic \
  -o "$TMP/gen-cart" "$ROOT/tools/gen-cart.c" || exit 2

if [ "${1:-}" = "--selftest" ]; then
  [ "$#" -eq 1 ] || { echo 'usage: scripts/gen-cart.sh --selftest' >&2; exit 2; }
  fail_control() { echo "FAIL-REASON: cart.gen-control $1"; exit 1; }
  # expect_refusal NAME SPEC [TEXT]: the generator must exit non-zero, write no image and (when TEXT is given) print TEXT.
  expect_refusal() {
    local name=$1 spec=$2 text=${3:-} out="$TMP/ctl-$1"
    mkdir -p "$out" || exit 2
    if "$TMP/gen-cart" "$spec" "$out" > "$out.log" 2>&1; then fail_control "$name"; fi
    [ -z "$(ls "$out")" ] || fail_control "$name wrote an image"
    if [ -n "$text" ] && ! grep -q "$text" "$out.log"; then fail_control "$name"; fi
    echo "CONTROL $name detected"
  }
  # the reference spec builds
  mkdir -p "$TMP/base" || exit 2
  "$TMP/gen-cart" "$SPEC" "$TMP/base" || fail_control base-spec
  # unknown key
  { cat "$SPEC"; echo 'bogus_key=1'; } > "$TMP/unknown.spec"
  expect_refusal strict-unknown-key "$TMP/unknown.spec" 'unknown spec key'
  # duplicate key
  { cat "$SPEC"; echo 'fill_byte=0x55'; } > "$TMP/dup.spec"
  expect_refusal strict-duplicate-key "$TMP/dup.spec" 'duplicate spec key'
  # missing key
  grep -v '^report_scratch_offset=' "$SPEC" > "$TMP/missing.spec"
  expect_refusal strict-missing-key "$TMP/missing.spec" 'missing spec key'
  # alias audit: marker 3 equal to the fill byte must be refused as cart.alias
  sed 's/^marker_3_tag=.*/marker_3_tag=0x55/' "$SPEC" > "$TMP/alias.spec"
  expect_refusal alias-audit-fill-tag "$TMP/alias.spec" 'cart.alias'
  # alias audit: two markers sharing one tag is refused
  sed 's/^marker_3_tag=.*/marker_3_tag=0xa1/' "$SPEC" > "$TMP/alias2.spec"
  expect_refusal alias-audit-shared-tag "$TMP/alias2.spec" 'cart.alias'
  # alias audit: a read set that cannot tell any wrong address formula from the truth (every read at $C0:0100) is refused
  sed -e 's/^\(read_[0-9][0-9]_addr\)=.*/\1=0xc00100/' -e 's/^\(read_[0-9][0-9]_marker\)=.*/\1=1/' "$SPEC" > "$TMP/alias3.spec"
  expect_refusal alias-audit-undiscriminated "$TMP/alias3.spec" 'cart.alias'
  # fail twin expectation equal to the pass expectation is refused
  sed 's/^fail_override_marker=.*/fail_override_marker=2/' "$SPEC" > "$TMP/twin.spec"
  expect_refusal twin-same-expectation "$TMP/twin.spec" 'fail twin expectation'
  # SRAM guest alias audit: a pattern xor of 0x00 makes p(0) equal the blank value, refused as cart.alias
  sed 's/^sg_pattern_xor=.*/sg_pattern_xor=0x00/' "$SPEC" > "$TMP/sgxor.spec"
  expect_refusal sram-audit-xor-zero "$TMP/sgxor.spec" 'cart.alias'
  # SRAM guest: a pass sum literal that is not the pattern sum is refused (cart.expect), the twin sum equal to it is refused
  sed 's/^sg_sum_pass=.*/sg_sum_pass=0xfc02/' "$SPEC" > "$TMP/sgsum.spec"
  expect_refusal sram-audit-wrong-sum "$TMP/sgsum.spec" 'cart.expect'
  sed 's/^sg_sum_fail=.*/sg_sum_fail=0xfc00/' "$SPEC" > "$TMP/sgtwin.spec"
  expect_refusal sram-twin-equal-sum "$TMP/sgtwin.spec" 'sums must be distinct'
  # determinism: a second build is byte-identical
  mkdir -p "$TMP/base2" || exit 2
  "$TMP/gen-cart" "$SPEC" "$TMP/base2" || fail_control determinism
  for f in diag-hirom-pass.sfc diag-hirom-fail.sfc diag-sram-pass.sfc diag-sram-fail.sfc; do
    cmp -s "$TMP/base/$f" "$TMP/base2/$f" || fail_control determinism
  done
  echo 'CONTROL determinism detected'
  # ledger mode refuses an unknown id/path pair
  if GSD_LEDGER_FIXTURE_ID=cart-unknown GSD_LEDGER_FIXTURE_PATH=generated:diag-unknown.sfc \
       /bin/bash "$0" "$TMP/unknown.out" > "$TMP/unknown-ledger.log" 2>&1; then
    fail_control ledger-unknown-pair
  fi
  grep -q 'unknown fixture-ledger identity' "$TMP/unknown-ledger.log" || fail_control ledger-unknown-pair
  [ ! -e "$TMP/unknown.out" ] || fail_control ledger-unknown-pair
  echo 'CONTROL ledger-unknown-pair detected'
  exit 0
fi

if [ "${GSD_LEDGER_FIXTURE_ID+x}" = x ] || [ "${GSD_LEDGER_FIXTURE_PATH+x}" = x ]; then
  [ "$#" -eq 1 ] || { echo 'gen-cart: ledger mode requires one output file' >&2; exit 2; }
  ID=${GSD_LEDGER_FIXTURE_ID:-}
  PATH_IN=${GSD_LEDGER_FIXTURE_PATH:-}
  case "$ID|$PATH_IN" in
    cart-hirom-pass\|generated:diag-hirom-pass.sfc) IMAGE=diag-hirom-pass.sfc ;;
    cart-hirom-fail\|generated:diag-hirom-fail.sfc) IMAGE=diag-hirom-fail.sfc ;;
    cart-sram-pass\|generated:diag-sram-pass.sfc) IMAGE=diag-sram-pass.sfc ;;
    cart-sram-fail\|generated:diag-sram-fail.sfc) IMAGE=diag-sram-fail.sfc ;;
    *) echo "gen-cart: unknown fixture-ledger identity: $ID ($PATH_IN)" >&2; exit 2 ;;
  esac
  mkdir -p "$TMP/images" "$(dirname "$1")" || exit 2
  "$TMP/gen-cart" "$SPEC" "$TMP/images" || exit 2
  cp "$TMP/images/$IMAGE" "$1" || exit 2
  exit 0
fi

[ "$#" -eq 1 ] || { echo 'usage: scripts/gen-cart.sh OUTPUT_DIR | --selftest' >&2; exit 2; }
mkdir -p "$1" || exit 2
"$TMP/gen-cart" "$SPEC" "$1"
