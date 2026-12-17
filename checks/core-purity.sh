#!/bin/bash
# checks/core-purity.sh - COR-01 on the C17 core, judged on compiled objects (D-30, D-32, D-37b).
# Compiles DIR/c/core/*.c into PLAIN objects (never a sanitizer, research Pitfall 6) for two object
# formats and inspects each:
#   source-seed (plan 02-14, D-27): the one source-text layer; the identifier `seed` may appear in
#     c/core only in power_on.inc, l0_core.[ch] and on the `superfriendo_core_sys_power_on(` line (purity.seed-stored).
#   Mach-O arm64 (Apple clang, -mgeneral-regs-only): undefined symbols subset of {memcpy, memset,
#     memmove, memcmp}; section allowlist; mrs/msr/svc opcode scan. Runs on Darwin only; the macOS
#     release gate is the format's home.
#   x86_64 ELF (LLVM 21 cross-compile): the same three, plus a floating-point rule (SSE
#     mnemonics or an undefined soft-float runtime name). Runs on every host (the required Linux lane).
# A banned-token grep prints readable NOTE lines first and never decides the result.
# Every finding is printed as `FINDING TOKEN DETAIL`; the script then ends with `FAIL-REASON: TOKEN`
# for the first finding (token without the trailing name) and exit 1.
#   --root DIR   read DIR/c/core instead of the repo (used by checks/core-purity-mutations.sh)
#   --control    plant a file-scope mutable static in a temp copy of c/core, run this script on it with
#                --root and require exit 1 with FAIL-REASON: purity.section
# Exit 2: environment problem (missing LLVM 21 prints an install hint).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner
HOST_OS=$(uname -s 2>/dev/null) || HOST_OS=unknown

CONTROL=0
SRCROOT=$ROOT
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1 ;;
    --root) [ $# -ge 2 ] || { echo "usage: core-purity.sh [--root DIR] [--control]" >&2; exit 2; }
            shift; SRCROOT=$1 ;;
    *) echo "usage: core-purity.sh [--root DIR] [--control]" >&2; exit 2 ;;
  esac
  shift
done

# shellcheck source=scripts/lib/purity.sh
. "$ROOT/scripts/lib/purity.sh" || exit 2
purity_need_llvm || exit 2
if [ "$HOST_OS" = Darwin ]; then
  command -v clang >/dev/null 2>&1 || { echo "ENV: clang not found; install the Xcode command line tools" >&2; exit 2; }
fi
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2

D=""
cleanup() { [ -z "$D" ] || rm -rf "$D"; }
trap cleanup EXIT

if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-purity.XXXXXX") || exit 2
  mkdir -p "$D/root/c" "$D/out" || exit 2
  cp -R "$ROOT/c/core" "$D/root/c/core" || exit 2
  cp -R "$ROOT/c/apu" "$D/root/c/apu" || exit 2   # sys.c includes ../apu/*.c (plan 07-07)
  chmod -R u+w "$D/root/c/core" || exit 2
  # A file-scope mutable static that an exported function reads and writes (so it cannot be dropped).
  {
    echo 'static int purity_control_counter;'
    echo 'int purity_control_bump(void) { purity_control_counter += 1; return purity_control_counter; }'
  } > "$D/root/c/core/purity_control_plant.c"
  CHECK_OUT="$D/out" /bin/bash "$0" --root "$D/root" > "$D/run.log" 2>&1
  RC=$?
  cat "$D/run.log"
  if [ "$RC" = 1 ] && grep -qx 'FAIL-REASON: purity.section' "$D/run.log"; then
    echo "core-purity control: the planted mutable static was caught (the FAIL-REASON line above is the inner run's)"
    exit 1
  fi
  echo "core-purity control: the planted mutable static was NOT caught as purity.section (exit $RC)" >&2
  exit 3
fi

CORE="$SRCROOT/c/core"
[ -d "$CORE" ] || { echo "ENV: $CORE is not a directory" >&2; exit 2; }
P="$CHECK_OUT/purity"
mkdir -p "$P" || exit 2
LOG="$P/core-purity.log"
: > "$LOG"
FINDINGS="$P/core-purity.findings"
: > "$FINDINGS"

# run LABEL CMD...: run a purity function, show and log its output, remember its FINDING lines.
run() {
  local label=$1 out
  shift
  out=$("$@" 2>&1)
  if [ -n "$out" ]; then
    printf '%s\n' "$out" | sed "s/^/[$label] /" | tee -a "$LOG"
    printf '%s\n' "$out" | grep '^FINDING ' >> "$FINDINGS"
  fi
  return 0
}

echo "core-purity: inspecting $CORE (plain objects, no -fsanitize)"
purity_residual | tee -a "$LOG"
run tokens purity_tokens "$CORE"
run source-seed purity_source_seed "$CORE"

# ---- Mach-O arm64 (Darwin only; the macOS release gate owns this format) ----
if [ "$HOST_OS" = Darwin ]; then
  M="$P/macho"
  run macho-compile purity_compile_macho "$CORE" "$M"
  for o in "$M"/*.o; do
    [ -f "$o" ] || continue
    run macho-undefined purity_undefined "$o" nm 1
    run macho-sections purity_sections_macho "$o"
    run macho-opcodes purity_opcodes "$o" "$PURITY_OBJDUMP"
  done
else
  echo "NOTE mach-o arm64 block skipped on $HOST_OS; it runs in the macOS release gate" | tee -a "$LOG"
fi

# ---- x86_64 ELF ----
E="$P/elf"
run elf-compile purity_compile_elf "$CORE" "$E"
for o in "$E"/*.o; do
  [ -f "$o" ] || continue
  run elf-undefined purity_undefined "$o" "$PURITY_LLVM/llvm-nm" 0
  run elf-sections purity_sections_elf "$o"
  run elf-float purity_float_elf "$o"
  run elf-opcodes purity_opcodes "$o" "$PURITY_OBJDUMP"
done

if [ -s "$FINDINGS" ]; then
  N=$(wc -l < "$FINDINGS" | tr -d ' ')
  echo "core-purity: $N finding(s); log $LOG"
  FIRST=$(head -n 1 "$FINDINGS" | awk '{ print $2 }')
  echo "FAIL-REASON: $FIRST"
  exit 1
fi
if [ "$HOST_OS" = Darwin ]; then
  echo "core-purity: Mach-O and ELF objects have only allowlisted imports and sections, no float, no privileged opcode"
else
  echo "core-purity: ELF objects have only allowlisted imports and sections, no float, no privileged opcode (Mach-O runs in the macOS release gate)"
fi
