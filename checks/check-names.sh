#!/bin/bash
# checks/check-names.sh - the public identifiers carry the superfriendo prefix and the retired codename
# stays confined to history files and frozen wire/artifact constants (RENAME-04; supersedes FND-07, D-28,
# D-42 and the names.brand-leak rule). Read-only: it writes nothing but its own temp dir, and two runs
# over one tree print identical output.
# Usage: check-names.sh [--lib PATH] [--root DIR] [--control]
#   --lib PATH   archive to scan for defined globals (default CHECK_OUT/prefix-plain/lib/LIBNAME)
#   --root DIR   repository to check (default: this repository; must be a git work tree)
#   --control    runs the retired-token scan control, then scans a temp archive that defines one
#                unprefixed global function; must fail with names.symbol as the only token
# Expected values come from docs/identifiers.tsv (never a second copy in this script):
#   names.symbol         a defined global in the plain library that does not start with _PREFIX_ (or PREFIX_ on
#                        platforms with no symbol underscore)
#   names.header         a function, typedef, struct tag or macro in the public header without PREFIX_ / PREFIX__
#   names.package        a file under CHECK_OUT/prefix-plain outside the exact runner/vector binaries,
#                        lib/libPREFIX.a, include/PREFIX/, lib/cmake/PREFIX/ and share/PREFIX/, or required path missing
#   names.registry       the registry prefix is not superfriendo, a kind is missing or duplicated, a row does not
#                        have five columns, a value departs from the derivation rule, or a platform token appears
#   names.magic          a committed recording whose line 1 is not recording_magic_line, none committed, or
#                        CHECK_OUT/fixtures/diag-l0.bin not starting with content_magic
#   names.retired-token  the retired codename appears in a tracked text file outside the history paths after the
#                        frozen wire/artifact literals and the historical repository form are stripped
#   names.adr-missing    an exported symbol exists and docs/adr/0001-neutral-identifier-prefix.md does not
# Output: findings `PATH TOKEN DETAIL` sorted under LC_ALL=C, then `NAMES ok symbols=N header_ids=M`, or
# `NAMES findings=K symbols=N header_ids=M` and `FAIL-REASON: TOKEN` (the first sorted finding's token).
# Exit 0 clean, 1 findings, 2 environment (the plain library, the generated content or git is missing).
set -u
LC_ALL=C; export LC_ALL
SELF=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2

ROOT=$SELF LIB_ARG="" CONTROL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --lib) [ $# -ge 2 ] || exit 2; LIB_ARG=$2; shift 2 ;;
    --root) [ $# -ge 2 ] || exit 2; ROOT=$(cd "$2" 2>/dev/null && pwd -P) || { echo "names: no such directory: $2" >&2; exit 2; }; shift 2 ;;
    --control) CONTROL=1; shift ;;
    *) echo "usage: check-names.sh [--lib PATH] [--root DIR] [--control]" >&2; exit 2 ;;
  esac
done
CHECK_OUT=${CHECK_OUT:-$SELF/build/check/work}

T=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-names.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

# The retired codename, assembled from fragments so this guard never contains it literally and its own
# retired-token scan does not match itself.
RET_L="x""k""q"
RET_U="X""K""Q"

# ---------------------------------------------------------------- retired-token scan (names.retired-token)
# retired_scan ROOT SETFILE : prints one `PATH<TAB>names.retired-token<TAB>DETAIL` line per leaking tracked file.
# The frozen wire and artifact literals are stripped before the search: the content/recording/save/SRAM magics,
# their file extensions, the ROM-title constants embedded in the generated diagnostic ROMs, the historical
# repository form, and the exact historical evidence path a rights disposition must keep (AGENTS.md: a
# disposition matches the exact blob hash, path, line and literal). The history paths below are provenance and
# stay as written.
retired_scan() {
  local root=$1 set=$2 f
  while IFS= read -r f; do
    case "$f" in
      .planning/*|docs/adr/0001-neutral-identifier-prefix.md|docs/adr/0001-prefix-probe.txt) continue ;;
      docs/adr/0002-superfriendo-identity.md|docs/rename-map.md|docs/language-decision.md|README.md) continue ;;
      docs/decisions/*|docs/evidence/*|docs/milestone-1-close.md|docs/lessons.md|docs/libfuturo-proof/*) continue ;;
    esac
    [ -n "$f" ] || continue
    [ -f "$root/$f" ] || continue
    if sed -E \
        -e "s/${RET_U}L0//g" \
        -e "s/${RET_U}R//g" \
        -e "s/${RET_U}S//g" \
        -e "s/${RET_U}B//g" \
        -e "s/\\.${RET_L}r//g" \
        -e "s/\\.${RET_L}s//g" \
        -e "s/\\.${RET_L}b//g" \
        -e "s#szTheory/${RET_L}# #g" \
        -e "s#evidence/${RET_L}_libretro\\.dylib# #g" \
        -e "s/${RET_U}FRM1//g" \
        -e "s/${RET_U} S0 DIAGNOSTIC//g" \
        -e "s/${RET_U} CART HIROM DIAG//g" \
        -e "s/${RET_U} CART SRAM DIAG//g" \
        "$root/$f" 2>/dev/null | grep -q -I -e "${RET_L}" -e "${RET_U}"; then
      printf '%s\tnames.retired-token\tthe retired codename appears in the file\n' "$f"
    fi
  done < "$set"
}

# ---------------------------------------------------------------- retired control
# Proves the strip is exact: a file holding only the retired token is flagged, a file holding only the frozen
# wire/artifact literals is not.
retired_control() {
  local d=$T/retired
  mkdir -p "$d" || return 1
  printf 'the %s codename\n' "${RET_L}" > "$d/retired.txt"
  printf '%sR 1\n.%sr\n.%ss\n.%sb\n%sL0\n%s S0 DIAGNOSTIC\n' \
    "${RET_U}" "${RET_L}" "${RET_L}" "${RET_L}" "${RET_U}" "${RET_U}" > "$d/frozen.txt"
  ls "$d" > "$T/retired.set" || return 1
  retired_scan "$d" "$T/retired.set" | awk -F'\t' '{ print $1 }' | sort | tr '\n' ' ' > "$T/retired.got"
  [ "$(cat "$T/retired.got")" = "retired.txt " ] || { echo "FAIL-REASON: names.control-misfire retired control flagged: $(cat "$T/retired.got")"; return 1; }
  return 0
}

# ---------------------------------------------------------------- control
if [ "$CONTROL" = 1 ]; then
  retired_control || exit 1
  command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
  command -v ar >/dev/null 2>&1 || { echo "ENV: ar not found" >&2; exit 2; }
  printf 'int unprefixed_global_function(void) { return 1; }\n' > "$T/planted.c"
  clang -c -o "$T/planted.o" "$T/planted.c" || exit 2
  ar rcs "$T/libplanted.a" "$T/planted.o" || exit 2
  /bin/bash "$SELF/checks/check-names.sh" --root "$ROOT" --lib "$T/libplanted.a" > "$T/ctl.out" 2>&1
  rc=$?
  cat "$T/ctl.out"
  toks=$(grep -v -E '^(NAMES |FAIL-REASON:)' "$T/ctl.out" | awk -F' ' 'NF >= 2 { print $2 }' | sort -u | tr '\n' ' ' | sed 's/ $//')
  if [ "$rc" = 1 ] && [ "$toks" = names.symbol ]; then exit 1; fi
  echo "FAIL-REASON: names.control-misfire expected only names.symbol, got '$toks' rc=$rc"
  exit 1
fi

git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1 || { echo "names: $ROOT is not a git work tree" >&2; exit 2; }
REG=$ROOT/docs/identifiers.tsv
ADR=$ROOT/docs/adr/0001-neutral-identifier-prefix.md
[ -f "$REG" ] || { echo "names: $REG is missing" >&2; exit 2; }

F="$T/findings"; : > "$F"
add() {  # PATH TOKEN DETAIL
  printf '%s\t%s\t%s\n' "$1" "$2" "$3" >> "$F"
}
reg() {  # KIND -> value column of the registry row, empty if absent
  awk -F'\t' -v k="$1" '$1 == k { print $3; exit }' "$REG"
}
hex_of() {  # STRING -> lower-case hex of its bytes
  printf '%s' "$1" | od -An -tx1 | tr -d ' \n'
}

# ---------------------------------------------------------------- registry (names.registry)
P=$(reg prefix)
if [ "$P" != "superfriendo" ]; then
  add docs/identifiers.tsv names.registry "prefix '$P' is not 'superfriendo'"
fi
KINDS="prefix macro_prefix header_path lib_name cmake_package consumer_binary runner_binary content_magic recording_magic_line recording_ext save_magic save_ext sram_magic sram_ext digest_domain_progress digest_domain_video digest_domain_audio digest_domain_state identity_format machine_profile_id claim_profile_id component_profile_id"
for k in $KINDS; do
  n=$(awk -F'\t' -v k="$k" '$1 == k' "$REG" | wc -l | tr -d ' ')
  [ "$n" = 1 ] || add docs/identifiers.tsv names.registry "kind $k appears $n times, expected once"
done
bad_cols=$(awk -F'\t' '/^#/ || NF == 0 { next } NF != 5 { c++ } END { print c + 0 }' "$REG")
[ "$bad_cols" = 0 ] || add docs/identifiers.tsv names.registry "$bad_cols row(s) do not have five columns"
if grep -q -i -E 'snes|sfc|famicom|nintendo' "$REG"; then
  add docs/identifiers.tsv names.registry "a platform token appears in the registry"
fi
if [ ! -f "$ADR" ] || ! grep -q 'Derivation rule' "$ADR"; then
  add docs/adr/0001-neutral-identifier-prefix.md names.registry "the ADR with its Derivation rule section is missing"
fi
if [ -n "$P" ]; then
  U=$(printf '%s' "$P" | tr 'a-z' 'A-Z')
  expect() {  # KIND EXPECTED
    local got
    got=$(reg "$1")
    [ -z "$got" ] || [ "$got" = "$2" ] || add docs/identifiers.tsv names.registry "$1 is '$got', the derivation rule gives '$2'"
  }
  cm=$(hex_of "${RET_U}L0")
  while [ ${#cm} -lt 16 ]; do cm="${cm}00"; done
  expect macro_prefix "${U}_"
  expect header_path "include/$P/$P.h"
  expect lib_name "lib$P.a"
  expect cmake_package "$P"
  expect consumer_binary "$P-replay"
  expect runner_binary "$P-run"
  # The frozen wire values derive from the retired codename, not the new prefix: they are the committed format.
  expect content_magic "$cm"
  expect recording_magic_line "${RET_U}R 1"
  expect recording_ext ".${RET_L}r"
  expect save_magic "$(hex_of "${RET_U}S")"
  expect save_ext ".${RET_L}s"
  expect sram_magic "$(hex_of "${RET_U}B")"
  expect sram_ext ".${RET_L}b"
  expect digest_domain_progress "$P-progress-v0"'\0'
  expect digest_domain_video "$P-video-v0"'\0'
  expect digest_domain_audio "$P-audio-v0"'\0'
  expect digest_domain_state "$P-state-v0"'\0'
  expect identity_format "$P-run-identity-v1"
  expect machine_profile_id "diag-l0"
  expect claim_profile_id "diagnostic-only"
fi
[ -n "$P" ] || { sort "$F" | tr '\t' ' '; echo "NAMES findings=1 symbols=0 header_ids=0"; echo "FAIL-REASON: names.registry"; exit 1; }
MP=$(reg macro_prefix)
LIBNAME=$(reg lib_name)
HDR=$(reg header_path)
REC_MAGIC=$(reg recording_magic_line)
REC_EXT=$(reg recording_ext)
CONTENT_MAGIC=$(reg content_magic)

# ---------------------------------------------------------------- symbols (names.symbol)
LIB=${LIB_ARG:-$CHECK_OUT/prefix-plain/lib/$LIBNAME}
[ -f "$LIB" ] || { echo "ENV: $LIB is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
command -v nm >/dev/null 2>&1 || { echo "ENV: nm not found" >&2; exit 2; }
nm -g --defined-only "$LIB" > "$T/nm.out" 2>/dev/null || { echo "ENV: nm failed on the library" >&2; exit 2; }
awk '/^[0-9A-Fa-f]+ [A-Za-z] / { print $3 }' "$T/nm.out" | sort -u > "$T/symbols"
NSYM=$(grep -c . "$T/symbols")
while IFS= read -r s; do
  t=${s#_}
  case "$t" in "${P}_"*) ;; *) add "$s" names.symbol "defined global does not start with ${P}_" ;; esac
done < "$T/symbols"

# ---------------------------------------------------------------- header (names.header)
cat > "$T/header.awk" <<'AWK'
# Prints "ID<TAB>kind<TAB>name<TAB>ok|bad" for every global identifier a public header declares.
function chk(kind, name) {
  if (name == "") return
  nid++
  if (name ~ ("^" P "_") || name ~ ("^" MP)) printf "ID\t%s\t%s\tok\n", kind, name
  else printf "ID\t%s\t%s\tbad\n", kind, name
}
function lastid(s,    r) {
  if (match(s, /[A-Za-z_][A-Za-z0-9_]*[ \t]*$/)) { r = substr(s, RSTART, RLENGTH); gsub(/[ \t]+$/, "", r); return r }
  return ""
}
function stmt_done(st,    pre, name, rest, tag) {
  gsub(/[ \t\n]+/, " ", st)
  if (st ~ /^ *$/) return
  rest = st
  while (match(rest, /(struct|union|enum) +[A-Za-z_][A-Za-z0-9_]*/)) {
    tag = substr(rest, RSTART, RLENGTH); sub(/^[a-z]+ +/, "", tag)
    chk("tag", tag)
    rest = substr(rest, RSTART + RLENGTH)
  }
  if (st ~ /^ *typedef /) {
    if (index(st, "(*") > 0) {
      rest = substr(st, index(st, "(*") + 2)
      if (match(rest, /^[A-Za-z_][A-Za-z0-9_]*/)) chk("typedef", substr(rest, RSTART, RLENGTH))
    } else chk("typedef", lastid(st))
  } else if (index(st, "(") > 0) {
    pre = substr(st, 1, index(st, "(") - 1)
    chk("function", lastid(pre))
  } else {
    pre = st
    if (index(pre, "=") > 0) pre = substr(pre, 1, index(pre, "=") - 1)
    chk("variable", lastid(pre))
  }
}
BEGIN { RS = "\001" }
{ text = $0 }
END {
  n = length(text); out = ""; i = 1
  while (i <= n) {                                   # strip comments
    c2 = substr(text, i, 2)
    if (c2 == "/*") {
      j = index(substr(text, i + 2), "*/")
      if (j == 0) break
      i = i + 2 + j + 1; out = out " "; continue
    }
    if (c2 == "//") {
      j = index(substr(text, i), "\n")
      if (j == 0) break
      i = i + j - 1; continue
    }
    out = out substr(text, i, 1); i++
  }
  m = split(out, lines, "\n"); code = ""
  for (k = 1; k <= m; k++) {                         # macros are declarations; other directives are dropped
    l = lines[k]
    if (l ~ /^[ \t]*#/) {
      if (match(l, /^[ \t]*#[ \t]*define[ \t]+[A-Za-z_][A-Za-z0-9_]*/)) {
        d = substr(l, RSTART, RLENGTH); sub(/^[ \t]*#[ \t]*define[ \t]+/, "", d)
        chk("macro", d)
      }
      continue
    }
    code = code l "\n"
  }
  while ((j = index(code, "extern \"C\" {")) > 0) code = substr(code, 1, j - 1) substr(code, j + 12)
  depth = 0; st = ""
  n = length(code)
  for (i = 1; i <= n; i++) {
    c = substr(code, i, 1)
    if (c == "{") { depth++; continue }
    if (c == "}") { if (depth > 0) depth--; continue }
    if (depth > 0) continue
    if (c == ";") { stmt_done(st); st = ""; continue }
    st = st c
  }
}
AWK
awk -v P="$P" -v MP="$MP" -f "$T/header.awk" "$ROOT/$HDR" > "$T/header.out" 2>/dev/null || { echo "ENV: cannot read the public header $HDR" >&2; exit 2; }
NHDR=$(grep -c '^ID' "$T/header.out")
awk -F'\t' '$4 == "bad" { print $3 "\t" $2 }' "$T/header.out" | while IFS=$'\t' read -r name kind; do
  printf '%s\tnames.header\t%s in %s does not start with %s_ or %s\n' "$name" "$kind" "$HDR" "$P" "$MP" >> "$F"
done

# ---------------------------------------------------------------- package (names.package)
PFX=$CHECK_OUT/prefix-plain
[ -d "$PFX" ] || { echo "ENV: $PFX is missing; run scripts/check.sh (or checks/build-relocate.sh) first" >&2; exit 2; }
(cd "$PFX" && find . -type f | sed 's|^\./||' | sort) > "$T/pkgfiles"
while IFS= read -r f; do
  case "$f" in
    "bin/$P-run"|"bin/sha256.vectors"|"lib/$LIBNAME"|"include/$P/"*|"lib/cmake/$P/"*|"share/$P/"*) ;;
    *) add "$f" names.package "installed path is outside bin/$P-run, bin/sha256.vectors, lib/$LIBNAME, include/$P/, lib/cmake/$P/ and share/$P/" ;;
  esac
done < "$T/pkgfiles"
grep -q -x "lib/$LIBNAME" "$T/pkgfiles" || add "lib/$LIBNAME" names.package "the installed library is missing"
grep -q -x "bin/$P-run" "$T/pkgfiles" || add "bin/$P-run" names.package "the installed runner is missing"
grep -q -x "bin/sha256.vectors" "$T/pkgfiles" || add "bin/sha256.vectors" names.package "the installed vector fixture is missing"
grep -q "^include/$P/" "$T/pkgfiles" || add "include/$P/" names.package "the installed header directory is missing"
grep -q "^lib/cmake/$P/" "$T/pkgfiles" || add "lib/cmake/$P/" names.package "the installed CMake package directory is missing"
grep -q -x "share/$P/package.sha256" "$T/pkgfiles" || add "share/$P/package.sha256" names.package "the package manifest is missing"
grep -q -x "share/$P/source-identity.tsv" "$T/pkgfiles" || add "share/$P/source-identity.tsv" names.package "the source identity is missing"
grep -q "^share/$P/profiles/.*[.]profile$" "$T/pkgfiles" || add "share/$P/profiles/" names.package "the installed machine profile is missing"

# ---------------------------------------------------------------- magics (names.magic)
git -C "$ROOT" ls-files -z -c -o --exclude-standard > "$T/set.z" || { echo "names: git ls-files failed" >&2; exit 2; }
tr '\0' '\n' < "$T/set.z" | sort > "$T/set"
NREC=0
while IFS= read -r f; do
  case "$f" in *"$REC_EXT") ;; *) continue ;; esac
  [ -f "$ROOT/$f" ] || continue
  NREC=$((NREC + 1))
  line1=$(head -n 1 "$ROOT/$f")
  [ "$line1" = "$REC_MAGIC" ] || add "$f" names.magic "line 1 is not the registered recording magic"
done < "$T/set"
[ "$NREC" -gt 0 ] || add "-" names.magic "no committed recording with extension $REC_EXT"
GEN=$CHECK_OUT/fixtures/diag-l0.bin
[ -f "$GEN" ] || { echo "ENV: $GEN is missing; run scripts/check.sh (or checks/gen-l0-repro.sh) first" >&2; exit 2; }
got=$(head -c 8 "$GEN" | od -An -tx1 | tr -d ' \n')
[ "$got" = "$CONTENT_MAGIC" ] || add "fixtures/diag-l0.bin" names.magic "first 8 bytes are not the registered content magic"

# ---------------------------------------------------------------- retired token (names.retired-token)
retired_scan "$ROOT" "$T/set" >> "$F"

# ---------------------------------------------------------------- ADR (names.adr-missing)
if [ "$NSYM" -gt 0 ] && [ ! -f "$ADR" ]; then
  add docs/adr/0001-neutral-identifier-prefix.md names.adr-missing "an exported symbol exists but the ADR does not"
fi

# ---------------------------------------------------------------- result
sort "$F" > "$T/findings.sorted"
NF=$(grep -c . "$T/findings.sorted")
tr '\t' ' ' < "$T/findings.sorted"
if [ "$NF" = 0 ]; then
  echo "NAMES ok symbols=$NSYM header_ids=$NHDR"
  exit 0
fi
echo "NAMES findings=$NF symbols=$NSYM header_ids=$NHDR"
echo "FAIL-REASON: $(awk -F'\t' 'NR == 1 { print $2 }' "$T/findings.sorted")"
exit 1
