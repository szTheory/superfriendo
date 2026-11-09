#!/bin/bash
# checks/rust-toolchain.sh - the Rust tracer runs on the pinned, repo-local toolchain and on no other (D-05, gate G1).
# Sources scripts/lib/rust-env.sh (so it resolves the same toolchain standalone or under scripts/check.sh), then
# requires: rustc and cargo resolved from the absolute .toolchain/cargo/bin (a PATH hit elsewhere is rust.version),
# `rustc --version` starting `rustc VER` and `cargo --version` starting `cargo VER` where VER is the channel of
# rs/rust-toolchain.toml (1.99.1), clippy-driver and rustfmt runnable, and target wasm32v1-none installed.
# Exit: 0 pass; 1 a version or component mismatch (FAIL-REASON: rust.version); 2 the toolchain is absent
# (prints `run: /bin/bash scripts/bootstrap-rust.sh`; nothing is downloaded here, rustup auto-install is off).
# `--control` compares against a fake expected version 1.0.0 and must fail with rust.version.
# Lane tracer-rust only: never a required-lane row, so the C17 required command needs no Rust toolchain (D-05).
set -u
LC_ALL=C; export LC_ALL
ROOT=$(cd "$(dirname "$0")/.." && pwd -P) || exit 2
cd "$ROOT" || exit 2

CONTROL=0
case "${1:-}" in
  "") ;;
  --control) CONTROL=1 ;;
  *) echo "usage: rust-toolchain.sh [--control]" >&2; exit 2 ;;
esac

if [ ! -x "$ROOT/.toolchain/cargo/bin/rustc" ] || [ ! -x "$ROOT/.toolchain/cargo/bin/cargo" ]; then
  echo "ENV: the pinned Rust toolchain is not installed under .toolchain/ (no Rust toolchain is ever auto-installed)" >&2
  echo "run: /bin/bash scripts/bootstrap-rust.sh" >&2
  exit 2
fi

# shellcheck source=scripts/lib/rust-env.sh
. "$ROOT/scripts/lib/rust-env.sh" || exit 2

WANT=$RUSTUP_TOOLCHAIN
if [ "$CONTROL" = 1 ]; then WANT=1.0.0; fi

fail() { echo "FAIL-REASON: rust.version $1"; exit 1; }

RUSTC_PATH=$(command -v rustc || true)
CARGO_PATH=$(command -v cargo || true)
[ "$RUSTC_PATH" = "$ROOT/.toolchain/cargo/bin/rustc" ] || fail "rustc resolves to '$RUSTC_PATH', expected $ROOT/.toolchain/cargo/bin/rustc"
[ "$CARGO_PATH" = "$ROOT/.toolchain/cargo/bin/cargo" ] || fail "cargo resolves to '$CARGO_PATH', expected $ROOT/.toolchain/cargo/bin/cargo"

RV=$(rustc --version 2>&1 | head -n 1)
CV=$(cargo --version 2>&1 | head -n 1)
case "$RV" in
  "rustc $WANT "*|"rustc $WANT") ;;
  *) fail "rustc reports '$RV', expected rustc $WANT" ;;
esac
case "$CV" in
  "cargo $WANT "*|"cargo $WANT") ;;
  *) fail "cargo reports '$CV', expected cargo $WANT" ;;
esac

clippy-driver --version > /dev/null 2>&1 || fail "clippy-driver is not runnable (component clippy missing)"
rustfmt --version > /dev/null 2>&1 || fail "rustfmt is not runnable (component rustfmt missing)"
rustup target list --installed 2>/dev/null | grep -qx 'wasm32v1-none' || fail "target wasm32v1-none is not installed"

echo "rust-toolchain: $RV; $CV; clippy-driver and rustfmt present; wasm32v1-none installed; resolved from ${RUSTC_PATH#"$ROOT"/}"
