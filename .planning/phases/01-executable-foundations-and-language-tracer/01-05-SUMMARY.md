---
phase: 01-executable-foundations-and-language-tracer
plan: 05
subsystem: recording-replay
tags: [c17, recording-parser, xkqr, replay, ctest, strict-refusal, diag-l0]
requires: ["01-04"]
provides:
  - "consumer/recording.c: strict-refusal XKQR 1 parser, 18 refusal ids, bounded limits, independent SHA-256 (harness side only)"
  - "consumer/replay.c: xkq-replay, built from the moved prefix, drives create, load(seed), set_input(at), advance(units) and the copy-out reads"
  - "fixtures/l0/good.xkqr: the good recording (seed 0123456789abcdef, end 64, 4 events)"
  - "required rows l0-replay and consumer-ctest, each with a passing negative control"
  - "checks/tests.expected: 19 CTest names (recording_accept_good plus 18 recording_refuse_ID)"
affects: [01-06, 01-07, 01-08, 01-09, 01-12]
tech-stack:
  added: []
  patterns: ["harness-side parser, core receives only (port, state, at)", "ctest -N inventory diff plus --no-tests=error plus skip-text scan", "one single-mutation file per refusal id generated at configure time"]
key-files:
  created:
    - consumer/recording.h
    - consumer/recording.c
    - consumer/replay.c
    - consumer/tests/bad-recordings.sh
    - fixtures/l0/good.xkqr
    - checks/l0-replay.sh
    - checks/consumer-ctest.sh
    - checks/tests.expected
  modified:
    - consumer/CMakeLists.txt
    - checks/inventory.tsv
key-decisions:
  - "Recording grammar is canonical decimal (no sign, no leading zeros), exact single spaces, 4 lowercase hex state, 16 hex seed, 64 hex hash; one mutation of the good file yields exactly one id"
  - "Header keys are read one at a time (unknown, duplicate, value shape) and the set is judged at the `---` line: fewer than six keys is key-missing, six in the wrong order is key-order"
  - "Lines after `---` that do not begin with `at=` (including a blank line or an unterminated final line) are recording.trailing; a malformed `at=` line is recording.syntax"
  - "The harness CTest hook (--expect-refusal) exits 0 on the expected refusal, so consumer-ctest.sh also replays every bad recording without the hook and asserts the real exit 2 and the exact one-line output"
metrics:
  duration: "about 35 min"
  completed: 2026-11-09
status: complete
actuals:
  tokens: 11500
  tasks: 2
  commits: 2
plan_head_before: 0fa0b1538b2eb39bffc93a59af4e01ebb5f05f20
plan_head_after: b65343cba89963402b6d25e473458522f09b0c95
---

# Phase 1 Plan 05: Recording parser, replay consumer and refusal tests Summary

`scripts/check.sh --lane required` now replays `fixtures/l0/good.xkqr` through the relocated, sanitized consumer `xkq-replay` (parser in the harness, core sees only `(port, state, at)`) and proves each of the 18 recording refusals with a named, inventoried CTest case. The wave gate passes: `CHECK RESULT: PASS (7/7 required, 7 controls, lane=required)`.

## What was built

- **Task 1 (tracer, ad04c58):** `consumer/recording.{h,c}`, `consumer/replay.c`, `fixtures/l0/good.xkqr`, `checks/l0-replay.sh` and required row `l0-replay` (after `build-relocate`).
  - Good recording output: `progress.ticks=64`, `progress.frames=16`, `progress.events_applied=4`, `video.frames=16`, `audio.chunks=16`, `audio.samples_total=2133` (equals the core's own `audio_samples_total` and `frames*400/3` from the spec).
  - The recording's `content_sha256` was taken from `shasum -a 256` of the generated content; the consumer's own SHA-256 accepts it, which is an independent cross-check of that implementation.
  - `l0-replay.sh --control` replays a content variant with `ticks_per_frame` 8 (recording hash rewritten to match): `FAIL-REASON: l0.frames progress.frames is '8', expected '16'`, exit 1 (verified through the runner, which requires exactly 1 and the token).
  - `grep -l 'recording.h'` over the core and facade sources prints nothing.
- **Task 2 (tdd, b65343c):** `consumer/tests/bad-recordings.sh` (configure-time, one file per id), 19 `add_test` entries (no skip exit code), `checks/tests.expected`, `checks/consumer-ctest.sh`, row `consumer-ctest` after `l0-replay`.
  - All 19 tests passed on the first run: the Task 1 parser already covered every id, so no parser fix was needed. I probed the harness instead of trusting the green run: expecting the wrong id on a bad file fails with `refusal.mismatch`; deleting `content-hash` from the CMake list fails the wrapper with `ctest.inventory` (restored); `--control` (extra name `recording_refuse_missing_case`) fails with `ctest.inventory`.
  - Extra probes by hand, all refused as expected: empty file (magic), 4097 events (limit), unterminated last event line (trailing), `end=064` (syntax), trailing space on an event (syntax), `end=0` (limit), 3 MB file (limit).

## Deviations from Plan

### Auto-fixed / additions

**1. [Rule 2 - Missing critical functionality] Real refusal exit status asserted**
- **Issue:** the plan's CTest hook exits 0 on the expected refusal, so no test asserted the plan's stated contract "exits 2 ... and prints no progress line" (T-01-08 mitigation).
- **Fix:** `checks/consumer-ctest.sh` replays every `bad/ID.xkqr` without `--expect-refusal` and requires exit 2 and stdout exactly `REFUSED: recording.ID` (token `ctest.refusal-exit`). The 19-name inventory is unchanged.
- **Files:** `checks/consumer-ctest.sh`. **Commit:** b65343c

**2. [Rule 2] Leak oracle and audio cross-check in the replay path**
- `xkq-replay` uses the same counting allocator as `xkq-contract` and fails with `facade.leak` if live bytes are non-zero after destroy; `l0-replay.sh` additionally asserts `audio.samples_total` equals both the core's counter and `frames*400/3` (token `l0.samples`). **Commit:** ad04c58

### Plan interpretations (not deviations)

- The drive loop queues events with `at < T + units` (units = `min(4, end - T)`), not `at < T + 4`; identical for the good recording, and an event at exactly `end` is never queued (it could never be applied).
- `end` must be 1..1000000: `end=0` is refused as `recording.limit` (a run needs one unit; `advance(0)` is invalid). Not in the plan's id list explicitly.
- `time_unit` must be `tick` for the diag-l0 profile; another unit is refused as `recording.profile` together with a profile id mismatch (the parser itself accepts any lowercase `[a-z_]` unit and any `[a-z0-9-]` profile id; `xkq-replay --profile` defaults to `diag-l0`).
- A wrong-length or non-hex `content_sha256` is `recording.content-hash`; a non-decimal or over-u32 `content_size` is `recording.content-size`; wrong-length or non-hex `seed` is `recording.seed` (uppercase hex in any hex field is `recording.hex-case`).
- Unreadable recording or content files are usage errors (exit 2, message on stderr, no `REFUSED:` line); a recording over 1 MiB is `recording.limit`.
- The `limit` mutation uses `end=1000001`. The "4096 events" and "128-byte line" limits are implemented but not among the 19 named cases (the plan names one mutation per id).
- `consumer/CMakeLists.txt` registers recording tests only when `XKQ_CONTENT` is set; `build-relocate.sh` does not pass it, and the wrapper reconfigures with it. Without it the wrapper fails on `ctest.inventory`, which is the intended visible failure.

## Registry gaps flagged (nothing edited)

- `xkq-contract` (plan 01-04) is still not in `docs/identifiers.tsv`; `xkq-replay` is registered as `consumer_binary`.
- The CMake cache variables `XKQ_CONTENT` and `XKQ_GOOD_RECORDING`, the recording refusal ids (`recording.*`) and the check tokens (`l0.*`, `ctest.*`) are not registry rows. If plan 01-12's names check covers identifiers of this kind, it will need rows or an explicit exemption.

## Authentication gates

None.

## Known Stubs

None.

## Threat Flags

None beyond the plan's threat model. T-01-08 (bounded file/line/event/end limits, canonical decimal parsing with overflow checks, exit before any run, every id a named ASan+UBSan test plus the real-exit-status assertion) and T-01-41 (`ctest -N` diff, `--no-tests=error`, skip-text scan, control adds an uninventoried name) are implemented as planned.

## Notes for later plans

- 01-07 poison probe: replay prints `progress.scratch_*` from the seed; a different seed in the recording changes only those fields. `consumer/replay.c` needs no change for the probe.
- 01-08/01-12 can reuse `rec_sha256` and the parser from `consumer/recording.c` (the fuzz row `fuzz-recording-parser` is still `planned`; `rec_parse(buf, len, out)` is the entry point).
- The runner's worktree is `dirty` during development, as in 01-04; the build id in the consumer output is the tree hash prefix.

## Self-Check: PASSED

- Created files all present: `consumer/recording.h`, `consumer/recording.c`, `consumer/replay.c`, `consumer/tests/bad-recordings.sh`, `fixtures/l0/good.xkqr`, `checks/l0-replay.sh`, `checks/consumer-ctest.sh`, `checks/tests.expected`.
- Commits ad04c58 and b65343c are ancestors of HEAD (`git log` shows both on `worktree-agent-a55e65118663a242e`).
- `scripts/check.sh --lane required` passes 7/7 with 7 controls; `build/` is git-ignored and is removed before return.
