---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "01"
subsystem: consumer-runner
tags: [c17, cmake, headless, raw-output, installed-package]
requires:
  - phase: 03-s0-vertical-slice
    provides: original S0 diagnostic, recording parser, semantic assertions, and bounded profile record
provides:
  - installed xkq-run using the existing replay parser and xkq facade
  - separate progress, raw video, raw audio, descriptor, and completion files
  - failure, interruption, overwrite, concurrency, repeatability, and installed-artifact checks
  - required inventory row and installed-runner documentation
affects: [04-headless-runner-and-installed-artifact-proof, checks, consumer]
actuals:
  tokens: 15498
  tasks: 3
  commits: 7
tech-stack:
  added: []
  patterns: [single-parser installed consumer, completion-last staged output, same-run receipt validation]
key-files:
  created: [docs/runner.md]
  modified: [CMakeLists.txt, checks/build-relocate.sh, checks/inventory.ids, checks/inventory.tsv, checks/runner-output.sh, consumer/CMakeLists.txt, consumer/replay.c, docs/checks.md]
key-decisions:
  - "The installed runner shares replay.c, recording.c, expect.c, sha256.c, and the existing facade with xkq-replay."
  - "Canonical runner checks reuse package and fixture prerequisites only with a matching run receipt, source tree, producer rows, and required artifacts."
  - "Raw-file hashes and replay repeatability digests remain separate; neither is an accuracy or rights claim."
patterns-established:
  - "Publish run.manifest last, after semantic PASS and successful stream writes and closes."
  - "Keep test-only I/O fault injection out of the installed executable."
requirements-completed: [RUN-01, RUN-03]
coverage:
  - id: D1
    description: "The moved installed runner consumes the original S0 recording, asserts the guest result, and emits separate observations."
    requirement: RUN-01
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-schema-fixed /bin/bash checks/runner-output.sh --happy-path"
        status: pass
    human_judgment: false
  - id: D2
    description: "Output failures and competing writers cannot publish incomplete success evidence."
    requirement: RUN-03
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-schema-fixed /bin/bash checks/runner-output.sh --selftest"
        status: pass
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-schema-fixed /bin/bash checks/runner-output.sh --control (expected runner.output failure after clean twin passes)"
        status: pass
    human_judgment: false
  - id: D3
    description: "The installed-runner check is part of the append-only required inventory and has CLI/output documentation."
    verification:
      - kind: unit
        ref: "/bin/bash checks/inventory-lint.sh"
        status: pass
      - kind: unit
        ref: "/bin/bash checks/claim-lint.sh"
        status: pass
    human_judgment: false
metrics:
  duration: 96min
  completed: 2026-11-12
  commits: 7
  plan_head_before: 77849a07406c191b813e49272908d0fc15701ad6
  plan_head_after: 0ff93dfea9236e9fd686f98d28a27f9cb5f93fb6
status: complete
---

# Phase 4 Plan 1: Installed Headless Runner and Raw Observation Proof Summary

**The moved `xkq-run` reuses the existing replay path, asserts an original S0 run, and publishes header-aligned observations.**

## Performance

- **Duration:** 96 minutes, measured from the plan start recorded in `STATE.md` through the audio descriptor regression retest and validation updates.
- **Started:** 2026-11-12T05:44:24Z
- **Completed:** 2026-11-12T07:20:44Z
- **Tasks:** 3
- **Files modified:** 9

## Accomplishments

- Installed `xkq-run` from the same parser, expectation and SHA-256 sources as `xkq-replay`, linked to the same xkq facade. The moved runner reads the installed SHA startup vectors and a matching installed profile/G4 record.
- After semantic guest PASS, the runner publishes `progress.tsv`, `video.raw`, `audio.s16le`, `streams.tsv`, and then `run.manifest`. Raw file hashes are separate from the replay repeatability digests.
- Added isolated output ownership and failure controls for open, short write, flush, close, offset overflow, cleanup, interruption, existing paths, symlinks, repeat runs, and concurrent writers.
- Registered the 180-second `runner-output` required row immediately before the final `identity-validate` required row, and documented the installed CLI and output contract.
- Corrected audio descriptor rows to match all 21 `streams.tsv` header columns; the schema-aware check now verifies every row width and reads audio format by its named column.

## Verification

- `CHECK_OUT=build/check/phase04-runner /bin/bash checks/runner-output.sh --happy-path` passed against the moved installed executable. It observed one semantic guest PASS, 74 progress rows, one 114,688-byte video frame, 596 bytes of counted-silence S16LE stereo, and separate descriptor offsets.
- `CHECK_OUT=build/check/phase04-runner /bin/bash checks/runner-output.sh --selftest` passed the fresh-output and negative-control checks, including exact byte-for-byte repeat output and one-owner concurrency.
- The schema-aware pre-fix check failed after the semantic guest PASS with header width 21 and 74 audio rows of width 22. The evidence is `build/evidence/phase04-runner/audio-schema-red.log`; it records the actual `74 1 74 0 21 22 74 1` result.
- After the fix, `CHECK_OUT=build/check/phase04-schema-fixed /bin/bash checks/runner-output.sh --selftest` and `--happy-path` passed. Every descriptor row has 21 fields; all 74 audio rows place format 1, 32000 Hz, two channels, and sample counts under the correct header names. The installed format value is checked against `XKQ_AUDIO_FORMAT_S16LE_STEREO` in the public header.
- Raw-file SHA-256 values for progress/video/audio stayed `a804e00804806b59f2190d5b1eced739dd02cd914b7a08218697babac0b53d5b`, `236a0beee81016fff117933bb6c7edfde3d37a223efc339110b65e0cf6f8fbc5`, and `1d6abd4f83637b8431cc34623aa7c24f1e6e313c8e4b26bac9a429e4825634f3`. The distinct replay observation digests stayed `ca144a13780d1cbb6012564684b641d4877a739735bc7d3710783867999b9bd1`, `53d6b099bf85d13db55314b7f762a1d2b0bb5c4ba83b303c3e2856cc907466b8`, and `6bbfbc0ab7d60c58c46159b42e79d7bae8440696b03d81358621dd6e22cd1ca7`.
- `streams.tsv` raw-file SHA-256 changed from `44ec866d8cf8c3b110b990b940d99ce5b90d581fbddff88f85eb3380fd8b459a` to `a17c5b3332b9506e0a70aa8c4b4307181e18e4c8464313015c475d2904f37fb6`. The manifest build ID changed from `cf376ec4b4074061` to `acf1570d67ad0821` for the source edit; profile `s0-ntsc-lorom`, seed `0123456789abcdef`, and semantic verdict `PASS` stayed the same.
- `CHECK_OUT=build/check/phase04-schema-fixed /bin/bash checks/runner-output.sh --control` passed its clean twin, removed `run.manifest` from a copy, and returned the expected `FAIL-REASON: runner.output control detected missing completion manifest`.
- `bash -n checks/runner-output.sh`, `git diff --check`, `checks/inventory-lint.sh`, and `checks/claim-lint.sh` passed.
- `checks/check-rights.sh --history` reported four exact historical false-positive dispositions and no current findings. Its ROM-header control failed with `rights.rom-header` as expected; all 35 rights-detector cases passed.
- Task 1 RED evidence is in `build/evidence/phase04-runner/task1-red.json`, `.tap`, and `.exit`. The named TAP target reached the real S0 guest PASS, then failed specifically because installed raw-output files did not yet exist. `gsd_run check tdd-red-evidence ... --raw` returned `RED_EVIDENCE_OK` after semantic inspection.

## Task Commits

1. **Task 1 RED:** `7ec6605` — `test(04-01): add failing assertion for installed raw outputs`
2. **Task 1 GREEN:** `3a8aa13` — `feat(04-01): implement installed headless runner and raw observations`
3. **Task 2:** `e347d8c` — `feat(04-01): verify output failures and exclusive ownership`
4. **Task 3:** `bcbf18c` — `feat(04-01): register and document installed runner`
5. **Audio schema RED:** `cf5b798` — `test(04-01): check stream descriptors against header`
6. **Audio schema GREEN:** `0ff93df` — `fix(04-01): align audio descriptor columns`

The original planning metadata commit was `cc439fc`; this summary and validation record this later correction.

## Files Created/Modified

- `CMakeLists.txt`, `consumer/CMakeLists.txt` — deterministic build identity and installed runner target/resources.
- `consumer/replay.c` — shared runner path, transactional observations, manifest-last publication, and accurate CLI usage.
- `checks/build-relocate.sh` — passes the run-bound build ID through package builds.
- `checks/runner-output.sh` — moved-install happy path, controls, and current-run/tree receipt checks.
- `checks/inventory.tsv`, `checks/inventory.ids` — required runner check registration and append-only ID.
- `docs/checks.md`, `docs/runner.md` — inventory integration and user-facing runner/schema documentation.

## Decisions Made

- Kept one replay parser and one core/facade route; `xkq-replay` remains compatible.
- Same-run prerequisite reuse is allowed only when the receipt, current source tree, current producer rows, and required moved-package/fixture artifacts agree.
- Output names and manifest labels keep counted silence, unexecuted IPL, and model-not-qualified status explicit.

## Deviations from Plan

### Auto-fixed Issues

**1. Updated CLI help that omitted the new installed output options.**
- **Found during:** Task 3 documentation.
- **Issue:** The usage text named only `xkq-replay` and omitted `--output-dir` and `--profile-record`, making the installed command undiscoverable from its own usage output.
- **Fix:** Listed both compatible command names and the paired output options.
- **Files modified:** `consumer/replay.c`.
- **Commit:** `bcbf18c`.

**2. [Rule 1 - Bug] Aligned audio descriptor columns with the public TSV header.**
- **Found during:** Post-commit integration review of Task 1 output.
- **Issue:** `streams.tsv` declared 21 columns, while each audio row emitted 22. The writer placed format at column 14 instead of the declared `format` column 9; the earlier checker repeated the same shifted assumptions.
- **Fix:** Emit placeholders in columns 6–8 and 10–11, then format/rate/channels/samples in columns 9/12/13/14. The checker now derives columns from the header, checks every row width, and verifies format against the public S16LE stereo constant. The zero-length append probe was updated to the corrected schema.
- **Files modified:** `consumer/replay.c`, `checks/runner-output.sh`.
- **RED/GREEN commits:** `cf5b798`, `0ff93df`.

## TDD Gate Compliance

- **Task 1:** RED and GREEN commits are present. The RED target reached an actual guest PASS and failed on the planned absence of installed raw-output files; the evidence classifier returned `RED_EVIDENCE_OK`. The moved installed runner later passed the same positive behavior.
- **Task 2:** No separate valid RED commit was produced. Task 1 had already implemented the production failure behavior, while Task 2 added test-only fault injection and stronger checks. An attempted control that did not apply an output fault was discarded and is not counted as RED. The real missing-manifest control applies the fault to a clean copied output and detects it; the clean twin passes. This remains a TDD process gap for Task 2's coverage additions, not a fabricated implementation regression.
- **Audio descriptor correction:** The header-aware regression test failed on the real pre-fix 21-versus-22-field output, then passed after `0ff93df` corrected the writer. This is source-backed RED/GREEN evidence for the post-plan defect correction.

## Scope and Remaining Gates

Only plan-scoped builds and focused checks ran. The full required lane, scheduled CPU vectors, mutant suite, benchmark/throughput/profiling work, and hosted checks were not run. Their existing stops remain in effect, including the 319.13-second result over the 240-second loaded target. G1/G5 and the pending audio interpretation remain unchanged. This plan makes no hardware, waveform/audio-accuracy, ABI, release, or phase-completion claim.

## Self-Check: PASSED

The summary exists; all six task commits and the earlier metadata commit are ancestors of `main`, and the measured ledger range contains seven commits.
