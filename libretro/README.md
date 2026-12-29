# Optional Libretro module

`superfriendo_libretro.dylib` is a local macOS arm64 consumer of the installed `superfriendo`
CMake package. The same sources also build a Linux x86_64 module; the release contract for both
host pairs is `docs/release.md`. The module is excluded from the default build and package. The module
imports `superfriendo::superfriendo` from an explicit relocated `SUPERFRIENDO_PREFIX`, uses the public
facade, and exports the pinned 25 Libretro entry points. It has no RetroArch,
`libretro-common`, or other runtime-library dependency.

The Libretro system metadata reports `corename = "Superfriendo"` (matching the module's
self-reported library name) and the tracked `display_version = "@VERSION@"` sentinel, which
`scripts/release.sh` replaces in the staged copies; see `docs/release.md`.

## Build from the relocated package

Run from the repository root on macOS arm64 with CMake and Apple Clang:

```sh
TASK_DIR=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-libretro-consumer.XXXXXX")
cmake -S . -B "$TASK_DIR/root-build" -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build "$TASK_DIR/root-build" --target superfriendo-run
cmake --install "$TASK_DIR/root-build" --prefix "$TASK_DIR/original-prefix"
mv "$TASK_DIR/original-prefix" "$TASK_DIR/moved-prefix"
cmake -S libretro -B "$TASK_DIR/module-build" \
  -DSUPERFRIENDO_PREFIX="$TASK_DIR/moved-prefix" -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build "$TASK_DIR/module-build" --target superfriendo_libretro
shasum -a 256 "$TASK_DIR/module-build/superfriendo_libretro.dylib" \
  "$TASK_DIR/moved-prefix/share/superfriendo/package.sha256"
```

`SUPERFRIENDO_PREFIX` must name the moved install on every host, and an absent prefix is
refused. On macOS the CMake project requires `CMAKE_OSX_ARCHITECTURES=arm64`; Linux x86_64 is
also supported (see the preview build below and `docs/release.md`). `checks/libretro-link.sh`
repeats the package build/install/move, records the import paths and link command, checks the
host architecture (arm64 via `lipo`, ELF64/x86-64 via `readelf`), the exact exports and the
system dependencies, and starts the relocated runner. `checks/libretro-contract.sh` also prints an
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

## Linux x86_64 preview build

The same sources also build a Linux x86_64 module. macOS arm64 remains the
qualified host; the Linux module is smoke-qualified only and is not a hardware,
compatibility or accuracy claim.

On a non-Apple host the CMake project sets the module suffix to `.so`, defines
`_GNU_SOURCE` so strict `-std=c17` exposes `O_NOFOLLOW`, `lstat`, `fchmod` and
`realpath`, and exports the same pinned 25-symbol list through a GNU ld version
script (the Mach-O `_retro_*` spelling is stripped to the ELF spelling).

```sh
TASK_DIR=$(mktemp -d "${TMPDIR:-/tmp}/superfriendo-libretro-linux.XXXXXX")
cmake -S . -B "$TASK_DIR/root-build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$TASK_DIR/root-build" --target superfriendo-run
cmake --install "$TASK_DIR/root-build" --prefix "$TASK_DIR/original-prefix"
mv "$TASK_DIR/original-prefix" "$TASK_DIR/moved-prefix"
cmake -S libretro -B "$TASK_DIR/module-build" -DSUPERFRIENDO_PREFIX="$TASK_DIR/moved-prefix"
cmake --build "$TASK_DIR/module-build" --target superfriendo_libretro
file "$TASK_DIR/module-build/superfriendo_libretro.so"
```

The owner-authorized preview artifacts are built this way in a `linux/amd64`
container; see `docs/decisions/public-previews-2026-12-10.md` for the release
cadence and claim boundary.

## Checked adapter behavior

The exercised machine profile is `s0-ntsc-lorom`, loaded from the original,
source-built `s0-diag-pass` fixture. The frontend's first controller
(Libretro port index 0, Port 1) maps its joypad buttons to superfriendo input port 0.
Input is sampled once per `retro_run` and submitted at the machine's current
progress clock. The adapter requests 357,368 model clocks per call and uses
the returned progress and output descriptors. The first completed video
interval is 98,801 clocks; the mock observes 98,810 progress ticks because the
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

The optional `SUPERFRIENDO_LIBRETRO_FRAME_EXPORT_RGB565` environment variable names an
absolute path outside any git work tree; unset, the adapter is unchanged. When
set, the adapter writes the 7th published real frame (`video.f6`, zero-based
index 6, `snes_frame_id 7`) once, in `retro_run`'s real-frame branch before the
frontend `video()` call, as a 32-byte header followed by 256 by 224
little-endian RGB565 pixels: 512 bytes per row and exactly 114,688 payload
bytes. The writer is allocation-free: it creates `<path>.tmp.<pid>` with
`O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW` at mode 0600, writes rows from a stack
buffer, `fsync`s and atomically renames. A non-absolute path, a missing parent,
a symlink target or any path inside a git work tree is refused before any
create, truncate or unlink. A refused or failed write logs one fixed
`superfriendo:error code=frame-export` token, removes the temporary file and leaves
video and audio delivery intact. With the variable unset, XRGB8888 negotiation,
`video()` arguments, the dupe path, the log stream, allocation ordinals and the
25-symbol export set are byte-identical to the module without the feature.

The module requires XRGB8888 negotiation. It supports one joypad on the first
controller only. It does not implement special multi-game loading, cheats, other
cartridge hardware, PAL, or additional profiles. Special loads are refused;
cheat calls are inert. Save states are implemented for the ROM-only LoROM
profile only, as described below; the battery profile is refused. Frontend
lifecycle calls are serialized on one thread. Same-thread callback reentry into
a state-changing operation is ignored while the outer operation is active.

## Checked experimental save-state behavior (ROM-only LoROM)

For a loaded `s0-ntsc-lorom` machine the adapter delegates
`retro_serialize_size`, `retro_serialize` and `retro_unserialize` to the
facade's `superfriendo_snapshot` / `superfriendo_restore` pair. It adds no format of its own: the
bytes are the experimental `superfriendo-save-v1` snapshot, 528,476 bytes total (a
64-byte header, a 528,408-byte payload and a 4-byte CRC-32C trailer). The size
query returns 528,476 for a loaded ROM-only LoROM machine and 0 before load,
after unload and for a battery-profile machine. Serialization writes exactly
528,476 bytes into a buffer of at least that size and leaves any tail untouched;
a short buffer, a different content, a short, long or corrupted snapshot, and a
refusal from the facade all return false and leave the machine untouched.

The snapshot header carries version byte 2. A state saved by an earlier build,
including every released preview up to `v0.1.0-preview.12`, carries version 1
and is refused (`snapshot.version`): `retro_unserialize` returns false and the
running session is unchanged. There is no conversion.

A snapshot is taken and restored only at an advance boundary. `retro_run`
advances the machine once per call, so a frontend call between runs is a
boundary; a reentrant call is refused by the adapter's operation guard. The
snapshot path allocates nothing and calls no allocator hook. A successful
restore also discards undelivered pre-restore audio samples, so the frontend
never receives audio from the state being replaced. The exact-module case takes
a snapshot after three frames, records four following runs' XRGB-frame and
accepted-audio FNV-1a digests, restores the snapshot and requires the same four
runs to reproduce those digests exactly.

The battery profile (`s0-ntsc-lorom-sram`) is refused a snapshot because a
snapshot would omit cartridge RAM: `superfriendo_snapshot` returns unsupported before any
size query and `superfriendo_restore` refuses with `snapshot.sram-unsupported`. The raw
`RETRO_MEMORY_SAVE_RAM` span remains the battery persistence route. HiROM
(`snapshot.profile`) and a faulted machine (`snapshot.fault`) are delegated
facade refusals recorded `not_tested` at the adapter, because the adapter loads
neither; the facade evidence is the core case `cart.snapshot-gate` and the
`s0-replay-cases` snapshot rows. The CRC-32C detects accidental damage only and
is not an identity or integrity guarantee.

The module pin `TESTED_MODULE_SHA256` in `checks/phase21_owner_smoke.py`
describes the last released candidate. This save-state source change makes that
pin stale; the re-pin is deferred to the Phase 68 module re-pin and the pin is not
edited by this change.

## Checked experimental SRAM behavior

The module selects the experimental `s0-ntsc-lorom-sram` profile for an
accepted LoROM cartridge header that declares cartridge type `0x02`. The
original generated battery diagnostic used here declares a 2 KiB RAM span.
For that loaded session, `RETRO_MEMORY_SAVE_RAM` returns the raw writable SRAM
bytes and their exact extent. The address and extent remain stable across
`retro_reset`, which restarts machine execution and restores the complete SRAM
span. `retro_unload_game` and deinitialization make the memory ID unavailable
again; a later battery session starts with its own blank span. ROM-only content
and unsupported memory IDs return null/zero.

The frontend owns save-file reads, writes, and size policy. The mock contract
uses an exact-length restore rule and rejects short, long, and framed inputs
without changing the exposed span; this describes that test host only. The
Libretro region is raw SRAM. The facade's framed `superfriendo-sram-v1`
`superfriendo_sram_import` and `superfriendo_sram_export` calls remain a separate API and are not
used as the Libretro save-file representation.

Run the focused package and exact-module contract with:

```sh
/bin/bash checks/libretro-contract.sh --case sram
```

The check uses the relocated installed package and original, generated SRAM
pass/fail fixtures. It covers a 2 KiB raw span, capture and restore before the
guest's first access, guest-written bytes, reset retention, later-session
isolation, the original fail twin, host length controls, installed-facade
borrow semantics, and reset allocation refusals. The battery profile is
experimental and is not a confirmed hardware profile.

## Evidence and limits

The contract check loads the exact product module and separately compares:

- the guest-authored `0x600d` diagnostic result and input assertion;
- machine progress and the initial partial field interval;
- raw 15-bit pixels and converted XRGB8888 callback pixels;
- input delivery and guest response;
- audio descriptor values, offered frames and accepted callback frames;
- SRAM capture/restore, reset, session isolation, the guest fail twin, host
  length controls, installed borrow semantics and allocation failure recovery.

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
