---
phase: 01-executable-foundations-and-language-tracer
plan: 02
subsystem: toolchain
tags: [gate-g1, rust, rustup, bootstrap, decision-record]
requires: []
provides:
  - "G1 decision record (decision=accepted)"
  - "Hash-pinned opt-in bootstrap script for the Rust toolchain (authored, not run)"
  - "Exact toolchain pin rs/rust-toolchain.toml"
affects: [01-14, 01-15, 01-16]
tech-stack:
  added: []
  patterns: ["repo-local toolchain under .toolchain/", "decision record as key=value lines plus prose"]
key-files:
  created:
    - docs/decisions/G1-toolchain.md
    - scripts/bootstrap-rust.sh
    - rs/rust-toolchain.toml
  modified: []
decisions:
  - "G1 accepted (D-05 shape: host + clippy + rustfmt + wasm32v1-none); wasm32-unknown-unknown not included"
  - "Owner's literal reply 'follow ur recs' resolved to accept via the delegated orchestrator recommendation; the record says so explicitly"
metrics:
  duration: "short"
  completed: 2026-11-09
status: complete
actuals:
  tokens: 4000
  tasks: 2
  commits: 1
plan_head_before: 8560d5a7827716fda826eea7feaacde347baa21b
plan_head_after: 9c7a714
---

# Phase 1 Plan 02: Gate G1 toolchain decision Summary

G1 recorded as accepted, with a hash-pinned, repo-local `scripts/bootstrap-rust.sh` and an exact `rs/rust-toolchain.toml` (channel 1.99.1, minimal + clippy + rustfmt, wasm32v1-none) authored for plan 01-14; nothing was downloaded or installed.

## Tasks

| Task | Name | Commit | Files |
|------|------|--------|-------|
| 1 | Owner decides G1 (checkpoint:decision, blocking-human) | n/a (answered before execution; no code) | none |
| 2 | Record G1 and author pinned bootstrap and toolchain pin | 9c7a714 | docs/decisions/G1-toolchain.md, scripts/bootstrap-rust.sh, rs/rust-toolchain.toml |

## Task 1: G1 reply handling

The owner had already answered before this agent ran. Options were accept / accept-plus-wasm32-unknown-unknown / decline; the owner's literal reply was "follow ur recs". The orchestrator's delegated recommendation was `accept`, so the decision resolves to `accept`. The record (`owner_reply=follow ur recs`) and its prose state plainly that the wording was not an option id and resolved via the delegated recommendation. The gate was not auto-selected by this executor.

## Verification

- `decision=` line present exactly once with a valid value (`accepted`).
- `/bin/bash -n scripts/bootstrap-rust.sh` passes (bash 3.2 syntax, system bash).
- `/bin/bash scripts/bootstrap-rust.sh --dry-run` exits 0, prints both pinned sha256 values, the `channel-rust-1.99.1.toml` URL and the planned commands, and created no `.toolchain/` directory.
- With a temp tree whose record says `decision=declined`, the script exits 2 with a refusal message.
- `.toolchain/` does not exist. Real (non-dry-run) mode was never run.
- Dry-run reported `.toolchain/ git-ignored: no` because plan 01-01 (same wave) owns the `.gitignore` entry; real mode refuses with exit 2 until that lands, as designed.

## Deviations from Plan

None - plan executed as written. One minor addition: the script accepts an optional `G1_RECORD` environment override (default is the plan's path) and reads components, targets, profile and channel from `rs/rust-toolchain.toml`, refusing with exit 2 if the pin channel differs from the pinned manifest channel; both keep a single source of truth and make the declined-path check testable. The plan's verify one-liner greps for the manifest URL in dry-run output; the literal does not appear in the script source (it is built from `${CHANNEL}`) but does appear in dry-run output.

## Known Stubs

None.

## Threat Flags

None. Mitigations T-01-03 and T-01-04 are implemented in the script (pinned sha256 verification with delete-and-exit-1, `--no-modify-path`, homes under `.toolchain/`, refusal without G1 acceptance, no sudo/Homebrew). Residual limit recorded in the G1 record: hashes come from the same host as the downloads, so this is integrity, not independent authenticity.

## Self-Check: PASSED

- FOUND: docs/decisions/G1-toolchain.md, scripts/bootstrap-rust.sh, rs/rust-toolchain.toml
- FOUND: commit 9c7a714
