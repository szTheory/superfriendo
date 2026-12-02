---
milestone: planning-milestone-1
scope: Phases 1-5
audited: 2026-12-02
status: passed_with_gaps
release: none (planning label only; no tag, version or release)
scores:
  requirements: "54/58 complete as written; 4 open, all expected (LFU-04 gated; PPU-01, PPU-02, FIX-05, APU-01..04 belong to Phases 6-7)"
  phases: "5/5 verified (Phase 5 gaps_found resolved)"
  integration: "pass (one canonical lane, 42/42 after Phase 5)"
---

# Planning milestone 1 audit (Phases 1-5)

Planning milestone 1 is a planning label, not a software version (REL-02).

## Verdict: passed_with_gaps

Original intent (ROADMAP milestone boundary): a working harness, CPU vectors, S0 diagnostics, an installed artifact and a libfuturo gap list, with no playable or compatibility claim. All delivered. Remaining gaps are honest, scoped and owner-gated; none is hidden.

## Requirements coverage

Roadmap maps 58/58 requirements to phases; Phases 1-5 own 51 (14+7+11+11+8). Status of those 51:

- Complete: 50, including FND-08 (documentation gap fixed in this audit: checkbox and traceability row still said Pending although G2 was resolved 2026-11-09).
- Open: LFU-04 only (gates G6, G7; correctly unchecked).
- Complete only as scoped: LFU-01 (owner accepted 2026-12-02, `docs/decisions/lfu01-scoped-acceptance-2026-12-02.md`; runner progress/video digests not reproducible through `lf_*`), RUN-04 (observer-only, `docs/decisions/phase4-audio-scope.md`), PRF-05/PRF-01 (bounded software model, `profile_scoped_claims=none`).
- Phases 6-7 requirements (PPU-01, PPU-02, FIX-05, APU-01..04) are Pending by design and are not milestone-1 gaps.

## Phase verifications

| Phase | Report | Status |
|---|---|---|
| 1 | 01-VERIFICATION.md | passed 5/5 |
| 2 | 02-VERIFICATION.md | passed 5/5 |
| 3 | 03-VERIFICATION.md | passed 52/52 |
| 4 | 04-VERIFICATION.md | passed 5/5 criteria, 11/11 requirements |
| 5 | 05-VERIFICATION.md | gaps_found (3/5 outright); its five overclaim fixes are applied (LFU-01 and REL-01 wording scoped, RESULT.md control wording, PPU-03 path) and the two open items are closed by owner acceptance (LFU-01) and the recorded local lane pass 42/42 in 74 s at d1c80b8 (REL-01) |

## Cross-phase integration

- One canonical command (`scripts/check.sh --lane required`) covers all phases: 42/42 required rows and 42 controls PASS after Phase 5 (local, 74 s, clean tree d1c80b8). Hosted run 46794378889 passed 42/42 earlier with evidence check (one sample).
- Chain verified by those rows: Phase 1 facade/identity/ledger -> Phase 2 CPU/bus -> Phase 3 S0 machine and guest verdict -> Phase 4 installed package, runner, WASI determinism control -> Phase 5 scratch libfuturo adapter on the same S0 content. No orphaned requirement, no phase without a verification report.
- Cheap preflights re-run during this audit: `checks/claim-lint.sh` pass, `checks/inventory-lint.sh` ok. The full lane was not re-run (it needs an owner one-line yes per window).

## Documentation gaps found and fixed in this audit

1. FND-08 checkbox and traceability stale (now Complete).
2. ROADMAP progress table row for Phase 5 stale (0/TBD); phase-list line for Phase 5 said LFU-01/REL-01 partial (now reflects acceptance and lane pass).
3. Gate Register G5 row stale versus hosted run 46794378889 (annotated).
4. PROJECT.md Validated section lacked Phases 4-5; STATE.md body carried stale "next actor: plan Phase 5" text.

## Real gaps (recorded, not fixed)

- LFU-04 open: no libfuturo commit or qualified route (G6, G7). The observation-digest gap is the first candidate trigger.
- LFU-01 scoped: runner progress and video digests cannot be reproduced through `lf_*`.
- Required-lane idle 150 s target never measured (loaded runs 74-98 s pass the 240 s ceiling); hosted evidence is a single run.
- Open owner decisions carried: G6, G7, G8, G9, G10, G11; WR-05 (`.gitignore` `id_*` hides files from the rights scan); identifier registry omissions; IN-01 dead Rust residue in a few scripts; `.toolchain/` (~546 MiB) removal.
- S0 timing values (C3 frame wrap, C4 input ordering, SMP/DSP ratio) remain model assumptions. Nothing here is a hardware-accuracy or compatibility claim.
- Audio is counted silence; no waveform claim.

## Release

Not targeted (owner decision Q6). License (G10), visibility (G7) and trademark clearance (G11) are open, so no exact tested artifact can be released. No tag, version or GitHub release was created; `.planning/config.json` has `create_tag: true`, which was deliberately not exercised.

## Next phase gating (see ROADMAP Gate Register; no gate resolved here)

- Phase 6: PPU-02 and any scenario fixture are blocked by G8 (per-fixture approval, ledger, pinned commit, asset audit). G9 is not forced earlier (PPU-03: no APU port access in the candidate). Phase 6 is also unplanned (Plans: TBD) and starts with discuss/plan.
- Phase 7: blocked by G9 (IPL stance) and G3-class approvals for SPC700 vectors/programs.
