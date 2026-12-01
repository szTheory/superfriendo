---
created: 2026-11-11
title: Qualify required-check runtime on an identified controlled workload in Phase 4
area: validation
owner: Phase 4 planner, implementer and verifier
source: Owner-approved Phase 3 aggregate runtime-gate deferral
status: done
files:
  - scripts/phase4-runtime.sh
  - scripts/check.sh
  - scripts/lane-budget.sh
  - checks/lane-budget.tsv
  - docs/decisions/phase3-runtime-gate-proposal.md
---

The owner selected "Defer timing gate to Phase 4 (Recommended)" after the clean,
reviewed eadd786 run passed all 39 required checks/controls but measured 319.13s
against loaded240s at load51/18CPUs. The budget result remains over; the targets
remain150s idle/240s loaded. No extra full-run window was granted.

Include this follow-up in Phase4 planning and disposition before phase close:

- Establish a reproducible required-check wall-time baseline with exact source,
  content, recording, profile, output, host and resource conditions recorded.
- Keep validation-harness cost distinct from PRF-10 emulated throughput; this
  deferral completes neither measurement and implies no hardware accuracy.
- Preserve every required check/control,14mutants+none,fourjobs and row timeouts.
  Do not silently raise targets or renew a stopped run window.
- Evaluate the measured Git-history extraction opportunity before any patch:
  identical829blobs took11.977s individually versus0.212s batched, but this was
  a measurement-only Python prototype and does not authorize a dependency,
  detector change, persistent cache, extra concurrency or a guaranteed79s saving.
- Any production optimization needs equal-workload evidence and complete rights
  detector/security verification. Any further policy change requires its actual
  authority; no blind retry, unrelated process stop or invented readiness rule.

See the approved decision, Phase3 preapproval runtime record and diagnosed
session for exact limits, evidence and consumed probes. G4/profile authority is
independent from this runtime follow-up.

## Phase 4 disposition (2026-11-12)

Status remains **pending**. The one owner-approved candidate run took 555.93s,
passed 26/42 required rows, and exceeded the unchanged loaded 240s target. The
run exposed read-only candidate-snapshot copies breaking mutation controls,
read-only `build/check` cleanup residue, a package-path allowlist mismatch and
an S0 replay assertion failure. No full-lane retry was authorized or performed.
The separately approved three throughput samples passed, but throughput does
not satisfy the wall-time gate.

**Owner:** project owner. **Next action:** if another full-lane qualification is
wanted, first review a corrected, focused candidate and a new exact one-run
proposal. A new run needs a new approval; the consumed allowance does not renew
it. Hosted CI remains a separate unapproved window.

## Focused reduction update (2026-11-13)

Status remains **pending**. Before another full lane, a cheap `core-mutants`
preflight now validates all 14 source replacements, the no-op control and the
declared core/vector test targets before compiling any mutant. The normal row
also shares unchanged test translation-unit objects only within that invocation
and only while the mutation/include contract proves them independent; path/time
macros, included `.inc`/`.c` sources and duplicate suite declarations are
checked before that path is enabled. Future table changes outside `c/core/*.inc`
take the old per-mutant compile path.

The focused row passed all 14 mutants and its controls. One before/after sample
measured 88s and 71s respectively, but host load differed, so this does not
prove the required lane meets 150/240s. The full lane was not run and no retry
allowance was used. Next: complete the checker rights/review gates, rebuild the
installed package for the resulting clean commit, then prepare a fresh exact
proposal. The owner must separately authorize any full-lane run.

The focused review found and fixed one control-ordering gap: the injected bad
table is now rejected before cold or stale fixture generation can compile. The
re-review is clean. On the current candidate, the standalone history rights
scan passed in 32.21s at load 12.79/18 CPUs (422 files, 1,063 historical
blobs). That does not prove why the prior full-lane row timed out. The final
proposal must be regenerated for the latest clean commit; preserve the 120s
rights-row limit, 150/240s lane targets, and no-retry rule.

The one required-lane attempt approved for commit
`54572720be0e001641f81e2415356cec048ad155` was consumed in setup after 0.30s.
A dangling `build/check` symlink caused `mkdir: build/check: No such file or
directory`; no required row ran. The snapshot now owns a real output directory,
and its synthetic control proves the wipe/recreate leaves a pre-existing host
output marker unchanged. The focused review is clean. This attempt does not
renew the allowance: prepare and review a new exact proposal before asking for
a new one-run approval. Keep the 319.13s historical estimate and 240s target
distinct; this setup fix does not claim the runtime gate is met.

## Subsequent approved attempt and local correction (2026-11-13)

The owner approved one run for the exact clean candidate `9038d34`. It passed
41/42 required rows and 41 controls, then failed `identity-validate` because
the S0 sidecar lacked `s0.guest_fail_verdict`. The required lane took 397.66s
against the unchanged 150s idle and 240s loaded ceilings. Start load1 was 7.75
on 18 CPUs, so the formal classification was idle. `core-mutants` (87s),
`check-rights` (50s), `core-tests` (28s), `check-ledger` (23s), and
`poison-differential` (20s) were the slowest rows. There was no row timeout.
The one-run allowance is consumed; do not retry it.

Root cause: `headless-fail.stdout` is produced by a FAIL guest invocation with
the wrong expected verdict. That expected rejection suppresses the report
fields, so the sidecar was reading an empty verdict. The successful
`graphics-fail` replay now saves its observed report to
`headless-fail-report.stdout`; identity reads that file, and sidecar creation
checks pass=`600d`, fail=`dead`, and report version `1` before publishing.
Focused S0 positive and negative checks passed, and the independent fix review
is clean.

The measured rights row was 50s. Historical extraction now uses one Git batch
stream and a small C17 splitter while preserving the scanned blob contents and
order. The current focused `--history` scan passed for 426 files and 1,071
historical blobs in about 28s; its exact planted control and all 35 rights and
ledger detector cases passed. This standalone timing has no comparable load
record and does not prove the lane became faster. Keep this optimization
separate from the required-lane measurement.

**Status remains pending.** The latest measured lane still misses its
unchanged budget by 247.66s against the applicable idle ceiling and 157.66s
against loaded. Review and measure additional low-risk savings before deciding
whether a new exact proposal is worth presenting. Any new full-lane attempt
requires a new clean candidate and a new explicit owner approval; throughput
and hosted windows remain separate and unauthorized.

## Additional setup reduction (2026-11-13)

The canonical inventory now generates S0 before the relocated consumer build.
That build configures the CTest L0/S0 fixtures once; `consumer-ctest` verifies
same-run passing records, tree/run identity, exact cache inputs and moved-prefix
import before reuse. Standalone `consumer-ctest` still configures and builds
independently. Focused direct-script runs, using a synthetic same-run results
file rather than the canonical lane runner, passed all 52 CTest cases;
stale receipt, altered S0 cache, inventory mismatch, wrong-prefix, skip,
state-change and refusal-exit controls passed. The history scan passed in 21s
across 426 files and 1,080 blobs, and all 35 rights/ledger detector cases
passed.

This removes a duplicate configure/build from the CTest row but shifts fixture
setup into `build-relocate`; there is no full-lane measurement of the net effect.
**Status remains pending.** Do not infer the 150/240-second gate is met. Prepare
a fresh exact candidate proposal after the focused review and rights scans; any
new required-lane attempt needs a new owner approval.

## Narrow ledger control (2026-11-13)

The ledger hash control now stages only the real `fixtures/l0/good.xkqr` row in
a minimal temporary Git repo, flips one byte and requires exactly one
`ledger.hash` finding. The full positive check still validates all 19 rows and
regenerates generated-only rows twice with their row-specific ID/path mapping.
Focused timings were 11.32s positive and 0.35s control; the previous 23s lane
row was measured under different host conditions, so this is directional only.
All 35 rights/ledger detector cases, the planted-nothing detector control, the
rights hash control, the Bash/inventory checks and four history scans over
426 working files/1,088 blobs passed; elapsed time ranged from 20.28s to
40.99s. See the phase runtime record and
`build/evidence/phase4-runtime-ledger-control/` for logs.

**Status remains pending.** The previous required-lane allowance is consumed;
no full-lane attempt or throughput window ran. Keep the 150/240-second limits
and controls. Review the fresh candidate and decide whether a new exact
proposal is worthwhile before requesting a new required-lane allowance.

## Closure (2026-12-01)

Status is **done**. Evidence: `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md`,
section "Consumed required-lane and throughput windows at 5278d4bd54dc" (ignored local receipts under
`build/evidence/phase4-runtime-5278d4bd54dc/`).

- The gating failure was the loaded 240s ceiling (319.13s at load 51). The owner-approved window on candidate 5278d4bd54dc passed
  42/42 required rows and 42 controls in 98.17s in loaded mode (load1 31.24, 18 CPUs), budget verdict ok, all exit codes 0.
- Exit criteria: a wall-time record with exact source, content, recording, profile, output, host and load conditions is in
  `approval.tsv` and the 04-RUNTIME section; throughput stayed distinct from the wall-time gate; every required row and control
  passed (42/42, 42), the 14 mutants plus none and all row timeouts are preserved, and the build-job cap is now 8 under the owner-approved
  `docs/decisions/phase4-build-cap-2026-12-01.md`; the history-extraction opportunity was evaluated before it was patched (2026-11-13
  sections); `git diff 9038d34 -- checks/lane-budget.tsv` shows only three added plan rows (04-08, 04-09, 04-10) at the same 150/240
  values, so no target was silently raised; no blind retry (each window was owner-approved and consumed once).
- Residue: the idle 150s figure was not measured on an idle host. That is an unmet measurement, not a failure, and does not reopen the
  Phase 3 deferral whose failed gate was the loaded ceiling. Hosted-lane timing is a separate FND-06 matter. No hardware-accuracy claim.
