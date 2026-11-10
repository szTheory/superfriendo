---
gsd_state_version: "1.0"
current_phase: 02
current_phase_name: 65C816 CPU and Bus Contract
status: executing
stopped_at: Phase 01 complete, ready to plan Phase 2
last_updated: "2026-11-10T06:05:24.727Z"
last_activity: 2026-11-09
last_activity_desc: Phase 01 complete, transitioned to Phase 2
state_head: 780905bf13282b1e48512d6d7f75d125fa0014e3
progress:
  total_phases: 7
  completed_phases: 1
  total_plans: 33
  completed_plans: 17
  percent: 14
---

# Project State

## Project Reference

See: .planning/PROJECT.md (updated 2026-11-09)

**Core value:** Every SNES/Super Famicom support claim is tied to a named hardware/region/cartridge profile and reproducible evidence, on a deterministic machine core independent of host concerns.
**Current focus:** Phase 2 — 65C816 CPU and Bus Contract (language decided: C17 + CMake, G2)

## Current Position

Phase: 02 (65C816 CPU and Bus Contract) — READY TO EXECUTE
Plan: Not started
Status: Ready to execute
Last activity: 2026-11-09 — Phase 01 complete, transitioned to Phase 2

Progress: [█░░░░░░░░░] 14%

## Performance Metrics

**Velocity:**
- Total plans completed: 17
- Average duration: -
- Total execution time: 0 hours

**By Phase:**

| Phase | Plans | Total | Avg/Plan |
|-------|-------|-------|----------|
| 01 | 17 | - | - |

**Recent Trend:**
- Last 5 plans: -
- Trend: -

*Updated after each plan completion*

## Accumulated Context

### Decisions

Decisions are logged in PROJECT.md Key Decisions table.
Recent decisions affecting current work:

- [Init]: Roadmap derived as 7 phases. The research's proposed eighth phase (timing fidelity, HiROM, SRAM) is deferred to v2; its performance-lane element is PRF-10 in Phase 4.
- [Init]: Candidate first planning milestone is Phases 1-5 (a hypothesis; a planning label, not a software version).
- [Init]: PPU-03 (does the scenario need the APU handshake) is answered in Phase 5 by reading source, so the Phase 6/7 order and the IPL-stance timing are known before Phase 6.
- [Init]: FND-05/FND-06 (hosted CI) are placed in Phase 4 because they depend on gate G5 (repository hosting/visibility); the local canonical command starts in Phase 1.
- [Phase 1]: Owner confirmed C17 + CMake only at G2 (option selection, no stated rationale); prefix `xkq` with magics derived from it; the Rust skeleton is deleted and its rows are `retired` tombstones. Language record: LANGUAGE-DECISION.md.
- [Phase 1]: Code review fixed CR-01 and WR-01..04,06; security audit SECURED (62/62 register threats, `threats_open: 0`); validation `nyquist_compliant: true`. Phase 1 evidence is rung L0, profile `diagnostic-only`, and is not a hardware-accuracy claim.

### Pending Todos

None yet.

### Blockers/Concerns

Blocking-human gates (owner). G2 is resolved (its line below); G1 acceptance is recorded in docs/decisions/G1-toolchain.md; G3 onward are open; full register in ROADMAP.md:
- G1 toolchain acceptance — RESOLVED 2026-11-09 (accept, via the owner's "follow ur recs"); now moot after G2. Residual: the pinned toolchain stays in git-ignored `.toolchain/` (~546 MiB) until the owner removes it (`rm -rf .toolchain`)
- [Phase 1] WR-05 open owner decision: `.gitignore` `id_*` hides `id_*`-named files from git, the tree hash and the rights/ledger scans (locked D-26 denylist, pinned in checks/check-rights.sh)
- [Phase 1] Carry-over: identifier registry (docs/identifiers.tsv) omits `xkq-contract`, `XKQ_*` variables, refusal ids and check tokens; dead Rust residue (IN-01) remains in a few scripts; LANGUAGE-DECISION.md prose in the Judgement paragraph still reads `status=proposed` (its machine keys are confirmed; section (e) is byte-pinned and not editable)
- G2 implementation language — RESOLVED 2026-11-09: owner confirmed C17 with CMake only (owner_decision=confirm-c17 in LANGUAGE-DECISION.md, status=confirmed); the Rust skeleton is deleted and the dual-core exception is closed. Only G2 is resolved here; G3 onward remain open.
- G3 per-fixture approval (SingleStepTests 65816) — by Phase 2 exit
- G4 first-profile confirmation — before any profile-scoped claim; Phase 3 exit
- G5 repository hosting/visibility for CI — Phase 4 exit
- G6 sibling-repo authority, G7 public/private — Phase 5 (scratch proof needs neither)
- G8 scenario fixture approval — before Phase 6 assets enter repo
- G9 SPC700 IPL stance — before Phase 7 (or Phase 6 if Phase 5 finds the handshake is needed)
- G10 license, G11 name/trademark clearance — before any copying, public repo, public name or release

Hypotheses still open: Phase 6/7 order; C3 frame boundary (decided by diagnostic in Phase 3); C4 input expansion rule; SMP/DSP ratio value.

## Deferred Items

Items acknowledged and deferred at milestone close, most recent first:

| Category | Item | Status | Deferred At | Milestone |
|----------|------|--------|-------------|-----------|
| *(none)* | | | | |

## Session Continuity

Last session: 2026-11-09T17:08:08.738Z
Stopped at: Phase 01 complete, ready to plan Phase 2
Resume file: .planning/phases/01-executable-foundations-and-language-tracer/01-CONTEXT.md
