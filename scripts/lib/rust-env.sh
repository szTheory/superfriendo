#!/bin/bash
# scripts/lib/rust-env.sh - sourced, never executed (plan 01-14, D-05; revision 3 W1/B3). Stock macOS bash 3.2.
# Puts the pinned, repo-local Rust toolchain on this shell's environment so every cargo or rustc
# invocation resolves the SAME toolchain from any working directory, with no inherited Rust env:
#   RUSTUP_HOME     REPO/.toolchain/rustup          (absolute)
#   CARGO_HOME      REPO/.toolchain/cargo           (absolute)
#   PATH            REPO/.toolchain/cargo/bin first (absolute)
#   RUSTUP_TOOLCHAIN the `channel` of rs/rust-toolchain.toml (the one source of the pin; the proxies need it
#                   because rustup resolves rust-toolchain.toml from the CURRENT directory and the bootstrap
#                   installs with --default-toolchain none)
#   RUSTUP_AUTO_INSTALL=0   rustup never downloads anything on its own
#   CARGO_TARGET_DIR  kept if the caller set it (must be absolute and outside rs/), else REPO/build/cargo-target
# REPO comes from this file's own location, never from the caller's cwd. Prints nothing on success.
# It does not check that the toolchain is installed: checks/rust-toolchain.sh does, and says how to fix it.
# Exit 2 (it exits the caller on purpose: a refused target dir must never be built into) when
# CARGO_TARGET_DIR is relative or lies under REPO/rs/.

_SUPERFRIENDO_RE_REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P) || exit 2
_SUPERFRIENDO_RE_PIN=$(awk -F'"' '/^channel[[:space:]]*=/ { print $2; exit }' "$_SUPERFRIENDO_RE_REPO/rs/rust-toolchain.toml" 2>/dev/null)
if [ -z "$_SUPERFRIENDO_RE_PIN" ]; then
  echo "rust-env: no channel in $_SUPERFRIENDO_RE_REPO/rs/rust-toolchain.toml" >&2
  exit 2
fi

RUSTUP_HOME="$_SUPERFRIENDO_RE_REPO/.toolchain/rustup"
CARGO_HOME="$_SUPERFRIENDO_RE_REPO/.toolchain/cargo"
PATH="$CARGO_HOME/bin:$PATH"
RUSTUP_TOOLCHAIN="$_SUPERFRIENDO_RE_PIN"
RUSTUP_AUTO_INSTALL=0
export RUSTUP_HOME CARGO_HOME PATH RUSTUP_TOOLCHAIN RUSTUP_AUTO_INSTALL

if [ -z "${CARGO_TARGET_DIR:-}" ]; then
  CARGO_TARGET_DIR="$_SUPERFRIENDO_RE_REPO/build/cargo-target"
fi
case "$CARGO_TARGET_DIR" in
  /*) ;;
  *) echo "rust-env: CARGO_TARGET_DIR must be absolute and outside rs/" >&2; exit 2 ;;
esac
case "$CARGO_TARGET_DIR/" in
  "$_SUPERFRIENDO_RE_REPO/rs/"*) echo "rust-env: CARGO_TARGET_DIR must be absolute and outside rs/" >&2; exit 2 ;;
esac
export CARGO_TARGET_DIR
unset _SUPERFRIENDO_RE_REPO _SUPERFRIENDO_RE_PIN
