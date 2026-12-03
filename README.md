# Superfriendo

Superfriendo is a work-in-progress emulator harness for the Super Nintendo Entertainment
System / Super Famicom. That console name is used here only to describe the target
platform. "Superfriendo" is a working name; no name clearance is implied.

This project is not affiliated with or endorsed by Nintendo.

## Current state

A software model of a first SNES/Super Famicom profile exists (65C816, bus, timeline, DMA/HDMA,
PPU, SPC700/S-DSP, snapshots, trace tooling, HiROM and LoROM SRAM profiles), exercised only by
original diagnostic and homebrew-style scenarios. It is model-level: no hardware accuracy or game
compatibility is claimed, and no hardware revision is qualified. Planning milestones 1-3
(Phases 1-12) are closed locally without a release or tag; see
[.planning/m3-MILESTONE-AUDIT.md](.planning/m3-MILESTONE-AUDIT.md) and the future-milestone
section of [.planning/ROADMAP.md](.planning/ROADMAP.md). License, visibility and name clearance are
open owner decisions (see [docs/decisions/owner-decision-packet-g6-g7-g10-g11.md](docs/decisions/owner-decision-packet-g6-g7-g10-g11.md)). Every current claim is diagnostic-only: it names
its profile, its evidence rung and a list of what was not tested, and it cites checks
that passed in the same run. The rungs and the citation rule are in
[claims/RUNGS.md](claims/RUNGS.md); the claims are in `claims/`.

## The canonical command

```
scripts/check.sh
```

runs the required checks from `checks/inventory.tsv` and prints one result line. See
[docs/checks.md](docs/checks.md).

## Rights

No commercial ROMs, saves, credentials or protected firmware belong in this repository.
See [docs/rights-guard.md](docs/rights-guard.md).
