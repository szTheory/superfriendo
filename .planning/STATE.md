---
gsd_state_version: "1.0"
current_phase: 12
current_phase_name: Cartridge and Region Breadth
current_plan: "8 of 8 (Phase 12: 12-08 complete)"
status: phase_complete
stopped_at: Completed 12-08-PLAN.md
last_updated: "2026-12-03T07:00:00.000Z"
last_activity: 2026-12-03
last_activity_desc: Plan 12-08 executed (verifier triage: test rows, claim wording, PAL stop record, final tree lane 132.97 s idle; CRT-01 and CRT-02 closed for the native part; handoff)
state_head: 9ba3734da85bb72587665d07b44459dd157320af
progress:
  total_phases: 12
  completed_phases: 12
  total_plans: 94
  completed_plans: 90
  percent: 100
---

# Project State

## Project Reference

See: .planning/PROJECT.md (updated 2026-11-11)

**Core value:** Every SNES/Super Famicom support claim is tied to a named hardware/region/cartridge profile and reproducible evidence, on a deterministic machine core independent of host concerns.
**Current focus:** Phase 12 (Cartridge and Region Breadth) is complete for the native part (narrowed, local, model-level; PAL stopped at the source gate). No further phase is planned; owner items are in `.planning/phases/12-cartridge-and-region-breadth/12-HANDOFF.md`. Phase 11 is complete (the WASI half ran once on 37678e6 under an owner yes on 2026-12-03, PASS, one recording, determinism control only; window consumed). Phases 1-10 are complete (milestones 1 and 2 closed or complete without a release; Phase 10 evidence hardening complete locally).

## Current Position

**Update 2026-12-02 (Phase 7 COMPLETE):** the owner's "follow ur recs" (`docs/decisions/phase7-owner-batch-2026-12-02.md`) amended ROADMAP SC2 and APU-01 to modelled DSP formulas (hardware-accurate quirks later, needing a G3-class fixture decision) and approved the S0 profile APU-label revision (`docs/decisions/G4-profile-revision-apu-labels.md`, successor scope record `docs/decisions/phase7-audio-scope.md`; the old G4 hash stays traceable). W1 closed (19 APU mutants). Final required lane on clean 7495725: PASS 48/48, 48 controls, 58.71 s, load 7.36 at start; owner-local 2/2 in 49.09 s; the first attempt on 3783400 failed 45/48 on a hard-coded confirmation date in the runner (fixed). Evidence: 07-VERIFICATION.md. Nothing pushed or tagged; G6, G7, G10, G11 untouched.

Earlier update (superseded): **Update 2026-12-02 (Phases 6-7 close):** Phase 6 COMPLETE (required lane 48/48 in 79 s and owner-local lane 2/2 on 9f21186, local). Phase 7 executed and lane-verified but NOT marked complete: independent verification (`.planning/phases/07-audio-subsystem/07-INDEPENDENT-VERIFICATION.md`) is gaps_found because the ROADMAP text "DSP quirks at sample level" is unmet (owner decision B1); APU-02..04 complete. Lane timing 79.28 s vs 150 s idle / 240 s loaded targets (reported, not enforced; load not recorded). Four earlier failing required runs (registry duplicate kind, two over-long claim statements, identity-validate order) were real defects, fixed. Audit: `.planning/m2-MILESTONE-AUDIT.md`. No tag, version or release. G6, G7, G10, G11 untouched.

Phase: 12 (Cartridge and Region Breadth) complete for the native part 2026-12-03 (`12-INDEPENDENT-VERIFICATION.md` PASS WITH WARNINGS, all findings dispositioned in `12-VERIFIER-RESPONSE.md`); Phase 11 (Save States and Trace Tooling) closed 2026-12-03 (`11-VERIFICATION.md` passed after the WASI window: native half delivered, WASI half run once on 37678e6, PASS, one recording, determinism control only); plans 11-01 to 11-08 executed locally (summaries on disk), 11-09 (verifier triage) executed with the WASM window ask left to the orchestrator. Phases 1-10 complete (Phase 10: `10-VERIFICATION.md` passed with declared warnings).
Current Plan: 8 of 8 (Phase 12: 12-08 complete)
Total Plans in Phase: 8
Status: Phase 12 complete for the native part (narrowed; local, model-level, L0 diagnostic-only; PAL stopped, REG-01 stays v2). Open owner items, neither a blocker: optional PAL slice from two community sources (default stays stopped); the Phase 11 WASM window was approved and consumed on 37678e6 (2026-12-03, PASS, 19.79 s); a repeat needs a new ask
Last activity: 2026-12-03 — Plan 12-08 executed (verifier triage: HiROM work-RAM and low-half rows, SRAM version-0 row, `cart-sram-001` trace wording, PAL manual re-read against the recorded hash and decision record, final tree lane PASS 52/52 in 132.97 s idle, CRT-01 and CRT-02 closed for the native part, handoff)

Checkpoint: Plan 04-09 results are in 04-RUNTIME.md and 04-09-SUMMARY.md. Plan 04-10 local CI review and consumer handoff are recorded; no external CI action occurred.

Progress: [██████████] 100% (Phases 1-12 complete, Phases 11 and 12 native part only; Phases 6-10 local and model-level; no release)

## Performance Metrics

**Velocity:**
- Total plans completed: 53
- Average duration: -
- Total execution time: 0 hours

**By Phase:**

| Phase | Plans | Total | Avg/Plan |
|-------|-------|-------|----------|
| 01 | 17 | - | - |
| 02 | 16 | - | - |
| 03 | 15 | - | - |
| 10 | 5 | - | - |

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
| Phase 03 P15 | 25min | 2 tasks | 15 files |
| Phase 04 P01 | 96min | 3 tasks | 9 files |
| Phase 04 P02 | 62min | 2 tasks | 10 files |
| Phase 04 P03 | 40min | 2 tasks | 10 files |
| Phase 10 P04 | 15min | 3 tasks | 4 files |
| Phase 10 P05 | 60min | 3 tasks | 9 files |
| Phase 11 P01 | about 3h | 3 tasks | 20 files |
| Phase 11 P02 | 2h | 3 tasks | 15 files |
| Phase 11 P03 | about 1h | 3 tasks | 12 files |
| Phase 11 P04 | 25min | 3 tasks | 5 files |
| Phase 11 P05 | 25min | 3 tasks | 10 files |
| Phase 11 P06 | about 2h | 3 tasks | 23 files |
| Phase 11 P07 | 75min | 3 tasks | 10 files |
| Phase 11 P08 | 70min | 3 tasks | 11 files |
| Phase 11 P09 | about 3h | 2 tasks | 20 files |
| Phase 12 P01 | 70m | 3 tasks | 8 files |
| Phase 12 P02 | about 45min | 3 tasks | 15 files |
| Phase 12 P03 | about 50min | 4 tasks | 16 files |
| Phase 12 P04 | multi-hour | 3 tasks | 16 files |
| Phase 12 P05 | 70min | 3 tasks | 13 files |
| Phase 12 P06 | 25min | 3 tasks | 6 files |
| Phase 12 P07 | 70min | 3 tasks | 8 files |
| Phase 12 P08 | about 2h | 3 tasks | 11 files |

## Accumulated Context

### Decisions

- [Phase 6/7 2026-12-02]: FIX-05 complete (claim.l3-no-expected-note, commit 887a5b3). Phase 6/7 context and outlines written; stops: cc65 toolchain pin (G1-class owner decision) for the scenario build, exact spc700 sample confirmation, and emulator work not attempted. No lane window used.

- [Phase 6 2026-12-02]: 06-06 executed locally: xkq_read_wram + guest.wram.ADDR.WIDTH expectation field, REC_MAX_END 100000000, pixel assertions beyond frame 64, checks/scenario-replay.sh (owner-local, L4) passes standalone with the model-derived WRAM state and 23 hand-derived pixels (no model/core timing disagreement found); claim claims/owner-local/scenario-frog-hop-001.claim recorded, not citable until an owner-local lane run. PPU-01 and PPU-02 complete locally; required, owner-local and throughput windows not run. See 06-VERIFICATION.md.
- [Owner batch 2026-12-02]: G8 approved in principle (Castle Platformer NTSC rebuild at castle_platformer 79e2eb4e7470, unclear-provenance assets excluded; ledger entry, asset audit and rights checks still required before vendoring); G9 option (a) clean-room IPL with an explicit IPL-fidelity line; G3 spc700 pinned vectors approved in principle (per-fixture record and ledger row first), spctest deferred; G6, G7, G10, G11 unresolved. No lane window granted. See docs/decisions/phase6-7-owner-batch-2026-12-02.md.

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
- [Phase 03]: S0 timing values unresolved by sources remain named deterministic model assumptions; the owner confirmed the exact bounded software-model profile on 2026-11-11, while profile_scoped_claims stays none and hardware accuracy remains unqualified.
- [Phase 03]: Keep profile-owned C3/C4 rules and independent beam/audio phase mappings while leaving poweron-v1 unchanged; preserve canonical machine identity and the L0 toy adapter.
- [Phase 03]: The source-built guest owns its PASS/FAIL comparison and report writes; generated images are build-only and do not depend on SRAM.
- [Phase 03]: Multi-output generators use optional exact fixture ID/path inputs for ledger requests; single-output generator callers remain compatible.
- [Phase 03]: Historical rights false positives are disposed only by exact immutable blob and match identity, with same-path unrelated-secret history controls retained.
- [Phase 03]: Keep immutable ROM bytes and length in a caller-owned envelope tail, outside serialized mutable state.
- [Phase 03]: Execute the generated PASS/FAIL guests through the canonical CPU and bus; unsupported device windows remain open bus in this ROM-only tracer.
- [Phase 03]: Map supported full-bank LoROM windows alongside upper-window aliases and WRAM; ignore writes to cartridge ROM.
- [Phase 03]: The installed S0 report is copied from the guest-owned WRAM range; no debug endpoint is exposed.
- [Phase 03]: At the 03-14 checkpoint the S0 candidate was owner-unconfirmed; generated guest evidence alone does not qualify hardware accuracy. The separate G4 decision is now recorded in docs/decisions/G4-first-profile.md.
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
- [Phase 03]: HDMA and hardware-accuracy claims remain excluded; G4 was still open at this point in the implementation history.
- [Phase 03]: Plan 03-11: keep the host mask in B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R order and explicitly translate to the manual's reversed CPU register fields.
- [Phase 03]: Plan 03-11: the 16-bit pad report contains twelve buttons and four reserved zeros; SD16 is separate, while later unused manual reads idling high remain a candidate-model choice.
- [Phase 03]: Plan 03-11: withdraw ADR 0003's provisional 256-master-clock multiple constraint because 357368 is not divisible by 256 and no cited source established that constraint; retain one-per-field recurrence only as a candidate.
- [Phase 03]: Plan 03-11: exact input capture edges, event tie ordering and recurrence are deterministic candidate behavior; they do not confirm hardware accuracy or lift G4.
- [Phase 03]: S0 silent audio sample accounting uses the candidate epoch 0 and exact 4000/2684659 rational ratio; this is model consistency, not hardware rate evidence.
- [Phase 03]: S0 public audio reads expose repeatable zero-filled stereo chunks with counts and actual elapsed clocks; frame counts use exact wrap boundaries and report instruction overshoot separately.
- [Phase 03]: Plan 03-13: the full 312948-byte S0 state matches across LAZY/EAGER_ACCESS and four target partitions; trace, strategy, and external resource boundaries remain explicit.
- [Phase 03]: Plan 03-13: public refusal and allocation twins preserve active sessions; same-core evidence leaves G4 and hardware qualification open.
- [Phase 03]: S0 evidence and claims describe deterministic behavior of the named software model; no hardware or game accuracy is implied.
- [Phase 03]: The owner confirmed the exact bounded model at G4 on 2026-11-11; retain profile_scoped_claims=none and hardware_revision=model-not-qualified.
- [Phase 03]: Retain the existing four-job configuration and 150-second idle / 240-second loaded budgets.
- [Phase 03]: C4 one-per-modeled-field recurrence is a candidate assumption and the provisional 256-clock-multiple constraint is withdrawn.
- [Phase 03]: Owner confirmed the exact bounded S0 NTSC/LoROM software-model profile on 2026-11-11; profile_scoped_claims remains none and hardware_revision remains model-not-qualified (docs/decisions/G4-first-profile.md).
- [Phase 04]: Installed xkq-run shares the existing replay parser, expectation parser, SHA helper and xkq facade with xkq-replay.
- [Phase 04]: Reuse package and fixture prerequisites only when the current run receipt, source tree, passing producer rows and required artifacts agree.
- [Phase 04]: Raw output-file hashes and replay repeatability digests remain distinct and do not establish accuracy or content rights.
- [Phase 04]: Package-bound xkq-run records complete package, source, fixture, workload, profile and raw-output identities; source-tree consumer output uses a distinct unbound format.
- [Phase 04]: Sanitizer evidence compiles the existing ASan+UBSan flags into each installed runner and consumer host translation unit, not only the libraries or link.
- [Phase 04]: Installed S0 API contracts stay in the existing consumer and expose no facade debug symbols.
- [Phase 04]: Exact CTest inventory comparison preserves duplicate names and rejects missing or skipped cases.
- [Phase 04]: S0 audio remains a counted-silence model; these checks make no waveform or hardware-accuracy claim.
- [Phase 04]: Use the exact owner-approved wasi-sdk 27 archive as a project-local build tool. Its corrected pinned source-license basis is recorded; SDK redistribution and project licensing remain unselected. Keep native CMake canonical and Docker optional until a v27 image digest and concrete contributor/CI benefit are established.
- [Phase 10]: 10-05: verifier warnings W2-W4 declared as not_tested; W1 reworded; DAA 0x9A stated as input absent from the set
- [Phase 11]: 11-01: snapshot restore refuses pins_emx != 0; facade tracer is an installed contract case because the mutant harness links the core object only
- [Phase 11]: 11-01: lane budget enforced as running total of attributed seconds (10 of 40 s used)
- [Phase 11]: Restore requires cursor and audio clock equal the clock and no pending line (settle invariants); the differential found the preflight accepts up to 262 pending lines that settle faults on
- [Phase 11]: Mutant sweep job bound min(8, ncpu) to hold the required lane; lane running total 19 of 40 s after 11-02
- [Phase 11]: 11-03: accumulators derived from the restore output except chunk_index, next_event and audio_boundary_clock (stored in the sidecar); a fourth capture point added; snapshot-roundtrip stays a required row
- [Phase 11]: 11-04: DEV2-M7 ceiling 91; twelve snapshot mutants each killed by exactly its hand-derived set (89 plus none); writer row also killed by pre-existing s0.dma-stall
- [Phase 11]: 11-06: trace step is one advance(1) call; kind rule idle/cpu/dma(r=2d)/mixed; default hash-every 1, row uses 20
- [Phase 11]: 11-07: record differences are named rec[I].SUB (rec.count, footer.KEY); a trace without footer is a cut trace (eof); --bytes checks length first; tool mutants sweep inside the trace-diff row, not in checks/mutants.tsv
- [Phase 11]: 11-08: budget measure is wall-clock delta against B0 at idle (+32.6 s of +40 s); WASI snapshot workload is the S0 PASS guest (runner refuses snapshot options with --workload-content-sha256); WASM window not approved
- [Phase 11]: 11-09: resume cursor derived from the snapshot queue count (verifier W1); W2 closed by cases without new mutants; STA-01 and DBG-01 stay Pending (native done, WASI pending owner window) until the orchestrator closes Phase 11
- [Phase 12]: DEV2-M8: required mutant table stays 91 plus none; two separate tables of at most 8 rows with own counts, swept by --table/--expect/--id; required sweep excludes cart.* and sram.*
- [Phase 12]: 12-02: HiROM under s0-ntsc-hirom (core and facade only); sizeof(xkq_core_snes) pinned per pointer width; (mapping 1, sram_allowed 1) is a permanent snes.sram-unsupported; $40-$7D mirror stays community-sourced
- [Phase 12]: 12-04: SRAM window, blank-is-zero and no write protection are model conventions (weakly sourced); header size vs length checked length first
- [Phase 12]: 12-05: SRAM guest numbers are spec literals; header size 4096 over a 2048 body is sram.size, a 4148-byte file is sram.length
- [Phase 12]: 12-06: hirom-31-accept mutates the validator mode line, not the predicate (predicate only feeds the ambiguity test, no 31 decoy case, so it would survive); both mutant tables swept 8/8 exactly as declared, scheduled not required
- [Phase 12]: 12-07: fuzz default control repaired in checks/fuzz-parsers.sh (plant_after), no c/ change; claims cite required rows only
- [Phase 12]: 12-08: verifier survivors x-h-wram7f, x-h-7d-low, x-s-version killed by permanent test rows (not added to the 8-row scheduled tables); cart-sram-001 says the trace shows touched RAM cells; PAL manual negative re-read against the recorded PDF hash, REG-01 stays v2; CRT-01 and CRT-02 closed for the native part only

### Pending Todos

- None. The Phase 4 runtime qualification todo was closed 2026-12-01 (`.planning/todos/done/2026-11-11-qualify-required-lane-runtime.md`); residue: idle 150s not measured.

### Blockers/Concerns

- Phase3 aggregate runtime gate owner-deferred to Phase4 by actual2026-11-11reply. The319.13s/240s measurement remains over; targets,checks,4jobs and full-run retry stop stay unchanged. G4 is confirmed for the exact bounded model; Phase3 final goal verification passed and the phase is complete.

Blocking-human gates (owner). G1, G2 and the Phase 2 SingleStepTests 65816 approval under G3 are resolved; G4 is confirmed for the exact bounded model. G5's private-hosting scope is approved, but repository creation/upload awaits connector capability; G6 onward remain open, and future fixtures still need per-fixture G3 approval; full register in ROADMAP.md:
- G1 toolchain acceptance — RESOLVED 2026-11-09 (accept, via the owner's "follow ur recs"); now moot after G2. Residual: the pinned toolchain stays in git-ignored `.toolchain/` (~546 MiB) until the owner removes it (`rm -rf .toolchain`)
- [Phase 1] WR-05 open owner decision: `.gitignore` `id_*` hides `id_*`-named files from git, the tree hash and the rights/ledger scans (locked D-26 denylist, pinned in checks/check-rights.sh)
- [Phase 1] Carry-over: identifier registry (docs/identifiers.tsv) omits `xkq-contract`, `XKQ_*` variables, refusal ids and check tokens; dead Rust residue (IN-01) remains in a few scripts; LANGUAGE-DECISION.md prose in the Judgement paragraph still reads `status=proposed` (its machine keys are confirmed; section (e) is byte-pinned and not editable)
- G2 implementation language — RESOLVED 2026-11-09: owner confirmed C17 with CMake only (owner_decision=confirm-c17 in LANGUAGE-DECISION.md, status=confirmed); the Rust skeleton is deleted and the dual-core exception is closed.
- G3 per-fixture approval (SingleStepTests 65816) — RESOLVED 2026-11-10; owner approval is recorded in docs/decisions/G3-ssts65816.md before the fixture entered the repo and fast gate. Future fixtures still require separate approval.
- G4 first-profile confirmation — RESOLVED 2026-11-11 for the exact bounded diagnostic model; no profile-scoped claim or hardware qualification is active.
- G5 private `szTheory/xkq` source/history upload and recurring trigger scope approved 2026-11-12; GitHub connector lacks repository creation/full-history push, and hosted execution still needs the separate runtime window.
- G6 sibling-repo authority, G7 public/private — Phase 5 (scratch proof needs neither)
- G8 scenario fixture approval — before Phase 6 assets enter repo
- G9 SPC700 IPL stance — before Phase 7 (or Phase 6 if Phase 5 finds the handshake is needed)
- G10 license, G11 name/trademark clearance — before any copying, public repo, public name or release

Hypotheses still open: Phase 6/7 order; physical timing/accuracy of candidate C3 frame and C4 capture rules; SMP/DSP ratio value. C3 wrap and C4 input ordering are internally tested model behavior; G4 confirms the candidate only and does not resolve its physical assumptions.
- Phase 2 is complete: all 16 plans, five goal truths and seven requirements are verified. Original idle measurement passed at 127.01s / 150s; final clean-tree required lane and scheduled vector/seed lane passed. All prior runtime/approval stops are resolved; their history remains in the Phase 2 checkpoint.
- The late owner approval for loaded-only fallback was not used because original idle/final gates had already passed. No idle target remains deferred.
- Phase3 facade debug-import ratchet is implemented and independently security-verified. The accountable todo is now closed after independent security and goal verification; its old-miss runtime log is unavailable, while committed pre-fix code and current real-symbol detection remain available.
- Automated apps/tests run in the background by default. No foreground exception was needed for Phase 2.
- Phase04 audio interpretation was approved on 2026-11-12: audio remains observer-only, S0 counted silence is unchanged, and machine waveform work remains Phase7. For the SDK, the owner confirmed the corrected license basis and local install on 2026-11-12. Its empty bundled notice inventory is reconciled against pinned source files in `docs/decisions/phase4-second-target.md`; no SDK redistribution is authorized.
- The 04-06 bounded native/WASI proof historically passed on the same generated S0 workload. Its retained `evidence.tsv` was removed when the canonical output directory was cleaned; only partial input copies remain under `build/evidence/phase04-wasi-replay/run.cZ8Va0/`. That line is superseded for RUN-05 (see the next bullet). The recorded result proves one determinism-control case only, not hardware accuracy, performance, the full lane, hosted CI, browser support or release readiness.
- Plan 04-09 used the one exact approved required-lane window and all three approved throughput samples. The lane failed after 555.93 seconds (26/42 rows; 240-second target exceeded), throughput passed, and neither window may be retried. The runtime todo remains pending.
- The active relocated-build helper now rejects non-C implementations before build/tool setup. C17 with CMake is the only implementation path; old Cargo/Rust tracer artifacts remain historical evidence and are not used by the emulator build.
- Owner batch approval 2026-12-01 (Q1 scheduler, Q3 gh route, Q4 RUN-05 re-run, Q5 read-only Phase 5 prep): docs/decisions/phase4-owner-batch-2026-12-01.md. Local lane, throughput, hosted windows and G5 amendments still need a one-line yes on the frozen candidate.
- RUN-05 WASI replay re-run passed on 2026-12-01 under the Q4 grant (re-run only; no lane, throughput or hosted window): evidence `build/evidence/phase04-wasi-replay/run.2w6ORD/evidence/evidence.tsv` (retained outside build/check), equal native and WASI digests for the same recording, both exit 0, RUN-05=verified determinism_control_only, no browser or hardware claim. An earlier attempt failed on Finder `.DS_Store` files in `.tools/wasi-sdk-27.0`; they were removed and the four SDK dirs made read-only. Recorded in 04-RUNTIME.md; this supersedes "No replay rerun is authorized" for RUN-05 only.
- Q1 DAG row scheduler is implemented (quick 261201-lqr) but unmeasured: `scripts/check.sh --workers N` (default 3), `checks/dag.tsv`, cap 4 build jobs, `E_BLOCKED:<producer>` dependents; `--workers 1` is byte-identical to the old serial runner on the golden scenarios. Simulated lane time only (not a measurement): 396s serial, 284s at 2 workers, 245s at 3, 238s at 4. The 150s idle target is missed and the 240s loaded target is NOT met at 3 workers in simulation. No lane window was consumed and no target or timeout changed.
- Build-job cap 4 to 8 and default workers 3 to 4 owner-approved 2026-12-01 (quick 261201-n5y): docs/decisions/phase4-build-cap-2026-12-01.md. Simulated lane time (SIMULATION, not a measurement) at cap 8: 396s serial, 200s at 2, 173s at 3, 158s at 4, 149s at 6 workers; 150s idle target still expected missed, 240s loaded is the bar. Measured NON-QUALIFYING scratch comparison of 27 rows (not lane evidence): 161s at --workers 1, 63s at --workers 4. No window consumed or granted, no target or timeout changed; local lane, throughput and hosted windows still need their own one-line yes on the re-frozen candidate; older approval records with max_build_jobs=4 no longer match.
- Required-lane window at c7e1097b78e0 (run 20261201T221355Z-22343) is consumed and must not be retried: 83.19s at load 42.85 (loaded, budget ok), 42/42 rows and controls PASS, identity ok, but final FAIL exit 3 from latent `RECONCILE E_ORPHAN` (ci-workflow.sh, installed-runner.sh, package-manifest.sh; also present at 9038d34). Quick 261201-nzm references them from three scheduled rows (required lane still 42 rows, no target or timeout change) and adds scripts/tests/lane-accounting.sh as a no-execution preflight. The candidate moved, so it must be re-frozen. Not qualified: no passing required lane, throughput or hosted run exists. [Superseded 2026-12-01 by the next bullet for the local lane and throughput; hosted CI remains unevidenced.]
- Consumed windows at 5278d4bd54dc (2026-12-01, recorded in 04-RUNTIME.md): required lane PASS 42/42 rows and 42 controls in 98.17s in loaded mode (load1 31.24, 18 CPUs; 240s ceiling ok; idle 150s not measured); 3/3 throughput samples pass (25,420,437 / 31,066,790 / 29,613,266 master clocks per host second, same identified workload, host under load). Both windows are consumed and must not be retried. The first throughput command was refused before starting (`runtime.concurrent-or-locked`) because Finder had written a `.DS_Store` into the leftover `.runtime-lock`; the directory held nothing else and was removed by hand. Recommend closing Finder windows on the repository before any window. PRF-10 and RUN-04 are marked complete with stated bounds; FND-05 and FND-06 stay Pending (no hosted run).


### Quick Tasks Completed

| # | Description | Date | Commit | Directory |
|---|-------------|------|--------|-----------|
| 261201-l8w | Phase 4 unblock step 1: autonomous cleanups, preflights, DAG scheduler prototype | 2026-12-01 | 513b42c | [261201-l8w-phase-4-unblock-step-1-autonomous-cleanu](./quick/261201-l8w-phase-4-unblock-step-1-autonomous-cleanu/) |
| 261201-lqr | Phase 4 DAG row scheduler for scripts/check.sh (owner-approved Q1) plus RUN-05 bookkeeping | 2026-12-01 | 22b3b00 | [261201-lqr-phase-4-dag-row-scheduler-for-scripts-ch](./quick/261201-lqr-phase-4-dag-row-scheduler-for-scripts-ch/) |
| 261201-n5y | Raise Phase 4 build-job cap 4 to 8 and default workers 3 to 4 (owner-approved) | 2026-12-01 | 4e994a0 | [261201-n5y-raise-phase-4-build-job-cap-4-to-8-and-d](./quick/261201-n5y-raise-phase-4-build-job-cap-4-to-8-and-d/) |
| 261201-nzm | Fix E_ORPHAN reconcile failure: scheduled inventory rows for 3 helper checks, lane-accounting preflight, record consumed lane window | 2026-12-01 | 01a454f | [261201-nzm-fix-e-orphan-reconcile-failure-inventory](./quick/261201-nzm-fix-e-orphan-reconcile-failure-inventory/) |
| 261201-oaa | Record passing Phase 4 required lane (98.17s loaded) and throughput windows; update requirement statuses | 2026-12-01 | 967e45f | [261201-oaa-record-passing-phase-4-required-lane-and](./quick/261201-oaa-record-passing-phase-4-required-lane-and/) |
| 261201-p2g | Record hosted run 46765782584 result (LLVM install step failed, lane never ran); FND-05/06 stay open | 2026-12-01 | f0e07b9 | [261201-p2g-record-hosted-run-46765782584-result-llv](./quick/261201-p2g-record-hosted-run-46765782584-result-llv/) |
| 261201-pgn | Hosted probe track: decision record, bottle-claim correction, local probe branch (unpushed) | 2026-12-01 | 60b66f4 | [261201-pgn-hosted-probe-track-decision-record-and-l](./quick/261201-pgn-hosted-probe-track-decision-record-and-l/) |

## Deferred Items

Items acknowledged and deferred at milestone close, most recent first:

| Category | Item | Status | Deferred At | Milestone |
|----------|------|--------|-------------|-----------|
| *(none)* | | | | |

## Current Execution Outcome

- Phases 1-4 complete (Phase 4 closed 2026-12-02, see 04-VERIFICATION.md; the next sentences are historical). Phase 4 Plans 01-09 complete. The required lane now has a passing consumed local window (PASS 42/42 rows and controls, 98.17s, loaded mode, 240s ceiling ok, idle 150s not measured) and throughput passed, both at candidate 5278d4bd54dc; PRF-10, RUN-04 and RUN-05 are complete with stated bounds. Plan 04-10 Task 2 (handoff) is done; Task 1 is blocked. Phase 4 stays open only for hosted CI (the owner must amend the G5 4-minute hosted lane-step cap and separately grant a hosted-run window; a GitHub route with repository creation and full-history push capability is also still needed) and the final handoff re-seal to the final candidate. The profile remains unqualified; the milestone is incomplete.
- Hosted run 46765782584 (candidate 0d373547c6ac, 2026-12-01) concluded failure: `Install the pinned LLVM 21 bottle` failed with `Invalid tap name: '/users'` and the required lane never started. Correction (quick 261201-pgn): the formula checksum printed `llvm@21.rb: OK`, then `Invalid tap name: '/users'` 0.87 s later; no bottle checksum line appeared, so the bottle was not reached. The failing command is not named in the log (`brew --cache --force-bottle` with a path is most likely, `brew install --force-bottle --formula` with a path possible; neither confirmed). See docs/decisions/phase4-hosted-probe-2026-12-01.md for the owner-approved probe track. No hosted lane wall time or critical path was measured. The hosted window is consumed (`hosted_consumed=yes`), Actions are disabled and the repository has 1 run. FND-05 and FND-06 stay Pending. A second GitHub-only defect class is now on record (the first was the HTTP 422 parse rejection); local static checks did not predict either.
- Hosted run 46772683523 (candidate 0866d9e253dc, window 2, 2026-12-01) concluded failure: `Install the pinned LLVM 21 bottle` failed after about 24 s with `ENV: pinned LLVM installation exceeds 4 GiB`, after the install had succeeded. Root cause: the size was measured with a symlink-following `du` (5,221,488 KB) against real usage of 1,598,436 KB (about 1.5 GiB) and the unchanged 4 GiB ceiling; the original step measured a nonexistent path and passed fail-open, which masked it. The Wasmtime step, toolchain validation and the lane were skipped, so no hosted lane wall time was measured and the 150/240 targets have no hosted verdict. Window 2 is consumed (`hosted_consumed=yes`), Actions are disabled, the repository has 4 runs (about $0.25 estimated). FND-05 and FND-06 stay Pending. Lesson: install-only probes stopped one step short of the real path; a probe must exercise every step up to and including the lane before an evidence window is spent.
- Hosted run 46786464626 (candidate fe75ff4a1ff2, window 3, 2026-12-02) concluded failure: the required lane PASSED (42/42 required, 42 controls, 73 s on a 5-CPU hosted runner, one sample against the unchanged 150/240 targets), then `Collect required evidence` failed with `ci.evidence.copy-environment`. Root cause 1: the environment report lies inside the evidence directory, so the collector copied a file onto itself. Root cause 2: the collector read the run identity from inside the run directory, but the real runner writes it at `build/check/run-identity.txt` (the parent), so the artifact has no identity and `--evidence-check` refuses with `ci.evidence.source-tree`. Hosted evidence is incomplete; the lane result is a PASS; closing FND-05/FND-06 on this artifact would be an owner disposition and is NOT recorded. Window 3 is consumed (`hosted_consumed=yes`), Actions are disabled, the repository has 6 runs (about $0.45 estimated). Lesson: prove the evidence path against a layout produced by the real runner before any evidence window.

- Phase 7 (2026-12-02, local standalone checks only, no lane window): 07-01..07-06 standalone APU units and 07-07 integration executed. `xkq_core_sys` now owns the SPC700, S-DSP, 64 KiB ARAM, clean-room IPL and a raw 32 kHz S16 stereo ring; `$2140-$217F` reach the SMP ports; the Phase 3 port shortcut is gone and runner labels read `ipl=clean-room-original`, `audio=dsp-model-native-32khz`, `apu-port-shortcut=none`. APU-01..APU-04 complete locally with stated limits (original B-spline, not the hardware gaussian table; DSP hardware quirks and 32-slot timing not modelled; SMP 1.024 MHz ratio is a model assumption). The required lane with the new rows then PASSED 48/48 in 79.28 s on 9f21186 (local; see 07-VERIFICATION.md Lane evidence); `checks/lane-budget.tsv` has no Phase 7 rows. The profile file `profiles/s0-ntsc-lorom.profile` still says `ipl_source=not-executed;later-gate` and `apu_shortcut=labelled-silence;...`; changing it moves `profile_sha256` anchored in G4 and `phase4-audio-scope.md`, so it needs an owner-confirmed revision. See `.planning/phases/07-audio-subsystem/07-VERIFICATION.md`.

## Session Continuity

Last session: 2026-12-03T06:02:58.763Z
Stopped at: Completed 12-07-PLAN.md
Resume file: None

Next actor: Phase 11 is owner-approved and ready to plan (no gate pending); owner decisions still needed for release items. Phases 1-10 are complete (planning milestone 1 closed without a release; planning milestone 2 audited in `.planning/m2-MILESTONE-AUDIT.md`, scope extended to Phases 6-9). Owner decisions still needed: G6, G7 (LFU-04), G10, G11, a G3-class fixture decision before any DSP-accuracy phase, and the choice of the next phase (timing fidelity and profile breadth, or release readiness). A new WASM parity window is requested only when the next core change makes it worthwhile (`docs/decisions/phase9-half-colour-rule-2026-12-02.md`). Historical text about Phases 5-7 gates is superseded.
- Hosted run 46794378889 (window 4, A2 b614af9b71dd, 2026-12-02) concluded success: lane 42/42 in 61 s, `--evidence-check` passed; FND-05 and FND-06 Complete. Window consumed; Actions disabled; 8 runs (an extra push-triggered run started when Actions was enabled), about $0.65 estimated.

**Phase 11 close (2026-12-03):** DBG-01 complete for the native part; STA-01 Complete, narrowed: the WASM window ran once on 37678e6 (owner "follow ur recs" 2026-12-03, PASS, 19.79 s, one recording, determinism control only; digest `docs/evidence/phase11-wasm-window-digest.md`); the window is consumed. Idle required-lane reading on 37678e6 is in `docs/checks.md`. Nothing pushed or tagged; G6, G7, G10, G11 untouched. Next: Phase 12.
