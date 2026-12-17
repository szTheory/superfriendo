#!/bin/bash
# checks/facade-imports.sh - the facade may only gain host imports by a deliberate edit (D-30, D-33).
# Compiles the facade plainly with the flags CMake uses for it (C17, -fwrapv -Wall -Wextra -Wunsequenced
# -fno-stack-protector -O2 -c, no sanitizer; the stack protector is off because Apple clang would otherwise
# import ___stack_chk_guard/___stack_chk_fail for any function with a local char array) and the plain
# core (the same purity compile as checks/core-purity.sh: Mach-O on Darwin, x86_64 ELF on Linux). On
# Linux the facade is cross-compiled with the pinned LLVM 21 for x86_64-linux-gnu, names come from
# llvm-nm, and the section allowlist is purity_sections_elf (GNU size rejects `size -m`, so the Mach-O
# parser would pass vacuously there). Every undefined facade name must be
#   1. an intra-library production core reference: starts with superfriendo_core_, is defined by the plain
#      core object (it resolves inside libsuperfriendo.a), and does not start with superfriendo_core_debug_, or
#   2. listed in checks/facade-imports.allow (memory primitives only).
# A defined superfriendo_core_debug_* import is `FINDING facade.debug-import` and `FAIL-REASON: facade.debug-import`.
# Any other disallowed import is `FINDING facade.import-unlisted` and `FAIL-REASON: facade.import-unlisted`.
# The facade object also gets the section allowlist (no mutable statics: status and refusal text are static
# const), which makes two-instance independence structural (edge E-23); a hit is facade.section. The facade
# is hosted code, so on Mach-O read-only constant pools in __TEXT (__literal4/8/16) are additionally allowed;
# on ELF those constants live in .rodata, which the ELF allowlist already covers.
#   --src FILE    facade source to check (default c/facade/facade.c; used by the controls)
#   --allow FILE  allowlist to diff against (default checks/facade-imports.allow)
#   --control     four planted cases; the three host/allowlist plants fail with
#                 facade.import-unlisted and the defined debug-hook plant fails
#                 with facade.debug-import:
#                 allow-minus-memset  the allowlist loses its memset-family entry (memset, or the bzero that Apple
#                                     clang lowers a zero-value memset to)
#                 printf              a temp copy of facade.c calls an extern-declared printf
#                 clock-gettime       a temp copy of facade.c calls an extern-declared clock_gettime
#                 debug-reference     a temp copy references the real, core-defined superfriendo_core_debug_set_flat
#                 prints `CONTROL NAME detected|undetected`; exit 1 with FAIL-REASON: facade.import-unlisted
#                 only when all four are detected, else FAIL-REASON: facade.plant-undetected.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner
HOST_OS=$(uname -s 2>/dev/null) || HOST_OS=unknown

CONTROL=0
SRC="$ROOT/c/facade/facade.c"
ALLOW="$ROOT/checks/facade-imports.allow"
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1 ;;
    --src) [ $# -ge 2 ] || { echo "usage: facade-imports.sh [--src FILE] [--allow FILE] [--control]" >&2; exit 2; }
           shift; SRC=$1 ;;
    --allow) [ $# -ge 2 ] || { echo "usage: facade-imports.sh [--src FILE] [--allow FILE] [--control]" >&2; exit 2; }
             shift; ALLOW=$1 ;;
    *) echo "usage: facade-imports.sh [--src FILE] [--allow FILE] [--control]" >&2; exit 2 ;;
  esac
  shift
done

# shellcheck source=scripts/lib/purity.sh
. "$ROOT/scripts/lib/purity.sh" || exit 2
if [ "$HOST_OS" = Darwin ]; then
  command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
  FACADE_CC=clang
  CORE_NM=nm
else
  purity_need_llvm || exit 2
  FACADE_CC="$PURITY_LLVM/clang"
  CORE_NM="$PURITY_LLVM/llvm-nm"
fi
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2

D=""
cleanup() { [ -z "$D" ] || rm -rf "$D"; }
trap cleanup EXIT

if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-facade-imports.XXXXXX") || exit 2
  CONTROL_LOGS="$CHECK_OUT/facade-imports-control-logs"
  mkdir -p "$CONTROL_LOGS" || exit 2
  UNDETECTED=0
  # control NAME SRC ALLOW [EXPECTED]: run the real check on SRC/ALLOW (own CHECK_OUT).
  control() {
    local name=$1 expected=${4:-facade.import-unlisted} rc log_name
    log_name=$name
    [ "$name" != debug-reference ] || log_name=debug-reference.new-catch
    mkdir -p "$D/$name/out" || exit 2
    CHECK_OUT="$D/$name/out" /bin/bash "$0" --src "$2" --allow "$3" > "$D/$name/run.log" 2>&1
    rc=$?
    cp "$D/$name/run.log" "$CONTROL_LOGS/$log_name.log" || exit 2
    if [ "$name" = debug-reference ] && ! grep -qx superfriendo_core_debug_set_flat "$D/$name/out/purity/facade-core-defined.txt"; then
      echo "CONTROL $name undetected (real core symbol was not defined)"
      UNDETECTED=1
    elif [ "$rc" = 1 ] && grep -qx "FAIL-REASON: $expected" "$D/$name/run.log"; then
      echo "CONTROL $name detected"
    else
      echo "CONTROL $name undetected (facade-imports exit $rc)"
      sed 's/^/  | /' "$D/$name/run.log"
      UNDETECTED=1
    fi
  }
  grep -vE '^(memset|bzero|memcpy|memmove)$' "$ALLOW" > "$D/allow-minus-memset.allow"
  control allow-minus-memset "$SRC" "$D/allow-minus-memset.allow"
  copy_mutable_source() {
    local destination=$1
    cp "$SRC" "$destination" && chmod u+w "$destination"
  }
  copy_mutable_source "$D/printf.c" || exit 2
  {
    echo 'extern int printf(const char *fmt, ...);'
    echo 'int superfriendo_plant_printf(int n) { return printf("%d\n", n); }'
  } >> "$D/printf.c"
  control printf "$D/printf.c" "$ALLOW"
  copy_mutable_source "$D/clock.c" || exit 2
  {
    echo 'extern int clock_gettime(int clock_id, void *ts);'
    echo 'int superfriendo_plant_clock(void) { return clock_gettime(0, (void *)0); }'
  } >> "$D/clock.c"
  control clock-gettime "$D/clock.c" "$ALLOW"
  copy_mutable_source "$D/debug-reference.c" || exit 2
  {
    echo 'unsigned int superfriendo_plant_debug_import(superfriendo_core_sys *state, unsigned int tail_bytes) {'
    echo '  return superfriendo_core_debug_set_flat(state, tail_bytes);'
    echo '}'
  } >> "$D/debug-reference.c"
  control debug-reference "$D/debug-reference.c" "$ALLOW" facade.debug-import
  if [ "$UNDETECTED" = 0 ]; then
    echo "FAIL-REASON: facade.import-unlisted all four planted imports were caught"
    exit 1
  fi
  echo "FAIL-REASON: facade.plant-undetected a planted facade import was not caught"
  exit 1
fi

[ -f "$SRC" ] || { echo "ENV: $SRC not found" >&2; exit 2; }
[ -f "$ALLOW" ] || { echo "ENV: $ALLOW not found" >&2; exit 2; }
P="$CHECK_OUT/purity"
mkdir -p "$P" || exit 2
FO="$P/facade.o"
FD="$P/facade-core"
FINDINGS="$P/facade-imports.findings"
: > "$FINDINGS"

# note FINDING lines of a function's output into the findings file while echoing everything.
run() {
  local label=$1 out
  shift
  out=$("$@" 2>&1)
  if [ -n "$out" ]; then
    printf '%s\n' "$out" | sed "s/^/[$label] /"
    printf '%s\n' "$out" | grep '^FINDING ' >> "$FINDINGS"
  fi
  return 0
}

if [ "$HOST_OS" = Darwin ]; then
  echo "facade-imports: clang -std=c17 -fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2 -I$ROOT/include -I$ROOT/c/facade -I$ROOT/c/core -c $SRC -o $FO"
  COMPILE_RC=0
  clang -std=c17 -fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2 \
       -I"$ROOT/include" -I"$ROOT/c/facade" -I"$ROOT/c/core" -c "$SRC" -o "$FO" 2> "$FO.log" || COMPILE_RC=1
else
  echo "facade-imports: $FACADE_CC --target=x86_64-linux-gnu -std=c17 -fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2 -I$ROOT/include -I$ROOT/c/facade -I$ROOT/c/core -c $SRC -o $FO"
  COMPILE_RC=0
  "$FACADE_CC" --target=x86_64-linux-gnu -std=c17 -fwrapv -Wall -Wextra -Wunsequenced -fno-stack-protector -O2 \
       -I"$ROOT/include" -I"$ROOT/c/facade" -I"$ROOT/c/core" -c "$SRC" -o "$FO" 2> "$FO.log" || COMPILE_RC=1
fi
if [ "$COMPILE_RC" != 0 ]; then
  sed 's/^/  | /' "$FO.log"
  echo "FINDING facade.compile $SRC"
  echo "FAIL-REASON: facade.compile"
  exit 1
fi

# The plain core object, so the superfriendo_core_* references can be proven to resolve inside libsuperfriendo.a.
if [ "$HOST_OS" = Darwin ]; then
  run core-compile purity_compile_macho "$ROOT/c/core" "$FD"
else
  run core-compile purity_compile_elf "$ROOT/c/core" "$FD"
fi
if [ -s "$FINDINGS" ]; then
  echo "FAIL-REASON: facade.compile the plain core object did not build"
  exit 1
fi
DEFINED="$P/facade-core-defined.txt"
: > "$DEFINED"
for o in "$FD"/*.o; do
  [ -f "$o" ] || continue
  if [ "$HOST_OS" = Darwin ]; then
    nm -g --defined-only "$o" | awk 'NF { print $NF }' | sed 's/^_//' >> "$DEFINED"
  else
    "$CORE_NM" -g --defined-only "$o" | awk 'NF { print $NF }' >> "$DEFINED"
  fi
done
sort -u "$DEFINED" -o "$DEFINED"

IMPORTS="$P/facade-imports.txt"
if [ "$HOST_OS" = Darwin ]; then
  nm -u "$FO" | awk 'NF { print $NF }' | sed 's/^_//' | sort -u > "$IMPORTS"
else
  "$CORE_NM" -u "$FO" | awk 'NF { print $NF }' | sort -u > "$IMPORTS"
fi
ALLOWED="$P/facade-imports.allowed.txt"
grep -v '^#' "$ALLOW" | sed 's/[[:space:]]*$//' | grep -v '^$' | sort -u > "$ALLOWED"
NONCORE="$P/facade-imports.noncore.txt"
: > "$NONCORE"

for name in $(cat "$IMPORTS"); do
  case "$name" in
    superfriendo_core_debug_*)
      echo "FINDING facade.debug-import $name (debug core imports are not allowed at the facade boundary)" ;;
    superfriendo_core_*)
      if grep -qx "$name" "$DEFINED"; then
        echo "facade-imports: $name (core reference, defined by the plain core object, resolves inside libsuperfriendo.a)"
      else
        echo "FINDING facade.import-unlisted $name (an superfriendo_core_* name the plain core object does not define)"
      fi ;;
    *)
      echo "$name" >> "$NONCORE"
      if grep -qx "$name" "$ALLOWED"; then
        echo "facade-imports: $name (allowlisted memory primitive)"
      else
        echo "FINDING facade.import-unlisted $name (not in $ALLOW)"
      fi ;;
  esac
done > "$P/facade-imports.report.txt"
cat "$P/facade-imports.report.txt"
grep '^FINDING ' "$P/facade-imports.report.txt" >> "$FINDINGS"

for name in $(cat "$ALLOWED"); do
  # memset and bzero are one zero-fill primitive lowered per host (Darwin emits bzero, Linux emits
  # memset), so the entry for the other host's lowering is not stale.
  case "$name" in memset|bzero) continue ;; esac
  grep -qx "$name" "$IMPORTS" || echo "NOTE stale allowlist entry $name: listed but not imported (tighten $ALLOW)"
done

if grep -q '^FINDING facade.import-unlisted' "$FINDINGS"; then
  echo "facade-imports: diff of allowlist (-) against non-core imports (+)"
  diff -u "$ALLOWED" "$NONCORE" | sed 's/^/  | /'
fi

# Section allowlist on the facade object: no mutable static state (D-33, E-23).
if [ "$HOST_OS" = Darwin ]; then
  out=$(purity_sections_macho "$FO" '^__TEXT,__literal(4|8|16)$' 2>&1)
else
  out=$(purity_sections_elf "$FO" 2>&1)
fi
printf '%s\n' "$out" | sed 's/^FINDING purity.section/FINDING facade.section/' | sed 's/^/[facade-sections] /' | tee "$P/facade-sections.txt"
grep 'FINDING facade.section' "$P/facade-sections.txt" | sed 's/^\[facade-sections\] //' >> "$FINDINGS"

if [ -s "$FINDINGS" ]; then
  FIRST=$(head -n 1 "$FINDINGS" | awk '{ print $2 }')
  echo "FAIL-REASON: $FIRST"
  exit 1
fi
echo "facade-imports: every facade import is a defined non-debug superfriendo_core_* name or an allowlisted memory primitive; no mutable static sections"
