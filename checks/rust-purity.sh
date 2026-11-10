#!/bin/bash
# checks/rust-purity.sh - the Rust core is held to the same host-independence bar as the C17 core (D-30, D-31;
# COR-01 Rust variant). Lane tracer-rust only. Every cargo command sources scripts/lib/rust-env.sh (pinned toolchain
# from any cwd) and runs with CARGO_TARGET_DIR set to an absolute directory under CHECK_OUT, so nothing is ever
# built into rs/ or the source tree. Each command is echoed as `+ CARGO_TARGET_DIR=ABS cargo ...`.
# Layers (each failing layer prints one `FINDING TOKEN detail` line, all layers run):
#   rust.core-deps   `cargo metadata --format-version 1 --locked --offline`: package xkq-core has an EMPTY dependency
#                    list and only a lib target (no custom-build, no proc-macro; the integration-test target is
#                    allowed), and no package in the workspace comes from a registry or git source. A metadata
#                    failure (for example a lock file that no longer matches the manifests) is also this token.
#   rust.core-wasm   `cargo build -p xkq-core --target wasm32v1-none` (no std target: any std use fails to build)
#   rust.clippy      `cargo clippy -p xkq-core -- -D warnings -D clippy::float_arithmetic -D clippy::disallowed_types`
#                    (rs/clippy.toml bans every core::sync::atomic::Atomic* type) and `cargo clippy --workspace
#                    --all-targets -- -D warnings`
#   rust.fmt         `cargo fmt --all --check`
#   rust.test        `cargo test -p xkq-core`
#   rust.unsafe      any failing layer whose compiler output names the unsafe_code lint (the core has
#                    #![forbid(unsafe_code)]; this also covers a `static mut` that must be touched through unsafe)
#   rust.facade-build the release facade staticlib does not build
# The release facade staticlib is then listed with `nm`; the counts are RECORDED, never failed on:
#   SYMBOLS non_prefixed_global_defined=N total_global_defined=M distinct_non_prefixed=K external_undefined=U
# (nm is run with --no-llvm-bc: without it Apple's nm (LLVM 21) fails on the archive members that rustc 1.99.1 (LLVM 23)
# built and silently lists only the readable members, a large undercount; plan 01-16.)
# (global = nm -g --defined-only over the archive; external_undefined = nm -u names that no member of the archive
# defines, local or hidden included, i.e. what the consumer's link must still resolve)
# Options: --root DIR (source root holding rs/, default the repo), --target-tag NAME (cargo target subdirectory
# purity-NAME instead of purity; used by checks/rust-purity-mutations.sh), --core-only (skip the facade layers,
# used by the mutation harness), --control (adds a path dependency to xkq-core in a temp copy, tag `control`;
# must fail with rust.core-deps). Exit: 0 pass, 1 findings (one FAIL-REASON line), 2 environment.
# Stock macOS bash 3.2. Call it with /bin/bash.
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2
CHECK_OUT=${CHECK_OUT:-build/check/work}   # standalone default shared with the runner

SRC=$ROOT TAG="" CORE_ONLY=0 CONTROL=0
usage() { echo "usage: rust-purity.sh [--root DIR] [--target-tag NAME] [--core-only] [--control]" >&2; exit 2; }
while [ $# -gt 0 ]; do
  case "$1" in
    --root) [ $# -ge 2 ] || usage; SRC=$2; shift 2 ;;
    --target-tag) [ $# -ge 2 ] || usage; TAG=$2; shift 2 ;;
    --core-only) CORE_ONLY=1; shift ;;
    --control) CONTROL=1; shift ;;
    *) usage ;;
  esac
done
case "$TAG" in *[!A-Za-z0-9._-]*) echo "ENV: --target-tag must be [A-Za-z0-9._-]" >&2; exit 2 ;; esac

if [ ! -x "$ROOT/.toolchain/cargo/bin/cargo" ]; then
  echo "ENV: the pinned Rust toolchain is not installed under .toolchain/ (no Rust toolchain is ever auto-installed)" >&2
  echo "run: /bin/bash scripts/bootstrap-rust.sh" >&2
  exit 2
fi
mkdir -p "$CHECK_OUT" || exit 2
CHECK_OUT=$(cd "$CHECK_OUT" && pwd -P) || exit 2
SRC=$(cd "$SRC" 2>/dev/null && pwd -P) || { echo "ENV: --root is not a directory" >&2; exit 2; }

D=$(mktemp -d "${TMPDIR:-/tmp}/xkq-rustpurity.XXXXXX") || exit 2
trap 'rm -rf "$D"' EXIT

if [ "$CONTROL" = 1 ]; then   # a temp copy of rs/ whose core gains a path dependency
  TAG=control
  mkdir -p "$D/ctl" || exit 2
  cp -R "$SRC/rs" "$D/ctl/rs" || exit 2
  rm -rf "$D/ctl/rs/target"
  mkdir -p "$D/ctl/rs/purity-dep/src" || exit 2
  printf '[package]\nname = "purity-dep"\nversion = "0.0.0"\nedition = "2024"\npublish = false\n' > "$D/ctl/rs/purity-dep/Cargo.toml"
  printf '#![no_std]\n' > "$D/ctl/rs/purity-dep/src/lib.rs"
  printf '\n[dependencies]\npurity-dep = { path = "../purity-dep" }\n' >> "$D/ctl/rs/core/Cargo.toml"
  SRC="$D/ctl"
fi
M="$SRC/rs/Cargo.toml"
[ -f "$M" ] || { echo "ENV: $M is missing" >&2; exit 2; }

if [ -n "$TAG" ]; then SUB="purity-$TAG"; else SUB=purity; fi
CARGO_TARGET_DIR="$CHECK_OUT/cargo-target/$SUB"
mkdir -p "$CARGO_TARGET_DIR" || exit 2
# shellcheck source=scripts/lib/rust-env.sh
. "$ROOT/scripts/lib/rust-env.sh" || exit 2
[ -x "$CARGO_HOME/bin/cargo" ] || { echo "ENV: the pinned Rust toolchain is absent; run: /bin/bash scripts/bootstrap-rust.sh" >&2; exit 2; }
echo "rust-purity: source root $SRC, $(rustc --version), CARGO_TARGET_DIR=$CARGO_TARGET_DIR"

FINDINGS=""
finding() {  # finding TOKEN DETAIL
  echo "FINDING $1 $2"
  FINDINGS="$FINDINGS $1"
}
cg() {  # cg TOKEN LOG CARGO-ARGS... : echo and run one cargo command; on failure FINDING TOKEN (and rust.unsafe)
  local tok=$1 log=$D/$2.log
  shift 2
  echo "+ CARGO_TARGET_DIR=$CARGO_TARGET_DIR cargo $*"
  if cargo "$@" > "$log" 2>&1; then
    return 0
  fi
  tail -n 12 "$log" | sed 's/^/  | /'
  finding "$tok" "cargo $1 failed (log tail above)"
  if grep -q 'unsafe_code' "$log"; then finding rust.unsafe "the unsafe_code lint fired in the $1 output"; fi
  return 1
}

# --- rust.core-deps -------------------------------------------------------------------------------------
echo "+ CARGO_TARGET_DIR=$CARGO_TARGET_DIR cargo metadata --format-version 1 --locked --offline --manifest-path $M"
if ! cargo metadata --format-version 1 --locked --offline --manifest-path "$M" > "$D/meta.json" 2> "$D/meta.err"; then
  tail -n 8 "$D/meta.err" | sed 's/^/  | /'
  finding rust.core-deps "cargo metadata failed: the dependency list cannot be verified (a dependency makes the lock file stale)"
else
  SEG=$(awk '{ i = index($0, "{\"name\":\"xkq-core\",\"version\""); if (i == 0) { print "NOPKG"; exit }
               s = substr($0, i); j = index(s, "\"manifest_path\":"); print substr(s, 1, j - 1) }' "$D/meta.json")
  case "$SEG" in
    NOPKG|"") finding rust.core-deps "package xkq-core is not in the cargo metadata output" ;;
    *)
      case "$SEG" in
        *'"dependencies":[]'*) ;;
        *) finding rust.core-deps "package xkq-core has a non-empty dependency list" ;;
      esac
      KINDS=$(printf '%s' "$SEG" | grep -o '"kind":\["[a-z-]*"\]' | sort | uniq -c | tr -s ' ' | tr '\n' ';')
      BADKIND=$(printf '%s' "$SEG" | grep -o '"kind":\["[a-z-]*"\]' | grep -v -e '"kind":\["lib"\]' -e '"kind":\["test"\]' | head -n 1)
      NLIB=$(printf '%s' "$SEG" | grep -c -o '"kind":\["lib"\]')
      if [ -n "$BADKIND" ]; then finding rust.core-deps "package xkq-core has a target of kind $BADKIND (only lib, plus integration tests, is allowed)"; fi
      if [ "$NLIB" != 1 ]; then finding rust.core-deps "package xkq-core has $NLIB lib targets, expected exactly 1"; fi
      DEPS_EMPTY=no
      case "$SEG" in *'"dependencies":[]'*) DEPS_EMPTY=yes ;; esac
      echo "rust-purity: xkq-core dependencies empty=$DEPS_EMPTY target kinds:${KINDS:- none}" ;;
  esac
  if grep -q '"source":"' "$D/meta.json"; then
    finding rust.core-deps "a package in the workspace resolves from a registry or git source"
  fi
fi

# --- rust.core-wasm -------------------------------------------------------------------------------------
if cg rust.core-wasm wasm build --locked --offline --manifest-path "$M" -p xkq-core --target wasm32v1-none; then
  echo "rust-purity: wasm32v1-none build of xkq-core ok"
fi

# --- rust.clippy ----------------------------------------------------------------------------------------
cg rust.clippy clippy-core clippy --locked --offline --manifest-path "$M" -p xkq-core -- \
  -D warnings -D clippy::float_arithmetic -D clippy::disallowed_types && echo "rust-purity: clippy on xkq-core clean (-D warnings, float_arithmetic, disallowed_types)"
if [ "$CORE_ONLY" = 0 ]; then
  cg rust.clippy clippy-all clippy --locked --offline --manifest-path "$M" --workspace --all-targets -- -D warnings && echo "rust-purity: clippy on the whole workspace clean (-D warnings)"
fi

# --- rust.fmt and rust.test -----------------------------------------------------------------------------
cg rust.fmt fmt fmt --manifest-path "$M" --all --check && echo "rust-purity: rustfmt --check clean"
cg rust.test test test --locked --offline --manifest-path "$M" -p xkq-core && echo "rust-purity: cargo test -p xkq-core passed"

# --- facade staticlib: recorded, never failed on --------------------------------------------------------
if [ "$CORE_ONLY" = 0 ]; then
  if cg rust.facade-build facade build --locked --offline --release --manifest-path "$M" -p xkq-facade; then
    A="$CARGO_TARGET_DIR/release/libxkq_facade.a"
    if [ ! -f "$A" ]; then
      finding rust.facade-build "$A was not produced"
    else
      nm --no-llvm-bc -g --defined-only "$A" 2>/dev/null | awk 'NF == 3 && $1 ~ /^[0-9a-f]+$/ { print $3 }' > "$D/def.raw"
      TOTAL=$(grep -c . "$D/def.raw")
      NONPREF=$(sed 's/^_//' "$D/def.raw" | grep -vc '^xkq_')
      sed 's/^_//' "$D/def.raw" | grep -v '^xkq_' | sort -u > "$D/nonpref.txt"
      DISTINCT=$(grep -c . "$D/nonpref.txt")
      nm --no-llvm-bc --defined-only "$A" 2>/dev/null | awk 'NF == 3 && $1 ~ /^[0-9a-f]+$/ { print $3 }' | sort -u > "$D/def.sorted"   # local and hidden symbols too
      nm --no-llvm-bc -u "$A" 2>/dev/null | awk 'NF == 2 && $1 == "U" { print $2 } NF == 1 && $0 !~ /:$/ { print $1 }' | sort -u > "$D/undef.sorted"
      comm -23 "$D/undef.sorted" "$D/def.sorted" > "$D/external.txt"
      EXT=$(grep -c . "$D/external.txt")
      echo "SYMBOLS non_prefixed_global_defined=$NONPREF total_global_defined=$TOTAL distinct_non_prefixed=$DISTINCT external_undefined=$EXT"
      RMANGLED=$(grep -c '^__R' "$D/external.txt")
      echo "SYMBOLS external_undefined_rust_mangled=$RMANGLED external_undefined_other_names: $(grep -v '^__R' "$D/external.txt" | tr '\n' ' ')"
      echo "SYMBOLS non_prefixed_rust_mangled=$(grep -c '^_R' "$D/nonpref.txt") non_prefixed_other=$(grep -vc '^_R' "$D/nonpref.txt")"
      echo "SYMBOLS archive_bytes=$(wc -c < "$A" | tr -d ' ')"
    fi
  fi
fi

if [ -n "$FINDINGS" ]; then
  FIRST=""
  for t in rust.core-deps rust.unsafe rust.core-wasm rust.clippy rust.fmt rust.test rust.facade-build; do
    case "$FINDINGS " in *" $t "*) FIRST=$t; break ;; esac
  done
  echo "FAIL-REASON: $FIRST the Rust core violates its purity bar (findings:$FINDINGS)"
  exit 1
fi
echo "rust-purity: xkq-core has no dependencies, no build script, no unsafe, no float, no atomics, builds for wasm32v1-none, and is fmt, clippy and test clean"
