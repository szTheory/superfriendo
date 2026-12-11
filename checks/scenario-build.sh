#!/bin/bash
# checks/scenario-build.sh - the original "Frog Hop" scenario builds reproducibly with the PINNED cc65,
# to the pinned ROM hash, with a valid LoROM header, and its expected values match the authored model.
# Usage: scenario-build.sh [--offline] [--control]
# --offline needs no cc65: only checks (1), the model-derived expected values, plus (with --control) the stale
# expectation mutation. It is the scheduled-lane row; the full chain is the owner-local row.
# Lane: owner-local (needs the pinned prefix from scripts/cc65-toolchain.sh --install). When the pinned prefix
# is absent this exits 2 with the install command: it never passes and never skips quietly.
# Checks: (1) committed expected-*.{expect,wram} equal the model's derivation (no cc65 needed, run first);
# (2) build twice into separate directories: ROM and both recordings are byte-identical; (3) ROM sha256 equals
# fixtures/scenario/rom.sha256; (4) static header sanity (32 KiB, LoROM map mode 0x20, ROM-only, 32 KiB size
# code, no cartridge RAM, region 0/1, complement xor checksum = 0xFFFF and equals the byte sum, reset vector
# >= $8000), the same predicates as superfriendo_core_snes_validate in c/core/sys.c; (5) the identity record names the
# pinned binaries and the recordings name this ROM's hash. NOT a run of the emulator: see HANDOFF-scenario.md.
# --control mutates a pin, an expectation, the header and the toolchain identity; each must fail with its own
# reason. Reasons: scenario.expected-stale scenario.nonrepro scenario.rom-hash scenario.header
#   scenario.identity cc65.binary-mismatch; the control ends with scenario.control-detected (exit 1).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/scenario"
SC="$ROOT/fixtures/scenario"

CONTROL=0 OFFLINE=0
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1; shift ;;
    --offline) OFFLINE=1; shift ;;
    *) echo "usage: scenario-build.sh [--offline] [--control]" >&2; exit 2 ;;
  esac
done

sha256_of() { shasum -a 256 "$1" | cut -d' ' -f1; }
byte_at() { od -An -tu1 -j "$2" -N1 "$1" | tr -d ' '; }
word_at() { local lo hi; lo=$(byte_at "$1" "$2"); hi=$(byte_at "$1" $(($2 + 1))); echo $((lo + hi * 256)); }

header_check() {  # ROMFILE : static predicates; prints FAIL-REASON on the first violation
  local rom=$1 size sum i mode comp chk
  size=$(wc -c < "$rom" | tr -d '[:space:]')
  [ "$size" = 32768 ] || { echo "FAIL-REASON: scenario.header size $size is not 32768"; return 1; }
  mode=$(byte_at "$rom" $((0x7FD5)))
  [ "$mode" = 32 ] || { echo "FAIL-REASON: scenario.header map mode $mode is not 0x20"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD6)))" = 0 ] || { echo "FAIL-REASON: scenario.header cartridge type is not ROM only"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD7)))" = 5 ] || { echo "FAIL-REASON: scenario.header size code is not 5"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD8)))" = 0 ] || { echo "FAIL-REASON: scenario.header declares cartridge RAM"; return 1; }
  case "$(byte_at "$rom" $((0x7FD9)))" in 0|1) ;; *) echo "FAIL-REASON: scenario.header region byte"; return 1 ;; esac
  comp=$(word_at "$rom" $((0x7FDC))); chk=$(word_at "$rom" $((0x7FDE)))
  [ $((comp ^ chk)) = 65535 ] && [ "$chk" != 0 ] && [ "$chk" != 65535 ] || { echo "FAIL-REASON: scenario.header checksum and complement"; return 1; }
  sum=$(od -An -v -tu1 "$rom" | awk '{ for (i = 1; i <= NF; i++) s += $i } END { print s % 65536 }')
  # the sum is taken with the complement field as FFFF and the checksum field as 0000
  sum=$(( (sum - (comp & 255) - (comp >> 8) - (chk & 255) - (chk >> 8) + 510) % 65536 ))
  [ "$sum" = "$chk" ] || { echo "FAIL-REASON: scenario.header checksum $chk differs from the byte sum $sum"; return 1; }
  [ "$(word_at "$rom" $((0x7FFC)))" -ge 32768 ] || { echo "FAIL-REASON: scenario.header reset vector below \$8000"; return 1; }
  return 0
}

build_into() {  # DIR : build into DIR
  /bin/bash "$ROOT/scripts/build-scenario.sh" --out "$1" >"$1.log" 2>&1
}

core_checks() {  # ROMPIN_FILE : the full chain; returns 0/1 and prints a reason line on failure
  local pin=$1 a="$W/a" b="$W/b" want got f
  /bin/bash "$ROOT/scripts/scenario-expected.sh" --check || return 1
  rm -rf "$a" "$b"; mkdir -p "$W" || return 2
  build_into "$a"; local rc=$?
  if [ "$rc" != 0 ]; then cat "$a.log"; return "$rc"; fi
  build_into "$b"; rc=$?
  if [ "$rc" != 0 ]; then cat "$b.log"; return "$rc"; fi
  for f in frog-hop.sfc short.xkqr full.xkqr scenario-assets.bin; do
    cmp -s "$a/$f" "$b/$f" || { echo "FAIL-REASON: scenario.nonrepro $f differs between two builds"; return 1; }
  done
  want=$(cut -d' ' -f1 "$pin")
  got=$(sha256_of "$a/frog-hop.sfc")
  [ "$want" = "$got" ] || { echo "FAIL-REASON: scenario.rom-hash built $got, pinned $want"; return 1; }
  header_check "$a/frog-hop.sfc" || return 1
  # identity: pinned binaries, and recordings bound to this ROM
  local ca; ca=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || return 2
  grep -Fq "ca65_path	$ca" "$a/identity.txt" || { echo "FAIL-REASON: scenario.identity ca65 is not the pinned binary"; return 1; }
  for f in short full; do
    grep -Fxq "content_sha256=$got" "$a/$f.xkqr" || { echo "FAIL-REASON: scenario.identity recording $f does not name this ROM"; return 1; }
  done
  return 0
}

if [ "$OFFLINE" = 1 ]; then
  if [ "$CONTROL" = 0 ]; then
    /bin/bash "$ROOT/scripts/scenario-expected.sh" --check || exit 1
    echo "scenario-build --offline: committed expected values equal the model's derivation"
    exit 0
  fi
  mkdir -p "$W" || exit 2
  rm -rf "$W/stale"; mkdir -p "$W/stale" && cp "$SC"/* "$W/stale/" || exit 2
  sed 's/nmi_count == [0-9]*/nmi_count == 7/' "$SC/expected-short.expect" > "$W/stale/expected-short.expect"
  SCENARIO_DIR="$W/stale" /bin/bash "$ROOT/scripts/scenario-expected.sh" --check > "$W/ctl.out" 2>&1
  if grep -q '^FAIL-REASON: scenario.expected-stale' "$W/ctl.out"; then
    echo "FAIL-REASON: scenario.expected-stale offline control: a stale expectation was rejected"
    exit 1
  fi
  echo "FAIL-REASON: scenario.control-missed offline stale expectation was not detected"
  exit 2
fi

/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --verify >/dev/null 2>"$CHECK_OUT/cc65-verify.err"
vrc=$?
if [ "$vrc" != 0 ]; then
  cat "$CHECK_OUT/cc65-verify.err" >&2
  echo "ENV: the pinned cc65 is not usable (exit $vrc); install it with: /bin/bash scripts/cc65-toolchain.sh --install" >&2
  exit 2
fi

if [ "$CONTROL" = 0 ]; then
  core_checks "$SC/rom.sha256"; rc=$?
  [ "$rc" = 0 ] || exit "$rc"
  echo "scenario-build: reproducible ROM $(cut -d' ' -f1 "$SC/rom.sha256") (32768 bytes), header predicates hold, expected values match the model"
  exit 0
fi

# ---- controls: each mutation must be caught with its own reason
core_checks "$SC/rom.sha256" >/dev/null 2>&1 || { echo "FAIL-REASON: scenario.control-baseline the unmutated scenario does not pass"; exit 2; }
want_reason() {  # NAME REASON : the last captured output must carry the reason
  if grep -q "^FAIL-REASON: $2" "$W/ctl.out"; then echo "SCENARIO-CONTROL $1 ok reason=$2"; else cat "$W/ctl.out"; echo "FAIL-REASON: scenario.control-missed $1 expected $2"; exit 2; fi
}
mkdir -p "$W" || exit 2
# (1) a wrong ROM pin
printf '%s  frog-hop.sfc\n' 0000000000000000000000000000000000000000000000000000000000000000 > "$W/bad-rom.sha256"
core_checks "$W/bad-rom.sha256" > "$W/ctl.out" 2>&1; want_reason wrong-rom-pin scenario.rom-hash
# (2) a corrupted header (flip the checksum low byte of a copy of the good ROM)
cp "$W/a/frog-hop.sfc" "$W/bad-header.sfc" || exit 2
printf '\377' | dd of="$W/bad-header.sfc" bs=1 seek=$((0x7FDE)) conv=notrunc 2>/dev/null
header_check "$W/bad-header.sfc" > "$W/ctl.out" 2>&1; want_reason bad-checksum scenario.header
# (3) a stale expectation
rm -rf "$W/stale"; mkdir -p "$W/stale" && cp "$SC"/* "$W/stale/" || exit 2
sed 's/nmi_count == [0-9]*/nmi_count == 7/' "$SC/expected-short.expect" > "$W/stale/expected-short.expect"
SCENARIO_DIR="$W/stale" /bin/bash "$ROOT/scripts/scenario-expected.sh" --check > "$W/ctl.out" 2>&1; want_reason stale-expectation scenario.expected-stale
# (4) a non-pinned assembler named by the environment
fake="$W/not-the-pin/ca65"; mkdir -p "$W/not-the-pin" && cp "$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65)" "$fake" || exit 2
CA65="$fake" /bin/bash "$ROOT/scripts/build-scenario.sh" --out "$W/c" > "$W/ctl.out" 2>&1; want_reason foreign-assembler cc65.binary-mismatch
# (5) a pinned binary that no longer matches its identity record
pfx=$(dirname "$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65)")/..
cp "$pfx/identity.tsv" "$W/identity.keep" || exit 2
trap 'cp "$W/identity.keep" "$pfx/identity.tsv" 2>/dev/null' EXIT
awk -F'\t' -v OFS='\t' '$1 == "ca65_sha256" { $2 = "0000000000000000000000000000000000000000000000000000000000000000" } { print }' "$W/identity.keep" > "$pfx/identity.tsv" || exit 2
/bin/bash "$ROOT/scripts/build-scenario.sh" --out "$W/d" > "$W/ctl.out" 2>&1
cp "$W/identity.keep" "$pfx/identity.tsv" || exit 2
want_reason identity-record-mismatch cc65.binary-mismatch
echo "FAIL-REASON: scenario.control-detected five mutations (ROM pin, header, expectation, foreign assembler, identity record) were each rejected with their own reason"
exit 1
