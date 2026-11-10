#!/bin/bash
# checks/core-purity-mutations.sh - every purity layer must detect its own violation class (D-30).
# For each mutation the script copies c/core into a fresh mktemp root, writes ONE planted violation
# into a new file of that copy, runs the REAL checks/core-purity.sh on it with --root (own CHECK_OUT),
# and requires exit 1 plus a finding with the expected token from the expected layer on BOTH object
# formats where the violation exists on both:
#   import         extern file-open call                        purity.import  (Mach-O and ELF undefined)
#   mutable-global external-linkage int written by a function   purity.section (Mach-O and ELF sections)
#   thread-local   _Thread_local counter                        purity.section (Mach-O and ELF sections)
#   float          function multiplying two doubles             purity.float-compile (arm64 compile
#                                                               error) and purity.float (ELF SSE)
#   inline-asm     system-register / timestamp read in asm      purity.opcode  (mrs on arm64, rdtsc on x86_64)
#   cycle-counter  __builtin_readcyclecounter call              purity.opcode  (both)
#   fn-table       const array of function pointers called      purity.section (ELF only: the table needs
#                  through it                                   relocations, `.data.rel.ro`; Mach-O allows
#                                                               `__DATA,__const`, so no Mach-O finding)
#   cross-file-call extern call of an xkq_core_ name defined in  purity.import  (Mach-O and ELF undefined);
#                  another translation unit                     the unity root keeps every file self-contained
# Prints `MUTATION NAME detected TOKENS` or `MUTATION NAME undetected ...`; any undetected or
# wrong-token mutation exits 1 with `FAIL-REASON: mutations.undetected`.
# `--control` runs one extra mutation `none` (a harmless const table) that claims the section token;
# the harness must report it undetected and fail with mutations.undetected (proves the harness is not
# vacuous when a planted change is not caught).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: core-purity-mutations.sh [--control]" >&2; exit 2 ;;
esac

D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-mutations.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# plant NAME FILE: write the planted violation for NAME into FILE.
plant() {
  case "$1" in
    import)
      {
        echo 'extern void *fopen(const char *path, const char *mode);'
        echo 'void *purity_plant_open(const char *p) { return fopen(p, "r"); }'
      } > "$2" ;;
    mutable-global)
      {
        echo 'int purity_plant_global;'
        echo 'int purity_plant_bump(void) { purity_plant_global += 1; return purity_plant_global; }'
      } > "$2" ;;
    thread-local)
      {
        echo '_Thread_local int purity_plant_tls;'
        echo 'int purity_plant_tls_bump(void) { purity_plant_tls += 1; return purity_plant_tls; }'
      } > "$2" ;;
    float)
      echo 'double purity_plant_mul(double a, double b) { return a * b; }' > "$2" ;;
    inline-asm)
      {
        echo '#if defined(__aarch64__)'
        echo 'unsigned long purity_plant_asm(void) { unsigned long v; __asm__ volatile("mrs %0, cntvct_el0" : "=r"(v)); return v; }'
        echo '#elif defined(__x86_64__)'
        echo 'unsigned long purity_plant_asm(void) { unsigned int lo; unsigned int hi; __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi)); return ((unsigned long)hi << 32) | lo; }'
        echo '#endif'
      } > "$2" ;;
    cycle-counter)
      echo 'unsigned long purity_plant_cycles(void) { return (unsigned long)__builtin_readcyclecounter(); }' > "$2" ;;
    fn-table)
      {
        echo 'static unsigned purity_fn_a(unsigned x) { return x + 1u; }'
        echo 'static unsigned purity_fn_b(unsigned x) { return x + 2u; }'
        echo 'unsigned (*const purity_fn_table[2])(unsigned) = {purity_fn_a, purity_fn_b};'
        echo 'unsigned purity_fn_call(unsigned i, unsigned x) { return purity_fn_table[i & 1u](x); }'
      } > "$2" ;;
    cross-file-call)
      {
        echo 'extern unsigned xkq_core_bus_cost(void);'
        echo 'unsigned purity_cross_call(void) { return xkq_core_bus_cost(); }'
      } > "$2" ;;
    none)
      {
        echo 'static const unsigned char purity_none_table[4] = {1, 2, 3, 4};'
        echo 'unsigned char purity_none_get(unsigned i) { return purity_none_table[i & 3u]; }'
      } > "$2" ;;
  esac
}

# expect NAME: the layer:token pairs that must appear (a layer is the label core-purity.sh prefixes).
expect() {
  case "$1" in
    import)         echo 'macho-undefined:purity.import elf-undefined:purity.import' ;;
    mutable-global) echo 'macho-sections:purity.section elf-sections:purity.section' ;;
    thread-local)   echo 'macho-sections:purity.section elf-sections:purity.section' ;;
    float)          echo 'macho-compile:purity.float-compile elf-float:purity.float' ;;
    inline-asm)     echo 'macho-opcodes:purity.opcode elf-opcodes:purity.opcode' ;;
    cycle-counter)  echo 'macho-opcodes:purity.opcode elf-opcodes:purity.opcode' ;;
    fn-table)       echo 'elf-sections:purity.section' ;;
    cross-file-call) echo 'macho-undefined:purity.import elf-undefined:purity.import' ;;
    none)           echo 'macho-sections:purity.section' ;;
  esac
}

BAD=0
run_mutation() {
  local name=$1 pairs pair label tok root log rc missing="" tokens=""
  pairs=$(expect "$name")
  root="$D/$name/root"
  log="$D/$name/run.log"
  mkdir -p "$root/c" "$D/$name/out" || exit 2
  cp -R "$ROOT/c/core" "$root/c/core" || exit 2
  plant "$name" "$root/c/core/purity_mutation_$(printf '%s' "$name" | tr -c 'A-Za-z0-9\n' '_').c"
  CHECK_OUT="$D/$name/out" /bin/bash "$ROOT/checks/core-purity.sh" --root "$root" > "$log" 2>&1
  rc=$?
  for pair in $pairs; do
    label=${pair%%:*}
    tok=${pair#*:}
    if grep -qF "[$label] FINDING $tok " "$log"; then
      tokens="$tokens $tok(${label%%-*})"
    else
      missing="$missing $pair"
    fi
  done
  if [ "$rc" = 1 ] && [ -z "$missing" ]; then
    echo "MUTATION $name detected$tokens"
  else
    echo "MUTATION $name undetected (core-purity exit $rc; expected finding(s) missing:${missing:- none}; log $log)"
    grep -E 'FINDING|FAIL-REASON' "$log" | sed 's/^/  | /'
    BAD=1
  fi
}

if [ "$CONTROL" = 1 ]; then
  run_mutation none
else
  for m in import mutable-global thread-local float inline-asm cycle-counter fn-table cross-file-call; do
    run_mutation "$m"
  done
fi

if [ "$BAD" != 0 ]; then
  echo "FAIL-REASON: mutations.undetected a planted violation was not caught by its purity layer"
  exit 1
fi
echo "core-purity-mutations: every planted violation class was caught by its layer"
