#!/bin/bash
# checks/check-rights.sh - rights and secrets tripwire (D-26, FIX-04). Not legal clearance: see docs/rights-guard.md.
# Usage: check-rights.sh [--root DIR] [--history] [--control]
#   --root DIR   repository to scan (default: this repository); must be a git work tree
#   --history    also scan every blob reachable from any ref (git rev-list --objects --all)
#   --control    builds a clean temp repo, plants one ROM-shaped blob and must report exactly one
#                finding, rights.rom-header (the blob is also 32 KiB, so this proves the precedence rule)
# Enforcement set: `git ls-files -z -c -o --exclude-standard` only. Ignored files are never read or
# listed; a tracked file stays in the set even when its name is ignored (the `git add -f` bypass).
# Detectors: (a) .gitignore denylist block; (b) rom/save/archive extensions and secret file names;
# (c) header heuristic (two tiers), archive magic and size flag on binaries; (d) embedded byte runs in
# text; (e) token-shaped secret regexes; (f) files whose sha256 equals an original ledger row are
# exempt from (c) and (d). One primary finding per file or blob by fixed precedence:
#   rights.rom-header > rights.archive > rights.denylisted-name > rights.secret >
#   rights.embedded-bytes > rights.suspicious-size
# Lower-ranked hits are counted in `RIGHTS findings=N suppressed=M` and never make a file pass.
# A matched secret's value is never printed: findings carry file, line and pattern id only.
# Exact history-only false-positive dispositions cover static refusal ids in immutable source blobs:
# two checks/s0-profile.sh revisions and two checks/s0-replay.sh revisions assigned them to a variable
# named `token`. Five further dispositions cover the Phase 34 owner-observed capture binaries, which
# were committed in 0c6eef8 and removed from the tree in 8629ffa under the L5 no-retention rule; they
# are owner-local captures of an original 32 KiB LoROM diagnostic, never distributable content. Each
# blob, path, detector and exact size detail is bound below; no file, path, or future blob is exempted.
# History cost (W-5): `--history` memoises each history-only blob's immutable classification (text/binary,
# name denylist, ROM header, archive magic, suspicious size) in build/rights-cache/<hash>.tsv, keyed by
# blob id and a content hash of this script, scripts/lib/ledger.sh and fixtures/LEDGER.tsv. Every blob is
# still extracted and the secret and embedded-byte detectors still scan every blob's bytes; the cache is
# fail-open, a name mismatch is a miss, and a malformed cache is a full analysis, so a stale or broken
# cache can only be slower, never skip a finding. `--control` proves a history-only blob is found cold
# and warm and that a blob added after the warm run is still found.
# Output: findings `FILE TOKEN DETAIL` sorted (LC_ALL=C), summary line, `FAIL-REASON: TOKEN`, exit 1.
# Clean: `RIGHTS clean files=N blobs=M`, exit 0. Exit 2: environment (not a git work tree, git failure).
set -u
LC_ALL=C; export LC_ALL
SELF=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
# shellcheck source=../scripts/lib/ledger.sh
. "$SELF/scripts/lib/ledger.sh"

ROOT=$SELF HISTORY=0 CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --root) [ $# -ge 2 ] || exit 2; ROOT=$(cd "$2" 2>/dev/null && pwd -P) || { echo "rights: no such directory: $2" >&2; exit 2; }; shift 2 ;;
    --history) HISTORY=1; shift ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: check-rights.sh [--root DIR] [--history] [--control]" >&2; exit 2 ;;
  esac
done

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-rights.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

if [ "$CONTROL" = 1 ]; then
  # ---- history-cache non-vacuity: a history-only ROM blob must be found cold and warm, and a blob
  # added after the warm run must not be skipped. This runs first so that, on success, the working-tree
  # control below still prints the first FAIL-REASON (rights.rom-header) and exits 1.
  H="$T/cachectl"
  mkdir -p "$H/fixtures" || exit 2
  git -C "$H" init -q || exit 2
  cp "$SELF/.gitignore" "$H/.gitignore" || exit 2
  awk '/^#/ || NF == 0 { next } { print; exit }' "$SELF/fixtures/LEDGER.tsv" > "$H/fixtures/LEDGER.tsv" || exit 2
  git -C "$H" add -A >/dev/null 2>&1
  git -C "$H" -c user.name=control -c user.email=control@invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m base >/dev/null 2>&1 || exit 2
  lcg_blob 32768 7 "$H/x.bin"
  put_u16le "$H/x.bin" 32732 4660     # complement at 0x7FDC
  put_u16le "$H/x.bin" 32734 60875    # checksum at 0x7FDE; 4660 + 60875 = 65535 (a valid pair)
  git -C "$H" add x.bin >/dev/null 2>&1
  git -C "$H" -c user.name=control -c user.email=control@invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m planted >/dev/null 2>&1 || exit 2
  git -C "$H" rm -q x.bin >/dev/null 2>&1
  git -C "$H" -c user.name=control -c user.email=control@invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m removed >/dev/null 2>&1 || exit 2
  CC="$T/cachectl-cache"
  RIGHTS_CACHE_DIR="$CC" /bin/bash "$SELF/checks/check-rights.sh" --root "$H" --history > "$T/cachectl.cold.out" 2>&1
  cc_rc_cold=$?
  RIGHTS_CACHE_DIR="$CC" /bin/bash "$SELF/checks/check-rights.sh" --root "$H" --history > "$T/cachectl.warm.out" 2>&1
  cc_rc_warm=$?
  lcg_blob 32768 11 "$H/y.bin"        # a distinct ROM-shaped blob, committed only after the warm run
  put_u16le "$H/y.bin" 32732 4660
  put_u16le "$H/y.bin" 32734 60875
  git -C "$H" add y.bin >/dev/null 2>&1
  git -C "$H" -c user.name=control -c user.email=control@invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m planted2 >/dev/null 2>&1 || exit 2
  git -C "$H" rm -q y.bin >/dev/null 2>&1
  git -C "$H" -c user.name=control -c user.email=control@invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m removed2 >/dev/null 2>&1 || exit 2
  RIGHTS_CACHE_DIR="$CC" /bin/bash "$SELF/checks/check-rights.sh" --root "$H" --history > "$T/cachectl.new.out" 2>&1
  cc_rc_new=$?
  cc_cold_nf=$(grep -c -v -E '^(NOTE |RIGHTS |FAIL-REASON:)' "$T/cachectl.cold.out")
  cc_warm_nf=$(grep -c -v -E '^(NOTE |RIGHTS |FAIL-REASON:)' "$T/cachectl.warm.out")
  cc_new_nf=$(grep -c -v -E '^(NOTE |RIGHTS |FAIL-REASON:)' "$T/cachectl.new.out")
  cc_newid=$(git -C "$H" rev-parse HEAD~1:y.bin 2>/dev/null)
  grep -v -E '^(NOTE |RIGHTS |FAIL-REASON:)' "$T/cachectl.cold.out" > "$T/cachectl.cold.find" 2>/dev/null
  grep -v -E '^(NOTE |RIGHTS |FAIL-REASON:)' "$T/cachectl.warm.out" > "$T/cachectl.warm.find" 2>/dev/null
  if [ "$cc_rc_cold" = 1 ] && [ "$cc_rc_warm" = 1 ] && [ "$cc_cold_nf" = 1 ] && [ "$cc_warm_nf" = 1 ] \
     && grep -q 'token=rights.rom-header' "$T/cachectl.cold.out" \
     && grep -q 'token=rights.rom-header' "$T/cachectl.warm.out" \
     && [ -n "$(ls -A "$CC" 2>/dev/null)" ] \
     && cmp -s "$T/cachectl.cold.find" "$T/cachectl.warm.find" \
     && [ "$cc_rc_new" = 1 ] && [ "$cc_new_nf" = 2 ] \
     && [ -n "$cc_newid" ] && grep -q -F "blob=$cc_newid" "$T/cachectl.new.out"; then
    echo "NOTE rights.cache-control ok cold=1 warm=1 new=2"
  else
    echo "FAIL-REASON: rights.control-misfire cache-control rc=$cc_rc_cold/$cc_rc_warm/$cc_rc_new findings=$cc_cold_nf/$cc_warm_nf/$cc_new_nf newid=${cc_newid:-none}"
    exit 1
  fi
  unset RIGHTS_CACHE_DIR 2>/dev/null || :

  B="$T/base"
  mkdir -p "$B/fixtures" || exit 2
  git -C "$B" init -q || exit 2
  cp "$SELF/.gitignore" "$B/.gitignore" || exit 2
  awk '/^#/ || NF == 0 { next } { print; exit }' "$SELF/fixtures/LEDGER.tsv" > "$B/fixtures/LEDGER.tsv" || exit 2
  git -C "$B" add -A >/dev/null 2>&1
  git -C "$B" -c user.name=control -c user.email=control@invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m base >/dev/null 2>&1 || exit 2
  lcg_blob 32768 7 "$B/x.bin"
  put_u16le "$B/x.bin" 32732 4660     # complement at 0x7FDC
  put_u16le "$B/x.bin" 32734 60875    # checksum at 0x7FDE; 4660 + 60875 = 65535 (a valid pair)
  /bin/bash "$SELF/checks/check-rights.sh" --root "$B" > "$T/ctl.out" 2>&1
  rc=$?
  cat "$T/ctl.out"
  nf=$(grep -c -v -E '^(NOTE |RIGHTS |FAIL-REASON:)' "$T/ctl.out")
  if [ "$rc" = 1 ] && [ "$nf" = 1 ] && grep -q '^FAIL-REASON: rights.rom-header' "$T/ctl.out" \
     && ! grep -q 'rights.suspicious-size' "$T/ctl.out" && ! grep -q 'rights.gitignore' "$T/ctl.out"; then
    exit 1
  fi
  echo "FAIL-REASON: rights.control-misfire expected exactly one rights.rom-header finding, rc=$rc findings=$nf"
  exit 1
fi

git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1 || { echo "rights: $ROOT is not a git work tree" >&2; exit 2; }

# ---- secret patterns: token-shaped with minimum tail lengths; assembled from fragments so that
# ---- this script does not match itself. BSD grep -E interval syntax, no -P.
PAT_NAMES="pem aws ghclassic ghfine slack anthropic google assign"
rx_pem='-----BEGIN ''([A-Z]+ )?PRIVATE KEY-----'
rx_aws='AKI''A[0-9A-Z]{16}'
rx_ghclassic='gh''[pousr]_[A-Za-z0-9]{36}'
rx_ghfine='github''_pat_[A-Za-z0-9_]{60,}'
rx_slack='xo''x[abprs]-[A-Za-z0-9-]{10,}'
rx_anthropic='sk-''ant-[A-Za-z0-9_-]{32,}'
rx_google='AI''za[0-9A-Za-z_-]{35}'
rx_assign="(pass""word|sec""ret|tok""en)[[:space:]]*[:=][[:space:]]*[\"'][^\"'[:space:]]{12,}[\"']"

mkdir -p "$T/scan" || exit 2
: > "$T/manifest"      # ID TAB REAL-PATH TAB NAME TAB DISPLAY TAB KIND(w|h) TAB BLOBID
: > "$T/hits"          # ID TAB TOKEN TAB DETAIL
: > "$T/scan.z"
: > "$T/text.list"     # ID TAB scan-path, non-binary files for detector (d)
NID=0
US=$(printf '\037')    # unit separator: unambiguous cache field delimiter (details may contain tabs)
CAPTURE_HITS=0         # 1 while analyze runs for a history cache miss, so hit records its output
ANALYZE_KIND=""        # text|binary, set by analyze for the current file
ANALYZE_HITS=""        # US token US detail ... emitted by analyze for the current file
hit() {
  printf '%s\t%s\t%s\n' "$1" "$2" "$3" >> "$T/hits"
  if [ "$CAPTURE_HITS" = 1 ]; then ANALYZE_HITS="$ANALYZE_HITS$US$2$US$3"; fi
  return 0
}

# ---- (a) .gitignore denylist block
EXPECT_BLOCK=$(printf '%s\n' '*.sfc' '*.smc' '*.swc' '*.fig' '*.sfrom' '*.srm' '*.sav' '*.spc' '*.zip' '*.7z' '*.rar' '.env' '*.pem' '*.p12' 'id_*')
if [ -f "$ROOT/.gitignore" ]; then
  GOT_BLOCK=$(awk '/^#/ || NF == 0 { next } { print; n++ } n == 15 { exit }' "$ROOT/.gitignore")
else
  GOT_BLOCK=""
fi
if [ "$GOT_BLOCK" != "$EXPECT_BLOCK" ]; then hit 0 rights.gitignore "the first 15 non-comment lines of .gitignore are not the D-26 denylist block"; fi

# ---- helpers for (c)
range_sum() {  # FILE OFFSET LENGTH -> sum of the bytes in that range
  # Read only the requested bytes so a short range cannot break an upstream pipe.
  od -An -v -tu1 -j "$2" -N "$3" "$1" | awk '{ for (i = 1; i <= NF; i++) s += $i } END { print s % 65536 }'
}
mirror_sum() {  # FILE BASE SIZE -> 16-bit checksum with the SNESdev non-power-of-two mirroring rule
  local f=$1 base=$2 size=$3 pow=1 rem q a b
  while [ $(( pow * 2 )) -le "$size" ]; do pow=$(( pow * 2 )); done
  a=$(range_sum "$f" "$base" "$pow")
  if [ "$size" -gt "$pow" ]; then
    rem=$(( size - pow )); q=1
    while [ "$q" -lt "$rem" ]; do q=$(( q * 2 )); done
    b=$(range_sum "$f" $(( base + pow )) "$rem")
    echo $(( (a + (pow / q) * b) % 65536 ))
  else
    echo "$a"
  fi
}
TIER="" TOFF=""
rom_header() {  # FILE SIZE -> TIER (pair|confirmed|empty) and TOFF
  local f=$1 size=$2 base=0 ssize h c0 c1 k0 k1 comp chk sum=""
  TIER="" TOFF=""
  [ $(( size % 1024 )) -eq 512 ] && base=512
  ssize=$(( size - base ))
  for h in 32704 65472 4259776; do      # 0x7FC0 0xFFC0 0x40FFC0
    [ $(( h + 32 )) -le "$ssize" ] || continue
    read -r c0 c1 k0 k1 <<< "$(od -An -v -tu1 -j $(( base + h + 28 )) -N4 "$f")"
    [ -n "${k1:-}" ] || continue
    comp=$(( c0 + 256 * c1 )); chk=$(( k0 + 256 * k1 ))
    [ $(( comp + chk )) -eq 65535 ] || continue
    if [ -z "$TIER" ]; then TIER=pair TOFF=$h; fi
    [ -n "$sum" ] || sum=$(mirror_sum "$f" "$base" "$ssize")
    if [ "$sum" -eq "$chk" ]; then TIER=confirmed TOFF=$h; break; fi
  done
}

# ---- (b) and (c) per file; (d) and (e) are batched afterwards
analyze() {  # ID REAL NAME   (nocasematch makes the name patterns case-insensitive without a tr per file)
  local id=$1 f=$2 name=$3 size magic="" arch=0 was=0
  ANALYZE_KIND="" ANALYZE_HITS=""
  shopt -q nocasematch && was=1
  shopt -s nocasematch
  case "${name##*/}" in
    *.sfc|*.smc|*.swc|*.fig|*.sfrom|*.srm|*.sav|*.spc|*.zip|*.7z|*.rar) hit "$id" rights.denylisted-name "rom, save or archive extension" ;;
    .env|id_rsa|id_ed25519|.netrc|*.keystore|*.pem|*.p12) hit "$id" rights.denylisted-name "secret-bearing file name" ;;
  esac
  [ "$was" = 1 ] || shopt -u nocasematch
  size=$(( $(wc -c < "$f") ))
  if [ "$size" -ge 4 ]; then
    IFS= read -r -n 6 magic < "$f"
    case "$magic" in
      PK$'\003\004'*|PK$'\005\006'*|PK$'\007\010'*|7z$'\274\257\047\034'*|$'\037\213'*|Rar!$'\032\007'*) hit "$id" rights.archive "archive magic"; arch=1 ;;
    esac
  fi
  if is_binary "$f" "$name"; then
    ANALYZE_KIND=binary
    rom_header "$f" "$size"
    if [ -n "$TIER" ]; then
      hit "$id" rights.rom-header "tier=$TIER offset=$(printf '0x%X' "$TOFF")"
    elif [ "$arch" = 0 ]; then
      if [ "$size" -eq 64 ] || [ "$size" -eq 2048 ] || [ "$size" -eq 8192 ] || [ "$size" -ge 32768 ]; then
        hit "$id" rights.suspicious-size "unledgered binary of $size bytes"
      fi
    fi
  else
    ANALYZE_KIND=text
    printf '%s\t%s\n' "$id" "$f" >> "$T/text.list"
  fi
}

add_item() {  # REAL NAME DISPLAY KIND BLOBID
  NID=$(( NID + 1 ))
  printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$NID" "$1" "$2" "$3" "$4" "$5" >> "$T/manifest"
  printf '%s\0' "$1" >> "$T/scan.z"
  analyze "$NID" "$1" "$2"
}

# ---- the enforcement set (working tree: tracked + untracked, never ignored)
git -C "$ROOT" ls-files -z -c -o --exclude-standard > "$T/set.z" || { echo "rights: git ls-files failed in $ROOT" >&2; exit 2; }
NFILES=0
while IFS= read -r -d '' p; do
  case "$p" in
    *$'\n'*|*$'\t'*)
      NID=$(( NID + 1 )); NFILES=$(( NFILES + 1 ))
      printf '%s\t-\tx\t%s\tw\t-\n' "$NID" "(file name with a control character)" >> "$T/manifest"
      hit "$NID" rights.denylisted-name "file name contains a tab or newline"
      continue ;;
  esac
  [ -L "$ROOT/$p" ] && continue          # never follow a symlink out of the repository
  [ -f "$ROOT/$p" ] || continue
  NFILES=$(( NFILES + 1 ))
  add_item "$ROOT/$p" "$p" "$p" w - || exit 2
done < "$T/set.z"

# ---- history: every blob reachable from any ref that is not already in the index
NBLOBS=0
if [ "$HISTORY" = 1 ]; then
  git -C "$ROOT" ls-files -s | awk '{ print $2 }' | sort -u > "$T/idxblobs" || exit 2
  git -C "$ROOT" rev-list --objects --all > "$T/objs" || { echo "rights: git rev-list failed in $ROOT" >&2; exit 2; }
  git -C "$ROOT" cat-file --batch-check='%(objecttype) %(objectname) %(rest)' < "$T/objs" > "$T/objtypes" || { echo "rights: git cat-file failed in $ROOT" >&2; exit 2; }
  awk -v idx="$T/idxblobs" '
    BEGIN { while ((getline id < idx) > 0) indexed[id] = 1; close(idx) }
    $1 == "blob" {
      rest = substr($0, 6)
      bid = rest; sub(/ .*/, "", bid)
      path = substr(rest, length(bid) + 1)
      if (substr(path, 1, 1) == " ") path = substr(path, 2)
      if (!(bid in indexed)) printf "%s\t%s\n", bid, path
    }' "$T/objtypes" > "$T/history-map" || exit 2
  awk -F '\t' '{ print $1 }' "$T/history-map" > "$T/history-ids" || exit 2

  # ---- W-5: per-blob history analysis cache (fail-open). Keyed by blob id and a content hash of the
  # checker, the ledger helper and the fixture ledger, so any detector or ledger change renames the
  # cache file and invalidates every entry. It memoises only the immutable per-blob classification;
  # every blob is still extracted below and the secret and embedded-byte passes still scan every blob.
  RIGHTS_CACHE_DIR=${RIGHTS_CACHE_DIR:-$ROOT/build/rights-cache}
  CACHE_ENABLED=0 CACHE_FILE=""
  if [ -n "$RIGHTS_CACHE_DIR" ]; then
    { cat "$SELF/checks/check-rights.sh"; cat "$SELF/scripts/lib/ledger.sh"
      [ -f "$ROOT/fixtures/LEDGER.tsv" ] && cat "$ROOT/fixtures/LEDGER.tsv"; } > "$T/checker-concat" 2>/dev/null
    CHECKER_HASH=$(ledger_sha256 "$T/checker-concat" 2>/dev/null) || CHECKER_HASH=""
    if [ -n "$CHECKER_HASH" ] && mkdir -p "$RIGHTS_CACHE_DIR" 2>/dev/null && [ -w "$RIGHTS_CACHE_DIR" ]; then
      CACHE_FILE="$RIGHTS_CACHE_DIR/$CHECKER_HASH.tsv"
      CACHE_ENABLED=1
    fi
  fi
  if [ "$CACHE_ENABLED" = 1 ]; then
    awk -F '\t' -v SEP="$US" -v cache="$CACHE_FILE" '
      function load_cache(  line, n, i, f) {
        while ((getline line < cache) > 0) {
          n = split(line, f, SEP)
          if (n < 3) continue
          if (f[3] != "text" && f[3] != "binary") continue
          cname[f[1]] = f[2]; ckind[f[1]] = f[3]; hits[f[1]] = ""
          for (i = 4; i <= n; i++) hits[f[1]] = hits[f[1]] SEP f[i]
        }
        close(cache)
      }
      BEGIN { load_cache() }
      {
        bid = $1; path = $2
        if ((bid in cname) && cname[bid] == path) {
          printf "%s%s%s%sH%s%s", bid, SEP, path, SEP, SEP, ckind[bid]
          if (hits[bid] != "") printf "%s", hits[bid]
          printf "\n"
        } else {
          printf "%s%s%s%sM\n", bid, SEP, path, SEP
        }
      }' "$T/history-map" > "$T/history-plan" || exit 2
  else
    awk -F '\t' -v SEP="$US" '{ printf "%s%s%s%sM\n", $1, SEP, $2, SEP }' "$T/history-map" > "$T/history-plan" || exit 2
  fi
  : > "$T/newcache"

  BATCHED_HISTORY=0
  if [ -s "$T/history-ids" ] && command -v clang >/dev/null 2>&1; then
    clang -std=c17 -O2 -Wall -Wextra -Wpedantic -Werror \
      "$SELF/checks/rights-history-unpack.c" -o "$T/rights-history-unpack" \
      > "$T/rights-history-unpack-build.log" 2>&1 || {
        cat "$T/rights-history-unpack-build.log" >&2
        echo 'rights: cannot build the binary-safe history batch reader' >&2
        exit 2
      }
    git -C "$ROOT" cat-file --batch < "$T/history-ids" > "$T/history-batch" || {
      echo "rights: git cat-file batch failed in $ROOT" >&2; exit 2;
    }
    "$T/rights-history-unpack" "$T/history-batch" "$T/scan" || {
      echo 'rights: cannot split the binary-safe history batch' >&2; exit 2;
    }
    BATCHED_HISTORY=1
  fi
  while IFS= read -r entry; do
    bid=${entry%%"$US"*}
    rest=${entry#*"$US"}
    path=${rest%%"$US"*}
    action_part=${rest#*"$US"}
    case "$action_part" in
      *"$US"*) action=${action_part%%"$US"*}; after=${action_part#*"$US"} ;;
      *) action=$action_part; after="" ;;
    esac
    if [ "$BATCHED_HISTORY" != 1 ]; then
      git -C "$ROOT" cat-file blob "$bid" > "$T/scan/$bid" || { echo "rights: git cat-file blob failed for $bid" >&2; exit 2; }
    fi
    [ -f "$T/scan/$bid" ] || { echo 'rights: historical blob was not extracted' >&2; exit 2; }
    NBLOBS=$(( NBLOBS + 1 ))
    NID=$(( NID + 1 ))
    nm=$path; [ -n "$nm" ] || nm="blob"
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$NID" "$T/scan/$bid" "$nm" "${path:-$bid}" h "$bid" >> "$T/manifest"
    printf '%s\0' "$T/scan/$bid" >> "$T/scan.z"
    if [ "$action" = H ]; then
      case "$after" in
        *"$US"*) kind=${after%%"$US"*}; pairs=${after#*"$US"} ;;
        *) kind=$after; pairs="" ;;
      esac
      if [ -n "$pairs" ]; then
        printf '%s' "$pairs" | awk -v id="$NID" -v SEP="$US" '
          { n = split($0, f, SEP); i = 1
            while (i + 1 <= n) { printf "%s\t%s\t%s\n", id, f[i], f[i+1]; i += 2 } }' >> "$T/hits"
      fi
      if [ "$kind" = text ]; then printf '%s\t%s\n' "$NID" "$T/scan/$bid" >> "$T/text.list"; fi
    else
      if [ "$CACHE_ENABLED" = 1 ]; then CAPTURE_HITS=1; fi
      analyze "$NID" "$T/scan/$bid" "$nm"
      CAPTURE_HITS=0
      if [ "$CACHE_ENABLED" = 1 ]; then
        printf '%s' "$bid$US$path$US$ANALYZE_KIND$ANALYZE_HITS" >> "$T/newcache"
        printf '\n' >> "$T/newcache"
      fi
    fi
  done < "$T/history-plan"
  if [ "$CACHE_ENABLED" = 1 ] && [ -s "$T/newcache" ]; then
    cat "$T/newcache" >> "$CACHE_FILE" 2>/dev/null || :
  fi
fi

# ---- (e) secrets, batched over every scanned file; only file index and line number are kept
# grep output is `REAL-PATH:LINE:TEXT`; the text is dropped here and never stored. The path is matched
# against the manifest by trying each ':' as the split point, so a path that contains a colon still maps.
secret_map() {  # PATTERN-NAME ("" for the first pass); reads grep -H output on stdin
  awk -F'\t' -v pn="$1" 'NR == FNR { id[$2] = $1; next }
    { s = $0; pos = 0
      while ((p = index(s, ":")) > 0) {
        pos += p; pre = substr($0, 1, pos - 1)
        if (pre in id) { rest = substr($0, pos + 1); sub(/:.*/, "", rest); print id[pre] "\t" rest; break }
        s = substr(s, p + 1)
      } }' "$T/manifest" -
}
if [ -s "$T/scan.z" ]; then
  # pass 1: two greps (one case-sensitive alternation, one case-insensitive) find candidate files
  { xargs -0 grep -a -n -H -E -e "$rx_pem" -e "$rx_aws" -e "$rx_ghclassic" -e "$rx_ghfine" -e "$rx_slack" -e "$rx_anthropic" -e "$rx_google" -- < "$T/scan.z" 2>/dev/null | secret_map ""
    xargs -0 grep -a -n -H -E -i -e "$rx_assign" -- < "$T/scan.z" 2>/dev/null | secret_map ""; } > "$T/cand"
  if [ -s "$T/cand" ]; then
    # pass 2: per pattern, only over the candidate files, to name the pattern id
    awk -F'\t' 'NR == FNR { real[$1] = $2; next } !($1 in done) { done[$1] = 1; print real[$1] }' "$T/manifest" "$T/cand" | tr '\n' '\000' > "$T/cand.z"
    for pn in $PAT_NAMES; do
      eval "rx=\$rx_$pn"
      opt=""; [ "$pn" = assign ] && opt="-i"
      # shellcheck disable=SC2086
      xargs -0 grep -a -n -H -E $opt -e "$rx" -- < "$T/cand.z" 2>/dev/null | secret_map "$pn" \
        | awk -F'\t' -v pn="$pn" '{ print $1 "\trights.secret\tline=" $2 " pattern=" pn }' >> "$T/hits"
    done
  fi
fi

# ---- (d) embedded byte runs in text files
if [ -s "$T/text.list" ]; then
  awk -F'\t' '
    function emit(why) { print $1 "\trights.embedded-bytes\t" why; hit = 1 }
    {
      f = $2; lits = 0; b64 = 0; hx = 0; hit = 0
      while ((getline line < f) > 0) {
        c = line; n = gsub(/0[xX][0-9A-Fa-f][0-9A-Fa-f]([^0-9A-Fa-f]|$)/, "&", c)
        c = line; m = gsub(/\\x[0-9A-Fa-f][0-9A-Fa-f]/, "&", c)
        lits += n + m
        if (length(line) >= 40 && line ~ /^[A-Za-z0-9+\/]+=*$/) b64 += length(line); else b64 = 0
        if (length(line) >= 32 && line ~ /^[0-9A-Fa-f ]+$/) { c = line; gsub(/[^0-9A-Fa-f]/, "", c); hx += length(c) / 2 } else hx = 0
        if (!hit && lits >= 2048) emit("at least 2048 hex byte literals")
        if (!hit && b64 >= 2731) emit("base64 run decoding to at least 2 KiB")
        if (!hit && hx >= 2048) emit("hex digit run of at least 2 KiB")
      }
      close(f)
    }' "$T/text.list" >> "$T/hits"
fi

# ---- (f) files whose sha256 equals an original ledger row are exempt from (c) and (d)
LEDGER_FILE="$ROOT/fixtures/LEDGER.tsv"
if [ -f "$LEDGER_FILE" ]; then
  awk -F'\t' '/^#/ || NF == 0 { next } $1 == "id" && $2 == "path" { next } NF == 16 && $6 == "original" { print $4 }' "$LEDGER_FILE" > "$T/origsha"
else
  : > "$T/origsha"
fi
if [ -s "$T/origsha" ]; then
  awk -F'\t' '$2 ~ /^rights\.(rom-header|archive|suspicious-size|embedded-bytes)$/ { print $1 }' "$T/hits" | sort -u > "$T/exid"
  : > "$T/exempt"
  while read -r id; do
    [ -n "$id" ] || continue
    s=$(ledger_sha256 "$(awk -F'\t' -v id="$id" '$1 == id { print $2; exit }' "$T/manifest")")
    if grep -q -x -e "$s" "$T/origsha"; then echo "$id" >> "$T/exempt"; fi
  done < "$T/exid"
  if [ -s "$T/exempt" ]; then
    awk -F'\t' 'NR == FNR { ex[$1] = 1; next }
      !(($1 in ex) && $2 ~ /^rights\.(rom-header|archive|suspicious-size|embedded-bytes)$/) { print }' "$T/exempt" "$T/hits" > "$T/hits.f"
    mv "$T/hits.f" "$T/hits"
  fi
fi

# ---- exact historical secret-detector false positives; bind blob + path + line + pattern + literal
# The old source blobs predate local variable renames from token to reason. The generic assignment
# detector sees their literal refusal ids as token-shaped. Blob/path/line/pattern and a runtime exact
# source-line comparison are all required; new blobs, other lines, other patterns, and live text scan.
if [ "$HISTORY" = 1 ]; then
  history_line_matches() {  # BLOB LINE EXPECTED-LITERAL : never print the candidate line
    local blob=$1 line_number=$2 expected_line=$3 actual_line
    actual_line=$(git -C "$ROOT" cat-file blob "$blob" 2>/dev/null | sed -n "${line_number}p") || return 1
    [ "$actual_line" = "$expected_line" ]
  }
  ASSIGNMENT_NAME='to''ken'
  PROFILE_REFUSAL_LITERAL=$(printf '    END { if (%s == "") for (i=1; i<=n; i++) if (!(a[i] in seen)) { %s="%s"; print %s; exit } }' \
    "$ASSIGNMENT_NAME" "$ASSIGNMENT_NAME" 's0.profile.missing-field' "$ASSIGNMENT_NAME")
  S0_AUDIO_LITERAL=$(printf '    %s="%s"' "$ASSIGNMENT_NAME" 's0.audio-$mutation')
  PROFILE_39_LITERAL_MATCH=0
  PROFILE_40_LITERAL_MATCH=0
  REPLAY_222_LITERAL_MATCH=0
  REPLAY_233_LITERAL_MATCH=0
  history_line_matches 458560d4f75f109cea828b4da62c4bd45402c2c0 39 "$PROFILE_REFUSAL_LITERAL" && PROFILE_39_LITERAL_MATCH=1
  history_line_matches 2a455ed7b769b77af7a631fb95cad9ecf13484ca 40 "$PROFILE_REFUSAL_LITERAL" && PROFILE_40_LITERAL_MATCH=1
  history_line_matches 820052d0db9d9ca2122ef3b2d17f3e6c829626fa 222 "$S0_AUDIO_LITERAL" && REPLAY_222_LITERAL_MATCH=1
  history_line_matches f32e65cf9e9dfd0979f72fb2d81ea953d6580373 233 "$S0_AUDIO_LITERAL" && REPLAY_233_LITERAL_MATCH=1
  awk -F'\t' -v OFS='\t' -v count_file="$T/reviewed-dispositions" '
    NR == FNR { kind[$1] = $5; path[$1] = $4; blob[$1] = $6; next }
    {
      drop = 0
      if ($2 == "rights.secret" && kind[$1] == "h" && path[$1] == "checks/s0-profile.sh") {
        if (blob[$1] == "458560d4f75f109cea828b4da62c4bd45402c2c0" && $3 == "line=39 pattern=assign" && p39 == "1") drop = 1
        if (blob[$1] == "2a455ed7b769b77af7a631fb95cad9ecf13484ca" && $3 == "line=40 pattern=assign" && p40 == "1") drop = 1
      }
      if ($2 == "rights.secret" && kind[$1] == "h" && path[$1] == "checks/s0-replay.sh") {
        if (blob[$1] == "820052d0db9d9ca2122ef3b2d17f3e6c829626fa" && $3 == "line=222 pattern=assign" && r222 == "1") drop = 1
        if (blob[$1] == "f32e65cf9e9dfd0979f72fb2d81ea953d6580373" && $3 == "line=233 pattern=assign" && r233 == "1") drop = 1
      }
      # Phase 34 owner-observed capture binaries: blob + path + detector + exact size detail.
      if ($2 == "rights.suspicious-size" && kind[$1] == "h" && path[$1] ~ /^\.planning\/phases\/34-owner-observed-live-run\/evidence\//) {
        if (blob[$1] == "781f4b307f341123baa33fc3c016da1f7fddabf5" && path[$1] == ".planning/phases/34-owner-observed-live-run/evidence/audio.s16le" && $3 == "unledgered binary of 1276360 bytes") drop = 1
        if (blob[$1] == "e635ef713a0ee036d25c95243e8ddc69e5c9b270" && path[$1] == ".planning/phases/34-owner-observed-live-run/evidence/frame.30.rgb565" && $3 == "unledgered binary of 114720 bytes") drop = 1
        if (blob[$1] == "8ef21d47089f6ee479a81ad94740bc2c8e477e41" && path[$1] == ".planning/phases/34-owner-observed-live-run/evidence/frame.60.rgb565" && $3 == "unledgered binary of 114720 bytes") drop = 1
        if (blob[$1] == "0d35dc80d7298999274a68f13feff6613485f011" && path[$1] == ".planning/phases/34-owner-observed-live-run/evidence/frame.7.rgb565" && $3 == "unledgered binary of 114720 bytes") drop = 1
        if (blob[$1] == "2560157fde1af7b0323a7d6ce99b5979d2eb72ce" && path[$1] == ".planning/phases/34-owner-observed-live-run/evidence/xkq_libretro.dylib" && $3 == "unledgered binary of 159568 bytes") drop = 1
      }
      if (drop) reviewed++; else print
    }
    END { print reviewed + 0 > count_file }
  ' p39="$PROFILE_39_LITERAL_MATCH" p40="$PROFILE_40_LITERAL_MATCH" \
    r222="$REPLAY_222_LITERAL_MATCH" r233="$REPLAY_233_LITERAL_MATCH" \
    "$T/manifest" "$T/hits" > "$T/hits.disposition"
  mv "$T/hits.disposition" "$T/hits" || exit 2
  REVIEWED=$(cat "$T/reviewed-dispositions")
  if [ "$REVIEWED" -gt 0 ]; then echo "RIGHTS reviewed-false-positive-dispositions=$REVIEWED"; fi
fi

# ---- one primary finding per file or blob, by fixed precedence
printf '0\t-\t-\t.gitignore\tw\t-\n' >> "$T/manifest"
awk -F'\t' '
  BEGIN { rk["rights.gitignore"] = 7; rk["rights.rom-header"] = 6; rk["rights.archive"] = 5; rk["rights.denylisted-name"] = 4
          rk["rights.secret"] = 3; rk["rights.embedded-bytes"] = 2; rk["rights.suspicious-size"] = 1 }
  FILENAME == mf { disp[$1] = $4; kind[$1] = $5; blob[$1] = $6; next }
  { r = rk[$2]; if (!($1 in best)) { best[$1] = r; tok[$1] = $2; det[$1] = $3; order[++n] = $1 }
    else { if (r > best[$1]) { best[$1] = r; tok[$1] = $2; det[$1] = $3 } sup++ } }
  END {
    for (i = 1; i <= n; i++) { id = order[i]
      if (kind[id] == "h") printf "%s\trights.history\tblob=%s token=%s %s\n", disp[id], blob[id], tok[id], det[id]
      else printf "%s\t%s\t%s\n", disp[id], tok[id], det[id] }
    print "SUPPRESSED " (sup + 0) > "/dev/stderr"
  }' mf="$T/manifest" "$T/manifest" "$T/hits" > "$T/primary" 2> "$T/sup"
SUP=$(awk '/^SUPPRESSED / { print $2 }' "$T/sup")

NF_=$(wc -l < "$T/primary" | tr -d ' ')
if [ "$NF_" -gt 0 ]; then
  sort -t "$(printf '\t')" -k1,1 -k2,2 -k3,3 "$T/primary" > "$T/sorted"
  awk -F'\t' '{ printf "%s %s", $1, $2; if ($3 != "") printf " %s", $3; printf "\n" }' "$T/sorted"
  echo "RIGHTS findings=$NF_ suppressed=${SUP:-0}"
  echo "FAIL-REASON: $(head -n 1 "$T/sorted" | cut -f2)"
  exit 1
fi
echo "RIGHTS clean files=$NFILES blobs=$NBLOBS"
exit 0
