#!/bin/bash
# checks/cc65-pin.sh - the pinned cc65 scenario-tool record is complete, internally consistent and
# bound to its licence record, with no network and no cc65 install needed.
# Usage: cc65-pin.sh [--pin FILE] [--basis FILE] [--control]
# Checks: pin record keys (exactly once), 64-hex hashes, 40-hex tag commit, source URL names the pinned tag,
# version equals tag, build_id is one word and appears in both version strings, licence is Zlib and the
# licence basis row repeats the pin's revision, member, byte count and hash, the toolchain script carries
# no hash literal of its own (the pin file is the single source), the local prefix is git-ignored, the
# decision record exists and quotes the source hash. When the pinned prefix is installed it is also
# verified (NOTE line either way: an absent install is visible, not a pass of the build).
# --control feeds mutated copies and requires each to fail with its own reason; the final line is the
# first reason and the exit status is 1, so the checker row proves the detector can fail.
# Reasons: cc65.pin-schema cc65.pin-hash cc65.pin-url cc65.pin-version cc65.pin-license cc65.pin-basis
#          cc65.pin-script cc65.pin-ignore cc65.pin-decision cc65.pin-install
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

PIN=docs/decisions/cc65-pin.tsv BASIS=docs/decisions/cc65-license-basis.tsv CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --pin) [ $# -ge 2 ] || exit 2; PIN=$2; shift 2 ;;
    --basis) [ $# -ge 2 ] || exit 2; BASIS=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: cc65-pin.sh [--pin FILE] [--basis FILE] [--control]" >&2; exit 2 ;;
  esac
done

SCRIPT=scripts/cc65-toolchain.sh
DECISION=docs/decisions/G-cc65-toolchain.md
reason=""
nfail=0
bad() { printf 'FAIL-REASON: cc65.%s %s\n' "$1" "$2"; [ -n "$reason" ] || reason=$1; nfail=$((nfail + 1)); }
val() { awk -F'\t' -v k="$1" '$1 == k { n++; v = $2 } END { if (n == 1) print v; else exit 1 }' "$PIN"; }
is_hex() { case "$1" in *[!0-9a-f]*|"") return 1 ;; esac; [ "${#1}" -eq "$2" ]; }
sha256_of() { shasum -a 256 "$1" | cut -d' ' -f1; }

run_checks() {
  local k v keys
  [ -f "$PIN" ] && [ -f "$BASIS" ] || { bad pin-schema "missing pin or basis file"; return; }
  [ "$(sed -n 1p "$PIN")" = "format=superfriendo-cc65-pin-v1" ] || bad pin-schema "format line"
  keys="name version tag tag_commit source_url source_bytes source_sha256 source_top_dir license_spdx license_member license_bytes license_sha256 build_id ca65_version_string ld65_version_string local_prefix build_targets"
  for k in $keys; do
    v=$(val "$k") || { bad pin-schema "key $k is not present exactly once"; continue; }
    [ -n "$v" ] || bad pin-schema "key $k is empty"
  done
  is_hex "$(val source_sha256)" 64 || bad pin-hash "source_sha256 is not 64 lowercase hex"
  is_hex "$(val license_sha256)" 64 || bad pin-hash "license_sha256 is not 64 lowercase hex"
  is_hex "$(val tag_commit)" 40 || bad pin-hash "tag_commit is not 40 lowercase hex"
  case "$(val source_bytes)" in ""|*[!0-9]*) bad pin-hash "source_bytes is not decimal" ;; esac
  case "$(val license_bytes)" in ""|*[!0-9]*) bad pin-hash "license_bytes is not decimal" ;; esac
  case "$(val source_url)" in
    "https://github.com/cc65/cc65/archive/refs/tags/$(val tag).tar.gz") ;;
    *) bad pin-url "source_url is not the https archive of the pinned tag" ;;
  esac
  [ "$(val version)" = "$(val tag)" ] || bad pin-version "version differs from tag"
  v=$(val build_id)
  case "$v" in ""|*[!A-Za-z0-9._-]*) bad pin-version "build_id must be one word of [A-Za-z0-9._-]" ;; esac
  case "$(val ca65_version_string)" in *" - $v") ;; *) bad pin-version "ca65 version string does not end with the build_id" ;; esac
  case "$(val ld65_version_string)" in *" - $v") ;; *) bad pin-version "ld65 version string does not end with the build_id" ;; esac
  [ "$(val license_spdx)" = "Zlib" ] || bad pin-license "license_spdx is not Zlib"
  # licence basis row
  if ! awk -F'\t' -v rev="$(val tag_commit)" -v mem="$(val license_member)" -v by="$(val license_bytes)" -v sha="$(val license_sha256)" -v url="$(val source_url)" '
        NR == 1 { fmt = $0; next }
        $1 == "component" { next }
        $1 == "cc65" { n++; ok = ($2 == rev && $3 == url && $4 == mem && $5 == by && $6 == sha && $7 ~ /[Zz]lib/) }
        END { exit !(fmt == "format=superfriendo-cc65-license-basis-v1" && n == 1 && ok) }' "$BASIS"; then
    bad pin-basis "licence basis row does not repeat the pin revision, url, member, bytes, hash and name the Zlib terms"
  fi
  # the script must not carry its own hash literal
  if grep -E '[0-9a-f]{64}' "$SCRIPT" >/dev/null 2>&1; then bad pin-script "$SCRIPT contains a 64-hex literal; the pin file is the only source"; fi
  grep -q 'docs/decisions/cc65-pin.tsv' "$SCRIPT" || bad pin-script "$SCRIPT does not read the pin file"
  # the prefix must be ignored (identity and binaries are local, never committed)
  case "$(val local_prefix)" in
    .tools/cc65-*) if ! grep -Fxq "$(val local_prefix)/" .gitignore; then bad pin-ignore "local prefix is not listed in .gitignore"; fi ;;
    *) bad pin-ignore "local_prefix is not under .tools/cc65-*" ;;
  esac
  [ -f "$DECISION" ] && grep -Fq "$(val source_sha256)" "$DECISION" && grep -Fq "follow ur recs" "$DECISION" || \
    bad pin-decision "$DECISION is missing, lacks the source hash or does not quote the owner reply"
}

install_note() {
  if /bin/bash "$SCRIPT" --verify >/dev/null 2>&1; then
    echo "NOTE cc65.installed pinned prefix verified"
  else
    # distinguish absent from wrong: only an installed-but-wrong prefix fails
    if [ -f "$ROOT/$(val local_prefix)/identity.tsv" ]; then
      bad pin-install "pinned prefix exists but does not verify: $(/bin/bash "$SCRIPT" --verify 2>&1 | tail -1)"
    else
      echo "NOTE cc65.not-installed pinned prefix absent; scenario build rows will not run (scripts/cc65-toolchain.sh --install)"
    fi
  fi
}

if [ "$CONTROL" = 1 ]; then
  T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-cc65pin.XXXXXX") || exit 2
  trap 'rm -rf "$T"' EXIT
  /bin/bash "$0" >/dev/null 2>&1 || { echo "FAIL-REASON: cc65.control-baseline the unmutated pin does not pass"; exit 2; }
  expect_reason() {  # NAME REASON PINFILE BASISFILE
    local out
    out=$(/bin/bash "$0" --pin "$3" --basis "$4" 2>&1)
    if printf '%s\n' "$out" | grep -q "^FAIL-REASON: cc65.$2"; then
      echo "CC65-CONTROL $1 ok reason=cc65.$2"
    else
      echo "FAIL-REASON: cc65.control-missed $1 expected cc65.$2"; exit 2
    fi
  }
  sed "s|^source_sha256	.*|source_sha256	zz|" "$PIN" > "$T/hash.tsv"
  expect_reason bad-source-hash pin-hash "$T/hash.tsv" "$BASIS"
  sed "s|^source_url	.*|source_url	https://example.invalid/cc65.tar.gz|" "$PIN" > "$T/url.tsv"
  expect_reason foreign-url pin-url "$T/url.tsv" "$BASIS"
  sed "s|^license_spdx	.*|license_spdx	MIT|" "$PIN" > "$T/lic.tsv"
  expect_reason wrong-license pin-license "$T/lic.tsv" "$BASIS"
  grep -v '^build_id	' "$PIN" > "$T/key.tsv"
  expect_reason missing-key pin-schema "$T/key.tsv" "$BASIS"
  sed "s|^license_sha256	.*|license_sha256	0000000000000000000000000000000000000000000000000000000000000000|" "$PIN" > "$T/lh.tsv"
  expect_reason licence-hash-drift pin-basis "$T/lh.tsv" "$BASIS"
  echo "FAIL-REASON: cc65.control-detected five mutated pin records were each rejected with their own reason"
  exit 1
fi

run_checks
install_note
if [ "$nfail" -gt 0 ]; then
  echo "cc65-pin: $nfail finding(s)"
  exit 1
fi
echo "cc65-pin: pin record, licence basis and decision record are consistent"
exit 0
