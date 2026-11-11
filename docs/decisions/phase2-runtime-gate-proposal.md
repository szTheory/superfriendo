# Phase 2 runtime gate proposal

status=not-adopted
owner_decision=none-received; original-idle-gate-passed

## Concrete choice

The CPU, hash regressions, complete pinned vector set and wide seed sweep passed.
The original formal idle gate has also since passed: the required lane completed
in 127.01 seconds, with all 36 checks and controls passing, automatically
classified idle at load1 8.37 on 18 CPUs. The remaining authorized final clean-tree
gate is pending.

Proposed change (not adopted): close Phase 2 only after fresh required validation passes all
checks and controls under the existing automatically selected ceiling (150 seconds
when idle, 240 when loaded), followed by the existing final clean-tree check and
the required phase review/audits. Carry the unproven 150-second idle qualification
as an explicit open check-runner performance item for Phase 4 planning. Do not claim
that the idle target passed, and do not count this as emulation throughput or
hardware-accuracy evidence.

This changes the original Phase 2 exit criterion requiring both idle and loaded
proofs. The practical consequence is that the canonical development check command
could still exceed 150 seconds on an otherwise idle machine; that target remains
unqualified until measured. The current loaded ceiling is unchanged at 240 seconds.

## Exact execution limits if approved

- Use the same remaining two required-lane invocations: one timed automatic-budget
  validation, then one final `--require-clean` gate after evidence is committed.
- Preserve every check and negative control, row timeout, four-job cap, and the
  150/240-second ceilings. Select `CMAKE_BUILD_PARALLEL_LEVEL=4` for normal builds;
  the independent identity legs retain their serial overrides.
- Run headlessly in the background; do not take focus, stop unrelated work, or
  manufacture load. Record actual classification, CPU/load context and results.
- Do not repeat the passing scheduled refresh. A failed required check or an
  over-budget result stops the continuation without an automatic retry.
- Keep CPU claims, hardware-profile gates, rights, hosting, release authority and
  later-phase boundaries unchanged. Complete Phase 2 verification/audits before
  advancing; this proposal alone completes no requirement or plan.

Alternative: keep the original idle prerequisite and continue waiting for a
naturally qualifying formal-load window. This needs no new permission, but it can
keep Phase 2 blocked on a shared host indefinitely.

The owner was asked to choose but did not respond. The original idle criterion
passed, so this proposed relaxation was not adopted and is not needed for Plan
02-11. It does not change the project's runtime policy or later-phase gates.
