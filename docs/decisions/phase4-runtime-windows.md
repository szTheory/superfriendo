# Phase 4 runtime windows

**Status:** approved local windows consumed; hosted window 1 (approved 2026-12-01) consumed by run 46765782584, which failed at the LLVM install step before the lane ran (one earlier dispatch was rejected at parse time and created no run); hosted window 2 (approved 2026-12-01) consumed by run 46772683523, which failed at the installed-size check of the LLVM step before the lane ran; hosted window 3 (size fix, approved 2026-12-02) consumed by run 46786464626, whose required lane passed (42/42, 73 s) and whose evidence collection failed; hosted window 4 (evidence-collector fixes, approved 2026-12-02) consumed by run 46794378889, which passed with complete evidence
**Decision owner:** project owner  
**Authority boundary:** local required-lane, emulated-throughput and hosted CI runs are independent windows.

## Why this is a separate decision

The reviewed Phase 3 required lane passed its checks but took **319.13 seconds**,
over the unchanged **240-second loaded target**. The 150-second idle and
240-second loaded targets remain in force. The measured Git extraction lead was
11.766 seconds on one setup comparison. It covers only part of the 79.13-second
overrun and does not justify a production optimization or promise recovery.

The run windows below would consume actual machine time and could still fail.
There is no automatic retry, load-based readiness gate, timeout change, skipped
check, additional dependency, cache or concurrency increase. The full lane keeps
its existing rows, controls and per-row timeouts, fourteen core mutants plus the
none control, and a four-build-job maximum.

## Recommended local windows

The recommendation is to authorize each local measurement independently:

1. **One canonical required-lane run** using
   `/bin/bash scripts/check.sh --lane required --require-clean`. Measure and
   classify that same log against the existing 150/240-second targets.
2. **Three throughput samples** of the installed `xkq-run`, each a fresh
   create/load/advance/observe/assert/destroy lifecycle for the same original
   `s0-ntsc-lorom` frame-tap fixture. There are zero warmups, at most 60 seconds
   per process and 180 seconds for the three samples. Stop on the first failure
   or timeout; do not retry.

The runner uses host `CLOCK_MONOTONIC` only for measurement. It reports actual
emulated master-clock progress including the four-clock workload overshoot,
frames, audio samples, observation digests and the exact source, package,
runner, library, profile, recording, content and expectation identities. Its
measurement covers machine creation and load, execution, in-memory raw video
and audio observation, semantic assertions, and destruction. It excludes CLI
parsing, fixture reads, package verification, output-file writes and final
report printing. No machine clock or deterministic state depends on host time.

The throughput fixture is fixed to seed `0123456789abcdef`, one port-0 input at
master clock `47352` with state `0a52`, and requested end `100000`. The runner
refuses a different workload or an unverified installed package. Samples must
report identical workload/package identities and identical progress, video and
audio digests. The rate is integer emulated master clocks per host second; it is
a result for this named diagnostic profile and host, not a universal threshold
or an accuracy claim.

## Hosted window

G5 approved a private GitHub workflow proposal, the repository/source upload
scope, and its recurring-cost behavior. The 2026-12-01 amendment in
`docs/decisions/G5-hosting.md` raised the enforced step cap and approved exactly
one hosted run (see the hosted window record below). Actions stay disabled except
for that single run. A hosted run is not implied by either local window.

## Candidate binding and consumption

Before asking for a runtime decision, run
`/bin/bash scripts/phase4-runtime.sh --plan` after source is committed and the
focused installed-package evidence is rebuilt under `build/phase4-runtime/`,
outside `scripts/check.sh`'s disposable `build/check/` directory. This keeps the
installed package available if the required-lane window runs first. The printed proposal must show a
clean source commit/tree, installed package manifest and payload hashes, exact
fixture/profile hashes, compiler/build identity, host OS/architecture/model/CPU
count, commands, counts, limits and evidence path. A missing or mismatched value
leaves the proposal incomplete and prevents approval consumption.

After the owner chooses a window, its exact reply and all bound fields go in the
ignored, candidate-specific `build/evidence/phase4-runtime-<12-char-commit>/approval.tsv`.
The runtime command checks the clean checkout commit and host, creates a
content-addressed source/package snapshot, and validates its full source tree
and installed inputs against the approval before recording consumption. The
canonical lane, installed runner, and candidate-controlled helper scripts run
from that snapshot. Symlinked evidence directories and output paths are refused
before window consumption. Receipts and results stay under the ignored evidence
directory so they do not alter the source candidate. Any checkout, snapshot,
approval, or installed-artifact change invalidates the window. A new candidate
needs a new exact owner decision.

## Consumed local-window result (2026-11-12)

The owner approved one required-lane run and exactly three throughput samples
for commit `e9b43808e85a71038c49abb638bf42eb7f78be65`, source tree
`ef8fe586d6267e0e1b43b31930fc77908a6b2c2b01979d4b42529693e003fdd8`, and the
package/workload identities recorded in
`build/evidence/phase4-runtime-e9b43808e85a/approval.tsv` (ignored local evidence).
The required lane took 555.93 seconds, passed 26/42 required rows, and failed the
unchanged loaded 240-second target. The exact command ran once and is not
authorized for retry. The independent three-sample throughput window completed
with all sample identities and semantic assertions matching; measured rates and
host conditions are in `docs/performance.md` and the retained evidence logs.

The consumed result does not qualify the required lane or satisfy the pending
runtime todo. A changed candidate needs a new exact owner-approved window. At the time of that
result the hosted window was unapproved (`hosted_runs=0`) and no repository
upload or GitHub Actions run had occurred; that is history and is superseded by
the record below.

## Hosted window record (2026-12-01)

The owner approved the G5 hosted lane step-cap amendment and exactly one hosted
run on 2026-12-01; the verbatim reply and the full amendment, including the
local-versus-hosted delta, are in `docs/decisions/G5-hosting.md`. The hosted
candidate executes tree H, not the locally qualified tree; the 150/240-second
targets remain a reported verdict, not an enforced kill. `hosted_consumed` is `yes`, set in the post-run record commit and in the ignored
`consumption.tsv` written for H2 before dispatch.

A first dispatch on an earlier candidate was rejected by GitHub with HTTP 422
(workflow parse error) before any run was created; it spent no compute and is
history only. The owner approved a replacement candidate H2 and the same single
run; see the correction section in `docs/decisions/G5-hosting.md`. The window was
consumed by run 46765782584 and is recorded below.

```text
format=phase4-hosted-window-v1
window_sequence=1
decision=approved
hosted_runs=1
hosted_consumed=yes
owner_reply=yes
owner_reply_attribution=owner
decision_date=2026-12-01
trigger=workflow_dispatch-once
rerun=forbidden
actions_after_run=disabled-immediately
correction_owner_reply=yes
correction_owner_reply_attribution=owner
correction_date=2026-12-01
```

Scope sentence approved with that reply: raise the hosted required-lane step cap
from 4 to 10 minutes and the job cap from 20 to 25 minutes (150s/240s targets stay
as the reported verdict, not enforced by killing the run; everything else in the
workflow unchanged); one `workflow_dispatch` hosted run on the amended commit with
Actions enabled only for that run then disabled again; cost ceiling about $1.55
per run at the 25-minute job cap; the hosted commit differs from the locally
qualified 5278d4b by docs, two workflow timeout lines and the CI checker, and no
claim may say the hosted run tested the identical tree; Actions disabled after the
run reaches a terminal state (or on anomaly).

## Hosted window result (2026-12-01)

- Run 46765782584 (attempt 1) on candidate H2
  `0d373547c6ac06db9a39a4db6c9d197d9a344a0c`, event `workflow_dispatch`,
  conclusion failure.
- Failing step: `Install the pinned LLVM 21 bottle`, observed message
  `Invalid tap name: '/users'`: the formula checksum printed `llvm@21.rb: OK`, then `Invalid tap name: '/users'` 0.87 s later; no bottle checksum line appeared, so the bottle was not reached. The failing command is not named in the log (`brew --cache --force-bottle` with a path is most likely, `brew install --force-bottle --formula` with a path possible; neither confirmed). The
  required lane never started.
- Evidence check: `FAIL-REASON: ci.evidence.job-not-success`.
- Hosted lane wall time was not measured; the 150/240-second targets have neither
  a pass nor a miss at hosted scale.
- Cost: one started macOS minute, about $0.06 at the listed rate.
- Actions read back disabled and the repository runs total is 1. The run was never
  rerun.
- FND-05 and FND-06 stay Pending. This is not a pass and not evidence of CI
  equivalence.
- A further hosted run needs a new exact owner approval and a new candidate that
  fixes the install step. Details: `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md`.

## Hosted window record 2 (2026-12-01, install fix)

After hosted run 46765782584 failed at the LLVM install step, the owner replied
`approve` (verbatim) to the probe track and its conditional grant of one full-lane
evidence dispatch once a probe passed. Probe 2 passed, the fix is ported, and the
second amendment in `docs/decisions/G5-hosting.md` and
`docs/decisions/phase4-hosted-probe-2026-12-01.md` record the details. This window
covers exactly one hosted run on the new candidate, with Actions enabled only for
that run and disabled right after; there is no rerun. `hosted_consumed` flips to
`yes` in the post-run record commit and in the ignored `consumption.tsv` written
for the new candidate before dispatch. Window 1 above is history and stays
consumed.

```text
format=phase4-hosted-window-v1
window_sequence=2
decision=approved
hosted_runs=1
hosted_consumed=yes
owner_reply=approve
owner_reply_attribution=owner
decision_date=2026-12-01
trigger=workflow_dispatch-once
rerun=forbidden
actions_after_run=disabled-immediately
install_fix_owner_reply=approve
install_fix_owner_reply_attribution=owner
install_fix_date=2026-12-01
```

## Hosted window 2 result (2026-12-01)

- Run 46772683523 (attempt 1) on candidate `0866d9e253dc4defac6c94abe9123ce255b1f389`
  (parent `dd105cb21f2d4206a484548b31e2618aa53be949`, `window_sequence=2`), event
  `workflow_dispatch`, conclusion failure.
- Failing step: `Install the pinned LLVM 21 bottle` after about 24 s, message
  `ENV: pinned LLVM installation exceeds 4 GiB` (exit 2), after the tap, trust,
  cache query, bottle check and `brew install` had succeeded. The size was measured
  with a symlink-following `du` (5,221,488 KB) against real usage of 1,598,436 KB.
- The Wasmtime step, toolchain validation and the lane were skipped. No hosted lane
  wall time was measured; the 150/240-second targets have no hosted verdict.
- Details: `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md`.

Window 2 is consumed and is not rerun. FND-05 and FND-06 stay Pending.

## Hosted window record 3 (2026-12-02, size fix) - APPROVED, CONSUMED

The owner approved this window on 2026-12-02 (verbatim reply in the record below).
It covered exactly one hosted run with no rerun and is now consumed by run
46786464626 (see "Hosted window 3 result"). The earlier approval and install-fix
fields belong to windows 1 and 2 and are history.

```text
format=phase4-hosted-window-v1
window_sequence=3
decision=approved
hosted_runs=1
hosted_consumed=yes
owner_reply=Follow your recommendations. approve
owner_reply_attribution=owner
decision_date=2026-12-02
trigger=workflow_dispatch-once
rerun=forbidden
actions_after_run=disabled-immediately
install_fix_owner_reply=Follow your recommendations. approve
prior_window_results=1:run-46765782584:failed-install;2:run-46772683523:failed-size-check
```

## Hosted window 3 result (2026-12-02)

- Run 46786464626 (attempt 1) on candidate `fe75ff4a1ff2bcfbe3179f3c0e027de49a777018`
  (`window_sequence=3`), event `workflow_dispatch`, conclusion failure.
- The required lane PASSED: `CHECK RESULT: PASS (42/42 required, 42 controls,
  lane=required)` in 73 s on a 5-CPU hosted runner (one sample, reported against the
  150/240-second targets, not enforced).
- `Collect required evidence` then failed in under 1 s with
  `FAIL-REASON: ci.evidence.copy-environment` (the collector copied the environment
  report onto itself), and the retained artifact lacks the run identity. The repo's
  own `--evidence-check` on a copy refuses with `FAIL-REASON: ci.evidence.source-tree`.
  The hosted evidence is incomplete.
- Details: `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-CI-REVIEW.md`.

Window 3 is consumed and is not rerun. FND-05 and FND-06 stay Pending.

## Hosted window record 4 (2026-12-02, collector fix) - APPROVED (single evidence run)

The owner replied "yes" (2026-12-02) to the agent's proposal of one hosted evidence run on candidate H b794c25cc106c4f5ac007f1b2d51923d194482e5 (tree 80b5925ff8436ca9791548a93ce04c58599fe559b0b02eb998e2d486b4e51ac6, workflow sha256 9a4f1e16a079f7a3f1b6ecfc5c49bffd155c866cf2284ec2536d778829ab718a). It covers exactly one hosted run with no rerun. The earlier approval
and install-fix fields belong to earlier windows and are history.

```text
format=phase4-hosted-window-v1
window_sequence=4
decision=approved
hosted_runs=1
hosted_consumed=yes
owner_reply=yes
owner_reply_attribution=owner
decision_date=2026-12-02
trigger=workflow_dispatch-once
rerun=forbidden
actions_after_run=disabled-immediately
install_fix_owner_reply=yes
prior_window_results=1:run-46765782584:failed-install;2:run-46772683523:failed-size-check;3:run-46786464626:lane-pass-collector-failed-evidence-incomplete
```

Result: run 46794378889 (workflow_dispatch, attempt 1, H-child A2 b614af9b71dd) concluded success. Required lane 42/42 rows and controls in 61 s; hosted `--evidence-check` PASSED. Window 4 is consumed and not rerun. Note: enabling Actions after the push also started a push-triggered run 46794379679 on the same commit (success, 92 s job); the repo has 8 runs, about $0.65 estimated of the $5 cap. Actions are disabled.
