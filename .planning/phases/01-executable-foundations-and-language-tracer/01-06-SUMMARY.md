---
phase: 01-executable-foundations-and-language-tracer
plan: 06
subsystem: replay-oracles
tags: [c17, sha256, digests, expectations, hand-derived, diag-l0, negative-control]
requires: ["01-05"]
provides:
  - "consumer/sha256.c: the one FIPS 180-4 SHA-256 helper of the harness, self-tested at every xkq-replay start against fixtures/sha256.vectors"
  - "xkq-replay prints digest.progress / digest.video / digest.audio (repeatability observation), computed outside the core, no combined digest"
  - "consumer/expect.c and fixtures/l0/expect-good.txt: strict expectation grammar and 20 hand-derived assertions with the arithmetic beside each"
  - "required row sha256-vectors (with a corrupted-vector control); l0-replay control now fails with l0.assertions"
affects: [01-07, 01-08, 01-09, 01-12]
tech-stack:
  added: []
  patterns: ["semantic assertions first, digests only after a pass", "expectations derived in closed form, different from the core's loop", "independent oracle vectors generated with system shasum"]
key-files:
  created:
    - consumer/sha256.c
    - consumer/sha256.h
    - consumer/expect.c
    - consumer/expect.h
    - fixtures/sha256.vectors
    - fixtures/l0/expect-good.txt
    - checks/sha256-vectors.sh
  modified:
    - consumer/replay.c
    - consumer/recording.c
    - consumer/recording.h
    - consumer/CMakeLists.txt
    - checks/l0-replay.sh
    - checks/inventory.tsv
key-decisions:
  - "Digest input per the registry: domain string with its trailing NUL, then each item as the descriptor serialized field by field little-endian (all six video / four audio descriptor fields plus the u64 time_consumed) followed by the payload; progress is the 8 u64 fields after every advance"
  - "SHA-256 exists once: consumer/recording.c's earlier private implementation now delegates to consumer/sha256.c (rec_sha256 is a one-line wrapper)"
  - "Default vectors path is sha256.vectors next to the xkq-replay executable (CMake copies it); an unreadable or malformed vectors file is exit 2, a mismatch is exit 1 with FAIL-REASON: sha256.vector"
  - "audio.fN addresses the Nth audio chunk (one per 4-tick advance); for the 4-tick frame profile chunk N is frame N"
  - "An expectation file with zero assert lines is refused as expect.syntax, so --expect cannot judge nothing"
metrics:
  duration: "about 40 min"
  completed: 2026-11-09
status: complete
actuals:
  tokens: 11500
  tasks: 2
  commits: 2
plan_head_before: 291565676dfcd8068f78b0081aa13bb440dda2e9
plan_head_after: 0858cb51d420935c87c0286c22061668632eb931
---

# Phase 1 Plan 06: Independent SHA-256, three stream digests and hand-derived expectations Summary

The good L0 replay is now judged by 20 hand-derived assertions and only then observed through three separate SHA-256 digests (progress, video, audio) that the consumer, never the core, computes with a helper proven against shasum-generated vectors. Wave gate: `scripts/check.sh --lane required` gives `CHECK RESULT: PASS (8/8 required, 8 controls, lane=required)`.

## What was built

- **Task 1 (tracer, c54acfa):**
  - `consumer/sha256.{c,h}`: incremental init/update/final with explicit big-endian length, plus u32/u64 little-endian update helpers and the startup self-test parser.
  - `fixtures/sha256.vectors`: 8 vectors (empty, abc, the 448-bit message, `a` x 55/56/63/64/65), first line `# provenance: generated with system shasum -a 256, not with the helper under test`. Digests regenerated with `shasum` (values equal research Code Example 6).
  - `xkq-replay`: startup self-test (`--vectors PATH`, `--sha256-selftest-only`), then three digests printed after all other output, each ending `(repeatability observation)`.
  - `checks/sha256-vectors.sh` plus required row `sha256-vectors` after `build-relocate`. The control flips the first hex digit of the first vector and must exit 1 with `FAIL-REASON: sha256.vector` (verified: `line 4 ... does not match`). The check also requires the self-test to report as many vectors as the file has data lines (at least 8), so a truncated vectors file cannot pass.
  - `l0-replay.sh` requires exactly three digest lines of the right shape and no other `digest.` line (`l0.digest-lines`).
- **Task 2 (auto, 0858cb5):**
  - `consumer/expect.{c,h}`: grammar `assert ID FIELD OP VALUE` with `==`, `>=`, `in [A,B]`; canonical decimal or lowercase `0x` numbers; every deviation (unknown field, double space, tab, CR, duplicate id, leading zero, inverted range, frame >= 64, file over 16 KiB, no assertions at all) is `REFUSED: expect.syntax`, exit 2, no run. Probed by hand with 17 malformed or wrong files (all refused or failed as intended).
  - `fixtures/l0/expect-good.txt`: 16 required ids plus `width-f0`, `video-frames`, `audio-chunks` and `audio-total-core`, each preceded by `#` arithmetic. `latch-xor` uses the closed form per segment (bits 42..57 XOR bits 31..48, overlap 42..48 cancels, giving `0x03fe03ff80000000`).
  - `xkq-replay --expect`: `ASSERT-OK ID` / `ASSERT-FAIL ID` (plus an `assert-detail` line) first, then `FAIL-REASON: l0.assertions` and exit 1 with no digest if any failed.
  - `l0-replay.sh` no longer compares any count itself (`grep -c 'l0.frames'` prints 0); a defect now prints exactly one `FAIL-REASON:` line. The control (ticks_per_frame 8) fails with `l0.assertions` and the inventory row's control_reason was updated.

## Hand-derived values versus the run

Every hand-derived value agreed with the run on the first try, so no side was found wrong. Notable derivation corrections made on the way, before any run: `audio-nonzero` is 1200, not the 1067 my first pass gave (I had used the cumulative sample count after frame 9 instead of after frame 10 as the upper bound; the cross-check "three consecutive frames hold 400 samples, 9 frames = 1200" caught it). The range is written `[1200,1200]` because the derivation is exact (every audible sample is +-4096), which is stronger than a loose range.

## Independent cross-check of the digest framing

I also wrote a throwaway Python model of diag-l0 from the spec alone (hashlib, struct, not committed) and computed the three digests with the framing above. All three equal the consumer's output:

- `digest.progress=325e4e009439ade42cc9ae7ea20b029362090b5ccdbcc4ed29a2ee0e0498bf50`
- `digest.video=ed3d3fe9fd6dfd75c9980c212751010cc8f2d0b557c6570ef435f83ee3f22cfe`
- `digest.audio=14e1643b31881f4bf04ac9e091145c7cd8166f206914dbb020841e66ac4219e8`

These are for good.xkqr, seed 0123456789abcdef, and are the values a Rust skeleton must reproduce (D-19). The values are repeatability observations only.

## Deviations from Plan

**1. [Rule 2 - Missing critical functionality / plan interpretation] SHA-256 deduplicated**
- **Issue:** 01-05 put an independent SHA-256 inside `consumer/recording.c`; the plan says the digest functions are defined only in `consumer/sha256.c` and that there is one independently written file.
- **Fix:** removed the private implementation; `rec_sha256` now calls `sha256_oneshot`. The content-hash refusals are still checked against the `shasum`-generated recording hash, and the whole path is covered by the vectors self-test.
- **Files:** `consumer/recording.c`, `consumer/recording.h` (not in the plan's `files_modified`). **Commit:** c54acfa

**2. [Rule 2] Extra assertions and fields beyond the required ids**
- The plan's field list has no `video.frames` or `audio.chunks`, but the script-level video-frame and audio-chunk checks had to become asserts, so both fields were added (`video-frames`, `audio-chunks`). `audio-total-core` replaces the script's `l0.samples` comparison with the core's own `progress.audio_samples_total`; `width-f0` exercises `video.fN.w`. **Commit:** 0858cb5

**3. [Rule 2] Vacuous expectation file refused**
- An `--expect` file with no assert line passed silently. It is now `expect.syntax`. **Commit:** 0858cb5

### Plan interpretations (not deviations)

- `audio.fN` is the Nth audio chunk (the consumer advances 4 ticks per step); `first_sign_change` is the smallest i > 0 whose left value sign differs from sample 0, or 0 if none; `nonzero` counts sample frames with a non-zero left or right value. All stated in `consumer/expect.h`.
- The consumer prints its observation lines first, then the assertions, then the digests. Digests are never printed after a failed assertion.
- `xkq-replay` runs the SHA-256 self-test on every start (including the CTest recording cases), so `build/.../sha256.vectors` must sit next to the binary; CMake `configure_file` copies it.

## Registry gaps flagged (nothing edited)

New names not in `docs/identifiers.tsv`, for plan 01-12 (same class as the 01-05 gaps): the check tokens `sha256.vector`, `sha256.run`, `sha256.count`, `sha256.control`, `l0.assertions`, `l0.digest-lines`, `expect.syntax`; the check id `sha256-vectors`; the output labels `ASSERT-OK`, `ASSERT-FAIL`, `digest.*`. The digest domain rows already existed and are used unchanged.

## Authentication gates

None.

## Known Stubs

None.

## Threat Flags

None beyond the plan's threat model. T-01-13 (strict grammar, bounded file, line, assertion and frame counts, exit 2 on any deviation, runs under ASan+UBSan) and T-01-14 (startup self-test against independently generated vectors; SHA-256 documented as integrity/repeatability only) are implemented as planned.

## Notes for later plans

- 01-07 can build its D-21 controls on `expect-good.txt`: the wrapper needs only the set of `ASSERT-FAIL` ids (`ASSERT-FAIL ID` lines are exact; details are on separate `assert-detail` lines).
- A Rust skeleton must produce the three digests above through the same consumer without consumer edits.

## Self-Check: PASSED

- Created files present: `consumer/sha256.c`, `consumer/sha256.h`, `consumer/expect.c`, `consumer/expect.h`, `fixtures/sha256.vectors`, `fixtures/l0/expect-good.txt`, `checks/sha256-vectors.sh`.
- Commits c54acfa and 0858cb5 are ancestors of HEAD; `git rev-list --count` from the plan base gives 2.
- `scripts/check.sh --lane required` passes 8/8 with 8 controls; `build/` is git-ignored and is removed before return.
