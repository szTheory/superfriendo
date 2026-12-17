#!/bin/bash
# scripts/lib/ledger.sh - sourced helpers for the fixture ledger and the rights guard
# (D-25, D-26; a helper, not a check). Stock macOS bash 3.2, awk, od, tr, head, wc.
#
# LEDGER                  path of the ledger being read (default fixtures/LEDGER.tsv)
# ledger_sha256 FILE      lowercase hex sha256 of FILE
# ledger_rows [FILE]      data rows (no header, comments or blank lines), TAB separated
# ledger_field ID COLUMN  value of COLUMN (a header name) in the row with that id
# is_binary PATH [NAME]   0 if PATH is "binary" (D-25): a NUL in the first 8000 bytes, a binary
#                         extension on NAME (default PATH), or over 4096 bytes with more than 30
#                         percent bytes outside tab, newline, carriage return and printable ASCII
# lcg_blob SIZE SEED OUT  synthetic test bytes from a small LCG (used only by controls; no real data)
# put_u16le FILE OFF VAL  overwrite two bytes of FILE at OFF with VAL, little-endian, in place
# byte_sum FILE           sum of all bytes of FILE modulo 65536

LEDGER_HEADER_COLUMNS="id path bytes sha256 kind origin storage source source_rev build_cmd toolchain license redistribution approval source_sha256 build_cmd_sha256"
LEDGER=${LEDGER:-fixtures/LEDGER.tsv}

ledger_sha256() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum < "$1" | cut -d' ' -f1
  else
    shasum -a 256 < "$1" | cut -d' ' -f1
  fi
}

ledger_rows() {
  awk -F'\t' '/^#/ || NF == 0 { next } $1 == "id" && $2 == "path" { next } { print }' "${1:-$LEDGER}"
}

ledger_field() {
  awk -F'\t' -v id="$1" -v col="$2" '
    /^#/ || NF == 0 { next }
    $1 == "id" && $2 == "path" { for (i = 1; i <= NF; i++) if ($i == col) c = i; next }
    c && $1 == id { print $c; exit }' "$LEDGER"
}

# is_binary needs LC_ALL=C (byte-length strings). It spawns no process for a small file: the NUL
# test uses `read -d ''` (a NUL ends the read), which is why the 8001-byte read is used: a NUL lies
# inside the first 8000 bytes exactly when read succeeded and fewer than 8000 bytes came back.
is_binary() {
  local was=0 rc
  shopt -q nocasematch && was=1
  shopt -s nocasematch
  _is_binary "$@"; rc=$?
  [ "$was" = 1 ] || shopt -u nocasematch
  return $rc
}
_is_binary() {
  local f=$1 name=${2:-$1} size hdr="" rc np
  [ -f "$f" ] || return 1
  case "${name##*/}" in
    *.sfc|*.smc|*.swc|*.fig|*.sfrom|*.srm|*.sav|*.spc|*.bin|*.rom|*.zip|*.7z|*.rar|*.gz|*.png|*.jpg|*.wav|*.o|*.a|*.wasm) return 0 ;;
  esac
  IFS= read -r -d '' -n 8001 hdr < "$f"; rc=$?
  [ "$rc" -eq 0 ] && [ "${#hdr}" -lt 8000 ] && return 0
  if [ "$rc" -ne 0 ]; then size=${#hdr}; else size=$(( $(wc -c < "$f") )); fi
  if [ "$size" -gt 4096 ]; then
    np=$(( $(tr -d '\11\12\15\40-\176' < "$f" | wc -c) ))
    [ $((np * 100)) -gt $((size * 30)) ] && return 0
  fi
  return 1
}

lcg_blob() {  # SIZE SEED OUT: deterministic pseudo-random bytes (not secret, not real content)
  local fmt
  fmt=$(awk -v n="$1" -v x="$2" 'BEGIN {
    for (i = 0; i < n; i++) {
      x = (x * 1664525 + 1013904223) % 4294967296
      printf "\\%03o", int(x / 65536) % 256
    }
  }')
  printf "$fmt" > "$3"
}

put_u16le() {  # FILE OFFSET VALUE
  local lo=$(( $3 & 255 )) hi=$(( ($3 >> 8) & 255 ))
  printf "$(printf '\\%03o\\%03o' "$lo" "$hi")" | dd of="$1" bs=1 seek="$2" conv=notrunc 2>/dev/null
}

byte_sum() {
  od -An -v -tu1 "$1" | awk '{ for (i = 1; i <= NF; i++) s += $i } END { print s % 65536 }'
}
