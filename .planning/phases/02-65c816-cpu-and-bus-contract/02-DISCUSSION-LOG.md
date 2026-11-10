# Phase 2 discussion log

**Date:** 2026-11-10. **Mode:** autonomous (`--auto`), fan-out per the owner's standing preference. Audit trail only: downstream agents read `02-CONTEXT.md`.

## Process

1. Gray areas selected: all six (A vector intake and G3; B CPU core design; C bus contract; D seeded power-on; E scheduler ADR and stall seam; F claims, checks and lanes).
2. Six researchers ran in parallel, each with the shared brief (`discuss-research/BRIEF.md`) and its own area, writing `area-A.md` .. `area-F.md`.
3. One adversarial reconciler read all six, ran small experiments, resolved eleven conflicts (a)-(k), added holes H1-H15, ranked reversal costs and produced one decision set D-01..D-35 and an 11-plan decomposition (`reconciliation.md`).
4. The orchestrator adopted the set unchanged into `02-CONTEXT.md` and asked the owner only the three items the reconciler marked blocking-human.

## Notable reconciliations

- Bus return shape: devices return `value | driven<<8`; the boundary returns a packed word with latch source and a no-memory bit.
- Link-time bus seam rejected (cross-file calls fail all three purity scripts); one unity translation unit instead, flat test mode as a caller-allocated tail.
- Third-party gate: per-row binding to a decision file instead of a global constant (owner acknowledged).
- Sample size: 3,060 (measured, width strata), not 5,088. Policy id `poweron-v1` (the names check bans `snes`).

## Owner replies (verbatim)

| Item | Question shown | Reply | Resolution |
|------|----------------|-------|------------|
| G3 | approve / fetch-only / decline | `approve` | approved as asked (vendored sample, local fetch, scheduled-lane fetch) |
| L1 CPU claim profile | component-only profile / widen diagnostic-only / no L1 claim until G4 | `follow ur recs` | delegated; orchestrator resolved to the component-only profile |
| Rights-guard mechanism | ack / keep the constant | `follow ur recs i approve ur recs` | ack |

No other gate was touched. G4, G10, G7, G11 remain open.
