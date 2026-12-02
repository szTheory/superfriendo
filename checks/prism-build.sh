#!/bin/bash
# checks/prism-build.sh - the original "Prism Pad" scenario builds reproducibly with the PINNED cc65, to the
# pinned ROM hash, with a valid LoROM header, and its expected values match the authored model.
# Usage: prism-build.sh [--offline] [--control]
# --offline needs no cc65: only checks (1), the model-derived expected values, plus (with --control) the stale
# expectation mutation. It is the scheduled-lane row (prism-expected); the full chain is the owner-local row
# (prism-build). When the pinned prefix is absent the full chain exits 2 with the install command: it never
# passes and never skips quietly.
# Checks: (1) committed expected files equal the model's derivation (no cc65 needed, run first); (2) build twice
# into separate directories: ROM and all four recordings are byte-identical; (3) ROM sha256 equals
# fixtures/prism-pad/rom.sha256; (4) static header sanity (32 KiB, LoROM map mode 0x20, ROM-only, 32 KiB size
# code, no cartridge RAM, region 0/1, complement xor checksum = 0xFFFF and equals the byte sum, reset vector
# >= $8000); (5) the identity record names the pinned binaries and every recording names this ROM's hash.
# NOT a run of the emulator: checks/prism-replay.sh replays.
# --control mutates a pin, the header, an expectation, the assembler and the identity record; each must fail
# with its own reason. Reasons: prism.expected-stale prism.nonrepro prism.rom-hash prism.header prism.identity
#   cc65.binary-mismatch; the control ends with prism.control-detected (exit 1).
# Bash 3.2 compatible.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/prism-build"
PD="$ROOT/fixtures/prism-pad"

CONTROL=0 OFFLINE=0
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1; shift ;;
    --offline) OFFLINE=1; shift ;;
    *) echo "usage: prism-build.sh [--offline] [--control]" >&2; exit 2 ;;
  esac
done

sha256_of() { shasum -a 256 "$1" | cut -d' ' -f1; }
byte_at() { od -An -tu1 -j "$2" -N1 "$1" | tr -d ' '; }
word_at() { local lo hi; lo=$(byte_at "$1" "$2"); hi=$(byte_at "$1" $(($2 + 1))); echo $((lo + hi * 256)); }

header_check() {  # ROMFILE : static predicates; prints FAIL-REASON on the first violation
  local rom=$1 size sum mode comp chk
  size=$(wc -c < "$rom" | tr -d '[:space:]')
  [ "$size" = 32768 ] || { echo "FAIL-REASON: prism.header size $size is not 32768"; return 1; }
  mode=$(byte_at "$rom" $((0x7FD5)))
  [ "$mode" = 32 ] || { echo "FAIL-REASON: prism.header map mode $mode is not 0x20"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD6)))" = 0 ] || { echo "FAIL-REASON: prism.header cartridge type is not ROM only"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD7)))" = 5 ] || { echo "FAIL-REASON: prism.header size code is not 5"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD8)))" = 0 ] || { echo "FAIL-REASON: prism.header declares cartridge RAM"; return 1; }
  case "$(byte_at "$rom" $((0x7FD9)))" in 0|1) ;; *) echo "FAIL-REASON: prism.header region byte"; return 1 ;; esac
  comp=$(word_at "$rom" $((0x7FDC))); chk=$(word_at "$rom" $((0x7FDE)))
  [ $((comp ^ chk)) = 65535 ] && [ "$chk" != 0 ] && [ "$chk" != 65535 ] || { echo "FAIL-REASON: prism.header checksum and complement"; return 1; }
  sum=$(od -An -v -tu1 "$rom" | awk '{ for (i = 1; i <= NF; i++) s += $i } END { print s % 65536 }')
  # the sum is taken with the complement field as FFFF and the checksum field as 0000
  sum=$(( (sum - (comp & 255) - (comp >> 8) - (chk & 255) - (chk >> 8) + 510) % 65536 ))
  [ "$sum" = "$chk" ] || { echo "FAIL-REASON: prism.header checksum $chk differs from the byte sum $sum"; return 1; }
  [ "$(word_at "$rom" $((0x7FFC)))" -ge 32768 ] || { echo "FAIL-REASON: prism.header reset vector below \$8000"; return 1; }
  return 0
}

expected_check() {  # [PRISM_DIR] : the model check; maps the shared script's reason to this check's own
  local out rc
  out=$(PRISM_DIR=${1:-$PD} /bin/bash "$ROOT/scripts/prism-expected.sh" --check 2>&1); rc=$?
  if [ "$rc" = 0 ]; then return 0; fi
  printf '%s\n' "$out" | grep -v '^FAIL-REASON: scenario.expected-stale'
  if printf '%s\n' "$out" | grep -q '^FAIL-REASON: scenario.expected-stale'; then
    echo "FAIL-REASON: prism.expected-stale a committed expected file differs from the model's derivation"
  fi
  return 1
}

build_into() {  # DIR : build into DIR
  /bin/bash "$ROOT/scripts/build-prism.sh" --out "$1" >"$1.log" 2>&1
}

core_checks() {  # ROMPIN_FILE : the full chain; returns 0/1 and prints a reason line on failure
  local pin=$1 a="$W/a" b="$W/b" want got f r ca
  expected_check || return 1
  rm -rf "$a" "$b"; mkdir -p "$W" || return 2
  build_into "$a"; local rc=$?
  if [ "$rc" != 0 ]; then cat "$a.log"; return "$rc"; fi
  build_into "$b"; rc=$?
  if [ "$rc" != 0 ]; then cat "$b.log"; return "$rc"; fi
  for f in prism-pad.sfc short.xkqr wm.xkqr hd.xkqr m7.xkqr prism-assets.bin; do
    cmp -s "$a/$f" "$b/$f" || { echo "FAIL-REASON: prism.nonrepro $f differs between two builds"; return 1; }
  done
  want=$(cut -d' ' -f1 "$pin")
  got=$(sha256_of "$a/prism-pad.sfc")
  [ "$want" = "$got" ] || { echo "FAIL-REASON: prism.rom-hash built $got, pinned $want"; return 1; }
  header_check "$a/prism-pad.sfc" || return 1
  ca=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || return 2
  identity_check "$a" "$got" "$ca" || return 1
  return 0
}

identity_check() {  # DIR ROMSHA CA65 : identity record names the pinned binary, recordings name the ROM
  local d=$1 sha=$2 ca=$3 r
  grep -Fq "ca65_path	$ca" "$d/identity.txt" || { echo "FAIL-REASON: prism.identity ca65 is not the pinned binary"; return 1; }
  grep -Fq "rom_sha256	$sha" "$d/identity.txt" || { echo "FAIL-REASON: prism.identity record does not name this ROM"; return 1; }
  for r in short wm hd m7; do
    grep -Fxq "content_sha256=$sha" "$d/$r.xkqr" || { echo "FAIL-REASON: prism.identity recording $r does not name this ROM"; return 1; }
    grep -Fq "recording_${r}_sha256	$(sha256_of "$d/$r.xkqr")" "$d/identity.txt" || { echo "FAIL-REASON: prism.identity recording $r hash is not in the identity record"; return 1; }
  done
  return 0
}

stale_dir() {  # prints a temp copy of the fixtures with the wm stage word edited
  rm -rf "$W/stale"; mkdir -p "$W/stale" && cp "$PD"/* "$W/stale/" || return 2
  sed 's/^assert wram-stage guest.wram.1f44.2 == 2$/assert wram-stage guest.wram.1f44.2 == 3/' "$PD/expected-wm.expect" > "$W/stale/expected-wm.expect"
  cmp -s "$PD/expected-wm.expect" "$W/stale/expected-wm.expect" && { echo "FAIL-REASON: prism.control-baseline stale mutation changed nothing"; return 2; }
  return 0
}

if [ "$OFFLINE" = 1 ]; then
  if [ "$CONTROL" = 0 ]; then
    expected_check || exit 1
    echo "prism-build --offline: committed expected values equal the model's derivation"
    exit 0
  fi
  mkdir -p "$W" || exit 2
  stale_dir || exit 2
  expected_check "$W/stale" > "$W/ctl.out" 2>&1
  if grep -q '^FAIL-REASON: prism.expected-stale' "$W/ctl.out"; then
    echo "FAIL-REASON: prism.expected-stale offline control: a stale expectation was rejected"
    exit 1
  fi
  echo "FAIL-REASON: prism.control-missed offline stale expectation was not detected"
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
  core_checks "$PD/rom.sha256"; rc=$?
  [ "$rc" = 0 ] || exit "$rc"
  echo "prism-build: reproducible ROM $(cut -d' ' -f1 "$PD/rom.sha256") (32768 bytes), header predicates hold, expected values match the model"
  exit 0
fi

# ---- controls: each mutation must be caught with its own reason
core_checks "$PD/rom.sha256" >"$W/base.out" 2>&1 || { cat "$W/base.out"; echo "FAIL-REASON: prism.control-baseline the unmutated scenario does not pass"; exit 2; }
want_reason() {  # NAME REASON : the last captured output must carry the reason
  if grep -q "^FAIL-REASON: $2" "$W/ctl.out"; then echo "PRISM-CONTROL $1 ok reason=$2"; else cat "$W/ctl.out"; echo "FAIL-REASON: prism.control-missed $1 expected $2"; exit 2; fi
}
mkdir -p "$W" || exit 2
# (1) a wrong ROM pin
printf '%s  prism-pad.sfc\n' 0000000000000000000000000000000000000000000000000000000000000000 > "$W/bad-rom.sha256"
core_checks "$W/bad-rom.sha256" > "$W/ctl.out" 2>&1; want_reason wrong-rom-pin prism.rom-hash
# (2) a corrupted header (flip the checksum low byte of a copy of the good ROM)
cp "$W/a/prism-pad.sfc" "$W/bad-header.sfc" || exit 2
printf '\377' | dd of="$W/bad-header.sfc" bs=1 seek=$((0x7FDE)) conv=notrunc 2>/dev/null
header_check "$W/bad-header.sfc" > "$W/ctl.out" 2>&1; want_reason bad-checksum prism.header
# (3) a stale expectation
stale_dir || exit 2
expected_check "$W/stale" > "$W/ctl.out" 2>&1; want_reason stale-expectation prism.expected-stale
# (4) a non-pinned assembler named by the environment
fake="$W/not-the-pin/ca65"; mkdir -p "$W/not-the-pin" && cp "$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65)" "$fake" || exit 2
CA65="$fake" /bin/bash "$ROOT/scripts/build-prism.sh" --out "$W/c" > "$W/ctl.out" 2>&1; want_reason foreign-assembler cc65.binary-mismatch
# (5) an identity record edited so it no longer names the ROM it was built with
rm -rf "$W/idc"; mkdir -p "$W/idc" && cp "$W/a"/* "$W/idc/" || exit 2
awk -F'\t' -v OFS='\t' '$1 == "rom_sha256" { $2 = "0000000000000000000000000000000000000000000000000000000000000000" } { print }' "$W/a/identity.txt" > "$W/idc/identity.txt" || exit 2
ca=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || exit 2
identity_check "$W/idc" "$(sha256_of "$W/a/prism-pad.sfc")" "$ca" > "$W/ctl.out" 2>&1; want_reason identity-record-edited prism.identity
echo "FAIL-REASON: prism.control-detected five mutations (ROM pin, header, expectation, foreign assembler, identity record) were each rejected with their own reason"
exit 1
