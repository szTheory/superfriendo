---
phase: 01-executable-foundations-and-language-tracer
plan: 04
subsystem: c-skeleton-tracer
tags: [c17, core, facade, cmake, relocated-prefix, asan-ubsan, diag-l0]
requires: ["01-01", "01-03"]
provides:
  - "include/xkq/xkq.h experimental C header: 8 entry points and the behavioural contract in comments"
  - "c/core host-free diag-l0 toy core (no heap, all-zero valid state, import-free)"
  - "c/facade C ABI facade over caller allocator hooks"
  - "CMake install/export (xkq::xkq, lib/cmake/xkq/xkqConfig.cmake) and the xkq-contract smoke consumer"
  - "scripts/gen-l0.sh + fixtures/l0/diag-l0.spec (content generated at check time, no committed bytes)"
  - "required rows gen-l0-repro and build-relocate, each with a passing negative control"
affects: [01-05, 01-06, 01-07, 01-08, 01-09, 01-12]
tech-stack:
  added: []
  patterns: ["freestanding core object plus hosted facade in one static library", "relocated-prefix proof via mv plus imported-location assertion", "render-on-read audio/video from a compact per-advance record"]
key-files:
  created:
    - include/xkq/xkq.h
    - c/core/l0_core.h
    - c/core/l0_core.c
    - c/facade/facade.c
    - CMakeLists.txt
    - consumer/CMakeLists.txt
    - consumer/tests/contract.c
    - scripts/gen-l0.sh
    - fixtures/l0/diag-l0.spec
    - checks/gen-l0-repro.sh
    - checks/build-relocate.sh
  modified:
    - checks/inventory.tsv
key-decisions:
  - "Core stores no sample or pixel buffers: it keeps the per-frame latch of the last advance (64 entries) and renders video and audio on read, so the state block is small and reads are idempotent by construction"
  - "A full input queue (17th pending event) is RESOURCE_EXHAUSTED; out-of-order, past or malformed events are INVALID_ARGUMENT; all content refusals (and the unknown profile) are UNSUPPORTED with a static refusal id"
  - "progress.time_consumed is the unit count of the last advance (input-derived, seed-invariant); video desc time_consumed is ticks_per_frame; audio desc time_consumed is the last advance's units"
  - "Audio sign convention fixed in the spec: even (phase div half) is +amplitude, odd is -amplitude; the latch used for a frame is the latch at the tick that completed it"
  - "The facade treats an allocator result that is not 16-byte aligned as an allocation failure (RESOURCE_EXHAUSTED)"
metrics:
  duration: "about 40 min"
  completed: 2026-11-09
status: complete
actuals:
  tokens: 12300
  tasks: 2
  commits: 2
plan_head_before: d6b501b6575e961a7dd433132737e69e07ba565d
plan_head_after: 9e623e696f265c977a74ef2c887670ab8c500490
---

# Phase 1 Plan 04: C17 core, facade and relocated consumer tracer Summary

The walking-skeleton slice runs end to end from `scripts/check.sh --lane required`: diag-l0 content is generated with bash `printf`, run through a host-free C17 core and a C facade, installed, the prefix is MOVED, and a sanitized C consumer built only from the moved copy runs `smoke` through create, load, 16 advances, the copy-out reads and destroy.

## What was built

- **Task 1 (tracer, 0a807cf):** header, core, facade, CMake library/install/export, consumer `xkq-contract smoke`, generator and spec, and rows `gen-l0-repro` and `build-relocate` (registered after `inventory-lint`).
  - `build-relocate` prints `SMOKE ticks=64 frames=16 events=0 video_frames=16 live_bytes=0`. The consumer is an independent oracle: it asserts the 133/133/134 audio pattern (total 2133 samples), zero idle pixels and silent audio from values derived by hand from the spec, not from the core.
  - `--control` copies instead of moving and points the consumer at the original p1: exit 1, `relocate.not-under-prefix`. `gen-l0-repro.sh --control` flips one byte: exit 1, `gen-l0.nonrepro`.
  - `nm -g --defined-only` on the plain `libxkq.a` lists only `_xkq_*` symbols (8 entry points plus `_xkq_core_l0_*`).
  - Core object checks (informal, ahead of plan 01-09): `nm -u` on the plain arm64 core object is empty; a `--target=wasm32 -mcpu=mvp` object built with Homebrew llvm@21 has an empty `llvm-nm -u`. No compiler warnings in any build log.
- **Task 2 (build, 9e623e6):** `-ffile-prefix-map` for source, build and check-out dirs in both CMake projects, `ZERO_AR_DATE=1` exported by `build-relocate.sh`. Two builds into `build/repro-a` and `build/repro-b` produced byte-identical plain `libxkq.a` (`cmp` exit 0) on the first try; no residual difference needed diagnosing. The consumer binary is not compared here (plan 01-12).
- Wave gate: `scripts/check.sh --lane required` passes, `CHECK RESULT: PASS (5/5 required, 5 controls, lane=required)`.

## Deviations from Plan

### Auto-fixed / additions

**1. [Rule 2 - Missing critical functionality] Two extra `content.param` refusals**
- **Issue:** the plan's `content.param` list does not cover `base_half_period == 0` (the audio render divides `phase` by `half`, so zero is a division by zero) or `amplitude > 32767` (no S16 negative exists).
- **Fix:** both are refused as `content.param`; documented in `fixtures/l0/diag-l0.spec`. The generated content is unaffected.
- **Files:** `c/core/l0_core.c`, `fixtures/l0/diag-l0.spec`. **Commit:** 0a807cf

**2. [Rule 2 - Missing critical functionality] Misaligned allocator result is a failure**
- **Issue:** a hook returning a pointer that is not 16-byte aligned would make a typed access undefined behaviour.
- **Fix:** `hook_alloc` in the facade frees it and reports `XKQ_RESOURCE_EXHAUSTED`; stated in the header contract. **Commit:** 0a807cf

### Plan interpretations (not deviations)

- The plan leaves the status for a full input queue open; chosen `XKQ_RESOURCE_EXHAUSTED` (header and spec say so).
- The consumer executable is named `xkq-contract` as the plan says; `docs/identifiers.tsv` registers only `xkq-replay` as `consumer_binary`, so `xkq-contract` is not in the registry. Plan 01-12's names check may want a registry row for it.
- The plan text says the core "includes nothing beyond the compiler resource headers": it includes `stdint.h` and `stddef.h` resolved from the resource dir under `-nostdinc`, which is what the D-32 flags enforce.

## Authentication gates

None.

## Owner decisions applied

AMD-01 (`xkq_create` with profile id and `refusal_id`) and AMD-02 (`xkq_load` with `seed`) applied as recorded `ack=yes` in `docs/decisions/phase1-deviations.md`; the plan precondition is satisfied by that file.

## Notes for later plans

- 01-07 poison probe: `xkq_core_l0_init` and `xkq_core_l0_power_on` write every field by explicit assignment and loops (no memset). The facade currently always `memset`s the block in `xkq_create`; plan 01-07 adds the `XKQ_POISON_PROBE` skip. No `poison-probe-field` marker was added here (plan 01-07 owns it). `latch_xor = 0` in `xkq_core_l0_power_on` is a natural candidate.
- 01-05 replay: events must satisfy `at >= progress.ticks`; its drive loop queues events with `at < T+4` before `advance(4)`, which this satisfies.
- `build-relocate.sh` keeps `PMFLAGS` and `W` variables for plan 01-07's `-DXKQ_POISON_PROBE` and `XKQ_SRC_ROOT` additions; it builds from `$ROOT` today.
- State block: `sizeof(struct xkq_machine)` is under 1 KiB (the 16-entry queue and 64-entry per-advance latch table dominate), well below the debug-stack concern in D-07.

## Known Stubs

None. (No placeholder data flows to outputs; `scratch` values come from the seed.)

## Threat Flags

None beyond the plan's threat model. T-01-09 (validate on borrowed bytes before allocation, exact size 32, static refusal ids, UBSan with `-fno-sanitize-recover=all`), T-01-10 (descriptors zeroed, field-by-field little-endian serialisation, no internal pointers returned) and T-01-11 (moved prefix, `NO_DEFAULT_PATH`, imported location asserted, copy control) are implemented as planned.

## Self-Check: PASSED

- Created files all present (header, core, facade, both CMake files, consumer, generator, spec, two check scripts, inventory edit).
- Commits 0a807cf and 9e623e6 are ancestors of HEAD.
- `git ls-files fixtures/l0` lists only `diag-l0.spec`; `build/` is git-ignored and was removed before return.
