#!/bin/bash
# checks/dma-controls.sh - non-vacuity controls for the DMA address-adjust cases (Phase 63, plan 63-02; EVID-04).
# Each case runs against a copy of the LIVE ledgered image under CHECK_OUT/fixtures/dma-source/run-a with exactly
# one declared $4300 control byte changed at its declared offset (fixtures/dma/dma-diag.spec):
#   dma.fixed-vram  0x09 -> 0x01  (adjust 01 fixed -> 00 increment; VRAM word $0000 becomes 0x2211)
#   dma.fixed-oam   0x08 -> 0x00  (adjust 01 fixed -> 00 increment; OAM[1] becomes 0x22)
#   dma.decrement   0x11 -> 0x01  (adjust 10 decrement -> 00 increment; VRAM word $0100 becomes 0x9988)
# A variant passes only when the case exits exactly 1 and prints its own `FAIL-REASON: coretest.<name>` line; an
# exit-0 run (no failure), any other token, or a patch that changes nothing is refused, so no variant can silently
# test nothing. `--control` runs the UNPATCHED image declared as an expected failure: it passes, so the wrapper
# must print `FAIL-REASON: dma.controls no-failure` and exit 1 (proves the declared-failure comparison is not
# vacuous). No mutated image is committed: every variant is built at run time from the live ledgered bytes.
# Output: `VARIANT <name> ok failed=control-<value>`, then `DMA-CONTROLS ok variants=3`.
# Exit 0 pass, 1 finding, 2 environment. Bash 3.2.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: dma-controls.sh [--control]" >&2; exit 2 ;;
esac

mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
SPEC=fixtures/dma/dma-diag.spec
[ -f "$SPEC" ] || { echo "ENV: $SPEC is missing" >&2; exit 2; }
D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-dmactl.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

spec_number() {  # spec_number KEY : the declared value of `KEY=VALUE` in the DMA spec, normalized to decimal
  local v
  v=$(sed -n "s/^$1=//p" "$SPEC" | head -n 1)
  [ -n "$v" ] || { echo "ENV: spec key $1 is missing" >&2; exit 2; }
  echo $((v))
}
byte_at() { od -An -tu1 -j "$2" -N1 "$1" | tr -d ' \n'; }
patch_byte() {  # patch_byte FILE OFFSET VALUE : write the one byte VALUE at OFFSET in place
  local oct
  oct=$(printf '%03o' "$3")
  printf "\\$oct" | dd of="$1" bs=1 seek="$2" conv=notrunc 2>/dev/null
}
variant_image() {
  case "$1" in
    dma.fixed-vram) echo diag-dma-fixed-vram.sfc ;;
    dma.fixed-oam) echo diag-dma-fixed-oam.sfc ;;
    dma.decrement) echo diag-dma-decrement.sfc ;;
    *) return 1 ;;
  esac
}
variant_keys() {  # variant_keys NAME : `OFFSET_KEY VALUE_KEY NEW_CONTROL` for the case
  case "$1" in
    dma.fixed-vram) echo 'fixed_vram_control_offset fixed_vram_control_value 1' ;;
    dma.fixed-oam) echo 'fixed_oam_control_offset fixed_oam_control_value 0' ;;
    dma.decrement) echo 'decrement_control_offset decrement_control_value 1' ;;
    *) return 1 ;;
  esac
}

. "$ROOT/scripts/lib/ensure-dma-fixtures.sh" || exit 2
ensure_dma_fixtures "$CHECK_OUT" "$ROOT" || exit 2
# shellcheck source=../scripts/lib/coretests.sh
. "$ROOT/scripts/lib/coretests.sh" || exit 2
coretests_build
RC=$?
[ "$RC" = 0 ] || exit "$RC"
BIN=$CORETESTS_BIN

if [ "$CONTROL" = 1 ]; then
  # The unpatched fixed-vram image, declared to fail: nothing fails, so the declared failure is missing.
  dir="$D/control"
  mkdir -p "$dir/fixtures/dma-source/run-a" || exit 2
  cp "$CHECK_OUT/fixtures/dma-source/run-a/diag-dma-fixed-vram.sfc" "$dir/fixtures/dma-source/run-a/" || exit 2
  CHECK_OUT="$dir" ASAN_OPTIONS=abort_on_error=1 "$BIN" case dma.fixed-vram --root "$ROOT" > "$dir/out" 2>&1
  rc=$?
  if [ "$rc" = 0 ]; then
    echo "FAIL-REASON: dma.controls no-failure the unpatched image ran clean although a failure was declared"
    exit 1
  fi
  echo "FAIL-REASON: dma.controls.wrong-reason the unpatched image did not pass (exit $rc)"
  exit 1
fi

NVAR=0
for name in dma.fixed-vram dma.fixed-oam dma.decrement; do
  image=$(variant_image "$name") || { echo "ENV: no image mapping for $name" >&2; exit 2; }
  keys=$(variant_keys "$name") || { echo "ENV: no control mapping for $name" >&2; exit 2; }
  offset_key=${keys%% *}
  rest=${keys#* }
  value_key=${rest%% *}
  new=${rest#* }
  offset=$(spec_number "$offset_key")
  old=$(spec_number "$value_key")

  dir="$D/$name"
  mkdir -p "$dir/fixtures/dma-source/run-a" || exit 2
  img="$dir/fixtures/dma-source/run-a/$image"
  cp "$CHECK_OUT/fixtures/dma-source/run-a/$image" "$img" || {
    echo "FAIL-REASON: dma.controls missing-image $name cannot copy the live ledgered image"; exit 1;
  }
  before=$(byte_at "$img" "$offset")
  [ "$before" = "$old" ] || {
    echo "FAIL-REASON: dma.controls wrong-image $name control byte at $offset is $before, spec says $old"; exit 1;
  }
  [ "$new" != "$old" ] || {
    echo "FAIL-REASON: dma.controls mutation-noop $name the new control equals the live byte"; exit 1;
  }
  patch_byte "$img" "$offset" "$new" || exit 2
  after=$(byte_at "$img" "$offset")
  [ "$after" = "$new" ] || {
    echo "FAIL-REASON: dma.controls mutation-noop $name the patched control byte did not change"; exit 1;
  }

  CHECK_OUT="$dir" ASAN_OPTIONS=abort_on_error=1 "$BIN" case "$name" --root "$ROOT" > "$dir/out" 2>&1
  rc=$?
  if [ "$rc" = 0 ]; then
    echo "FAIL-REASON: dma.controls no-failure $name the patched image ran clean although a failure was declared"
    exit 1
  fi
  if [ "$rc" != 1 ] || ! grep -qF "FAIL-REASON: coretest.$name " "$dir/out"; then
    echo "FAIL-REASON: dma.controls wrong-reason $name exit=$rc expected exit=1 token=coretest.$name"
    sed 's/^/  | /' "$dir/out"
    exit 1
  fi
  echo "VARIANT $name ok failed=control-$new"
  NVAR=$((NVAR + 1))
done
[ "$NVAR" = 3 ] || { echo "FAIL-REASON: dma.controls variant-count ran $NVAR of 3"; exit 1; }
echo "DMA-CONTROLS ok variants=$NVAR"
exit 0
