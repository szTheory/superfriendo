#!/bin/bash
# scripts/ssts65816-fetch.sh [--dest DIR] [--write-manifest PATH] | --check-archive TARBALL
# network bootstrap, not a check row; never called by scripts/check.sh; G3 permission local-fetch/scheduled-fetch.
#
# Fetches the pinned SingleStepTests 65816 set (commit 307c63f5..., 2026-10-16) from codeload.github.com into
# a fresh temp dir, verifies it, and only then moves the unpacked tree to the destination
# (default ${SUPERFRIENDO_SSTS65816_DIR:-build/third-party/ssts-65816}, git-ignored, about 3.5 GB unpacked). The archive is
# never extracted into the repository tree and no archive is kept.
#
# Order of work (T-02-16): scripts/g3-precondition.sh must pass (else exit 1); the archive is LISTED before it is
# extracted and refused (exit 1, `FETCH REFUSED: ...`) when any entry
#   - does not start with the single pinned top directory `65816-<pin>/`, contains `..`, or starts with `/`, or
#   - is not a regular file or a directory (symlink, hardlink, character or block device, fifo).
# After extraction the LICENCE sha256 and the aggregate anchor (sha256 of `shasum -a 256 v1/*.json` run in the
# extracted root under LC_ALL=C) are verified. The tarball hash itself is not stable, so only per-file hashes count.
#   --write-manifest PATH  write the manifest (`path bytes sha256 tests` for the 512 files of v1/) to PATH
#   otherwise              every file's bytes and sha256 must equal the committed
#                          fixtures/third-party/ssts-65816/MANIFEST.tsv
#   --check-archive TARBALL  run only the two listing checks on a local tarball; exit 0 clean, 1 refused; no
#                          network, no cache, no precondition-independent side effects
# Exit 0 done, 1 refused or verification failure, 2 environment (missing tool, network, usage).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2

PIN=307c63f5673c8c6b861c52f71ddb89212a227480
TREE=01f5dea9254640c9ff9c23131ad8d46fccd26ca8   # reference only; a tarball cannot prove it
TOP="65816-$PIN"
URL="https://codeload.github.com/SingleStepTests/65816/tar.gz/$PIN"
LIC_SHA=3f7d091c160096758dced3f5ac0b7d3fb14ce805ddabf63a45bc85f0103afcfe
ANCHOR=e413c8f5eba430ec85f4dae2c85f94d9bc2de94711b8c244f25ce0a780dae1ce
COMMITTED_MANIFEST=$ROOT/fixtures/third-party/ssts-65816/MANIFEST.tsv

DEST=""; WRITE_MANIFEST=""; CHECK_ARCHIVE=""
usage() { echo "usage: ssts65816-fetch.sh [--dest DIR] [--write-manifest PATH] | --check-archive TARBALL" >&2; exit 2; }
while [ $# -gt 0 ]; do
  case "$1" in
    --dest) [ $# -ge 2 ] || usage; DEST=$2; shift 2 ;;
    --write-manifest) [ $# -ge 2 ] || usage; WRITE_MANIFEST=$2; shift 2 ;;
    --check-archive) [ $# -ge 2 ] || usage; CHECK_ARCHIVE=$2; shift 2 ;;
    *) usage ;;
  esac
done
[ -z "$CHECK_ARCHIVE" ] || [ -z "$DEST$WRITE_MANIFEST" ] || usage

/bin/bash "$ROOT/scripts/g3-precondition.sh" || exit 1

command -v bsdtar >/dev/null 2>&1 || { echo "ENV: bsdtar not found" >&2; exit 2; }
if [ -z "$CHECK_ARCHIVE" ]; then
  command -v curl >/dev/null 2>&1 || { echo "ENV: curl not found" >&2; exit 2; }
fi
if [ -x /sbin/sha256sum ]; then SHA=/sbin/sha256sum; elif command -v shasum >/dev/null 2>&1; then SHA="shasum -a 256"
else echo "ENV: no sha256 tool (need shasum or sha256sum)" >&2; exit 2; fi
sha256_of() { $SHA "$1" | awk '{ print $1 }'; }

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ssts-fetch.XXXXXX") || { echo "ENV: mktemp failed" >&2; exit 2; }
trap 'rm -rf "$T"' EXIT

# list_checks TARBALL: the two refusals, before any extraction
list_checks() {
  local tb=$1 e type
  bsdtar -tzf "$tb" > "$T/names" 2> "$T/names.err" || { echo "FETCH REFUSED: archive cannot be listed: $(head -n 1 "$T/names.err")"; return 1; }
  [ -s "$T/names" ] || { echo "FETCH REFUSED: archive is empty"; return 1; }
  while IFS= read -r e; do
    case "$e" in
      "$TOP"/*) ;;
      *) echo "FETCH REFUSED: $e"; return 1 ;;
    esac
    case "$e" in
      *..*|/*) echo "FETCH REFUSED: $e"; return 1 ;;
    esac
  done < "$T/names"
  bsdtar -tvzf "$tb" > "$T/verbose" 2> "$T/verbose.err" || { echo "FETCH REFUSED: archive cannot be listed: $(head -n 1 "$T/verbose.err")"; return 1; }
  while IFS= read -r e; do
    type=$(printf '%s' "$e" | cut -c1)
    case "$type" in
      -|d) ;;
      *) echo "FETCH REFUSED: non-regular $e"; return 1 ;;
    esac
    case "$e" in
      *" -> "*|*" link to "*) echo "FETCH REFUSED: non-regular $e"; return 1 ;;
    esac
  done < "$T/verbose"
  return 0
}

if [ -n "$CHECK_ARCHIVE" ]; then
  [ -f "$CHECK_ARCHIVE" ] || { echo "ENV: no such tarball: $CHECK_ARCHIVE" >&2; exit 2; }
  list_checks "$CHECK_ARCHIVE" && exit 0
  exit 1
fi

DEST=${DEST:-${SUPERFRIENDO_SSTS65816_DIR:-$ROOT/build/third-party/ssts-65816}}
if [ -z "$WRITE_MANIFEST" ] && [ ! -f "$COMMITTED_MANIFEST" ]; then
  echo "ENV: $COMMITTED_MANIFEST is missing; run with --write-manifest PATH first" >&2; exit 2
fi

echo "fetch: $URL"
curl -fsSL --retry 2 -o "$T/set.tgz" "$URL" || { echo "ENV: download failed ($URL)" >&2; exit 2; }
list_checks "$T/set.tgz" || exit 1
mkdir "$T/x" || exit 2
bsdtar -xzf "$T/set.tgz" -C "$T/x" || { echo "FETCH REFUSED: extraction failed"; exit 1; }
rm -f "$T/set.tgz"
R="$T/x/$TOP"
[ -d "$R/v1" ] && [ -f "$R/LICENCE" ] || { echo "FETCH REFUSED: the archive has no v1/ directory or LICENCE"; exit 1; }

[ "$(sha256_of "$R/LICENCE")" = "$LIC_SHA" ] || { echo "FETCH REFUSED: LICENCE sha256 differs from the pin"; exit 1; }
( cd "$R" && $SHA v1/*.json | $SHA | awk '{ print $1 }' ) > "$T/anchor" || exit 2
[ "$(cat "$T/anchor")" = "$ANCHOR" ] || { echo "FETCH REFUSED: aggregate anchor $(cat "$T/anchor") differs from $ANCHOR"; exit 1; }

# per-file table: path bytes sha256 tests, in LC_ALL=C order
: > "$T/table"
for f in "$R"/v1/*.json; do
  n=${f#"$R"/}
  b=$(wc -c < "$f" | tr -d ' ')
  s=$(sha256_of "$f")
  t=$(awk 'END { print NR }' "$f")
  printf '%s\t%s\t%s\t%s\n' "$n" "$b" "$s" "$t" >> "$T/table"
done
sort -t "$(printf '\t')" -k1,1 "$T/table" > "$T/table.sorted"
rows=$(wc -l < "$T/table.sorted" | tr -d ' ')
[ "$rows" = 512 ] || { echo "FETCH REFUSED: $rows files under v1/, expected 512"; exit 1; }
total=$(awk -F'\t' '{ n += $4 } END { print n + 0 }' "$T/table.sorted")
[ "$total" = 5080400 ] || { echo "FETCH REFUSED: $total tests, expected 5080400"; exit 1; }

if [ -n "$WRITE_MANIFEST" ]; then
  mkdir -p "$(dirname "$WRITE_MANIFEST")" || exit 2
  {
    echo "# pin_commit=$PIN"
    echo "# pin_tree=$TREE"
    echo "# licence_sha256=$LIC_SHA"
    echo "# aggregate_anchor=$ANCHOR"
    echo "# source=https://github.com/SingleStepTests/65816"
    echo "# fetched=$(date -u +%Y-%m-%d)"
    printf 'path\tbytes\tsha256\ttests\n'
    cat "$T/table.sorted"
  } > "$WRITE_MANIFEST" || exit 2
  echo "fetch: wrote manifest $WRITE_MANIFEST (512 files, $total tests)"
else
  awk -F'\t' '!/^#/ && $1 ~ /^v1\// { print $1 "\t" $2 "\t" $3 "\t" $4 }' "$COMMITTED_MANIFEST" | sort -t "$(printf '\t')" -k1,1 > "$T/committed"
  if ! cmp -s "$T/committed" "$T/table.sorted"; then
    echo "FETCH REFUSED: the fetched files differ from $COMMITTED_MANIFEST (first difference below)"
    diff "$T/committed" "$T/table.sorted" | head -n 4
    exit 1
  fi
fi

# only now touch the destination: replace an older copy atomically (rename of a sibling temp dir)
mkdir -p "$(dirname "$DEST")" || exit 2
STAGE="$DEST.new.$$"
rm -rf "$STAGE"
mv "$R" "$STAGE" || { echo "ENV: cannot stage the verified tree at $STAGE" >&2; exit 2; }
if [ -e "$DEST" ]; then
  mv "$DEST" "$DEST.old.$$" || { rm -rf "$STAGE"; echo "ENV: cannot move the older copy aside at $DEST" >&2; exit 2; }
fi
mv "$STAGE" "$DEST" || { echo "ENV: cannot move the verified tree to $DEST" >&2; exit 2; }
rm -rf "$DEST.old.$$"
echo "fetch: verified and installed $DEST (512 files, $total tests)"
exit 0
