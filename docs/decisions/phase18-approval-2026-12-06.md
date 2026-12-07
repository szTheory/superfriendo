# Phase 18 scope approval — 2026-12-06

The owner invoked `$gsd-autonomous` on 2026-12-06 after the v1.2 roadmap and
Phase 18 proposal were prepared for review. This authorizes autonomous planning,
implementation, local verification, review, and closeout for the approved v1.2
scope, subject to the project's existing gates and the limits below.

## Approved scope

- Improve deterministic PPU model evidence for the existing S0 NTSC/LoROM
  software model, covering PPU-05 through PPU-09.
- Add exactly five PPU mutants, changing the required mutation inventory from
  91 to 96. The five substitutions are the Mode 7 `py == 1024` boundary,
  vertical center-offset sign, BG3 colour-math selection, Mode 7 main-screen
  `TM` bit-1 gate, and Mode 7 sub-screen `TSW` window gate.
- Extend the existing `sys-m7-floor-trunc` kill set for the new non-half
  negative-fraction case; this is not a sixth new mutant.
- Keep `ppu-model-001` at profile `diagnostic-only`, evidence rung L0, and
  retain explicit `not_tested` statements for unverified hardware behavior.

## Boundaries

This approval does not authorize new ROM fixtures or dependencies, frontend
launches, hosted CI or workflow changes, hardware or compatibility
qualification, a release, a tag, or binary distribution. It does not lift any
other project stop or gate. The exact-count mutation ruling must be recorded
before the first sweep containing the five new mutants.

The phase decision details and implementation constraints are in
[`18-CONTEXT.md`](../../.planning/phases/18-s0-ppu-model-evidence-hardening/18-CONTEXT.md).
