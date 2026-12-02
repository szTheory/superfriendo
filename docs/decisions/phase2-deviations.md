# Phase 2 deviations from locked decision text

These rows depart from the literal text of decisions locked in an earlier phase. `02-CONTEXT.md` and the Phase 1 files are not edited; the owner's replies are the authority for each acknowledgement, and each resolution is stated plainly below. Later plans read the `ack=` values on the lines below: the third-party rows of `checks/check-ledger.sh` and `scripts/g3-precondition.sh` rely on DEV2-01.

Owner reply to the rights-guard mechanism question of the Phase 2 discussion (options `ack` and `keep the constant`), quoted verbatim, 2026-11-10. The orchestrator resolved the reply to `ack` by its stated recommendation, which the owner delegated to:

> owner: follow ur recs i approve ur recs

Owner reply to the L1 CPU claim profile question, quoted verbatim, 2026-11-10. The reply delegated the profile-class choice to the orchestrator, which resolved it to the narrowest option that permits the component-level CPU claim without confirming a hardware profile:

> owner: follow ur recs

## Acknowledgements

DEV2-01 ack=yes, delegated: owner approved the recommendation (ack) locked=phase1:D-27 summary=the global third-party constant in checks/check-ledger.sh is replaced by a per-row binding to a committed decision file; no stop is lifted on its own: with no valid bound decision file a third-party row fails as before
DEV2-02 ack=delegated, resolved to component-only locked=phase1:D-41,claims/RUNGS.md-rule-5 summary=claim-check accepts a profile with status=component-only at rungs L0 and L1 only; the owner's reply delegated the choice; option 1 was chosen as the narrowest change that satisfies ROADMAP success criterion 2; no hardware profile is confirmed and G4 stays open; reversible by deleting the profile and the rule branch
DEV2-03 ack=autonomous-default locked=claims/RUNGS.md-L0-row summary=the L0 row's forbidden over-claim names the behaviour of a real CPU, bus, picture unit or sound unit and admits claims about the core's own model contracts named as a model; a reversible wording change that makes the L0 contract claims and the rung table agree; no owner decision and no gate is touched

## Owner alternatives

Keep the global constant: not chosen. The reply delegated the choice to the recommendation, which is `ack`.

Option 2, widen `diagnostic-only` to allow L1 claims: not chosen; the delegated choice was resolved to option 1, the component-only profile.

Option 3, defer the L1 CPU claim until G4: not chosen; the delegated choice was resolved to option 1, the component-only profile.

DEV2-M1 ack=autonomous-default: orchestrator ruling during plan 02-13 (no owner reply involved) locked=phase2:D-25 summary=the mutant cap of about 12 counts mutants and not the `none` control row, so checks/mutants.tsv holds 12 mutants plus `none` (13 data rows) after plan 02-13; plan 02-04 had added three mutants beyond its plan text, which is why the plan's own three reached the cap; any further mutant needs a new ruling

DEV2-M2 ack=autonomous-default: orchestrator ruling during plan 02-07 (no owner reply involved) locked=phase2:D-25 summary=DEV2-M1 is widened: the ceiling is the mutants the Phase 2 plans themselves list, 14 mutants plus the `none` control (cpu-abs-operand-order in plan 02-07 and skip-pre-write-sync in plan 02-05 are the last two), justified by the measured core-mutants runtime of about 2 s for all rows; any further mutant needs a new ruling

DEV2-M3 ack=autonomous-default: orchestrator instruction during Phase 6 gap closure (no owner reply involved) locked=phase2:D-25 summary=DEV2-M2 is widened by six mutants of c/core/sys.c (HDMA line-count mask, mode-1 BG3 high rank, vertical scroll mask, multiply operand mask, divide remainder, OBJ vertical-flip bit): 20 mutants plus the `none` control (21 rows); the standalone sweep measured 13.6 s wall, inside the 300 s row timeout; any further mutant needs a new ruling

DEV2-M4 ack=autonomous-default: orchestrator instruction during Phase 7 gap closure W1 (no owner reply involved) locked=phase2:D-25 summary=DEV2-M3 is widened by nineteen mutants of the Phase 7 APU code (twelve of c/apu/dsp.c, six of c/apu/spc700.c, one of the SMP catch-up in c/core/sys.c): 39 mutants plus the `none` control (40 rows); core-mutants gains the suites `dsp=` and `apu=` (CASE names of tests/apu/dsp_tests.c and tests/apu/apu_tests.c, failing = CASE line missing); the standalone sweep measured 18.3 s wall (user 42 s) against the 300 s row timeout; any further mutant needs a new ruling
DEV2-M5 ack=autonomous-default: orchestrator instruction during Phase 9 plan 09-01 (roadmap Phase 9 success criterion 3; no owner reply involved) locked=phase2:D-25 summary=DEV2-M4 is widened by the Phase 9 PPU mutants required by roadmap Phase 9 success criterion 3; plan 09-01 adds eight sys-win-* window rows of c/core/sys.c (47 mutants plus the `none` control, 48 rows), each declared set derived by hand from the ppu.window-* case operands; plan 09-02 adds ten sys-math-* colour-math rows (57 mutants, 58 rows) and plan 09-03 adds eight sys-m7-* mode 7 rows, so the final Phase 9 total is 26 mutants (8 window, 10 colour-math, 8 mode 7): 65 mutants plus the `none` control (66 rows), each declared set derived by hand (several corrected after the sweep, named in checks/mutants.tsv); the standalone sweep measured 48.1 s wall (user 147 s, 3.5x CPU) at a 1-minute load average of about 9-14 on the shared machine, against the 300 s row timeout; any further mutant needs a new ruling
