#!/bin/bash
# checks/core-purity-mutations.sh - every purity layer must detect its own violation class (D-30).
# The unchanged core is checked once, then each self-contained planted translation unit
# goes through the same complete detector in its own fresh mktemp root.
# No baseline object is cached or substituted for a planted object. Recompiling the
# identical core beside every independent plant adds no detector coverage.
# For each mutation the script writes ONE planted violation
# in its isolated source root, runs the REAL checks/core-purity.sh with --root (own CHECK_OUT),
# and requires exit 1 plus a finding with the expected token from the expected layer on every object
# format that the host runs: both formats on Darwin, x86_64 ELF only on Linux (checks/core-purity.sh
# skips the Mach-O block there; the macOS release gate owns it):
#   import         extern file-open call                        purity.import  (undefined)
#   mutable-global external-linkage int written by a function   purity.section (sections)
#   thread-local   _Thread_local counter                        purity.section (sections)
#   float          function multiplying two doubles             purity.float-compile (arm64 compile
#                                                               error) and purity.float (ELF soft-float
#                                                               __muldf3 libcall; the ELF compile is also
#                                                               -mgeneral-regs-only)
#   float-asm      raw-byte scalar FP opcode in inline asm     purity.float (ELF only: the bytes survive
#                  (x86_64 addsd, empty on arm64)              -mgeneral-regs-only, which stops every
#                                                               compiler-emitted SSE form; the positive
#                                                               control for the elf-float layer)
#   inline-asm     system-register / timestamp read in asm      purity.opcode  (mrs on arm64, rdtsc on x86_64)
#   cycle-counter  __builtin_readcyclecounter call              purity.opcode  (both)
#   fn-table       const array of function pointers called      purity.section (ELF only: the table needs
#                  through it                                   relocations, `.data.rel.ro`; Mach-O allows
#                                                               `__DATA,__const`, so no Mach-O finding)
#   cross-file-call extern call of an superfriendo_core_ name defined in  purity.import  (undefined);
#                  another translation unit                     the unity root keeps every file self-contained
#   entropy-call   extern getentropy call                       purity.import  (undefined)
#   clock-call     extern clock_gettime call                    purity.import  (undefined)
#   rdrand         x86-64 inline rdrand (empty function on      purity.opcode  (ELF only; the arm64 build
#                  other targets)                               of the same file is an empty function)
#   date-time-macro function returning __DATE__                 purity.compile (both: -Werror=date-time)
#   seed-stored    struct with a field named by the bare        purity.seed-stored (source-seed layer; the
#                  identifier seed, in a new core file          source-text rule of D-27)
# Mutations run concurrently (min(4, ncpu) jobs per batch, each in its own temp root) and their reports are
# printed afterwards in table order, so the output is deterministic (plan 02-14 lane budget).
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
HOST_OS=$(uname -s 2>/dev/null) || HOST_OS=unknown

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: core-purity-mutations.sh [--control]" >&2; exit 2 ;;
esac

D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-mutations.XXXXXX") || exit 2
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
    float-asm)
      {
        echo '#if defined(__x86_64__)'
        echo 'void purity_plant_asm_float(void) { __asm__ volatile(".byte 0xF2, 0x0F, 0x58, 0xC1"); }'
        echo '#endif'
      } > "$2" ;;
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
        echo 'extern unsigned superfriendo_core_bus_cost(void);'
        echo 'unsigned purity_cross_call(void) { return superfriendo_core_bus_cost(); }'
      } > "$2" ;;
    entropy-call)
      {
        echo 'extern int getentropy(void *buf, unsigned long n);'
        echo 'int purity_plant_entropy(void *b) { return getentropy(b, 8ul); }'
      } > "$2" ;;
    clock-call)
      {
        echo 'extern int clock_gettime(int id, void *ts);'
        echo 'int purity_plant_clock(void *ts) { return clock_gettime(1, ts); }'
      } > "$2" ;;
    rdrand)
      {
        echo '#if defined(__x86_64__)'
        echo 'unsigned long purity_plant_rdrand(void) { unsigned long v; __asm__ volatile("rdrand %0" : "=r"(v)); return v; }'
        echo '#else'
        echo 'unsigned long purity_plant_rdrand(void) { return 0ul; }'
        echo '#endif'
      } > "$2" ;;
    date-time-macro)
      echo 'const char *purity_plant_stamp(void) { return __DATE__; }' > "$2" ;;
    seed-stored)
      {
        echo 'struct purity_plant_state {'
        echo '  unsigned long long seed;'
        echo '};'
        echo 'unsigned long long purity_plant_read(const struct purity_plant_state *p) { return p->seed; }'
      } > "$2" ;;
    none)
      {
        echo 'static const unsigned char purity_none_table[4] = {1, 2, 3, 4};'
        echo 'unsigned char purity_none_get(unsigned i) { return purity_none_table[i & 3u]; }'
      } > "$2" ;;
  esac
}

# expect NAME: the layer:token pairs that must appear (a layer is the label core-purity.sh prefixes).
# The ELF pairs run on every host; the Mach-O pairs are added only on Darwin, where that block runs.
expect() {
  local pairs
  case "$1" in
    import)         pairs='elf-undefined:purity.import' ;;
    mutable-global) pairs='elf-sections:purity.section' ;;
    thread-local)   pairs='elf-sections:purity.section' ;;
    float)          pairs='elf-undefined:purity.float' ;;
    float-asm)      pairs='elf-float:purity.float' ;;
    inline-asm)     pairs='elf-opcodes:purity.opcode' ;;
    cycle-counter)  pairs='elf-opcodes:purity.opcode' ;;
    fn-table)       pairs='elf-sections:purity.section' ;;
    cross-file-call) pairs='elf-undefined:purity.import' ;;
    entropy-call)   pairs='elf-undefined:purity.import' ;;
    clock-call)     pairs='elf-undefined:purity.import' ;;
    rdrand)         pairs='elf-opcodes:purity.opcode' ;;
    date-time-macro) pairs='elf-compile:purity.compile' ;;
    seed-stored)    pairs='source-seed:purity.seed-stored' ;;
    none)           pairs='elf-sections:purity.section' ;;
  esac
  [ "$HOST_OS" = Darwin ] || { echo "$pairs"; return 0; }
  case "$1" in
    import|cross-file-call|entropy-call|clock-call) pairs="macho-undefined:purity.import $pairs" ;;
    mutable-global|thread-local) pairs="macho-sections:purity.section $pairs" ;;
    float) pairs="macho-compile:purity.float-compile $pairs" ;;
    inline-asm|cycle-counter) pairs="macho-opcodes:purity.opcode $pairs" ;;
    date-time-macro) pairs="macho-compile:purity.compile $pairs" ;;
    none) pairs='macho-sections:purity.section' ;;
  esac
  echo "$pairs"
}

BAD=0
# run_mutation NAME: runs one mutation in its own temp root and writes its report lines to
# "$D/NAME/report.txt" (and an empty file "$D/NAME/bad" when undetected), so mutations can run
# concurrently and still print in table order.
run_mutation() {
  local name=$1 pairs pair label tok root log rc missing="" tokens="" rep
  pairs=$(expect "$name")
  root="$D/$name/root"
  log="$D/$name/run.log"
  rep="$D/$name/report.txt"
  mkdir -p "$root/c" "$D/$name/out" || exit 2
  mkdir -p "$root/c/core" || exit 2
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
    echo "MUTATION $name detected$tokens" > "$rep"
  else
    {
      echo "MUTATION $name undetected (core-purity exit $rc; expected finding(s) missing:${missing:- none}; log $log)"
      grep -E 'FINDING|FAIL-REASON' "$log" | sed 's/^/  | /'
    } > "$rep"
    : > "$D/$name/bad"
  fi
}

# run_all NAME...: bounded concurrency (min(4, hw.ncpu) jobs, batches), reports in the given order.
run_all() {
  local ncpu jobs n=0 name
  ncpu=$(sysctl -n hw.ncpu 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)
  case "$ncpu" in ''|*[!0-9]*) ncpu=1 ;; esac
  jobs=4
  [ "$ncpu" -ge "$jobs" ] || jobs=$ncpu
  for name in "$@"; do
    mkdir -p "$D/$name" || exit 2
    run_mutation "$name" &
    n=$((n + 1))
    if [ "$n" -ge "$jobs" ]; then wait; n=0; fi
  done
  wait
  for name in "$@"; do
    cat "$D/$name/report.txt" 2>/dev/null || { echo "MUTATION $name undetected (no report)"; : > "$D/$name/bad"; }
    [ ! -f "$D/$name/bad" ] || BAD=1
  done
}

# First prove the actual, unchanged core passes; an unrelated baseline defect must
# not be mistaken for successful detection of one of the planted violations.
CHECK_OUT="$D/baseline-out" /bin/bash "$ROOT/checks/core-purity.sh" > "$D/baseline.log" 2>&1
BASE_RC=$?
if [ "$BASE_RC" != 0 ]; then
  cat "$D/baseline.log"
  echo "FAIL-REASON: mutations.baseline the unchanged core failed purity (exit $BASE_RC)"
  exit 1
fi

if [ "$CONTROL" = 1 ]; then
  run_all none
else
  run_all import mutable-global thread-local float float-asm inline-asm cycle-counter fn-table cross-file-call entropy-call clock-call rdrand date-time-macro seed-stored
fi

if [ "$BAD" != 0 ]; then
  echo "FAIL-REASON: mutations.undetected a planted violation was not caught by its purity layer"
  exit 1
fi
echo "core-purity-mutations: every planted violation class was caught by its layer"
