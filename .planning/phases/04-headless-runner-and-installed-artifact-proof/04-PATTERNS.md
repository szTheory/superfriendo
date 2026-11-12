# Phase 4: Headless Runner and Installed-Artifact Proof - Pattern Map

**Mapped:** 2026-11-12  
**Files/seams analyzed:** 9  
**Tracked analogs found:** 9 / 9 (direct or partial; the hosted workflow itself has no repository analog)

The file names below are responsibility seams inferred from Phase 04, not a commitment to add a parallel implementation. Keep `consumer/recording.c` as the sole recording parser and the existing facade/core as the sole machine path. Existing source references below were checked as git-tracked files.

## File Classification

| Phase 04 seam | Role | Data flow | Closest tracked analog | Match quality |
|---|---|---|---|---|
| Headless runner and raw progress/video/audio (`consumer/replay.c`) | controller / runner | file-I/O, request-response, streamed observations | `consumer/replay.c` | role-match; raw bytes are not exported to files today |
| Recording and expectation input (`consumer/recording.c`, `consumer/expect.c`) | utility / parser and observer | transform, request-response | same files | exact reuse; no second parser |
| Audio observer controls (`consumer/expect.c`, replay controls) | test / utility | transform, streaming | `checks/s0-replay.sh`, `consumer/expect.c` | partial; existing controls mutate facade results, not synthetic signal buffers |
| Installed package and SHA-256 manifest (`CMakeLists.txt`, `consumer/CMakeLists.txt`) | config / packaging | file-I/O, build | same CMake files; `scripts/lib/identity.sh` for artifact hashes | partial; runner and package manifest are not installed |
| Moved sanitized consumer (`checks/build-relocate.sh`, `consumer/tests/contract.c`) | integration test | request-response, file-I/O | same files | exact for moved library/header consumer; extend proof to installed runner/manifest |
| Artifact identity and consumer-needed identifiers (`scripts/lib/identity.sh`, `checks/identity-validate.sh`, `docs/identifiers.tsv`) | utility / config | transform, request-response | same files | partial; current identity binds selected artifacts but has no package manifest schema |
| Executable second-target replay (`checks/wasm-core-object.sh`) | integration test | build/transform, request-response | same check | partial; compiles core objects and guards imports, but does not link or execute a runner |
| Hosted CI and canonical inventory (`scripts/check.sh`, `checks/inventory.tsv`) | config / orchestrator | event-driven, batch | same local checker | partial; no tracked hosted workflow and G5 is unresolved |
| Harness budget and emulated throughput (`scripts/lane-budget.sh`, `checks/lane-budget.tsv`) | utility / performance check | batch | same scripts plus planned `perf-throughput` inventory row | partial; wall-time budget is not emulator throughput |

## Pattern Assignments

### Headless runner and raw streams — `consumer/replay.c` (runner, file-I/O/request-response)

**Analog:** `consumer/replay.c` (1-1000), built as `xkq-replay` by `consumer/CMakeLists.txt` (27-39).

**Imports and host boundary** (`consumer/replay.c:35-44`): file access and presentation stay in the consumer; the core is reached only through the public facade.

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "expect.h"
#include "recording.h"
#include "sha256.h"
#include "xkq/xkq.h"
```

**Bounded file input** (`consumer/replay.c:106-125`): allocate at most `cap + 1`, read one byte past the accepted cap, free and reject oversize input, and return the actual byte length. `main` applies `REC_MAX_FILE`, `EXPECT_MAX_FILE`, and the profile-specific content cap before parsing/loading (`consumer/replay.c:934-994`). Keep unreadable, malformed, over-limit, profile-mismatched, and content-hash failures distinct as the current refusal/usage paths do.

```c
n = fread(buf, 1u, cap + 1u, fp);
fclose(fp);
if (n > cap) {
  free(buf);
  return NULL;
}
*size = n;
return buf;
```

**Run and stream-observation order** (`consumer/replay.c:361-429`, `462-520`, `783-849`): create, load, apply timestamped events, advance, then read progress/video/audio independently. Video uses the descriptor plus the exact `needed` byte count; `expect_video_frame` and the video digest see those same bytes before the buffer is freed. Audio follows the same query/copy/check/hash flow. Keep guest report and progress assertions ahead of success digests:

```c
expect_final_progress(ex, &p);
if (judge && expect_evaluate(ex, stdout) != 0u) {
  printf("FAIL-REASON: %s.assertions\n", s0 != 0 ? "s0" : "l0");
  return 1;
}
digest_print("progress", &dig_progress);
digest_print("video", &dig_video);
digest_print("audio", &dig_audio);
```

**Raw output gap and failure edges:** The current consumer prints progress and digests but frees raw frame/audio buffers; it has no raw-stream file writer and no all-or-nothing output-file pattern. Preserve the existing checked size-query/copy pattern (`consumer/replay.c:217-301`, `526-618`; public buffer contract in `include/xkq/xkq.h:88-99`) and test open, partial-write, flush/close, size-overflow, and cleanup failures for any new raw files. Do not emit a successful manifest/digest for a failed or partial output. There is no existing source file to copy for atomic raw stream publication; make that behavior explicit in the plan instead of treating current diagnostic output or the S0 evidence sidecar as atomic.

### Sole recording parser — `consumer/recording.c` (utility, transform)

**Analog:** `consumer/recording.c` and `consumer/recording.h`.

The parser is host-side and is not linked into the core/facade (`consumer/recording.h:2-5`, `consumer/CMakeLists.txt:27-34`). Its existing limits are `REC_MAX_EVENTS=4096`, `REC_MAX_END=1000000`, `REC_MAX_LINE=128`, and `REC_MAX_FILE=1 MiB` (`recording.h:27-30`). It zero-initializes output, rejects null/oversized input, requires canonical ordered headers, and rejects non-increasing or end-exclusive event timestamps (`recording.c:185-265`). Reuse `rec_parse` and `rec_check_content`; do not add a runner-local, shell, or target-specific parser.

```c
memset(out, 0, sizeof *out);
if (buf == NULL || len > REC_MAX_FILE) return R_LIMIT;
...
if (out->event_count > 0u && ev.at <= out->events[out->event_count - 1u].at) return R_TIME_ORDER;
if (ev.at >= out->end) return R_AFTER_END;
```

### Semantic and audio observation — `consumer/expect.c` / `consumer/expect.h` (utility, transform)

**Analog:** `expect_parse`, `expect_audio_chunk`, `expect_video_frame`, `expect_guest_report`, and `expect_evaluate` in `consumer/expect.c` (`:34-223`, `:227-298`, `:313-395`).

`expect_audio_chunk` validates stereo S16LE metadata, payload presence/alignment, exact descriptor-to-byte sample count, and overflow before it records total/nonzero samples, distinct values, and left-channel sign change. It does not synthesize audio or own a machine waveform. `expect_evaluate` compares hand-authored assertions and reports a missing observation as failure. The fixed capacities and refusal-before-run behavior are declared in `consumer/expect.h:46-51, 87-105`.

```c
if (d == NULL) return "audio-descriptor";
if (d->channels != 2u) return "audio-channels";
if (d->format != XKQ_AUDIO_FORMAT_S16LE_STEREO) return "audio-format";
if (len != 0u && data == NULL) return "audio-payload";
if (len % 4u != 0u) return "audio-payload";
payload_samples = (uint64_t)len / 4u;
if (n > payload_samples) return "audio-truncated";
if (n < payload_samples) return "audio-count";
```

The S0 controls in `checks/s0-replay.sh:226-284` exercise counted silence, a valid zero-sample/NULL payload and missing/truncated/count mutations through `--test-audio-mutation`. They are useful facade/buffer controls, but do not prove detection of a nonzero or stuck waveform. If synthetic observer controls are chosen after the RUN-04 clarification, feed original synthetic buffers to this observer and label the result observer-only. Keep S0 output labelled silent-count-model and do not make a machine-audio or Phase 7 claim.

### Export, move, then consume — CMake and `checks/build-relocate.sh` (config/integration test)

**Analogs:** `CMakeLists.txt:55-65`, `consumer/CMakeLists.txt:19-39, 94-114`, and `checks/build-relocate.sh:93-130`.

The root exports `xkq::xkq` and installs the static library and public header with relative destinations:

```cmake
install(TARGETS xkq EXPORT xkqTargets ARCHIVE DESTINATION lib)
install(EXPORT xkqTargets NAMESPACE xkq:: FILE xkqConfig.cmake DESTINATION lib/cmake/xkq)
install(FILES include/xkq/xkq.h DESTINATION include/xkq)
```

The current relocation script installs a sanitized build, moves `p1` to `prefix-moved`, asserts the old `p1` is gone, configures the consumer with `find_package(... NO_DEFAULT_PATH)`, verifies the imported library is beneath the moved prefix, builds and runs the contract consumer under ASan+UBSan. Extend these same checks to the runner and SHA-256 manifest: prove they are installed, resolved from the moved prefix, and bound to those installed bytes. The current consumer build builds `xkq-contract` and `xkq-replay` from source; the current install does not include a runner or package manifest (`consumer/CMakeLists.txt:21-39`). The existing `--control` copy case proves the under-prefix guard rejects a prefix that was not moved.

`consumer/tests/contract.c:1644-1723` is the closest test pattern for COR-08: query required output sizes, plant sentinel descriptors/buffers, prove null/small-buffer failures leave them untouched, then prove exact-size reads and progress still work (the exact-size case there uses the L0 fixture). Its refusal-twin tests (`:580-645`) compare a valid peer before/after refused loads to catch session mutation. Reuse and extend these installed-header contract tests for the S0 package consumer; do not replace them with a source-tree-only smoke check.

### Artifact identity and version fields — `scripts/lib/identity.sh`, `checks/identity-validate.sh`, `docs/identifiers.tsv`

**Analogs:** `identity_hash` / `identity_write` in `scripts/lib/identity.sh:42-44, 222-274`; validation in `checks/identity-validate.sh:1-36` and its stale/build/artifact checks; identifiers in `docs/identifiers.tsv:7-22`.

The current record includes source commit/tree, worktree state, profile, fixture ledger and fixture hashes, selected installed library/header/consumer hashes, and separate progress/video/audio digests. The validator rejects a mid-run source change, wrong build id, or artifact hash mismatch. Extend the record/checker to bind the package manifest and every installed payload (including the runner) to the exact source, fixture, recording, and profile used. The existing identity record is a check record, not an installed-package manifest; a hash provides identity/repeatability evidence, not authenticity or rights.

`docs/identifiers.tsv` already reserves `runner_binary=xkq-run`, has a separate `identity_format`, and keeps `guest_report_format_id` distinct; save magic/extension are reserved. `include/xkq/xkq.h:1-8` explicitly states that the API is experimental, has no API version, and makes no ABI promise. Do not relabel `build_id`, run-record format, guest-report version, save-format reservation, content hash, or machine profile as one another. Add a new version field only when the concrete installed consumer needs it.

### Second executable target — `checks/wasm-core-object.sh` (integration check)

**Analog:** `checks/wasm-core-object.sh:87-152` compiles each core C source for wasm32, runs `llvm-nm -u`, and optionally inspects object imports with Node. Its planted import controls at `:50-85` are the reusable negative-control structure.

This check proves object compilation/import constraints only. It does not link a runner, consume a recording, run guest semantics, or compare raw-output digests. Keep it as a precondition/guard and build the executable from the same core, facade, recording parser, and expectation path as native. The current audit found Wasmtime installed but `wasm-ld`/WASI sysroot missing; do not infer runtime availability from Wasmtime or install a toolchain under this phase's planning authority. Keep G1/tool acquisition explicit until an informed decision is recorded. A target match remains a determinism control, never a browser or hardware-accuracy claim.

### Required lane, hosted CI, and performance — `scripts/check.sh`, `checks/inventory.tsv`, `scripts/lane-budget.sh`

**Analogs:** the local runner executes exactly the selected inventory rows and their controls (`scripts/check.sh:142-200`); the inventory records required check, timeout, control command, expected reason and failure class (`checks/inventory.tsv:3-10`). `scripts/lane-budget.sh` reports strict parsed harness wall-time and the slowest rows (`:65-107`).

There is no tracked hosted CI workflow and `.github/` is absent. Keep the local canonical command `/bin/bash scripts/check.sh --lane required --require-clean`; it is the workflow job's candidate command after G5, not authorization to create a remote, upload, or consume hosted CI. G5 remains unresolved; szTheory account access and the private-repository proposal do not grant hosting authority. If G5 stays open, FND-05/FND-06 stay open and the gap remains visible.

Keep the existing 150 s idle / 240 s loaded harness targets, every row/control and timeout, four jobs, fourteen semantic core mutants plus the none control, and the existing full-run retry stop. Preserve the 319.13 s loaded overrun as over-budget; do not infer a new run window, threshold, cache, worker, or production optimization. `scripts/lane-budget.sh` measures the whole required harness, while PRF-10 needs a separate, equal-content/recording/profile/output emulated-workload measurement. `perf-throughput` and `wasm-digest` in `checks/inventory.tsv:61-62` are planned rows with no implementation yet, not existing checks to cite as passing.

## Shared Patterns

### One execution and parser path

**Apply to:** native and second-target runner, moved consumer, replay controls.  
**Source:** `consumer/replay.c:328-429`, `consumer/recording.c:185-273`, `consumer/CMakeLists.txt:27-34`.

Use one timestamped recording parser, one facade lifecycle, and one semantic assertion path. Host file reads/writes stay in the consumer; machine output comes through caller-owned facade buffers. Do not create a second emulator or parser for packaging, streaming, or wasm.

### Semantic result before repeatability evidence

**Apply to:** all successful replay outputs and identity/manifests.  
**Source:** `consumer/replay.c:783-849`, `consumer/expect.c:365-395`, `scripts/lib/identity.sh:299-301`.

Run the guest/report and expected progress assertions before printing success digests. Preserve raw progress, video, and audio as separate observations. Digests identify byte repeatability for that workload; they do not establish semantics, hardware correctness, compatibility, authenticity, or redistribution rights.

### Exact installed bytes and source binding

**Apply to:** package manifest, moved consumer, artifact identity.  
**Source:** `checks/build-relocate.sh:104-129`, `scripts/lib/identity.sh:243-274`, `checks/identity-validate.sh:1-17`.

Move the install, prove the source prefix is absent, inspect imported locations beneath the moved prefix, and record hashes of the actual installed artifacts. Keep source/tree/fixture/profile/content/recording identities distinct and fail visibly on missing or stale evidence.

## No Analog Found

| Seam | Gap for the planner |
|---|---|
| Raw video/audio file writer and atomic raw-output publication | `consumer/replay.c` only buffers, checks, hashes, and frees streams. No direct writer exists. Specify bounds and open/write/flush/close/cleanup failure behavior; do not count a partial output as complete. |
| Synthetic audio observer controls | Existing controls mutate facade results and validate S0 silence. They do not independently feed original nonzero/stuck synthetic signals to the observer. RUN-04 interpretation is still pending owner clarification. |
| Installed package SHA-256 manifest | Current CMake install has no manifest; current identity hashes selected installed files but does not enumerate the complete relocated package. |
| Executable wasm replay | Existing wasm check stops at objects/imports. Missing `wasm-ld`/WASI sysroot is an explicit G1 prerequisite; no installation is authorized by this map. |
| Hosted CI workflow and measured CI critical-path report | No workflow is tracked; G5 remains open and no remote exists. Prepare exact local workflow scope before any hosted action. |
| Emulated-throughput measurement | Inventory row is planned only. Keep any PRF-10 workload and run window separate from required-lane wall time and subject to the existing run stop. |

## Metadata

**Analog search scope:** tracked source, CMake, checks, scripts, identifiers, inventory and Phase 04 artifacts.  
**Tracked-source gate:** each named source/check path was confirmed with `git ls-files`; `.github/` is absent.  
**Planning limits:** read-only source/environment review only; no builds, replay suites, full lanes, vectors, mutants, performance probes, tool installs, or hosted writes were performed.  
**Open gate:** RUN-04 interpretation remains owner-pending; S0 remains intentionally silent, with no machine waveform claim or Phase 7 implementation inferred.
