# libfuturo scratch adapter proof - result (LFU-01, LFU-02)

**Label: NON-QUALIFYING.** Scratch evidence for one Superfriendo profile and one content, produced by
`scripts/libfuturo-adapter-proof.sh`. It is not a qualified route, not a libfuturo profile proposal, and not a claim about
hardware accuracy, compatibility, sound production or release readiness. Profile: `s0-ntsc-lorom`
(`hardware_accuracy=model-not-qualified`, `audio=silent-count-model`, `ipl=not-executed`, `profile_scoped_claims=none`).
Evidence rung: local scratch comparison against the installed headless runner on one workload (no hardware, no second target).

## Provenance and rights

The files under `docs/libfuturo-proof/adapter/` are newly authored for this repository. They use only the public
`include/libfuturo/libfuturo.h` types and the public `include/xkq/xkq.h`; no libfuturo function, hunk or diff is copied or
committed. libfuturo (Apache-2.0) was read for its public contract only; this repository had no license selected when this proof was
run and none was imported (the owner chose Apache-2.0 on its merits on 2026-12-03, `docs/decisions/G10-licence.md`). The driver builds libfuturo's own dispatcher source from the scratch clone unmodified (its public entry points renamed with
`-D`), and edits no libfuturo file (`libfuturo_files_edited=0`, checked with `git status` of the clone).

## What was run

`/bin/bash scripts/libfuturo-adapter-proof.sh` (exit 0). Steps: fingerprint the owner checkout; `git clone --local` into a temp
dir; build a fresh Release xkq package from this checkout and copy it to a second prefix; regenerate the original content with
`scripts/gen-s0.sh` and write the recording and expectation (identities verified against the Phase 4 handoff); run the installed
`xkq-run` as reference; build the adapter proof; run the same workload through `lf_*`; run the controls. Machine-readable output:
`build/libfuturo-proof/results.txt` (ignored directory); the run on 2026-12-01 is summarised here.

Network: none was used. libfuturo's own `cmake/NesturbatorProbe.cmake` FetchContent-clones nesturbator from the network at a
pinned commit during libfuturo's normal configure; this proof does not run libfuturo's CMake and so does not exercise that path
(`network_fetches=0`). It built only the dispatcher source with `LF_WEB_BUILD=1` (excludes the fetched Nesturbator branches).

## Identities

| Item | Value |
|---|---|
| Superfriendo commit at run | `b5f21532121ef822f1904f5e4882cbeefe6c7c4d`, worktree dirty (uncommitted Phase 5 files) |
| libfuturo HEAD (owner and scratch clone) | `4177a43e67312e2db88ab21cba13aa7350063105` |
| Owner checkout before / after | HEAD identical; `git status --porcelain` sha256 `300cf47c...693dbfa` before and after (`owner_checkout_unchanged=yes`). The owner checkout has 229 uncommitted entries that are not in the clone. |
| Package manifest sha256 (fresh Release build, this run) | `008d00559bbd0cbe67e6e6f0f757dd1668ab946855e530db8565aba345e4f845` (not the retained Phase 4 candidate `3573d80f...`) |
| Header / library / runner sha256 | `d4870dce...51732` (equal to the handoff header) / `439b3e64...ca1e4` / `89da42c0...cd766` |
| Content | fixture `s0-diag-pass`, `a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a` |
| Recording / expectation | `5f5194a3...e8d988` / `d5ad0b16...5c14c`; seed `0123456789abcdef`; port 0 `0a52` at clock 47352; end 100000 |
| Toolchain | cmake 4.4.3, Apple clang 21.0.0 (clang-2100.1.1.101), Darwin arm64 |
| Adapter sources sha256 (concatenated) | `0a16aaf234af7d1414faf5a4bc7d8f66f4a9c3ebb590abe760816463c6a476a2` |

The fresh package reproduces the handoff's three runner replay digests (`ca144a13...`, `53d6b099...`, `6bbfbc0a...`), so the reference
is behaviourally the same workload outcome, although the package hashes differ from the retained candidate.

## LFU-01 comparison, per stream

Everything below crosses only the public `lf_*` API (create, load, set_input, advance, destroy). There is no side channel into the
adapter or the machine, and no mislabelled format. Profile `xkq-s0-ntsc-lorom-v0` was served by a scratch adapter.

| Stream | What crosses `lf_*` | Compared with | Outcome |
|---|---|---|---|
| Raw audio | S16 native interleaved stereo, 32000/1, `audio_produced_samples` scalar values per call (0 allowed) | `audio.s16le` sha256 `1d6abd4f...4825634f3`, 596 bytes, 149 sample frames, 74 calls | **byte-identical** |
| Raw video | `LF_VIDEO_RGB24` 256x224 on the completing advance only. Each 15-bit pixel is mapped by 5-to-8-bit replication; the host inverts with `>>3` | `video.raw` sha256 `236a0bee...bf5` (114688 bytes, 1 frame) | **byte-identical after the documented lossless inverse mapping**; the RGB24 bytes themselves (`1f1ee9ff...`) are not the runner's bytes |
| Progress | `cumulative_units` (master clock), `actual_units` (consumed clocks), `video_valid` (frame count), `audio_produced_samples` | `progress.tsv` columns index, master_clock, frames, audio_samples_total, time_consumed, all 74 rows | those 5 columns **identical**; `events_applied`, `latch_xor`, `scratch_lo`, `scratch_hi` **cannot be carried** |
| Audio replay digest `6bbfbc0a...` | recomputed from per-call counts, `actual_units` and bytes plus the profile constants rate/channels/format | runner `replay_digest.audio` | equal, **as a reconstruction that assumes the three profile constants**, not an observed descriptor |
| Video replay digest `53d6b099...` | not reproducible: it covers the per-frame interval and descriptor fields that `lf_run_result` does not carry | - | **negative result**, see GAP-LIST (observation) |
| Progress replay digest `ca144a13...` | not reproducible: it covers `events_applied`, `latch_xor`, `scratch_*` | - | **negative result**, see GAP-LIST (observation) |
| Guest report (verdict `600d`, assertions) | not observable through `lf_*` | - | not compared; the only guest-behaviour evidence is video and audio equality |
| `streams.tsv`, `run.manifest` | not produced by the lf host | - | not compared |

Input timing: libfuturo samples one mask at advance start. The host forwards `0a52` before the advance that starts at 46552 (the
unit containing 47352); the adapter timestamps it with that unit's start clock. Video and audio still match the reference, so for
this workload the profile rule did not change the compared output. It does not show equivalence for other timings (Not tested).

## LFU-02 controls (all from `xkq_adapter_proof controls`, exit 0, 25 PASS, 0 FAIL)

- unsupported profile id refused at `lf_create` and `lf_get_profile` (`LF_INVALID_ARGUMENT`, no handle); unsupported configuration
  at `lf_get_profile`/`lf_load` (`LF_UNSUPPORTED`); snapshot and media capability refused (`LF_UNSUPPORTED`).
- unsupported content (100 zero bytes) refused with `LF_UNSUPPORTED` (the xkq refusal); advance before load and after a refused load
  on an unloaded instance stays `LF_INVALID_ARGUMENT`.
- failed load preserves the receiver: an instance that took two refused loads between two 20-call runs produced the same ticks, audio
  and video hash as an uninterrupted twin (54810 clocks).
- preflight rejections (work limit, video stride, video capacity, audio capacity) return the documented status and do not advance.
- allocation-failure injection through `lf_create_options` at every observed ordinal: 5 ordinals (dispatcher wrapper, adapter state,
  video scratch, xkq machine block, xkq content copy); each ordinal failure returned `LF_RESOURCE_EXHAUSTED`, left no live allocation,
  and a failed first load left the instance unloaded; a failed reload (allocation fault on a loaded session) preserved the session
  (same hash as the twin) and leaked nothing.
- wrong expected digest control (a harness self-check that the comparison can fail, not oracle-sensitivity evidence; the no-input and other-seed controls are the sensitivity evidence): comparing the reference video hash with an all-zero value returned exit 1 (must differ) - PASS.
- input sensitivity control: the same run with state `0000` produced a different video hash than the reference - PASS. A different seed
  also changed the video bytes.

## Not tested

Any second profile, region, content, or ROM; hi-res or interlaced geometry; mid-unit or other input timestamps; multiple input events;
the guest report through `lf_*`; snapshot and media operations (refused); libfuturo's own CMake, its required check, its tests,
sanitizer builds or relocated installs; Linux, Windows, WASM, browser; allocator misalignment; concurrent use; ABI or API stability;
performance; any hardware accuracy or game compatibility. A libfuturo-owned profile, a sibling-repo commit and a qualified route are
LFU-04 owner decisions (G6 sibling-repo authority, G7 public/private) and are **blocking-human**; none was made or implied.
