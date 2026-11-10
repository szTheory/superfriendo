# Phase 2 deviations from locked decision text

These rows depart from the literal text of decisions locked in an earlier phase. `02-CONTEXT.md` and the Phase 1 files are not edited; the owner's replies are the authority for each acknowledgement, and each resolution is stated plainly below. Later plans read the `ack=` values on the lines below: the third-party rows of `checks/check-ledger.sh` and `scripts/g3-precondition.sh` rely on DEV2-01.

Owner reply to the rights-guard mechanism question of the Phase 2 discussion (options `ack` and `keep the constant`), quoted verbatim, 2026-11-10. The orchestrator resolved the reply to `ack` by its stated recommendation, which the owner delegated to:

> owner: follow ur recs i approve ur recs

## Acknowledgements

DEV2-01 ack=yes, delegated: owner approved the recommendation (ack) locked=phase1:D-27 summary=the global third-party constant in checks/check-ledger.sh is replaced by a per-row binding to a committed decision file; no stop is lifted on its own: with no valid bound decision file a third-party row fails as before

## Owner alternatives

Keep the global constant: not chosen. The reply delegated the choice to the recommendation, which is `ack`.

DEV2-M1 ack=autonomous-default: orchestrator ruling during plan 02-13 (no owner reply involved) locked=phase2:D-25 summary=the mutant cap of about 12 counts mutants and not the `none` control row, so checks/mutants.tsv holds 12 mutants plus `none` (13 data rows) after plan 02-13; plan 02-04 had added three mutants beyond its plan text, which is why the plan's own three reached the cap; any further mutant needs a new ruling

DEV2-M2 ack=autonomous-default: orchestrator ruling during plan 02-07 (no owner reply involved) locked=phase2:D-25 summary=DEV2-M1 is widened: the ceiling is the mutants the Phase 2 plans themselves list, 14 mutants plus the `none` control (cpu-abs-operand-order in plan 02-07 and skip-pre-write-sync in plan 02-05 are the last two), justified by the measured core-mutants runtime of about 2 s for all rows; any further mutant needs a new ruling
