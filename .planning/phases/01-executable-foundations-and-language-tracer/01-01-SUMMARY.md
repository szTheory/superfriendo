---
phase: 01-executable-foundations-and-language-tracer
plan: 01
subsystem: identifiers
tags: [adr, prefix, registry, deviations, gitignore]
requires: []
provides:
  - "docs/identifiers.tsv: single registry of prefix, magics, digest domains, extensions, binary names"
  - "docs/adr/0001-neutral-identifier-prefix.md: accepted prefix ADR (xkq)"
  - "docs/decisions/phase1-deviations.md: owner acks for DEV-01..03, AMD-01..02"
affects: [01-04, 01-05, 01-11]
tech-stack:
  added: []
  patterns: ["registry-first identifiers", "owner reply quoted verbatim with '> owner: ' prefix"]
key-files:
  created:
    - docs/adr/0001-prefix-probe.txt
    - docs/adr/0001-neutral-identifier-prefix.md
    - docs/identifiers.tsv
    - docs/decisions/phase1-deviations.md
  modified:
    - .gitignore
key-decisions:
  - "Neutral prefix is xkq with every magic and domain string derived from it (owner reply xkq-derived)"
  - "DEV-01..03 and AMD-01..02 all acknowledged (ack=yes); plan 01-04 may apply the D-34 signature amendments"
requirements-completed: [FND-07]
status: complete
duration: ~15min
completed: 2026-11-09
commits: 2
plan_head_before: 8560d5a7827716fda826eea7feaacde347baa21b
plan_head_after: e9556b687c34281e1acfc710353d482cbe8533ff
actuals:
  tokens: 6000
  tasks: 3
  commits: 2
---

# Phase 1 Plan 01: Neutral identifier prefix Summary

The neutral prefix `xkq` is recorded in an ADR, with a registry of every derived magic, domain string, extension and binary name, committed before any symbol exists.

## What was done

- **Task 1 (probe, commit 6ae3bd0):** re-ran the collision probe for `zvk`, `xkq` and `vqz` on crates.io, npm (name and scope), PyPI, Homebrew formula and cask, GitHub repo names and GitHub code search. 27 `candidate=` lines plus one `lexical=pass` line per candidate and sample notes. `zvk` is taken on the npm scope (20 `@zvk/` packages) and 48 of 50 repo-name matches, including Vulkan wrappers and RISC-V Zvk projects. `xkq` and `vqz` are free on every package registry; their GitHub repo-name matches are personal accounts and placeholder repos. GitHub code search is fuzzy (identical hits for `xkq_` and `XKQ_`), so its counts are recorded as capped and non-literal.
- **Task 2 (owner decision, no commit):** not stopped on. The owner's reply, supplied by the orchestrator, was `xkq-derived`, `amendments: ack`, `deviations: ack`. The re-probe showed `xkq` clean on all package registries, so no collision checkpoint was needed.
- **Task 3 (commit e9556b6):** wrote the ADR (reply quoted verbatim with `> owner: ` prefixes), `docs/identifiers.tsv` (18 rows, 5 columns each, no working-name or platform-brand tokens), `docs/decisions/phase1-deviations.md` (5 ack lines, all `ack=yes`), and `.gitignore` (D-26a denylist one pattern per line first, then `build/`, `.toolchain/`, `rs/target/`, `.planning/research/.cache/`).

## Verification

- Task 1 automated check: 27 `candidate=` lines (needs 21) - pass.
- Task 3 automated check: registry `prefix` row, ADR `## Decision`, AMD-01 and AMD-02 ack lines present, `.gitignore` first line `*.sfc` - pass.
- `git check-ignore` confirmed `build/x`, `.toolchain/x`, `rs/target/x`, `a.sfc`, `a.zip` and `.planning/research/.cache/x` are ignored. The `.env` pattern was not exercised by a command because a secret-read guard hook blocks any command naming that path; the pattern is on its own line in the file.
- Registry grep for `super|snes|sfc|famicom|nintendo|friend` returned nothing. ADR and deviations record contain no D-40 always-banned phrases.

## Deviations from Plan

None - plan executed as written. The owner's checkpoint reply was supplied by the orchestrator instead of through an interactive stop (as instructed in the dispatch), so Task 2 produced no commit of its own; the reply is recorded in the ADR and the deviations file.

## Notes for later plans

- Plan 01-04 may apply AMD-01 (`xkq_create` with a profile id) and AMD-02 (`xkq_load` with a seed): both are `ack=yes`.
- All later plans use the `xkq` paths as written; `docs/identifiers.tsv` is authoritative.
- Collision-free is not name clearance; G11 stays open.

## Known Stubs

None.

## Threat Flags

None.

## Self-Check: PASSED

- FOUND: docs/adr/0001-prefix-probe.txt, docs/adr/0001-neutral-identifier-prefix.md, docs/identifiers.tsv, docs/decisions/phase1-deviations.md, .gitignore
- FOUND commits: 6ae3bd0, e9556b6 (both ancestors of HEAD)
- STATE.md and ROADMAP.md not modified (orchestrator owns them).
