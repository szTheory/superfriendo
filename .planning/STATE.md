---
gsd_state_version: "1.0"
current_phase: 02
current_phase_name: 65C816 CPU and Bus Contract
current_plan: 11
status: Plan 02-11 execution complete; parent-owned Phase 02 verification and audits pending; 16 of 16 plans complete
stopped_at: Completed 02-11; parent-owned Phase 02 verification, security and validation audits are next
last_updated: "2026-11-11T01:12:45.297Z"
last_activity: 2026-11-10
last_activity_desc: Scheduled, idle-budget and final required clean-tree gates passed; Phase 02 verification/audits remain
state_head: e30ed5921b5e423b143e37cfaac202ac008abff6
progress:
  total_phases: 7
  completed_phases: 1
  total_plans: 33
  completed_plans: 33
  percent: 14
---

# Project State

## Project Reference

See: .planning/PROJECT.md (updated 2026-11-09)

**Core value:** Every SNES/Super Famicom support claim is tied to a named hardware/region/cartridge profile and reproducible evidence, on a deterministic machine core independent of host concerns.
**Current focus:** Phase 02 — 65C816 CPU and Bus Contract

## Current Position

Phase: 02 (65C816 CPU and Bus Contract) — EXECUTING
Current Plan: 11
Total Plans in Phase: 16
Status: Plan 02-11 execution complete; parent-owned Phase 02 verification/security/validation audits pending; 16 of 16 plan summaries present
Last activity: 2026-11-10 — Scheduled refresh, idle-budget measurement, and final required clean-tree gate passed; all four review fixes have focused evidence.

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
**Per-Plan Metrics:**

| Plan | Duration | Tasks | Files |
|------|----------|-------|-------|
| Phase 02 P05 | 60min | 3 tasks | 18 files |
| Phase 02 P08 | 41min | 3 tasks | 10 files |
| Phase 02 P09 | 38min | 3 tasks | 10 files |
| Phase 02 P10 | not recorded (checkpoint continuation) | 3 tasks | 29 files |
| Phase 02 P16 | 29min | 3 tasks | 6 files |
| Phase 02 P11 | 246min | 3 tasks | 44 files |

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
- [Phase 02]: LAZY is the default scheduler policy; EAGER_ACCESS is the same-core reference and EAGER_TICK is deferred to Phase 3.
- [Phase 02]: Machine time is an unsigned master-clock count; targets above 2^62 are refused before state changes.
- [Phase 02]: The 32-record trace ring is observation storage; trace count and fold carry the whole-run trace identity.
- [Phase 02]: Decimal ADC uses per-nibble adjustment; V uses the unadjusted top digit, while SBC C/V remain binary and N/Z use the adjusted result.
- [Phase 02]: Emulation-mode RMW writes the original byte with WR and MLB but no VDA; native 16-bit RMW writes the high byte first.
- [Phase 02]: JSL pushes PC+3 per WDC Table 5-7 group 4c and both pinned vector sets; RTL resumes at PC+4.
- [Phase 02]: Pinned 7c/fc vectors require VDA target-byte reads; docs/cpu/recipes.tsv records the vector-backed override to the VPA transcription.
- [Phase 02]: Plan 02-10: IRQ/NMI polling and entry follow ADR 0003 and remain hand-derived assumptions; vector agreement across 256 opcodes does not establish hardware accuracy.
- [Phase 02]: PLB emulation-mode pulls from the full S+1 before the step-boundary restores stack high.
- [Phase 02]: The exact owner-approved SingleStepTests 65816 pin completes CPU-01; future fixture approvals remain separate and hardware-profile gates stay open.
- [Phase 02]: The original 150s idle and 240s loaded ceilings remain; the final idle lane passed at 127.01s, so the proposed relaxation was not adopted.

### Pending Todos

None yet.

### Blockers/Concerns

Blocking-human gates (owner). G2 and the Phase 2 SingleStepTests 65816 approval under G3 are resolved; G1 acceptance is recorded in docs/decisions/G1-toolchain.md. G4 onward remain open, and future fixtures still need per-fixture G3 approval; full register in ROADMAP.md:
- G1 toolchain acceptance — RESOLVED 2026-11-09 (accept, via the owner's "follow ur recs"); now moot after G2. Residual: the pinned toolchain stays in git-ignored `.toolchain/` (~546 MiB) until the owner removes it (`rm -rf .toolchain`)
- [Phase 1] WR-05 open owner decision: `.gitignore` `id_*` hides `id_*`-named files from git, the tree hash and the rights/ledger scans (locked D-26 denylist, pinned in checks/check-rights.sh)
- [Phase 1] Carry-over: identifier registry (docs/identifiers.tsv) omits `xkq-contract`, `XKQ_*` variables, refusal ids and check tokens; dead Rust residue (IN-01) remains in a few scripts; LANGUAGE-DECISION.md prose in the Judgement paragraph still reads `status=proposed` (its machine keys are confirmed; section (e) is byte-pinned and not editable)
- G2 implementation language — RESOLVED 2026-11-09: owner confirmed C17 with CMake only (owner_decision=confirm-c17 in LANGUAGE-DECISION.md, status=confirmed); the Rust skeleton is deleted and the dual-core exception is closed.
- G3 per-fixture approval (SingleStepTests 65816) — RESOLVED 2026-11-10; owner approval is recorded in docs/decisions/G3-ssts65816.md before the fixture entered the repo and fast gate. Future fixtures still require separate approval.
- G4 first-profile confirmation — before any profile-scoped claim; Phase 3 exit
- G5 repository hosting/visibility for CI — Phase 4 exit
- G6 sibling-repo authority, G7 public/private — Phase 5 (scratch proof needs neither)
- G8 scenario fixture approval — before Phase 6 assets enter repo
- G9 SPC700 IPL stance — before Phase 7 (or Phase 6 if Phase 5 finds the handshake is needed)
- G10 license, G11 name/trademark clearance — before any copying, public repo, public name or release

Hypotheses still open: Phase 6/7 order; C3 frame boundary (decided by diagnostic in Phase 3); C4 input expansion rule; SMP/DSP ratio value.
- 02-10 lane gate RESOLVED after two owner-authorized, bounded optimization passes: the final ordinary lane passed all 35 required checks and 35 controls in loaded mode at 166.86 s against the 240 s ceiling. This does not establish an idle-lane result under 150 s. Both allowances are consumed; no further 02-10 lane run is authorized. See .planning/phases/02-65c816-cpu-and-bus-contract/02-10-CHECKPOINT.md.
- Phase 02 Plan 02-11: the scheduled refresh passed as run `20261110T233603Z-44472`; the final idle budget and final required clean-tree gates also passed. The earlier 15-minute observation used a superseded load1<4.5 suggestion. The formal readiness threshold was load1<9 on 18 CPUs; CPU idle remained context only. Current evidence and remaining phase audit work are summarized below.
- Phase 02 read-only code review is recorded in `02-REVIEW.md`: clock overflow for extreme holds, truncated long-stall traces, symlink target hashing that loses trailing newlines (predates batching), and stale claim-scope wording. All four findings have focused fixes and evidence in `02-REVIEW-FIX.md`; the scheduled, idle-budget and final required gates passed. Parent-owned Phase 02 verification/security/validation audits remain.
- Historical stop: the first post-fix hash regression exposed the macOS `readlink` LF suffix mismatch and stopped before any full-lane retry. `readlink -n` corrected the oracle; the later authorized hash-only retry passed. The original stop is retained in `02-11-CHECKPOINT.md` and `02-REVIEW-FIX.md` as history.
- Owner replied `yes` to the proposed focused retry: apply the saved patch, run one focused validation of final contents, and on success proceed with the unused scheduled, quiet-host idle-budget and final clean-tree gates. The agent acts next within the existing caps; any new failure preserves the stop without retry.
- Historical stop: the 110 sanitized core cases passed, but the original hash retry failed at the one-newline symlink target. A later owner-authorized hash-only retry passed `/bin/bash tests/checks/tree-hash.sh` for native/portable paths and all eight fixture cases. No unchanged core-suite repeat was needed.
- Historical readiness stop: the earlier 15-minute sample did not meet its then-suggested threshold, leaving the idle attempt unused. It was superseded by formal-load observations and the successful idle run recorded in the current checkpoint. No extra approval was needed.

## Deferred Items

Items acknowledged and deferred at milestone close, most recent first:

| Category | Item | Status | Deferred At | Milestone |
|----------|------|--------|-------------|-----------|
| *(none)* | | | | |

## Current Execution Outcome

- Phase 02 Plan 02-11 passed the scheduled, idle-budget, and final required clean-tree gates. Requirements CPU-01, CPU-02, COR-04 and COR-07 are complete. The exact G3 approval for the pinned 65816 fixture was already recorded; no future-fixture or hardware-profile gate was changed. Parent-owned Phase 02 verification/security/validation audits remain, and Phase 3 has not started.

## Session Continuity

Last session: 2026-11-11T01:12:45.139Z
Stopped at: Completed 02-11; parent-owned Phase 02 verification, security and validation audits are next
Resume file: None
