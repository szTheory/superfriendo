# Superfriendo

Superfriendo is a work-in-progress emulator harness for the Super Nintendo Entertainment
System / Super Famicom. That console name is used here only to describe the target
platform. "Superfriendo" is a working name; no name clearance is implied.

This project is not affiliated with or endorsed by Nintendo.

## Current state

Only an original diagnostic toy machine exists. It is not an SNES, and no hardware
profile has been selected or confirmed. Every current claim is diagnostic-only: it names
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
