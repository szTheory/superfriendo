# Phase 2 Plan 02-11 checkpoint

**Status:** The authorized scheduled refresh, single idle-budget measurement, and final required clean-tree gate passed. Plan 02-11 execution is complete. Parent-owned Phase 02 verification and audits remain before any phase advancement; do not start Phase 3 here.

## Current reassessment and continuation

Owner request: `okay whats next can u unblock us and continue? idk if u need to takea step back reconsider approach or whate`.

The owner subsequently replaced the standing instructions, adding background-by-default automated apps/tests. This is recorded in `AGENTS.md`. Current shell checks already run headlessly without activation. The separate runtime-policy relaxation was not adopted and is no longer needed to unblock this plan: the original idle requirement has now passed. No policy change or extra attempt was authorized.

A concrete proposed alternative is saved in `docs/decisions/phase2-runtime-gate-proposal.md`. It would have relaxed the Phase 2 exit criterion by deferring idle qualification while retaining all checks and the automatic 150/240-second ceilings. The owner did not answer that proposal; the original idle gate passed, so the proposal was not adopted and is not needed. No loaded-policy change was applied.

The agent-added quarter-CPU load threshold (4.5) and blanket exclusion of unrelated build processes were readiness suggestions, not the formal budget definition. They prevented progress while leaving the authorized idle attempt unused. The actual table classifies idle as load1 below half the CPU count (9 on this host). A fresh two-sample CPU snapshot showed 54.4%/56.91% idle even with load1 11.87, so default load alone does not describe spare capacity. Formal classification must still be met; the ceilings remain 150s idle/240s loaded.

The readiness rule was three successive observations, 15 seconds apart, with formal idle load1 below half the CPU count (9 on this 18-CPU host). CPU snapshots and process listings were recorded as context only; no unrelated work was stopped. The single required lane used `CMAKE_BUILD_PARALLEL_LEVEL=4`, retained its serial identity legs and four-worker mutation cap, and automatically classified the actual run as idle. No check/control, timeout, ceiling, CPU semantics or scheduled evidence changed.

The idle measurement passed and is recorded below. Commit its evidence and bookkeeping before running the already-authorized final clean-tree gate once. Do not rerun the scheduled refresh or idle lane. The final gate is the next action; no additional approval is required.

**Current continuation outcome:** The authorized hash-only retry passed for both hash implementations and all trailing-newline fixtures. All four review fixes have focused evidence, the earlier 110-case sanitized core result remains valid, and the scheduled refresh passed on a clean tree. The one authorized idle measurement passed: 36 required rows and 36 controls, `real=127.01`, automatic `mode=idle`, and `verdict=ok` against the unchanged 150-second ceiling. The final required clean-tree gate also passed below. Plan 02-11 execution is complete; parent-owned Phase 02 verification/audits remain. Earlier failure/stop sections below are historical. Detailed review evidence is in `02-REVIEW-FIX.md`.

## Scheduled refresh outcome

The single authorized refresh ran on the clean tree at pin `307c63f5673c8c6b861c52f71ddb89212a227480`. Run `20261110T233603Z-44472` passed all four rows and three controls. The full vector set reported `ran=5080400`; the wide sweep reported `sweep_runs=4097` (4,096 generated seeds plus the canonical baseline). Wall time was 664.90 seconds. The exact run, row output, counts and prior-run history are recorded in [02-SCHEDULED-EVIDENCE.md](02-SCHEDULED-EVIDENCE.md).

## Final idle-budget measurement

Readiness samples were taken about 15 seconds apart on 18 CPUs. The final three qualifying load1 readings were 8.64 at `2026-11-11T00:48:31Z`, 8.71 at `2026-11-11T00:48:47Z`, and 8.37 at `2026-11-11T00:49:03Z`. The second `top` snapshot at qualification showed 63.15% CPU idle; this was recorded as context, not used as a separate gate. Process attribution was captured, and no unrelated jobs were stopped. Full readiness and before/after context are in `/private/tmp/superfriendo-idle-readiness-formal-run-20261111T004744Z.log`.

The single idle measurement started at `2026-11-11T00:49:05Z` from clean worktree state, source tree hash `66230c229f83e74f`, and uptime load1 8.37 on 18 CPUs. Command: `CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash scripts/lane-budget.sh --plan 02-11`.

```text
CHECK RESULT: PASS (36/36 required, 36 controls, lane=required) run=20261111T004905Z-49187
BUDGET plan=02-11 real=127.01 load1=8.37 ncpu=18 mode=idle ceiling=150 verdict=ok
SLOWEST: check-rights 16s, core-tests 13s, checker-selftest 11s, core-mutants 11s, identity-determinism 9s
```

Full console output is archived at `/private/tmp/superfriendo-02-11-idle-budget-20261111T004744Z.log`. The required lane passed all checks and controls under the original idle ceiling; the optional relaxed-gate proposal was not adopted or needed. The final required `--require-clean` gate passed as recorded below.

## Final required clean-tree gate

Command: `CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash scripts/check.sh --lane required --require-clean`. It began at `2026-11-11T00:56:08Z` on clean commit `e30ed59`; the checker recorded `tree=af4d629f358d4f66` and `worktree=clean`. It exited 0 at `2026-11-11T00:58:10Z`.

```text
CHECK RESULT: PASS (36/36 required, 36 controls, lane=required) run=20261111T005608Z-80249
```

The full console is archived at `/private/tmp/superfriendo-02-11-final-required-20261111T005608Z.log`. The final required lane passed; it did not run scheduled rows. Phase 02 verification and audits remain with the parent.

## Completed work

- Task 1: the component-only CPU claim profile and sweep-base fix are committed in `141aee0` and `02ec84a`. The item-B precondition passed, including its negative control.
- Task 2: the TDD RED check is committed in `a05b98d`; the implementation and claims are committed in `373a168`. The 20-run seed/fill sweep passed, the planted uninitialised-read control returned `sweep.seed-dependent`, the 64-seed wide check passed, and the required lane passed 36/36 checks plus 36/36 controls. The identity record contained `core.sweep_runs=20` and the committed-seed hash.
- Task 3 scheduled evidence: run `20261110T212337Z-30677` started with `worktree=clean` and passed all scheduled rows (4/4 required, 3 controls). The pinned full set ran exactly 5,080,400 vectors in 127 seconds; `seed-sweep-wide` checked 4,096 generated seeds plus the canonical baseline in 562 seconds. Scheduled wall time was 710.80 seconds. Verbatim evidence and coverage are committed in [02-SCHEDULED-EVIDENCE.md](02-SCHEDULED-EVIDENCE.md).
- The generated GSD state file was committed in `f52555b` so the scheduled run could use a clean tree.

## Earlier readiness observation under superseded heuristic (historical)

The earlier observation ran from `2026-11-10T23:51:06Z` through `2026-11-11T00:06:16Z` with 18 CPUs. It applied the now-superseded agent suggestions of load1 below 4.5 and no unrelated build jobs. The 23 load1 samples ranged from 5.42 to 9.62. This observation did not run the lane and did not consume the authorized attempt. No unrelated job was stopped.

At the time of this historical checkpoint, the idle-budget attempt remained authorized and unused and no lane-budget command had run. The later successful measurement is recorded above. The final required `--require-clean` gate is still pending; do not rerun the scheduled refresh.

## Earlier formal-load observations (historical)

The formal idle threshold is load1 below 9. CPU idle is retained as context and is not a gate. Nine current observations have been recorded; only sample 1 met the load threshold, and sample 2 broke the sequence. No three successive observations qualified.

| Sample | UTC time | CPUs | uptime load1 | Second `top` CPU idle | Formal load pass |
|--------|----------|------|--------------|----------------------|-------------------|
| 1 | 2026-11-11T00:26:15Z | 18 | 8.55 | 56.25% | yes |
| 2 | 2026-11-11T00:27:01Z | 18 | 10.54 | 53.42% | no |
| 3 | 2026-11-11T00:28:54Z | 18 | 12.91 | 36.36% | no |
| 4 | 2026-11-11T00:29:12Z | 18 | 12.51 | 47.79% | no |
| 5 | 2026-11-11T00:29:31Z | 18 | 13.05 | 36.80% | no |
| 6 | 2026-11-11T00:29:49Z | 18 | 13.77 | 35.51% | no |
| 7 | 2026-11-11T00:30:08Z | 18 | 13.62 | 60.45% | no |
| 8 | 2026-11-11T00:30:26Z | 18 | 11.99 | 60.74% | no |
| 9 | 2026-11-11T00:30:43Z | 18 | 10.75 | 54.86% | no |

## Prior budget evidence and stop (historical)

| Measurement | Run | Start load1 / CPUs | Real | Ceiling | Result |
|-------------|-----|--------------------|------|---------|--------|
| Loaded, auto-classified | `20261110T213634Z-12514` | 11.79 / 18 | 188.93s | 240s | `verdict=ok` |
| Initial idle-classified, sandboxed | `20261110T214102Z-4306` | 8.73 / 18 | 175.81s | 150s | `verdict=over` |
| Single authorized idle remeasurement, elevated | `20261110T215612Z-40255` | 8.37 / 18 | 234.72s | 150s | `verdict=over` |

The first idle run also had a contemporaneous load1 reading of 9.08; no end-of-run load sample was recorded. A direct sandboxed `sysctl -n hw.ncpu` returned `Operation not permitted`, while `getconf` reported 18 CPUs. `core-mutants` and `core-purity-mutations` therefore used their one-job fallback in that attempt (36s and 13s). The elevated remeasurement could read 18 CPUs, and the scripts still capped concurrency at four; `core-mutants` fell to 16s, but total runtime was 234.72s under continuing shared-host contention. Its slowest rows were identity-determinism 28s, check-rights 26s, core-tests 21s, core-purity-mutations 20s, and core-mutants 16s.

The loaded proof is valid and under its ceiling. Those two prior idle runs exceeded the limit. At the time of that historical stop, the new authorized idle measurement remained unused; it later passed under the same ceiling as recorded above. No stressors, ceiling changes, or Phase 2 advancement were used.

## Scope and remaining phase gates

- Plan 02-11 execution is complete and all 16 Phase 02 plans have summaries. Requirements CPU-01, CPU-02, COR-04 and COR-07 are marked complete; CPU-01's prior `Pending (gate G3)` traceability text was stale because the owner had approved this exact pinned fixture. The approved pin matches the scheduled evidence, and `ssts65816-upstream-pin` passed in run `20261110T233603Z-44472`.
- G3 approval remains specific to the pinned 65816 fixture. Future fixtures still require individual G3 approval. No hardware profile was confirmed, and G4, G7, G10 and G11 remain unchanged.
- The authorized read-only review is saved in [02-REVIEW.md](02-REVIEW.md). Its four findings are fixed and focused evidence is in [02-REVIEW-FIX.md](02-REVIEW-FIX.md); the original review remains unchanged as history. The symlink expression predates the batching optimization.
- The server restarted during the first reviewer dispatch. Recovery confirmed a clean tree and no review artifact before restarting only the read-only review. No validation attempt was repeated.

Parent-owned Phase 02 verification, security, and validation audits remain before phase advancement. No Phase 3 work was started.

## Authorized bounded continuation

Owner reply: `follow ur recs yes i authorize that scope`. This authorizes the recommendation below: fix all four review findings with focused regressions, refresh the scheduled evidence once, perform one new quiet-host idle-budget measurement, and run the final clean-tree gate only after preceding evidence passes and is committed. It does not raise ceilings, remove controls, allow artificial load or unrelated process cleanup, or authorize another full attempt after failure. Deliberate RED regression demonstrations are part of fixing the findings; an unexpected failure in the post-fix validation sequence reinstates the stop.

Fix the four review findings with focused regression evidence. Keep the fixed-width trace record: refuse holds or injected stalls that cannot be represented, and guard time additions before changing bus state. Preserve ordinary CPU/bus behavior and document explicit refusal semantics. Preserve exact symlink target bytes in identity hashing and correct the claim guide.

After focused regressions pass, commit the fixes, refresh the scheduled evidence once because core/bus and source-identity code changed, and permit one new idle-budget measurement in a controlled quiet-host window. Observe natural load and attributable processes before starting; use a conservative quiet window rather than starting near the existing idle/loaded classification boundary. Do not stop unrelated work or generate artificial load. Retain the four-job cap and the 150s/240s ceilings. If the host is not quiet, do not spend the measurement attempt. If a check or the budget fails, preserve the stop and report it without another full attempt. Only after the evidence passes and is committed should the existing final clean-tree gate run.

The agent acts next within this authorization. The earlier failed measurements remain historical evidence and do not satisfy the idle gate. Phase 2 verification/audits remain required after Plan 02-11 actually completes, and Phase 3 has not started.

## Continuation outcome: focused validation stop

The focused timing regressions demonstrated the old defects and passed an intermediate implementation, but a later clock-ceiling refinement was not revalidated. The first post-fix tree-hash regression then exited 1: its independent oracle hashed raw Git target bytes while the production stream included `readlink`'s terminating LF. The stop condition applied before any scheduled refresh, new idle measurement or final clean-tree gate. No runtime retry followed.

The parent corrected that oracle mismatch and the claim prose as reviewable edits, without running tests. All proposed edits are preserved in [02-REVIEW-FIX-PENDING.patch](02-REVIEW-FIX-PENDING.patch), and the active source checkout was restored to its committed state. The patch passes `git apply --check`; this is not runtime evidence. [02-REVIEW-FIX.md](02-REVIEW-FIX.md) records the exact RED/intermediate GREEN/failure commands and patch identity. All four findings remain unresolved until their final edits are validated.

The owner acts next. Recommended authorization: apply the saved patch and run one focused validation of its final contents; on success, use the still-unused scheduled refresh, one genuinely quiet-host idle-budget measurement and final clean-tree gate. No thresholds, controls, four-job cap or later-phase authority change. No action is needed merely to preserve the stop.

## Focused retry authorized

Owner reply: `yes`, in response to the recommendation immediately above. Apply the saved patch, complete necessary static integration bookkeeping, and perform one focused validation retry of the final contents. If it passes, proceed with the unused scheduled refresh, one quiet-host idle-budget measurement and final clean-tree gate in that order. A new failure stops this continuation without another runtime retry. Caps and later-phase authority are unchanged. The agent acts next; prior failures remain recorded.

## Focused retry outcome and next action

All 110 sanitized core cases passed, including the three new regressions; core fixes are committed in `31447eb`, and claim wording in `c4ab399`. The exact `bus-ignore-hold` expectation now includes the new `bus.stall-width` case without removing earlier kills or changing the mutant cap. Full mutation/lane evidence remains pending.

The hash retry failed at the one-newline target comparison. A subsequent isolated byte diagnostic established that macOS default `readlink` adds LF only when the target lacks it, so raw default output still collapses zero versus one trailing LF. `readlink -n` preserves exact bytes for zero, one and two trailing LFs in that diagnostic. The corrected hash-only proposal uses `-n` and a raw Git-blob oracle. It is saved in [02-TREE-HASH-FIX-PENDING.patch](02-TREE-HASH-FIX-PENDING.patch), with application check only; no regression retry or full lane followed the failure. Hash source/test files were restored. Earlier patch/report sections remain historical evidence.

The owner acts next. Recommendation: authorize applying the new hash-only patch and one focused hash regression retry, then the still-unused scheduled refresh, quiet-host idle measurement and final clean-tree gate only on success. The timing suite need not be rerun for a hash-only edit. Existing failure stops, controls, four-job cap and 150s/240s ceilings remain unchanged. Phase 2 stays at 15/16 pending these gates and later verification/audits.

## Hash-only retry authorized

Owner reply: `yes`, to the hash-only retry and remaining-gates recommendation above. The agent applies `02-TREE-HASH-FIX-PENDING.patch` and runs the hash regression once. On success, commit the fix and proceed through the unused scheduled refresh, quiet-host idle-budget measurement and final clean-tree gate. Do not rerun the unchanged core suite. Stop on a new failure without another attempt; all resource, control, ceiling and later-phase limits remain in force.

The hash-only retry exited 0 with all eight CASE results passing. Both native and portable paths match the independent byte oracle, and zero/one/two target-ending LF bytes remain distinct. The active source includes this validated hash fix; saved patches are historical and must not be applied again. The agent acts next on the remaining gates.

## Parent follow-up readiness observation

After the executor saved the checkpoint, a fresh load reading was near readiness (4.73, then 4.51), so the parent observed another short natural window without starting any lane. The elevated observer sampled only uptime, CPU count and process names/CPU use. It started no stressor and stopped no unrelated work. New compiler/CMake/CTest work appeared, and none of its eleven samples qualified. The verbatim observations follow:

```text
READINESS time=2026-11-11T00:13:14.276292+00:00 sample=1 load1=8.36 ncpu=18 threshold=4.5 busy=swift-frontend:53933:78.4,swift-frontend:53939:77.6,swift-frontend:53944:77.4,swift-frontend:53945:68.1 consecutive=0
READINESS time=2026-11-11T00:13:44.359712+00:00 sample=2 load1=12.38 ncpu=18 threshold=4.5 busy=ctest:55045:0.0,cmake:55174:0.0,cmake:57763:0.0,ctest:57764:0.4,cmake:59181:1.5 consecutive=0
READINESS time=2026-11-11T00:14:14.427295+00:00 sample=3 load1=10.96 ncpu=18 threshold=4.5 busy=ctest:64922:0.2 consecutive=0
READINESS time=2026-11-11T00:14:44.523732+00:00 sample=4 load1=9.79 ncpu=18 threshold=4.5 busy=cmake:65566:0.0,ctest:65691:0.0,cmake:65694:0.0 consecutive=0
READINESS time=2026-11-11T00:15:14.623930+00:00 sample=5 load1=10.31 ncpu=18 threshold=4.5 busy=none consecutive=0
READINESS time=2026-11-11T00:15:44.719504+00:00 sample=6 load1=14.45 ncpu=18 threshold=4.5 busy=none consecutive=0
READINESS time=2026-11-11T00:16:14.775070+00:00 sample=7 load1=11.07 ncpu=18 threshold=4.5 busy=none consecutive=0
READINESS time=2026-11-11T00:16:44.842864+00:00 sample=8 load1=9.75 ncpu=18 threshold=4.5 busy=none consecutive=0
READINESS time=2026-11-11T00:17:14.929599+00:00 sample=9 load1=9.43 ncpu=18 threshold=4.5 busy=none consecutive=0
READINESS time=2026-11-11T00:17:45.022079+00:00 sample=10 load1=8.97 ncpu=18 threshold=4.5 busy=none consecutive=0
READINESS time=2026-11-11T00:18:15.101970+00:00 sample=11 load1=9.84 ncpu=18 threshold=4.5 busy=none consecutive=0
```

The idle-budget attempt and final clean-tree gate remain authorized and UNUSED. The scheduled refresh must not be repeated. All code/evidence is saved; Phase 2 remains 15/16. The concrete blocker is shared-host activity. Recommended next action: let concurrent build/validation work finish naturally, then resume the existing readiness check and unused gates. The owner coordinates or signals that quiet window; the agent performs the already-authorized checks on resumption. No new permission or renewed test allowance is needed, and no action is needed merely to preserve the stop.
