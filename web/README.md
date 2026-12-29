# SNES web module (experimental, owner-local)

This directory puts the Superfriendo core behind libfuturo's `lf_*` interface and builds it as
`libfuturo-snes.mjs` and `libfuturo-snes.wasm`, to be tried on the owner's own machine with libfuturo's `fp run`.

It is not distributed. It is registered only in an unreleased local build of a player.
No compatibility, accuracy, timing or audio-fidelity claim is made for it.

## Build and run

Needed: git, Docker (the emsdk image that `build.sh` pins by digest), Node, and a clean libfuturo checkout at
commit `c4bf4345b3b0099f2d3da23cff1f46b856c0ac28`. The check also needs clang and the pinned cc65
(`scripts/cc65-toolchain.sh --install`).

From the repository root:

```sh
git clone --no-hardlinks <libfuturo> build/web-libfuturo
git -C build/web-libfuturo checkout --detach c4bf4345b3b0099f2d3da23cff1f46b856c0ac28
export LIBFUTURO_SOURCE="$PWD/build/web-libfuturo"

web/build.sh
node "$LIBFUTURO_SOURCE/scripts/fp" run --module build/web-snes/libfuturo-snes.mjs --content <file.sfc> --audio-rate 48000
```

`build.sh` refuses a checkout that is not clean and at that commit, and uncommitted files under `c/` or
`include/`. It compiles libfuturo's header and browser bridge where they are and writes nothing there.

`--out DIR` names another output directory. It may not be inside the libfuturo checkout, and if it has files it must
be one an earlier build marked (`.superfriendo-web-build`). A build first removes the six files it writes from there.

| Command | What it does |
| --- | --- |
| `web/check.sh` | Builds the module, tests the adapter, and compares the module with a native run of the core and with the files in `web/baseline/`. |
| `web/check.sh native` | The adapter contract test only. No Docker. |
| `web/check.sh --update` | The full check, rewriting `web/baseline/`. Any core change that alters output needs this. |

They are not part of the required checks and no CI job runs them.

## Identifiers

| Item | Value |
| --- | --- |
| Profile | `superfriendo-snes-ntsc-v1` |
| Configuration | `superfriendo-snes-default` |
| Core | `superfriendo` (API revision 1, behaviour revision 1) |
| Battery save identity | `superfriendo-snes-sram-v1` |
| Build id | `web-superfriendo-` and the first 12 characters of the commit, with `-dirty` when `c/`, `include/` or `web/` has uncommitted files |

## Video, audio and frame rate

- Video is 256x224 RGB24, pixel aspect 8/7. The core's pixels are 15-bit (`r | g << 5 | b << 10`); each 5-bit
  component `v` becomes `(v << 3) | (v >> 2)`.
- Audio is 48000 Hz stereo, made from the core's 32000 Hz output by integer linear interpolation. libfuturo's
  bridge mixes it to mono, `(left + right) / 2`, before the host receives it. A save state keeps the resampler's
  position and previous samples.
- One advance is one frame, at 236250000/3931048 frames per second.
- One advance returns at most 3072 samples, counting left and right separately (1536 stereo frames); an audio buffer
  with less room is refused.

## Input

One standard pad on port 0. Bits 0 to 11 are `B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R`. A higher bit is
refused.

## Content, battery saves and save states

- Content is an NTSC LoROM image of at most 4194816 bytes: 4 MiB, plus a 512-byte copier header if there is one.
- A battery save is the raw cartridge RAM, 2048 to 32768 bytes. It is imported only before the first frame, and
  only at the exact length.
- A save state is 528508 bytes and exists only for cartridges without battery SRAM.
- A restore is refused, and changes nothing, for a state the adapter could not run, such as one with input queued for
  the future. A state's checksum can be forged, so the adapter restores into a second, private machine first, runs
  one frame there, and refuses a clock, frame count or applied-input count above 2^61. That is all it checks: a forged
  state can still fail after that frame. Content with save states is therefore held twice in memory.

## Status mapping

| Case | Adapter status | `fp run` exit |
| --- | --- | --- |
| Refused content | `LF_UNSUPPORTED`, or `LF_LIMIT_EXCEEDED` over the size limit | 3 |
| Refused battery save | `LF_INVALID_ARGUMENT` or `LF_UNSUPPORTED` | 3 |
| Core fault | `LF_OK` with stop reason `LF_STOP_CORE_HALTED` | 4 |
| Failed advance, such as a refused input bit | an error status | 4 |

After a core fault the adapter stays halted. Save states are then `LF_UNSUPPORTED`, the battery RAM can still be
copied, and no save is imported. libfuturo's in-process host drops the module on a halt, so it does not copy the
RAM after one.

## Known gaps

- NTSC LoROM only: no PAL.
- There is no HiROM.
- There are no coprocessors.
- Cartridge RAM without a battery is refused.
- There are no save states with battery SRAM.
- There is one controller.
- Some games show a black screen.
- Old states and saves may not load: a save state or battery save from an earlier build of this module may not load.

## Pin and notices

libfuturo is pinned at `c4bf4345b3b0099f2d3da23cff1f46b856c0ac28` (`PIN` in `build.sh`).

The build puts four files beside the module: `LICENSE` and `NOTICE` of this repository, `LICENSE-libfuturo`, and
`NOTICE-palette.md`. The last is needed because libfuturo's bridge includes its palette table;
`web/NOTICE-palette.md` is a verbatim copy of the notice at the pinned commit.
