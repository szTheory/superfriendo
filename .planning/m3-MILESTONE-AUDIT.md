---
milestone: planning-milestone-3
scope: Phases 10-12 (HRD-02..05, STA-01, DBG-01, CRT-01, CRT-02; REG-01 stopped at the PAL source gate and deferred)
audited: 2026-12-03
status: tech_debt
release: none (planning label only; no tag, version or release; git.create_tag=false)
scores:
  requirements: "8/8 in scope Complete at their narrowed scopes; REG-01 stopped (v2, future milestone)"
  phases: "3/3 verified (10 passed with declared warnings, 11 passed, 12 passed after the missing report was written at this audit)"
  integration: "pass (required lane 52/52, 52 controls, about 191 s loaded, b72c35e, local)"
---

# Planning milestone 3 audit (Phases 10-12)

Planning label, not a software version. m1 = Phases 1-5, m2 = Phases 6-9, m3 = Phases 10-12 (defined once in ROADMAP). Authority: `docs/decisions/milestone-3-close-owner-batch-2026-12-03.md` and the earlier approvals `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md`, `docs/decisions/phase11-wasm-window-2026-12-03.md`, `docs/decisions/phase12-pal-source-gate-2026-12-02.md`. The audit was assembled by a read-only fan-out (requirements-vs-evidence, blocked-item inventory, hygiene survey) plus an adversarial pass, and reconciled by the executor. It did not re-run the phases' windows.

## Verdict: tech_debt (not gaps_found)

Every in-scope requirement is evidenced at the narrowed scope it claims, no claim over-claims hardware accuracy or compatibility, and every phase has a fresh-context verification with every finding dispositioned. The debts below are real and are carried, not hidden.

## Requirements vs evidence

| Req | Scope as closed | Evidence | Verdict |
|-----|-----------------|----------|---------|
| HRD-02 | seeded parser fuzz rows (recording, ROM header, facade load, snapshot) with planted-defect controls; native, not coverage-guided; no claim cites them | `checks/fuzz-parsers.sh`, `10-VERIFICATION.md` | OK |
| HRD-03 | generated `docs/claims-report.md` fails on drift or an uncovered claim | `checks/claims-report.sh --check` (17 claim sections at this audit) | OK |
| HRD-04 | 77 registered Phase 8-9 mutants (later 91 with Phase 11), each killed by exactly its declared cases; DEV2-M6 ruling | `checks/mutants.tsv`, `docs/checks.md` | OK, model-level, surviving gaps declared not_tested |
| HRD-05 | fresh-context verifier covered Phases 8-9, every finding dispositioned; L4 means replay reproducibility only | `10-INDEPENDENT-VERIFICATION.md`, `10-VERIFIER-RESPONSE.md`, `claims/RUNGS.md` | OK |
| STA-01 | native snapshot round trip at four capture points; one WASI window (37678e6, one recording, 19.79 s) as a determinism control only | `claims/state-snapshot-001.claim` (L0), `docs/evidence/phase11-wasm-window-digest.md`, `11-VERIFICATION.md` | OK, narrowed |
| DBG-01 | native first-divergence trace and diff with negative controls; trace of a resumed run and trace under WASM not tested | `claims/debug-trace-001.claim` (L0) | OK, narrowed |
| CRT-01 | HiROM `$21`/`$31` on the non-G4 profile `s0-ntsc-hirom`, ExHiROM refused; no hardware observation, no runner, package, snapshot or WASI | `claims/cart-hirom-001.claim` (L0), `12-INDEPENDENT-VERIFICATION.md` | OK, narrowed |
| CRT-02 | LoROM battery SRAM on the non-G4 profile `s0-ntsc-lorom-sram`; snapshots of SRAM carts refused; no battery behaviour | `claims/cart-sram-001.claim` (L0) | OK, narrowed |
| REG-01 | stopped at the primary-source gate (community-only constants) | `docs/decisions/phase12-pal-source-gate-2026-12-02.md` | Correctly stopped; moved to the future milestone |

## Real gaps and debts

1. **No `12-VERIFICATION.md` at Phase 12 close** (process gap; STATE said phase_complete anyway). Fixed here: `.planning/phases/12-cartridge-and-region-breadth/12-VERIFICATION.md` was written from the recorded evidence. It is a closure record, not independent evidence; the independent evidence is `12-INDEPENDENT-VERIFICATION.md`.
2. **Lane budget: the 150 s idle reported target is breached on the latest reading.** The only usable reading on 37678e6 was 155.03 s at load 4.7 (Spotlight active; core-mutants 81 s, check-rights 39 s); two other runs stalled at 2600 s and 1073 s under a VM (environmental, not readings). Phase 12's own window read 132.97 s at load 5.54 on ff96ed9, so about 22 s of growth is unexplained (cause not isolated, one reading). The 150 s and 240 s figures are reported targets, not enforced gates; no ceiling, timeout or row was edited. REQUIREMENTS CRT-01/02 previously cited 132.97 s as final; corrected. Action: one clean idle re-measure after the next lane-affecting change (future milestone table). The close run below is a further data point, not a resolution.
3. **Independence is context freshness only.** Each verifier states this; the Phase 12 verifier's clone had a single commit (history scan covers one commit) and it recalled HiROM wiring from memory without fetching it, so an error shared with the repo would be invisible; the PAL manual negative was re-read against the same PDF hash, not a second source.
4. **WASI evidence is a digest extract.** The one window is consumed; its logs are git-ignored and retention is not guaranteed (`docs/evidence/phase11-wasm-window-digest.md` carries the digest and tree hash 88561b30...). No WASI claim covers trace, Phase 12 profiles, or portability.
5. **Mutant tables and parser fuzz are scheduled and cited by no claim**; the scheduled lane was not run in full in Phase 12.
6. **Stale `covered_digest`** in `11-VERIFICATION.md` (claim files were edited after the digest was written): regenerated with `gsd-tools verification fingerprint`; verdict unchanged. Phases 01, 02, 03, 09 and 10 also read `stale` in `gsd-tools verification status` because their covered files were legitimately edited by later phases; their reports were not re-signed (that would assert a re-verification that did not happen). Nothing in the repo's own checks reads the field.
7. **Facade names `xkq_snapshot`, `xkq_restore`, `xkq_trace_read`**: the header says experimental with no cross-version promise; no record previously said the names were awaiting owner review. Now listed in the future-milestone table.
8. **Bookkeeping that disagreed and was fixed**: ROADMAP coverage said 64/64 (68 is correct); STATE next-actor said Phase 11 ready to plan; 12-HANDOFF item (b) said the WASM window was not run (it was consumed); STA-01/DBG-01 "stay Pending" notes; README said only a toy machine exists; REQUIREMENTS footer said 60 mapped; `state.json` milestone null; STATE completed_plans 90 of 94.
9. **Cosmetic, left as is**: `.planning/m1-` and `m2-MILESTONE-AUDIT.md` sit outside `.planning/milestones/` (GSD W019; moving them would break links); `.planning/config.json` has an unknown `preferences` key the tool ignores; Phases 4 and 6 have plans covered by combined summaries (I001); `origin` is still named `szTheory/xkq` (a pre-rename name; only the owner can change it).

## Cross-phase integration

Snapshot (Phase 11) is refused on the Phase 12 HiROM and SRAM profiles by design and pinned by tests; trace (Phase 11) reads cartridge RAM on the SRAM profile (wording corrected, F-A3); claims report (Phase 10) covers the Phase 11 and 12 claims and fails on drift; the parser fuzz rows (Phase 10) include the snapshot parser (Phase 11) and an allowlist for HiROM paths it cannot reach (declared). No cross-phase contradiction was found.

## Claims honesty

Claims `state-snapshot-001`, `debug-trace-001`, `cart-hirom-001`, `cart-sram-001` are L0 diagnostic-only with not_tested lines. No hardware, accuracy, compatibility, browser, throughput or release claim exists in m3. G6, G7, G10, G11 untouched; no tag, push, hosted run or further window.

## Moved to the future milestone

See ROADMAP "Future milestone (not started)": LFU-04 (deferred), release, REG-01, hardware-accurate DSP/SPC700, TIM-01, HST-01, HST-02, COP-01, PER-01, PHY-01, facade-name review, idle-lane re-measure, further windows. Unblock path: `docs/decisions/owner-decision-packet-g6-g7-g10-g11.md`.

## Lane result

Required lane at close, run once, local, clean tree: `/bin/bash scripts/check.sh --lane required --require-clean --out build/check-m3`, tree at b72c35e (run 20261203T145815Z-57856): PASS 52/52 required, 52 controls. Wall time about 191 s (14:58:15Z to about 15:01:26Z by log timestamps, not instrumented). The machine was LOADED (load average 8.8 at start, 12.8 at end; other work was running), so this is a loaded-mode reading against the 240 s loaded target (met) and says nothing about the 150 s idle target (gap 2 stays open). Also run before it: claim-lint, inventory-lint, bash32-compat, check-names, check-rights --history (clean, 4 reviewed false-positive dispositions) and `claims-report --check` (17 sections match). Standing local-lane approval ends with this close.
