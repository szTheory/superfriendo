---
phase: 01-executable-foundations-and-language-tracer
plan: 07
subsystem: harness-controls
tags: [negative-controls, exact-set, seed, allocator-poison, c17, diag-l0]
requires: ["01-06"]
provides:
  - "fixtures/l0/controls.txt: six D-21 control variants with hand-derived failed-assertion-id sets"
  - "checks/l0-controls.sh: exact-set expect-fail wrapper through the real xkq-replay path, with a vacuity control"
  - "xkq-replay --alloc-fill HEX and the run lines seed=, seed_source=recording, power_on_policy=l0-splitmix64-v0"
  - "checks/seed-determinism.sh: same seed identical, changed seed alters only power-on-derived fields"
  - "checks/poison-differential.sh and CMake option XKQ_POISON_PROBE: allocator-poison differential on a probe build, with a planted-uninitialised-field control"
affects: [01-08, 01-09, 01-12, 01-14]
tech-stack:
  added: []
  patterns: ["variants built at run time from the live good files, never committed", "hand-derived failed sets compared exactly, not by count", "probe build skips only the facade zeroing so poison reaches the core's own init"]
key-files:
  created:
    - fixtures/l0/controls.txt
    - checks/l0-controls.sh
    - checks/seed-determinism.sh
    - checks/poison-differential.sh
  modified:
    - consumer/replay.c
    - CMakeLists.txt
    - c/facade/facade.c
    - c/core/l0_core.c
    - c/core/l0_core.h
    - checks/build-relocate.sh
    - checks/inventory.tsv
key-decisions:
  - "xkq_core_l0_power_on now begins with xkq_core_l0_init, so every state field has exactly one reset write; this is what lets a single marker line stand for an uninitialised field"
  - "The poison-probe-field marker is on the latch_xor reset in xkq_core_l0_init; latch_xor feeds progress.latch_xor and digest.progress"
  - "Poison runs are observation only (no --expect), because the planted copy would fail its assertions and print no digest to compare"
  - "The probe build skips the plain identity library build (only the sanitized probe library and consumer are built)"
metrics:
  duration: "about 35 min"
  completed: 2026-11-09
status: complete
actuals:
  tokens: 7300
  tasks: 2
  commits: 2
plan_head_before: 6ecabc631032d264f1dcc973ee4a6d180ccd1cdb
plan_head_after: 8d2294301f20916767478c7814d0567a84092896
---

# Phase 1 Plan 07: D-21 controls, seed determinism and allocator-poison differential Summary

The replay oracle is now shown to fail for exactly the predicted reason: six control variants (no-input, wrong-input, shift1, bad-progress, bad-pixel, bad-audio) each produce exactly their hand-derived `ASSERT-FAIL` set, a correct-expectation control proves the wrapper is not vacuous, the seed stub is proven deterministic with a clean split between power-on-derived and input-derived fields, and an allocator-poison differential catches uninitialised core state on a probe build. Wave gate: `scripts/check.sh --lane required` gives `CHECK RESULT: PASS (11/11 required, 11 controls, lane=required)`.

## What was built

- **Task 1 (tracer, 414cbab):**
  - `fixtures/l0/controls.txt` holds one block per variant (`mutate` lines plus the exact `failed` set) with the arithmetic in comments. `checks/l0-controls.sh` builds each variant at run time with awk from the LIVE `good.xkqr` and `expect-good.txt` (`git ls-files fixtures/l0` still lists only the spec, the good recording and the expectations), runs the same `xkq-replay --expect` command as `l0-replay`, and passes a variant only for exit 1, `FAIL-REASON: l0.assertions`, no `digest.` line and an exactly equal sorted failed-id set. A mutation that matches nothing is itself a failure, so no variant can silently test nothing.
  - Output on the passing run:
    - `no-input` failed = audio-distinct, audio-f1-halfperiod, audio-nonzero, dim-f6, events, latch-xor, px-f1-cell0, px-f6-cell7 (zero events, resolves E-04; the input-independent ids ticks, frames, dim-f0, width-f0, px-f1-cell1, video-frames, audio-chunks, audio-total, audio-total-core, audio-f2 and the two silence ids keep holding)
    - `wrong-input` failed = audio-f1-halfperiod, dim-f6, latch-xor, px-f1-cell0, px-f1-cell1, px-f6-cell7
    - `shift1` failed = latch-xor only (frame-completing latch unchanged, so this catches input rounded to frames)
    - `bad-progress` = ticks, `bad-pixel` = px-f1-cell0, `bad-audio` = audio-total
    - `CONTROLS ok variants=6`
  - `--control` declares {ticks} on the correct run: `FAIL-REASON: controls.no-failure`, exit 1. Also proved the exact-set comparison by temporarily adding `ticks` to the shift1 set: that variant failed with `controls.wrong-reason` (file restored before commit).
  - Row `l0-controls` registered after `consumer-ctest` (control_reason `controls.no-failure`, timeout 120).
- **Task 2 (auto, 8d22943):**
  - `xkq-replay`: `--alloc-fill HEX` (two hex digits; the counting hook fills fresh allocations) and the run lines `seed=HEX16`, `seed_source=recording`, `power_on_policy=l0-splitmix64-v0` printed before the progress lines.
  - CMake option `XKQ_POISON_PROBE` (default OFF) defines `XKQ_POISON_PROBE=1` for `facade.c` only, which then skips just the `memset` in `xkq_create`. `checks/build-relocate.sh` takes `XKQ_POISON_PROBE` (default OFF) and `XKQ_SRC_ROOT` (default repo root) and prints `build-relocate: library configure XKQ_SANITIZE=ON -DXKQ_POISON_PROBE=OFF` for production builds.
  - `checks/seed-determinism.sh`: two same-seed runs identical; changed seed `fedcba9876543210` still passes all 20 assertions; per-field log shows `progress.ticks`, `frames`, `events_applied`, `latch_xor`, `audio_samples_total`, `time_consumed`, `digest.video`, `digest.audio` equal and `progress.scratch_lo`, `scratch_hi`, `digest.progress` different. `--control` feeds the second run the changed seed: `seed.nondeterministic`, exit 1.
  - `checks/poison-differential.sh`: probe build into `CHECK_OUT/poison`; fills 00, a5, 5a give identical digest triples (`325e4e00...`, `ed3d3fe9...`, `14e1643b...`, the same values as the production build). `--control` plants an uninitialised field in a temp copy and the a5 and 5a runs diverge in `digest.progress` (`6078380d...` vs `274a4f7a...`, video and audio digests unchanged) with `poison.diverged`, exit 1.
  - Rows `seed-determinism` and `poison-differential` registered after `l0-controls`.

## Marker field

The `poison-probe-field` marker is on `s->latch_xor = 0u;` in `xkq_core_l0_init` (`grep -c 'poison-probe-field' c/core/l0_core.c` prints 1). It is the only write of `latch_xor` before `advance` reads it, and its value reaches `progress.latch_xor` and `digest.progress`.

## Deviations from Plan

**1. [Rule 3 - Blocking] `power_on` restructured to call `init`**
- **Issue:** the plan wants a marker on "the only write of its field before advance reads it", but plan 01-04 wrote every field in BOTH `init` and `power_on`, so deleting either line left the other write and no field could ever be uninitialised.
- **Fix:** `xkq_core_l0_power_on` now starts with `xkq_core_l0_init(s)` and then sets only the content-derived fields, the seed-derived scratch fields and `loaded`. Behavior is unchanged (all digests identical before and after, `l0-replay` still passes 20 assertions). A later `load` on an advanced machine still resets everything, because `init` runs each time.
- **Files:** `c/core/l0_core.c`, `c/core/l0_core.h` (comment). **Commit:** 8d22943

**2. [Rule 3 - Blocking] The poison control also copies `fixtures`**
- **Issue:** the plan lists `CMakeLists.txt`, `include`, `c`, `consumer` and `rs` for the temp copy, but `consumer/CMakeLists.txt` does `configure_file(../fixtures/sha256.vectors ...)`, so the copy cannot configure without it.
- **Fix:** the copy includes the (small) `fixtures` directory. **Commit:** 8d22943

**3. [Rule 2] Extra failure modes made visible**
- The control wrapper refuses a mutation that changes nothing or has no target, a variant missing from `controls.txt`, and a run that prints a `digest.` line despite failing. `seed-determinism` also requires the `seed=` line to carry the recording's own seed. These are additions, not changes to the specified outputs.

**4. [Plan interpretation] Probe skips the plain identity build**
- With `XKQ_POISON_PROBE=ON`, `build-relocate.sh` builds only the sanitized probe library and consumer (the plain libxkq.a identity build is irrelevant to the probe and is skipped). The poison row takes 5 s in the required lane, inside the 60 s timeout.

## Authentication gates

None.

## Registry gaps flagged (nothing edited)

New names not in `docs/identifiers.tsv`, for plan 01-12 (same class as the 01-05 and 01-06 gaps):

- check ids `l0-controls`, `seed-determinism`, `poison-differential`
- tokens `controls.no-failure`, `controls.wrong-reason`, `controls.wrapper-vacuous`, `seed.nondeterministic`, `seed.no-effect`, `seed.leaks-into-input`, `seed.run`, `seed.control`, `poison.diverged`, `poison.marker`, `poison.build`, `poison.run`
- output labels `VARIANT`, `CONTROLS`, `seed=`, `seed_source=`, `power_on_policy=`; the consumer flag `--alloc-fill`; CMake option `XKQ_POISON_PROBE`; env `XKQ_SRC_ROOT`; the marker comment `poison-probe-field`

`seed.run`, `seed.control`, `poison.build`, `poison.run` and `controls.wrapper-vacuous` are tokens beyond the plan's list, used for baseline-run, build and unreachable-branch failures.

## Known Stubs

None.

## Threat Flags

None beyond the plan's threat model. T-01-12 (six exact-set controls plus the vacuity control) and T-01-42 (three poison fills on the probe build, planted-field control diverging) are implemented as planned.

## Notes for later plans

- 01-14 (Rust skeleton): the Rust core must have exactly one `poison-probe-field` marker line in `rs/core/src/*.rs` (poison.marker checks it) on a field whose reset is its only write and which reaches a digest, and `power_on` should reset through the same single init path. The `rs` tree is already copied by the control when present.
- 01-09 (purity checks): `xkq_core_l0_power_on` now calls `xkq_core_l0_init`; both are in the same object, so no new undefined symbol.
- The probe flag lives only in the facade; the core is not compiled differently in the probe build.

## Self-Check: PASSED

- Created files present: `fixtures/l0/controls.txt`, `checks/l0-controls.sh`, `checks/seed-determinism.sh`, `checks/poison-differential.sh`.
- Commits 414cbab and 8d22943 are ancestors of HEAD; `git rev-list --count` from the plan base gives 2.
- `scripts/check.sh --lane required` passes 11/11 with 11 controls; `build/` is git-ignored and removed before return.
