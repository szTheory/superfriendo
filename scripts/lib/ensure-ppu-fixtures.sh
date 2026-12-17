#!/bin/bash
# Explicit build prerequisite for core test entrypoints that consume the generated PPU data blobs.
# Blobs are validated against their fixture-ledger hashes; missing or stale output is regenerated from
# fixtures/ppu-<group>/assets.spec into a temporary directory inside CHECK_OUT and moved into place with an
# atomic rename (core-tests and core-mutants may call this concurrently; every writer produces the same
# ledger-pinned bytes).

ensure_ppu_fixtures() {  # ensure_ppu_fixtures CHECK_OUT REPOSITORY_ROOT
  local check_out=$1 root=$2 group tmp expected actual generate=0 count=0
  [ -n "$check_out" ] && [ -n "$root" ] || return 1
  . "$root/scripts/lib/ledger.sh" || return 1
  mkdir -p "$check_out/fixtures" || return 1

  for group in ppu-modes234-bg16 ppu-modes234-map64 ppu-modes234-mosaic ppu-modes234-opt-left ppu-mode0-layers ppu-mode0-priority ppu-mode0-bg4sc ppu-mode5-math ppu-modes56-mosaic ppu-obj-rotation ppu-obj-limits ppu-obj-priority ppu-obj-hires ppu-obj-direct; do
    expected=$(ledger_field "$group" sha256)
    if [ -z "$expected" ] || [ ! -f "$check_out/fixtures/$group/run-a/assets.bin" ]; then
      generate=1
      break
    fi
    actual=$(ledger_sha256 "$check_out/fixtures/$group/run-a/assets.bin") || return 1
    if [ "$actual" != "$expected" ]; then
      generate=1
      break
    fi
  done

  if [ "$generate" = 1 ]; then
    tmp=$(mktemp -d "$check_out/fixtures/ppu-tmp.XXXXXX") || return 1
    if ! /bin/bash "$root/scripts/gen-ppu.sh" "$tmp"; then
      rm -rf "$tmp"
      return 1
    fi
    for group in ppu-modes234-bg16 ppu-modes234-map64 ppu-modes234-mosaic ppu-modes234-opt-left ppu-mode0-layers ppu-mode0-priority ppu-mode0-bg4sc ppu-mode5-math ppu-modes56-mosaic ppu-obj-rotation ppu-obj-limits ppu-obj-priority ppu-obj-hires ppu-obj-direct; do
      mkdir -p "$check_out/fixtures/$group/run-a" || { rm -rf "$tmp"; return 1; }
      mv -f "$tmp/$group-assets.bin" "$check_out/fixtures/$group/run-a/assets.bin" || { rm -rf "$tmp"; return 1; }
    done
    rm -rf "$tmp"
  fi

  for group in ppu-modes234-bg16 ppu-modes234-map64 ppu-modes234-mosaic ppu-modes234-opt-left ppu-mode0-layers ppu-mode0-priority ppu-mode0-bg4sc ppu-mode5-math ppu-modes56-mosaic ppu-obj-rotation ppu-obj-limits ppu-obj-priority ppu-obj-hires ppu-obj-direct; do
    expected=$(ledger_field "$group" sha256)
    if [ -z "$expected" ] || [ ! -f "$check_out/fixtures/$group/run-a/assets.bin" ]; then
      echo "FAIL-REASON: ppu.fixtures missing ledger-bound blob $group"
      return 1
    fi
    actual=$(ledger_sha256 "$check_out/fixtures/$group/run-a/assets.bin") || return 1
    if [ "$actual" != "$expected" ]; then
      echo "FAIL-REASON: ppu.fixtures generated blob differs from ledger $group"
      return 1
    fi
    count=$((count + 1))
  done
  echo "PPU-FIXTURES ok outputs=$count ledger=verified path=$check_out/fixtures"
}
