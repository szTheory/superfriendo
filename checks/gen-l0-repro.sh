#!/bin/bash
# checks/gen-l0-repro.sh - the generated diag-l0 content is byte-reproducible (D-17, FIX-02).
# Generates the content twice with scripts/gen-l0.sh, requires byte equality, size 32 and the
# first 8 bytes equal to the registry content_magic, then leaves the content at
# CHECK_OUT/fixtures/diag-l0.bin for the later rows, but only after its sha256 equals the diag-l0
# row of fixtures/LEDGER.tsv (gen-l0.ledger-mismatch otherwise; D-25). `--control` flips one byte of the second
# build in a temp dir and must fail with gen-l0.nonrepro. Failures print `FAIL-REASON: TOKEN`.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: gen-l0-repro.sh [--control]" >&2; exit 2 ;;
esac

# shellcheck source=../scripts/lib/ledger.sh
. "$ROOT/scripts/lib/ledger.sh"
LEDGER="$ROOT/fixtures/LEDGER.tsv"

MAGIC=$(awk -F'\t' '$1 == "content_magic" { print $3 }' docs/identifiers.tsv)
[ -n "$MAGIC" ] || { echo "ENV: content_magic missing from docs/identifiers.tsv" >&2; exit 2; }

if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-genl0.XXXXXX") || exit 2
  trap 'rm -rf "$D"' EXIT
else
  mkdir -p "$CHECK_OUT/fixtures" || exit 2
  D="$CHECK_OUT/fixtures"
fi

/bin/bash scripts/gen-l0.sh "$D/a.tmp" 2> "$D/gen.log" || { echo "ENV: scripts/gen-l0.sh failed" >&2; exit 2; }
/bin/bash scripts/gen-l0.sh "$D/b.tmp" 2>> "$D/gen.log" || { echo "ENV: scripts/gen-l0.sh failed" >&2; exit 2; }
if [ "$CONTROL" = 1 ]; then
  printf '\377' | dd of="$D/b.tmp" bs=1 seek=31 conv=notrunc 2>/dev/null   # one flipped byte
fi

if ! cmp -s "$D/a.tmp" "$D/b.tmp"; then
  echo "FAIL-REASON: gen-l0.nonrepro two generator runs differ"
  exit 1
fi
SIZE=$(wc -c < "$D/a.tmp" | tr -d ' ')
if [ "$SIZE" != 32 ]; then
  echo "FAIL-REASON: gen-l0.nonrepro size $SIZE, expected 32"
  exit 1
fi
HEAD8=$(od -An -tx1 -N8 "$D/a.tmp" | tr -d ' \n')
if [ "$HEAD8" != "$MAGIC" ]; then
  echo "FAIL-REASON: gen-l0.nonrepro magic $HEAD8, registry says $MAGIC"
  exit 1
fi
# D-25: content is loaded only by ledger id; it is materialized only after its hash equals the row.
ROW_SHA=$(ledger_field diag-l0 sha256)
GOT_SHA=$(ledger_sha256 "$D/a.tmp")
if [ -z "$ROW_SHA" ] || [ "$GOT_SHA" != "$ROW_SHA" ]; then
  echo "FAIL-REASON: gen-l0.ledger-mismatch generated sha256 $GOT_SHA, fixtures/LEDGER.tsv diag-l0 row says ${ROW_SHA:-nothing}"
  exit 1
fi
mv "$D/a.tmp" "$D/diag-l0.bin" || exit 2
rm -f "$D/b.tmp"
echo "gen-l0-repro: two generator runs identical, 32 bytes, magic $MAGIC, sha256 equals the diag-l0 ledger row; wrote $D/diag-l0.bin"
