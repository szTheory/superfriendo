---
phase: 12-cartridge-and-region-breadth
verified: 2026-12-03T12:00:00Z
status: passed
score: 3/3 success criteria verified at the narrowed native scope (criterion 3 satisfied by a recorded stop)
covered_files:
  - "c/core/bus.inc"
  - "c/core/sram.inc"
  - "scripts/gen-cart.sh"
  - "checks/mutants-hirom.tsv"
  - "checks/mutants-sram.tsv"
  - "claims/cart-hirom-001.claim"
  - "claims/cart-sram-001.claim"
  - "docs/decisions/phase12-pal-source-gate-2026-12-02.md"
covered_digest: "v4:sha256:733d81603fc27d05ae9da7402a9a6dedc7a01b92ebb6f0c529c90232d15fc9e0"
behavior_unverified: 0
overrides_applied: 0
---

# Phase 12: Cartridge and Region Breadth Verification Report

**Phase Goal:** HiROM and battery SRAM work on original in-repo fixtures; PAL only if its timing constants have a primary source.
**Verified:** 2026-12-03, at planning milestone 3 close.
**Status:** passed, local, model-level, L0 diagnostic-only, native part only.

This report was missing at Phase 12 close (found by the milestone 3 audit, `.planning/m3-MILESTONE-AUDIT.md`, gap 1). It is written goal-backward from the recorded evidence: the fresh-context verification (`12-INDEPENDENT-VERIFICATION.md`, PASS WITH WARNINGS, no blocker, committed unedited), its dispositions (`12-VERIFIER-RESPONSE.md`) and `12-VERIFICATION-INPUTS.md`. It does not re-run the phase's rows; the required lane run at milestone close is recorded in the m3 audit. It is therefore a closure record, not independent evidence.

## Observable Truths

| # | Success criterion (ROADMAP) | Status | Evidence |
|---|-----------------------------|--------|----------|
| 1 | HiROM `$21`/`$31` mapping proven by an original generated fixture with hand-derived expectations, controls and mutants; ExHiROM refused; no runner, package, snapshot or WASI | VERIFIED | Claim `claims/cart-hirom-001.claim` (cites rows `core-tests`, `s0-replay`, `check-ledger`); the verifier's blind derivation agreed with the core row for row; its two coverage warnings (F-A1, F-A2) were closed by permanent test rows; eight scheduled mutants in `checks/mutants-hirom.tsv` (not cited by the claim) |
| 2 | LoROM battery SRAM, `xkq-sram-v1` file, power-cycle test with an original guest, wrong-size tests; snapshots of SRAM carts refused | VERIFIED | Claim `claims/cart-sram-001.claim`; F-A3 wording and F-A4 version-0 row closed; eight scheduled mutants in `checks/mutants-sram.tsv` |
| 3 | PAL only with a primary source, otherwise the reason is recorded and PAL stops | SATISFIED by recording the reason | `docs/decisions/phase12-pal-source-gate-2026-12-02.md`; the manual negative was re-read against the same PDF hash (F-B1). REG-01 stays v2 and is in the ROADMAP future milestone section |

## Limits carried (not hidden)

- No hardware observation; HiROM wiring is from public community sources and the Nintendo manual only partly backs it (`docs/cart-map-sources.md`); neither profile is G4-confirmed.
- The verifier's independence is context freshness only, and it recalled HiROM wiring from memory and was forbidden to fetch it, so a recollection shared with the repo would be invisible. The PAL negative was re-read against the same PDF, not a second source.
- The mutant tables and the parser fuzz rows are scheduled and cited by no claim; the scheduled lane was not run in full in this phase.
- Lane budget: 132.97 s at load 5.54 on ff96ed9 (Phase 12 final window), but a later reading on 37678e6 was 155.03 s at load 4.7, over the 150 s reported target (a report, not a gate; see the m3 audit).

## Verdict

Passed at the narrowed scope. No requirement is claimed beyond CRT-01 and CRT-02 on the two non-G4 core and facade profiles at L0.
