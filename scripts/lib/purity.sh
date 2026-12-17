#!/bin/bash
# scripts/lib/purity.sh - sourced by checks/core-purity.sh, checks/facade-imports.sh and
# checks/wasm-core-object.sh (a helper, not a check). Bash 3.2.
#
# COR-01 is judged on COMPILED OBJECTS, never on source text (D-32, D-33). Every object here is a
# dedicated PLAIN compile (no sanitizer): ASan/UBSan objects legitimately carry __DATA,__data and
# friends (research Pitfall 6), so the same flags as the production core are used without them.
#
# Output convention: every function prints lines to stdout and returns 1 when it found a violation.
#   FINDING TOKEN DETAIL   a violation (the caller prints all, then FAIL-REASON: first token)
#   NOTE ...               information that never decides pass or fail
#   purity: ...            the exact tool command lines, so the log shows what was compiled
# Tokens: purity.compile purity.float-compile purity.import purity.section purity.opcode purity.float
#         purity.seed-stored (source-text layer purity_source_seed, plan 02-14)
#
# Environment:
#   PURITY_LLVM     LLVM 21.1.8 bin dir (default /opt/homebrew/opt/llvm@21/bin); ELF and wasm32 only
#   PURITY_OBJDUMP  one disassembler for Mach-O and ELF (default $PURITY_LLVM/llvm-objdump when present,
#                   else /usr/bin/objdump; the Linux image ships no /usr/bin/objdump)

PURITY_LLVM=${PURITY_LLVM:-/opt/homebrew/opt/llvm@21/bin}
if [ -z "${PURITY_OBJDUMP:-}" ]; then
  if [ -x "$PURITY_LLVM/llvm-objdump" ]; then
    PURITY_OBJDUMP="$PURITY_LLVM/llvm-objdump"
  else
    PURITY_OBJDUMP=/usr/bin/objdump
  fi
fi

# The only undefined names a plain hosted-target core object may carry (D-32, research flag 4).
PURITY_MEM_ALLOW='memcpy memset memmove memcmp'

# Mach-O section allowlist (D-32, research flag 4). Anything else with non-zero size fails, so a
# mutable static (__DATA,__data/__bss/__common) or thread-local state (__thread_*) can never pass.
PURITY_MACHO_SECTIONS='^__TEXT,__(text|const|cstring|eh_frame)$|^__DATA,__const$|^__LD,__compact_unwind$|^__DWARF,'

# ELF section allowlist (prefix match for text, rodata, debug and relocation sections).
PURITY_ELF_SECTIONS='^[.]text|^[.]rodata|^[.]comment$|^[.]note[.]GNU-stack$|^[.]llvm_addrsig$|^[.]debug_|^[.]rela[.]|^[.]eh_frame$|^[.]symtab$|^[.]strtab$|^[.]shstrtab$'

# Runtime-support names a compiler calls for floating-point arithmetic when no FPU is available.
PURITY_FLOAT_LIBCALL='^__[a-z]*(df|sf|tf)[a-z0-9]*$'

# Mnemonics that read a system register, a cycle counter, a hardware entropy source (rdrand, rdseed: D-34) or
# enter the kernel (objdump prints an AT&T size suffix on x86-64, `rdrandq`, hence `[wlq]?`). Inline asm hides
# them from nm and from the section checks, so disassembly is the only layer that sees them (research flag 5).
PURITY_OPCODES='^(mrs|msr|svc|rdtsc|rdtscp|(rdrand|rdseed)[wlq]?|syscall|sysenter)$'

# x86-64 scalar floating-point mnemonics. Belt and braces: the ELF compile also uses -mgeneral-regs-only (clang
# 21 supports it for x86_64), so a real float usually surfaces as a soft-float libcall caught by purity_undefined;
# this rule catches any SSE that still slips through (e.g. inline asm or an ABI-mandated move).
PURITY_SSE_FLOAT='^(add|sub|mul|div|sqrt|min|max|mov|cmp|comi|ucomi)s[sd]$|^cvt'

# purity_source_seed CORE_DIR
# The one source-text purity rule (D-27, plan 02-14): the identifier `seed` (whole word) may appear in the
# core only in power_on.inc, l0_core.c and l0_core.h (the Phase 1 L0 core owns its own seed) and on a line
# naming the power-on entry point `superfriendo_core_sys_power_on(`. Lines whose first non-blank characters open a
# comment or continue a block comment (a leading `*`) are ignored. A match is a stored seed:
# FINDING purity.seed-stored FILE:LINE.
purity_source_seed() {
  local dir=$1 f base bad=0 hit
  for f in "$dir"/*.c "$dir"/*.h "$dir"/*.inc; do
    [ -f "$f" ] || continue
    base=$(basename "$f")
    case "$base" in power_on.inc|l0_core.c|l0_core.h) continue ;; esac
    hit=$(awk '
      $0 ~ /^[ \t]*(\/\*|\/\/|\*)/ { next }
      $0 ~ /superfriendo_core_sys_power_on[(]/ { next }
      $0 ~ /(^|[^A-Za-z0-9_])seed([^A-Za-z0-9_]|$)/ { print FNR; exit }
    ' "$f")
    if [ -n "$hit" ]; then
      echo "FINDING purity.seed-stored $base:$hit holds the identifier seed outside power_on.inc"
      bad=1
    fi
  done
  [ "$bad" = 0 ]
}

# purity_need_llvm: exit-2 hint when LLVM 21 is missing. Prints to stderr, returns 2.
purity_need_llvm() {
  if [ ! -x "$PURITY_LLVM/clang" ] || [ ! -x "$PURITY_LLVM/llvm-nm" ] || [ ! -x "$PURITY_LLVM/llvm-size" ] || [ ! -x "$PURITY_LLVM/llvm-objdump" ]; then
    if [ "$(uname -s 2>/dev/null)" = Linux ]; then
      echo "ENV: LLVM 21.1.8 not found at $PURITY_LLVM; install llvm-21 from apt.llvm.org" >&2
    else
      echo "ENV: Homebrew llvm@21 not found at $PURITY_LLVM; install it with: brew install llvm@21" >&2
    fi
    return 2
  fi
  return 0
}

# purity_compile_macho SRC_DIR OUT
# Compiles every SRC_DIR/*.c with Apple clang and the D-32 flags (no sanitizer, ever) into OUT/NAME.o.
# A compile failure that mentions double or float support gives purity.float-compile (on arm64
# -mgeneral-regs-only turns a float into a hard compile error, research flag 3), any other
# purity.compile. OUT is recreated empty.
purity_compile_macho() {
  local src=$1 out=$2 rd f o bad=0 n=0
  rd=$(clang -print-resource-dir 2>/dev/null) || { echo "FINDING purity.compile clang -print-resource-dir failed"; return 1; }
  rm -rf "$out"
  mkdir -p "$out" || return 2
  for f in "$src"/*.c; do
    [ -f "$f" ] || continue
    n=$((n + 1))
    o="$out/$(basename "$f" .c).o"
    echo "purity: clang -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem $rd/include -fno-stack-protector -mgeneral-regs-only -fwrapv -Wunsequenced -O2 -Wall -Wextra -Werror=unsequenced -Werror=date-time -c $f -o $o"
    if ! clang -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem "$rd/include" \
         -fno-stack-protector -mgeneral-regs-only -fwrapv -Wunsequenced -O2 -Wall -Wextra \
         -Werror=unsequenced -Werror=date-time -c "$f" -o "$o" 2> "$o.log"; then
      sed 's/^/  | /' "$o.log"
      if grep -qE 'double|float' "$o.log"; then
        echo "FINDING purity.float-compile $f does not compile under -mgeneral-regs-only (floating point)"
      else
        echo "FINDING purity.compile $f"
      fi
      bad=1
    fi
  done
  if [ "$n" = 0 ]; then echo "FINDING purity.compile no .c files in $src"; return 1; fi
  [ "$bad" = 0 ]
}

# purity_compile_elf SRC_DIR OUT
# Cross-compiles every SRC_DIR/*.c for x86_64-linux-gnu with Homebrew llvm@21 and the same freestanding
# flags as the Mach-O compile, including -mgeneral-regs-only (clang 21 supports it for x86_64). A real float
# therefore surfaces as a soft-float libcall (purity_undefined) or, if it still reaches an SSE register, as an
# SSE instruction (purity_float_elf); the flag also stops integer constant stores from being emitted as SSE.
purity_compile_elf() {
  local src=$1 out=$2 rd f o bad=0 n=0
  rd=$("$PURITY_LLVM/clang" -print-resource-dir 2>/dev/null) || { echo "FINDING purity.compile llvm@21 clang -print-resource-dir failed"; return 1; }
  rm -rf "$out"
  mkdir -p "$out" || return 2
  for f in "$src"/*.c; do
    [ -f "$f" ] || continue
    n=$((n + 1))
    o="$out/$(basename "$f" .c).o"
    echo "purity: $PURITY_LLVM/clang --target=x86_64-linux-gnu -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem $rd/include -fno-stack-protector -mgeneral-regs-only -fwrapv -Wunsequenced -O2 -Wall -Wextra -Werror=unsequenced -Werror=date-time -c $f -o $o"
    if ! "$PURITY_LLVM/clang" --target=x86_64-linux-gnu -std=c17 -ffreestanding -fno-builtin -nostdinc \
         -isystem "$rd/include" -fno-stack-protector -mgeneral-regs-only -fwrapv -Wunsequenced -O2 -Wall -Wextra \
         -Werror=unsequenced -Werror=date-time -c "$f" -o "$o" 2> "$o.log"; then
      sed 's/^/  | /' "$o.log"
      echo "FINDING purity.compile $f (x86_64 ELF)"
      bad=1
    fi
  done
  if [ "$n" = 0 ]; then echo "FINDING purity.compile no .c files in $src"; return 1; fi
  [ "$bad" = 0 ]
}

# purity_undefined OBJ NM_TOOL STRIP_UNDERSCORE
# Undefined symbols of OBJ against {memcpy, memset, memmove, memcmp}. Mach-O prefixes C names with one
# underscore (STRIP_UNDERSCORE=1). A floating-point runtime name gives purity.float, any other extra
# name purity.import.
purity_undefined() {
  local obj=$1 nm=$2 strip=$3 names name bad=0 ok a
  names=$("$nm" -u "$obj" 2>/dev/null | awk 'NF { print $NF }')
  for name in $names; do
    if [ "$strip" = 1 ]; then name=${name#_}; fi
    ok=0
    for a in $PURITY_MEM_ALLOW; do
      if [ "$name" = "$a" ]; then ok=1; fi
    done
    if [ "$ok" = 1 ]; then
      echo "NOTE undefined $name is on the memory-primitive allowlist"
    elif printf '%s\n' "$name" | grep -qE "$PURITY_FLOAT_LIBCALL"; then
      echo "FINDING purity.float $name (floating-point runtime call in $obj)"
      bad=1
    else
      echo "FINDING purity.import $name (undefined in $obj)"
      bad=1
    fi
  done
  [ "$bad" = 0 ]
}

# purity_sections_macho OBJ [EXTRA_REGEX]
# Section allowlist for a plain Mach-O object. EXTRA_REGEX (optional, matched against SEG,SECT) adds
# further read-only sections; only the facade passes one. Parses `size -m` lines of the exact form
#   <TAB>Section (__TEXT, __text): 1964
#   <TAB>Section (__DATA, __bss): 4 (zerofill)
purity_sections_macho() {
  local obj=$1 extra=${2:-} out com name bad=0
  out=$(size -m "$obj" 2>/dev/null | awk -v extra="$extra" -v allow="$PURITY_MACHO_SECTIONS" '
    /^[ \t]*Section \(/ {
      line = $0
      sub(/^[ \t]*Section \(/, "", line)
      n = index(line, ")")
      key = substr(line, 1, n - 1)
      gsub(/ /, "", key)
      rest = substr(line, n + 1)
      sub(/^:[ \t]*/, "", rest)
      size = rest + 0
      print "SEC " key " " size
      if (size > 0 && key !~ allow && (extra == "" || key !~ extra)) print "FINDING purity.section " key " (" size " bytes, not on the section allowlist)"
    }')
  printf '%s\n' "$out" | grep '^SEC ' | sed 's/^SEC /purity: section /'
  if printf '%s\n' "$out" | grep -q '^FINDING '; then
    printf '%s\n' "$out" | grep '^FINDING '
    bad=1
  fi
  # A tentative definition (`int g;`) becomes a common symbol, which owns no section in `size -m`.
  com=$(nm "$obj" 2>/dev/null | awk '$2 == "C" { print $3 }')
  for name in $com; do
    echo "FINDING purity.section __common ${name#_} (common symbol: mutable global state in $obj)"
    bad=1
  done
  [ "$bad" = 0 ]
}

# purity_sections_elf OBJ
# Section allowlist (llvm-size -A) plus COMMON symbols (llvm-nm) for an x86_64 ELF object.
purity_sections_elf() {
  local obj=$1 out com bad=0
  out=$("$PURITY_LLVM/llvm-size" -A "$obj" 2>/dev/null | awk -v allow="$PURITY_ELF_SECTIONS" '
    NF == 3 && $1 ~ /^[.]/ {
      print "SEC " $1 " " $2
      if ($2 + 0 > 0 && $1 !~ allow) print "FINDING purity.section " $1 " (" $2 " bytes, not on the section allowlist)"
    }')
  printf '%s\n' "$out" | grep '^SEC ' | sed 's/^SEC /purity: section /'
  if printf '%s\n' "$out" | grep -q '^FINDING '; then
    printf '%s\n' "$out" | grep '^FINDING '
    bad=1
  fi
  com=$("$PURITY_LLVM/llvm-nm" "$obj" 2>/dev/null | awk '$2 == "C" { print $3 }')
  if [ -n "$com" ]; then
    for name in $com; do echo "FINDING purity.section COMMON $name (common symbol in $obj)"; done
    bad=1
  fi
  [ "$bad" = 0 ]
}

# purity_mnemonics OBJ TOOL: one mnemonic per line, from `TOOL -d`. Works for Apple's /usr/bin/objdump
# and llvm-objdump (both print `ADDR: BYTES<TAB>mnemonic<TAB>operands`). Symbol label lines never match.
purity_mnemonics() {
  "$2" -d "$1" 2>/dev/null | awk -F'\t' '/^[ ]*[0-9a-f]+:/ { split($2, a, " "); if (a[1] != "") print a[1] }'
}

# purity_opcodes OBJ TOOL
# Flags system-register and syscall mnemonics (mrs, msr, svc on arm64; rdtsc, syscall on x86_64).
purity_opcodes() {
  local m bad=0
  for m in $(purity_mnemonics "$1" "$2" | sort -u); do
    if printf '%s\n' "$m" | grep -qE "$PURITY_OPCODES"; then
      echo "FINDING purity.opcode $m (privileged or host-reaching instruction in $1)"
      bad=1
    fi
  done
  [ "$bad" = 0 ]
}

# purity_float_elf OBJ
# x86_64 scalar SSE floating-point instructions in the object (a float the compiler did not turn into
# a libcall). An undefined soft-float runtime name is reported by purity_undefined.
purity_float_elf() {
  local m bad=0
  for m in $(purity_mnemonics "$1" "$PURITY_OBJDUMP" | sort -u); do
    if printf '%s\n' "$m" | grep -qE "$PURITY_SSE_FLOAT"; then
      echo "FINDING purity.float $m (scalar floating-point instruction in $1)"
      bad=1
    fi
  done
  [ "$bad" = 0 ]
}

# purity_tokens SRC_DIR
# Readable source-level hints only. They explain a finding to a human and are never the control: a
# macro or an include can hide every one of these words (D-32). Always returns 0.
purity_tokens() {
  local src=$1 f tok pat
  for f in "$src"/*.c "$src"/*.h; do
    [ -f "$f" ] || continue
    for tok in fopen 'time(' pthread asm __asm__ __builtin_readcyclecounter; do
      case "$tok" in
        'time(') pat='(^|[^A-Za-z0-9_])time[[:space:]]*[(]' ;;
        pthread) pat='(^|[^A-Za-z0-9_])pthread[A-Za-z0-9_]*' ;;
        *)       pat="(^|[^A-Za-z0-9_])$tok([^A-Za-z0-9_]|\$)" ;;
      esac
      grep -nE "$pat" "$f" 2>/dev/null | while IFS= read -r hit; do
        echo "NOTE banned-token $f:${hit%%:*} $tok"
      done
    done
  done
  return 0
}

# purity_residual: the named hole that object inspection cannot close (written into every check log).
purity_residual() {
  echo "NOTE residual: object inspection cannot see behaviour hidden behind const function-pointer tables that point at allowlisted imports, or instructions that are not in the mnemonic list (mrs msr svc rdtsc rdtscp syscall sysenter)"
}
