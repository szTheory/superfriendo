---
gsd_state_version: "1.0"
current_phase: 03
current_phase_name: S0 Vertical Slice
current_plan: 15
status: awaiting_user
stopped_at: G4 exact-profile confirmation; preflight complete
last_updated: "2026-11-11T23:59:08.133290Z"
last_activity: 2026-11-11
last_activity_desc: Preflight fresh human_needed; G4 choice presented; owner acts next
state_head: 393d350addfd61c348daabbed54b6a3aa54c0db8
progress:
  total_phases: 7
  completed_phases: 2
  total_plans: 48
  completed_plans: 47
  percent: 29
---

# Project State

## Project Reference

See: .planning/PROJECT.md (updated 2026-11-11)

**Core value:** Every SNES/Super Famicom support claim is tied to a named hardware/region/cartridge profile and reproducible evidence, on a deterministic machine core independent of host concerns.
**Current focus:** Phase 03 — S0 Vertical Slice

## Current Position

Phase: 03 (S0 Vertical Slice) — EXECUTING
Current Plan: 15
Total Plans in Phase: 15
Status: Awaiting actual G4 reply; exact-profile checkpoint presented
Last activity: 2026-11-11 — Focused validator/security review complete; verification fresh human_needed; timing deferral recorded; G4 question presented

Progress: [███░░░░░░░] 29%

## Performance Metrics

**Velocity:**
- Total plans completed: 33
- Average duration: -
- Total execution time: 0 hours

**By Phase:**

| Phase | Plans | Total | Avg/Plan |
|-------|-------|-------|----------|
| 01 | 17 | - | - |
| 02 | 16 | - | - |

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
| Phase 03 P01 | 16 min | 2 tasks | 8 files |
| Phase 03 P02 | 27 min | 2 tasks | 8 files |
| Phase 03 P03 | 33min | 2 tasks | 16 files |
| Phase 03 P04 | 55min | 2 tasks | 12 files |
| Phase 03 P05 | 39min | 2 tasks | 12 files |
| Phase 03 P06 | 63min | 2 tasks | 17 files |
| Phase 03 P07 | 40m | 2 tasks | 14 files |
| Phase 03 P08 | 65min | 2 tasks | 18 files |
| Phase 03 P09 | 74min | 2 tasks | 14 files |
| Phase 03 P10 | 95min | 2 tasks | 18 files |
| Phase 03 P11 | 90min | 2 tasks | 19 files |
| Phase 03 P12 | 68min | 2 tasks | 13 files |
| Phase 03 P13 | 42min | 2 tasks | 6 files |
| Phase 03 P14 | 86min | 3 tasks | 18 files |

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
- [Phase 03]: Facade imports reject debug-prefixed core symbols before generic defined-symbol acceptance while preserving the existing host-import and section controls.
- [Phase 03]: S0 timing values unresolved by sources remain named deterministic model assumptions; the candidate profile stays owner-confirmed=no and grants no profile-scoped claims until tested evidence and a dated G4 owner record exist.
- [Phase 03]: Keep profile-owned C3/C4 rules and independent beam/audio phase mappings while leaving poweron-v1 unchanged; preserve canonical machine identity and the L0 toy adapter.
- [Phase 03]: The source-built guest owns its PASS/FAIL comparison and report writes; generated images are build-only and do not depend on SRAM.
- [Phase 03]: Multi-output generators use optional exact fixture ID/path inputs for ledger requests; single-output generator callers remain compatible.
- [Phase 03]: Historical rights false positives are disposed only by exact immutable blob and match identity, with same-path unrelated-secret history controls retained.
- [Phase 03]: Keep immutable ROM bytes and length in a caller-owned envelope tail, outside serialized mutable state.
- [Phase 03]: Execute the generated PASS/FAIL guests through the canonical CPU and bus; unsupported device windows remain open bus in this ROM-only tracer.
- [Phase 03]: Map supported full-bank LoROM windows alongside upper-window aliases and WRAM; ignore writes to cartridge ROM.
- [Phase 03]: The installed S0 report is copied from the guest-owned WRAM range; no debug endpoint is exposed.
- [Phase 03]: The S0 candidate remains owner-unconfirmed; generated guest evidence does not qualify hardware accuracy or clear G4.
- [Phase 03]: S0 replay uses bounded master-clock advances and absolute returned ticks as the next recording-time origin while preserving L0 tick behavior.
- [Phase 03]: Guest WRAM assertions determine S0 pass/fail before three independent repeatability digests; hashes alone do not establish success.
- [Phase 03]: S0 public input queues absolute timestamped port-1 states; 03-11 proves manual/auto captures, applied-event counts, lookahead and instruction overshoot for the candidate model.
- [Phase 03]: Nintendo manual bit layout is distinct from the host mask: twelve buttons plus four reserved report zeros, with SD16 attached status separate; post-SD16 idle and capture timing remain model choices.
- [Phase 03]: C3 uses the candidate line-261-to-line-0 wrap; line-224 V-Blank does not close a frame.
- [Phase 03]: The first frame interval is the remaining poweron-v1 phase to wrap; later intervals use actual event timestamps.
- [Phase 03]: Advance progress may include instruction overshoot, while video metadata keeps the exact frame boundary duration.
- [Phase 03]: Black forced-blank pixels, non-interlaced field and NTSC region remain candidate-only pending later rendering and G4 evidence.
- [Phase 03]: For the S0 candidate, V-Blank starts at line 224 and horizontal compare uses HTIME*4; these remain model assumptions pending hardware qualification.
- [Phase 03]: For a same-time candidate interrupt tie, the scheduler delivers NMI before IRQ; the original guest verifies the handler sequence.
- [Phase 03]: Late enabling does not synthesize an interrupt edge in either the pending/unread or already-acknowledged status state, including repeated enable writes; this remains a model expectation.
- [Phase 03]: After fixture, program-semantics or runtime changes, pass the fresh unmutated suite and unchanged none control before recalculating mutant expectations; count only assertion-attributed deltas.
- [Phase 03]: Restrict the PPU to zero-scroll mode-0 BG1 with explicit unsupported modes and remapping.
- [Phase 03]: Use VMAIN=$80 for contiguous uploads: selector 0 increments by one word; bit 7 selects the high data port for increments.
- [Phase 03]: Keep PPU zero model defaults additive and separate from unchanged poweron-v1 seed streams.
- [Phase 03]: Basic DMA uses shared four-clock A and B accesses with one eight-clock CPU wait charge per byte.
- [Phase 03]: The guest-owned WRAM transcript and reserved ppu_tile_result bit prove DMA completion while public input fields and report capacity stay unchanged.
- [Phase 03]: HDMA and hardware-accuracy claims remain excluded; G4 stays open.
- [Phase 03]: Plan 03-11: keep the host mask in B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R order and explicitly translate to the manual's reversed CPU register fields.
- [Phase 03]: Plan 03-11: the 16-bit pad report contains twelve buttons and four reserved zeros; SD16 is separate, while later unused manual reads idling high remain a candidate-model choice.
- [Phase 03]: Plan 03-11: withdraw ADR 0003's provisional 256-master-clock multiple constraint because 357368 is not divisible by 256 and no cited source established that constraint; retain one-per-field recurrence only as a candidate.
- [Phase 03]: Plan 03-11: exact input capture edges, event tie ordering and recurrence are deterministic candidate behavior; they do not confirm hardware accuracy or lift G4.
- [Phase 03]: S0 silent audio sample accounting uses the candidate epoch 0 and exact 4000/2684659 rational ratio; this is model consistency, not hardware rate evidence.
- [Phase 03]: S0 public audio reads expose repeatable zero-filled stereo chunks with counts and actual elapsed clocks; frame counts use exact wrap boundaries and report instruction overshoot separately.
- [Phase 03]: Plan 03-13: the full 312948-byte S0 state matches across LAZY/EAGER_ACCESS and four target partitions; trace, strategy, and external resource boundaries remain explicit.
- [Phase 03]: Plan 03-13: public refusal and allocation twins preserve active sessions; same-core evidence leaves G4 and hardware qualification open.
- [Phase 03]: S0 evidence and claims describe deterministic behavior of the named software model; no hardware or game accuracy is implied.
- [Phase 03]: Keep owner_confirmed=no, profile_scoped_claims=none, and G4 open pending owner review.
- [Phase 03]: Retain the existing four-job configuration and 150-second idle / 240-second loaded budgets.
- [Phase 03]: C4 one-per-modeled-field recurrence is a candidate assumption and the provisional 256-clock-multiple constraint is withdrawn.

### Pending Todos

None yet.

### Blockers/Concerns

- Phase3 aggregate runtime gate owner-deferred to Phase4 by actual2026-11-11reply. The319.13s/240s measurement remains over; targets,checks,4jobs and full-run retry stop stay unchanged. Separate G4 confirmation remains pending.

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

Hypotheses still open: Phase 6/7 order; physical timing/accuracy of candidate C3 frame and C4 capture rules; SMP/DSP ratio value. C3 wrap and C4 input ordering are internally tested model behavior; G4 remains open.
- Phase 2 is complete: all 16 plans, five goal truths and seven requirements are verified. Original idle measurement passed at 127.01s / 150s; final clean-tree required lane and scheduled vector/seed lane passed. All prior runtime/approval stops are resolved; their history remains in the Phase 2 checkpoint.
- The late owner approval for loaded-only fallback was not used because original idle/final gates had already passed. No idle target remains deferred.
- Phase3 facade debug-import ratchet is implemented and independently security-verified. The accountable todo is now closed after independent security and goal verification; its old-miss runtime log is unavailable, while committed pre-fix code and current real-symbol detection remain available.
- Automated apps/tests run in the background by default. No foreground exception was needed for Phase 2.

## Deferred Items

Items acknowledged and deferred at milestone close, most recent first:

| Category | Item | Status | Deferred At | Milestone |
|----------|------|--------|-------------|-----------|
| *(none)* | | | | |

## Current Execution Outcome

- Phase3plans01–14complete. Independentsecurity(24unique threats),codefix/controlrepairandcoverageauditscomplete; all39currentrequiredrows/controls pass. Runtime319.13s exceedsloaded240s, so bounded performance diagnosis precedes G4. The actual owner deferred the aggregate timing gate to Phase4; no full retry is renewed. Prepare the concrete G4 checkpoint; profile confirmation remains unrecorded.

## Session Continuity

Last session: 2026-11-11T20:25:47.817Z
Stopped at: G4 profile confirmation; only actual owner decision remains
Resume file: .planning/phases/03-s0-vertical-slice/03-15-PLAN.md
Next actor: Owner confirms the presented bounded S0 profile or specifies amendments; no further full run is authorized.
