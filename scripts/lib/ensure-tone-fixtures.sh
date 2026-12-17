#!/bin/bash
# Explicit build prerequisite for the non-silent S0 APU diagnostic image.
# The image is validated against its fixture-ledger hash; a missing or stale output is regenerated
# from fixtures/s0/diag-s0-tone.spec into the caller's CHECK_OUT directory. It is a separate family
# from the pinned S0 images, so those hashes never move.

ensure_tone_fixtures() {  # ensure_tone_fixtures CHECK_OUT REPOSITORY_ROOT
  local check_out=$1 root=$2 fixture_dir expected actual
  [ -n "$check_out" ] && [ -n "$root" ] || return 1
  fixture_dir="$check_out/fixtures/s0-tone"
  mkdir -p "$fixture_dir" || return 1
  LEDGER="$root/fixtures/LEDGER.tsv"
  . "$root/scripts/lib/ledger.sh" || return 1

  expected=$(ledger_field s0-tone sha256)
  if [ -z "$expected" ]; then
    echo "FAIL-REASON: s0-tone.fixtures the ledger has no s0-tone row"
    return 1
  fi
  actual=""
  [ -f "$fixture_dir/diag-s0-tone.sfc" ] && actual=$(ledger_sha256 "$fixture_dir/diag-s0-tone.sfc")
  if [ "$actual" != "$expected" ]; then
    /bin/bash "$root/scripts/gen-s0-tone.sh" "$fixture_dir" || return 1
    actual=$(ledger_sha256 "$fixture_dir/diag-s0-tone.sfc") || return 1
  fi
  if [ "$actual" != "$expected" ]; then
    echo "FAIL-REASON: s0-tone.fixtures generated image differs from ledger (diag-s0-tone.sfc)"
    return 1
  fi
  echo "S0-TONE-FIXTURES ok outputs=1 ledger=verified path=$fixture_dir"
}
