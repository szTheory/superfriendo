#!/bin/bash
# checks/rights-detectors.sh - every rights and secret detector, and the third-party ledger gate, still fire (D-26, D-27).
# Each case builds a temp repo at run time from one clean base (git init, the live .gitignore, a header-only
# ledger, one commit) so the planted item is the only finding. A negative case passes only when the real
# `check-rights.sh --root` (or `check-ledger.sh --root`) exits 1, prints exactly one finding line and that line
# carries the named token (and tier where stated). Positive cases must print clean. No ROM, save or secret is
# committed anywhere: blobs are synthetic LCG bytes and secret-shaped strings are assembled by concatenation here.
# Output: `DETECTOR NAME ok TOKEN [tier=T]` or `DETECTOR NAME missed got=FINDINGS`; any miss exits 1 with
# `FAIL-REASON: detectors.missed`. `--control` runs only a negative case that plants nothing; it must be
# reported missed and exit 1 with `FAIL-REASON: detectors.missed`.
set -u
LC_ALL=C; export LC_ALL
SELF=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
# shellcheck source=../scripts/lib/ledger.sh
. "$SELF/scripts/lib/ledger.sh"

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: rights-detectors.sh [--control]" >&2; exit 2 ;;
esac

W=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-detectors.XXXXXX") || exit 2
trap 'rm -rf "$W"' EXIT
RIGHTS="$SELF/checks/check-rights.sh"
LEDGERCHK="$SELF/checks/check-ledger.sh"
TAB=$(printf '\t')
MISSED=0 TOTAL=0 R=""

g() { git -C "$R" -c user.name=detectors -c user.email=detectors@invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null "$@"; }
# The clean base repo (git init, the live .gitignore, a header-only ledger, one commit) is built once and
# copied per case: process creation dominates the run time on a loaded machine.
R="$W/base-template"
mkdir -p "$R/fixtures" || exit 2
git -C "$R" init -q || exit 2
cp "$SELF/.gitignore" "$R/.gitignore" || exit 2
awk '/^#/ || NF == 0 { next } { print; exit }' "$SELF/fixtures/LEDGER.tsv" > "$R/fixtures/LEDGER.tsv" || exit 2
g add -A >/dev/null 2>&1
g commit -q -m base >/dev/null 2>&1 || exit 2
new_base() {  # NAME -> R is a copy of the clean base repo
  R="$W/$1"
  cp -R "$W/base-template" "$R" || exit 2
}
rep() { printf '%*s' "$2" '' | tr ' ' "$1"; }   # CHAR COUNT

findings() { grep -v -E '^(NOTE |RIGHTS |LEDGER |FAIL-REASON:)' <<< "$1"; }
nlines() { if [ -z "$1" ]; then echo 0; else printf '%s\n' "$1" | wc -l | tr -d ' '; fi; }

report_ok() { TOTAL=$((TOTAL + 1)); echo "DETECTOR $1 ok${2:+ $2}"; }
report_miss() {  # NAME OUTPUT RC
  TOTAL=$((TOTAL + 1)); MISSED=$((MISSED + 1))
  local f; f=$(findings "$2" | tr '\n' ';')
  echo "DETECTOR $1 missed got=${f:-none} rc=$3"
}
run_tool() { # TOOL(rights|ledger) ARGS... -> OUT, RC
  local tool=$1; shift
  if [ "$tool" = rights ]; then OUT=$(/bin/bash "$RIGHTS" "$@" 2>&1); RC=$?
  else OUT=$(/bin/bash "$LEDGERCHK" "$@" 2>&1); RC=$?; fi
}
expect_neg() {  # NAME TOOL TOKEN [EXTRA-SUBSTRING...] (R is the repo); extra: tier=, d27-failed=, token=
  local name=$1 tool=$2 token=$3 fl n x ok=1 shown; shift 3
  run_tool "$tool" --root "$R" ${HISTFLAG:+$HISTFLAG}
  fl=$(findings "$OUT"); n=$(nlines "$fl")
  [ "$RC" = 1 ] || ok=0
  [ "$n" = 1 ] || ok=0
  printf '%s\n' "$fl" | grep -F -q -e " $token" || ok=0
  printf '%s\n' "$OUT" | grep -F -q -e "FAIL-REASON: $token" || ok=0
  for x in "$@"; do printf '%s\n' "$fl" | grep -F -q -e "$x" || ok=0; done
  case "$token" in rights.suspicious-size) ;; *) if printf '%s\n' "$OUT" | grep -F -q -e 'rights.suspicious-size'; then ok=0; fi ;; esac
  if [ "$ok" = 1 ]; then
    shown=""; for x in "$@"; do case "$x" in tier=*) shown="$x" ;; esac; done
    report_ok "$name" "$token${shown:+ $shown}"
  else report_miss "$name" "$OUT" "$RC"; fi
}
expect_clean() {  # NAME TOOL
  run_tool "$2" --root "$R"
  if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -q -E '^(RIGHTS|LEDGER) clean'; then report_ok "$1"; else report_miss "$1" "$OUT" "$RC"; fi
}

# ---- synthetic ROM-shaped blobs (never committed to the project; built in temp dirs)
make_rom() {  # OUT SIZE SEED CHECKSUM-OFFSET MODE(pair|confirmed)
  local out=$1 sum s comp
  lcg_blob "$2" "$3" "$out"
  put_u16le "$out" $(( $4 - 2 )) 0; put_u16le "$out" "$4" 0
  sum=$(byte_sum "$out")
  s=$(( (sum + 510) % 65536 ))                    # every byte outside the 4 header bytes, plus 0x1FE
  [ "$5" = pair ] && s=$(( (s + 1) % 65536 ))     # one off, so only the complement pair holds
  comp=$(( s ^ 65535 ))
  put_u16le "$out" $(( $4 - 2 )) "$comp"; put_u16le "$out" "$4" "$s"
}
rsum() { tail -c +$(( $2 + 1 )) "$1" | head -c "$3" | od -An -v -tu1 | awk '{ for (i = 1; i <= NF; i++) s += $i } END { print s % 65536 }'; }

# ---- secret-shaped strings, assembled at run time
mk_secret() {
  case "$1" in
    pem) printf '%s%s\n' '-----BEGIN RSA PRIV' 'ATE KEY-----' ;;
    aws) printf '%s%s%s\n' 'AKI' 'A' "$(rep Q 16)" ;;
    ghclassic) printf '%s%s%s\n' 'gh' 'p_' "$(rep a 36)" ;;
    ghfine) printf '%s%s%s\n' 'github_' 'pat_' "$(rep a 60)" ;;
    slack) printf '%s%s%s\n' 'xo' 'xb-' "$(rep a 12)" ;;
    anthropic) printf '%s%s%s\n' 'sk-' 'ant-' "$(rep a 32)" ;;
    google) printf '%s%s%s\n' 'AI' 'za' "$(rep a 35)" ;;
    assign) printf '%s%s"%s"\n' 'pass' 'word = ' "$(rep k 12)" ;;
  esac
}

ledger_row() {  # ID PATH FILE-REAL ORIGIN STORAGE SOURCE SOURCE_REV LICENSE REDIST APPROVAL
  local sha bytes
  sha=$(ledger_sha256 "$3"); bytes=$(( $(wc -c < "$3") ))
  printf '%s\t%s\t%s\t%s\tfixture\t%s\t%s\t%s\t%s\t-\t-\t%s\t%s\t%s\t-\t-\n' "$1" "$2" "$bytes" "$sha" "$4" "$5" "$6" "$7" "$8" "$9" "${10}" >> "$R/fixtures/LEDGER.tsv"
}

if [ "$CONTROL" = 1 ]; then
  new_base control-nothing
  expect_neg control-nothing rights rights.rom-header
  [ "$MISSED" -gt 0 ] && { echo "FAIL-REASON: detectors.missed the planted-nothing control was reported missed, as required"; exit 1; }
  echo "control: the planted-nothing case was not reported missed"
  exit 0
fi

# ================= ROM-shaped blobs: one rights.rom-header line each, never rights.suspicious-size
new_base lorom
make_rom "$R/x.bin" 32768 11 32734 pair
expect_neg lorom rights rights.rom-header tier=pair offset=0x7FC0
# the pair-only blob doubles as the negative control for the confirmed tier
if printf '%s\n' "$OUT" | grep -F -q 'tier=confirmed'; then report_miss lorom-not-confirmed "$OUT" "$RC"; else report_ok lorom-not-confirmed "(byte sum off by one is not reported as confirmed)"; fi

new_base lorom-confirmed
make_rom "$R/x.bin" 32768 12 32734 confirmed
expect_neg lorom-confirmed rights rights.rom-header tier=confirmed

new_base copier
make_rom "$W/copier.blob" 32768 13 32734 confirmed
{ head -c 512 /dev/zero; cat "$W/copier.blob"; } > "$R/x.bin"
expect_neg copier rights rights.rom-header tier=confirmed

new_base hirom
make_rom "$R/x.bin" 131072 14 65502 confirmed
expect_neg hirom rights rights.rom-header tier=confirmed offset=0xFFC0

new_base renamed
make_rom "$R/notes.dat" 131072 14 65502 confirmed
expect_neg renamed rights rights.rom-header

# a 48 KiB image: 32 KiB plus 16 KiB, so the SNESdev rule mirrors the last 16 KiB once more (cited in docs/rights-guard.md)
new_base lorom-mirror
lcg_blob 49152 15 "$R/x.bin"
put_u16le "$R/x.bin" 32732 0; put_u16le "$R/x.bin" 32734 0
SA=$(rsum "$R/x.bin" 0 32768); SB=$(rsum "$R/x.bin" 32768 16384)
S=$(( (SA + 2 * SB + 510) % 65536 ))
put_u16le "$R/x.bin" 32732 $(( S ^ 65535 )); put_u16le "$R/x.bin" 32734 "$S"
expect_neg lorom-mirror rights rights.rom-header tier=confirmed

# ================= name, magic, size, embedded bytes
new_base empty-sfc
: > "$R/game.sfc"
g add -f game.sfc
expect_neg empty-sfc rights rights.denylisted-name

new_base zip
printf 'PK\003\004zipzipzipzip' > "$R/a.bin"
expect_neg zip rights rights.archive

new_base size-2k
lcg_blob 2048 21 "$R/s.dat"
expect_neg size-2k rights rights.suspicious-size

new_base hex-array
awk 'BEGIN { print "static const unsigned char blob[] = {"; for (i = 0; i < 2560; i++) { printf "0x%02x,", i % 256; if (i % 16 == 15) printf "\n" } print "};" }' > "$R/blob.c"
expect_neg hex-array rights rights.embedded-bytes

# ================= secrets, one case per pattern
for pn in pem aws ghclassic ghfine slack anthropic google assign; do
  new_base "secret-$pn"
  mk_secret "$pn" > "$R/note.txt"
  expect_neg "secret-$pn" rights rights.secret "pattern=$pn"
done

# ================= history
new_base history
mk_secret ghclassic > "$R/leak.txt"
g add leak.txt
g commit -q -m leak >/dev/null 2>&1
g rm -q leak.txt
g commit -q -m remove >/dev/null 2>&1
run_tool rights --root "$R"
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -q '^RIGHTS clean'; then
  HISTFLAG=--history expect_neg history rights rights.history token=rights.secret
else
  report_miss history "$OUT" "$RC"
fi

# The exact historical disposition above must not cover a new blob at the same path.
# Build a synthetic assignment in a fresh repo, commit it, then remove it so only history sees it.
new_base history-same-path-secret
mkdir -p "$R/checks" || exit 2
mk_secret assign > "$R/checks/s0-profile.sh"
g add checks/s0-profile.sh
g commit -q -m planted-unrelated-secret >/dev/null 2>&1 || exit 2
g rm -q checks/s0-profile.sh
g commit -q -m remove-planted-secret >/dev/null 2>&1 || exit 2
HISTFLAG=--history expect_neg history-same-path-secret rights rights.history token=rights.secret pattern=assign

# ================= ledger cases (the real check-ledger on the same clean base)
new_base tiny
printf 'ab\000cdefghijklmno' > "$R/t.dat"
run_tool ledger --root "$R"; L_OUT=$OUT; L_RC=$RC
run_tool rights --root "$R"
if [ "$L_RC" = 1 ] && [ "$(nlines "$(findings "$L_OUT")")" = 1 ] && printf '%s\n' "$L_OUT" | grep -F -q 'ledger.unlisted' \
   && [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -q '^RIGHTS clean'; then
  report_ok tiny ledger.unlisted
else report_miss tiny "$L_OUT $OUT" "$L_RC/$RC"; fi

tp_setup() {  # NAME [KIND]: a committed text file fixtures/tp.txt, the license copy and a decision file (KIND: approved|declined|shabad)
  local kind=${2:-approved} dsha
  new_base "$1"
  printf 'third-party stand-in text\n' > "$R/fixtures/tp.txt"
  mkdir -p "$R/fixtures/licenses" "$R/docs/decisions"
  printf 'license text copy\n' > "$R/fixtures/licenses/MIT.txt"
  dsha=$(ledger_sha256 "$R/fixtures/tp.txt")
  [ "$kind" != shabad ] || dsha=$(rep b 64)
  {
    printf 'gate=G3\n'
    if [ "$kind" = declined ]; then printf 'decision=declined\n'; else printf 'decision=approved\n'; fi
    printf 'date=2026-11-10\nowner_reply=approve\n\n'
    printf 'fixture=tp1 source_rev=%s sha256=%s\n' "$(rep a 40)" "$dsha"
  } > "$R/docs/decisions/ok.md"
  g add -A >/dev/null 2>&1
  g commit -q -m files >/dev/null 2>&1
}
SHA40=$(rep a 40)

# D-23: a third-party row passes only with every D-27 condition AND an approved decision file whose fixture line
# binds the same id, source_rev and sha256 (docs/decisions/phase2-deviations.md DEV2-01).
tp_setup tp-pending
ledger_row tp1 fixtures/tp.txt "$R/fixtures/tp.txt" third-party committed https://example.invalid/x "$SHA40" MIT permitted pending
expect_neg tp-pending ledger ledger.third-party-unapproved 'd27-failed=approval '

tp_setup tp-hash-only
ledger_row tp1 fixtures/tp.txt "$R/fixtures/tp.txt" third-party committed https://example.invalid/x - unselected unknown pending
expect_neg tp-hash-only ledger ledger.third-party-unapproved 'd27-failed=approval,redistribution,license,source_rev ' 'hash is not permission'

tp_setup tp-approved
ledger_row tp1 fixtures/tp.txt "$R/fixtures/tp.txt" third-party committed https://example.invalid/x "$SHA40" MIT permitted owner:docs/decisions/ok.md
expect_clean tp-approved ledger

tp_setup tp-no-license-copy
ledger_row tp1 fixtures/tp.txt "$R/fixtures/tp.txt" third-party committed https://example.invalid/x "$SHA40" Apache-2.0 permitted owner:docs/decisions/ok.md
expect_neg tp-no-license-copy ledger ledger.third-party-unapproved 'd27-failed=license '

tp_setup tp-decision-missing
ledger_row tp1 fixtures/tp.txt "$R/fixtures/tp.txt" third-party committed https://example.invalid/x "$SHA40" MIT permitted owner:docs/decisions/absent.md
expect_neg tp-decision-missing ledger ledger.third-party-unapproved 'd27-failed=approval ' 'binding=decision-missing '

tp_setup tp-decision-declined declined
ledger_row tp1 fixtures/tp.txt "$R/fixtures/tp.txt" third-party committed https://example.invalid/x "$SHA40" MIT permitted owner:docs/decisions/ok.md
expect_neg tp-decision-declined ledger ledger.third-party-unapproved 'd27-failed=approval ' 'binding=decision-not-approved '

tp_setup tp-decision-sha-mismatch shabad
ledger_row tp1 fixtures/tp.txt "$R/fixtures/tp.txt" third-party committed https://example.invalid/x "$SHA40" MIT permitted owner:docs/decisions/ok.md
expect_neg tp-decision-sha-mismatch ledger ledger.third-party-unapproved 'd27-failed=approval ' 'binding=sha-mismatch '

# ================= ledger shape cases: duplicates rejected, identical hashes allowed and reported, order irrelevant
dup_setup() {
  new_base "$1"
  printf 'same bytes\n' > "$R/fixtures/a.txt"
  printf 'same bytes\n' > "$R/fixtures/b.txt"
}
dup_setup dup-id
ledger_row one fixtures/a.txt "$R/fixtures/a.txt" original committed in-repo - unselected repo-internal n-a-original
ledger_row one fixtures/b.txt "$R/fixtures/b.txt" original committed in-repo - unselected repo-internal n-a-original
expect_neg dup-id ledger ledger.duplicate 'id one'

dup_setup dup-path
ledger_row one fixtures/a.txt "$R/fixtures/a.txt" original committed in-repo - unselected repo-internal n-a-original
ledger_row two fixtures/a.txt "$R/fixtures/a.txt" original committed in-repo - unselected repo-internal n-a-original
ledger_row three fixtures/b.txt "$R/fixtures/b.txt" original committed in-repo - unselected repo-internal n-a-original
expect_neg dup-path ledger ledger.duplicate 'path fixtures/a.txt'

dup_setup same-hash
ledger_row two fixtures/b.txt "$R/fixtures/b.txt" original committed in-repo - unselected repo-internal n-a-original
ledger_row one fixtures/a.txt "$R/fixtures/a.txt" original committed in-repo - unselected repo-internal n-a-original
run_tool ledger --root "$R"
if [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -q -E '^NOTE ledger.same-hash .* sha256=' && printf '%s\n' "$OUT" | grep -q '^LEDGER clean'; then
  report_ok same-hash "(identical hashes on two paths: allowed and reported; rows in reverse order)"
else report_miss same-hash "$OUT" "$RC"; fi

# ================= positive cases
new_base clean
printf 'plain text\n' > "$R/readme.txt"
expect_clean clean rights

new_base ledgered-generated
mkdir -p "$R/scripts"
printf '#!/bin/bash\nhead -c 64 /dev/zero > "$1"\n' > "$R/scripts/gen.sh"
printf 'sixty-four zero bytes\n' > "$R/fixtures/gen.spec"
head -c 64 /dev/zero > "$W/gen.out"
printf 'g1\tgenerated:g1.bin\t64\t%s\tfixture\toriginal\tgenerated-build-only\tfixtures/gen.spec\t-\tscripts/gen.sh\ttool.bash\tunselected\trepo-internal\tn-a-original\t%s\t%s\n' \
  "$(ledger_sha256 "$W/gen.out")" "$(ledger_sha256 "$R/fixtures/gen.spec")" "$(ledger_sha256 "$R/scripts/gen.sh")" >> "$R/fixtures/LEDGER.tsv"
ledger_row s1 fixtures/gen.spec "$R/fixtures/gen.spec" original committed in-repo - unselected repo-internal n-a-original
run_tool ledger --root "$R"; L_OUT=$OUT; L_RC=$RC
run_tool rights --root "$R"
if [ "$L_RC" = 0 ] && [ "$RC" = 0 ] && printf '%s\n' "$OUT" | grep -q '^RIGHTS clean'; then report_ok ledgered-generated
else report_miss ledgered-generated "$L_OUT $OUT" "$L_RC/$RC"; fi

new_base bare-prefixes
{
  printf '%s%s`\n' 'gh' 'p_'
  printf '%s%s`\n' 'github_' 'pat_'
  printf '%s%s`\n' 'sk-' 'ant-'
  printf '%s%s`\n' 'AKI' 'A'
  printf '%s%s`\n' 'xo' 'xb-'
  printf '%s%s`\n' 'AI' 'za'
} > "$R/prefixes.md"
expect_clean bare-prefixes rights

echo "DETECTORS cases=$TOTAL missed=$MISSED"
if [ "$MISSED" -gt 0 ]; then echo "FAIL-REASON: detectors.missed $MISSED case(s)"; exit 1; fi
exit 0
