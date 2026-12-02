#!/bin/bash
# scripts/cc65-toolchain.sh - pinned cc65 (ca65/ld65) scenario build tool: fetch, build, verify.
# Owner authority: docs/decisions/G-cc65-toolchain.md (owner batch 2, 2026-12-02). The single source of
# truth for the pin is docs/decisions/cc65-pin.tsv; this script holds no hash of its own.
# Bash 3.2 compatible. Network is used ONLY by --install, only for the pinned source tarball, and never
# from scripts/check.sh or any check. A Homebrew or PATH ca65 is never used silently: the pinned build is
# the only binary the scenario build accepts, and --verify fails when the installed binaries do not match
# the identity record written at install time.
#
# Modes:
#   --print-pin            print the pin record (no network, no build)
#   --install              fetch the pinned source, verify bytes and sha256 twice, verify the licence
#                          member hash, build ca65 and ld65 into the git-ignored prefix, write identity.tsv
#   --verify               no network: the prefix binaries exist, hash as recorded in identity.tsv, report the
#                          pinned version strings, and the identity record names this pin file's hash
#   --print-bin ca65|ld65  print the absolute path of a verified pinned binary (verifies first)
#   --identity             print the verified identity record
# Exit: 0 ok, 1 verification failure (FAIL-REASON: cc65.TOKEN), 2 environment / usage / not installed.
set -u
LC_ALL=C; export LC_ALL

ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
PIN="$ROOT/docs/decisions/cc65-pin.tsv"
[ -f "$PIN" ] && [ ! -L "$PIN" ] || { echo "cc65: pin record missing: $PIN" >&2; exit 2; }

reason=""
work=""
fail() {
  reason=$1
  echo "FAIL-REASON: cc65.$reason${2:+ $2}" >&2
  return 1
}

pin() {  # pin KEY : the value of a key in the pin record (exactly one row)
  awk -F'\t' -v k="$1" '$1 == k { n++; v = $2 } END { if (n == 1) print v; else exit 1 }' "$PIN"
}

sha256_of() {
  if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
  else echo "cc65: no sha256 tool" >&2; return 2; fi
}

is_hex64() { case "$1" in *[!0-9a-f]*|"") return 1 ;; esac; [ "${#1}" -eq 64 ]; }

load_pin() {
  local k
  for k in version tag tag_commit source_url source_bytes source_sha256 source_top_dir license_spdx \
           license_member license_bytes license_sha256 build_id ca65_version_string ld65_version_string \
           local_prefix build_targets; do
    eval "P_$k=\$(pin $k)" || { echo "cc65: pin record lacks exactly one '$k' row" >&2; return 2; }
  done
  is_hex64 "$P_source_sha256" && is_hex64 "$P_license_sha256" || { echo "cc65: pin hashes are not 64 hex" >&2; return 2; }
  case "$P_local_prefix" in .tools/cc65-*) ;; *) echo "cc65: local_prefix must be under .tools/cc65-*" >&2; return 2 ;; esac
  PREFIX="$ROOT/$P_local_prefix"
  PIN_SHA=$(sha256_of "$PIN") || return 2
}

identity_value() {  # identity_value KEY
  awk -F'\t' -v k="$1" '$1 == k { n++; v = $2 } END { if (n == 1) print v; else exit 1 }' "$PREFIX/identity.tsv"
}

verify() {
  local want got ca ld
  [ -f "$PREFIX/identity.tsv" ] || { fail not-installed "$PREFIX (run: scripts/cc65-toolchain.sh --install)"; return 2; }
  [ -x "$PREFIX/bin/ca65" ] && [ -x "$PREFIX/bin/ld65" ] || { fail not-installed "binaries missing under $PREFIX/bin"; return 2; }
  [ "$(identity_value pin_sha256)" = "$PIN_SHA" ] || { fail pin-drift "identity record was made for a different pin file"; return 1; }
  [ "$(identity_value source_sha256)" = "$P_source_sha256" ] || { fail pin-drift "identity source hash differs from the pin"; return 1; }
  for ca in ca65 ld65; do
    want=$(identity_value "${ca}_sha256") || { fail identity-missing "$ca"; return 1; }
    got=$(sha256_of "$PREFIX/bin/$ca") || return 2
    [ "$got" = "$want" ] || { fail binary-mismatch "$ca sha256 $got differs from the identity record $want"; return 1; }
  done
  got=$("$PREFIX/bin/ca65" --version 2>&1)
  [ "$got" = "$P_ca65_version_string" ] || { fail version "ca65 reports '$got', pin says '$P_ca65_version_string'"; return 1; }
  got=$("$PREFIX/bin/ld65" --version 2>&1)
  [ "$got" = "$P_ld65_version_string" ] || { fail version "ld65 reports '$got', pin says '$P_ld65_version_string'"; return 1; }
  return 0
}

fetch_verified() {  # fetch_verified DEST : download the pinned tarball and verify size and hash twice
  local dest=$1 got1 got2 size
  curl -fsSL --proto '=https' --tlsv1.2 -o "$dest" "$P_source_url" || { fail fetch "$P_source_url"; return 1; }
  size=$(wc -c < "$dest" | tr -d '[:space:]')
  [ "$size" = "$P_source_bytes" ] || { fail source-bytes "got $size, pin says $P_source_bytes"; return 1; }
  got1=$(sha256_of "$dest") || return 2
  [ "$got1" = "$P_source_sha256" ] || { fail source-sha256 "first hash $got1"; return 1; }
  got2=$(sha256_of "$dest") || return 2
  [ "$got2" = "$P_source_sha256" ] || { fail source-sha256 "second hash $got2"; return 1; }
  return 0
}

install_pin() {
  local tarball cc ver
  command -v curl >/dev/null 2>&1 || { echo "cc65: curl is required for --install" >&2; return 2; }
  command -v make >/dev/null 2>&1 || { echo "cc65: make is required for --install" >&2; return 2; }
  cc=${CC:-clang}
  command -v "$cc" >/dev/null 2>&1 || { echo "cc65: C compiler not found: $cc" >&2; return 2; }
  mkdir -p "$ROOT/.tools" || return 2
  work=$(mktemp -d "$ROOT/.tools/.cc65-stage.XXXXXX") || return 2
  trap '[ -n "$work" ] && rm -rf "$work"' EXIT
  tarball="$work/cc65-src.tar.gz"
  fetch_verified "$tarball" || return 1
  mkdir "$work/src" || return 2
  tar -xzf "$tarball" -C "$work/src" || { fail extract; return 1; }
  [ -d "$work/src/$P_source_top_dir" ] || { fail layout "missing $P_source_top_dir"; return 1; }
  [ "$(wc -c < "$work/src/$P_license_member" | tr -d '[:space:]')" = "$P_license_bytes" ] || { fail license-bytes; return 1; }
  [ "$(sha256_of "$work/src/$P_license_member")" = "$P_license_sha256" ] || { fail license-sha256; return 1; }
  # BUILD_ID is given explicitly: the upstream Makefile would otherwise run `git rev-parse` and embed whatever
  # repository the build directory sits in, which would make the binaries and their version string unpinned.
  # The git-free copy under .tools carries no .git; the explicit value keeps it independent of any parent.
  ( cd "$work/src/$P_source_top_dir" && make -C src $P_build_targets CC="$cc" BUILD_ID="$P_build_id" -j4 ) \
    > "$work/build.log" 2>&1 || { tail -20 "$work/build.log" >&2; fail build "see log above"; return 1; }
  rm -rf "$PREFIX" || return 2
  mkdir -p "$PREFIX/bin" || return 2
  cp "$work/src/$P_source_top_dir/bin/ca65" "$work/src/$P_source_top_dir/bin/ld65" "$PREFIX/bin/" || return 2
  cp "$work/src/$P_license_member" "$PREFIX/LICENSE" || return 2
  ver=$("$cc" --version 2>&1 | sed -n '1p')
  {
    printf 'pin_sha256\t%s\n' "$PIN_SHA"
    printf 'source_sha256\t%s\n' "$P_source_sha256"
    printf 'license_sha256\t%s\n' "$P_license_sha256"
    printf 'build_id\t%s\n' "$P_build_id"
    printf 'build_compiler\t%s\n' "$ver"
    printf 'ca65_sha256\t%s\n' "$(sha256_of "$PREFIX/bin/ca65")"
    printf 'ld65_sha256\t%s\n' "$(sha256_of "$PREFIX/bin/ld65")"
  } > "$PREFIX/identity.tsv" || return 2
  verify || return 1
  echo "cc65 $P_version installed: $PREFIX"
  return 0
}

MODE=${1:-}
load_pin || exit 2
case "$MODE" in
  --print-pin) cat "$PIN" ;;
  --install) install_pin; rc=$?; exit "$rc" ;;
  --verify) verify || exit $?; echo "cc65 pin verified: $PREFIX" ;;
  --print-bin)
    case "${2:-}" in ca65|ld65) ;; *) echo "usage: cc65-toolchain.sh --print-bin ca65|ld65" >&2; exit 2 ;; esac
    verify || exit $?
    echo "$PREFIX/bin/$2" ;;
  --identity) verify || exit $?; cat "$PREFIX/identity.tsv" ;;
  *) echo "usage: cc65-toolchain.sh --print-pin|--install|--verify|--print-bin ca65|ld65|--identity" >&2; exit 2 ;;
esac
