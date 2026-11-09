#!/bin/bash
# Hash-pinned, repo-local, opt-in Rust toolchain bootstrap (gate G1, D-05).
#
# Exit codes: 0 ok, 1 hash mismatch, 2 precondition failed
# (G1 not accepted, .toolchain/ not git-ignored, rustup-init flag missing, bad usage).
#
# Usage: scripts/bootstrap-rust.sh [--dry-run]
#   --dry-run  print URLs, pinned hashes, directories and planned commands; no
#              network, no files written. Real mode downloads about 108 MB.
#
# Side effects are confined to .toolchain/. It never edits shell profiles or
# PATH, never uses Homebrew, never uses sudo. Remove with: rm -rf .toolchain
# Override G1_RECORD to point at another decision record (used for testing).
set -eu
LC_ALL=C
export LC_ALL

RUSTUP_INIT_URL="https://static.rust-lang.org/rustup/dist/aarch64-apple-darwin/rustup-init"
RUSTUP_INIT_SHA256="63752a1919a3a4793173ec70f8f212621a7ce38ba6a246095984482f4de20f9f"
CHANNEL="1.99.1"
MANIFEST_URL="https://static.rust-lang.org/dist/channel-rust-${CHANNEL}.toml"
MANIFEST_SHA256="fb152be80975c194aa5fc684b2aec3a6e14e2b855efe2faa4e5f8ae6e590f463"

DRY_RUN=0
if [ $# -gt 1 ]; then
  echo "usage: $0 [--dry-run]" >&2
  exit 2
fi
case "${1:-}" in
  "") ;;
  --dry-run) DRY_RUN=1 ;;
  *) echo "usage: $0 [--dry-run]" >&2; exit 2 ;;
esac

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$SCRIPT_DIR/.." && pwd)
cd "$ROOT"

G1_RECORD=${G1_RECORD:-docs/decisions/G1-toolchain.md}
TOOLCHAIN_FILE=rs/rust-toolchain.toml
TC_DIR="$ROOT/.toolchain"
DL_DIR="$TC_DIR/dl"

# Precondition: owner accepted G1.
if [ ! -f "$G1_RECORD" ] || ! grep -Eq '^decision=accepted' "$G1_RECORD"; then
  echo "bootstrap-rust: refusing: $G1_RECORD does not record decision=accepted* (gate G1 not accepted)" >&2
  exit 2
fi
if [ ! -f "$TOOLCHAIN_FILE" ]; then
  echo "bootstrap-rust: missing $TOOLCHAIN_FILE" >&2
  exit 2
fi

# Pull components, targets, profile and channel from the pin so there is one source.
toml_list() {
  grep -E "^$1[[:space:]]*=" "$TOOLCHAIN_FILE" | sed -e 's/^[^[]*\[//' -e 's/\].*$//' -e 's/"//g' -e 's/,/ /g'
}
toml_str() {
  grep -E "^$1[[:space:]]*=" "$TOOLCHAIN_FILE" | sed -e 's/^[^"]*"//' -e 's/".*$//'
}
COMPONENTS=$(toml_list components)
TARGETS=$(toml_list targets)
PROFILE=$(toml_str profile)
PIN=$(toml_str channel)
if [ "$PIN" != "$CHANNEL" ]; then
  echo "bootstrap-rust: $TOOLCHAIN_FILE channel '$PIN' differs from pinned manifest channel '$CHANNEL'" >&2
  exit 2
fi

INSTALL_ARGS="toolchain install $CHANNEL --profile $PROFILE"
for c in $COMPONENTS; do INSTALL_ARGS="$INSTALL_ARGS --component $c"; done
for t in $TARGETS; do INSTALL_ARGS="$INSTALL_ARGS --target $t"; done

IGNORED=no
if git check-ignore -q .toolchain/x 2>/dev/null; then IGNORED=yes; fi

if [ "$DRY_RUN" -eq 1 ]; then
  echo "bootstrap-rust: DRY RUN (no network, nothing written)"
  echo "decision record:         $G1_RECORD"
  echo ".toolchain/ git-ignored: $IGNORED (real mode exits 2 unless yes)"
  echo "RUSTUP_HOME:             $TC_DIR/rustup"
  echo "CARGO_HOME:              $TC_DIR/cargo"
  echo "download dir:            $DL_DIR"
  echo "rustup-init URL:         $RUSTUP_INIT_URL"
  echo "rustup-init sha256:      $RUSTUP_INIT_SHA256"
  echo "channel manifest URL:    $MANIFEST_URL"
  echo "channel manifest sha256: $MANIFEST_SHA256"
  echo "planned commands:"
  echo "  curl -fsSL -o $DL_DIR/rustup-init $RUSTUP_INIT_URL"
  echo "  verify sha256 of rustup-init; delete and exit 1 on mismatch"
  echo "  curl -fsSL -o $DL_DIR/channel-rust-$CHANNEL.toml $MANIFEST_URL"
  echo "  verify sha256 of channel manifest; delete and exit 1 on mismatch"
  echo "  $DL_DIR/rustup-init --help   (must list --profile and --no-modify-path)"
  echo "  RUSTUP_AUTO_INSTALL=0 $DL_DIR/rustup-init -y --no-modify-path --profile minimal --default-toolchain none"
  echo "  $TC_DIR/cargo/bin/rustup $INSTALL_ARGS"
  echo "  $TC_DIR/cargo/bin/rustc --version; $TC_DIR/cargo/bin/cargo --version"
  exit 0
fi

# Real mode: .toolchain/ must be git-ignored so nothing leaks into history.
if [ "$IGNORED" != yes ]; then
  echo "bootstrap-rust: refusing: .toolchain/ is not git-ignored (plan 01-01 owns the .gitignore entry)" >&2
  exit 2
fi

sha256_of() {
  if [ -x /sbin/sha256sum ]; then
    /sbin/sha256sum "$1" | cut -d' ' -f1
  else
    shasum -a 256 "$1" | cut -d' ' -f1
  fi
}

verify() { # file expected-sha256
  got=$(sha256_of "$1")
  if [ "$got" != "$2" ]; then
    echo "bootstrap-rust: sha256 mismatch for $1" >&2
    echo "  expected $2" >&2
    echo "  got      $got" >&2
    rm -f "$1"
    exit 1
  fi
  echo "bootstrap-rust: sha256 ok: $1"
}

mkdir -p "$DL_DIR"
RUSTUP_HOME="$TC_DIR/rustup"
CARGO_HOME="$TC_DIR/cargo"
export RUSTUP_HOME CARGO_HOME
export RUSTUP_AUTO_INSTALL=0

curl -fsSL -o "$DL_DIR/rustup-init" "$RUSTUP_INIT_URL"
verify "$DL_DIR/rustup-init" "$RUSTUP_INIT_SHA256"
chmod 700 "$DL_DIR/rustup-init"

curl -fsSL -o "$DL_DIR/channel-rust-$CHANNEL.toml" "$MANIFEST_URL"
verify "$DL_DIR/channel-rust-$CHANNEL.toml" "$MANIFEST_SHA256"

# Research assumption A1: confirm the flags exist before relying on them.
HELP=$("$DL_DIR/rustup-init" --help 2>&1 || true)
for flag in --profile --no-modify-path; do
  case "$HELP" in
    *"$flag"*) ;;
    *) echo "bootstrap-rust: rustup-init --help does not list $flag" >&2; exit 2 ;;
  esac
done

"$DL_DIR/rustup-init" -y --no-modify-path --profile minimal --default-toolchain none

# shellcheck disable=SC2086
"$CARGO_HOME/bin/rustup" $INSTALL_ARGS

"$CARGO_HOME/bin/rustc" --version
"$CARGO_HOME/bin/cargo" --version
