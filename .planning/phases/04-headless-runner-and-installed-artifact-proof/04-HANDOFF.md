# Phase 4 installed-consumer handoff

**Purpose:** give Phase 5 a reproducible C consumer boundary to compare against
a scratch libfuturo adapter. This records the tested bounded software model;
it does not implement an adapter, extend another project's API or establish a
qualified route.

## Exact native installed artifact

The retained native candidate package is bound to source commit
`5278d4bd54dc6c2a3c55052152196b1a9ba59c5a`, source tree
`7ea63574cb2de5894fa2bbd39b948d267e48b68028c69fa1b61bf6cf3eb3b330`, clean
worktree, build ID `7ea63574cb2de589`, AppleClang 21.0.0.21000101, CMake 4.4.3
and `Darwin-arm64`. This is the candidate that passed the local required lane
and throughput windows (04-RUNTIME.md). The package manifest is
`xkq-package-manifest-v1`, SHA-256
`3573d80fac7021b0eb3235ce4bd55ca0754f7df11eea7ef9e830f436d310b9a4`. Its
payload entries are SHA-256 followed by a tab and package-relative path (read
from the retained manifest, not re-derived by hand):

| Package path | SHA-256 |
|---|---|
| `bin/xkq-run` | `059dcf4d543a678eeb2918410a27d2a1de7b909553c2b3f3d2e7ba75ae6e2d8a` |
| `bin/sha256.vectors` | `bdd5a1db57b55536bdd88ccf1986d5896204f2a00303c47fb09c5e020251f9fb` |
| `include/xkq/xkq.h` | `d4870dce854d8577eddb746c7e32f8a44a00cf9e92c2d588c0ff9093a7d51732` |
| `lib/libxkq.a` | `feaa3ba29a3968641fee8bcfe02134c4646c86a83c54c36efadb8050193990cc` |
| `lib/cmake/xkq/xkqConfig.cmake` | `2933a9ff663855a56e4b58e399944c14e1ce9cce99ca725cdf5f444073094e37` |
| `lib/cmake/xkq/xkqConfig-noconfig.cmake` | `24e9943c0c57da25e4a40ffa0ae6abb07ed4c0d4ce91b36547d4448f2b6b37ea` |
| `share/xkq/docs/decisions/G4-first-profile.md` | `c73f14ed9a51588367bf658f9a2e4b3c03b9a8333903910fb1320c86ddaf554d` |
| `share/xkq/profiles/s0-ntsc-lorom.profile` | `5271a745e58230037dfea980dfc0ea0dbaa31bebacc0d5b8d48aee969f359522` |
| `share/xkq/source-identity.tsv` | `12df656cb10bd819a7b893c8161e06cd8ab1a0dbae5aae73b923aa80ce379da8` |

Re-seal note (2026-12-02): these values replace the earlier `e9b4380` seal. They
were read from the retained moved package at
`build/phase4-runtime/package-manifest/install-moved/share/xkq/package.sha256`
and cross-checked against that package's `xkq-run-manifest-v1`
(`baseline-run/run.manifest`) and the throughput logs. The hosted-passing commit
`b614af9b71dd` (run 46794378889) changed only `.github/workflows/required.yml`,
`checks/ci-workflow.sh` and docs relative to `5278d4bd54dc`; no source, header,
library, runner or profile input changed, but the package was not rebuilt at
that commit, so the package identity stays bound to `5278d4bd54dc`.

The complete manifest is at
`build/phase4-runtime/package-manifest/install-moved/share/xkq/package.sha256`.
The package is a local evidence artifact, not a release. The public C header is
explicitly experimental: there is no ABI/API stability promise or versioned
save/state format.

## Workload and observed behavior

- Profile: `s0-ntsc-lorom`; profile SHA-256
  `5271a745e58230037dfea980dfc0ea0dbaa31bebacc0d5b8d48aee969f359522`.
- Original generated diagnostic content: fixture ID `s0-diag-pass`, SHA-256
  `a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a`.
- Recording SHA-256
  `5f5194a32ceb1b723592f69a8415a0671faeffa9950e9c4005a32de005e8d988`; seed
  `0123456789abcdef`, sourced from the recording; input order is one port-0
  state `0a52` event at master clock 47352; requested end is master clock
  100000. The machine advanced to 100004 at an instruction boundary.
- Expectation SHA-256
  `d5ad0b16cf228a4294b7f810bf355ce1a7cc52838893f68036a96e5ba205c14c`.
- All three throughput runs reported guest verdict `600d`, failure bits
  `0000`, and passed assertions for guest verdict, DMA completion, guest
  manual/automatic input, input events, frame count, video count and frame
  width/height. Each observed one frame, 149 counted audio samples and 74
  chunks. The test audio remains silent-count output, not a waveform.
- Progress, raw-video and raw-audio repeatability observation digests matched
  across samples: `ca144a13780d1cbb6012564684b641d4877a739735bc7d3710783867999b9bd1`,
  `53d6b099bf85d13db55314b7f762a1d2b0bb5c4ba83b303c3e2856cc907466b8`, and
  `6bbfbc0ab7d60c58c46159b42e79d7bae8440696b03d81358621dd6e22cd1ca7`.
  These are repeatability observations, not hardware-accuracy evidence.

## Consumer contract

Use the installed `xkq` CMake package and `xkq-run` as the reference boundary.
The API creates a machine with a named profile and caller allocator, copies
content into machine-owned memory on successful load, schedules logical input
by absolute master-clock time, advances by machine time and copies observations
into caller-owned buffers. Callers own supplied output buffers. A null buffer
with zero capacity queries required size; undersized reads return the required
size without changing the descriptor or caller buffer. A failed load preserves
the active session; destroy releases the machine and copied content through
the supplied allocator. Unsupported profile/content and invalid lifecycle
operations return explicit status/refusal values. See `include/xkq/xkq.h` and
`docs/runner.md` for the exact signatures and behavior.

The package-bound runner uses `xkq-run-manifest-v1`; the package manifest and
run manifest remain distinct. A successful output directory contains
`progress.tsv`, `video.raw`, `audio.s16le`, `streams.tsv` and `run.manifest`.
Progress rows preserve observation order and absolute master clock. Video is
packed little-endian 15-bit pixels, with width, height, stride, format, field,
region and consumed clocks in the descriptor. Audio bytes are signed 16-bit
little-endian interleaved stereo; descriptors include rate, channels, format,
sample frames and consumed clocks. The current S0 audio observer checks counts
and reports the actual model limitation; it does not demonstrate non-silent
machine audio. The completion manifest is published last and binds package,
source, profile, workload, raw-file sizes/hashes and the separately labelled
repeatability digests.

The moved consumer and sanitized build checks are in the Plan 04-02/04-03
artifacts and `04-VALIDATION.md`. The native package and required `runner-output`
evidence were exercised on the candidate. The separate 04-06 native/WASI replay
historically matched semantics, raw streams and digests, but its detailed
`evidence.tsv` was removed during canonical cleanup. Q4 of
`docs/decisions/phase4-owner-batch-2026-12-01.md` authorised a RUN-05 re-run,
which passed on 2026-12-01 (evidence retained at
`build/evidence/phase04-wasi-replay/run.2w6ORD/evidence/evidence.tsv`; see
04-RUNTIME.md "RUN-05 WASI replay re-run"). That re-run replaced the earlier
retention gap for RUN-05 only and granted no lane, throughput or hosted window.

## Requirement status and limitations

| Requirement | Evidence/status |
|---|---|
| PKG-02, PKG-03 | Complete: moved installed consumer, sanitizer checks and distinct package/source/profile/run identity contracts are documented in Plans 02–03. |
| RUN-04 | Complete, observer-only per the 2026-11-12 owner interpretation (`docs/decisions/phase4-audio-scope.md`): `checks/audio-observer.sh --selftest` (16 named cases) and `--scope-record-check` pass (re-confirmed 2026-12-01). S0 machine audio remains counted silence; machine waveform work stays Phase 7; no waveform or audio-quality claim. |
| RUN-05 | Complete, determinism control only: the Q4-authorised native/WASI replay re-run passed on 2026-12-01 with four equal digest pairs (04-RUNTIME.md "RUN-05 WASI replay re-run"). No browser claim. |
| PRF-10 | Complete: installed throughput samples on one identified workload (three on 2026-11-12, three on 2026-12-01 at candidate 5278d4bd54dc), outside the PR gate; required lane PASS 42/42 rows and 42 controls in 98.17 seconds in loaded mode against the unchanged 240-second ceiling (idle 150-second target not measured). Evidence: 04-RUNTIME.md "Consumed required-lane and throughput windows at 5278d4bd54dc". Harness wall time and emulated throughput remain separate. |
| FND-05, FND-06 | Complete: hosted run 46794378889 (commit `b614af9b71dd`, window 4) passed the canonical required lane (42/42, 61 s) and its retained artifact passes `--evidence-check` (run from a checkout of that commit); measured critical path in [`04-CI-REVIEW.md`](04-CI-REVIEW.md). The hosted run executed tree `b614af9b71dd`, not the locally qualified `5278d4bd54dc` tree. |

Keep `hardware_accuracy=model-not-qualified`,
`profile_scoped_claims=none`, `audio=silent-count-model`,
`apu-port-shortcut=open-bus` and `ipl=not-executed`. Do not infer hardware
compatibility, sound production, browser support, public release readiness,
ABI stability or firmware rights from these artifacts.

## Phase 5 comparator scope

Phase 5 may use the exact workload and C contract above as a **scratch,
non-qualifying comparator** for an adapter proof. It should classify observed
differences as profile rules or concrete contract gaps, and compare semantic
assertions and output bytes as available. It must not extend libfuturo's API,
edit the sibling repository, or promise a qualified route without the separate
owner gate. No adapter is implemented here.

For local contributor experience, retain C17 with CMake as the native default,
the reviewed SDK under `.tools/wasi-sdk-27.0` for the optional WASI path, and
Docker as optional provisioning only when a contributor or CI need justifies
it. The Linux container path cannot replace the macOS required lane. Any future
container convenience should pin an immutable image digest for the approved
SDK version and preserve the same CMake, workload and output checks.

> Note (2026-12-02): the S0 profile hash quoted in this record (`5271a745...`) is historical. The APU labels were revised by `docs/decisions/G4-profile-revision-apu-labels.md`; this record stays valid for what it was.
