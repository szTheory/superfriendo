# PPM and WAV stream export

`superfriendo-stream-export` is a small, dependency-free C17 helper built with the
consumer tools. It is not installed or part of the package inventory. It reads
the headless runner's `streams.tsv`, `video.raw` and `audio.s16le` files and
writes one selected frame or the complete audio stream to a caller-named file.

Build it with the consumer project, then run:

```sh
build/check/work/consumer-build/superfriendo-stream-export ppm build/my-run 0 frame-0.ppm
build/check/work/consumer-build/superfriendo-stream-export wav build/my-run audio.wav
build/check/work/consumer-build/superfriendo-stream-export stats build/my-run
```

The PPM command requires a frame index. It checks the exact runner TSV header,
all video descriptors, contiguous indices and offsets, descriptor-derived byte
counts, and the complete raw file length before creating the output. Format 1
is the public facade's little-endian 15-bit pixel format. The current S0 model
stores red in bits 4:0, green in bits 9:5 and blue in bits 14:10; the exporter
scales each five-bit component to eight bits and writes P6 RGB bytes. Row
padding described by `stride` is skipped. Frames larger than 64 MiB are
refused to bound memory use.

The WAV command validates audio descriptor indices and offsets, format 1
(signed 16-bit little-endian interleaved stereo), a stable nonzero sample rate,
the sample-derived byte count and the classic RIFF 32-bit size limit before it
creates the output. It writes a 44-byte PCM RIFF/WAVE header and copies the raw
sample bytes unchanged. Both commands refuse an existing output path; malformed
headers and unsupported descriptors fail before any output file is created.

`superfriendo-stream-export stats RUN_DIR` reads the same `streams.tsv` and
`audio.s16le` with the same header, format, rate, contiguity and audio
file-length validation as `ppm`/`wav` (with no video file required), then prints
only the `AUDIO-STATS` line. That line is byte-identical to the runner's line
for the same directory, so the two printers share one formatter. It writes no
output file and prints no `written` line.

## Provenance and maintenance

The program is original, single-file C designed to be copy-pasted into another
consumer when useful. It contains no copied third-party source code and adds no
dependency. The input layout comes from `include/superfriendo/superfriendo.h` and
[`docs/runner.md`](runner.md). P6's binary RGB sample layout follows the
[Netpbm PPM specification](https://netpbm.sourceforge.net/doc/ppm.html); the
PCM RIFF/WAVE chunk layout follows [Microsoft's RIFF documentation](https://learn.microsoft.com/en-us/windows/win32/xaudio2/resource-interchange-file-format--riff-).
The synthetic vectors in `checks/stream-export.sh` are original test data.

The Superfriendo maintainers own the implementation and format checks. This is
a file conversion helper only: it does not present a window, play audio,
resample, apply a color profile or establish hardware accuracy. The S0 sample
conversion is rendered L0 diagnostic output, not playability or compatibility
evidence.
