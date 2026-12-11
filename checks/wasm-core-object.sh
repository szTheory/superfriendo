#!/bin/bash
# checks/wasm-core-object.sh - the core also builds for a second, non-host target and is import-free
# there (D-08 C side, D-30, D-37b; research flag 9). Compiles DIR/c/core/*.c with Homebrew llvm@21
#   --target=wasm32 -mcpu=mvp -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem RESOURCE_DIR/include -fwrapv -O2 -c
# (-mcpu=mvp matches Rust wasm32v1-none: with bulk-memory on, a memcpy would become memory.copy and hide).
# D-08 decision rule, NO allowlist: `llvm-nm -u` on the object must print NOTHING. Any printed name, such as
# a compiler-emitted memcpy/memset call, __stack_pointer or __indirect_function_table, is
# `FINDING wasm.import NAME` and `FAIL-REASON: wasm.import NAME`. The core keeps this true by its codegen rules
# (c/core/l0_core.h: no aggregate copies, no address-taken locals, no function pointers, explicit loops).
# Supplementary pass (when node runs): WebAssembly.Module.imports of the same object must hold no function,
# global or table import. Its one entry env.__linear_memory (kind memory) is printed as an unlinked-object
# placeholder, not a host import: every relocatable wasm object carries it (research correction 9). This
# pass is never the D-08 decision rule.
# This also doubles as the LP64-assumption lint (D-37b): a different pointer width changes the object.
#   --root DIR   read DIR/c/core instead of the repo (used by the controls)
#   --control    two plants, each in a fresh mktemp copy of c/core run through this script with --root:
#                memset     a variable-length __builtin_memset (mvp codegen must emit a memset call)
#                host-call  a call to an extern-declared, undefined host function
#                prints `CONTROL NAME detected|undetected`; exit 1 with FAIL-REASON: wasm.import only when
#                both are detected, else FAIL-REASON: wasm.plant-undetected.
# Exit 2: environment problem (missing llvm@21 prints `brew install llvm@21`).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
SRCROOT=$ROOT
while [ $# -gt 0 ]; do
  case "$1" in
    --control) CONTROL=1 ;;
    --root) [ $# -ge 2 ] || { echo "usage: wasm-core-object.sh [--root DIR] [--control]" >&2; exit 2; }
            shift; SRCROOT=$1 ;;
    *) echo "usage: wasm-core-object.sh [--root DIR] [--control]" >&2; exit 2 ;;
  esac
  shift
done

# shellcheck source=scripts/lib/purity.sh
. "$ROOT/scripts/lib/purity.sh" || exit 2
purity_need_llvm || exit 2
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2

D=""
cleanup() { [ -z "$D" ] || rm -rf "$D"; }
trap cleanup EXIT

if [ "$CONTROL" = 1 ]; then
  D=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-wasm.XXXXXX") || exit 2
  UNDETECTED=0
  # control NAME EXPECTED_NAME: plant into a fresh copy, run this script on it, require exit 1 naming EXPECTED_NAME.
  control() {
    local name=$1 want=$2 rc
    mkdir -p "$D/$name/root/c" "$D/$name/out" || exit 2
    cp -R "$ROOT/c/core" "$D/$name/root/c/core" || exit 2
    cp -R "$ROOT/c/apu" "$D/$name/root/c/apu" || exit 2   # sys.c includes ../apu/*.c (plan 07-07)
    chmod -R u+w "$D/$name/root/c/core" || exit 2
    case "$name" in
      memset)
        echo 'void wasm_plant_fill(unsigned char *p, unsigned long n) { __builtin_memset(p, 0, n); }' > "$D/$name/root/c/core/wasm_plant.c" ;;
      host-call)
        {
          echo 'extern int wasm_plant_host_open(const char *path);'
          echo 'int wasm_plant_call(void) { return wasm_plant_host_open("x"); }'
        } > "$D/$name/root/c/core/wasm_plant.c" ;;
    esac
    CHECK_OUT="$D/$name/out" /bin/bash "$0" --root "$D/$name/root" > "$D/$name/run.log" 2>&1
    rc=$?
    if [ "$rc" = 1 ] && grep -qx "FAIL-REASON: wasm.import $want" "$D/$name/run.log"; then
      echo "CONTROL $name detected ($want)"
    else
      echo "CONTROL $name undetected (wasm-core-object exit $rc, expected FAIL-REASON: wasm.import $want)"
      sed 's/^/  | /' "$D/$name/run.log"
      UNDETECTED=1
    fi
  }
  control memset memset
  control host-call wasm_plant_host_open
  if [ "$UNDETECTED" = 0 ]; then
    echo "FAIL-REASON: wasm.import both planted imports were caught"
    exit 1
  fi
  echo "FAIL-REASON: wasm.plant-undetected a planted wasm import was not caught"
  exit 1
fi

CORE="$SRCROOT/c/core"
[ -d "$CORE" ] || { echo "ENV: $CORE is not a directory" >&2; exit 2; }
RD=$("$PURITY_LLVM/clang" -print-resource-dir) || { echo "ENV: llvm@21 clang -print-resource-dir failed" >&2; exit 2; }
W="$CHECK_OUT/purity/wasm"
rm -rf "$W"
mkdir -p "$W" || exit 2
FINDINGS="$W/wasm.findings"
: > "$FINDINGS"

N=0
for f in "$CORE"/*.c; do
  [ -f "$f" ] || continue
  N=$((N + 1))
  o="$W/$(basename "$f" .c).o"
  echo "wasm-core-object: $PURITY_LLVM/clang --target=wasm32 -mcpu=mvp -std=c17 -ffreestanding -fno-builtin -nostdinc -isystem $RD/include -fwrapv -O2 -c $f -o $o"
  if ! "$PURITY_LLVM/clang" --target=wasm32 -mcpu=mvp -std=c17 -ffreestanding -fno-builtin -nostdinc \
       -isystem "$RD/include" -fwrapv -O2 -c "$f" -o "$o" 2> "$o.log"; then
    sed 's/^/  | /' "$o.log"
    echo "FAIL-REASON: wasm.compile $f does not compile for wasm32 (-mcpu=mvp)"
    exit 1
  fi
  # D-08 decision rule: llvm-nm -u prints nothing, and nothing is allowlisted.
  echo "wasm-core-object: llvm-nm -u $o"
  "$PURITY_LLVM/llvm-nm" -u "$o" > "$o.nm-u" 2>&1
  while IFS= read -r line; do
    [ -n "$line" ] || continue
    name=$(printf '%s\n' "$line" | awk '{ print $NF }')
    echo "FINDING wasm.import $name (undefined in $o)"
    echo "FINDING wasm.import $name" >> "$FINDINGS"
  done < "$o.nm-u"
  [ -s "$o.nm-u" ] || echo "wasm-core-object: llvm-nm -u printed nothing for $o (import-free)"
done
[ "$N" -gt 0 ] || { echo "FAIL-REASON: wasm.compile no .c files in $CORE"; exit 1; }

# Supplementary pass: WebAssembly.Module.imports (never the D-08 rule).
if command -v node >/dev/null 2>&1 && node -e 'process.exit(typeof WebAssembly === "object" ? 0 : 1)' >/dev/null 2>&1; then
  for o in "$W"/*.o; do
    [ -f "$o" ] || continue
    node -e '
      const fs = require("fs");
      const m = new WebAssembly.Module(fs.readFileSync(process.argv[1]));
      for (const i of WebAssembly.Module.imports(m)) console.log(i.module + "." + i.name + " " + i.kind);
    ' "$o" > "$o.imports" 2> "$o.imports.err" || { echo "FAIL-REASON: wasm.compile node could not load $o as a WebAssembly module"; sed 's/^/  | /' "$o.imports.err"; exit 1; }
    while IFS= read -r line; do
      [ -n "$line" ] || continue
      case "$line" in
        'env.__linear_memory memory')
          echo "NOTE unlinked-object memory placeholder (not a host import): $line" ;;
        *)
          name=${line%% *}
          echo "FINDING wasm.import $name ($line, WebAssembly.Module.imports of $o)"
          echo "FINDING wasm.import $name" >> "$FINDINGS" ;;
      esac
    done < "$o.imports"
  done
  echo "wasm-core-object: node WebAssembly.Module.imports pass done (supplementary, not the D-08 rule)"
else
  echo "NOTE node absent: import check by llvm-nm only"
fi

if [ -s "$FINDINGS" ]; then
  FIRST=$(head -n 1 "$FINDINGS" | awk '{ print $2 " " $3 }')
  echo "FAIL-REASON: $FIRST"
  exit 1
fi
echo "wasm-core-object: the wasm32 -mcpu=mvp core object has no imports (llvm-nm -u empty)"
