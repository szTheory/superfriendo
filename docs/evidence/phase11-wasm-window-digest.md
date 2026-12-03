# Phase 11 WASM window digest (2026-12-03)

Small, text-only extract of a git-ignored local evidence set, so the audit trail can be checked from the repository.
The original logs are not committed (`build/` is git-ignored; retention is not guaranteed after a canonical output cleanup).
Absolute local paths are removed. Hashes below are of the original files on the owner's machine.

Scope: local, model-level, one recording (the S0 PASS guest with the pad recording `mid120`). This is a determinism control
for snapshot-and-tail on that single recording under WASI. It is not a portability claim, and not a full-lane, throughput,
hosted CI, browser or hardware-accuracy claim.

## Window

- authority: owner reply "follow ur recs" (owner-direct, 2026-12-03) to the ask `yes, run the WASM window on 37678e6`; under
  `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md` the reply approves exactly the quoted items
- frozen candidate: commit `37678e6f80551717d3764093532035bbe7a64ccf`, tree sha256 `88561b3068cb5a3fbf021708af9e9935fbf5be0caf4e03b124a0bdca55f65a8d`
- command: `/bin/bash checks/wasm-replay.sh --snapshot-selftest --expect-tree 88561b3068cb5a3fbf021708af9e9935fbf5be0caf4e03b124a0bdca55f65a8d`
- run ONCE, no retry, locally (wasi-sdk-27.0, wasmtime 50.0.1); wall 19.79 s (user 11.97, sys 6.12); exit 0; consumed marker written 2026-12-03T14:36:53Z

## File hashes (sha256)

| file (under git-ignored `build/evidence/`) | sha256 | lines |
|------|--------|-------|
| `phase11-wasi-snapshot-replay/run.0zZS6y/evidence/evidence.tsv` | `5bd4bdacc52c05c23a1483e07bfefed1adbd2433844a8bda213c2a805780541e` | 24 |
| `phase11-wasi-snapshot-replay/run.0zZS6y/evidence/commands.log` | `107929d6ba72bfcf5ca9b612d71290b03d27c5995e16b0e60d5476767723b011` | 26 |
| `wasm-window-37678e6/run.log` | `96f1e505a42c66d7befd2d35f0f557810da7fba081c2300f9464c6a70159e90f` | 17 |
| `wasm-window-37678e6/consumed.txt` | `2af35db01808c278eddc8f2501b62e6995f3886f59f70638c1e993ccb71a7141` | 1 |

## evidence.tsv key lines

```
format=xkq-cross-target-snapshot-evidence-v1
mode=wasi
source_commit=37678e6f80551717d3764093532035bbe7a64ccf
source_tree_sha256=88561b3068cb5a3fbf021708af9e9935fbf5be0caf4e03b124a0bdca55f65a8d
recording_sha256=dec8857a7ee385a8834bdc62091c0004dcafc144ba57b1a074f9a1c973f59e57
snapshot_chunk=60
native_snapshot_sha256=6cce64a6b1ed5df2a04a05444cede541ef49f80185dc73baa8f7e1900c72f187
native_end_snapshot_sha256=81b5185e9da9c64eb352e1d84a437fde1c8d07a500d1f4d8a46dd8bffdb3c887
target_a_snapshot_sha256=6cce64a6b1ed5df2a04a05444cede541ef49f80185dc73baa8f7e1900c72f187
target_a_end_snapshot_sha256=81b5185e9da9c64eb352e1d84a437fde1c8d07a500d1f4d8a46dd8bffdb3c887
target_b_resnapshot_sha256=6cce64a6b1ed5df2a04a05444cede541ef49f80185dc73baa8f7e1900c72f187
target_b_end_snapshot_sha256=81b5185e9da9c64eb352e1d84a437fde1c8d07a500d1f4d8a46dd8bffdb3c887
target_a_exit_status=0
target_b_exit_status=0
fuel_limit=1000000000
wasm_memory_limit_bytes=67108864
row_timeout_seconds=150
portability_evidence=snapshot-and-tail-single-recording
```

The WASI chunk-60 snapshot and the WASI final snapshot equal the native ones byte for byte; the WASI resume from the NATIVE
chunk-60 snapshot re-snapshots to the same chunk-60 bytes and ends on the same final snapshot.

## run.log key lines (paths removed)

```
PASS native resume reproduced the native snapshot at chunk 60, the final snapshot and the progress tail
PASS target snapshot at chunk 60 and final snapshot equal the native snapshots byte for byte
PASS target resume from the NATIVE snapshot: re-snapshot, final snapshot and tail streams equal the native runs
CLAIM determinism-control-only; hardware_accuracy=model-not-qualified; browser=not-tested
CONTROL wasm.snapshot-mismatch rejected (twice)
CONTROL flipped snapshot byte refused resume.snapshot-sha256 before restore (no output directory created)
CONTROL wasm.resume-identity rejected
CONTROL wasm.evidence-format rejected (twice)
RUN-05=verified snapshot-and-tail-single-recording determinism_control_only
LIMIT no full lane, throughput, hosted CI, browser or hardware-accuracy claim
```

## What this does and does not show

- Shows: for one recording, snapshot at chunk 60 and resume under WASI equal the native snapshots and native tail, and the
  six planted controls fail as designed.
- Does not show: portability to other recordings, guests or profiles; a browser; throughput or fuel headroom (fuel
  consumption was not recorded); a trace under WASI (not tested); any hardware behaviour.
- The window is consumed. A repeat needs a new owner yes quoting a new frozen hash.
