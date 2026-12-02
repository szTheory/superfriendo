# Installed headless runner

`xkq-run` is the installed command for replaying a timestamped S0 recording
through the same parser and xkq facade used by `xkq-replay`. It reads files and
writes host-side observations; it does not add host I/O to the machine core.

## Invocation

```sh
prefix/bin/xkq-run \
  --content diagnostics.sfc \
  --recording inputs.xkqr \
  --expect assertions.expect \
  --profile-record prefix/share/xkq/profiles/s0-ntsc-lorom.profile \
  --package-manifest prefix/share/xkq/package.sha256 \
  --output-dir ./s0-run
```

`--output-dir` and `--profile-record` are required together. Add
`--package-manifest` to bind the output to an installed package. Package-bound
evidence is currently limited to S0 recordings with a semantic expectation
file. Before replay, the runner checks the complete installed inventory and
requires itself and the profile to resolve inside that package. Before publishing
the completion record it rechecks package metadata and the exact workload bytes.
The profile record must match the installed profile and its adjacent G4 decision
record. The run record stores those hashes separately from source, fixture,
input, package, raw-output and replay-digest identities.

`xkq-run-manifest-v1` marks package-bound evidence. Source-tree `xkq-replay`
output remains supported under the distinct
`xkq-unbound-run-manifest-v1` format; that format is not installed-package
evidence. Neither format is an ABI, save-state, release-version or hardware
qualification promise.
The installed `sha256.vectors` file sits beside `xkq-run`; startup verifies those
SHA-256 helper vectors before it accepts hashes. This is separate from CPU
instruction vectors or a CPU correctness run.

The installed command accepts `--sha256-selftest-only` for that startup-vector
check. `xkq-replay` remains the compatible existing source-tree consumer. Test
injection options are compiled only into the uninstalled test consumer and are
not part of the installed command.

## Output files

Successful runs contain five files:

| File | Contents |
|------|----------|
| `progress.tsv` | Ordered machine-progress observations, including absolute master clock, frame/event counts, latch and scratch summaries, counted audio total and consumed time. |
| `video.raw` | Concatenated video frame bytes with no host padding. |
| `audio.s16le` | Concatenated signed 16-bit little-endian stereo sample bytes with no host padding. |
| `streams.tsv` | Stream type, index, byte offset and length, plus the public progress/video/audio descriptors. Offsets and lengths identify each payload in the matching raw file. |
| `run.manifest` | Completion marker, semantic verdict, package/source/profile/input identity when package-bound, raw-file lengths and SHA-256 hashes, and separate replay observation digests. |

The tab-separated descriptor columns are defined in the file headers. Video
descriptors include clock, width, height, stride, format, field and region.
Audio descriptors include clock, format, sample rate, channels and sample count.
Progress rows preserve observation order and their absolute master clocks.

`run.manifest` is published last, after semantic assertions pass, staged files
are fully written, and every close succeeds. Its `progress.tsv.sha256`,
`video.raw.sha256`, `audio.s16le.sha256` and `streams.tsv.sha256` values hash the
actual files. `replay_digest.progress`, `replay_digest.video` and
`replay_digest.audio` are separately labelled repeatability observations; they
are not a claim of hardware accuracy.

The current profile reports `hardware_accuracy=model-not-qualified`,
`audio=dsp-model-native-32khz`, and `ipl=clean-room-original`. The audio payload is the
raw S16LE stereo stream of the integrated S-DSP model at its native 32 kHz rate, never
resampled; a recording whose guest sends no APU traffic yields all-zero samples. The IPL is an original
clean-room routine, not the Nintendo IPL (boot timing and post-boot state are not claimed equivalent), and the DSP
interpolation is an original B-spline, not the hardware gaussian table. A matching hash
proves artifact identity only; it does not prove content permission, hardware
accuracy or game compatibility.

## Ownership and failures

The installed C header is the caller contract for machine ownership. Content passed to
`xkq_load` is copied into machine-owned storage on success, so the caller may release or
change its source bytes; a refused or allocation-failed load leaves the current machine
session intact. Callers retain ownership of progress, descriptor and stream buffers supplied
to read/advance operations. A size query uses a null buffer with zero capacity; a null buffer
with positive capacity is invalid, and an undersized copy reports the required byte count
without changing the descriptor or caller buffer. A successful copy writes only the reported
bytes. Destroy releases the machine and its copied content through the allocator supplied at
creation.

The moved-package consumer runs these rules against the installed header for S0, including
report/progress/video/audio boundaries, zero-sample null audio, pre-load lifecycle status,
allocation failures and refused reloads compared with a fresh peer. S0 audio remains a counted
silence model; these contracts say nothing about waveform generation.

The runner exclusively creates the requested output directory with restrictive
permissions. It refuses an existing directory or symlink destination and leaves
caller-owned files unchanged. Two processes targeting the same path cannot both
own it: one creates the directory and the other receives the refusal.

Output is written to private staging files and renamed into place before the
completion manifest. Semantic failure, write/flush/close failure, size or offset
overflow, and interruption do not publish `run.manifest` or success digests. The
runner cleans only files in the directory it created; if cleanup itself fails it
reports that failure and may leave a private staging file, still without a
completion marker.

Exit status is `0` for semantic PASS and complete output, `1` for replay,
assertion or output failure, and `2` for invalid usage, refusal or an unavailable
input/prerequisite. Diagnostics and assertions go to the process output, not into
the raw payload files.

## Check coverage

The required `runner-output` inventory row runs `checks/runner-output.sh`. Its
positive path invokes a moved installed package and checks exact semantic
assertions, observation counts, selected public descriptors, raw byte lengths
and hashes. Its `--control` path first proves the clean output is accepted, then
removes `run.manifest` from a copy and requires the completion check to reject
that applied fault with `runner.output`.

`checks/installed-runner.sh --selftest` also builds a separate sanitized
consumer against only the moved `xkq` CMake package. The installed `xkq-run`
and consumer replay the same original S0 content and recording. The check compares
semantic assertions, the three progress/video/audio replay digests, and SHA-256
hashes of the raw progress, video, audio and stream files. Their completion
records keep the package-bound and source-consumer-unbound formats distinct;
the package-bound record is validated against the installed manifest and exact
workload bytes. Missing-runner, source-path substitution, copied-prefix,
tampered-manifest and corrupt-payload controls must be rejected before they can
produce successful run evidence. The current S0 output is the DSP model's stream
(all zero for the diagnostic and scenario guests, which send no APU traffic) and model-not-qualified evidence.

## WASI second-target determinism check

Native development keeps the ordinary CMake build. The optional second target
uses the project-local pinned SDK at `.tools/wasi-sdk-27.0` and the installed
Wasmtime runtime; it does not require Docker. Configure the CMake target with:

```sh
cmake -S . -B build/wasm-s0 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/wasm32-wasip1.cmake \
  -DXKQ_WASI_SDK="$PWD/.tools/wasi-sdk-27.0"
```

Run the bounded installed-runner proof with
`/bin/bash checks/wasm-replay.sh --selftest`. It builds the native and WASI
packages from the same C tree, generates one source-owned S0 recording and
expectation, and runs each package once. Wasmtime receives a read-only copied
input tree and a separate fresh output mount, with no checkout or home mount.
Both packages are built in CMake Release mode so startup package hashing stays
within the runtime's explicit budget. The run has a 1,000,000,000-instruction
fuel ceiling, a 30-second guest timeout,
a 64-MiB guest memory ceiling and a 120-second overall check limit. The check
requires guest semantics and progress assertions independently on each target,
then validates each completion manifest and compares the three replay digests
and raw progress, video, audio and stream-descriptor bytes. Its result is a
determinism control only; it does not claim browser support or hardware
accuracy. The WASI runner reserves a 1-MiB stack for package path validation;
Wasmtime's memory ceiling includes that stack. Each harness invocation starts
in a fresh work directory; interrupted run artifacts are rejected and never
resumed.

The scheduled `wasm-digest` row covers this distinct recurring cross-target
divergence class and remains outside the required PR lane because the executable
toolchain has its own acquisition and runtime scope. Keep Docker as an optional
future wrapper if onboarding or CI evidence shows a concrete benefit; require an
immutable image digest before adopting it. See
[`phase4-second-target.md`](decisions/phase4-second-target.md) for the reviewed
local-versus-Docker DX recommendation.
