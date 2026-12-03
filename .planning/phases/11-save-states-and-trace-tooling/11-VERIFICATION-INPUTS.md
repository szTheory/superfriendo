# Phase 11 Verification Inputs (plan 11-08)

For the phase verifier. A plan artifact, not a verdict. Every value below was read from run logs and git on 2026-12-03 (UTC), not from memory; where a value is hand-argued or unmeasured it says so.
Mirrors `docs/checks.md` ("Phase 11 local lane windows", "Phase 11 final lane, cumulative accounting and budget verdict"); the two must agree.

## 1. Candidates, lane windows, counts

| Item | Value |
|------|-------|
| Plan 11-08 start (HEAD before the plan) | `9e40ca9` (ledger `plan_head_before`) |
| Claims commit | `671a8fd` (two claims, regenerated report, requirement pointers) |
| WASI mode and printer commit | `e83c13f` |
| Candidate X (required lane, standalone sweeps and fuzz) | `ee6314c`, tree clean, tree sha256 prefix `1bd55ce7cc491f6b` in the lane identity; contains the `11-08 150 240` lane-budget row |
| Candidate Y (documentation of the lane record) | `ea2504ba3d39a5f8b9ef8b68fb46f7bb96e8bac8`; `git diff --name-only X Y` lists `docs/checks.md` only |
| Exclusion clone | built from Y, one commit `6c65b09`; brief `11-VERIFIER-BRIEF.md` (this directory) |
| Required lane at X | `CHECK RESULT: PASS (52/52 required, 52 controls, lane=required) run=20261203T003029Z-18736`; `BUDGET plan=11-08 real=135.42 load1=5.11 ncpu=18 mode=idle ceiling=150 verdict=ok`; user 546.14 s, sys 186.35 s |
| Slowest rows (own `SLOWEST` line) | core-mutants 75 s, check-rights 31 s, core-tests 27 s, poison-differential 16 s, checker-selftest 14 s |
| New or grown rows in that run | core-tests 27 s (B0 20), core-mutants 75 s (B0 61), snapshot-roundtrip 8 s, trace-determinism 11 s, trace-diff 8 s, consumer-ctest 7 s, s0-replay 10 s, runner-output 7 s, claims-report 4 s, claim-check 0 s |
| B0 | plan 10-05 at 771c2c3: 102.82 s at load 5.21 (idle); core-mutants 61 s, core-tests 20 s |
| Wall delta against B0 | +32.6 s (budget: +40 s idle by the orchestrator ruling, wall-clock; 7.4 s remain) |
| Sum of attributed row deltas (conservative, not the budget measure) | 48 s (core-tests +7, core-mutants +14, snapshot-roundtrip 8, trace-determinism 11, trace-diff 8) |
| Ceilings | 150 s idle, 240 s loaded: not raised; this run is inside both |
| Mutant sweep (standalone at X) | `core-mutants: 91 mutant(s) each detected by exactly its declared cases` plus the `none` control, 69.9 s real (the DEV2-M7 ceiling of 91 is reached: no room for another c/** mutant without a new ruling) |
| core-tests | 225 cases match `checks/core-tests.expected` (24 are `snap.*` or `trace.*`), none skipped |
| consumer-ctest | `100% tests passed out of 66` |
| Required rows | 52 (inventory rows with lane `required`) |
| Snapshot fuzz (scheduled row, NOT cited by any claim) | `FUZZ-OK snap seed=20261202 iters=2000 accepted=664 refused=1336 outcome_digest=70e13235ffda3525`, corpus 44 checks, 24.6 s; control `FAIL-REASON: fuzz.planted-oob` exit 1, 34.3 s |
| Recording fuzz (scheduled row, not cited) | rec 300000 (3edec295217dae22), header 60000 (bfc58eb94df8815a), facade 8000 (43278b4880f8a9dc), 18.6 s; control `FAIL-REASON: fuzz.planted-oob`, 21.1 s |
| Lints at X | claim-lint, inventory-lint, bash32-compat, check-names, facade-imports PASS; `check-rights --history` `RIGHTS clean files=685 blobs=1694`; `claims-report --check` 15 sections match |
| Per-plan wall deltas against B0 | 11-01 +13.10 (idle), 11-02 +25.92 (loaded: not an idle figure), 11-03 +0.73, 11-04 +11.05, 11-05 +8.89, 11-06 +26.57, 11-07 +29.78, 11-08 +32.60 |
| Load honesty | 11-07 run 2 of the same code measured 152.97 s at load 6.54 rising to 10.75 (desktop activity) and is recorded as over the idle ceiling and NOT claimed as idle; the lane is sensitive to desktop load |

Logs of the 11-08 runs (git-ignored): `build/p11-08/lane.log`, `mutants.log`, `fuzz-snap*.log`, `fuzz-rec*.log`, `final.status`; lane results `build/check/20261203T003029Z-18736/` (moved later into an aside directory if another run starts).
The native rehearsal runs are `build/p11-08/rehearsal-1.log` and `rehearsal-2.log` (rehearsal 2 with a PATH that lacks wasmtime).

## 2. Evidence map per criterion

**STA-01 (snapshot, native).**

| Criterion | Where | Check or command |
|-----------|-------|------------------|
| Format, header, CRC-32C, section table, size pin | `c/core/snap.inc`, `include/xkq/xkq.h`, `docs/checks.md` "Phase 11 snapshot format", registry rows `save_magic`, `save_ext`, `snapshot_format`, `digest_domain_state` in `docs/identifiers.tsv` | `snap.header-canonical`, `snap.crc32c-vector`, `snap.size-pin`, `snap.layout-sum` in core-tests |
| Restore ladder (validate everything, then commit; refusal leaves state byte-identical) and range table | `snap_payload_check`, `snap_commit` in `c/core/snap.inc`; per-field range table in `docs/checks.md` | `snap.field-ranges`, `snap.refusal-leaves-state`, `snap.reserved-words`, `snap.fault-refused`, `snap.facade-fields`, `snap.used-machine-poison`, `snap.restore-used-machine` |
| Preflight differential (restore and `snes_events_preflight` cannot drift) | `c/core/sys.c`, `tests/core/snap_cases.h` | `snap.differential-preflight` |
| Facade contract cases (refusal ids, sizes, bounds, before-load, twin) | `c/facade/facade.c`, `consumer/tests/contract.c` | installed cases `snapshot-*`, `restore-*` (flip regions, wrong content, refusal twin, null rules, too small, size query, L0 unsupported), `trace-read-*`; row `consumer-ctest` (66 tests) and the S0 replay case list in `checks/inventory.tsv` |
| Runner capture and resume, sidecar, accumulator table | `consumer/replay.c`, `consumer/replay_grid.h`, `docs/runner.md` "Snapshot capture and resume" and the accumulator table, registry row `snapshot_sidecar_format` | `--snapshot-at N|end --snapshot-out FILE`, `--resume FILE`; refusal ids `resume.*`, `snapshot.*` |
| Round trip at four capture points, five controls | `checks/snapshot-roundtrip.sh` | row `snapshot-roundtrip` (required): `SNAPSHOT-ROUNDTRIP ok points=4 (dma20 mid60 queued1 after100)`; controls `omitted-field`, `wrong-content`, `flipped-bytes`, `recording-mismatch`, `capture-point-empty`, ending `FAIL-REASON: snapshot.roundtrip-differs` |
| Mutants | `checks/mutants.tsv` rows `snap-*` (12) and `trace-*` (2), sets hand-derived before the sweeps | `core-mutants`: 91 each detected by exactly its declared cases |
| Fuzz | `tests/fuzz/xkq_fuzz.c` target `snap`, `checks/fuzz-parsers.sh --target snapshot` | scheduled row `fuzz-snapshot-parser` (not cited) |
| Claim | `claims/state-snapshot-001.claim` (L0, diagnostic-only; cites `core-tests`, `core-mutants`, `consumer-ctest`, `snapshot-roundtrip`) | `claim-check` (PASS in the lane), `claim-lint`, `claims-report --check` |
| WASI half | `checks/wasm-replay.sh --snapshot-selftest` (never run), `--native-rehearsal` (run natively), `--plan-check`; `scripts/wasm-window-ask.sh` | owner window, not approved |

**DBG-01 (trace and diff, native).**

| Criterion | Where | Check or command |
|-----------|-------|------------------|
| Core read entry (production name, by ordinal, never marks) and counters | `xkq_core_snes_trace_read`, `xkq_core_snes_trace_counters` in `c/core/sys.c`; facade `xkq_trace_count`, `xkq_trace_read` | `trace.read-first-instruction`, `trace.read-window`, `trace.overflow-burst`, `trace.step-equivalence`, `trace.kind-relation`; `facade-imports` unchanged |
| Format `xkq-trace-v0`, step definition, kinds, cap, refusals | `docs/runner.md` "Trace mode", `consumer/trace.h`, registry row `trace_format` | `xkq-run --trace FILE --trace-cap N --trace-hash-every N` |
| Determinism and tie to the snapshot | `checks/trace-determinism.sh` | row `trace-determinism` (required): `steps=8783 chunks=82 hash_every=20`, nine checks; four planted trace writers each caught by their own check (`FAIL-REASON: trace.determinism-differs`) |
| Diff tool | `consumer/trace_diff.c` (`xkq-trace-diff`, registry row `trace_diff_binary`, not installed) | row `trace-diff` (required): 33 hand-written scenarios, control `FAIL-REASON: trace.diff-misses` |
| Tool mutants | `checks/trace-diff-mutants.tsv` (8, declared before the first sweep) | each fails exactly its declared scenario set inside the row |
| Claim | `claims/debug-trace-001.claim` (L0, diagnostic-only; cites `core-tests`, `consumer-ctest`, `trace-determinism`, `trace-diff`) | `claim-check`, `claim-lint`, `claims-report --check` |

## 3. Hand-derived versus generated expectations

Hand-derived (from guest source and specifications, before the code ran): the capture-point arithmetic in the header of `checks/snapshot-roundtrip.sh` (first frame inside chunk 73, DMA window 49152 clocks, chunk 60 mid-frame, queued input at clock 1619,
`audio_boundary_clock` 98801), the three round-trip semantic assertions (pad value 0x0a52); the trace anchor of steps 0 to 8 in `checks/trace-determinism.sh`; the 33 scenarios of `checks/trace-diff.sh` (the shifted-recording derivation: an event at 128 against 129
diverges at `step=5 clock=112 field=events a=1 b=0`; events at 130 and 131 give `SAME lines=16`); every mutant's declared case set in `checks/mutants.tsv` and `checks/trace-diff-mutants.tsv`; the claims' wording.
Generated or measured: the snapshot bytes and their hashes, the snapshot payload hash that the trace state hash must equal (an equality of two generated values: it ties the trace to the snapshot format, it does not validate either), the fuzz seeds and digests (repeatability observations, not coverage),
all lane and sweep timings.

## 4. Declared limits (quoted)

- State-snapshot claim, caveat first: "model-state restore of the diagnostic S0 machine only: the snapshot is taken at runner chunk boundaries only (four captured points), audible audio ring content is exercised only at core level (the diagnostic guests send no APU traffic, so the runner comparison proves sample counts of an all-zero stream), restoring a hardware save state or a battery file is not claimed, and the CRC-32C in the file is accidental-damage protection only (identity is carried by the SHA-256 of content and recording in the runner sidecar)".
- Trace claim, caveat first: "a trace step is one advance call and not an instruction (DMA bytes, block moves, WAI, STP and a frame boundary each end a call); traces are text of the model machine only; a one-clock shift of an event may not diverge in any step column (it shows in the next chunk-end state hash); a resumed run is not traced (refused); and no real-hardware trace comparison exists".
- Both claims: model self-consistency statements (L0), not hardware statements; the snapshot format id is `xkq-save-v1` with no cross-version promise (a mismatch is refused); snapshots at a non-chunk boundary are refused by design.
- `consumer/replay.c` (the runner capture, resume and trace writer, with `consumer/trace.h`) is guarded by the controls of `snapshot-roundtrip` and `trace-determinism`, not by mutants (the mutant table covers `c/**` only); `consumer/trace_diff.c` has its own 8 declared tool mutants inside `trace-diff`.
- Fuzz is seeded, not coverage-guided, and scheduled only: no claim cites it.
- Resumed runs report tail digests only (`replay_digest_scope=tail-after-resume`); whole-run digests of a resumed and a straight-through run are never compared.
- The diagnostic guests carry a zero audio ring; the audio comparison proves counts.
- The WASI half was not run: `checks/wasm-replay.sh --snapshot-selftest` has never executed its WASM path; the native rehearsal is "not a WASM run, no portability evidence"; the fuel consumption of the two WASI invocations is hand-argued and unmeasured; the Frog Hop scenario cannot be used (the runner refuses snapshot options together with `--workload-content-sha256`), so the window uses the S0 PASS guest with a printf-built recording.
- The ask printer and the rehearsal are not lane rows (rehearsal about 4 s with a native build; the printer self-test is not a row): they are guarded by the self-test run in plan 11-08 and by the independent verifier's probes.
- Mutant ceiling DEV2-M7 is reached at 91; a further `c/**` mutant needs a new ruling.

## 5. Open items as measured

- Required lane versus targets: 135.42 s at load 5.11 (idle) against 150 s; wall delta +32.6 s against +40 s; critical path core-mutants 75 s then check-rights 31 s and core-tests 27 s. Phase 12 and plan 11-09 have 7.4 s of wall budget left and must measure first.
- Independent verification (fresh-context verifier on the clone with `11-VERIFIER-BRIEF.md`): PENDING; plan 11-09 triages it.
- STA-01 and DBG-01 stay Pending in `.planning/REQUIREMENTS.md` (evidence pointers added, not closed); ROADMAP lists 11-08 as not yet ticked at the time of the clone and 11-09 as open.
- Approvals used: standing local lane approval through Phase 12 (`docs/decisions/approval-rule-and-phase10-12-2026-12-02.md`, `docs/decisions/standing-local-lane-approval-2026-12-02.md`): one required lane run on X (`ee6314c`) and standalone sweep and fuzz runs with the hash quoted. NOT used and NOT approved: `scripts/check.sh --lane scheduled`, any WASM or WASI run (including the wasi-sdk build and wasmtime), hosted runs, throughput windows, fetches, sibling repositories, new pins. G6, G7, G10 and G11 untouched.
- Budget ruling to review: the orchestrator ruled the +40 s phase budget means wall-clock delta of the lane against B0 measured idle (not the sum of attributed row deltas, 48 s here); recorded in `docs/checks.md`.
- Deviations of plan 11-08 from its text: no `wasi-snapshot-rehearsal` row (the rehearsal builds a native package, about 4 s, and the printer self-test is separate); the WASI workload is the S0 PASS guest and a printf-built recording, not Frog Hop (runner constraint above); `--snapshot-selftest --plan-check` is a separate printout so the plain `--plan-check` output stays unchanged.

## 6. Commands the verifier can run

Without any extra toolchain (cc65 is not needed for Phase 11): `checks/core-tests.sh`, `checks/core-mutants.sh --preflight` and the full sweep, `checks/snapshot-roundtrip.sh` (+ `--control`), `checks/trace-determinism.sh` (+ `--control`), `checks/trace-diff.sh` (+ `--control`),
`checks/claim-lint.sh`, `checks/inventory-lint.sh`, `checks/bash32-compat.sh`, `checks/check-names.sh`, `checks/facade-imports.sh`, `checks/check-rights.sh --history`, `checks/claims-report.sh --check`, `checks/fuzz-parsers.sh --target snapshot` (+ `--control --target snapshot`),
`checks/fuzz-parsers.sh` (+ `--control`), `scripts/wasm-window-ask.sh --selftest`, `checks/wasm-replay.sh --snapshot-selftest --plan-check` and `--native-rehearsal`. Never: any lane, anything WASM.

## 7. The exact owner item

One owner item remains for Phase 11: the WASM window for the snapshot half. The ask is produced by `scripts/wasm-window-ask.sh` AFTER the final commit of the phase (it refuses a dirty tree and prints the then-current clean HEAD, the `scripts/tree-hash.sh` tree sha256,
`/bin/bash checks/wasm-replay.sh --snapshot-selftest`, the workload, wasi-sdk-27.0 and wasmtime 50.0.1, one run, no retry, about 30 to 40 s, and what a pass and a failure would and would not show). It is NOT committed with a hash in it and has NOT been run on the final HEAD; plan 11-09 carries the checkpoint. The narrowing note
(STA-01 and DBG-01 narrowed from the v2 list to v1 requirements, rewind and the interactive debugger deferred) is recorded in `.planning/REQUIREMENTS.md` and `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md`; it needs no further decision. The phase may close with the WASI half stopped at the owner gate.
