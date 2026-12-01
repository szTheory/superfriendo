# DAG row scheduler for the required lane: design note and simulation

Status: PROTOTYPE and proposal only. Nothing here is wired into `scripts/check.sh`. Changing canonical behaviour needs owner approval of Q1. All times below are SIMULATED from logged row durations, not measured.

## 1. Summary and results

Input: `build/evidence/phase4-runtime-9038d34eca83/required.log` (the owner-approved run of 2026-11-13: 397.66s wall, 41 of 42 rows passed, `identity-validate` failed at 1s). The log has durations for all 42 required rows; row durations sum to 396s (41 PASS rows = 395s plus the 1s failing row), so the gap to the 397.66s wall time is 1.66s of runner overhead. No rows were excluded. (This is not the 04-09 window log, `phase4-runtime-e9b43808e85a`, whose 26/42 rows ran under load 21 and included timeouts; durations from that run are not representative of idle cost.)

Model: list scheduling in inventory order, N workers, a global cap of 4 build-job weight units (core-mutants 4, core-purity-mutations 4, build-relocate 4, identity-determinism 2, every other row 1; a row with weight w starts only if running weights + w <= 4). Edges are in `scripts/tests/dag-sim.edges.tsv`.

| Workers | Simulated lane wall time | Notes |
|---------|--------------------------|-------|
| 1 | 396s | reproduces the logged row-duration sum exactly (logged wall 397.66s) |
| 2 | 264s | |
| 3 | 222s | |
| 4 | 207s | critical path chain includes check-rights 50s, identity-determinism 17s, core-purity-mutations 17s, build-relocate 10s, core-mutants 87s, then the S0 tail s0-replay 12s, runner-output 9s, claim-check, identity-validate |

Honest reading:
- The 150s idle target is LIKELY MISSED by this scheduler under the stated cap: best case 207s at 4 workers, 57s (38%) over; 222s at 3 workers, 72s over. The earlier hope of about 170-200s is not reached; 207s is just above that band.
- The 240s loaded target is met in simulation only at 4 workers (207s) and 3 workers (222s), with 33s and 18s of headroom, and only if timings do not inflate under load. Loaded rows are known to inflate (the 04-09 window ran 555.93s under load 21), so this is not evidence the loaded target would hold.
- The binding constraint is the cap: core-mutants has weight 4, so it runs exclusively for 87s. As a sensitivity only, with the cap removed (no weights) the simulation gives 204s / 155s / 140s at 2 / 3 / 4 workers and 108s at 8 workers. That shows the cap, not worker count, drives the 4-worker result, and that 150s would be reachable only with at least 3 workers AND a looser cap. Whether the cap is needed is a hypothesis to be measured, not assumed (section 6). This note does not recommend lifting any target or adding resources.
- Simulated numbers assume row durations stay equal when rows overlap, which is not guaranteed (section 6).

## 2. Derived edges

Source of truth: `scripts/tests/dag-sim.edges.tsv` (each row carries a file:line citation). Producers: `gen-l0-repro` (`fixtures/diag-l0.bin`, checks/gen-l0-repro.sh:5,63), `s0-source` (`fixtures/s0-source/run-a`, checks/s0-source.sh:68), `build-relocate` (consumer-build, prefix-plain, prefix-moved; needs gen-l0-repro checks/build-relocate.sh:52 and s0-source :163), `s0-replay` (writes `s0-run-evidence.tsv`, checks/s0-replay.sh:729-730; needs gen-l0-repro, build-relocate, s0-source :39).

| Row | Depends on | Status |
|-----|-----------|--------|
| build-relocate | gen-l0-repro, s0-source | confirmed |
| consumer-ctest | build-relocate, gen-l0-repro, s0-source | confirmed (consumer-ctest.sh:35-48) |
| l0-replay, l0-controls, seed-determinism | build-relocate, gen-l0-repro | confirmed |
| refusal-twin, alloc-injection | build-relocate, gen-l0-repro | confirmed |
| sha256-vectors | build-relocate | confirmed |
| check-names | build-relocate, gen-l0-repro | confirmed (check-names.sh:130,227,257) |
| core-tests, core-mutants | s0-source | confirmed via ensure_s0_fixtures; it regenerates the images when missing, so the edge also prevents two writers racing on `fixtures/s0-source/run-a` |
| s0-replay | gen-l0-repro, build-relocate, s0-source | confirmed |
| audio-observer | build-relocate | confirmed (audio-observer.sh:111-123; falls back to rebuilding producers if the current row is absent) |
| runner-output | gen-l0-repro, build-relocate, s0-source, s0-replay | confirmed (runner-output.sh:48-49; also has a fallback that re-runs producers :144-167) |
| poison-differential | gen-l0-repro | extra edge found; it builds its own CHECK_OUT/poison |
| s0-profile | s0-source | UNVERIFIED: the owner listed it as a reader, but checks/s0-profile.sh reads only the profile file; kept as present (conservative) |
| claim-check | every other row | UNVERIFIED as stated: claims need a PASS record in this run for each cited row (claim-check.sh:8-9); treated as depending on all rows |
| identity-validate | every other row | treated as last: reads `s0-run-evidence.tsv` (identity-validate.sh:181,237) and results |

Fallback caveat: audio-observer and runner-output re-run producers themselves when `current_row_pass` is false. Under a parallel scheduler a missing producer must be an explicit BLOCKED result, not an implicit rebuild into shared CHECK_OUT paths (section 6).

## 3. Design

### 3.1 Per-row state
Each row runs in its own temp work directory with its own MARK file and watchdog state; no shared MARK variable (today `run_row` in scripts/lib/run-row.sh uses the globals MARK, CHILD, WD, RC, TIMEDOUT, which serial execution makes safe). The per-row timeout watchdog is keyed to the unchanged inventory `timeout_s`, and the control phase of each row stays with that row.

### 3.2 Single-writer results.tsv
Workers write per-row result files. One collector appends to `results.tsv` in inventory order, only when every earlier row has a result, so the file is byte-identical to the serial format.

### 3.3 `--workers 1` falls back to the serial path
`--workers 1` (and the default) executes the existing serial code path unchanged. Proposed byte-identity test, not implemented here: run both paths on a deterministic stub inventory and compare `results.tsv`, the log and the exit status byte for byte, excluding only the timing columns, which the test normalises.

### 3.4 Blocked, not skipped
A dependent of a failed or not-passed producer is reported `BLOCKED by <id>` with a non-pass verdict. It is never silently skipped or counted as PASS, and the overall exit stays failing. Row counts in the final line distinguish pass, fail and blocked.

### 3.5 Evidence contracts to preserve
- checks/ci-workflow.sh row-order check (`evidence.row-order-or-id`, near line 327) requires row ids in inventory order, so the collector emits in inventory order regardless of finish order (the simulator prints the result order as inventory order).
- `current_row_pass` producers and CHECK_OUT paths must complete before any reader starts; the readers use the same-run PASS record in CHECK_RESULTS.
- The CHECK_RESULTS, CHECK_RUN_ID and CHECK_INVENTORY environment contract, tree identity and `--require-clean` are unchanged.

## 4. Risks
- Shared CHECK_OUT writers: rows that write the same work paths (for example regenerating `fixtures/s0-source/run-a` through ensure_s0_fixtures, or rebuilding consumer-build from audio-observer) would race. The edges above serialise the known cases; unknown writers are the open risk and need a per-row write-set audit.
- Non-additive timings: parallel rows contend for CPU, disk and memory, so the simulated 207s may be higher in practice. The 18-CPU host at load 7.75 produced the logged serial numbers; a 4-way parallel run changes that.
- The 4-unit build-job cap is a hypothesis. It is the dominant term in the simulation, and it can be validated or relaxed only by measurement inside an owner-authorized window.

## 5. Owner approval needed (Q1) and what was NOT done
Needs owner approval: any change to scripts/check.sh behaviour, adding worker concurrency to the canonical command, any measured run to validate the cap or the timings, and any decision about the 150s/240s targets.

Not done: no required lane, throughput or hosted run; no scripts/check.sh edit; no change to timeouts, targets or `.github/workflows/required.yml`; no install; `scripts/phase4-runtime.sh` was run only with the read-only `--plan-check`. The simulator is `scripts/tests/dag-sim.py`; its results are in `build/evidence/261201-l8w/dag-sim.{tsv,txt}` (git-ignored).
