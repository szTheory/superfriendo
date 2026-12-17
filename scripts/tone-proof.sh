#!/bin/bash
# scripts/tone-proof.sh - end-to-end proof of the original non-silent S0 APU guest.
# Generates diag-s0-tone.sfc from its spec, builds the relocated runner, writes an original XKQR
# recording bound to the image SHA-256 and an expect file with the guest's authored handshake
# assertions, then runs the moved runner with the existing owner-authorized --allow-nonsilent-audio
# opt-in (owner option A, 2026-12-10). Requires a nonzero audio.nonzero_total and at least one
# nonzero byte in the produced audio.s16le. Exit 0 pass, 1 failure, 2 environment.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2

# shellcheck source=lib/ensure-tone-fixtures.sh
. "$ROOT/scripts/lib/ensure-tone-fixtures.sh"

ensure_tone_fixtures "$CHECK_OUT" "$ROOT" || exit 1
TONE_IMG="$CHECK_OUT/fixtures/s0-tone/diag-s0-tone.sfc"

CHECK_OUT="$CHECK_OUT" /bin/bash "$ROOT/checks/gen-l0-repro.sh" || exit $?
CHECK_OUT="$CHECK_OUT" CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash "$ROOT/checks/build-relocate.sh" || exit $?
REPLAY="$CHECK_OUT/consumer-build/superfriendo-replay"
PROFILE="$CHECK_OUT/prefix-moved/share/superfriendo/profiles/s0-ntsc-lorom.profile"
[ -x "$REPLAY" ] && [ -s "$PROFILE" ] || {
  echo "ENV: the relocated runner or profile record is missing under $CHECK_OUT" >&2
  exit 2
}

WORK=$(mktemp -d "$CHECK_OUT/tone-proof.XXXXXX") || exit 2
cleanup() { rm -rf "$WORK"; }
trap cleanup EXIT

sha256_of() {
  if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
  else echo "ENV: no sha256 tool" >&2; exit 2; fi
}
digest=$(sha256_of "$TONE_IMG") || exit 2
size=$(wc -c < "$TONE_IMG" | tr -d '[:space:]')
printf 'XKQR 1\nprofile=s0-ntsc-lorom\ntime_unit=master-clock\ncontent_sha256=%s\ncontent_size=%s\nseed=0123456789abcdef\nend=900000\n---\nat=47352 port=0 state=0a52\n' \
  "$digest" "$size" > "$WORK/tone900.xkqr" || exit 2
# The guest's authored handshake values (tests/core/core_tests.c case apu.ipl-upload-note): $AA, $BB,
# the $CC echo, blob length + 1, the program's $5A and $A5, and the done marker. Blob length is read
# from the spec so the execute echo is derived, not typed twice.
blob_len=$(awk -F'=' '$1 == "apu_blob_hex" { print length($2) / 2; exit }' "$ROOT/fixtures/s0/diag-s0-tone.spec")
[ -n "$blob_len" ] || { echo 'ENV: the tone spec has no apu_blob_hex line' >&2; exit 2; }
execute_echo=$(printf '0x%02x' $((blob_len + 1)))
printf 'assert guest-wram-10 guest.wram.10.1 == 0xaa\nassert guest-wram-11 guest.wram.11.1 == 0xbb\nassert guest-wram-12 guest.wram.12.1 == 0xcc\nassert guest-wram-13 guest.wram.13.1 == %s\nassert guest-wram-14 guest.wram.14.1 == 0x5a\nassert guest-wram-15 guest.wram.15.1 == 0xa5\nassert guest-wram-16 guest.wram.16.1 == 1\nassert audio-nonzero audio.nonzero_total >= 1\n' \
  "$execute_echo" > "$WORK/tone900.expect" || exit 2

LOG="$WORK/run.log"
ASAN_OPTIONS=abort_on_error=1 "$REPLAY" --content "$TONE_IMG" --recording "$WORK/tone900.xkqr" \
  --expect "$WORK/tone900.expect" --profile-record "$PROFILE" --output-dir "$WORK/out" \
  --allow-nonsilent-audio > "$LOG" 2>&1
rc=$?
if [ "$rc" != 0 ]; then
  grep -E '^(FAIL-REASON|REFUSED|ASSERT-FAIL)' "$LOG" | head -n 5
  echo "FAIL-REASON: tone.proof the relocated runner failed (exit $rc, log $LOG)" >&2
  exit 1
fi
if ! grep -Fqx 'ASSERT-OK audio-nonzero' "$LOG"; then
  echo "FAIL-REASON: tone.proof the runner did not satisfy audio.nonzero_total >= 1" >&2
  exit 1
fi
if ! od -An -tu1 "$WORK/out/audio.s16le" | awk '{ for (i = 1; i <= NF; i++) if ($i != 0) { found = 1; exit } } END { exit !found }'; then
  echo "FAIL-REASON: tone.proof the produced audio.s16le has no nonzero byte" >&2
  exit 1
fi
echo "TONE-PROOF ok image=$digest audio=nonzero handshake=verified"
