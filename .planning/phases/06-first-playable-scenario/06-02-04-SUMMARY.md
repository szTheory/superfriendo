# 06-02..06-04 SUMMARY (PPU-01 evidence, 2026-12-02)

Commits: 5385e5a (06-02 multiply/divide), b84fe88 (06-03 per-line mode 1, scroll, OBJ/OAM, write log, IRQ raster),
a2e7f1a (06-04 HDMA). Tests: 16 new `ppu.*` core cases (checks/core-tests.expected, now 155 cases), claim
`claims/ppu-model-001.claim` (L0, model wording). Checks run green: core-tests (+ --control), core-purity,
core-purity-mutations, core-mutants, claim-lint, check-rights, check-ledger, inventory-lint, s0-replay (+ --control),
s0-source, s0-profile, wasm-core-object. Not run (need owner approval): required lane, throughput windows.

D6 item to evidence:
- D6-01 line-latched rendering and bounded write log: ppu.write-log (log entries with line/horizontal; write in line N
  changes line N+1; moved-one-line control), ppu.irq-raster (guest IRQ handler), s0.ppu-timing/ppu-bounds updated.
- D6-02 multiply/divide: ppu.muldiv-guest, ppu.muldiv-bus (div by zero: $FFFF, remainder = dividend).
- D6-03 mode 1 / scroll / OBJ: ppu.mode1-bg, ppu.scroll, ppu.obj, ppu.obj-select, ppu.obj-priority, ppu.obj-limit,
  ppu.oam-port.
- D6-04 HDMA: ppu.hdma-patterns, -counter, -channels, -indirect, -guest.

Deviations / open items:
- Diagnostics are in-test original guests and register scripts (tests/core/ppu_cases*.h), not generated file fixtures:
  no tools/gen-*.c extension and no LEDGER rows were added. Promote to a generator plus `n-a-original` ledger rows if
  a file-level fixture is wanted (06-06 replay needs file ROMs anyway).
- First-frame backfill: lines of the first frame that began before power-on are rendered at the first boundary.
- Not modelled and listed in the claim: mid-scanline effects, windows, colour math, mosaic, hires, mode 7, BG tile
  size bits (BG layers are not drawn if set), OAM priority rotation, OBJ tile limit, HDMA/DMA timing and overlap.
