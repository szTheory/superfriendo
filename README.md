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
section of [.planning/ROADMAP.md](.planning/ROADMAP.md). The license is Apache-2.0 (see [LICENSE](LICENSE) and [NOTICE](NOTICE); chosen by the owner 2026-12-03 (Apache-2.0); counsel review not obtained). The repository was made public by the owner on 2026-12-03, the name
"Superfriendo" is not trademark-cleared (the owner chose it as the GitHub repository name; clearance is still open), and no release is authorised (see
[docs/decisions/public-state-2026-12-03.md](docs/decisions/public-state-2026-12-03.md),
[docs/decisions/owner-packet-batch-2026-12-03.md](docs/decisions/owner-packet-batch-2026-12-03.md) and
[docs/decisions/public-readiness-batch-2026-12-03.md](docs/decisions/public-readiness-batch-2026-12-03.md)). Actions are enabled (owner, 2026-12-03): CI runs on push to main, pull requests and manual dispatch; hosted cost and limits are unverified ([docs/decisions/github-settings-and-actions-2026-12-03.md](docs/decisions/github-settings-and-actions-2026-12-03.md)). Outside contributions are not accepted yet (see [CONTRIBUTING.md](CONTRIBUTING.md); security reports: [SECURITY.md](SECURITY.md)). This project is not affiliated with or endorsed by Nintendo. Current claims are limited to software-model evidence: each names
its profile and evidence rung, lists what was not tested, and cites checks
that passed in the same run. None establishes hardware accuracy or broad game
compatibility. The rungs and the citation rule are in
[claims/RUNGS.md](claims/RUNGS.md); the claims are in `claims/`. The supported
and unsupported first-screen features at the `s0-ntsc-lorom` L0 profile are
listed in [docs/capability-envelope.md](docs/capability-envelope.md).

## The canonical command

```
scripts/check.sh
```

runs the required checks from `checks/inventory.tsv` and prints one result line. See
[docs/checks.md](docs/checks.md).

## Rights

No commercial ROMs, saves, credentials or protected firmware belong in this repository.
See [docs/rights-guard.md](docs/rights-guard.md).
