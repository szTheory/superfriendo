# Installed headless runner

`superfriendo-run` is the installed command for replaying a timestamped S0 recording
through the same parser and superfriendo facade used by `superfriendo-replay`. It reads files and
writes host-side observations; it does not add host I/O to the machine core.

## Invocation

```sh
prefix/bin/superfriendo-run \
  --content diagnostics.sfc \
  --recording inputs.xkqr \
  --expect assertions.expect \
  --profile-record prefix/share/superfriendo/profiles/s0-ntsc-lorom.profile \
  --package-manifest prefix/share/superfriendo/package.sha256 \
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

`superfriendo-run-manifest-v1` marks package-bound evidence. Source-tree `superfriendo-replay`
output remains supported under the distinct
`superfriendo-unbound-run-manifest-v1` format; that format is not installed-package
evidence. Neither format is an ABI, save-state, release-version or hardware
qualification promise.
The installed `sha256.vectors` file sits beside `superfriendo-run`; startup verifies those
SHA-256 helper vectors before it accepts hashes. This is separate from CPU
instruction vectors or a CPU correctness run.

The installed command accepts `--sha256-selftest-only` for that startup-vector
check. `superfriendo-replay` remains the compatible existing source-tree consumer. Test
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

`--audio-only` (requires `--output-dir` with `--profile-record`) still reads
every video frame for the video digest and any video expectations, but records
no video stream: `video.raw` is written empty (0 bytes) and `streams.tsv`
carries no `video` rows. `progress.tsv`, `audio.s16le`, the three replay digests
and the semantic verdict are unchanged. The flag lets a long audio capture fit
the per-stream output buffer; it changes only the recorded output shape and is
not a fidelity or compatibility claim.

`run.manifest` is published last, after semantic assertions pass, staged files
are fully written, and every close succeeds. Its `progress.tsv.sha256`,
`video.raw.sha256`, `audio.s16le.sha256` and `streams.tsv.sha256` values hash the
actual files. `replay_digest.progress`, `replay_digest.video` and
`replay_digest.audio` are separately labelled repeatability observations; they
are not a claim of hardware accuracy.

A failed advance that carries a core fault is reported separately from any other
bad state. The runner prints one deterministic line,
`FAULT: code=... stage=... pc=... pbr=... opcode=... clock=...`, with no host
time, and writes two files into the same output directory instead of a
completion marker:

| File | Contents |
|------|----------|
| `fault.tsv` | Line 1 is the in-band format id `superfriendo-fault-v0`; line 2 is the header `code stage pc pbr opcode clock`; then one value row: the first-fault code, subsystem stage name, program counter, program bank, last fetched opcode and master clock. |
| `fault-trace.tsv` | Line 1 is the in-band format id `superfriendo-fault-trace-v0`; line 2 is the header `ordinal t_start w0 w1 cost stall`; then the retained 32-record trace ring, read before the machine is destroyed; it may contain only the two header lines before the first advance. |

The two fault formats are experimental with no cross-version promise. The exit
status for a failed advance is unchanged, `run.manifest` is never published, and
the runner preserves the directory so the fault record survives abort. A
successful run writes neither file and prints no `FAULT:` line.

The current profile reports `hardware_accuracy=model-not-qualified`,
`audio=dsp-model-native-32khz`, and `ipl=clean-room-original`. The audio payload is the
raw S16LE stereo stream of the integrated S-DSP model at its native 32 kHz rate, never
resampled; a recording whose guest sends no APU traffic yields all-zero samples, while the original
non-silent tone guest (`fixtures/s0/diag-s0-tone.spec`) yields nonzero samples (nonzero bytes, not a
waveform-fidelity claim). The IPL is an original
clean-room routine, not the Nintendo IPL (boot timing and post-boot state are not claimed equivalent), and the DSP
interpolation is an original B-spline, not the hardware gaussian table. A matching hash
proves artifact identity only; it does not prove content permission, hardware
accuracy or game compatibility.

## Non-silent diagnostic audio (S0 only, opt-in)

By default an S0 run requires every published audio byte to be zero and refuses a non-zero
byte with `FAIL-REASON: s0.audio-nonsilent` (exit 1). That default is unchanged.

`--allow-nonsilent-audio` (owner authorization, option A, 2026-12-10) skips **only** that
per-byte silence assertion, for a named diagnostic guest that is deliberately authored to
sound (the original `boot-live` S-DSP driver). Every other S0 audio check is still enforced:
missing audio (`s0.audio-missing`), sample count and byte length (`s0.audio-count`,
`s0.audio-truncated`, `s0.audio-range`), format/rate/channels (`s0.audio-format`) and
consumed time (`s0.audio-time`). The flag changes no recording, expectation, digest or
other refusal, and it is rejected together with trace mode.

The flag relaxes one observation check for a deliberately sounding guest. It is not a
hardware, audio-fidelity or compatibility claim: the audio is still the model's stream
under `hardware_accuracy=model-not-qualified`. A run that passes with the flag has proved
that the model produced non-zero samples of the expected size and timing, not that any
sound is correct or audible on hardware.

## Audio statistics (S0 opt-in)

`--audio-stats` prints one observation line after `output_finish` succeeds and immediately
before the three digest lines:

```
AUDIO-STATS frames=<F> dc_offset_milli=<D> clip_fraction_ppm=<C> nonuniform=<U> rms=<R> peak=<P>
```

`F` is the audio sample-frame count (`audio_bytes/4`). Every metric is integer-only, so the
line is identical on every host:

- `dc_offset_milli`: the mean of both channels times 1000, rounded half away from zero, carrying the sign of the sum.
- `clip_fraction_ppm`: the count of rail samples (`INT16_MIN` or `INT16_MAX`) times 1000000 divided by the sample count, rounded half up.
- `nonuniform`: the count of adjacent unequal sample pairs in stream order, carrying the previous sample across chunk boundaries.
- `rms`: the nearest-integer root-mean-square of the sample values.
- `peak`: the maximum absolute sample value, computed in 32-bit arithmetic so `INT16_MIN` is safe.

A zero-length stream prints `frames=0` and all-zero metrics. The flag is rejected with
`--parse-only`, `--sha256-selftest-only`, `--trace`, `--measure-throughput`,
`--test-audio-mutation`, `--resume` and `--snapshot-at`. It is an observation of the
model's audio stream, not a fidelity claim: the same bytes feed the audio digest and the
`stream-export stats` exporter, and the line carries no hardware-accuracy, waveform or
compatibility statement.

## Snapshot capture and resume (S0 only, experimental)

`--snapshot-at N --snapshot-out FILE` (repeatable pairs, at most four) writes the
`superfriendo-save-v1` bytes to FILE and the completion record to `FILE.sidecar` after chunk
`N` of the run has been fully processed. A chunk is one `superfriendo_advance` call of the
runner's own grid (`consumer/replay_grid.h`: 1364 master clocks per call, 256 clocks of
input lookahead, the next call starting from the ACTUAL `p.ticks` after an instruction
overshoot). `N` counts chunks from 1; the word `end` means after the last chunk. Any other
value that the run never reaches, or `0`, is `REFUSED: snapshot.at-range`; a non-S0
recording is `REFUSED: snapshot.profile`. A snapshot is never taken at an arbitrary clock:
the grid after an overshoot depends on history, so a resume at another clock would queue
different input and change `snes_pending_frame`. Capturing reads the machine and does not
change the stream (the digests of a run with and without the options are equal).

`--resume FILE` continues a straight-through run from the chunk after the one captured. It
needs `FILE.sidecar`, the same `--content` and `--recording`, and an `--output-dir` for the
resumed streams. Every refusal below is exit 2 and happens BEFORE `superfriendo_restore`:

| Refusal | Cause |
|---------|-------|
| `resume.sidecar` | sidecar missing, malformed, wrong format id, repeated or reordered key |
| `resume.profile` | sidecar profile is not `s0-ntsc-lorom` |
| `resume.content-sha256` | content bytes differ from the sidecar |
| `resume.recording-sha256` | recording bytes differ from the sidecar (any byte, including the tail) |
| `resume.snapshot-sha256` | snapshot file bytes differ from the sidecar |
| `resume.size` | snapshot file is not `SUPERFRIENDO_S0_SNAPSHOT_BYTES` |

The sidecar `superfriendo-snapshot-sidecar-v1` is the identity record; the CRC-32C inside the snapshot
protects against accidental damage only and is trivially forged. After the three SHA-256
checks the core still refuses wrong content (`snapshot.content`) and every malformed field
(`snapshot.*`); a failed restore is printed as `REFUSED: <id>`. After the restore the
runner cross-checks the stored values (`REFUSED: resume.accumulator NAME`).

The sidecar is not integrity protected: anyone who can write the snapshot can write a matching sidecar. Of its values only
`next_event` is derived exactly (from the serialized queue count); `chunk_index` (row numbering only, at least 1) and
`audio_boundary_clock` (never above the restored clock, zero before the first frame) are only range checked at restore (a wrong boundary clock is later caught by the run loop's per-frame audio sample
comparison; nothing checks `chunk_index` beyond the minimum, so an edit of it renumbers the resumed rows). The resume claim is about
runner-produced pairs.

Sidecar lines, in this order and no others: format id, `snapshot_sha256`, `content_sha256`,
`recording_sha256`, `profile`, `chunk_index`, `next_event`, `audio_boundary_clock`. No timestamp,
path or process id is written; the file is staged and renamed after the snapshot file.

### Run-loop accumulators (written before the code that uses them)

Every local of `run` that survives from one chunk to the next, where it comes from after a
restore at chunk `R`, and how it is cross-checked. `P` is the progress output of `superfriendo_restore`.

| Accumulator | Source on resume | Cross-check |
|-------------|------------------|-------------|
| `p` (ticks, frames, events_applied, latch_xor, scratch_lo, scratch_hi, audio_samples_total, time_consumed) | DERIVED: `P`, the restored state | idempotence snapshot equals the original file byte for byte; tail progress rows equal the straight-through rows |
| `prev_frames` | DERIVED: `P.frames` | the first chunk checks `p.frames - prev_frames <= 1` |
| `video_frames` | DERIVED: `P.frames` (one video frame is read per completed frame) | equals the straight-through frame index of the next frame in `streams.tsv` |
| `audio_samples` | DERIVED: `P.audio_samples_total` | the loop already requires `audio_samples == p.audio_samples_total` after every chunk |
| `audio_bytes` | DERIVED: `4 * audio_samples` (S16LE stereo) | follows from the sample count |
| `audio_chunks` and the progress row index | STORED: sidecar `chunk_index` (one audio chunk and one progress row per call) | must be at least 1; the first resumed row has index `chunk_index`, continuing the straight-through numbering |
| `next_event` | STORED: sidecar `next_event`, then CROSS-CHECKED against the snapshot | `next_event == events_applied + snes_input_count` where the count is the serialized queue length read from the snapshot bytes (every event handed to the machine is applied or still queued, so a lowered or raised value is refused), and also `events_applied <= next_event <= events_applied + 16`, `next_event <= event_count`, and the last queued event has `at` at most `P.ticks + 1364 + 256` (else `resume.accumulator next_event`). Before plan 11-09 only the range held and a lowered sidecar value was accepted (the event would have been queued twice); the sidecar is still not integrity protected beyond the three SHA-256 equalities, which is why the value is derived |
| `audio_boundary_clock` | STORED: sidecar `audio_boundary_clock` (sum of the `time_consumed` of the frames completed so far) | zero while `P.frames` is 0, never above `P.ticks` (else `resume.accumulator audio_boundary_clock`) |
| `audio_boundary_samples` | DERIVED: the audio oracle at `audio_boundary_clock` | the loop recomputes the next boundary from it and compares the per-frame sample count |
| `audio_observed_boundary_samples` | DERIVED: equal to `audio_boundary_samples` (the loop proves equality at every frame boundary before it assigns both) | same |
| three digest contexts | NOT RESUMED: restart empty | a resumed run reports tail digests; its manifest says so with `replay_digest_scope=tail-after-resume` and the whole-run digests of two runs are never compared |
| `ex` (expectation observations) | DERIVED: `expect_seed_resumed` seeds the frame, chunk and sample totals from `P` and the sidecar; nonzero and distinct-value observations start empty | assertions that name an earlier frame are not observable in a resumed run; the round-trip check uses assertions that do not |

A resumed run records `resumed_from_snapshot_sha256`, `resume_chunk_index` and
`replay_digest_scope=tail-after-resume` in its own `run.manifest` only; the manifest and
directory inventory of a plain run are unchanged. Its `progress.tsv`, `video.raw`,
`audio.s16le` and `streams.tsv` hold only the resumed chunks (progress and stream indices
continue the straight-through numbering; byte offsets start at 0 in the new files).

## Trace mode (S0 only, experimental, `superfriendo-trace-v0`)

`superfriendo-run|superfriendo-replay --content PATH --recording PATH --trace FILE [--trace-cap N] [--trace-hash-every K]`
writes a text trace of one run instead of the normal outputs. Trace mode is trace-only: it does not take
`--expect`, `--output-dir`, `--snapshot-*` or the throughput options (usage error, exit 2), it never shares
a directory with a normal run, and it prints no digests. The trace is a model artifact: it lists the bus
cycles the model produced, not a hardware measurement and not another emulator's output.

**A step is one `superfriendo_advance(1)` call. It is not an instruction.** One call may run a whole CPU
instruction (the CPU is instruction-atomic), one byte of a general DMA transfer (two bus records), one
byte of a block move, one idle cycle of WAI, or jump the clock to the next frame (STP); a call also ends
at a frame boundary. A step may therefore carry zero, one or many bus records. A halted (STP) guest
advances one clock per step, so the cap below refuses a long run of a halted guest quickly.

The runner keeps the NORMAL chunk and queue grid (`consumer/replay_grid.h`: 1364 clocks per chunk, 256
clocks of input lookahead, the next chunk starting from the actual clock) and loops `superfriendo_advance(1)`
inside each chunk. Inside a chunk the loop stops when the clock reaches the chunk target (the clock at the
start of the chunk plus 1364, or the clocks left to the recording end) OR when the frame count changes
(the normal run's single call returns early when it completes a frame, so its next chunk starts there).
Machine state is compared only at chunk ends. `trace-determinism` checks that the chunk ends of a trace
equal the rows of a normal run and the payload hash of `--snapshot-at`; it does not assume it.

### Format `superfriendo-trace-v0`

Plain text, LF line ends, TAB-separated columns, lowercase hex, no timestamps, paths or process ids; two
runs of the same input are byte-identical. The file is staged as `FILE.stage` and renamed after the last
line; a destination that already exists is `REFUSED: trace.destination`.

1. Line 1: `superfriendo-trace-v0`.
2. Line 2: identity, `key=value` fields separated by TAB, in this order: `content_sha256`,
   `recording_sha256`, `profile`, `chunk` (1364), `lookahead` (256), `cap`, `hash_every`.
3. Line 3, the column header: `step`, `clock`, `kind`, `ticks`, `events`, `frames`, `records`, `ovf`,
   `chunk`, `state_sha256`, `rec`.
4. One line per step, in step order, with these columns:

| Column | Meaning |
|--------|---------|
| `step` | ordinal of the `superfriendo_advance(1)` call, from 0, decimal |
| `clock` | master clock before the call, decimal |
| `kind` | `idle`, `cpu`, `dma` or `mixed` (rule below) |
| `ticks` | `superfriendo_progress.ticks` after the call, decimal (equals the next step's `clock`) |
| `events` | `superfriendo_progress.events_applied` after the call, decimal |
| `frames` | `superfriendo_progress.frames` after the call, decimal |
| `records` | bus records appended by the call (`r`), decimal; exact even when more than 32 |
| `ovf` | `0`, or `1` when `records` is above 32 (records were lost to the ring; only the last 32 are listed) |
| `chunk` | `-`, or at the step that ends a chunk the number of chunks completed (1-based, the `--snapshot-at` number; progress row index plus one) |
| `state_sha256` | `-`, or at a chunk end selected by `--trace-hash-every` the lowercase SHA-256 of the domain `superfriendo-state-v0` plus NUL followed by the snapshot payload bytes (offset 64, length 528408; not the header or trailer), so it equals the same hash of a `--snapshot-at` file at that chunk |
| `rec` | `-` when `records` is 0, else the retained records of the call oldest first, comma separated, each `t_start:w0:w1:cost:stall` with `t_start`, `cost`, `stall` in unpadded hex and `w0`, `w1` as 8 hex digits (`w0` = address24 bits 0-23, pin byte bits 24-31; `w1` = value, has_value, driven, latch source: layout of `superfriendo.h` `superfriendo_trace_record`) |

5. Last line: `end`, then TAB-separated `steps=N`, `chunks=C`, `ovf_steps=K`, `ticks=T`.

`kind` comes from two cumulative counters the machine already keeps, because a trace record carries no
initiator field: `r` is the call's record count and `d` the call's change of the DMA byte total. `idle`
when `r` is 0, `cpu` when `d` is 0 and `r` is above 0, `dma` when `d` is above 0 and `r` equals `2 d` (a
general DMA byte is one read and one write record), `mixed` when `d` is above 0 and `r` differs from
`2 d`. HDMA appends no bus record. No per-record attribution is claimed for `mixed`.

`--trace-cap N` (default 100000, at most 1000000) bounds the number of steps; a run with more steps is
`REFUSED: trace.cap` (exit 2) after the stage file is removed, so no trace file is left behind: the
trace is never silently truncated. `--trace-hash-every K` (default 1, at most 1000000) hashes the state
at every K-th chunk end (`chunk` a multiple of K) and nowhere else; the value is in the identity line, and
the hashed positions are listed by the column itself, never dropped silently. A run that cannot reach a
state hash for a scheduled chunk end is a failure, not a skip. A resumed trace is not supported:
`--trace` with `--resume` is `REFUSED: trace.resume`. Non-S0 recordings are `REFUSED: trace.profile`.
Per-instruction views, mid-instruction PPU/APU state, L0 traces and a trace of a faulted machine are not
provided.

### Comparing two traces: `superfriendo-trace-diff`

`superfriendo-trace-diff A.trace B.trace` reads two `superfriendo-trace-v0` files in lock step and prints the first place they differ.
`superfriendo-trace-diff --bytes A.xkqs B.xkqs` does the same for two snapshot files. It is a build-tree tool of the consumer
project (target `superfriendo-trace-diff`, next to `superfriendo-replay` in the consumer build directory); it is not installed and not part
of the package. It compares text and bytes; it does not explain a difference, and it adds no claim about hardware.

| Output (stdout) | Exit | Meaning |
|-----------------|------|---------|
| `SAME lines=N` | 0 | every step line (and the footer) is identical; N is the number of step lines |
| `DIVERGE step=S clock=C field=F a=X b=Y` | 1 | the first differing step S (the ordinal of the line, from 0) and the first differing field F; C is the `clock` column of trace A (of the trace that has the line, for `eof`) |
| `NOTE identity KEY differs` | (continues) | printed before the result, once per identity-line field that differs (`content_sha256`, `recording_sha256`, `profile`, `chunk`, `lookahead`, `cap`, `hash_every`); the comparison goes on |
| `REFUSED: ID` | 2 | malformed or unsupported input; the detail (file and line) is on stderr |

A step is one `superfriendo_advance(1)` call, so S names a call, not an instruction. Fields, in the order they are tried:
the columns `step`, `clock`, `kind`, `ticks`, `events`, `frames`, `records`, `ovf`, `chunk`, `state_sha256`, then the
`rec` column. `rec` is compared record by record and reported as `rec[I].SUB` (I is the 0-based record index) with
SUB one of `t_start`, `addr` (low 24 bits of `w0`), `pin` (high 8 bits of `w0`), `value`, `has_value`, `w1_other`
(bits 9 to 15 of `w1`), `driven`, `latch`, `cost`, `stall`, in that order; a different number of listed records is
`rec.count`. Two traces whose step lines are equal but whose footers differ give `footer.KEY` with KEY one of `steps`,
`chunks`, `ovf_steps`, `ticks`.

`field=eof` means one trace ends before the other. `step` is the index of the first line one trace lacks, and `a=` and
`b=` say what each file has there: `present` (a step line), `footer` (the footer line) or `eof` (nothing). A trace cut
after k step lines (no footer) gives `step=k a=present b=eof` against the full trace. Argument order only swaps `a=` and
`b=`.

A difference that does not cross a step end is invisible to the step columns. Example: an input event at clock T and one
at T+1 are applied at the same bus access, so the step lines are equal; with the chunk-end state hash switched on the
chunk-end line differs in `state_sha256` anyway, because the machine state holds the event time. A shifted event that
does cross a step end shows as a different `events` column at the step that ends at or after T. Both cases are asserted
in `checks/trace-diff.sh`.

Refusals: `trace.open` (a file cannot be opened), `trace.version` (line 1 of either file is not `superfriendo-trace-v0`, or the
file is empty), `trace.columns` (line 3 is not the v0 column header), `trace.syntax` (the identity line, a step line or
the footer is malformed: wrong column count, a non-decimal number, an unknown kind, a hex field that is not lowercase
hex of its fixed width, more than 32 records in a list, a line longer than 8192 bytes, a NUL byte, a last line without a
line feed, a line after the footer). A trace without a footer is not malformed; it is a cut trace (`eof`). Syntax is
checked line by line up to the first divergence: a malformed line after the first difference is not reached.

`--bytes` reads each file whole (at most 1048576 bytes, else `REFUSED: bytes.size`; unreadable is `bytes.open`) and
prints `SAME bytes=N`, `DIVERGE field=length a=N b=M` (unequal sizes, checked first) or
`DIVERGE offset=O section=NAME field=byte+K a=XX b=YY` for the first differing file offset O (decimal). NAME comes from
the checked-in section table `consumer/state_layout.h`: `header` (file bytes 0 to 63), the 42 payload sections at file
offset 64 plus their payload offset, `trailer` (the last 4 bytes of a 528476-byte snapshot), or `unmapped` beyond that;
K is the byte offset inside the section. The tool refuses with `bytes.layout` when the table is not contiguous from 0
or does not sum to 528408 (checked at every `--bytes` run); the check script anchors three hand-counted offsets against
the table. Field-level names inside a section are not provided.

## Ownership and failures

The installed C header is the caller contract for machine ownership. Content passed to
`superfriendo_load` is copied into machine-owned storage on success, so the caller may release or
change its source bytes; a refused or allocation-failed load leaves the current machine
session intact. Callers retain ownership of progress, descriptor and stream buffers supplied
to read/advance operations. A size query uses a null buffer with zero capacity; a null buffer
with positive capacity is invalid, and an undersized copy reports the required byte count
without changing the descriptor or caller buffer. A successful copy writes only the reported
bytes. Destroy releases the machine and its copied content through the allocator supplied at
creation.

The moved-package consumer runs these rules against the installed header for S0, including
report/progress/video/audio boundaries, zero-sample null audio, pre-load lifecycle status,
allocation failures and refused reloads compared with a fresh peer. S0 audio remains a
counted silence model by default; `--allow-nonsilent-audio` is an opt-in observation
relaxation for the named diagnostic guest above, not a waveform-fidelity contract.

The runner exclusively creates the requested output directory with restrictive
permissions. It refuses an existing directory or symlink destination and leaves
caller-owned files unchanged. Two processes targeting the same path cannot both
own it: one creates the directory and the other receives the refusal.

Output is written to private staging files and renamed into place before the
completion manifest. Semantic failure, write/flush/close failure, size or offset
overflow, and interruption do not publish `run.manifest` or success digests. A
failed advance that carries a core fault additionally writes `fault.tsv` and
`fault-trace.tsv` and keeps its output directory. The runner cleans only files in
the directory it created; if cleanup itself fails it reports that failure and may
leave a private staging file, still without a completion marker.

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
consumer against only the moved `superfriendo` CMake package. The installed `superfriendo-run`
and consumer replay the same original S0 content and recording. The check compares
semantic assertions, the three progress/video/audio replay digests, and SHA-256
hashes of the raw progress, video, audio and stream files. Their completion
records keep the package-bound and source-consumer-unbound formats distinct;
the package-bound record is validated against the installed manifest and exact
workload bytes. Missing-runner, source-path substitution, copied-prefix,
tampered-manifest and corrupt-payload controls must be rejected before they can
produce successful run evidence. The current S0 output is the DSP model's stream
(all zero for the silent diagnostic and scenario guests, which send no APU traffic; nonzero for the
original non-silent tone guest) and model-not-qualified evidence.

## WASI second-target determinism check

Native development keeps the ordinary CMake build. The optional second target
uses the project-local pinned SDK at `.tools/wasi-sdk-27.0` and the installed
Wasmtime runtime; it does not require Docker. Configure the CMake target with:

```sh
cmake -S . -B build/wasm-s0 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/wasm32-wasip1.cmake \
  -DSUPERFRIENDO_WASI_SDK="$PWD/.tools/wasi-sdk-27.0"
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
