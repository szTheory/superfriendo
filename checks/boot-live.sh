#!/bin/bash
# checks/boot-live.sh - install-free preflight of the live-guest contract (plan 32-02; GUEST-01/04/05).
# Usage: boot-live.sh --offline [--control]
# --offline (no cc65): the committed live expectation and pixel file equal the model's derivation, the two live
#   ROM pins are well-formed, the live recording binds to its pin, the three base ROM pins are unmodified in the
#   working tree and the index, and the boot-assets blob regenerates byte-identically to its ledger row.
# --offline --control: copy the fixtures, mutate one live expectation (video.frames 121 -> 120) and require
#   scripts/boot-expected.sh --check boot-live to reject it with boot.expected-stale, reported as
#   FAIL-REASON: live.expected-stale (exit 1). A missed control is live.control-missed (exit 2).
# Lane: required, L0. It builds no ROM and needs no cc65; the owner-local full run (build, replay, dense
# analysis) is added in Plan 03. Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
BD="$ROOT/fixtures/boot"

CONTROL=0 OFFLINE=0
while [ $# -gt 0 ]; do
  case "$1" in
    --offline) OFFLINE=1; shift ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: boot-live.sh --offline [--control]" >&2; exit 2 ;;
  esac
done
[ "$OFFLINE" = 1 ] || { echo "usage: boot-live.sh --offline [--control]" >&2; exit 2; }

T=$(mktemp -d "${TMPDIR:-/tmp}/xkq-boot-live.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

if [ "$CONTROL" = 1 ]; then
  rm -rf "$T/mut"; mkdir -p "$T/mut" && cp "$BD"/* "$T/mut/" || exit 2
  # mutate only the live frame-count expectation; the model derivation still says 121
  sed 's/video\.frames == 121/video.frames == 120/' "$BD/expected-boot-live.expect" \
    > "$T/mut/expected-boot-live.expect" || exit 2
  BOOT_DIR="$T/mut" /bin/bash "$ROOT/scripts/boot-expected.sh" --check boot-live > "$T/ctl.out" 2>&1
  if grep -q '^FAIL-REASON: boot.expected-stale' "$T/ctl.out"; then
    echo "FAIL-REASON: live.expected-stale the mutated live expectation was rejected"
    exit 1
  fi
  echo "FAIL-REASON: live.control-missed the mutated live expectation was not rejected"
  exit 2
fi

bad=0
# (1) the model-derived live expectation, its hand-derived pixel file and the recording binding
/bin/bash "$ROOT/scripts/boot-expected.sh" --check boot-live || bad=1

# (2) the two live ROM pins: 81-byte '<64-hex>  boot-guest.sfc' lines
for pin in rom-live.sha256 rom-live-control.sha256; do
  f="$BD/$pin"
  if [ ! -f "$f" ]; then
    echo "FAIL-REASON: live.pin-missing $pin is missing" >&2
    bad=1
    continue
  fi
  n=$(wc -c < "$f" | tr -d '[:space:]')
  if [ "$n" != 81 ] || ! grep -Eq '^[0-9a-f]{64}  boot-guest\.sfc$' "$f"; then
    echo "FAIL-REASON: live.pin-malformed $pin is not an 81-byte '<64-hex>  boot-guest.sfc' pin" >&2
    bad=1
  fi
done

# (3) the three base pins are unchanged in the working tree and the index
for pin in fixtures/boot/rom.sha256 fixtures/boot/rom-tile16.sha256 fixtures/boot/rom-mosaic.sha256; do
  if ! git diff --quiet -- "$pin" || ! git diff --cached --quiet -- "$pin"; then
    echo "FAIL-REASON: live.base-pin-changed $pin differs from HEAD" >&2
    bad=1
  fi
done

# (4) the shared boot-assets blob regenerates byte-identically to its ledger row
ledger_sha=$(awk -F'\t' '$1 == "boot-assets" { print $4 }' fixtures/LEDGER.tsv)
if [ -z "$ledger_sha" ]; then
  echo "FAIL-REASON: live.ledger-row the boot-assets row is missing from fixtures/LEDGER.tsv" >&2
  bad=1
fi
mkdir -p "$T/a" "$T/b" || exit 2
/bin/bash "$ROOT/scripts/gen-boot-assets.sh" "$T/a/boot-assets.bin" >/dev/null 2>&1 \
  || { echo "FAIL-REASON: live.assets-gen the boot-assets generator failed" >&2; bad=1; }
/bin/bash "$ROOT/scripts/gen-boot-assets.sh" "$T/b/boot-assets.bin" >/dev/null 2>&1 \
  || { echo "FAIL-REASON: live.assets-gen the boot-assets generator failed" >&2; bad=1; }
if [ -f "$T/a/boot-assets.bin" ] && [ -f "$T/b/boot-assets.bin" ]; then
  cmp -s "$T/a/boot-assets.bin" "$T/b/boot-assets.bin" \
    || { echo "FAIL-REASON: live.assets-nonrepro two boot-assets builds differ" >&2; bad=1; }
  got=$(shasum -a 256 "$T/a/boot-assets.bin" | cut -d' ' -f1)
  [ "$got" = "$ledger_sha" ] \
    || { echo "FAIL-REASON: live.assets-hash boot-assets sha256 $got differs from the ledger $ledger_sha" >&2; bad=1; }
fi

[ "$bad" = 0 ] || exit 1
echo "boot-live --offline: live expectation, live pins, base pins and boot-assets blob verified with no cc65"
exit 0
