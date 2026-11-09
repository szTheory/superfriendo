gate=G1
decision=accepted
date=2026-11-09
owner_reply=follow ur recs
rust_channel=1.99.1
rustup_init_sha256=63752a1919a3a4793173ec70f8f212621a7ce38ba6a246095984482f4de20f9f
channel_manifest_sha256=fb152be80975c194aa5fc684b2aec3a6e14e2b855efe2faa4e5f8ae6e590f463

# G1: pinned Rust toolchain acceptance

## Decision

The owner accepts the D-05 shape: official `rustup-init` 1.29.3, channel
1.99.1, profile `minimal` plus `clippy` and `rustfmt`, plus target
`wasm32v1-none`. The optional `wasm32-unknown-unknown` target is NOT included;
it is not needed for Phase 1 evidence and can be added later by a separate
decision.

## How the reply was obtained (read this before relying on the wording)

Gate G1 was asked as a blocking-human decision with three options: `accept`,
`accept-plus-wasm32-unknown-unknown`, `decline`. The owner's literal reply was
"follow ur recs". That is not one of the three option ids. It resolved to
`accept` only through the orchestrator's stated recommendation, which the owner
explicitly delegated to: `accept` (host + clippy + rustfmt + wasm32v1-none,
without `wasm32-unknown-unknown`). The record therefore says
`decision=accepted` on the strength of a delegated recommendation, not of the
owner typing the word `accept`. If the owner wants to revoke or change this,
edit `decision=` (for example to `declined`) and the bootstrap script refuses
to run.

## Scope and limits

- Nothing is downloaded or installed by this plan. `scripts/bootstrap-rust.sh`
  and `rs/rust-toolchain.toml` are authored only; the script was exercised with
  `--dry-run` alone. Acquisition and measurement of the unpacked size belong to
  plan 01-14.
- Download size about 107.7 MB xz (90.4 MB host rustc/cargo/rust-std, 13.0 MB
  wasm32v1-none, 2.8 MB clippy, 1.5 MB rustfmt). Unpacked size is not yet
  measured.
- Homes live under the git-ignored repo-local `.toolchain/`; no PATH or shell
  profile change; removal is `rm -rf .toolchain`. Homebrew `rust` is never used.
- Integrity limit (T-01-03): the pinned hashes were fetched from the same host
  that serves the files, so verification proves integrity against the pinned
  value, not independent authenticity.

## Advisory status of the language lean (D-04)

Research leans Rust about 55/45 over C17. That figure is advisory only. This
gate decides toolchain acquisition, not the implementation language. Gate G2
stays open and is decided only with the measured two-candidate sheet.
