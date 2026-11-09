#!/bin/bash
# checks/rust-purity-mutations.sh - every Rust purity layer must detect its own violation class (D-30, D-31).
# Mirrors checks/core-purity-mutations.sh. For each mutation the script copies rs/ into a fresh mktemp root,
# plants ONE violation in the copy's xkq-core, runs the REAL checks/rust-purity.sh on it with --root, --core-only
# and its own --target-tag NAME (cargo output lands in CHECK_OUT/cargo-target/purity-NAME, never in the copy or in
# the live rs/), and requires exit 1 plus a `FINDING TOKEN` line with the expected token:
#   unsafe-block   an unsafe block in the core            rust.unsafe     (forbid(unsafe_code))
#   float          a function multiplying two f64         rust.clippy     (clippy::float_arithmetic)
#   atomic-static  a static AtomicU32                     rust.clippy     (clippy::disallowed_types, rs/clippy.toml)
#   std-import     `extern crate std;`                    rust.core-wasm  (wasm32v1-none has no std)
#   static-mut     a static mut touched in a function     rust.unsafe     (touching it needs unsafe)
#   dependency     a path dependency added to xkq-core    rust.core-deps  (cargo metadata)
# Prints `MUTATION NAME detected TOKEN` or `MUTATION NAME undetected ...`; any undetected mutation exits 1 with
# `FAIL-REASON: mutations.undetected`. `--control` runs one extra mutation `none` (a harmless const) that claims
# the rust.clippy token; the harness must report it undetected and fail with mutations.undetected.
# Exit 2 when the pinned toolchain is absent. Stock macOS bash 3.2.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: rust-purity-mutations.sh [--control]" >&2; exit 2 ;;
esac

if [ ! -x "$ROOT/.toolchain/cargo/bin/cargo" ]; then
  echo "ENV: the pinned Rust toolchain is not installed under .toolchain/ (no Rust toolchain is ever auto-installed)" >&2
  echo "run: /bin/bash scripts/bootstrap-rust.sh" >&2
  exit 2
fi
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2

D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-rustmut.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

# plant NAME RS : write the planted violation for NAME into the copy of rs/ at RS.
plant() {
  local lib="$2/core/src/lib.rs"
  case "$1" in
    unsafe-block)
      printf '\npub fn purity_plant_unsafe() -> u8 {\n    unsafe { core::mem::zeroed() }\n}\n' >> "$lib" ;;
    float)
      printf '\npub fn purity_plant_mul(a: f64, b: f64) -> f64 {\n    a * b\n}\n' >> "$lib" ;;
    atomic-static)
      printf '\nuse core::sync::atomic::AtomicU32;\npub static PURITY_PLANT_ATOMIC: AtomicU32 = AtomicU32::new(0);\n' >> "$lib" ;;
    std-import)
      printf '\nextern crate std;\n' >> "$lib" ;;
    static-mut)
      printf '\nstatic mut PURITY_PLANT_GLOBAL: u32 = 0;\npub fn purity_plant_bump() -> u32 {\n    unsafe {\n        PURITY_PLANT_GLOBAL += 1;\n        PURITY_PLANT_GLOBAL\n    }\n}\n' >> "$lib" ;;
    dependency)
      mkdir -p "$2/purity-dep/src" || exit 2
      printf '[package]\nname = "purity-dep"\nversion = "0.0.0"\nedition = "2024"\npublish = false\n' > "$2/purity-dep/Cargo.toml"
      printf '#![no_std]\n' > "$2/purity-dep/src/lib.rs"
      printf '\n[dependencies]\npurity-dep = { path = "../purity-dep" }\n' >> "$2/core/Cargo.toml" ;;
    none)
      printf '\npub const PURITY_NONE_TABLE: [u8; 4] = [1, 2, 3, 4];\n' >> "$lib" ;;
  esac
}

expect() {  # expect NAME : the token that must appear as a FINDING
  case "$1" in
    unsafe-block|static-mut) echo rust.unsafe ;;
    float|atomic-static|none) echo rust.clippy ;;
    std-import) echo rust.core-wasm ;;
    dependency) echo rust.core-deps ;;
  esac
}

BAD=0
run_mutation() {
  local name=$1 tok root log rc
  tok=$(expect "$name")
  root="$D/$name/root"
  log="$D/$name/run.log"
  mkdir -p "$root" || exit 2
  cp -R "$ROOT/rs" "$root/rs" || exit 2
  rm -rf "$root/rs/target"
  plant "$name" "$root/rs"
  CHECK_OUT="$CHECK_OUT" /bin/bash "$ROOT/checks/rust-purity.sh" --root "$root" --target-tag "$name" --core-only > "$log" 2>&1
  rc=$?
  rm -rf "$CHECK_OUT/cargo-target/purity-$name"
  if [ "$rc" = 1 ] && grep -q "^FINDING $tok " "$log"; then
    echo "MUTATION $name detected $tok"
  else
    echo "MUTATION $name undetected (rust-purity exit $rc; expected finding $tok; log $log)"
    grep -E 'FINDING|FAIL-REASON' "$log" | sed 's/^/  | /'
    BAD=1
  fi
}

if [ "$CONTROL" = 1 ]; then
  run_mutation none
else
  for m in unsafe-block float atomic-static std-import static-mut dependency; do
    run_mutation "$m"
  done
fi

if [ "$BAD" != 0 ]; then
  echo "FAIL-REASON: mutations.undetected a planted violation was not caught by its Rust purity layer"
  exit 1
fi
echo "rust-purity-mutations: every planted violation class was caught by its layer"
