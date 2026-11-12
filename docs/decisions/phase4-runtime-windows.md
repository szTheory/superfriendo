# Phase 4 runtime windows

**Status:** proposal prepared; owner runtime approval still required  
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
scope, and its recurring-cost behavior. The GitHub connector cannot create the
repository or push the full history, so neither action has occurred. GitHub
Actions remain disabled until an exact hosted execution window is separately
approved. A hosted run is not implied by either local window.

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

## Decision options

- **Approve both recommended local windows:** one canonical required run and
  exactly three throughput samples on the final identified candidate. The
  results may still fail their existing checks/targets; no retry follows.
- **Approve a named subset:** specify the required-lane run, the three throughput
  samples, or both. Unselected windows remain stopped.
- **Preserve all stops:** no local or hosted execution; the named owner action
  remains approval of an exact candidate-bound window.

An optional one-run hosted window requires its own exact selection, bound to the
approved workflow and private repository after repository setup becomes
available. No Actions execution is currently possible in this workspace.
