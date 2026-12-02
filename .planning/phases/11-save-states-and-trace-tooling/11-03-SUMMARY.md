---
phase: 11-save-states-and-trace-tooling
plan: "03"
subsystem: runner
tags: [snapshot, resume, sidecar, round-trip, chunk-boundary, controls]
requires:
  - phase: 11-02
    provides: validated staged xkq_restore, xkq_snapshot, installed contract cases
provides:
  - docs/identifiers.tsv row snapshot_sidecar_format (xkq-snapshot-sidecar-v1), committed alone before any use
  - xkq-run and xkq-replay options --snapshot-at N|end, --snapshot-out FILE (repeatable pairs, at most four) and --resume FILE, S0 only
  - consumer/replay_grid.h shared chunk and lookahead constants; expect_seed_resumed in consumer/expect.c
  - docs/runner.md accumulator table (derived or stored), sidecar format and resume refusal ids, written before the code
  - required row snapshot-roundtrip (checks/snapshot-roundtrip.sh) with four capture points and five controls
affects: [11-06, 11-07, 11-08]
tech-stack:
  added: []
  patterns:
    - "capture only at progress-row (chunk) boundaries of the runner grid; the sidecar is the identity carrier, CRC-32C is accident protection only"
    - "resume gates (sidecar, profile, content, recording, snapshot sha256) all run before xkq_restore and before any output directory exists"
    - "omitted-field control: plant the omission on BOTH write and read side of a copy of the core and require a stream-content comparison to fail"
key-files:
  created:
    - consumer/replay_grid.h
    - checks/snapshot-roundtrip.sh
  modified:
    - consumer/replay.c
    - consumer/expect.c
    - consumer/expect.h
    - docs/runner.md
    - docs/identifiers.tsv
    - docs/checks.md
    - checks/inventory.tsv
    - checks/inventory.ids
    - checks/dag.tsv
    - checks/lane-budget.tsv
decisions:
  - "Accumulators: p, prev_frames, video_frames, audio_samples, audio_bytes, the boundary samples and the observed boundary samples are DERIVED from the restore output; audio_chunks (= progress row index), next_event and audio_boundary_clock are STORED in the sidecar and range-checked after the restore"
  - "A fourth capture point (after100, after the first frame) was added to the plan's three because a nonzero audio_boundary_clock is otherwise never exercised"
  - "`--snapshot-at end` names the position after the last chunk (the straight-through run does not know its chunk count in advance); numbered values the run never reaches are REFUSED: snapshot.at-range"
  - "In the lane a non-current prerequisite is an ENV exit (no rebuild over files other rows read); only a standalone run rebuilds, so the dag weight is 1"
metrics:
  completed: 2026-12-02
status: complete
plan_head_before: f56413e
plan_head_after: 1053ed7e2c0f3ce4095c9a56313da4fbcbc3cf6b
actuals:
  tokens: 21000
  tasks: 3
  commits: 5
---

# Phase 11 Plan 03: Runner snapshot capture, resume and the round-trip row Summary

The runner can now stop at a chunk boundary and resume from the snapshot, and the required row `snapshot-roundtrip` proves that snapshot plus resumed remainder equals straight-through replay in final snapshot, progress rows, video bytes, audio bytes and guest verdict at four payload-proven capture points, with five controls that each fail for their own reason; the lane passes 50/50 in 103.55 s idle.

## What was built

- **Registry first (c0ee121, alone):** `snapshot_sidecar_format` = `xkq-snapshot-sidecar-v1`; `check-names` passed; the identifier first appears in the runner commit 2f0ad60.
- **Accumulator table before the code (docs/runner.md):** every local of the run loop that survives a chunk, with its source on resume (derived from `xkq_restore`'s progress output or stored in the sidecar) and its cross-check. Only three are stored (`chunk_index`, `next_event`, `audio_boundary_clock`); `audio_boundary_samples` is the audio oracle at the stored clock and `audio_observed_boundary_samples` equals it (the loop proves that equality at every frame boundary).
- **Runner (consumer/replay.c, 2f0ad60):** options and a strict sidecar parser (format id, seven keys in order, final newline, lowercase hex, no leading zeros); `snap_capture` writes the 528476-byte snapshot first and the sidecar second, each through a `.stage` file and a rename; the hook runs at the end of the chunk iteration after every per-chunk accumulator and stream update, and once more right after a restore (idempotence snapshot) and after the loop for `end`. Resume checks sidecar, profile, content, recording and snapshot SHA-256 before `xkq_restore`, then range-checks `next_event` (at most 16 above `events_applied`, last queued event not later than the clock plus 1364 plus 256) and `audio_boundary_clock` after it. A resumed manifest carries `resumed_from_snapshot_sha256`, `resume_chunk_index` and `replay_digest_scope=tail-after-resume` only; a plain run's manifest is unchanged (`runner-output`, `s0-replay`, `wasm-replay --plan-check` pass).
- **`consumer/replay_grid.h`:** `S0_ADVANCE_CHUNK` and `S0_INPUT_LOOKAHEAD` defined once for the runner and the future trace mode.
- **`expect_seed_resumed`:** the expectation observer keeps its own frame, chunk and sample totals; without seeding the first resumed audio chunk failed `s0.audio-index` (found by the tracer run).
- **Row `snapshot-roundtrip` (a941306):** four capture points, each with its property read from the snapshot payload at the offsets of `consumer/state_layout.h` (cross-checked against the `SNAP_O_*` macros by the preflight): `dma20` (DMA active), `mid60` (frames unchanged, DMA idle, INIDISP 0x0F), `queued1` (input queued and unapplied, audio counted), `after100` (frame completed, `audio_boundary_clock` = 98801). Six comparisons per point (final snapshot, idempotence snapshot, progress tail, audio and video tails derived from the straight-through run, final stdout lines, guest-report assertions) plus a perturbation check (the run without capture options has byte-identical streams and equal digests).
- **Controls:** `omitted-field` (INIDISP invisible on both write and read side in a rebuilt core and facade linked with the lane's own sanitized consumer objects: only `final-snapshot` and `video-bytes` differ, the progress rows and audio counts are equal), `wrong-content` (runner gate, then core `snapshot.content` behind a forged sidecar), `flipped-bytes` (five regions: `resume.snapshot-sha256`, then `snapshot.crc`), `recording-mismatch` (changed event time and a tail-only trailing event: `resume.recording-sha256`, no output directory created), `capture-point-empty`. A clean baseline comparison runs first; the control ends with exactly `FAIL-REASON: snapshot.roundtrip-differs` (exit 1).

## Wrong-expectation probes (by hand, not committed)

Boundary clock expected 98802 instead of 98801: the `after100` property check failed with `snapshot.capture-point-empty` (the run stopped there). `manual_input == 0x0a53`: the straight-through run itself failed `s0.assertions`, so the semantic expectation is live. The `omitted-field` control passes as a control only because the planted file changed (exactly-once substitution, else `ENV:`/`snapshot.control-misapplied`).

## Lane record

| Item | Value |
|------|-------|
| Own row, in-lane shape (prerequisites reused), three runs each | run 1.93, 1.94, 1.97 s; control 3.95, 4.00, 4.03 s (load 3.4 to 5.3) |
| Candidate | 51f3f62 clean tree, `build/check` moved aside to `build/check-aside-11-03` |
| Final run | PASS 50/50 required, 50 controls, run 20261202T222739Z-6954; `BUDGET plan=11-03 real=103.55 load1=4.30 ncpu=18 mode=idle ceiling=150 verdict=ok` |
| Slowest rows | core-mutants 58, check-rights 25, core-tests 24, poison-differential 13, checker-selftest 12; snapshot-roundtrip 7, s0-replay 9, runner-output 6 |
| Idle re-measure | yes: load1 4.30 against the idle line of 9, the first idle figure of the phase |
| Attributed delta against B0 (102.82 s idle) | row +7 s, core-tests +4 (20 to 24), core-mutants -3 (61 to 58) |
| RUNNING TOTAL after 11-03 | 8 s of 40 s idle; conservative upper bound keeping the loaded 11-02 figure: 26 s of 40 s |

Decision: the row stays `required` (its own run plus control is 6 s, far below the 25 s line); timeout stays 60 s (four times the slower measurement is 16 s). Plan 11-08 may cite it as required-lane evidence for the four points only. No ceiling or timeout was edited.

## Deviations from Plan

**1. [Rule 2 - Missing critical] `expect_seed_resumed`.** The expectation observer counts audio chunks itself; a resumed run failed `s0.audio-index` until its totals were seeded from the restore output and sidecar. Added to `consumer/expect.c`/`.h` (commit 2f0ad60); the accumulator table lists it.

**2. [Plan extension] Fourth capture point `after100`.** Added because `audio_boundary_clock` is zero at the plan's three points; it costs about 1 s.

**3. [Plan shape] `--snapshot-at end`.** The plan's "final snapshot at LAST" needs the chunk count, which a run only learns at its end; the documented value `end` takes it after the last chunk.

**4. [Plan shape] Queued-input capture uses a dedicated recording (event at 1619, end 90000).** The existing pad-lookahead recording (event at 1365) has its event applied inside chunk 1 (chunk 1 ends at 1400), so no snapshot of it holds queued input; the payload property failed first and drove the hand re-derivation recorded in the script header.

**5. [Plan shape] Flip control ids.** The shell cannot recompute CRC-32C, so all five flips predict `snapshot.crc` (CRC-32C covers header and payload); flips that keep a valid CRC stay in the installed contract case `restore-flip-regions`.

**6. [Bookkeeping] STATE.md/REQUIREMENTS.md.** STA-01 had been marked complete by 11-02; it is Pending again until Phase 11 closes. STATE.md's phase-10 style position block was replaced so `state.advance-plan` can parse it (`Current Plan: N of M`, `Total Plans in Phase`).

## Not tested (stated)

Audio and ring contents (the diagnostic guests send no APU traffic: the audio comparison proves counts, not waveform); a resume across builds or versions (refused only); the WASI round trip (no window is approved; nothing here runs WASM); snapshot after a faulted machine; resume at an arbitrary clock (refused by design); CRC-forged flips from the shell (covered in the contract case); hardware, accuracy or compatibility claims. Recorded in `docs/checks.md` and `docs/runner.md`.

## Known Stubs

None.

## Threat Flags

None beyond the plan's register: T-11-09 to T-11-12 are mitigated (identity gates before restore with both layers proven by controls, stream-equality plus the omitted-field plant, grid shared and capture only at chunk boundaries, sidecar holds hashes and counters only). The runner now reads and writes snapshot and sidecar files named on the command line; destinations must not exist (`snapshot.destination`), writes go through a stage file and rename.

## Notes for 11-04 and later

- 11-04 (mutants): `consumer/replay.c` is outside `c/**`, so none of the new code is reachable by `core-mutants`; the round-trip row's `omitted-field` plant is the stream-level guard. The core was not touched by this plan, so the mutant count is still 77 of 80.
- 11-06 (trace): include `consumer/replay_grid.h`; the chunk/queue grid and `snapshot payload` offsets (`consumer/state_layout.h` plus the `SNAP_O_*` macros) are available; the preflight of `checks/snapshot-roundtrip.sh` shows how to cross-check them.
- 11-07 (diff tool): field-offset lookup is by section base plus word position (script header); reuse the same cross-check.
- 11-08 (claims): cite `snapshot-roundtrip` for the four points and say the audio comparison is counts only; the WASI half is not run. Do not cite the `--control` scenarios as hardware evidence.
- Budget: 8 s idle used of 40 s (26 s conservative). `core-mutants` is back at 58 s idle after the job-bound change; every new core case still costs about 1 s of sweep wall at 8 jobs.

## Self-Check: PASSED

Commits c0ee121, 2f0ad60, a941306, 51f3f62 and the docs record commit are ancestors of HEAD; `consumer/replay_grid.h` and `checks/snapshot-roundtrip.sh` exist; claim-lint, inventory-lint, bash32-compat, check-names, check-rights --history, claims-report --check, lane-accounting and facade-imports pass; the lane passed 50/50.
