#!/bin/bash
# checks/check-ledger.sh - the fixture ledger is complete, truthful and enforced both ways (D-25, D-27).
# Usage: check-ledger.sh [--root DIR] [--ledger PATH] [--control]
#   --root DIR     repository to check (default: this repository); must be a git work tree
#   --ledger PATH  ledger file (default ROOT/fixtures/LEDGER.tsv)
#   --control      builds a minimal temp Git repo containing the good recording and its one ledger
#                  row, flips one byte and requires ledger.hash as the only finding; then, with
#                  the project licence files added, flips one LICENSE byte and, separately, sets
#                  the row's licence to unselected, each requiring ledger.licence as the only finding
# Checks: header and 16 columns; enum values; duplicate id or path (an identical sha256 on two paths
# is allowed and reported as a NOTE line); committed rows exist in the enforcement set and match bytes
# and sha256; generated-build-only rows are built twice into a temp dir, must be identical, equal the
# row's sha256 and bytes, and the recorded source and generator hashes must match the current files.
# Row-aware generators may consume GSD_LEDGER_FIXTURE_ID and GSD_LEDGER_FIXTURE_PATH to select one
# exact output from a multi-image build; existing one-file generators may ignore both values;
# generators that opt in must reject unknown id/path pairs.
# every binary in `git ls-files -z -c -o --exclude-standard` and every file under fixtures/ (except the
# ledger) needs a row; a third-party row passes only if every D-27 condition holds AND the approval file it names
# carries the owner's machine lines (gate=, decision=approved, date=YYYY-MM-DD, owner_reply=) and a binding line
# `fixture=<row id> source_rev=<row source_rev> sha256=<row sha256>` (D-23; phase2-deviations.md DEV2-01): a
# matching hash is never permission by itself. Ignored files are never read: a row may only point at a file in
# the enforcement set.
# Output: one finding line per problem `PATH TOKEN DETAIL` sorted under LC_ALL=C, NOTE lines, a LEDGER
# summary line, then `FAIL-REASON: TOKEN` (the first finding's token) and exit 1.
# Exit 0 clean, 1 findings, 2 environment (a git failure never reads as clean or failed).
# Project licence (owner decision G10, 2026-12-03, docs/decisions/G10-licence.md): when ROOT is this repository
# (or has a LICENSE file) LICENSE must be the verbatim Apache-2.0 text (pinned sha256), NOTICE must exist, and every
# original ledger row must say license=Apache-2.0 (the old `unselected` literal is refused). Third-party rows keep
# their own licence rule. The Apache-2.0 choice is provisional until the owner or counsel checks it before any public step.
# Tokens: ledger.schema ledger.duplicate ledger.hash ledger.nonrepro ledger.source-changed ledger.licence
# ledger.unlisted ledger.third-party-unapproved (detail `d27-failed=LIST binding=decision-missing|
# decision-not-approved|fixture-unbound|sha-mismatch|rev-mismatch|ok`)
set -u
LC_ALL=C; export LC_ALL
SELF=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
# shellcheck source=../scripts/lib/ledger.sh
. "$SELF/scripts/lib/ledger.sh"

ROOT=$SELF LEDGER_ARG="" CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --root) [ $# -ge 2 ] || exit 2; ROOT=$(cd "$2" 2>/dev/null && pwd -P) || { echo "ledger: no such directory: $2" >&2; exit 2; }; shift 2 ;;
    --ledger) [ $# -ge 2 ] || exit 2; LEDGER_ARG=$2; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: check-ledger.sh [--root DIR] [--ledger PATH] [--control]" >&2; exit 2 ;;
  esac
done

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-ledger.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

if [ "$CONTROL" = 1 ]; then
  LEDGER=${LEDGER_ARG:-$SELF/fixtures/LEDGER.tsv}
  git -C "$SELF" rev-parse --git-dir >/dev/null 2>&1 || { echo "ledger: $SELF is not a git work tree" >&2; exit 2; }
  C="$T/copy"
  mkdir -p "$C/fixtures/l0" || exit 2
  cp -p "$SELF/fixtures/l0/good.xkqr" "$C/fixtures/l0/good.xkqr" || exit 2
  chmod u+w "$C/fixtures/l0/good.xkqr" || exit 2
  awk -F'\t' '/^#/ || NF == 0 { next }
    $1 == "id" && $2 == "path" { print; next }
    $2 == "fixtures/l0/good.xkqr" { print; found = 1 }
    END { if (!found) exit 1 }' "$LEDGER" > "$C/fixtures/LEDGER.tsv" || exit 2
  git -C "$C" init -q && git -C "$C" add -A >/dev/null 2>&1 || exit 2
  # flip the first byte of the copied good recording (same size, different content)
  first=$(head -c 1 "$C/fixtures/l0/good.xkqr")
  if [ "$first" = Z ]; then repl='Y'; else repl='Z'; fi
  printf '%s' "$repl" | dd of="$C/fixtures/l0/good.xkqr" bs=1 seek=0 conv=notrunc 2>/dev/null
  /bin/bash "$SELF/checks/check-ledger.sh" --root "$C" > "$T/ctl.out" 2>&1
  rc=$?
  grep -v '^FAIL-REASON:' "$T/ctl.out"
  nf=$(grep -c -v -E '^(NOTE |LEDGER |FAIL-REASON:)' "$T/ctl.out")
  if [ "$rc" = 1 ] && [ "$nf" = 1 ] && grep -q '^FAIL-REASON: ledger.hash' "$T/ctl.out"; then :; else
    echo "FAIL-REASON: ledger.control-misfire expected exactly one ledger.hash finding, rc=$rc findings=$nf"
    exit 1
  fi
  # licence controls (G10): the clean copy passes, then each defect alone is the only finding
  L="$T/lic"; mkdir -p "$L/fixtures/l0" || exit 2
  cp -p "$SELF/fixtures/l0/good.xkqr" "$L/fixtures/l0/good.xkqr" || exit 2
  cp -p "$SELF/LICENSE" "$SELF/NOTICE" "$L/" 2>/dev/null || { echo "FAIL-REASON: ledger.control-misfire LICENSE or NOTICE is missing from the repository"; exit 1; }
  chmod u+w "$L/LICENSE" "$L/NOTICE" "$L/fixtures/l0/good.xkqr" || exit 2
  cp "$C/fixtures/LEDGER.tsv" "$L/fixtures/LEDGER.tsv" || exit 2
  git -C "$L" init -q && git -C "$L" add -A >/dev/null 2>&1 || exit 2
  /bin/bash "$SELF/checks/check-ledger.sh" --root "$L" > "$T/lic0.out" 2>&1; rc0=$?
  if [ "$rc0" != 0 ]; then grep -v '^FAIL-REASON:' "$T/lic0.out"; echo "FAIL-REASON: ledger.control-misfire the clean licence copy did not pass (rc=$rc0)"; exit 1; fi
  printf 'x' | dd of="$L/LICENSE" bs=1 seek=0 conv=notrunc 2>/dev/null
  git -C "$L" add -A >/dev/null 2>&1
  /bin/bash "$SELF/checks/check-ledger.sh" --root "$L" > "$T/lic1.out" 2>&1; rc1=$?
  grep -v '^FAIL-REASON:' "$T/lic1.out"
  nf1=$(grep -c -v -E '^(NOTE |LEDGER |FAIL-REASON:)' "$T/lic1.out")
  if [ "$rc1" = 1 ] && [ "$nf1" = 1 ] && grep -q '^FAIL-REASON: ledger.licence' "$T/lic1.out"; then :; else
    echo "FAIL-REASON: ledger.control-misfire expected exactly one ledger.licence finding for a changed LICENSE, rc=$rc1 findings=$nf1"
    exit 1
  fi
  cp -p "$SELF/LICENSE" "$L/LICENSE" || exit 2
  chmod u+w "$L/LICENSE" || exit 2
  sed 's/\tApache-2.0\trepo-internal\t/\tunselected\trepo-internal\t/' "$C/fixtures/LEDGER.tsv" > "$L/fixtures/LEDGER.tsv" || exit 2
  git -C "$L" add -A >/dev/null 2>&1
  /bin/bash "$SELF/checks/check-ledger.sh" --root "$L" > "$T/lic2.out" 2>&1; rc2=$?
  grep -v '^FAIL-REASON:' "$T/lic2.out"
  nf2=$(grep -c -v -E '^(NOTE |LEDGER |FAIL-REASON:)' "$T/lic2.out")
  if [ "$rc2" = 1 ] && [ "$nf2" = 1 ] && grep -q '^FAIL-REASON: ledger.licence' "$T/lic2.out"; then
    echo "FAIL-REASON: ledger.hash control caught a flipped byte, a changed LICENSE and an unselected original row, one finding each"
    exit 1
  fi
  echo "FAIL-REASON: ledger.control-misfire expected exactly one ledger.licence finding for an unselected original row, rc=$rc2 findings=$nf2"
  exit 1
fi

git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1 || { echo "ledger: $ROOT is not a git work tree" >&2; exit 2; }
LEDGER=${LEDGER_ARG:-$ROOT/fixtures/LEDGER.tsv}
F="$T/findings"; : > "$F"
add() {  # PATH TOKEN DETAIL
  printf '%s\t%s\t%s\n' "$1" "$2" "$3" >> "$F"
}
NOTES="$T/notes"; : > "$NOTES"

git -C "$ROOT" ls-files -z -c -o --exclude-standard > "$T/set.z" || { echo "ledger: git ls-files failed in $ROOT" >&2; exit 2; }
tr '\0' '\n' < "$T/set.z" > "$T/set"

safe_rel() {  # a repo-relative path with no absolute prefix, no .. segment, no empty segment
  case "$1" in
    ""|/*|../*|*/../*|*/..|..|*//*) return 1 ;;
  esac
  return 0
}
is_hex() {  # VALUE LENGTH
  case "$1" in *[!0-9a-f]*|"") return 1 ;; esac
  [ "${#1}" -eq "$2" ]
}

if [ ! -f "$LEDGER" ]; then
  add "fixtures/LEDGER.tsv" ledger.schema "ledger file is missing"
  HAVE_LEDGER=0
else
  HAVE_LEDGER=1
fi

ROWS="$T/rows"; : > "$ROWS"
if [ "$HAVE_LEDGER" = 1 ]; then
  HEADER=$(printf '%s' "$LEDGER_HEADER_COLUMNS" | tr ' ' '\t')
  FIRST=$(awk '/^#/ || NF == 0 { next } { print; exit }' "$LEDGER")
  if [ "$FIRST" != "$HEADER" ]; then
    add "fixtures/LEDGER.tsv" ledger.schema "header row is not the 16 expected columns"
  else
    awk -F'\t' '/^#/ || NF == 0 { next } $1 == "id" && $2 == "path" { next } NF != 16 { print FNR }' "$LEDGER" > "$T/badlines"
    while read -r ln; do add "fixtures/LEDGER.tsv" ledger.schema "line $ln does not have 16 columns"; done < "$T/badlines"
    awk -F'\t' -v OFS='\037' '/^#/ || NF == 0 { next } $1 == "id" && $2 == "path" { next } NF == 16 { print $1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13,$14,$15,$16 }' "$LEDGER" > "$ROWS"
  fi
fi

# duplicates and same-hash notes
awk -F'\037' '
  { if ($1 in id) print $2 "\tledger.duplicate\tid " $1 " appears twice"; id[$1] = 1
    if ($2 in path) print $2 "\tledger.duplicate\tpath " $2 " appears twice"; path[$2] = 1
    if ($4 in sha && sha[$4] != $2) print "NOTE ledger.same-hash " sha[$4] " " $2 " sha256=" $4 > "/dev/stderr"
    if (!($4 in sha)) sha[$4] = $2 }' "$ROWS" 2> "$NOTES" >> "$F"

LEDGER_PATHS="$T/ledger-paths"
awk -F'\037' '{ print $2 }' "$ROWS" > "$LEDGER_PATHS"
NROWS=$(wc -l < "$ROWS" | tr -d ' ')

in_set() { grep -F -x -q -e "$1" "$T/set"; }

while IFS=$'\037' read -r id path bytes sha kind origin storage source source_rev build_cmd toolchain license redist approval ssha bsha; do
  [ -n "$id" ] || continue
  P=$path
  [ -n "$P" ] || P="(row $id)"
  case "$kind" in fixture|asset|embedded-bytes) ;; *) add "$P" ledger.schema "kind '$kind' is not fixture|asset|embedded-bytes" ;; esac
  case "$origin" in original|third-party) ;; *) add "$P" ledger.schema "origin '$origin' is not original|third-party" ;; esac
  case "$storage" in generated-build-only|committed|fetched-pinned) ;; *) add "$P" ledger.schema "storage '$storage' is not generated-build-only|committed|fetched-pinned" ;; esac
  case "$redist" in repo-internal|permitted|denied|unknown) ;; *) add "$P" ledger.schema "redistribution '$redist' is not repo-internal|permitted|denied|unknown" ;; esac
  case "$approval" in n-a-original|pending|owner:?*) ;; *) add "$P" ledger.schema "approval '$approval' is not n-a-original|owner:FILE|pending" ;; esac
  case "$id" in ""|*[!A-Za-z0-9._-]*) add "$P" ledger.schema "id '$id' has characters outside A-Za-z0-9._-" ;; esac
  case "$bytes" in ""|*[!0-9]*) add "$P" ledger.schema "bytes '$bytes' is not a decimal count" ;; esac
  is_hex "$sha" 64 || add "$P" ledger.schema "sha256 is not 64 lowercase hex digits"
  for fld in source toolchain license; do
    eval "v=\$$fld"
    [ -n "$v" ] || add "$P" ledger.schema "$fld is empty (use - for none)"
  done
  case "$source_rev" in -) ;; *) is_hex "$source_rev" 40 || add "$P" ledger.schema "source_rev is neither - nor 40 hex digits" ;; esac

  case "$storage" in
    generated-build-only)
      NAME=${path#generated:}
      case "$path" in
        generated:?*) case "$NAME" in *[!A-Za-z0-9._-]*) add "$P" ledger.schema "generated path name has characters outside A-Za-z0-9._-" ;; esac ;;
        *) add "$P" ledger.schema "generated-build-only path must be generated:NAME" ;;
      esac
      okcmd=1
      case "$build_cmd" in
        scripts/*.sh|checks/*.sh) safe_rel "$build_cmd" || okcmd=0 ; case "$build_cmd" in *[!A-Za-z0-9._/-]*) okcmd=0 ;; esac ;;
        *) okcmd=0 ;;
      esac
      if [ "$okcmd" = 0 ] || [ ! -f "$ROOT/$build_cmd" ] || [ -L "$ROOT/$build_cmd" ]; then
        add "$P" ledger.schema "build_cmd must be an existing repo script path under scripts/ or checks/"
        continue
      fi
      oksrc=1
      safe_rel "$source" || oksrc=0
      if [ "$oksrc" = 0 ] || [ ! -f "$ROOT/$source" ] || [ -L "$ROOT/$source" ]; then
        add "$P" ledger.schema "source must be an existing repo file for a generated row"
        continue
      fi
      # D-25/D-17: the generator and its source are read only when they are in the enforcement set
      if ! in_set "$build_cmd" || ! in_set "$source"; then
        add "$P" ledger.source-changed "build_cmd or source is not in the enforcement set (ignored or untracked-ignored)"
        continue
      fi
      cur_s=$(ledger_sha256 "$ROOT/$source"); cur_b=$(ledger_sha256 "$ROOT/$build_cmd")
      [ "$ssha" = "$cur_s" ] || add "$P" ledger.source-changed "source $source differs from source_sha256"
      [ "$bsha" = "$cur_b" ] || add "$P" ledger.source-changed "build_cmd $build_cmd differs from build_cmd_sha256"
      G="$T/gen-$id"; mkdir -p "$G" || exit 2
      okgen=1
      ( cd "$ROOT" && GSD_LEDGER_FIXTURE_ID="$id" GSD_LEDGER_FIXTURE_PATH="$path" /bin/bash "$build_cmd" "$G/a.out" ) > /dev/null 2>&1 || okgen=0
      ( cd "$ROOT" && GSD_LEDGER_FIXTURE_ID="$id" GSD_LEDGER_FIXTURE_PATH="$path" /bin/bash "$build_cmd" "$G/b.out" ) > /dev/null 2>&1 || okgen=0
      if [ "$okgen" = 0 ] || [ ! -f "$G/a.out" ] || [ ! -f "$G/b.out" ]; then
        add "$P" ledger.nonrepro "generator $build_cmd failed or wrote nothing"
      elif ! cmp -s "$G/a.out" "$G/b.out"; then
        add "$P" ledger.nonrepro "two builds by $build_cmd differ"
      else
        gs=$(ledger_sha256 "$G/a.out"); gb=$(( $(wc -c < "$G/a.out") ))
        [ "$gs" = "$sha" ] || add "$P" ledger.hash "generated output sha256 differs from the row"
        case "$bytes" in ""|*[!0-9]*) ;; *) [ "$gb" -eq "$bytes" ] || add "$P" ledger.hash "generated output is $gb bytes, row says $bytes" ;; esac
      fi
      ;;
    committed|fetched-pinned)
      if ! safe_rel "$path"; then
        add "$P" ledger.schema "path must be repo-relative with no .. segment"
      elif ! in_set "$path"; then
        add "$P" ledger.hash "file is not in the enforcement set (absent or git-ignored; ignored files are never read)"
      elif [ ! -f "$ROOT/$path" ] || [ -L "$ROOT/$path" ]; then
        add "$P" ledger.hash "file is missing or is a symlink"
      else
        fb=$(( $(wc -c < "$ROOT/$path") )); fs=$(ledger_sha256 "$ROOT/$path")
        case "$bytes" in ""|*[!0-9]*) ;; *) [ "$fb" -eq "$bytes" ] || add "$P" ledger.hash "file is $fb bytes, row says $bytes" ;; esac
        [ "$fs" = "$sha" ] || add "$P" ledger.hash "file sha256 differs from the row"
      fi
      ;;
  esac

  if [ "$origin" = third-party ]; then
    # D-27: evaluate every condition first and print which ones fail; D-23 then adds the per-row binding below.
    failed=""
    af=${approval#owner:}
    if [ "${approval#owner:}" != "$approval" ] && [ -n "$af" ] && safe_rel "$af" && in_set "$af"; then :; else failed="$failed,approval"; fi
    [ "$redist" = permitted ] || failed="$failed,redistribution"
    spdx_ok=1
    case "$license" in unselected|unknown|none|NOASSERTION|-|"") spdx_ok=0 ;; *[!A-Za-z0-9.+-]*) spdx_ok=0 ;; esac
    if [ "$spdx_ok" = 1 ] && in_set "fixtures/licenses/$license.txt"; then :; else failed="$failed,license"; fi
    is_hex "$source_rev" 40 || failed="$failed,source_rev"
    hash_ok=0
    if safe_rel "$path" && in_set "$path" && [ -f "$ROOT/$path" ] && [ ! -L "$ROOT/$path" ]; then
      [ "$(ledger_sha256 "$ROOT/$path")" = "$sha" ] && hash_ok=1
    fi
    [ "$hash_ok" = 1 ] || failed="$failed,sha256"
    failed=${failed#,}
    # D-23: the approval file must carry the owner's machine lines and a binding to this row's id, source_rev and sha256.
    binding=decision-missing
    if [ "${approval#owner:}" != "$approval" ] && [ -n "$af" ] && safe_rel "$af" && in_set "$af" && [ -f "$ROOT/$af" ] && [ ! -L "$ROOT/$af" ]; then
      AF=$ROOT/$af
      if grep -q '^gate=[^ ]' "$AF" && grep -qx 'decision=approved' "$AF" \
         && grep -q '^date=[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]$' "$AF" && grep -q '^owner_reply=[^ ]' "$AF"; then
        binding=$(awk -v id="$id" -v rev="$source_rev" -v sha="$sha" '
          $1 == "fixture=" id { seen = 1
            r = ($2 == "source_rev=" rev); s = ($3 == "sha256=" sha)
            if (r && s) ok = 1; else if (first == "") first = (r ? "sha-mismatch" : "rev-mismatch") }
          END { if (ok) print "ok"; else if (!seen) print "fixture-unbound"; else print first }' "$AF")
      else
        binding=decision-not-approved
      fi
    fi
    if [ "$binding" != ok ]; then
      case ",$failed," in *,approval,*) ;; *) failed="$failed,approval" ;; esac
      failed=${failed#,}
    fi
    [ -z "$failed" ] || add "$P" ledger.third-party-unapproved "d27-failed=$failed binding=$binding (a matching hash is not permission)"
  fi
done < "$ROWS"

# Project licence (G10, owner decision 2026-12-03): verbatim Apache-2.0 text, a NOTICE, and no `unselected` original row.
# Skipped for a foreign --root without a LICENSE (the synthetic roots of the detector and ledger controls).
APACHE2_SHA256=cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30
if [ "$ROOT" = "$SELF" ] || [ -e "$ROOT/LICENSE" ]; then
  if [ ! -f "$ROOT/LICENSE" ] || [ -L "$ROOT/LICENSE" ]; then
    add "LICENSE" ledger.licence "LICENSE is missing or a symlink"
  elif [ "$(ledger_sha256 "$ROOT/LICENSE")" != "$APACHE2_SHA256" ]; then
    add "LICENSE" ledger.licence "LICENSE is not the verbatim Apache-2.0 text (pinned sha256 differs)"
  fi
  if [ ! -s "$ROOT/NOTICE" ] || [ -L "$ROOT/NOTICE" ]; then
    add "NOTICE" ledger.licence "NOTICE is missing, empty or a symlink"
  fi
  awk -F'\037' '$6 == "original" && $12 != "Apache-2.0" { print $2 "\tledger.licence\toriginal row says license=" $12 ", the project licence is Apache-2.0 (G10)" }' "$ROWS" >> "$F"
fi

# Enforcement, the other direction: every binary and every file under fixtures/ needs a row.
awk -v lp="$LEDGER_PATHS" 'FILENAME == lp { l[$0] = 1; next } !($0 in l)' "$LEDGER_PATHS" "$T/set" > "$T/unrowed"
while IFS= read -r p; do
  [ -n "$p" ] || continue
  [ "$p" = "fixtures/LEDGER.tsv" ] && continue
  [ -f "$ROOT/$p" ] && [ ! -L "$ROOT/$p" ] || continue
  case "$p" in
    fixtures/licenses/*) ;;   # licence-text copies are referenced by the D-27 rule; only a binary there needs a row
    fixtures/*) add "$p" ledger.unlisted "file under fixtures/ has no ledger row"; continue ;;
  esac
  if is_binary "$ROOT/$p" "$p"; then add "$p" ledger.unlisted "binary has no ledger row"; fi
done < "$T/unrowed"

NF_=$(wc -l < "$F" | tr -d ' ')
[ ! -s "$NOTES" ] || sort "$NOTES"
if [ "$NF_" -gt 0 ]; then
  sort -t "$(printf '\t')" -k1,1 -k2,2 -k3,3 "$F" | awk -F'\t' '{ printf "%s %s", $1, $2; if ($3 != "") printf " %s", $3; printf "\n" }'
  echo "LEDGER findings=$NF_ rows=$NROWS"
  tok=$(sort -t "$(printf '\t')" -k1,1 -k2,2 -k3,3 "$F" | head -n 1 | cut -f2)
  echo "FAIL-REASON: $tok"
  exit 1
fi
echo "LEDGER clean rows=$NROWS"
exit 0
