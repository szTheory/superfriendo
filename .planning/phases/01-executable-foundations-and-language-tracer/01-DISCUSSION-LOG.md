# Phase 1: Executable Foundations and Language Tracer - Discussion Log

> **Audit trail only.** Do not use as input to planning, research, or execution agents.
> Decisions are captured in CONTEXT.md — this log preserves the alternatives considered.

**Date:** 2026-11-09
**Phase:** 1-Executable Foundations and Language Tracer
**Areas discussed:** Language tracer and decision record; Canonical check command and negative controls; L0 diagnostic, recording format and outputs; Identity record, fixture ledger and rights guard; Core boundary, facade and refusal; Claims, rungs and profile skeleton

**Method:** No AskUserQuestion turns. The owner's standing fan-out preference (memory `feedback-discuss-phase-fanout`, supplied mid-session) replaced option selection: all six gray areas were auto-selected, one research agent per area covered all role lenses with primary-source research and an adversarial pass, and the orchestrator synthesized one set of recommendations. `blocking-human` gates were not resolved.

---

## Language tracer and decision record

| Option | Description | Selected |
|--------|-------------|----------|
| Throwaway spike | Hello-world per language | |
| Thin real vertical slice, neutral harness | Header, consumer, check.sh, ledger kept; only core/facade bodies are language-specific | ✓ |
| Rust-only tracer, C17 untraced fallback | Cheapest, but the lean confirms itself | |
| Asymmetric dual tracer (C17 first, Rust after G1) | Measured sheet with pre-registered flip thresholds | ✓ |

**Choice:** Thin slice + asymmetric dual tracer; one-page LANGUAGE-DECISION.md; Rust lean re-estimated at ~55/45; gate 2a via prebuilt-staticlib route first, Corrosion second, in a scratch clone.
**Adversarial notes:** the neutral harness is ~70% of the work, so language evidence is thin (accepted: the remaining 30% is where the languages differ). All sibling repos are C17/CMake, so C17 may be the better answer if libfuturo-in-tree or zero-install is weighted higher.
**Open (owner):** G1 (rustup, wasm target, repo-local), G2.

## Canonical check command and negative controls

| Option | Description | Selected |
|--------|-------------|----------|
| bash `scripts/check.sh` (3.2 compatible) | Zero dependencies, language-neutral, ~250 lines | ✓ |
| cargo xtask | Language-coupled, dies when the build breaks | |
| just / make | Extra dependency / no structured results | |
| CMake-driven CTest | Needs a 3,000-line validator like libfuturo's | |

**Choice:** bash runner + checked-in `checks/inventory.tsv`; runner-written results with sentinel; controls inside each row with exact exit class + `FAIL-REASON` token; `checker-selftest` drives the real runner; lanes as data.
**Adversarial notes:** deleting a row and its script together is only review-visible (tombstone lint partially covers it); controls double the work for wrapped external tools.

## L0 diagnostic, recording format and outputs

| Option | Description | Selected |
|--------|-------------|----------|
| Toy non-SNES `diag-l0` table machine | Meaningful outputs depend on input, content and seed | ✓ |
| Mini-ISA / fake CPU | Phase 2 would contradict it | |
| Pure counter | Tautology | |
| LoROM header parsing in the skeleton (language report) | Claims SNES behaviour; it is MAC-01 | rejected in reconciliation |

**Choice:** toy machine; bash-`printf` build-time generator (no committed binary); strict text `SFREC 1` recording with timestamped events and required seed; three outputs with per-stream SHA-256 computed outside the core; no-input / wrong-input / impossible-expectation controls in an expect-fail wrapper.
**Reconciled conflict:** digest inside the core (language report) vs outside (L0 report) -> outside.

## Identity record, fixture ledger and rights guard

| Option | Description | Selected |
|--------|-------------|----------|
| Content-addressed tree hash in ephemeral `key=value` record | Binds source, build_id, artifacts, fixtures | ✓ |
| Commit-only identity | Misses dirty edits | |
| SLSA/in-toto attestations | No publisher or adversary yet | |
| Known-hash ROM denylist | Misses variants, false assurance | rejected |
| Header-checksum heuristic + unledgered-binary rule + secrets regexes | Tripwire; real control is ledger + regeneration | ✓ |

**Choice:** as above; TSV ledger with build-only generated fixtures; third-party rows disabled until G3; neutral prefix criterion with provisional `zvk`.
**Reconciled conflict:** prefix placeholder `px_` (core report) vs `zvk` (identity report) -> `zvk`, pending collision check and ADR.
**Open (owner):** G3 approval authenticity, G10, G11, whether to accept `zvk`.

## Core boundary, facade and refusal

| Option | Description | Selected |
|--------|-------------|----------|
| Toolchain-enforced layers + mutation controls | no_std/forbid(unsafe)/wasm32v1-none (Rust); freestanding + `nm -u` allowlist + section sizes (C17) | ✓ |
| Banned-token grep as primary | Theatre | message-only |
| cargo-geiger / cargo-deny | Redundant with zero deps | rejected |
| Seven-function pull/copy-out facade, required allocator with size on free | | ✓ |
| Callbacks / pointers into machine state | Re-entry and lifetime footguns | rejected |

**Choice:** as above. Behavioural contract written now; identifiers and extension mechanisms deferred (PKG-03).
**Reconciled conflict:** `set_input` without timestamp vs timestamped recording events -> input carries `at`.

## Claims, rungs and profile skeleton

| Option | Description | Selected |
|--------|-------------|----------|
| Keep seven rungs as evidence kinds (not a ranking) | Rung inflation blocked mechanically via check-declared rungs | ✓ |
| `claims/<slug>.claim` key=value files | Same parser as identity record | ✓ |
| YAML/JSON/TOML claims | Needs a parser | |
| vale / NLP lint | Dependency for ~15 regexes | |
| Lexical denylist + structural requirements | Tripwire; structure does the real work | ✓ |

**Choice:** as above; `diagnostic-only` profile with PRF-01 fields `unset`; G4 enforced structurally.
**Adversarial notes:** a lexical lint is bypassable by quoting; boilerplate `not_tested` lines may be copied unchanged (review check).

---

## Claude's Discretion

Layout beyond named paths; shared vs separate tracer subtrees; history-scan row shape; concrete flip thresholds (fixed before measuring); toy parameter values and hand-derived expectations.

## Deferred Ideas

Fuzz lane and Miri; CODEOWNERS/signed approvals (G5); runner-mutation self-test; porting check.sh at ~300 lines; native-vs-wasm digests (Phase 4); optional default allocator; Phase 3 assembler choice; SLSA/SBOM/REUSE; unverified items (CTest `SKIP_RETURN_CODE`, LSMV RTC seed, rustup component-hash behaviour, agent-fetched manifest hash, C `nm` recipe on ELF).
