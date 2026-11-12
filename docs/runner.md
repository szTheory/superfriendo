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
`audio=silent-count-model`, and `ipl=not-executed`. The audio payload represents
the model's counted silence, not a demonstrated sound waveform. A matching hash
proves artifact identity only; it does not prove content permission, hardware
accuracy or game compatibility.

## Ownership and failures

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
produce successful run evidence. The current S0 output remains counted silent
audio and model-not-qualified evidence.
