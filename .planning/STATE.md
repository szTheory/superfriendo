---
gsd_state_version: "1.0"
current_phase: 02
current_phase_name: 65C816 CPU and Bus Contract
current_plan: 11
status: H8 idle budget passed; final required clean-tree gate pending; 15 of 16 plans complete
stopped_at: Idle budget passed at 127.01s with 36 checks and 36 controls; final required clean-tree gate is next
last_updated: "2026-11-11T00:55:13.000Z"
last_activity: 2026-11-10
last_activity_desc: The single formal-idle budget measurement passed at 127.01s; final required clean-tree gate pending
state_head: c9ec2e80b526d3ccdbd347eed14218efafbc2159
progress:
  total_phases: 7
  completed_phases: 1
  total_plans: 33
  completed_plans: 32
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
Status: Blocked after focused review-fix validation failure; H8 pending; 15 of 16 plans complete
Last activity: 2026-11-10 — The authorized hash-only retry passed both implementations and all trailing-newline fixtures. All four review fixes have focused evidence; the scheduled refresh, quiet-host idle measurement and final clean-tree gate remain required.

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
- Phase 02 Plan 02-11: historical idle measurements exceeded 150s. The authorized scheduled refresh passed as run `20261110T233603Z-44472`. The earlier 15-minute readiness observation used a superseded load1<4.5 suggestion and did not spend the authorized idle attempt. Fresh observations currently have only one load1<9 sample followed by a failing sample; three successive formal idle observations are still needed. CPU idle is recorded as context, not a second gate. The final clean-tree gate has not run, and H8 remains pending. Do not advance plan or requirements.
- Phase 02 read-only code review is recorded in `02-REVIEW.md`: clock overflow for extreme holds, truncated long-stall traces, symlink target hashing that loses trailing newlines (predates batching), and stale claim-scope wording. Owner authorized fixing all four findings, focused regressions, one scheduled refresh, one quiet-host idle-budget measurement and the final clean-tree gate on success; exact limits are in `02-11-CHECKPOINT.md`. Phase 2 remains incomplete until those gates pass.
- The focused post-fix hash regression failed because its new oracle omitted readlink's fixed LF suffix. Work stopped without retry. Final proposed edits, including the oracle correction and claim wording, are saved in `02-REVIEW-FIX-PENDING.patch`; source files were restored, and `git apply --check` passed. Final core edits remain unvalidated after a clock-ceiling refinement. The owner acts next on the bounded continuation in `02-11-CHECKPOINT.md`; all full-run allowances from this continuation remain unused.
- Owner replied `yes` to the proposed focused retry: apply the saved patch, run one focused validation of final contents, and on success proceed with the unused scheduled, quiet-host idle-budget and final clean-tree gates. The agent acts next within the existing caps; any new failure preserves the stop without retry.
- That focused retry passed all 110 sanitized core cases; timing fixes and claim wording are committed. The hash regression failed at the one-newline symlink target. A read-only byte diagnostic identified macOS default readlink's conditional LF formatting; `readlink -n` preserves exact target bytes. The corrected hash-only proposal is `02-TREE-HASH-FIX-PENDING.patch`, not yet regression-tested. Scheduled/idle/final attempts remain unused and stopped. Owner acts next on the hash-only retry recommendation in `02-11-CHECKPOINT.md`.
- The owner authorized the hash-only retry with `yes`; `/bin/bash tests/checks/tree-hash.sh` exited 0 for native/portable paths and all eight fixture CASE results. All four review findings now have focused fixes/evidence. The scheduled refresh passed as run `20261110T233603Z-44472`. A bounded 15-minute observation found no quiet host window, so the still-authorized idle-budget attempt remains unused; the final required gate remains unused pending an idle pass. No unchanged core-suite repeat is needed. Old patch/stop descriptions are historical.

## Deferred Items

Items acknowledged and deferred at milestone close, most recent first:

| Category | Item | Status | Deferred At | Milestone |
|----------|------|--------|-------------|-----------|
| *(none)* | | | | |

- Phase 02 Plan 02-11: the single authorized idle-budget measurement passed as run `20261111T004905Z-49187`: all 36 checks and 36 controls passed in 127.01s, automatically classified idle at load1 8.37 on 18 CPUs against the 150s ceiling. The full console and readiness context are recorded in `02-11-CHECKPOINT.md`; the optional relaxed-gate proposal was not adopted or needed. The final required clean-tree gate is authorized and pending; do not rerun the idle or scheduled lanes.

## Session Continuity

Last session: 2026-11-11T00:55:13.000Z
Stopped at: The Plan 02-11 idle budget passed; final required clean-tree gate is next
Resume file: .planning/phases/02-65c816-cpu-and-bus-contract/02-11-CHECKPOINT.md
