---
phase: 01-executable-foundations-and-language-tracer
plan: 17
subsystem: language-gate
tags: [gate-g2, confirm-c17, language-decision, cmake, c17, retire-rust-skeleton]

requires:
  - phase: 01-executable-foundations-and-language-tracer
    provides: plan 01-16 proposed verdict (recommended=C17, confidence=low, status=proposed) and the Rust measured column
provides:
  - LANGUAGE-DECISION.md status=confirmed with the owner's G2 reply recorded verbatim (confirm-c17, 2026-11-09)
  - one canonical implementation, C17 with CMake only; the Rust skeleton deleted via git; Rust rows retired as tombstones
  - dual-core exception ended
affects: [phase-02-cpu-and-bus-contract, phase-04-ci, state-blockers]

status: complete
requirements-completed: [FND-08]

actuals:
  tokens: 12000
  tasks: 3
  commits: 2
plan_head_before: 6a386214a1290eff2f023e63b0638569a6928728
plan_head_after: 1beb67bddb259d0014c8a1284ac058976f7a5791

tech-stack:
  added: []
  patterns:
    - "a stale XKQ_CORE_IMPL request fails configuration loudly instead of building silently"
    - "retired rows keep their ids as tombstones (cmd -, control no-control: retired at G2)"

key-files:
  created: []
  modified:
    - .planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md
    - .planning/STATE.md
    - CMakeLists.txt
    - checks/inventory.tsv
    - docs/checks.md
    - scripts/check.sh
    - scripts/lib/identity.sh
  deleted:
    - rs/ (Cargo.toml, Cargo.lock, clippy.toml, rust-toolchain.toml, core/Cargo.toml, core/src/lib.rs, core/tests/diag_l0.rs, facade/Cargo.toml, facade/src/lib.rs)
    - scripts/bootstrap-rust.sh
    - checks/rust-toolchain.sh
    - checks/tracer-rust-equivalence.sh
    - checks/rust-purity.sh
    - checks/rust-purity-mutations.sh

key-decisions:
  - "Gate G2 answered confirm-c17 by the owner: C17 with CMake only; the Rust skeleton is the losing skeleton (D-02)"

duration: about 25 min
completed: 2026-11-09
---

# Phase 1 Plan 17: Gate G2 answered (confirm-c17), Rust skeleton retired Summary

**The owner confirmed C17 with CMake only at gate G2; the record is `status=confirmed`, the Rust skeleton is deleted through git with its five rows retired as tombstones, and `scripts/check.sh --lane required` ends `CHECK RESULT: PASS (26/26 required, 26 controls)`.**

## Task 1: the G2 checkpoint (answered before this run)

Not executed by this agent. The owner had already answered; the reply was supplied by the orchestrator and not re-asked. The owner was shown the mechanical verdict (recommended=C17, confidence=low, status=proposed), the Rust results (digest equivalence, 20 assertions, 36 consumer tests, allocation injection, purity layers, both gate 2a routes pass) and the Rust failures (full required lane 24/26: check-names with 1167 unprefixed runtime globals against 0 for C17, identity-determinism with a 33-byte consumer difference of undiagnosed cause), the 714 against 447 line skeleton (1.60x), the 784 times larger staticlib, the 120 MB download and 546 MiB unpacked toolchain, and the research lean toward Rust at about 55/45.

The owner's reply, verbatim, was the selected option id:

    confirm-c17

The selection was made from the orchestrator's dialog summary of the record. It was an option selection with no free-text rationale, and none is supplied here on the owner's behalf. This answers gate G2 only; G3 onward remain open.

## Task 2: record and gate state (commit b46c716)

- LANGUAGE-DECISION.md verdict box: `status=confirmed`, `owner_reply=confirm-c17`, `owner_decision=confirm-c17 2026-11-09`, plus an "Owner decision" paragraph under the verdict box stating the above (including that the selection came from the dialog summary and carries no rationale). No `amendment=` line; section (e) untouched, so `thresholds_commit` still byte-matches.
- STATE.md Blockers/Concerns: G2 marked RESOLVED with the language and date; the header no longer claims no gate is resolved; G3 onward stated open.
- `checks/language-record.sh` passes: `THRESHOLDS triggered=T1 unevaluated=T7 findings=none recommendation=C17`.

## Task 3: confirm-c17 branch, Rust traced (commit 1beb67b)

- `git rm`: the `rs/` files, `scripts/bootstrap-rust.sh`, `checks/rust-toolchain.sh`, `checks/tracer-rust-equivalence.sh`, `checks/rust-purity.sh`, `checks/rust-purity-mutations.sh`. `git ls-files rs` is empty and the directory is gone. `checks/measure-tracer.sh` is kept (the surviving `measure-tracer` row uses it).
- `checks/inventory.tsv`: `rust-toolchain`, `tracer-rust-equivalence`, `rust-purity`, `rust-purity-mutations` and `measure-tracer-rust` are lane `retired`, cmd `-`, control `no-control: retired at G2`; the original why is kept after the retirement note. No id was removed; inventory-lint passes.
- `CMakeLists.txt`: the `XKQ_CORE_IMPL=rust` branch is removed; C is the only path and any other value fails configuration with a clear message. `checks/build-relocate.sh` was not edited (this branch does not name it; it still passes `-DXKQ_CORE_IMPL=c`).
- `docs/checks.md`: lanes paragraph records the retirement and that `.toolchain/` may be removed with `rm -rf .toolchain` (owner's call); identity-record key list updated.
- LANGUAGE-DECISION.md (g): `dual_core_exception=ended 2026-11-09 at G2 ...`.
- Proof: `scripts/check.sh --lane required` run twice (before and after the commit): exit 0, `CHECK RESULT: PASS (26/26 required, 26 controls, lane=required)`, no `RECONCILE`/`E_ORPHAN` line.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] The runner sourced the deleted Rust pin**
- **Found during:** Task 3
- **Issue:** `scripts/check.sh` sourced `scripts/lib/rust-env.sh` whenever `.toolchain/` exists (it does on this machine) and exits 2 if `rs/rust-toolchain.toml` is missing; deleting that named file would have made every lane exit 2. `scripts/lib/identity.sh` did the same inside the run-identity record, which would have written `tool.rustc=absent`.
- **Fix:** removed the `.toolchain` source block and the `RUSTUP_AUTO_INSTALL` export from `scripts/check.sh`, and the `tool.rustc`, `tool.cargo`, `toolchain_manifest_sha256` block from `scripts/lib/identity.sh`; docs/checks.md updated. The identity record no longer varies with the presence of `.toolchain/`.
- **Files modified:** scripts/check.sh, scripts/lib/identity.sh, docs/checks.md
- **Commit:** 1beb67b

**2. [Rule 3 - Blocking] `rs/core/tests/diag_l0.rs` is part of `rs/` but not in the plan's file list**
- **Found during:** Task 3
- **Issue:** the acceptance criterion requires `rs/` absent from `git ls-files`; the plan's named list omits this integration test file.
- **Fix:** deleted it with the rest of `rs/` (it is part of the Rust skeleton and has no use without it).
- **Commit:** 1beb67b

No required check needed to be restored; the losing skeleton stays deleted.

## Left in place (not named by the plan; owner/orchestrator decision)

- `.toolchain/` on disk: 558940 KiB (about 546 MiB; rustup 535664, cargo 11152, dl 12068 KiB as recorded in (c)). Git-ignored, untouched. Removal is `rm -rf .toolchain` and is the owner's call. `/Users/jon/.rustup` was not touched.
- Now-dead Rust code paths that remain because the plan does not name them: `scripts/lib/rust-env.sh` (it needs the deleted `rs/rust-toolchain.toml` and exits 2 if sourced), the `rust` branch of `checks/build-relocate.sh`, `--impl rust` in `checks/measure-tracer.sh` and `scripts/libfuturo-spike.sh`, the `tracer-rust` lane name in `scripts/check.sh` and `checks/inventory-lint.sh` (no rows use it), and the comment in `docs/decisions/G1-toolchain.md` that mentions the bootstrap script (historical record). None is reached by any inventory row. A follow-up tidy (remove them, or leave as history) needs a decision.
- `.claude/CLAUDE.md` Technology Stack section still reads as a Rust recommendation; it is generated and was not edited. PROJECT.md Open Decisions was not edited; the orchestrator reconciles tracking.
- `.planning/state.json` is an untracked orchestrator file, left as found.

## Carry-over (registry gaps from earlier plans, still open, not edited)

xkq-contract, the `XKQ_*` CMake cache variables, environment variables, and check/ref tokens that are not in `docs/identifiers.tsv` remain unregistered; locked registry rows were not touched. `XKQ_CORE_IMPL` is one of those cache variables and is kept (C only).

## Known Stubs

None.

## Threat Flags

None. T-01-39 held: the owner's verbatim reply and date are recorded and language-record requires `owner_decision=` for `status=confirmed`. T-01-40 held: losing rows are tombstones and inventory-lint passes.

## Self-Check: PASSED

- `git ls-files rs` empty; the four Rust check scripts and `scripts/bootstrap-rust.sh` absent; the five rows are lane `retired`.
- Commits b46c716 and 1beb67b are ancestors of HEAD.
- `scripts/check.sh --lane required` PASS 26/26 after the last code commit; `checks/language-record.sh` and `checks/inventory-lint.sh` pass.
