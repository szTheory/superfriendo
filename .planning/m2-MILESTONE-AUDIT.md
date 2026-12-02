---
milestone: planning-milestone-2-phases-6-7
scope: Phases 6-7 (PPU-01, PPU-02, FIX-05, APU-01..APU-04)
audited: 2026-12-02
status: passed
release: none (planning label only; no tag, version or release)
scores:
  requirements: "7/7 complete (PPU-01, PPU-02, FIX-05, APU-01 as amended by the owner, APU-02, APU-03, APU-04)"
  phases: "Phases 6 and 7 complete (model-level, local)"
  integration: "pass (required lane 48/48 in 58.71 s, owner-local 2/2, local, 7495725)"
---

# Phases 6-7 audit

Planning label, not a software version.

## Verdict: passed (closure update 2026-12-02)

Closure: the owner's "follow ur recs" (`docs/decisions/phase7-owner-batch-2026-12-02.md`) amended APU-01 and SC2 to modelled formulas and approved the S0 profile APU-label revision; W1 and the W2 boundary escapes are closed (19 APU mutants, hand-derived cases); final required lane on clean 7495725 PASS 48/48, 48 controls, 58.71 s (load 7.36 at start); owner-local 2/2, 49.09 s. Gaps 1, 2, 4 below are closed; 3 is partly closed (boundary cases killed, the full set still not run in a lane); 5, 6, 7 remain as stated. The list below is the original audit text.

Original intent: a source-built, rights-cleared scenario replayed with semantic assertions on a modelled PPU/HDMA/interrupt core, and a
native-rate SPC700/S-DSP with the IPL stance stated in every audio claim. Delivered as local, model-level, scenario-scoped results. No
hardware-accuracy or compatibility claim exists anywhere.

## Evidence
- Required lane PASS 48/48 + 48 controls, 79.28 s, clean 9f21186 (150 s idle / 240 s loaded targets, reported only; load not recorded).
- Owner-local lane PASS 2/2 (scenario-build, scenario-replay), pinned cc65. `scenario-frog-hop-001` (L4) structurally accepted against that run.
- Scheduled lane: ssts-spc700-upstream-pin first failed E_ENV (vectors not fetched), reported passing after fetch (log not retained;
  the independent verifier reproduced the pass and a 256,000/256,000 manual core run).
- Four earlier failing required runs found real defects (registry duplicate kind, two over-long claim statements, row order); fixed, not hidden.
- Independent verifications: `06-INDEPENDENT-VERIFICATION.md` (warnings closed), `07-INDEPENDENT-VERIFICATION.md` (gaps_found).
- Cheap gates after the doc changes: claim-lint, inventory-lint, audio-claim-ipl pass; required lane re-run after the claim/doc changes: PASS 48/48, 48 controls, 57.10 s, clean bc5fcbd (`--require-clean --out build/check-p7b`).

## Gaps (recorded, none hidden)
1. B1 (owner): ROADMAP SC2/APU-01 "DSP quirks at sample level" unmet; model has a B-spline, no gaussian table, no 32-slot timing, no key-on/counter-phase quirks. APU-01 unchecked.
2. W1: no mutants registered for c/apu/* and the APU part of sys.c; 8 of 17 probes survived.
3. W2: the 2,048-test spc700 sample misses DIV/DAA/DAS boundary mutants the full set kills; the full set is never run in a lane.
4. W4 (owner): S0 profile APU labels stale (`ipl_source`, `apu_shortcut`) and enforced by audio-observer; memo `docs/decisions/s0-profile-apu-labels-revision-recommendation.md`; profile unchanged.
5. W6: DSP oracles derive from the model's own text (self-consistency, not hardware).
6. Scheduled-lane pass log not retained; lane-budget.tsv has no Phase 6-7 rows; scenario replay not compared native vs WASM.
7. Carried from milestone 1: LFU-04 (G6, G7), G10 licence, G11 name/trademark; release not targeted. G6, G7, G10, G11 were not touched.

## Recommended next phases (rolling, owner confirms; updated at closure)
1. Phase 8 candidate: DSP/SPC accuracy (gaussian table, 32-slot timing, key-on and counter-phase quirks) from primary documentation and independent vectors; first needs a G3-class fixture decision.
2. Small hardening slice: a scheduled row running the core on the full spc700 set, retain the passing scheduled log, Phase 6-7 rows in `checks/lane-budget.tsv`, native-vs-WASM replay of the scenario and run `wasm-replay` (needs its window).
3. Further PPU coverage (windows, colour math, mode 7, mid-line effects) driven by a second scenario.
4. Timing fidelity and profile breadth (deferred TIM-01, CRT-01 and similar) at a milestone discussion.
5. LFU-04 and release readiness only after G6, G7, G10, G11 are decided.

Original list (before closure):
1. Hardening slice: register APU/DSP/SPC mutants with killing cases (W1), add a scheduled full-set spc700 core row (W2/W3), record Phase 6-7 lane-budget rows.
2. Owner decisions: amend APU-01 (B1) and approve the profile revision (W4); then a short follow-up to re-run the required lane.
3. Accuracy phase for the DSP: gaussian table, 32-slot timing and quirks from primary documentation and independent vectors (needs a G3-class fixture decision).
4. Further PPU coverage (windows, colour math, mode 7, mid-line effects) driven by a second scenario, plus wasm/native replay equality.
5. LFU-04 and release readiness only after G6, G7, G10, G11 are decided.
