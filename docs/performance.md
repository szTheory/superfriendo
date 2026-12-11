# Performance evidence

Superfriendo records performance by named workload, installed artifact, host,
and measurement scope. A required-check wall-time result and emulated throughput
are separate measurements.

## Emulated throughput

The installed `superfriendo-run --measure-throughput` mode is designed for the original
generated S0 frame-tap fixture (`s0-ntsc-lorom`, seed
`0123456789abcdef`, one recorded input, 100000 requested master clocks). Each
invocation creates a fresh machine and reports:

- host monotonic elapsed nanoseconds and integer emulated master clocks/second;
- requested and actual progress, including instruction-boundary overshoot;
- frame/audio counts and separate progress, raw-video and raw-audio digests;
- package, source, compiler, profile, recording, content and expectation identities.

Timing covers create/load/advance/observe/assert/destroy, including in-memory
raw video and audio observation. It excludes command-line parsing, fixture
reads, package verification, output-file writes and final report printing. The
host clock does not enter machine state. A changed workload, package, source or
profile is refused or fails identity validation.

The runtime gate validates a 32-field throughput record, including the metric,
timing scope, elapsed nanoseconds and seconds, derived rate, package/build
identities, and each unique 64-hex observation digest. Duplicate or contradictory
fields fail closed before a sample can qualify.

The approved 2026-11-12 candidate produced exactly three fresh invocations, no
warmup, a 60-second per-process limit and a 180-second total limit. All samples
passed semantic and identity checks:

| Sample | Host elapsed | Master clocks / host second |
|--------|--------------|-----------------------------|
| 1 | 6,712,000 ns | 14,899,284 |
| 2 | 6,277,000 ns | 15,931,814 |
| 3 | 6,028,000 ns | 16,589,913 |

Each sample executed 100,004 clocks (four-clock instruction-boundary overshoot),
one frame, 149 audio samples and 74 audio chunks. Progress, raw-video and
raw-audio observation digests matched across all samples. The host was macOS
26.6.2 on arm64 Mac17,9 with 18 CPUs; observed one-minute load averages were
29.71, 30.00 and 30.32 before the respective samples (five- and fifteen-minute
averages were 32.63 and 29.57–29.55). These are measurements of this identified
diagnostic profile under the observed host conditions, not a performance target
or a hardware-accuracy claim. The required-lane result and exact identities are
recorded in [04-RUNTIME.md](../.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md).
See [the Phase 4 runtime-window decision](decisions/phase4-runtime-windows.md)
for the candidate-bound approval gate.

A second candidate was measured on 2026-12-01: commit `5278d4bd54dc`, source
tree prefix `7ea63574cb2d`, installed runner sha256
`059dcf4d543a678eeb2918410a27d2a1de7b909553c2b3f3d2e7ba75ae6e2d8a`, package
manifest sha256 `3573d80fac7021b0eb3235ce4bd55ca0754f7df11eea7ef9e830f436d310b9a4`.
Same workload (`s0-ntsc-lorom`, seed `0123456789abcdef`, content `a8f3e9eb...`,
recording `5f5194a3...`, 100000 requested master clocks, 100,004 executed). It
produced three fresh invocations, no warmup, a 60-second per-process limit and a
180-second total limit; all passed semantic and identity checks and their
observation digests equal the earlier candidate's. Host: macOS 26.6.2, arm64
Mac17,9, 18 CPUs.

| Sample | Host elapsed | Master clocks / host second | One-minute load before sample |
|--------|--------------|-----------------------------|-------------------------------|
| 1 | 3,934,000 ns | 25,420,437 | 17.61 |
| 2 | 3,219,000 ns | 31,066,790 | 17.32 |
| 3 | 3,377,000 ns | 29,613,266 | 16.65 |

These are installed-runner measurements of this identified diagnostic profile on
the named candidate under observed host load. They are not accuracy evidence, not
a benchmark claim and not a performance target. They are not comparable to the
earlier candidate's table without accounting for the different candidate,
package and load.

## Required-lane wall time

Phase 3's reviewed required lane measured 319.13 seconds at load 51 on an
18-CPU host. This exceeded the unchanged 240-second loaded target. The 150-second
idle and 240-second loaded targets, all required rows and controls, fourteen
mutants plus the none control, per-row timeouts remain in force. The build-job maximum is eight since the
owner-approved record `docs/decisions/phase4-build-cap-2026-12-01.md` (2026-12-01); the Phase 3
measurement above was taken under four jobs. The measured 11.766-second Git-history extraction lead is setup evidence
only; it does not cover the full 79.13-second overrun and no production change
or guaranteed recovery is claimed.

Phase 4's one approved canonical run took 555.93 seconds, passed 26 of 42
required rows, and failed the unchanged loaded 240-second budget. Its slowest
rows were `check-rights` (120s, timeout), `check-ledger` (78s),
`checker-selftest` (47s), `core-tests` (32s) and `core-purity-mutations` (31s).
Mutation controls encountered read-only files in the candidate snapshot and
stale read-only cleanup residue; other failures included a package-path
allowlist mismatch and an S0 replay assertion. This result is preserved and was
not retried. It does not qualify the runtime gate. See [04-RUNTIME.md](../.planning/phases/04-headless-runner-and-installed-artifact-proof/04-RUNTIME.md)
for the exact candidate, failed rows and follow-up.

The 2026-12-01 run on candidate `5278d4bd54dc` passed 42 of 42 required rows and
42 controls in 98.17 seconds in loaded mode (start load 31.24 on 18 CPUs)
against the unchanged 240-second ceiling. The idle 150-second target was not
measured. The earlier Phase 3 319.13-second and Phase 4 555.93-second and
397.66-second results stay recorded as history. Harness wall time and emulated
throughput remain separate measurements.
