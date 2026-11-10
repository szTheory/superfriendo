# Phase 2 scheduled-lane evidence (plan 02-11)

This is milestone evidence, not claim evidence: `claim-check` does not cite scheduled rows.

## Run

```text
2026-11-10T23:47:47Z
pin=307c63f5673c8c6b861c52f71ddb89212a227480
check run=20261110T233603Z-44472 lane=scheduled tree=7a689927205a699a worktree=clean
```

## Result line

```text
CHECK RESULT: PASS (4/4 required, 3 controls, lane=scheduled) run=20261110T233603Z-44472
```

## Full-set count

```text
ran=5080400 pass=5080400 fail=0 ratchet=0 waived=0 skipped=0
cpu_vectors.full=ran:5080400
```

## Wide seed sweep

```text
sweep_runs=4097
sweep_seeds_sha256=97edd0b78d4e9fabf509a15ef4d39411a0abc970623b88cfc0de4603343b08c3
```

## Row results

```text
20261110T233603Z-44472	gitleaks-advisory	PASS	0	-	0	1	NONE
20261110T233603Z-44472	ssts65816-upstream-pin	PASS	0	-	1	19	PASS
20261110T233603Z-44472	cpu-vectors-full	PASS	0	-	20	117	PASS
20261110T233603Z-44472	seed-sweep-wide	PASS	0	-	137	528	PASS
RUN-COMPLETE required=4 passed=4
```

## Wall time

```text
real 664.90
```

## Earlier scheduled run history

- Run: `20261110T212337Z-30677`, tree `1f93d56afa06c19c`, worktree `clean`, recorded at `2026-11-10T22:04:11Z`, pin `307c63f5673c8c6b861c52f71ddb89212a227480`.
- Result: `CHECK RESULT: PASS (4/4 required, 3 controls, lane=scheduled) run=20261110T212337Z-30677`.
- Full set: `ran=5080400 pass=5080400 fail=0 ratchet=0 waived=0 skipped=0`; identity `cpu_vectors.full=ran:5080400`.
- Rows: `ssts65816-upstream-pin PASS (20s)`, `cpu-vectors-full PASS (127s)`, and `seed-sweep-wide PASS (562s; 4,096 generated seeds plus canonical baseline)`.
- Wall time: `real 710.80`.

## Coverage

| Item | Plans whose must-haves cover it | Proof (rows, claims) |
|------|---------------------------------|---------------------|
| CPU-01 | 02-01, 02-03, 02-04, 02-06, 02-12, 02-13, 02-07, 02-08, 02-09, 02-10, 02-16, 02-11 | cpu-optable, cpu-tables-repro, cpu-mini-vectors, cpu-vectors-sample (256 listed), core-tests recipe-shape and hand cases, cpu-vectors-full (local run and CPU fixes in 02-16, scheduled run above) |
| CPU-02 | 02-04, 02-06, 02-12, 02-13, 02-16, 02-11 | cpu-vectors-controls, core-mutants, cpu.hand-regress-* cases (02-16), cpu-65816-001 not_tested lines |
| CPU-03 | 02-01, 02-15, 02-05 | core-tests bus.hold-*, sched.stall-*, sched.inject-mid-instruction |
| COR-04 | 02-02, 02-14, 02-11 | run record and identity keys, power.same-seed-equal, seed-sweep, seed-sweep-wide |
| COR-06 | 02-01, 02-15 | core-tests bus.*, tests/bus/unmapped.expect, core-mutants bus rows, ADR 0002 |
| COR-07 | 02-05, 02-11 | ADR 0003, scheduler-adr, core-tests sched.equiv-*, sched-skip-pre-write-sync mutant, core-scheduler-001 |
| FIX-03 | 02-06 | G3 decision file and precondition, ledger binding, rights-detectors tp-* cases, ssts65816-upstream-pin |
| SC1 | 02-06, 02-13, 02-10, 02-16, 02-11 | cpu-vectors-sample, cpu-vectors-controls, CPU mutants, scheduled full-set run above |
| SC2 | 02-11 | claims/cpu-65816-001.claim (L1, flat-space and independence limits) |
| SC3 | 02-01 (02-07 CPU-level) | bus.pack-invariant, bus.latch-owners, bus.unmapped-table, bus.cpu-open-bus-lda |
| SC4 | 02-02, 02-14, 02-11 | run record and identity keys, power.same-seed-equal, seed-sweep, purity plants |
| SC5 | 02-05 (02-01 seam, 02-15 mutants) | ADR 0003 before Phase 3, scheduler-adr, sched.stall-a/b/c |
