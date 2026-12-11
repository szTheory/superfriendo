#!/bin/bash
# checks/boot-build.sh - the original boot-envelope guest builds reproducibly with the PINNED cc65, to the
# pinned ROM hash, with a valid LoROM header, and its expected values match the authored model (23-01).
# Usage: boot-build.sh [--offline] [--control]
# --offline needs no cc65: only the model-derived expected values plus the recording header binding
# (scripts/boot-expected.sh --check). With --control it mutates one expectation and requires
# boot.expected-stale. It is the scheduled-lane row; the full chain is the owner-local row.
# Lane: owner-local (needs the pinned prefix from scripts/cc65-toolchain.sh --install). When the pinned
# prefix is absent this exits 2 with the install command: it never passes and never skips quietly.
# Checks: (1) committed expected-boot.expect equals the model's derivation and boot.xkqr binds to the ROM
# pin, 32768 bytes and the model end (no cc65 needed, run first); (2) build twice into separate directories:
# the ROM, the recording and the assets blob are byte-identical; (3) the ROM sha256 equals
# fixtures/boot/rom.sha256; (4) static header sanity (32 KiB, LoROM map mode 0x20, ROM-only, 32 KiB size
# code, no cartridge RAM, region 0/1, complement xor checksum = 0xFFFF and equals the byte sum, reset vector
# >= $8000), the same predicates as superfriendo_core_snes_validate in c/core/sys.c; (5) the identity record names the
# pinned binaries and the recording names this ROM's hash. The same chain then runs for the boot-tile16,
# boot-mosaic and boot-live positive variants (each its own pin, recording and identity), and for the
# boot-live-control ROM (its own pin and recording; no model-derived expectation by design). NOT a run of the emulator.
# --control mutates an expectation, the ROM pin, the header, a temporary copy of the toolchain identity and
# the committed control recording; each must fail with its own reason. The live pinned prefix is never
# written. Reasons: boot.expected-stale boot.nonrepro boot.rom-hash boot.header boot.identity
# boot.recording-binding cc65.binary-mismatch; the control ends with boot.control-detected (exit 1).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
W="$CHECK_OUT/boot"
BD="$ROOT/fixtures/boot"

CONTROL=0 OFFLINE=0
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1; shift ;;
    --offline) OFFLINE=1; shift ;;
    *) echo "usage: boot-build.sh [--offline] [--control]" >&2; exit 2 ;;
  esac
done

sha256_of() { shasum -a 256 "$1" | cut -d' ' -f1; }
byte_at() { od -An -tu1 -j "$2" -N1 "$1" | tr -d ' '; }
word_at() { local lo hi; lo=$(byte_at "$1" "$2"); hi=$(byte_at "$1" $(($2 + 1))); echo $((lo + hi * 256)); }

header_check() {  # ROMFILE : static predicates; prints FAIL-REASON on the first violation
  local rom=$1 size sum i mode comp chk
  size=$(wc -c < "$rom" | tr -d '[:space:]')
  [ "$size" = 32768 ] || { echo "FAIL-REASON: boot.header size $size is not 32768"; return 1; }
  mode=$(byte_at "$rom" $((0x7FD5)))
  [ "$mode" = 32 ] || { echo "FAIL-REASON: boot.header map mode $mode is not 0x20"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD6)))" = 0 ] || { echo "FAIL-REASON: boot.header cartridge type is not ROM only"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD7)))" = 5 ] || { echo "FAIL-REASON: boot.header size code is not 5"; return 1; }
  [ "$(byte_at "$rom" $((0x7FD8)))" = 0 ] || { echo "FAIL-REASON: boot.header declares cartridge RAM"; return 1; }
  case "$(byte_at "$rom" $((0x7FD9)))" in 0|1) ;; *) echo "FAIL-REASON: boot.header region byte"; return 1 ;; esac
  comp=$(word_at "$rom" $((0x7FDC))); chk=$(word_at "$rom" $((0x7FDE)))
  [ $((comp ^ chk)) = 65535 ] && [ "$chk" != 0 ] && [ "$chk" != 65535 ] || { echo "FAIL-REASON: boot.header checksum and complement"; return 1; }
  sum=$(od -An -v -tu1 "$rom" | awk '{ for (i = 1; i <= NF; i++) s += $i } END { print s % 65536 }')
  # the sum is taken with the complement field as FFFF and the checksum field as 0000
  sum=$(( (sum - (comp & 255) - (comp >> 8) - (chk & 255) - (chk >> 8) + 510) % 65536 ))
  [ "$sum" = "$chk" ] || { echo "FAIL-REASON: boot.header checksum $chk differs from the byte sum $sum"; return 1; }
  [ "$(word_at "$rom" $((0x7FFC)))" -ge 32768 ] || { echo "FAIL-REASON: boot.header reset vector below \$8000"; return 1; }
  return 0
}

build_into() {  # DIR VARIANT : build a variant into DIR
  /bin/bash "$ROOT/scripts/build-boot.sh" --out "$1" --variant "$2" >"$1.log" 2>&1
}

core_checks() {  # ROMPIN_FILE : the full chain; returns 0/1 and prints a reason line on failure
  local pin=$1 a="$W/a" b="$W/b" want got f
  /bin/bash "$ROOT/scripts/boot-expected.sh" --check || return 1
  rm -rf "$a" "$b"; mkdir -p "$W" || return 2
  build_into "$a" boot; local rc=$?
  if [ "$rc" != 0 ]; then cat "$a.log"; return "$rc"; fi
  build_into "$b" boot; rc=$?
  if [ "$rc" != 0 ]; then cat "$b.log"; return "$rc"; fi
  for f in boot-guest.sfc boot.xkqr boot-assets.bin; do
    cmp -s "$a/$f" "$b/$f" || { echo "FAIL-REASON: boot.nonrepro $f differs between two builds"; return 1; }
  done
  want=$(cut -d' ' -f1 "$pin")
  got=$(sha256_of "$a/boot-guest.sfc")
  [ "$want" = "$got" ] || { echo "FAIL-REASON: boot.rom-hash built $got, pinned $want"; return 1; }
  header_check "$a/boot-guest.sfc" || return 1
  # identity: pinned binaries, and the recording bound to this ROM
  local ca; ca=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || return 2
  grep -Fq "ca65_path	$ca" "$a/identity.txt" || { echo "FAIL-REASON: boot.identity ca65 is not the pinned binary"; return 1; }
  grep -Fxq "content_sha256=$got" "$a/boot.xkqr" || { echo "FAIL-REASON: boot.identity recording does not name this ROM"; return 1; }
  return 0
}

# variant_checks VARIANT PINFILE [SKIP_EXPECTED]: the same chain for a positive variant (build twice,
# byte-compare the ROM, its recording and the assets blob, verify the pin, header predicates, pinned ca65
# and the variant identity). SKIP_EXPECTED=1 skips the model-derived expectation check for a variant that
# has no committed expected-<v>.expect by design (the muted boot-live-control); its committed recording is
# still bound statically to the pin and model (content hash, size, seed, profile, time unit, end) through
# boot-expected.sh --check-recording, and the build-twice/pin/header/identity chain still runs.
variant_checks() {  # VARIANT PINFILE [SKIP_EXPECTED]
  local v=$1 pin=$2 skip=${3:-0} a="$W/v-$1-a" b="$W/v-$1-b" want got f ca rc
  if [ "$skip" = 1 ]; then
    /bin/bash "$ROOT/scripts/boot-expected.sh" --check-recording "$v" || return 1
  else
    /bin/bash "$ROOT/scripts/boot-expected.sh" --check "$v" || return 1
  fi
  rm -rf "$a" "$b"; mkdir -p "$W" || return 2
  build_into "$a" "$v"; rc=$?
  if [ "$rc" != 0 ]; then cat "$a.log"; return "$rc"; fi
  build_into "$b" "$v"; rc=$?
  if [ "$rc" != 0 ]; then cat "$b.log"; return "$rc"; fi
  for f in boot-guest.sfc "$v.xkqr" boot-assets.bin; do
    cmp -s "$a/$f" "$b/$f" || { echo "FAIL-REASON: boot.nonrepro $f differs between two builds"; return 1; }
  done
  want=$(cut -d' ' -f1 "$pin")
  got=$(sha256_of "$a/boot-guest.sfc")
  [ "$want" = "$got" ] || { echo "FAIL-REASON: boot.rom-hash $v built $got, pinned $want"; return 1; }
  header_check "$a/boot-guest.sfc" || return 1
  ca=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || return 2
  grep -Fq "ca65_path	$ca" "$a/identity.txt" || { echo "FAIL-REASON: boot.identity ca65 is not the pinned binary"; return 1; }
  grep -Fxq "variant	$v" "$a/identity.txt" || { echo "FAIL-REASON: boot.identity variant is not $v"; return 1; }
  grep -Fxq "content_sha256=$got" "$a/$v.xkqr" || { echo "FAIL-REASON: boot.identity recording does not name this ROM"; return 1; }
  return 0
}

if [ "$OFFLINE" = 1 ]; then
  if [ "$CONTROL" = 0 ]; then
    /bin/bash "$ROOT/scripts/boot-expected.sh" --check || exit 1
    echo "boot-build --offline: committed expected values equal the model's derivation and the recording binds to the ROM pin"
    exit 0
  fi
  mkdir -p "$W" || exit 2
  rm -rf "$W/stale"; mkdir -p "$W/stale" && cp "$BD"/* "$W/stale/" || exit 2
  sed 's/report-verdict guest.report.verdict == 0x600d/report-verdict guest.report.verdict == 0xdead/' \
    "$BD/expected-boot.expect" > "$W/stale/expected-boot.expect"
  BOOT_DIR="$W/stale" /bin/bash "$ROOT/scripts/boot-expected.sh" --check > "$W/ctl.out" 2>&1
  if grep -q '^FAIL-REASON: boot.expected-stale' "$W/ctl.out"; then
    echo "FAIL-REASON: boot.expected-stale offline control: a stale expectation was rejected"
    exit 1
  fi
  echo "FAIL-REASON: boot.control-missed offline stale expectation was not detected"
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
  core_checks "$BD/rom.sha256"; rc=$?
  [ "$rc" = 0 ] || exit "$rc"
  variant_checks boot-tile16 "$BD/rom-tile16.sha256"; rc=$?
  [ "$rc" = 0 ] || exit "$rc"
  variant_checks boot-mosaic "$BD/rom-mosaic.sha256"; rc=$?
  [ "$rc" = 0 ] || exit "$rc"
  variant_checks boot-live "$BD/rom-live.sha256"; rc=$?
  [ "$rc" = 0 ] || exit "$rc"
  variant_checks boot-live-control "$BD/rom-live-control.sha256" 1; rc=$?
  [ "$rc" = 0 ] || exit "$rc"
  echo "boot-build: reproducible ROMs boot $(cut -d' ' -f1 "$BD/rom.sha256"), boot-tile16 $(cut -d' ' -f1 "$BD/rom-tile16.sha256"), boot-mosaic $(cut -d' ' -f1 "$BD/rom-mosaic.sha256"), boot-live $(cut -d' ' -f1 "$BD/rom-live.sha256") and boot-live-control $(cut -d' ' -f1 "$BD/rom-live-control.sha256") (32768 bytes each), header predicates hold, expected values match the model"
  exit 0
fi

# ---- controls: each mutation must be caught with its own reason
core_checks "$BD/rom.sha256" >/dev/null 2>&1 || { echo "FAIL-REASON: boot.control-baseline the unmutated boot guest does not pass"; exit 2; }
want_reason() {  # NAME REASON : the last captured output must carry the reason
  if grep -q "^FAIL-REASON: $2" "$W/ctl.out"; then echo "BOOT-CONTROL $1 ok reason=$2"; else cat "$W/ctl.out"; echo "FAIL-REASON: boot.control-missed $1 expected $2"; exit 2; fi
}
mkdir -p "$W" || exit 2
# (1) a wrong ROM pin
printf '%s  boot-guest.sfc\n' 0000000000000000000000000000000000000000000000000000000000000000 > "$W/bad-rom.sha256"
core_checks "$W/bad-rom.sha256" > "$W/ctl.out" 2>&1; want_reason wrong-rom-pin boot.rom-hash
# (2) a corrupted header (flip the checksum low byte of a copy of the good ROM)
cp "$W/a/boot-guest.sfc" "$W/bad-header.sfc" || exit 2
printf '\377' | dd of="$W/bad-header.sfc" bs=1 seek=$((0x7FDE)) conv=notrunc 2>/dev/null
header_check "$W/bad-header.sfc" > "$W/ctl.out" 2>&1; want_reason bad-checksum boot.header
# (3) a stale expectation
rm -rf "$W/stale"; mkdir -p "$W/stale" && cp "$BD"/* "$W/stale/" || exit 2
sed 's/report-verdict guest.report.verdict == 0x600d/report-verdict guest.report.verdict == 0xdead/' \
  "$BD/expected-boot.expect" > "$W/stale/expected-boot.expect"
BOOT_DIR="$W/stale" /bin/bash "$ROOT/scripts/boot-expected.sh" --check > "$W/ctl.out" 2>&1; want_reason stale-expectation boot.expected-stale
# (4) a non-pinned assembler named by the environment
fake="$W/not-the-pin/ca65"; mkdir -p "$W/not-the-pin" && cp "$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65)" "$fake" || exit 2
CA65="$fake" /bin/bash "$ROOT/scripts/build-boot.sh" --out "$W/c" > "$W/ctl.out" 2>&1; want_reason foreign-assembler cc65.binary-mismatch
# (5) a pinned binary that no longer matches its identity record: run the same verification against a
# temporary copy of the pinned prefix, never the live .tools prefix, so an interrupted control cannot
# corrupt the owner's toolchain. The copied pin file is byte-identical, so only the ca65 hash differs.
live=$(/bin/bash "$ROOT/scripts/cc65-toolchain.sh" --print-bin ca65) || exit 2
pfx=$(cd "$(dirname "$live")/.." && pwd -P) || exit 2
rel=${pfx#"$ROOT"/}
tr="$W/toolchain-copy"
rm -rf "$tr" && mkdir -p "$tr/scripts" "$tr/docs/decisions" "$tr/$(dirname "$rel")" || exit 2
cp "$ROOT/scripts/cc65-toolchain.sh" "$tr/scripts/" || exit 2
cp "$ROOT/docs/decisions/cc65-pin.tsv" "$tr/docs/decisions/" || exit 2
cp -R "$pfx" "$tr/$rel" || exit 2
awk -F'\t' -v OFS='\t' '$1 == "ca65_sha256" { $2 = "0000000000000000000000000000000000000000000000000000000000000000" } { print }' \
  "$tr/$rel/identity.tsv" > "$tr/$rel/identity.tsv.tmp" && mv "$tr/$rel/identity.tsv.tmp" "$tr/$rel/identity.tsv" || exit 2
/bin/bash "$tr/scripts/cc65-toolchain.sh" --verify > "$W/ctl.out" 2>&1
want_reason identity-record-mismatch cc65.binary-mismatch
# (6) a mutated committed control recording must fail its static binding to the pin and model end
/bin/bash "$ROOT/scripts/boot-expected.sh" --check-recording boot-live-control > "$W/ctl.out" 2>&1 \
  || { cat "$W/ctl.out"; echo "FAIL-REASON: boot.control-baseline the unmutated control recording does not bind"; exit 2; }
rm -rf "$W/rec"; mkdir -p "$W/rec" && cp "$BD"/* "$W/rec/" || exit 2
sed 's/^end=[0-9][0-9]*$/end=1/' "$BD/boot-live-control.xkqr" > "$W/rec/boot-live-control.xkqr" || exit 2
cmp -s "$BD/boot-live-control.xkqr" "$W/rec/boot-live-control.xkqr" \
  && { echo "FAIL-REASON: boot.control-baseline control-recording mutation changed nothing"; exit 2; }
BOOT_DIR="$W/rec" /bin/bash "$ROOT/scripts/boot-expected.sh" --check-recording boot-live-control > "$W/ctl.out" 2>&1
want_reason control-recording-binding boot.recording-binding
echo "FAIL-REASON: boot.control-detected six mutations (ROM pin, header, expectation, foreign assembler, identity record, control recording binding) were each rejected with their own reason"
exit 1
