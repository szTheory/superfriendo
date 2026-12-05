# Optional Libretro module

`xkq_libretro.dylib` is a local macOS arm64 consumer of the installed `xkq`
CMake package. It is excluded from the default build and package. The module
imports `xkq::xkq` from an explicit relocated `XKQ_PREFIX`, uses the public
facade, and exports the pinned 25 Libretro entry points. It has no RetroArch,
`libretro-common`, or other runtime-library dependency.

The Libretro system metadata reports the neutral library name `xkq` and version
`experimental local core`, matching the module's technical identity and the
exact-module mock contract.

## Build from the relocated package

Run from the repository root on macOS arm64 with CMake and Apple Clang:

```sh
TASK_DIR=$(mktemp -d "${TMPDIR:-/tmp}/xkq-libretro-consumer.XXXXXX")
cmake -S . -B "$TASK_DIR/root-build" -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build "$TASK_DIR/root-build" --target xkq-run
cmake --install "$TASK_DIR/root-build" --prefix "$TASK_DIR/original-prefix"
mv "$TASK_DIR/original-prefix" "$TASK_DIR/moved-prefix"
cmake -S libretro -B "$TASK_DIR/module-build" \
  -DXKQ_PREFIX="$TASK_DIR/moved-prefix" -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build "$TASK_DIR/module-build" --target xkq_libretro
shasum -a 256 "$TASK_DIR/module-build/xkq_libretro.dylib" \
  "$TASK_DIR/moved-prefix/share/xkq/package.sha256"
```

`XKQ_PREFIX` must name the moved install. The CMake project refuses non-macOS,
non-arm64 and absent-prefix configurations. `checks/libretro-link.sh` repeats
the package build/install/move, records the import paths and link command,
checks the module's arm64 architecture, exact exports and system dependencies,
and starts the relocated runner. `checks/libretro-contract.sh` also prints an
`ARTIFACT-IDENTITY` line with the exact module SHA-256, package-manifest
SHA-256, fixture identity and pinned header identity for that run. Keep that
line with any later comparison; rebuilding may produce a different module
hash. Remove only the task-owned directory when finished:

```sh
rm -rf "$TASK_DIR"
```

The vendored declarations come from `libretro-common` commit
`ae22debd425c33fe355ac2e51d9a140d7e8b3fa6`, SHA-256
`469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da`.
Only the upstream MIT-licensed declaration header is copied; the module does
not link that project or its implementation.

## Checked adapter behavior

The exercised machine profile is `s0-ntsc-lorom`, loaded from the original,
source-built `s0-diag-pass` fixture. The frontend's first controller
(Libretro port index 0, Port 1) maps its joypad buttons to xkq input port 0.
Input is sampled once per `retro_run` and submitted at the machine's current
progress clock. The adapter requests 357,368 model clocks per call and uses
the returned progress and output descriptors. The first completed video
interval is 98,801 clocks; the mock observes 98,816 progress ticks because the
core may finish an instruction after that boundary. The next full interval is
357,368 clocks. These are software-model observations for this profile.

The checked video descriptor is 256 by 224 pixels in 15-bit little-endian
format with a 512-byte source stride. The adapter expands each five-bit
channel to eight bits and delivers XRGB8888 with a 1,024-byte callback pitch.
The reported 4:3 aspect ratio is local display metadata only. The checked
audio format is interleaved signed 16-bit little-endian stereo at the core's
native 32 kHz rate; no sample-rate conversion is used.

Each audio advance is capped at 8,192 frames. The bounded FIFO reserves one
additional 8,192-frame backlog, for a total capacity of 16,384 frames. A
batch callback's accepted prefix retires once; the remaining frames stay at
the head of the queue. Zero-sample advances can flush pending data. If a new
chunk would exceed capacity, the adapter reports an audio queue fault before
mutating the queue or calling the frontend. The exact module's 17-run
zero-acceptance case offered 74,909 frames cumulatively, accepted 0, and
retained 8,666 frames within that capacity. Synthetic cases also exercise
signed endpoints, variable and zero-sized chunks, partial acceptance, ring
wrap, over-acceptance and full-capacity refusal.

The module requires XRGB8888 negotiation. It supports one joypad on the first
controller only. It does not implement special multi-game loading, memory
exposure, cheats, serialization, save states, SRAM, other cartridge hardware,
PAL, or additional profiles. Unsupported memory reads return null/zero;
serialization returns unavailable; special loads are refused; cheat calls
are inert. Frontend lifecycle calls are serialized on one thread. Same-thread
callback reentry into a state-changing operation is ignored while the outer
operation is active.

## Evidence and limits

The contract check loads the exact product module and separately compares:

- the guest-authored `0x600d` diagnostic result and input assertion;
- machine progress and the initial partial field interval;
- raw 15-bit pixels and converted XRGB8888 callback pixels;
- input delivery and guest response;
- audio descriptor values, offered frames and accepted callback frames.

The fixture is source-built from the original diagnostic specification. The
contract output records its SHA-256 and byte length, the installed package
manifest hash, pinned header identity and exact module hash. `--control`
requires the wrong-input guest failure, swapped-channel assertion, wrong
format refusal, unsupported-cartridge refusal and injected-allocation cleanup
to be individually attributable before it emits the aggregate control result.

These checks cover the moved installed consumer and mock frontend. They do not
cover host windowing, audio-device presentation, a real frontend, physical
hardware, compatibility with commercial games, hardware accuracy, release
readiness or rights to redistribute other content. Real RetroArch use remains
separately scoped to Phase 17.
