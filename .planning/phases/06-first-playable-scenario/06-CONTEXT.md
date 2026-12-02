# Phase 6 context and plan outline (2026-12-02)

Decisions come from `docs/decisions/phase6-7-owner-batch-2026-12-02.md`
(owner-direct): G8 in principle, unclear assets excluded. Research: read-only
fan-out; asset audit in `docs/decisions/G8-castle-platformer-audit.md`.

## Scope facts
- Repo PPU is a narrow S0 model: BG1 only, VRAM/CGRAM, general DMA, NMI and IRQ timers. Missing: HDMA, OBJ/OAM, scroll registers, mode-1 composition, multiply/divide (`$4202-$4206`, `$4214-$4217`).
- The scenario uses mode 1 BG1, OBJ, scroll, multiply/divide, WRAM port, DMA, NMI, auto-joypad. It uses no IRQ and no HDMA, so PPU-01 HDMA, IRQ and mid-scanline items need original diagnostics with negative controls.
- No APU access in the scenario (PPU-03), so Phase 6 stays before Phase 7.

## Plan outline
- 06-01 DONE: FIX-05 mechanism (`claim.l3-no-expected-note`, sweep with 3 mutants and a positive control).
- 06-02 multiply/divide unit tests and model (C only, no fixtures).
- 06-03 OBJ/OAM, scroll, mode 1 BG compositing with original diagnostics (generator pattern of gen-s0).
- 06-04 HDMA and timestamped mid-scanline writes with original diagnostics and controls.
- 06-05 scenario toolchain decision and original assets (BLOCKED: cc65 pin is a new toolchain authority decision; art review).
- 06-06 ledger rows, rights checks, replay with semantic WRAM assertions, L4 scenario claim.

## Status
Only 06-01 executed. PPU-01 and PPU-02 open. Stop point: 06-05 needs an owner toolchain decision; 06-02..04 are sizeable emulator work not attempted in this session.
