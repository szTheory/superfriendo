#!/bin/bash
# Explicit build prerequisite for core test entrypoints that exercise the S0 guest.
# Images are validated against their fixture-ledger hashes; missing or stale output is
# regenerated from fixtures/s0/diag-s0.spec in the caller's CHECK_OUT directory.

ensure_s0_fixtures() {  # ensure_s0_fixtures CHECK_OUT REPOSITORY_ROOT
  local check_out=$1 root=$2 fixture_dir spec id name expected actual generate=0
  [ -n "$check_out" ] && [ -n "$root" ] || return 1
  fixture_dir="$check_out/fixtures/s0-source/run-a"
  mkdir -p "$fixture_dir" || return 1
  . "$root/scripts/lib/ledger.sh" || return 1

  for spec in \
    s0-diag-pass:diag-s0-pass.sfc \
    s0-diag-fail:diag-s0-fail.sfc \
    s0-diag-copier:diag-s0-copier.sfc \
    s0-diag-nonpow2:diag-s0-nonpow2.sfc \
    s0-diag-region-ambiguous:diag-s0-region-ambiguous.sfc; do
    id=${spec%%:*}
    name=${spec#*:}
    expected=$(ledger_field "$id" sha256)
    if [ -z "$expected" ] || [ ! -f "$fixture_dir/$name" ]; then
      generate=1
      break
    fi
    actual=$(ledger_sha256 "$fixture_dir/$name") || return 1
    if [ "$actual" != "$expected" ]; then
      generate=1
      break
    fi
  done

  if [ "$generate" = 1 ]; then
    /bin/bash "$root/scripts/gen-s0.sh" "$fixture_dir" || return 1
  fi

  for spec in \
    s0-diag-pass:diag-s0-pass.sfc \
    s0-diag-fail:diag-s0-fail.sfc \
    s0-diag-copier:diag-s0-copier.sfc \
    s0-diag-nonpow2:diag-s0-nonpow2.sfc \
    s0-diag-region-ambiguous:diag-s0-region-ambiguous.sfc; do
    id=${spec%%:*}
    name=${spec#*:}
    expected=$(ledger_field "$id" sha256)
    if [ -z "$expected" ] || [ ! -f "$fixture_dir/$name" ]; then
      echo "FAIL-REASON: s0.fixtures missing ledger-bound image $id ($name)"
      return 1
    fi
    actual=$(ledger_sha256 "$fixture_dir/$name") || return 1
    if [ "$actual" != "$expected" ]; then
      echo "FAIL-REASON: s0.fixtures generated image differs from ledger $id ($name)"
      return 1
    fi
  done
  echo "S0-FIXTURES ok outputs=5 ledger=verified path=$fixture_dir"
}
