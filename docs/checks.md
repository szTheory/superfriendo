# The canonical check command

`scripts/check.sh` is the one local command that runs the project's required checks.
It reads one inventory, `checks/inventory.tsv`, runs exactly the rows of one lane (up to three
at a time, in dependency order, see "DAG scheduler"), runs each row's negative control, writes the records itself, and compares
inventory against records so that a missing, skipped, cancelled or timed-out check
shows up as a failure with a reason code instead of a quiet pass.

It is plain `/bin/bash` 3.2 (stock macOS), awk, sort and git. It knows nothing about the
implementation language, so it still runs when a build is broken. No network is used
inside a check; toolchain acquisition is a separate bootstrap step, and a missing
tool on a required row is exit 2 with a message naming the install command, never a skip.

## Running it

```
scripts/check.sh                       # lane=required
scripts/check.sh --lane scheduled
scripts/check.sh --require-clean            # fail with exit 2 on a dirty tree, for CI and milestone evidence
scripts/check.sh --workers N                # worker count, default 4; 1 is the old serial loop
scripts/check.sh --dag PATH                 # dependency and weight table, default checks/dag.tsv
scripts/check.sh --shard i/N                # required lane: run shard i of N (assigned rows + their producers)
scripts/check.sh --inventory PATH --checks-dir DIR --out DIR   # test seam, see below
```

`--workers 1` is the serial loop in file order, byte-identical to the runner before the scheduler existed
(console, exit code, `results.tsv`, logs); it reads no dag file, blocks no row and exports no
`CMAKE_BUILD_PARALLEL_LEVEL`. A non-default `--inventory` without `--dag` runs with one worker and prints
`NOTE workers=1: ...` on stderr when `--workers` was not given, and exits 2 when `--workers N` above 1 was given
explicitly (the scratch inventories of the selftest and the identity mini lanes have no dag table).

Stdout is one `PASS|FAIL id Ns` line per row of the lane (a `FAIL` line ends with its
reason code and is followed by the last lines of the row's log), `RECONCILE REASON id`
lines for inventory violations, a `SLOWEST:` line, and last

```
CHECK RESULT: PASS|FAIL (P/N required, M controls, lane=L) run=RUN_ID
```

With `--shard i/N` the summary is honest about what the shard did: `P` counts only the rows this shard
ran and passed, and the line names the shard, the rows assigned to it, the rows it ran (assigned rows plus
transitive `depends_on` producers that may belong to another shard) and the passed count:

```
CHECK RESULT: PASS|FAIL (shard=i/N assigned=A run=R passed=P, M controls, lane=L) run=RUN_ID
```

`results.tsv` ends in `RUN-COMPLETE shard=i/N assigned=A run=R passed=P` in that mode, and in
`RUN-COMPLETE required=N passed=P` otherwise.

Rows in other lanes print `NOT RUN BY THIS COMMAND (lane=X): id [why]` so they stay
visible; `retired` rows are silent. With `--shard`, a lane row this shard does not select prints
`NOT RUN BY THIS SHARD (shard=i/N): id`. Relative paths are relative to the repository root.

`--inventory`, `--checks-dir` and `--out` exist so the self-test can drive the real
runner against synthetic inventories. Normal use never sets them. The out directory is
wiped at the start of every run, but only if it is empty or carries the `.superfriendo-check-out`
sentinel this command writes when it creates it, or holds only what this command or a standalone
check script leaves (`work/`, run-id directories). Any other non-empty directory is refused with
exit 2 and left untouched, as is one that contains the repository.

`--require-clean` makes the run refuse a dirty working tree: the runner prints
`REQUIRE-CLEAN: worktree dirty` and exits 2 before any row runs. Without it a dirty tree is
still recorded precisely (`worktree=dirty` in the identity record and in the first output line),
and a dirty-tree run is a local record, not citable evidence. Use `--require-clean` for CI and
for every run whose result is cited at a milestone: commit first, then run it. The flag also sets
`CHECK_REQUIRE_CLEAN=1` for every row (`0` without it), which identity-validate uses to reject
a claim line that says `worktree=dirty`.

**Flag reconciliation.** D-09 says the only flag is `--lane`. Read with D-12 and D-24: D-09 forbids
per-check filters (a way to run a subset of rows and call it the required lane), not these two
flags. D-12 adds the test seam (`--inventory`, `--checks-dir`, `--out`) and D-24 adds
`--require-clean`; neither selects rows.

## S0 candidate profile gates

The required `s0-profile` row runs `/bin/bash checks/s0-profile.sh` with its
existing 30-second timeout. It validates every required field and the bounded
model stance. An unconfirmed candidate keeps `owner_confirmed=no` and
`profile_scoped_claims=none`, and a current claim naming that pending profile is
refused. A confirmed profile must additionally pass readiness and the exact
owner-record/date/profile-hash binding in default, `--ready` and `--confirmed`
modes. A status string alone supplies no owner authority.

`/bin/bash checks/s0-profile.sh --control` uses explicit pending fixtures for
missing-field, premature-readiness, pending-confirmation and pre-G4-claim
negatives. A separate scratch project uses a clearly labelled synthetic record
to prove valid confirmed data works in all three modes, while missing records,
malformed/mismatched dates and mismatched profile hashes are rejected with their
intended reasons. It never creates the real G4 record or changes the live
profile. The control retains the final `s0.profile.control-detected` reason and
expected exit 1.

`--ready` checks tested C3/C4/ratio/phase evidence and does not grant G4. If the
profile is already confirmed it also validates its bound record. `--confirmed`
requires an actual dated G4 marker, matching record/profile identity, an explicit
confirmation decision, nonempty recorded reply, tested implementation/evidence
references and the exact profile hash. These structural checks cannot create
the owner's decision: the workflow records the actual reply only after the
concrete profile is presented. Initial-target delegation or a missing record
cannot satisfy that authority boundary.

## Installed headless runner (Phase 4)

The required `runner-output` row runs `/bin/bash checks/runner-output.sh` with a
180-second timeout. It invokes the genuinely moved installed `superfriendo-run`, asserts
the original S0 guest result, and checks the separate progress, raw video, raw
audio and descriptor files. The happy path now runs with `--audio-stats` and compares
the resulting `AUDIO-STATS` line byte-for-byte with `superfriendo-stream-export stats`
on the same output directory. In the canonical run it reuses the relocation package
and S0 fixture only when the receipt, source tree and producer rows identify that
same run; standalone feedback prepares its own prerequisites. Its
`/bin/bash checks/runner-output.sh --control` first passes the clean positive case,
then removes the completion manifest from a copied output and requires the
completion check to fail with `runner.output`. See [runner CLI and output files](runner.md).

The required `fault-provenance` row runs `/bin/bash checks/fault-provenance.sh`
with a 120-second timeout. The uninstalled `SUPERFRIENDO_REPLAY_TESTS` consumer runs
`--fault-selftest`: it loads a real S0 machine and drives the production
advance-failure function (`runner_advance_failure`) with a forced first-fault
record, then asserts exactly one deterministic
`FAULT: code=... stage=... pc=... pbr=... opcode=... clock=...` line,
`fault.tsv` and `fault-trace.tsv` (each starting with its in-band format id,
then the fixed header), the exact forced value row, no `run.manifest`, and that the fault
directory survives `output_abort` without an `output.cleanup` line. The forced
record stands in at the read seam because the public facade cannot raise a real
core fault (all 256 opcodes are implemented and no clock setter exists; FAULT-F01
is deferred). A successful run prints no `FAULT:` line and writes neither file;
`runner-output` asserts that. Its `/bin/bash checks/fault-provenance.sh --control`
removes one fault file and requires the missing-file assertion, then fails with
`fault.provenance-missing`; a control that fails to detect the removed file fails
with the distinct `fault.provenance-control-missed`. See [runner CLI and output files](runner.md).

The required `audio-observer` row runs
`/bin/bash checks/audio-observer.sh --selftest` with a 60-second timeout. It builds a noninstalled consumer test
against the moved package and feeds original alternating stereo samples through
the production `expect_audio_chunk` and `expect_evaluate` functions. Equal-count
silence, constant stuck samples, a missing chunk, malformed descriptors and
payloads, count mismatches, repeated indexes and bounded counter-overflow cases
must be detected by named assertions or refusal reasons. The row now covers 29 cases:
the original 16 plus eight `audio-stats` cases (`changing`, `constant`, `silent`,
`dc`, `clip-negative-rail`, `clip-positive-only`, `right-only-change`,
`chunk-boundary`) and five per-kind wrong-literal controls (`wrong-dc-offset`,
`wrong-clip-fraction`, `wrong-nonuniform`, `wrong-rms`, `wrong-peak`). Each case is
fed as one chunk and as its declared chunks and must produce byte-identical
`AUDIO-STATS` lines, so the observer prints a `1..29` plan. The `--selftest` branch
also runs one mutant from `checks/audio-stats-mutants.tsv`
(`clip-negative-rail-dropped`), built with `cc -std=c17 -O0 -Wall -Wextra -fwrapv`,
and requires it to fail exactly `audio-stats.clip-negative-rail`. These synthetic signals
test the observer only; they do not model machine audio, execute SPC700/DSP/IPL,
or qualify waveform production. The S0 replay keeps its separate zero-stream
(the silent diagnostic guests send no APU traffic; the non-silent tone guest is
covered by `snapshot-roundtrip`) and exact-count assertions.

`checks/audio-observer.sh --control` bypasses evaluation of the clean signal and
requires the named signal assertion check to catch that mutation with
`audio.observer`. `--scope-record-check` reads only
`docs/decisions/phase7-audio-scope.md` (successor of the Phase 4 record, which is
historical); it requires a confirmed actual owner reply, the live S0 profile hash,
the revised profile APU labels (clean-room original IPL, no port shortcut, native
32 kHz model, no hardware audio claim) and the
`dsp-model-native-32khz-no-hardware-audio-claim` scope, plus an
observer evidence reference. An absent or pending record fails closed without
building or running audio. Synthetic absent/pending fixtures in the checker test
only the refusal path and carry no owner authority. A confirmed record uses these
fields: `status`, `decision`, `owner_reply_date`, `owner_reply`, `profile_id`,
`profile_sha256`, `machine_audio_scope`, and `observer_evidence`.

`/bin/bash checks/installed-runner.sh --selftest` proves the installed sanitized
runner and a separately configured sanitized `superfriendo-replay` consumer against the
same original S0 recording. It requires the original prefix to be absent and
the imported library and invoked runner to live below `prefix-moved`; it compares
semantic assertion names, all three replay digests and SHA-256 hashes of the raw
progress, video, audio and stream files. The package-bound runner output is
checked with the explicit package/run identity validator. This command bootstraps
its own isolated prerequisites when run alone; reuse is limited to a matching
current check-run receipt and producer rows. Its copy/original-prefix control
reuses that exact package and does not build a second one.

`/bin/bash checks/consumer-ctest.sh` reconfigures the separate consumer with the current
generated L0 and S0 content, then compares every registered CTest name (including duplicates)
with `checks/tests.expected` before running it. The inventory includes installed-header S0
report, lifecycle, progress, video and audio boundary cases, plus create/load allocation-failure
cases. The wrapper also proves that an applied active-session change is rejected by the peer
comparison and that a real CTest return-77 skip is recognized; the clean suite itself must have
no skipped, not-run or disabled case. These tests describe the S0 consumer contract and do not qualify an audio waveform.

## DAG scheduler

With more than one worker (the default is four) the runner starts a row of the lane only when a worker
slot is free, every dependency declared for it in `checks/dag.tsv` has a recorded PASS (the row and its
control passed), and the running weight stays within the global cap of 8 build jobs (owner-approved 2026-12-01,
`docs/decisions/phase4-build-cap-2026-12-01.md`). Rows are scanned in
inventory order, so the result is deterministic list scheduling.

`checks/dag.tsv` has the columns `id`, `weight`, `depends_on`, `evidence`, `shard`, one row per runnable-lane
inventory row. `weight` (1 to 4) is the row's real build parallelism: `core-mutants`, `core-purity-mutations`
and `build-relocate` are 4 (owner-set); `core-tests`, `audio-observer`, `s0-replay` and `runner-output` are 4
because they hard-set or can fall back to a build at level 4; `identity-determinism` is 2 (two nested
one-job runs); every other required row is 1. Weights keep meaning real build parallelism and are unchanged; at cap 8 a weight-4 row no longer runs
alone: two weight-4 rows may overlap, three never. Scheduled and measured rows are
weight 4 because their write sets were not audited. The scheduler exports `CMAKE_BUILD_PARALLEL_LEVEL=<weight>`
into each row when more than one worker is used, so a row that takes the native default honours its weight.
`depends_on` is `-`, a comma-separated id list, or `*` (every other row of the lane except later wildcard
rows). The evidence column carries the file and line that justify each edge; the table header summarises the
write-set audit (shared `core-tests-build` directory, the fallback re-runs inside `s0-replay`,
`runner-output` and `audio-observer`, and the `consumer-build` writers). Direct clang compiles and nested
helpers are not capped by the weight.

A row whose dependency finished without a PASS (failed, blocked, or a missing row) is not run: it prints
`FAIL ID 0s E_BLOCKED:PRODUCER` (the first not-passed dependency), gets a FAIL record, counts as a failure and
cascades to its own dependents; unrelated rows keep running, so one run reports everything. Records are
appended when a row completes, which is what the `current_row_pass` readers in the producers' consumers
need; after the loop `results.tsv` is rewritten in inventory order (then any foreign lines), and the console
prints PASS and FAIL blocks in inventory order. Only the parent runner writes `results.tsv`. A signal stops
every in-flight row, with its descendants, and each prints `E_CANCELLED`; rows never started print nothing.

`checks/dag.tsv` is enforced by `checks/inventory-lint.sh` (tokens `dag-missing`, `dag-weight`, `dag-edge`,
`dag-cycle`, `dag-unlisted`, `dag-duplicate`, `dag-columns`, `dag-shard`, `dag-shard-conflict`,
`dag-shard-wildcard`, `dag-shard-range`, `dag-shard-empty`; its `--control` plants each). A new runnable
inventory row needs a dag row and an id in `checks/inventory.ids`. The runner preflights the table before it
wipes the out directory and exits 3 with `DAG ...` lines on a bad table.

Sharding (`--shard i/N`, plan 261215-plo; three shards since the 2026-12-17 Linux PR-CI decision). The
`shard` column assigns each required row to one shard (default 1 when the column is absent; `core-mutants`
is 1, `core-mutants-b` is 2, and the light lane is 3). `--shard i/N` runs the rows assigned to shard i
plus the transitive `depends_on` producers those rows need, even when a producer is assigned to another
shard; assigned rows run exactly once across the shards and producers may run in both. A wildcard `*` row
expands only over earlier same-lane rows of its own shard and must be assigned shard 1, so a shard-1
wildcard row never pulls a shard-2 or shard-3 row. A shard that is empty, a lane whose maximum shard is
not `N`, a `--shard` with `--workers 1`, a non-default `--inventory` and a missing dag table are all
refused. Reconciliation is scoped to the shard's selected rows, so a row owned by another shard is not
reported `E_MISSING`; a record for a row the shard did not select is `E_UNLISTED`. The union across the
shard artifacts must still cover the required inventory exactly once; that cross-artifact union check is a
`--selftest`/manual audit, not an automatic CI gate.

Shard 3 is the light lane: `bash32-compat`, `inventory-lint`, `check-rights`, `rights-detectors`,
`language-record`, `claim-lint` and `claims-report`. It installs no LLVM, CMake or Wasmtime.
`check-names`, `claim-check` and `identity-validate` stay on shard 1, and so does every row a
claim cites (`scheduler-adr`, `s0-source`, `s0-profile`, `audio-claim-ipl`), because `claim-check`
requires a PASS record for each cited row in the same run and cannot see another shard's records.
A claim that cites a shard-2 or shard-3 row fails loudly (`claim.evidence-not-passed`).

Scheduler controls. `scripts/tests/dag-scheduler.sh` (cycle, missing and bad declarations, blocked
dependents, ordered output, producer record visible before the dependent starts, worker and weight caps,
nested-caller fallback, weight export, worker and weight caps at cap 8, the default of four workers, timeouts under three workers, kill-all cancel on TERM and INT, usage
errors, a `--control` that must fail, and the opt-in `real-rows` scratch comparison) and
`scripts/tests/serial-golden.sh` (the `--workers 1` byte-identity capture and compare) are run-on-demand
scripts that are deliberately NOT inventory rows: run them before changing `scripts/check.sh`,
`scripts/lib/run-row.sh`, `scripts/lib/dag.awk` or `checks/dag.tsv`. The in-lane regression coverage of the
scheduler is only the dag assertions of `inventory-lint` and the serial-runner `checker-selftest`.
`real-rows` runs 27 real rows through a scratch inventory, labelled NON-QUALIFYING, and is not lane evidence.

`scripts/tests/lane-accounting.sh` is likewise not an inventory row: run it before requesting any required-lane window. It runs
`scripts/lib/reconcile.awk` over the real inventory and the real `checks/*.sh` list with synthetic all-PASS required results (and
negative controls for `E_ORPHAN` and `E_MISSING`). It executes no row and proves only inventory/checks-list accounting; it says
nothing about row behavior, timing or qualification.

Simulated lane time at cap 8 (SIMULATION, not a measurement; scripts/tests/dag-sim.py over the logged row
durations of build/evidence/phase4-runtime-9038d34eca83/required.log, checks/dag.tsv weights and edges, `--cap 8`):
396 s serial, 200 s at 2 workers, 173 s at 3 workers, 158 s at 4 workers, 149 s at 6 workers. The earlier
cap-4 simulation (superseded) gave 396 / 284 / 245 / 238 s at 1 / 2 / 3 / 4 workers. The 150 s idle target is
still expected to be missed at the default of four workers (158 s simulated); the 240 s loaded target is the
bar. No target, row timeout, row, control or mutant was changed. See
`docs/decisions/phase4-build-cap-2026-12-01.md`.
Measured, NON-QUALIFYING scratch comparison of 27 rows, not lane evidence, not comparable to the 42-row lane
(`dag-scheduler.sh real-rows`, host load average about 32 on 18 CPUs, results identical to `--workers 1`): 161 s at
`--workers 1`, 63 s at `--workers 4` (cap 8). A first attempt failed `s0.identity source tree changed during the
current run` because docs were edited during the run; it was re-run once untouched and passed.

## Exit codes

| Code | Meaning |
|------|---------|
| 0 | Every row of the lane and its control passed, and reconciliation is clean |
| 1 | A check or a control failed (including skip, timeout, crash, bad control) |
| 2 | Environment or precondition: a missing tool, bad usage, no sha256 tool, or `--require-clean` on a dirty tree |
| 3 | Inventory or reconciliation violation (any `RECONCILE` line) |
| 129, 130, 143 | Cancelled by HUP, INT or TERM; `INCOMPLETE run=ID` is printed |

When several apply the order is: cancelled, then 3, then 2, then 1.

## Lanes

`required` is the fast path and the future CI job. `scheduled`, `measured` and
`owner-local` are run on request. The `tracer-rust` lane held the Rust language-tracer rows; gate G2
was answered `confirm-c17` on 2026-11-09, the Rust skeleton was deleted, and those rows (`rust-toolchain`,
`tracer-rust-equivalence`, `rust-purity`, `rust-purity-mutations`) and the `measure-tracer-rust` measured row are
`retired` tombstones. C17 with CMake only is the one canonical implementation. The repo-local `.toolchain/` that
G1 accepted is git-ignored, is used by no inventory row, and may be removed with `rm -rf .toolchain`; that is
the owner's call and no agent does it.
`planned` rows have `cmd` `-`, are never run, and exist so a failure class stays on
record (`miri-facade`). `throughput-math-selftest` is the
required synthetic arithmetic and workload-identity check. `perf-throughput` is a
measured-lane command guarded by a candidate-bound owner approval; it never runs in
the required PR lane and stops on the first failed sample.
`retired` rows are tombstones for removed ids and are never run.

## The inventory

`checks/inventory.tsv` is the single source of truth. Columns, TAB separated, with a
header row and `#` comment lines:

| Column | Content |
|--------|---------|
| id | `[a-z0-9][a-z0-9-]*`, unique |
| lane | one of the lanes above |
| rung | `L0` to `L6`, the evidence kind this check produces |
| cmd | run as `/bin/bash -c "$cmd"` from the repo root; convention `/bin/bash checks/ID.sh [args]`; `-` only for planned and retired rows |
| timeout_s | positive integer; at this limit the row's whole process group is signalled (TERM, then KILL), so a descendant cannot outlive it |
| control_cmd | negative control; `no-control: REASON` (non-empty reason) only in lanes `scheduled`, `measured`, `owner-local`, `planned` and `retired`. A `required` row must have a real control |
| control_reason | the token the control must report (a placeholder such as `-` for `no-control:` rows) |
| why | one sentence naming the failure class the row catches |

Only `cmd` and `control_cmd` are ever executed. `checks/inventory-lint.sh` checks the
schema and fails on an id that was removed without a `retired` row; keep tombstones in the file
for good. The baseline for "removed" does not move with the commit under test: the checked-in
append-only list `checks/inventory.ids` holds every id the inventory has ever had (the lint fails
with `inventory.removed-without-tombstone` for one that is gone from the inventory, and with
`inventory.ids-unlisted` for an inventory id not yet appended to the list). It also folds in the
inventory and id list at `HEAD` and, with `--base-ref REF` (CI: the target branch), at `REF`, and a
`--baseline FILE`. A requested baseline that cannot be read is exit 2, never an empty baseline.

## The row contract

- Exit 0 passes. Exit 1 reports a defect and may print `FAIL-REASON: TOKEN [detail]`.
  Exit 2 is environment or precondition. Exit 77, or a stdout line `SKIPPED`, is a
  skip and fails the required lane. Any other code is a crash.
- The control runs only after the row passed. It must exit exactly 1 and print
  `FAIL-REASON: TOKEN` with TOKEN equal to `control_reason`. TOKEN is the first word
  after `FAIL-REASON: `; the rest of the line is detail. Exit 0, 2, 3 or a wrong token fails
  the row.
- Environment exported to every row: `CHECK_RUN_ID`, `CHECK_LANE`, `CHECK_OUT`
  (`build/check/work`, a fixed path created empty at the start of a run; the whole out dir is wiped first, so nothing is reused),
  `CHECK_RESULTS` (results.tsv so far), `CHECK_INVENTORY`, `CHECK_TREE_SHA256`,
  `CHECK_BUILD_ID` (first 16 hex of the tree hash), `CHECK_WORKTREE` (`clean` or `dirty`, from the same
  tree-hash call), `CHECK_REQUIRE_CLEAN` (`1` under `--require-clean`, else `0`) and `LC_ALL=C`.
- A script run directly (`/bin/bash checks/ID.sh`) is for feedback only. A script that
  needs `CHECK_OUT` defaults it to `build/check/work`, and one that needs `CHECK_BUILD_ID`
  sets it from `scripts/tree-hash.sh` when unset. Evidence comes from `scripts/check.sh`.
- Helpers that are not checks live in `scripts/lib/`. Every top-level `checks/*.sh`
  must be referenced by a row's `cmd` or `control_cmd`, else `E_ORPHAN`.

## Facade object boundary

The existing required `facade-imports` row checks the compiled facade against the
plain core object, the memory-primitive allowlist and the facade section allowlist.
Core imports pass only when the plain core defines them and their names do not
begin `superfriendo_core_debug_`. A debug-hook import fails with
`FINDING facade.debug-import` and `FAIL-REASON: facade.debug-import`; other
unlisted imports keep the `facade.import-unlisted` reason. The section check
continues to reject mutable facade state.

Its existing `--control` path retains the allow-minus-memset, `printf` and
`clock_gettime` plants and adds `debug-reference`. That plant compiles a temporary
facade reference to the real `superfriendo_core_debug_set_flat`, verifies the symbol is
defined by the plain core object, and requires the exact `facade.debug-import`
reason. The combined control still uses the existing inventory row and returns
its existing `facade.import-unlisted` control token only when all four plants
are detected; no duplicate check or CI build is added. For the Phase 3 plan's
captured old-miss/new-catch comparison, the direct-run logs are under
`build/check/work/facade-imports-control-logs/`, and the execution summary records
the decisive lines. `scripts/check.sh` owns and recreates its run-specific output
directory, so direct-run `CHECK_OUT` logs are local evidence rather than a
cross-run artifact store.

## Record files

Under `build/check/RUN_ID/` (ignored by git, rebuilt every run; written by the runner only):

- `results.tsv`: columns `run_id id outcome exit reason start_s dur_s control_outcome`,
  one line per row in inventory order, then the sentinel `RUN-COMPLETE required=N passed=N`
  last. A run without the sentinel is incomplete.
- `timing.txt`: `id start_s dur_s` per row, kept apart from the records (1 s resolution).
- `reconcile.txt`: the `RECONCILE` lines of the run.
- `logs/ID.log` and `logs/ID.control.log`: row and control output.

`scripts/tree-hash.sh` prints `TREE_SHA256 worktree=clean|dirty`: the sha256 of sorted
`mode path content-sha256` lines over `git ls-files -z -c -o --exclude-standard`, read
from working-tree bytes with no other exclusion list. `build/` must be git-ignored for
the hash to be stable across a run; until it is, `worktree=` may read `dirty`.

A directory entry is either a tracked gitlink (mode 160000) or an untracked nested
repository. A tracked gitlink is resolved from the index with `git ls-files -s` (field 2),
falling back to `git ls-tree HEAD` (field 3), so its recorded sha is the same whether the
submodule is initialised (owner checkout) or absent (`submodules: false` CI checkout); the
directory is never entered, because entering it in a `submodules: false` checkout walks up
to the enclosing repository and records the parent commit instead of the gitlink, so one
commit would hash two ways. An untracked nested repository (a trailing-slash entry with no
index entry) keeps its prior behaviour, resolved from its own HEAD. Pre-fix hosted artifacts
still mismatch locally under the corrected hash; that is a documented historical artifact of
the bug, not hidden.

## The run identity record

Every run of the required lane ends with `build/check/run-identity.txt`, written by the last
row, `identity-validate`, with `scripts/lib/identity.sh` (`identity_write`). It binds the
results of the run to the exact source, build, fixture and profile (FND-04, D-23, D-24).

- Format: `key=value` lines, `LC_ALL=C` sorted, except that the first line is always
  `format=superfriendo-run-identity-v1` (the id comes from `docs/identifiers.tsv`).
- Keys: `source_commit`, `worktree`, `source_tree_sha256`, `tool.bash`, `tool.cc`, `tool.cmake`,
  `tool.ninja`, `tool.llvm21`, `tool.git`, `tool.os`, `tool.sha256`, `profile_id`, `seed`,
  `seed_source`, `power_on_policy`, `check_inventory_sha256`, one `check.ID=OUTCOME` per executed
  row (identity-validate has no record yet and is not listed), `fixture_ledger_sha256`,
  `fixture.ID.sha256` per ledger row, `recording.good.sha256`, `artifact.lib_plain.sha256`,
  `artifact.header.sha256`, `artifact.consumer.sha256`, `digest.progress`, `digest.video` and
  `digest.audio`. A value that could not be read is written as `missing`, never left out.
- No timestamp, no run id, no absolute path, no user name and no environment value. The record
  never hashes itself. identity-validate searches it for the working directory, the home
  directory and `/Users/` (`identity.path-leak`).
- What identity-validate rejects: a tree edited after the run started (`identity.stale`), a
  consumer whose compiled-in `build_id` is not the first 16 hex of the recomputed tree hash, which
  is how an artifact built from another source revision is caught (`identity.build-id`), an
  artifact whose on-disk sha256 differs from the record (`identity.artifact`), and a lane in which
  it is not the last row (`identity.not-last`). Its control rebuilds the consumer from the moved
  prefix with a foreign build id and must fail with `identity.build-id`.
- Claims (D-39, D-24): the record has one line per current claim,
  `claim=ID rung=Lk/NAME profile=P not_tested=N claim_sha256=H source_tree_sha256=T worktree=clean|dirty`.
  Only a `worktree=clean` claim line is citable evidence. `claim-check` writes
  `build/check/work/claim-summary.txt` after a clean pass with the same `worktree=` value (a dirty
  value adds ` (not citable: worktree dirty)`), and identity-validate fails
  `identity.claim-worktree` when the record, the summary and the recomputed state disagree, or when
  `CHECK_REQUIRE_CLEAN=1` meets a dirty claim line. The summary is linted by `claim-lint`
  (`identity.summary-lint`; `identity.summary-missing` when `claim-check` is in the lane but wrote no
  summary). A lane without a `claim-check` row (the identity-determinism mini lane) skips that lint,
  prints `VALIDATE summary-lint skipped claim-check-not-in-lane` and records `claim_summary=not-in-lane`
  instead of claim lines.
- End of run (D-42): the runner prints the summary just before the `CHECK RESULT:` line: per claim
  its rung and every `not tested:` item, then `claims: N (L0 xA[, Lk xB]); no hardware profile
  confirmed`. It never prints a bare line saying the emulator works.
- Reproducibility: static archives are built with `ZERO_AR_DATE=1` and compiles use
  `-ffile-prefix-map`, so two runs on one tree give byte-identical records. The required row
  `identity-determinism` runs the real runner twice on a four-row mini inventory and compares the
  two records (`IDENTITY identical keys=N`, else `IDENTITY differs KEY` lines and
  `identity.nondeterministic`).
- S0 additions (plan 03-14): a full S0 lane records `s0.*` fields from
  `build/check/work/s0-run-evidence.tsv` and `s0.evidence_sha256`, alongside the
  source-tree/profile/artifact identity above. The wrapper manifest comments
  define the required S0 row group and exact sorted case, assertion and control
  sets. If any S0 row is present, both the complete group and manifest are
  mandatory; deleting one row cannot select the no-S0 mini-lane behavior. The
  `s0-replay` control row has its own recorded log hash and executed sets.
  These fields prove current-run binding and coverage only; they do not qualify
  hardware or audio behavior.
- Scope of "exact build identity" (flagged assumption E-06): the sha256 of the plain library,
  the installed header and the consumer binary, plus the tool version strings. It does not cover a
  hosted CI runner image (no CI until G5). Before gate G2 the record also carried `tool.rustc`, `tool.cargo` and
  `toolchain_manifest_sha256` when a repo-local `.toolchain/` existed; they were dropped with the Rust skeleton
  (plan 01-17), so the record no longer varies with that directory.
  `source_tree_sha256` covers `.planning/` and `claims/` too, so a documentation commit changes
  the identity (accepted); milestone evidence is a re-run with `--require-clean`.

## Reason codes

| Code | Meaning |
|------|---------|
| E_MISSING | a lane row has no record (script absent, or `cmd` is `-`), or the lane has no rows |
| E_SKIPPED | exit 77 or a `SKIPPED` line |
| E_CANCELLED | the run was signalled while the row ran (every in-flight row gets this line and record) |
| E_BLOCKED:ID | a producer row `ID` did not pass, so this dependent was not run; it is a counted failure, never a skip |
| E_TIMEOUT | the row outlived `timeout_s` |
| E_DUPLICATE | an inventory id listed twice, or an id with two records |
| E_UNLISTED | a record whose id is not a row of the lane |
| E_STALE | a record carrying another run's id |
| E_ORPHAN | a `checks/*.sh` that no row references in any lane (a `scheduled` row clears it) |
| E_ENV | the row exited 2: a tool or precondition is missing |
| E_FAILED | exit 1 without a `FAIL-REASON:` line (otherwise the token is the reason) |
| E_CRASH | any other exit code |
| E_CONTROL_PASSED | the control exited 0, like the passing check |
| E_CONTROL_WRONG_EXIT | the control exited something other than 1 |
| E_CONTROL_WRONG_REASON | the control exited 1 with a missing or different token |
| E_CONTROL_MISSING | the row has no control, or is a `required` row that declares `no-control:` |

## Self-test

`checks/checker-selftest.sh` is the first required row. It builds synthetic inventories
in a temp dir and drives the real runner entry point through `--inventory`,
`--checks-dir` and `--out`, asserting exit code and reason token for each failure class
above, plus SIGTERM mid-run and an all-pass positive case. Its control asserts a
deliberately wrong expectation. Named residual: mutating a copy of the runner to prove
the self-test fails is deferred.

## CI workflows (G5; Linux PR lane, gated platform releases)

The G5 decision record is `docs/decisions/G5-hosting.md`; the 2026-12-17 Linux PR-CI amendment
and its full owner record are in `docs/decisions/G5-linux-pr-ci-2026-12-17.md`. The G5 record
names that file in `runtime_window_superseded_by`, so `--authority-check` validates the new
record's workflow hash, pins and owner attribution instead of requiring the consumed one-shot
window to be unused.

`.github/workflows/required.yml` (the G5-pinned path) is the pull-request workflow and runs on
Linux only. It has five jobs, all on `ubuntu-24.04`:

| Job | Name | Runs | Role |
|-----|------|------|------|
| `classify` | Classify change | always | `scripts/classify-changes.sh` over the PR base/head or push before/after; outputs `code=true|false`; fails closed to `code=true` on an error, empty diff or missing base |
| `required-shard-1` | Canonical required lane (shard 1 of 3) | `code=true` | full lane `--shard 1/3`, pinned LLVM/CMake/Wasmtime |
| `required-shard-2` | Canonical required lane (shard 2 of 3) | `code=true` | full lane `--shard 2/3`, pinned LLVM/CMake/Wasmtime |
| `required-shard-3` | Light required lane (shard 3 of 3) | always | light lane `--shard 3/3`, no LLVM/CMake/Wasmtime install |
| `ci-required` | CI required | always (`if: always()`) | the single required context: fails unless `classify` and shard 3 are `success` and shards 1/2 are `success` when `code=true` or `skipped` when `code=false` |

The Linux toolchain is pinned: LLVM 21.1.8 from apt.llvm.org noble by
`checks/ci-toolchain-linux.sha256` (the exact `.deb` set and sha256 values), CMake >= 3.31 from
the Kitware archive (signing-key fingerprint `4DBEBE3EEC96E7B8C6EC5BE99E92FDC6C5B9BA75`), and
Wasmtime `wasmtime-v50.0.1-x86_64-linux.tar.xz` with sha256
`685466455dd42a14774a86c36c8f2e45cbb9bd6d92a850139315df60a75498a5`. `PURITY_LLVM` is
`/usr/lib/llvm-21/bin`, and both full shards set `CC=/usr/lib/llvm-21/bin/clang` because CMake's
default compiler search finds `/usr/bin/cc` (GCC) first while `CMakeLists.txt` requires Clang; a
local Linux run of the lane needs the same `CC`. Each shard exports its own evidence directory and
uploads a retained artifact. The `on:` block has no path filters; the classifier decides whether the full shards run.

Branch protection requires exactly one context: **`CI required`** (the `ci-required` job's name),
with `strict: true` (a PR must be up to date with `main`) and `enforce_admins: true`; no review is
required and the classifier, the three shards and the aggregator are internal to that verdict. It
was applied on 2026-12-17 after the first fully green run of the restructured workflow, so a direct
push to `main` and a stale or red PR are both refused.

`.github/workflows/platform-gate.yml` runs weekly (`cron: '0 6 * * 1'`), by `workflow_dispatch` and
by `workflow_call`. A `guard` job compares the last successful platform-gate run on `main` with the
main head and skips the platform jobs when that run already covers it. The `macos` job runs the
full three-shard lane with the pinned Homebrew LLVM 21 bottle and aarch64 macOS Wasmtime. The
`windows` job is a compile-only probe (`cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang`,
build, then the core test sweep if it builds); it is explicitly not a required lane and there is
no Windows artifact today. macOS and Windows must pass before a release.

`.github/workflows/release.yml` runs on `v*` tag pushes and manual dispatch and has five jobs:
`preflight`, `linux`, `macos`, `windows` and `publish`. The three platform gates rebuild and rerun
their gates from scratch and need the preflight; `publish` has `needs: [preflight, linux, macos,
windows]`, `if: always()`, fails unless every result is `success` (never `skipped` or
`cancelled`), verifies every `SHA256SUMS`, asserts the owner-approved asset list in
`checks/release-assets.expected`, and only then runs `gh release create --prerelease --verify-tag`
with `--notes-file "docs/release-notes/$TAG.md"`. `contents: write` is set only on `publish`, and
an automated publish additionally requires `vars.RELEASE_OWNER_APPROVED=true`. The shared-library
packaging pipeline is implemented: `scripts/release.sh --platform linux-x86_64` and
`--platform macos-arm64` stage each host pair from one relocated package into `build/release`,
with the resolved tag injected into the staged `.info`. The seven-name asset set is unchanged, and
the amendment is recorded in `docs/decisions/G5-release-tag-trigger-2026-12-19.md`.

### Release preflight

The `preflight` job (`ubuntu-24.04`, five minutes) runs before any build and refuses an unsafe
candidate: a tag that is not `v*` or contains characters outside `[0-9A-Za-z._-]`; a tag absent
from `origin`; a tag commit that is not `HEAD`; an existing release; a dirty worktree; a missing
`docs/release-notes/<tag>.md`; or an asset list that is not exactly seven names or contains a
notes asset. `linux`, `macos` and `windows` need it, and `publish` refuses unless it succeeded.

`/bin/bash checks/ci-workflow.sh --selftest` checks local policy for all three workflows, the
exact commands and immutable action pins, the classifier/aggregator contract, the shard-3
exclusions and synthetic missing/duplicate/reordered/skipped/cancelled evidence cases. It writes
only a configuration report under ignored `build/check/ci-workflow/`; that report is not hosted
evidence. `--authority-check` checks the G5 record and the superseding decision record;
`--execute-approved` fails closed before external effects if authority or an executor is missing.
`--collect-evidence` stages one shard's result and identity; `--evidence-check --evidence-dir DIR`
validates retained evidence against the stable required inventory and current source tree.

The full shards use host clang from the pinned LLVM for native C and ELF checks and pinned
Wasmtime for the WASI replay. Docker remains optional for a contributor who prefers
container-based WASI SDK setup.

### Hosted-lane timing (historical; not a local target)

The historical hosted runner (5-CPU `macos-15`) is about 3.5 times slower than the owner's machine.
The 150 s idle and 240 s loaded targets apply to local runs only; they are not hosted budgets. The
hosted caps are the 20-minute lane step and 35-minute job for the full shards (G5 seventh
amendment), 15-minute lane step and 20-minute job for the light shard 3, and the row timeouts for
check-rights (300 s) and poison-differential (180 s). core-mutants (300 to 600 s) followed in the
eighth amendment; the tenth amendment raised it to 900 s and split it across two required jobs.
Rows keep their controls; nothing was skipped or weakened.

Historical measurements (already-completed macOS runs; no run was executed for the amendments
themselves): run 49452369016 spent 13m16s in the lane step and run 49384743661 spent 11m12s.
core-mutants was 72 % of the lane, so the tenth amendment sharded it across two hosted jobs.
Run 49687869525 (2026-12-16 UTC) ran both jobs green: shard 1 lane step 502 s and shard 2 lane
step 279 s, with `core-mutants` 276 s and `core-mutants-b` 270 s; shard 1 job 9 m 15 s against
the 11 m 19 s single-job baseline (run 49666711746). The measured reduction was about 20 %,
below the projected 30-40 %, because shard 2 idles after ~279 s. Those figures describe the old
macOS PR lane; the 2026-12-17 decision moves PR CI to Linux and keeps macOS/Windows as
pre-release platform gates, so the Linux hosted wall clock is unmeasured and the old macOS
figures are historical only.

The sweep runs each mutant's cases in a bounded pool (`MUTANT_CASE_JOBS`, default 4). Cases are
independent read-only processes, so the pool changes wall time only and not the observed set. It
matters because every mutant runs the whole core suite: Phase 59's Mode 0 cases doubled the suite
on the Linux runner (`core-tests` 24 s to 49 s, 2026-12-17) and pushed `core-mutants` to its 900 s
row ceiling, where the first run timed out and a rerun passed. With the pool the two shard rows
complete in 118 s and 90 s on the owner's Mac. No hosted run was executed, dispatched or claimed for the
2026-12-17 change.

## Phase 2 rows

Rows added for the 65C816 core and bus contract (plan 02-01 starts the list; later plans append their rows here).

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| cpu-optable | required | L0 | 60 | `optable.inconsistent` | the transcribed opcode or recipe table becomes internally inconsistent |
| cpu-tables-repro | required | L0 | 60 | `cpu-tables.nonrepro` | the generated CPU tables stop being byte-reproducible or drift from the committed file |
| core-tests | required | L0 | 180 | `coretest.inventory` | a bus, power-on, CPU or scheduler contract case fails, silently stops running, is skipped, or is added without being inventoried |
| core-mutants | required | L0 | 900 | `mutants.survived` | shard 1 of 2 of the core mutant sweep (`--shard 1/2`): a declared core mutant goes undetected or is caught by the wrong cases, so a contract test has become vacuous |
| core-mutants-b | required | L0 | 900 | `mutants.survived` | shard 2 of 2 of the core mutant sweep (`--shard 2/2`): the other half of the declared core mutants, with the same per-mutant declared-case assertion |
| power-on-golden | required | L0 | 120 | `poweron.stream-changed` | power-on bytes change without a new policy id |
| cpu-mini-vectors | required | L0 | 120 | `cpu.vector-mismatch` | the CPU disagrees with the original hand-derived vectors or the implemented-opcode ratchet |
| cpu-vectors-controls | required | L0 | 240 | `cpuctl.no-failure` | the vector comparator stops catching a corrupted expectation, a broken opcode byte or a malformed file |
| seed-sweep | required | L0 | 180 | `sweep.seed-dependent` | a guest-visible result depends on the power-on pattern, or the seeded pattern collapses to a constant |
| scheduler-adr | required | L0 | 30 | `adr.section-missing` | a bus or scheduler ADR loses a required section, sync point, or linked core-test case |
| cpu-vectors-sample | required | L1 | 240 | `cpu.vector-mismatch` | the CPU disagrees with the pinned SingleStepTests 65816 sample or the implemented-opcode ratchet |

Scheduled Phase 2 rows:

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| ssts65816-upstream-pin | scheduled | L1 | 900 | `ssts.pin-drift` | the fetched full vector set or committed sample drifts from the pinned manifest |
| cpu-vectors-full | scheduled | L1 | 3600 | `cpu.vector-mismatch` | the CPU disagrees with any of the 5,080,400 pinned vectors, or the run covers a different count |
| seed-sweep-wide | scheduled | L0 | 900 | `sweep.seed-dependent` | a rare byte-specific dependency on the power-on pattern |

Required Phase 7 rows (plan 07-02; the standalone audio units, see `docs/apu/spc700-vectors.md`; the required-lane
time budget has not been re-measured with them):

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| apu-purity | required | L0 | 120 | `purity.section` | `c/apu` gains a mutable static, float, libc import or privileged opcode (same rules as `core-purity`, run on a temp copy of `c/apu`) |
| spc700-vectors | required | L1 | 240 | `spc700.vector-mismatch` | the SPC700 core disagrees with the 2,048-test pinned sample, the 256-opcode ratchet fails, a count differs, or a named waiver goes stale |

Plan 07-03 adds (see `docs/apu/ipl-clean-room.md`):

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| apu-tests | required | L0 | 120 | `apu.test-failed` | an APU unit case (boot ROM upload protocol, ports, timers, ROM overlay, ARAM map, DSP register passthrough) fails, is skipped, renamed or added without being inventoried (`apu.inventory`) |
| audio-claim-ipl | required | L0 | 30 | `audio-claim.ipl-fidelity-missing` | a claim about audio, the APU, the SPC700, the DSP or the IPL lacks the exact "IPL fidelity" line |

Plans 07-04..07-06 add (see `docs/apu/dsp-model.md`):

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| dsp-tests | required | L0 | 120 | `dsp.test-failed` | a hand-derived S-DSP case (BRR ranges and filters, kernel, voice output, ADSR, GAIN, release, ENDX and loops, pitch, pitch modulation, noise, echo, FIR, master, registers) fails, is skipped, renamed or added without being inventoried (`dsp.inventory`) |
| apu04-native-rate | required | L0 | 30 | `apu04.resampling` | a resampling or drift-correction pattern appears in `c/` or `include/`, or `dsp.h` loses the native-rate contract sentences (APU-04) |

Scheduled Phase 7 rows (plan 07-01, G3 spc700, `docs/decisions/G3-ssts-spc700.md`):

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| ssts-spc700-upstream-pin | scheduled | L1 | 300 | `ssts-spc700.pin-drift` | the fetched full spc700 vector set (256 files, 256,000 tests, commit `67d15f49...`) or the committed 2,048-test sample (first 8 tests per opcode, 670,595 bytes, selected by position) drifts from the pinned manifest. Needs `scripts/ssts-spc700-fetch.sh` (84 MB, git-ignored `build/third-party/ssts-spc700`); a missing cache is exit 2, never a skip |

Plan 02-11 adds `seed-sweep` after `cpu-vectors-controls` and before `scheduler-adr`, then keeps
`cpu-vectors-sample` after the scheduler row. The required sweep runs an original 65816 program from WRAM for all 16
committed seeds and the canonical seed with four test-only fills (`00`, `FF`, `55`, `AA`); it compares the program's
result bytes, A/X/Y/P, access count and clock delta, and requires the seed-derived WRAM fold pairs to be distinct.
The control plants a read of an uninitialised WRAM byte and expects `sweep.seed-dependent`. The scheduled row compares
the same invariant against 4096 generated SplitMix seeds by default and prints a seed plus replay command on a mismatch.
Every `SWEEP` line includes the model's `sync_policy`.

Configuration and precondition variables used by these rows:

- `SUPERFRIENDO_BUILD_TESTS` enables the uninstalled white-box test targets; it defaults to OFF.
- `SUPERFRIENDO_SSTS65816_DIR` changes the ignored destination for the locally fetched full vector set.
- `SUPERFRIENDO_SWEEP_N` changes the scheduled sweep's generated seed count; the default is 4096.
- `SUPERFRIENDO_G3_ROOT` points the fixture precondition scripts at a temporary repository copy for their negative controls.

## Phase 4 scheduled rows

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| package-manifest | scheduled | L0 | 300 | none (no-control) | an installed package manifest or run-evidence identity binding drifts or stops being validated |
| installed-runner | scheduled | L0 | 600 | none (no-control) | the moved sanitized runner and the independent installed consumer diverge on the same original S0 recording |
| ci-workflow | scheduled | L0 | 120 | none (no-control) | the hosted required-path workflow policy, pins or retained-evidence validation drifts (local configuration evidence, not hosted evidence) |

These three rows run only under `scripts/check.sh --lane scheduled`, never in the required lane, so the required lane does not grow by them (it had 42 rows when these rows were added; it has 49 at Phase 10, see "Phase 10 required rows").
They exist because reconcile reports `E_ORPHAN` for any `checks/*.sh` that no row's `cmd` or `control_cmd` references; the consumed
required-lane window at c7e1097b78e0 ended FAIL (42/42 rows and controls passed) for exactly this reason. None of the three scripts has a failing
control mode, so each uses the `no-control:` form. Measured standalone `--selftest` wall times on 2026-12-01 with a scratch `CHECK_OUT` (single runs on a
shared, loaded machine, not qualification): package-manifest 16 s, ci-workflow 5 s, installed-runner 11 s. The timeouts are generous multiples; none is a target.

The new identity keys are `core.sweep_seeds_sha256` and `core.sweep_runs`; both are read from the required row's
`seed-sweep.log`, and the seed-list hash binds the 16 committed inputs. Claims `core-bus-001`, `core-power-on-001` and
`core-scheduler-001` remain L0 claims about the core's model contracts. The L1 CPU claim remains component-scoped and
does not establish a hardware profile. The scheduled evidence and Phase 2 success-criterion coverage are in
`.planning/phases/02-65c816-cpu-and-bus-contract/02-SCHEDULED-EVIDENCE.md`.

Phase 4 backlog (D-35): the registry check does not yet report `names.unregistered` when a consumed identifier lacks
a registry entry; keep that enforcement gap visible and add the cross-reference check in Phase 4.

`check-names` (`checks/check-names.sh`) enforces that every public identifier, macro, installed path, package file and
format id carries the `superfriendo` prefix (`names.symbol`, `names.header`, `names.package`, `names.registry`,
`names.magic`). Its `names.retired-token` rule confines the retired codename to the history paths (`docs/adr/0001-*`,
`docs/adr/0002-superfriendo-identity.md`, `docs/rename-map.md`, `README.md`, `docs/decisions/`, `docs/evidence/`, the
milestone close, `docs/lessons.md`, `docs/libfuturo-proof/`, `.planning/`) and to
the frozen wire/artifact literals: the content, recording, save and SRAM magics and their extensions, the ROM-title
constants embedded in the generated diagnostic ROMs, and the historical repository form. The control plants one
unprefixed global and must fail with `names.symbol` as the only token.

- `core-tests` (`checks/core-tests.sh`) builds `superfriendo-core-tests` sanitized through `scripts/lib/coretests.sh`, runs
  every listed case on its own, and diffs the executed names with `checks/core-tests.expected` (no auto-bless). Its
  control plants one violation of each structural rule below in temp copies of `tests/core`, then appends one extra
  name to the expected list and requires `coretest.inventory`. Other tokens: `coretest.core-recompiled`,
  `coretest.unchecked-read`, `coretest.plant-undetected`, `coretest.build`, `coretest.crash`, and `coretest.CASE`
  for a failing case (a pack invariant break reads `coretest.CASE pack-invariant addr=... pack=... reason=N`).
- Option `SUPERFRIENDO_BUILD_TESTS` (CMake, default OFF): adds `tests/core` (`superfriendo-core-tests`, later `superfriendo-cpu-vectors`). The
  test executables are never installed and never registered with CTest, and `checks/build-relocate.sh` does not set
  the option, so the installed package is unchanged. Only `scripts/lib/coretests.sh` turns it on.
- Helper `scripts/lib/coretests.sh` (`coretests_build`): configures and builds the test executables with ASan and
  UBSan into `CHECK_OUT/core-tests-build`, skipping the build when its `.stamp` equals the run's tree hash, so every
  row that needs the binaries can call it. A helper is not a check and carries no inventory row.
- Checking read rule (`coretest.unchecked-read`): every bus read in `tests/core` goes through the one helper `rd()`,
  which captures the four latches, makes the read and asserts that the undriven bits of the returned byte equal the
  selected latch and that the reserved pack bits are clear. A direct call of the bus read anywhere else in
  `tests/core` fails the row; case `bus.checked-read-fires` proves the checker reports a bad pack.
- Structural rule `coretest.core-recompiled`: the tests link the shipped library and must not name a core source or
  include a core part.
- `core-mutants` (`checks/core-mutants.sh`, table `checks/mutants.tsv`, plan 02-15): every row except `none` is a
  source substitution (`id`, `file`, `old`, `new`, `expect`, TAB separated). The runner copies `c/core`, `tests/core`,
  `tests/bus`, `consumer/sha256.[ch]`, `fixtures/sha256.vectors` and `docs/cpu/opcodes.tsv` (read by the case
  `cpu.opinfo-matches-tsv`) into a `mktemp -d` root per mutant, requires the
  single-line `old` text to occur exactly once (`mutants.not-applied <id> found N`; an unchanged file and a copy that
  does not build are `mutants.not-applied` too), substitutes it, rebuilds unsanitized at `-O0` (the core object with the
  purity flags, the hosted `superfriendo-core-tests` from every `tests/core/*.c` except `cpu_vectors.c` and `vecjson.c`, so
  cases added later are picked up without editing the script) and runs every listed case on its own. The `expect`
  grammar is `suite=SPEC[;suite=SPEC]`; suite `core` takes a comma list of case names or `-`; suites `mini` and `sample`
  (plan 02-13) take `ops:XX[,YY]` or `-`: the runner builds `superfriendo-cpu-vectors` from the same temp copy (unsanitized `-O0`,
  `cpu_vectors.c vecjson.c sha256.c`, only when a row names such a suite), runs it with `--report-failing` on the live vector
  file with the live ratchet and pins (and the waivers for the sample), and requires the failing tests to be exactly every
  test of that file whose opcode (the first two characters of the test name) is listed, so a mutant must trigger on every test
  of its opcode; each listed opcode must be in `checks/cpu-implemented.txt`. The copy also holds `docs/cpu/recipes.tsv` and
  `checks/cpu-implemented.txt` (read by `cpu.recipe-shape`). The `none` row declares `core=-;mini=-;sample=-`. The declared sets
  are derived by hand from the case definitions, never from a run. The table had 14 mutants plus `none` at the DEV2-M2 ceiling
  (D-25); no mutant row was added in plan 02-09. Phase 6 gap closure (DEV2-M3) added six `sys-*` rows on `c/core/sys.c`: 20 mutants plus `none`. Phase 7 gap closure W1 (DEV2-M4) added nineteen APU rows (`dsp-*` 12, `spc-*` 6, `sys-apu-catchup-boundary` 1): 39 mutants plus `none`; the grammar gained the suites `dsp=` and `apu=` (comma lists of `CASE` names of `tests/apu/dsp_tests.c` and `tests/apu/apu_tests.c`; the standalone test is built unsanitized at `-O0` from the mutated copy and the failing set is the `CASE` lines that go missing), and a row that declares only those suites does not build the core object. Standalone sweep 18.3 s.
  Output `MUTANT ID detected failing=...` when the observed failing set is non-empty and equal to the declared set,
  `MUTANT ID survived` (`mutants.survived`) when no case failed, `MUTANT ID mismatch declared=.. observed=..`
  (`mutants.mismatch`) otherwise. Mutants run concurrently with a bounded job count `min(8, hw.ncpu)` (raised from 4 by plan 11-02: the sweep cost grows with every core case and the lane has idle cores), each in its
  own temp root; results are printed afterwards in table order, so the output is deterministic. The control
  (`--control`) runs only the `none` row, which changes a comment and must survive: it prints `MUTANT none survived`
  and exits 1 with `mutants.survived`. `--shard i/N` (plan 261215-plo) runs a deterministic partition of the
  mutant rows: the 1-based ordinal k over every mutant row (`none` excluded) goes to shard `((k-1) % N) + 1`,
  so the two shards of a table of N mutants run `ceil(N/2)` and `floor(N/2)` mutants and together cover every
  row exactly once. `none`
  never runs in a shard, and `--control` combined with `--shard` is a usage error (exit 2). The whole table and
  the full `--expect` count are validated in every shard, so a malformed table fails in both; the preflight
  line reports `shard=i/N mutants=M`, an empty shard is refused with `mutants.shard-empty`, and the run asserts
  the preflight count with `mutants.shard-count`. Each shard asserts each of its own mutants against its own
  declared case set exactly as the unsharded run does, and its summary is
  `core-mutants: M mutant(s) each detected by exactly its declared cases shard=i/N rows=K mutants=M`
  (`rows=K` is the whole table's mutant count). A three-sweep equivalence proof (one unsharded run plus both
  shards) must show the union of the shards' `MUTANT` lines identical to the unsharded run; the shard primitive
  is exercised by `--param-control`, including `--control --shard`, malformed shards, the per-shard counts
  derived from `EXPECT_MUTANTS` as `ceil(N/2)` and `floor(N/2)`, a table that cannot sum to `--expect`, and the empty-shard refusal. Nothing is written under the repository. Current mutants: `bus-double-charge`,
  `bus-ignore-hold`, `bus-alias-ppu1-cpu`, `bus-driven-ff-unmapped`, `bus-hold-changes-latch`, `poweron-skip-wram-byte`
  (plan 02-02: the WRAM fill of power-on stops one byte early; only `power.ref-crosscheck` fails), `none`. Plan 02-07 re-derived the declared `core=` sets of `bus-double-charge`, `bus-driven-ff-unmapped` and `bus-drop-emx` against its thirteen new cases (comment block in `checks/mutants.tsv`).
- `power-on-golden` (`checks/power-on-golden.sh`, plan 02-02): runs the sanitized `superfriendo-core-tests power-dump --seed S`
  for every distinct seed of `fixtures/seed/golden-v1.tsv` (3 seeds, 13 fields each), requires
  `power_on_policy=poweron-v1` and compares every golden row field by field; the first difference prints
  `FAIL-REASON: poweron.stream-changed seed=S field=F expected=E got=G`. The golden values were derived outside the core
  and the test code (a scratch python3 implementation of `docs/power-on.md` section Formulas, never committed, never run
  by a check; the file header says so) and carry the ledger row `poweron-golden-v1`. The control copies the file into a
  `mktemp -d`, flips the first hex digit of the first data value (0 becomes 1, anything else 0), refuses an unchanged
  copy and must fail with `poweron.stream-changed`. The core-tests case `power.ref-crosscheck` additionally compares
  every WRAM byte, the CPU registers, `phase0` and the latches with the independent reference `tests/core/poweron_ref.c`,
  which is anchored to the published splitmix64 vectors by `power.splitmix-published`. Other tokens:
  `poweron.dump`, `poweron.policy`, `poweron.golden-empty`, `poweron.control-unchanged`.
- Power-on policy text: `docs/power-on.md` (Policy, Formulas, Regions and tags, Run record, What this is not) and the
  per-element class table `docs/power-on.tsv` (K documented, U seeded, O reserved).
- ADR 0002 (`docs/adr/0002-bus-contract.md`) records the bus contract with the seven ADR 0001 headings. It is parsed
  by `scheduler-adr` together with ADR 0003; the check enforces both heading orders, ADR status, S01-S18 table coverage,
  the `EFFECT_OFFSET` contract and the existence of every Phase 2 sync-point case. These decisions are executable
  planning inputs, not review-only prose.
- Purity plants (rows `core-purity-mutations`): `fn-table` (a const function-pointer table; only the ELF section
  layer sees it) and `cross-file-call` (an extern call of a core name defined elsewhere, which the unity root
  forbids) join the first six; each is detected on every format where it exists.
- Run record and identity keys (plan 02-14, D-28): `superfriendo-core-tests record [--seed HEX16] [--fill HH]` powers the core
  on with the canonical seed `0123456789abcdef` (`seed_source=fixed`) or the given one (`cli`) and prints plain
  `key=value` lines: `seed`, `seed_source`, `power_on_policy`, `power_on_override` (`none`, or `fill:hh` when the
  test-only `--fill` is given; the harness applies the fill to WRAM after power-on, the core has no such input),
  `power_on.phase_v`, `power_on.phase_h`, `power_on.cpu_a|cpu_x|cpu_y|cpu_s|cpu_p`, `wram_fold_xor` and
  `wram_fold_sum` (the `sync_policy` line joins them in plan 02-05). `core-tests` runs it once after every case passed
  and prints its lines unprefixed, so `scripts/lib/identity.sh` reads them from the core-tests log into the identity
  record as `core.seed`, `core.seed_source`, `core.power_on_policy`, `core.power_on_override` and `core.wram_fold_xor`;
  `core.power_on_table_sha256` (`docs/power-on.tsv`) and `core.power_on_golden_sha256` (`fixtures/seed/golden-v1.tsv`)
  are file hashes. Every one reads `missing` where no core-tests row ran (the identity-determinism mini lane).
- `identity-validate` function `record_lint FILE` (plan 02-14): verdict `power-on-override` fails with
  `identity.override-in-record` when `core.power_on_override` is anything but `none` or `missing`; verdict `seed-source`
  fails with `identity.seed-source` when `seed_source` or `core.seed_source` is not one of `recording`, `fixed`, `cli`,
  `missing` (host entropy is never a source). Every record_lint verdict accepts `missing`. `--control` first runs
  `record_lint` on two planted records (`core.power_on_override=fill:ff`, `core.seed_source=host-entropy`) and requires
  each token (else `identity.plant-undetected`, exit 1); its first failing token afterwards stays `identity.build-id`.
- Purity layer `source-seed` (plan 02-14, D-27, `purity.seed-stored`): over `c/core/*.c|*.h|*.inc` except
  `power_on.inc`, `l0_core.c` and `l0_core.h`, a non-comment line holding the whole word `seed` fails unless it names
  `superfriendo_core_sys_power_on(`; the seed is consumed by power-on and stored nowhere. This is the one source-text rule of
  core-purity (the others judge compiled objects). The opcode scan also flags `rdrand` and `rdseed` (objdump prints
  `rdrandq`, so the pattern takes a size suffix) and both compile lines carry `-Werror=date-time`.
- Purity plants added by plan 02-14 (rows `core-purity-mutations`): `entropy-call` (extern `getentropy`) and
  `clock-call` (extern `clock_gettime`), each `purity.import` on both formats; `rdrand` (x86-64 inline asm, an empty
  function elsewhere), `purity.opcode` on ELF only; `date-time-macro` (`__DATE__`), `purity.compile` on both formats;
  `seed-stored` (a struct field named `seed`), `purity.seed-stored` from the `source-seed` layer. With 13 plants the
  sequential row measured 34 s under load 19, so the plants now run concurrently with a bounded job count
  (`min(4, hw.ncpu)`, batches, each in its own temp root; reports print in table order): 9 s under the same load.
- `cpu-optable` (`checks/cpu-optable.sh`, plan 02-03, D-18): reads `docs/cpu/opcodes.tsv` and `docs/cpu/recipes.tsv`
  (transcribed from the WDC W65C816S datasheet, March 13 2024; `docs/cpu/design.md`) and prints at most one
  `FAIL-REASON: optable.inconsistent RULE DETAIL`, the first finding. Rules in order: `header`, `rows` (256 opcodes
  00 to FF once each), `mnemonics` (92), `mode` (closed set of 24 symbols), `columns`, `bytes` (1 plus the mode's operand
  bytes, with a commented exception list), `group` (every opcode group has recipe rows), `cycles` (cycles equals the
  number of distinct seq values whose cond is `-` or `e0`, or `-` or `e1` with the note `base=e1`), `pins` (five
  positions `[d-][p-][v-][rw][l-]`, cond in the closed set), `first-cycle` (seq 1 of every group is `dp-r-`). The
  control plants four inconsistencies in a `mktemp -d` (a duplicated opcode row, opcode A9 with one byte too many, group
  1a with a first cycle `-p-r-`, opcode EA with one cycle too many), requires each to be caught by its own rule, prints
  `CONTROL NAME detected` four times and exits 1 with `optable.inconsistent`; a missed plant is
  `optable.plant-undetected`. A finding is fixed in the data by re-reading the datasheet page, never by loosening a rule.
- `cpu-tables-repro` (`checks/cpu-tables-repro.sh`, plan 02-03): generates `c/core/cpu_tables.inc` twice with
  `scripts/gen-cpu-tables.sh` into `CHECK_OUT/cpu-tables/`, requires the two byte-identical (`cpu-tables.nonrepro`) and
  equal to the committed file (`cpu-tables.stale`; regenerate with `scripts/gen-cpu-tables.sh c/core/cpu_tables.inc`),
  and refuses 256 or more two-digit hex literals in the committed file (`cpu-tables.hex-heavy`: the rights detector
  flags 2048 per file and this file has no ledger exemption, so the generator writes decimal). The control flips byte 31
  of the second generation and must fail with `cpu-tables.nonrepro`. The core-tests case `cpu.opinfo-matches-tsv`
  reads `docs/cpu/opcodes.tsv` and compares all 256 rows with `superfriendo_core_cpu_opinfo` and the two name accessors, so the
  document is checked end to end into the core object.
- `cpu-mini-vectors` (`checks/cpu-vectors.sh --set mini`, plan 02-04; CPU-01, CPU-02, D-19, D-21): runs the sanitized
  `superfriendo-cpu-vectors` (`tests/core/cpu_vectors.c` with the strict parser `tests/core/vecjson.[ch]`, built by
  `scripts/lib/coretests.sh` next to `superfriendo-core-tests`) over the 24 original hand-derived vectors of
  `fixtures/cpu/mini-vectors.jsonl` (derivations in `docs/cpu/mini-vectors.md`, ledger row `cpu-mini-vectors`). Runner
  CLI: `superfriendo-cpu-vectors --vectors FILE --implemented FILE --pins FILE --set NAME [--max-fail N] [--report-failing]
  [--waivers FILE] [--no-pins]` (the last two arrived with plan 02-06);
  the script adds `--control`. Per test the runner sets the registers and RAM in flat mode, steps the core, and compares
  in this order: `fault`, `cycles.count`, each cycle's address, value (a null value must be a NOMEM cycle) and pin
  byte, the final registers, the final RAM, the clock delta (6 per null-value cycle plus 8 per valued cycle, the
  WAI/STP placeholder excluded) and the CPU invariants; output is `FAIL name="..." field=...` for the first difference
  and the summary `ran=N pass=P fail=F ratchet=R waived=V wildcards=W placeholders=Z skipped=0` plus a `trace_sha256=` line
  (a repeatability observation only). Tokens, first applicable wins: `cpu.vector-format` (parse error with line and
  column), `cpu.vector-runaway`, `cpu.vector-mismatch`, `cpu.ratchet`, `cpu.vector-count`. The ratchet file
  `checks/cpu-implemented.txt` has `#` comments, one `op=XX` line per implemented opcode (uppercase hex) and
  `pinned.SET.unimplemented=N`: a listed opcode must pass, an unlisted opcode must fault with `fault = 1` after its
  opcode fetch and the number of such tests must equal the pinned count. `checks/cpu-vectors.pins` pins
  `SET.tests`, `SET.wildcards` and `SET.placeholders`, each derived with the awk command written above it, never
  read from a run. The `op=` lines and the `pinned.*.unimplemented` values are changed only by the plan that
  implements the opcodes, in the same commit. Plan 02-10 completes the ratchet at 256 opcodes and pins both unimplemented
  counts to 0. From that plan on, the runner refuses a shorter opcode list or a nonzero pinned unimplemented count with
  `FAIL-REASON: cpu.ratchet incomplete N`; `--implemented PATH` lets the negative control remove a row from a temporary
  copy and prove the completeness rule fires. The control adds 1 modulo 65536 to the final `a` of the first vector in
  a temporary copy and must fail with `cpu.vector-mismatch`.
  The core-tests cases `cpu.fault-sticky`, `cpu.pins-snapshot`, `cpu.set-regs-range`, `cpu.invariants`,
  `cpu.state-roundtrip` and (plan 02-06) `cpu.emulation-sh-forced` test the CPU skeleton, and `bus.trace-record` now also pins the full pin-byte layout including
  bits 4-6 (e, m, x), which the boundary takes from the CPU's per-instruction snapshot. The sticky fault case checks the
  invariant fault after every opcode is implemented. Mutants include `bus-drop-emx`, `cpu-emx-leak` and
  `cpu-invariant-silent`.
- `cpu-vectors-sample` (required, L1; `checks/cpu-vectors.sh --set sample`, plan 02-06; FIX-03, CPU-01, CPU-02, D-22,
  D-24): the same runner and ratchet as the mini set over the vendored SingleStepTests 65816 sample
  (`fixtures/third-party/ssts-65816/sample.jsonl`: 3,060 verbatim upstream tests, 1,697,124 bytes, sha256
  `395f4fd1...cc18`, selected by position and not by outcome by `scripts/ssts65816-select.sh`; pinned to commit
  `307c63f5673c8c6b861c52f71ddb89212a227480`; per-file sha256 manifest `MANIFEST.tsv` and the MIT licence text
  `fixtures/licenses/MIT.txt` beside it). It entered the repository only after the owner's G3 reply `approve`
  (`docs/decisions/G3-ssts65816.md`, a record of that reply; every G3-dependent task starts with
  `scripts/g3-precondition.sh`) and is bound in the ledger by `ssts65816-sample` and `ssts65816-manifest` (D-23).
  Pins: `sample.tests`, `sample.wildcards`, `sample.placeholders` in `checks/cpu-vectors.pins` and
  `pinned.sample.unimplemented` in `checks/cpu-implemented.txt`. Plan 02-10 adds the remaining five opcodes, producing the
  complete 256-opcode ratchet with zero pinned unimplemented counts; its verified sample and mini summaries are
  `3060/3060` and `24/24`. The hand-derived interrupt, wake, halt and block-move limits are listed in ADR 0003. The full
  5,080,400-test set is the scheduled `cpu-vectors-full` row; plan 02-16 runs it locally once, then only in that scheduled
  lane, and its result is never cited by a claim.
  Plan 02-08 adds 30 ADC/SBC opcodes: the live ratchet now has 214 opcodes, `pinned.sample.unimplemented=492`
  (`pass=2568`) and `pinned.mini.unimplemented=5` (`pass=19`). Its immediate-mode decimal arithmetic is checked against
  the sample and mini vectors; the 16-bit zero-result case is an independent hand test because it is absent from the sample.
  Plan 02-09 adds 37 branch, jump, call, return, stack and XBA opcodes: the ratchet has 251 opcodes,
  `pinned.sample.unimplemented=48` (`pass=3012`) and `pinned.mini.unimplemented=2` (`pass=22`). The branch recipe oracle now
  evaluates `taken` and `taken-px-e1`; nine hand cases cover stack page-1 behavior, JSL, branch timing, pointer banks, PC wrap,
  PLP and XBA. Pinned sample traces for opcodes 7c and fc use VDA on the target-byte reads where Table 5-7 lists VPA; the
  vector-backed overrides and evidence are recorded in `docs/cpu/recipes.tsv` and `docs/cpu/mini-vectors.md`.
  The control adds 1 modulo 65536 to the final `a` of the first test whose opcode is listed in the ratchet and must
  fail with `cpu.vector-mismatch`. The vectors prove instruction semantics on a flat 16 MB bus only: not SNES bus
  timing, open bus, interrupts or WAI/STP, and they are one author's emulator model rather than hardware captures.
- `ssts65816-upstream-pin` and `cpu-vectors-full` (scheduled, L1; plan 02-06): they need the full set, which only
  `scripts/ssts65816-fetch.sh [--dest DIR] [--write-manifest PATH]` writes (about 0.5 GB download, about 3.5 GB
  unpacked, into `${SUPERFRIENDO_SSTS65816_DIR:-build/third-party/ssts-65816}`, git-ignored; never called by
  `scripts/check.sh`; it lists the archive before extraction and refuses any entry outside the single pinned top
  directory, with `..`, absolute, or that is not a regular file or directory, and verifies the licence hash, the
  aggregate anchor and the 512 per-file hashes before moving the tree into place; `--check-archive TARBALL` runs the
  listing refusals on a local tarball). A missing cache is exit 2 naming the fetch command, never a skip.
  `ssts65816-upstream-pin` (`checks/ssts65816-upstream-pin.sh`) verifies every manifest row, the licence hash and
  that the selector re-derives the committed sample (`ssts.pin-drift`; its control flips one hex digit of the first
  manifest row). `cpu-vectors-full` (`checks/cpu-vectors.sh --set full`) runs the 512 files one by one with
  `--no-pins`, re-emits each runner line with the prefix `file=<name> `, prints exactly one aggregate line starting
  `ran=` (`ran=<total> pass=<total> fail=<total> ratchet=<total> waived=<total> skipped=0`), requires the total to be
  5,080,400 (`ssts.count`) and the ratchet total to equal the manifest's test count for unlisted opcodes
  (`cpu.ratchet`); its control corrupts `v1/42.e.json` in a temp copy and must fail with `cpu.vector-mismatch`.
  `checks/ssts65816-waivers.tsv` (`test field source date`, no rows) lists waived (test, field) pairs: a row needs a
  primary-source proof that the vector is wrong, is printed `WAIVED` and counted in `waived=`, and a waiver whose test
  no longer differs is `ssts.waiver-stale`. A scheduled row is not citable by `claim-check`.
- Identity keys of the vectors used (D-28, H4): `cpu_vectors.pin`, `cpu_vectors.sample_sha256`, `cpu_vectors.tests`
  and `cpu_vectors.trace_sha256` (a repeatability observation, not evidence) come from the `cpu-vectors-sample` log and
  read `missing` in the identity-determinism mini lane; `cpu_vectors.full` is `ran:N` when the run being recorded holds
  a `cpu-vectors-full` log with a `ran=` line and `not-run` otherwise (the required lane always records `not-run`).
  `identity-validate` accepts `ran:<digits>`, `not-run` and `missing` and rejects anything else as
  `identity.vectors-full`.
- Emulation-mode stack high byte (plan 02-06): the step forces SH to `$01` while E=1 at the start and end of an
  instruction, because the pinned vectors start `e=1` tests with an S whose high byte is not 1 and expect `$01xx`
  afterwards (core-tests case `cpu.emulation-sh-forced`).
- Purity timeouts: with `c/core/sys.c` in the unity root `core-purity-mutations` compiles it once per plant; its
  measured time stays below half of its `timeout_s` (see the duration log for the lane totals), so no timeout was
  raised in plan 02-01.

### Reset sequence and the first mode and flag instructions (plan 02-12)

- `superfriendo_core_sys_power_on` sets `pend` bit 0 (the reset request: power-on state, not a debug hook; `superfriendo_core_debug_set_regs`
  clears it, so no vector runs a reset). The first `superfriendo_core_cpu_step` then runs the reset group of `docs/cpu/recipes.tsv`
  (group 22a in emulation mode, 7 cycles): two internal reads at PBR:PC, three stack cycles that are reads (datasheet note 10,
  no write record, WRAM unchanged), and the vector bytes at `$00FFFC` and `$00FFFD` with VPB. Registers: D = DBR = PBR = 0,
  E = 1, M = X = 1, I = 1, D flag 0, index high bytes 0, S = `$0100 | ((SL - 3) & $FF)`; it also clears WAI/STP and its own
  request bit. Core-tests cases: `cpu.hand-reset-reads-not-writes`, `cpu.hand-reset-vector`, `cpu.hand-reset-registers`.
- Implemented in the same plan: `CLC SEC CLI SEI CLV CLD SED REP SEP XCE` (opcodes `18 38 58 78 B8 D8 F8 C2 E2 FB`), with the mode
  rules (E = 1 forces M = X = 1; X = 1 zeroes the index high bytes and a later REP does not restore them; XCE to E = 1 forces
  SH = `$01`). The ratchet lists 12 opcodes; pins `pinned.mini.unimplemented=14`, `pinned.sample.unimplemented=2916`. Cases:
  `cpu.hand-flag-ops`, `cpu.hand-xce-to-emulation`, `cpu.hand-xce-to-native`, `cpu.hand-sep-x-clears-high`,
  `cpu.hand-rep-emulation-mx-stay`, `cpu.hand-pins-pre-instruction`; `debug.hooks-off` now expects `pend == 1` after power-on.
- `checks/mutants.tsv` carries a hand re-derivation of every existing row against these cases (the comment block above its header).
- Codegen note: two adjacent masks of `s->x` and `s->y` were vectorised by the x86_64 compile into an SSE move that
  `core-purity` rejects as scalar floating point; the mode rule writes them as separate conditional stores.

### Vector comparator controls and the recipe-shape oracle (plan 02-13)

- `cpu-vectors-controls` (`checks/cpu-vectors-controls.sh`, fixtures `fixtures/cpu/controls.txt` and
  `fixtures/cpu/parser-cases.txt`, ledger rows `cpu-controls` and `cpu-parser-cases`; D-25, CPU-02): a green vector row means the
  CPU agrees with the vectors only if the comparator can disagree. The check first runs each set's unmodified live file (the
  twin: `ran = <set>.tests`, `fail=0`, `ratchet = pinned.<set>.unimplemented`, `pass = ran - ratchet`, derived from
  `checks/cpu-vectors.pins` and `checks/cpu-implemented.txt`, so the expectation moves with the ratchet and is never read from
  a run). Then every variant of `controls.txt` is built at run time from the live `mini` or `sample` file with awk, refused when
  the copy equals the file (`cpuctl.unchanged`), and run through the same `superfriendo-cpu-vectors` command as `cpu-vectors.sh`: it must
  exit 1 with the declared token (default `cpu.vector-mismatch`) and exactly one `FAIL name=` line naming the expected test and
  field (`*` matches any field). Grammar: `variant NAME set=mini|sample mutate=KIND target="TEST" expect="TEST" field=FIELD`
  (or `token=TOKEN` for file-level kinds); kinds `final-reg:REG`, `final-ram`, `cycle-addr:I`, `cycle-value:I`, `cycle-dir:I`,
  `drop-cycle`, `opcode-swap`, `truncate` (token `cpu.vector-format`) and `shrink` (token `cpu.vector-count`). Every expected
  test and field in `controls.txt` was derived by hand from the vector text and the runner's compare order. Each case of
  `parser-cases.txt` (truncated object, swapped key order, negative number, float, string escape, `p` out of range, null in a
  register slot, ram beyond 4096 entries, trailing garbage) replaces line 1 of a copy of the mini file and must give
  `cpu.vector-format`. The control declares the unmodified mini file an expected failure and must print
  `FAIL-REASON: cpuctl.no-failure` with exit 1. Two refinements of the plan text, both derived by hand: `shrink` deletes the first
  line, because the last mini line (`e9 n 9024`) is an unlisted opcode and deleting it would change the ratchet count, which
  the runner reports (`cpu.ratchet`) before the test count; `opcode-swap` writes opcode `00` (BRK) at the PC, which is ratchet-
  expected while `op=00` is not in `checks/cpu-implemented.txt`. With the completed ratchet, the swapped BRK runs normally and
  must produce one `cpu.vector-mismatch` `FAIL` line for `ea e 9001`; `field=*` leaves the precise first differing field open.
- `cpu.recipe-shape` (core-tests case, D-19 (2)): for every opcode listed in `checks/cpu-implemented.txt` and 16 deterministic LCG
  states (E, M, X and the low byte of D varied, some with a zero low byte), the number of trace records and the d, p, v, write
  and l bits of each record equal the recipe rows of the opcode's group (`docs/cpu/opcodes.tsv` `group` column, `docs/cpu/recipes.tsv`)
  that apply under the state's conditions. The case reads both tables itself and never calls the core's tables or address helpers;
  it evaluates `-`, `m16`, `x16`, `dl`, `e0`, `e1`, `taken` and `taken-px-e1`. Its current 256-opcode coverage includes a
  deterministic taken/not-taken and emulation page-cross sample for each branch opcode. It counts records and pins only (no
  address, value, clock or e/m/x bit).
  It shares a source with the executor (see `docs/cpu/design.md` `Oracles and their limits`).
- `core-mutants` accepts the `mini` and `sample` suites (see its grammar above). The table had 14 mutants plus the `none` control
  (15 rows; 20 plus `none` after DEV2-M3; 39 plus `none` after DEV2-M4); the final D-25 ceiling in DEV2-M2 counts mutants and excludes `none` (`docs/decisions/phase2-deviations.md`). Plan 02-08
  re-derived `bus-drop-emx` and `cpu-abs-operand-order` expectations from the new case assertions and every implemented absolute/long mode.
  Plan 02-09 re-derived `bus-drop-emx` and `cpu-nop-extra-io` against the new pin and bank-wrap assertions; their expected case
  sets were updated without adding a mutant row.

### First local full-set run

| run | date | aggregate line | real s | exit | failing files | fixes this round |
|-----|------|----------------|--------|------|---------------|------------------|
| full-1 | 2026-11-10 | `ran=5080400 pass=5080363 fail=37 ratchet=0 waived=0 skipped=0` | 74.82 | 1 | 1 | 0 |
| full-2 | 2026-11-10 | `ran=5080400 pass=5080400 fail=0 ratchet=0 waived=0 skipped=0` | 81.97 | 0 | 0 | 1 |

Each run emitted 512 per-file summaries (`file=... ran=...`) and 512 per-file trace observations (`file=... trace_sha256=...`). The `file=` prefix is shared by both record types; the summary count per run is 512.
first local full-set run: ran=5080400 pass=5080400 fail=0 ratchet=0 waived=0 skipped=0 real=81.97 runs=2 fixes=1

### Lane budget

`checks/lane-budget.tsv` lists, per Phase 2 plan in execution order, the idle and loaded wall-time ceilings of the
required lane (ending at the phase budget of 150 s idle and 240 s loaded). `scripts/lane-budget.sh --plan ID` runs
`scripts/check.sh --lane required` under `/usr/bin/time -p`, copies the output to `build/lane-budget/ID.log`, and
prints `BUDGET plan=ID real=S load1=L ncpu=N mode=idle|loaded ceiling=S verdict=ok|over`. The idle ceiling applies
when the 1-minute load average is below half of `hw.ncpu`, the loaded ceiling otherwise. It exits 0 only when the lane
printed a `CHECK RESULT: PASS` line and the verdict is `ok`, 1 when the lane failed or the verdict is `over`, and 2
for a plan without a budget row or a value that did not parse. A `real`, 1-minute load or `hw.ncpu` that does not
parse prints `BUDGET-ERROR: real unparsed` (or `load1 unparsed`, `ncpu unparsed`), prints no `BUDGET` line and exits 2,
so an unparsed value is never `verdict=ok`.

The self-test options `--ceiling-s N`, `--from-log FILE` and `--uptime-from FILE` exist for the acceptance criteria of
plan 02-01 (the gate is shown to bite with `--ceiling-s 1`, and unparsed values are shown to exit 2); a plan's lane gate
never uses them.

Over-budget rule: a single `over` verdict is re-measured once at idle (1-minute load below half of `hw.ncpu`) before
anything else, because a noisy run under background load is not a lane regression. An `over` verdict that survives the
re-measure is never only a note: the last task either brings the lane back under the ceiling without removing a
control (for example running `core-mutants` mutants concurrently with a bounded job count, or removing a redundant
rebuild of the test binaries) or stops the plan and reports the three slowest rows.

Plan 02-10 reduced required-lane setup cost without changing the ceilings, dropping controls, or raising the four-job
bound. `tree-hash.sh` batches regular-file hashing through the native NUL-safe hash tool while preserving the portable
fallback; `checker-selftest` compares both implementations on clean and dirty fixtures, including unusual names and
newline refusal. `core-purity-mutations` checks the unchanged core once, then runs every independent planted source
through the full two-target detector in its own temp root; no baseline object is substituted for a plant. The
identity-determinism check overlaps its two independent mini lanes, each with a serial build and separate output,
install, consumer, and identity record. `build-relocate` may reconfigure and rebuild the successful same-run sanitized
build for its separate control install only when both run id and tree digest match; standalone runs, alternate trees,
sources, and poison probes still build fresh. Missing CPU/vector log inputs are recorded as `missing` without launching
parser pipelines. Worker-failure, cancellation, record, hash-contract, and build-freshness regressions run in
`checker-selftest`.

### Lane duration log

Note (2026-12-01): `scripts/lane-budget.sh`, `checks/measure-tracer.sh` and `scripts/phase4-runtime.sh` time the
canonical command, which now defaults to four workers with the DAG scheduler, so figures taken before and after
that change are not comparable. No lane run was made on the new scheduler; the simulated figures above are not
measurements.

| plan | date | required rows | real s | load (1-min) | mode | ceiling s | slowest 5 |
|------|------|---------------|--------|--------------|------|-----------|-----------|
| 02-01 | 2026-11-10 | 27/27 | 162.88 | 14.53 | loaded | 170 | checker-selftest 52s, identity-determinism 22s, core-purity-mutations 20s, check-rights 11s, rights-detectors 10s |
| 02-15 | 2026-11-10 | 28/28 | 117.04 | 16.83 | loaded | 190 | identity-determinism 24s, checker-selftest 22s, core-purity-mutations 15s, check-rights 9s, consumer-ctest 5s |
| 02-02 | 2026-11-10 | 29/29 | 98.00 | 10.01 | loaded | 200 | checker-selftest 24s, identity-determinism 14s, core-purity-mutations 11s, check-rights 8s, consumer-ctest 5s |
| 02-14 | 2026-11-10 | 29/29 | 109.65 | 20.76 | loaded | 200 | checker-selftest 28s, identity-determinism 18s, core-purity-mutations 9s, check-rights 8s, consumer-ctest 6s |
| 02-03 | 2026-11-10 | 31/31 | 104.25 | 11.49 | loaded | 205 | checker-selftest 23s, identity-determinism 17s, core-purity-mutations 10s, check-rights 9s, consumer-ctest 5s |
| 02-04 | 2026-11-10 | 32/32 | 86.43 | 5.71 | idle | 130 | checker-selftest 20s, identity-determinism 13s, core-purity-mutations 8s, check-rights 7s, consumer-ctest 5s |
| 02-06 | 2026-11-10 | 33/33 | 99.13 | 7.78 | idle | 135 | checker-selftest 23s, identity-determinism 14s, core-purity-mutations 9s, check-rights 8s, check-ledger 5s |
| 02-12 | 2026-11-10 | 33/33 | 123.19 | 9.51 | loaded | 220 | checker-selftest 28s, identity-determinism 17s, check-rights 12s, core-purity-mutations 11s, check-ledger 7s |
| 02-13 | 2026-11-10 | 34/34 | 110.66 | 9.52 | loaded | 235 | checker-selftest 25s, identity-determinism 18s, check-rights 9s, core-purity-mutations 8s, rights-detectors 6s |
| 02-07 | 2026-11-10 | 34/34 | 196.70 | 17.45 | loaded | 235 | checker-selftest 39s, identity-determinism 34s, core-purity-mutations 17s, check-rights 15s, core-tests 10s |
| 02-05 | 2026-11-10 | 35/35 | 192.77 | 13.00 | loaded | 240 | core-purity-mutations 34s, checker-selftest 33s, core-mutants 24s, identity-determinism 23s, check-rights 12s |
| 02-08 | 2026-11-10 | 35/35 | 199.74 | 11.21 | loaded | 240 | checker-selftest 35s, core-purity-mutations 32s, core-mutants 24s, identity-determinism 21s, check-rights 16s |
| 02-09 | 2026-11-10 | 35/35 | 179.39 | 11.42 | loaded | 240 | checker-selftest 29s, core-mutants 28s, core-purity-mutations 28s, identity-determinism 18s, core-tests 14s |
| 02-10 | 2026-11-10 | 35/35 | 166.86 | 14.76 | loaded | 240 | check-rights 27s, checker-selftest 25s, core-tests 15s, check-ledger 13s, core-mutants 11s |
| 02-16 | 2026-11-10 | 35/35 | 109.75 | 8.25 | idle | 150 | core-mutants 24s, check-rights 11s, core-tests 11s, checker-selftest 8s, core-purity-mutations 7s |
| 02-11 | 2026-11-10 | 36/36 | 188.93 | 11.79 | loaded | 240 | core-mutants 40s, check-rights 22s, core-tests 17s, core-purity-mutations 13s, checker-selftest 10s |
| 02-11 | 2026-11-10 | 36/36 | 175.81 | 8.73 | idle (over; sandboxed) | 150 | core-mutants 36s, check-rights 19s, core-tests 16s, core-purity-mutations 13s, checker-selftest 10s |
| 02-11 | 2026-11-10 | 36/36 | 234.72 | 8.37 | idle (over; elevated) | 150 | identity-determinism 28s, check-rights 26s, core-tests 21s, core-purity-mutations 20s, core-mutants 16s |
| 02-11 | 2026-11-10 | 36/36 | 127.01 | 8.37 | idle | 150 | check-rights 16s, core-tests 13s, checker-selftest 11s, core-mutants 11s, identity-determinism 9s |

The first idle-classified attempt's load1 was 8.73 at start and 9.08 in a reading during the run; no end-of-run load
snapshot was captured. The elevated remeasurement began at load1 8.37. Sandbox `sysctl -n hw.ncpu` was denied and
made the two bounded mutation checks use their one-job fallback; elevated execution exposed 18 CPUs and each check
still capped itself at four jobs. Those two idle attempts exceeded 150 seconds. The single authorized final idle
measurement passed at 127.01 seconds with all 36 required rows and 36 controls, automatically classified idle at
load1 8.37 on 18 CPUs. Its slowest rows are recorded above. The loaded proof remains 188.93 seconds under 240 seconds.
The original idle and loaded criteria now pass; no stressors, control changes, or ceiling changes were used.

### Phases 6-7 local lane windows (2026-12-02, under `docs/decisions/standing-local-lane-approval-2026-12-02.md`)

Reported against the 150 s idle and 240 s loaded targets; not enforced, and not added to `checks/lane-budget.tsv`. Logs are local (ignored).

| lane | candidate | result | real s | load (1-min) | slowest |
|------|-----------|--------|--------|--------------|---------|
| required (run 1-3, 4th earlier run unlogged) | pre-9f21186 | FAIL (names.registry; claim.malformed; identity.not-last) | 68.56, 84.42, 75.13 | not recorded | check-rights 28-39 s |
| required (run 4) | 9f21186 | PASS 48/48, 48 controls | 79.28 | not recorded (idle/loaded unknown; below both targets) | check-rights 32, core-tests 20, core-mutants 19, poison-differential 18, checker-selftest 17 |
| required (run 5, after claim wording and doc changes) | bc5fcbd | PASS 48/48, 48 controls | 57.10 | not recorded | see lane5.log |
| required (run 6, W1 gap closure: 19 APU mutants, 3 new test cases, core-mutants 39 mutants) | 7310d22 | PASS 48/48, 48 controls | 94.77 | 12.22 at start (loaded; below the 240 s loaded target, above the 150 s idle target, which does not apply under that load) | check-rights 41, checker-selftest 26, core-mutants 26, core-tests 25, poison-differential 20 |
| required (run 7, S0 profile APU-label revision, first try) | 3783400 | FAIL 45/48: `runner-output` (`profile-record.invalid`: the runner hard-coded the old G4 confirmation date `G4:2026-11-11`); `claim-check` and `identity-validate` blocked behind it | 92.78 | 24.64 after the run (loaded) | check-rights 41, core-mutants 30 |
| required (run 8, final tree, `--require-clean --out build/check-p7c`) | 7495725 | PASS 48/48, 48 controls (run 20261202T050035Z-68566) | 58.71 (user 113.52, sys 108.42) | 7.36 at start | check-rights 22, core-mutants 18, core-tests 17, checker-selftest 12, poison-differential 12 |
| owner-local (`--out build/check-p7c-ol`) | 7495725 | PASS 2/2 (run 20261202T050140Z-39623) | 49.09 | 9.08 after the run (12.53 on the earlier reading) | scenario-replay 49, scenario-build 10 |
| owner-local | 9f21186 | PASS 2/2 | 44.90 | not recorded | scenario-replay 45, scenario-build 8 |
| scheduled (first) | 9f21186 | FAIL 10/11, ssts-spc700-upstream-pin E_ENV (vectors not fetched) | 395.27 | not recorded | seed-sweep-wide 381, cpu-vectors-full 79 |
| scheduled (rerun after fetching the pinned vectors) | 9f21186 | reported PASS by the main session; log not retained | - | - | - |
| required (Phase 8 measurement, `--require-clean --out build/check-p8-req`) | 33a82b4 | PASS 48/48, 48 controls (run 20261202T051857Z-75614) | 77.56 (user 133.67, sys 150.34) | 10.90 at start, 13.55 at end (loaded; below both targets) | not itemised |
| scheduled (full lane, retained) | d03540f | PASS 12/12, 8 controls (run 20261202T051114Z-7229) | 410.72 (user 248.07, sys 416.05) | 8.58 at start, 9.95 at end | seed-sweep-wide 396, spc700-vectors-full 137 (41 s alone, unloaded; control 81 s), cpu-vectors-full 83. Log retained at `build/evidence/scheduled-lane/d03540f-pass.log` (git-ignored; a copy of `build/p8-sched.log`; digest in `docs/evidence/phase8-evidence-digest.md`) |

Plan 02-08's standalone `core-mutants` check repeated the 14-mutant sweep later run by the required lane (21.74s standalone,
24s in-lane). Plan 02-09 repeated the same 14-mutant sweep: 26.82s standalone and 28s in-lane. Both runs are required by the
plan and lane contracts; this is measured duplicate work to revisit during planning. The slowest purity and mutant checks each
compile distinct mutations, so no shared build was added and no control or evidence class was removed.

## Phase 6 scenario toolchain and build rows (06-05)

Authority: `docs/decisions/G-cc65-toolchain.md` (owner batch 2). None of these rows is in the required lane, so the required lane
count is unchanged; none needs the network.

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| cc65-pin | scheduled | L0 | 60 | `cc65.control-detected` | the pinned cc65 record, its licence basis or decision record drift apart, or an installed pinned prefix stops verifying (offline; five mutated records are rejected with their own reasons) |
| scenario-expected | scheduled | L0 | 60 | `scenario.expected-stale` | the committed semantic expectations of the original "Frog Hop" scenario stop equalling what the authored rules and input script derive (needs only the C compiler) |
| scenario-build | owner-local | L0 | 300 | `scenario.control-detected` | the scenario stops building reproducibly with the pinned cc65 to the pinned ROM hash with a valid LoROM header; five mutations (ROM pin, header checksum, expectation, foreign assembler, identity record) are each rejected |

`scenario-build` runs only under `scripts/check.sh --lane owner-local`. It needs the git-ignored pinned prefix from
`/bin/bash scripts/cc65-toolchain.sh --install` (the only networked step, never run by a check). When the prefix is absent it exits 2
with the install command: it never passes and never skips quietly. A Homebrew or `PATH` `ca65` is never used; a `CA65`/`LD65`
override or a binary that no longer hashes to the install-time identity record fails with `cc65.binary-mismatch`. It does not run the
emulator; `scenario-replay` below does.

### Scenario replay row (06-06, PPU-02)

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| scenario-replay | owner-local | L4 | 300 | `scenario.replay-control-detected` | the original "Frog Hop" scenario stops replaying through the integrated core with its model-derived WRAM state block (`guest.wram.ADDR.WIDTH`) and hand-derived pixel colours (`fixtures/scenario/expected-pixels.expect`), or the oracle stops failing on a wrong WRAM value, wrong pixel, dropped input event, malformed `guest.wram` field, missing semantic guest assertion or changed ROM byte |

Owner-local because the ROM is generated-build-only (it needs the git-ignored pinned cc65 prefix; no ROM is committed), so no
required-lane row can replay it. Expectation grammar added by 06-06 (`consumer/expect.h`): `guest.wram.ADDR.WIDTH` (S0 only, WRAM
offset in lowercase hex below 0x20000, width 1 to 4 bytes, little-endian, read through `superfriendo_read_wram` after the final advance); a
`guest.wram` assertion now counts as the semantic guest assertion an S0 run requires (the `expect.guest-verdict` refusal stays for
an S0 expectation with neither a verdict nor a WRAM assertion); `video.fN.px(X,Y)` accepts N below 1024 (only `video.fN.w/h` stay
bounded to 64 frames). `REC_MAX_END` is now 600,000,000 units (about 1,678 NTSC frames of master clocks): `end=600000001` is refused
`recording.limit` in the required consumer tests (`bad-recordings.sh`), `end=600000000` is accepted by the parse-only cap test
(`recording_accept_cap`, no machine created), and `end=600000000` is accepted and run by `scenario-replay`.
The L4 claim record lives in `claims/owner-local/scenario-frog-hop-001.claim`, outside `claims/*.claim`, because a current claim
needs its evidence's PASS record in the same run and an owner-local check never runs in the required lane. Validate it structurally
with `checks/claim-check.sh --claims-dir claims/owner-local --results RESULTS` against an owner-local lane results file; until such a
run passes `scenario-replay` the claim is not citable and prints `claim.evidence-not-passed`.

## Phase 9 scenario rows

The original "Prism Pad" scenario (plans 09-04 to 09-07) is registered as three rows, none in the required lane
(they add nothing to the fast path). Each has a control that ends with its own reason and exit 1.

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| `prism-expected` | scheduled | L0 | 60 | `prism.expected-stale` | a committed `fixtures/prism-pad/expected-*.expect` differs from what `tools/prism-model.c` derives (no cc65 needed; the control edits a copy of the wm stage word) |
| `prism-build` | owner-local | L0 | 300 | `prism.control-detected` | the scenario stops building reproducibly with the pinned cc65 (`prism.nonrepro`), to the pinned ROM hash (`prism.rom-hash`), with a valid LoROM header (`prism.header`), or with an identity record naming the pinned binaries and the ROM (`prism.identity`, `cc65.binary-mismatch`); five controls (ROM pin, header checksum byte, expectation, foreign assembler through the `CA65` override, edited identity record) |
| `prism-replay` | owner-local | L4 | 300 | `prism.replay-control-detected` | the four recordings stop replaying with their assertions, or the oracle stops failing on a wrong value or pixel, a dropped input, a bad field, a changed ROM or a stale consumer build; seven controls (`prism.wram-wrong`, `prism.pixel-wrong` once per pixel file of wm, hd and m7, `prism.input-dropped`, `prism.expect-refused`, `prism.verdict-guard`, `prism.content`, `prism.stamp-stale`) |

An absent pinned cc65 prefix makes the two owner-local rows exit 2 with the install command
(`/bin/bash scripts/cc65-toolchain.sh --install`); they never skip and never pass.

Shared consumer build. `scripts/lib/consumer-stamp.sh` exposes `consumer_ensure`, used by `scenario-replay` and
`prism-replay`. It runs `checks/build-relocate.sh` only when `$CHECK_OUT/consumer-build/.stamp` differs from the tree
hash of the run (`CHECK_TREE_SHA256`, else the first field of `scripts/tree-hash.sh`, which covers tracked and untracked
files), and writes the stamp after a successful build, so the owner-local lane builds the consumer once. The seam
`CONSUMER_STAMP_TREE_OVERRIDE` replaces the tree-hash value for a comparison only: it prints `CONSUMER-STAMP rebuild-needed`
and returns 10 on a difference, and never builds or writes a stamp (the `prism.stamp-stale` control uses it with real
tree hashes of a temp copy of a consumer source file before and after a one-byte change). The rebuild is
build-relocate's `rm -rf` of `consumer-build`, so the two replay rows must not overlap; `checks/dag.tsv` orders
`prism-replay` after `scenario-replay`.

Expectation split. Each run's assertions are the model-derived state file `expected-RUN.expect` (WRAM words, report
fields, event counts, generated by `scripts/prism-expected.sh --write` from the authored rules) concatenated with the
hand-derived pixel file `expected-RUN-pixels.expect` (colours worked out by hand from `assets.spec` and the stage
contract, never from model output or an emulator run). One replay allows at most 64 asserts (`EXPECT_MAX_ASSERTS`);
the totals are short 27, wm 59 (27 + 32), hd 40 (27 + 13) and m7 50 (27 + 23). There are four recordings because the
recording limit is 600,000,000 clock units per file and one run holds at most 64 asserts and 4096 events: `short` is the
idle run, `wm` covers the window wipe and blend, `hd` the HDMA gradient and `m7` mode 7 with every preset. The state
assertions are generated and checked directly from the model, so this scenario has no `.wram` fixture files.

DMA constraint. The scenario uses only incrementing general DMA: every `$4300` control it writes is `$00` or `$01`,
so every general-DMA transfer has address-adjust bits 4-3 = `00`, and it never uses a fixed or decrementing source
(`fixtures/prism-pad/prism-pad.s`). Every DMA source is a ROM blob (`prism-assets.bin`, produced by
`scripts/gen-prism-assets.sh`) because the asset data is appended to the cartridge image by `.incbin`, not staged in
WRAM. The core decodes the full `$43n0` address-adjust field — bits 4-3 `00` increment, `01`/`11` fixed, `10`
decrement; bit 5 unused; bit 6 HDMA-indirect only — pinned by `dma.fixed-vram`, `dma.fixed-oam`, `dma.decrement`
and `dma.adjust-unused-bits`.

Boundary probes in `prism-replay`: `end=600000000` is accepted and run, `end=600000001` is refused `recording.limit`, and a
65-assert expectation is refused `expect.syntax`. The second `m7` run only compares its three digests with the first
(repeatability observation, not a statement about the picture).

### Phase 9 PPU rows

`checks/mutants.tsv` held 65 mutants plus the `none` control (66 rows) after the Phase 9 PPU additions and holds 77 plus `none` (78 rows) after the Phase 10 additions (DEV2-M6); see the
file for each mutant's declared failing set. The count is of table rows, not a coverage statement.

The L4 claim record `claims/owner-local/scenario-prism-pad-001.claim` follows the same rule as the Frog Hop claim: it is
not citable until `prism-replay` passes in the same owner-local run, and no run id is recorded until plan 09-08 supplies
one. No hardware, accuracy or compatibility claim is made by any of these rows.

### Phase 9 local lane windows (2026-12-02, under `docs/decisions/phase8-9-owner-batch-2026-12-02.md` item b)

Reported against the 150 s idle and 240 s loaded targets; not enforced, and not added to `checks/lane-budget.tsv`. Idle means
a 1-minute load under 4 at start. Logs are local (ignored). Candidate ae19a05 for every row below (clean worktree, `--require-clean`).

| lane | candidate | result | real s | load (1-min) | slowest |
|------|-----------|--------|--------|--------------|---------|
| required (`--out build/check-09-08-required`) | ae19a05 | PASS 48/48, 48 controls (run 20261202T072546Z-97357) | 98 | 4.78 at start (loaded; below both the 150 s and 240 s targets), 6.53 after | core-mutants 53, check-rights 27, core-tests 22, poison-differential 14, checker-selftest 13 |
| owner-local (`--out build/check-09-08-owner-local`) | ae19a05 | PASS 4/4, 4 controls (run 20261202T072813Z-3626); owner-local claims current with evidence passed | 72 | 5.62 at start, 7.60 after | scenario-replay 45, prism-replay 27, prism-build 11, scenario-build 8 |
| scheduled Phase 9 rows, run individually (not the whole lane, no wasm-replay, no fetch) | ae19a05 | `prism-build.sh --offline` PASS; `prism-build.sh --offline --control` exit 1 with `prism.expected-stale` (as intended); `scenario-build.sh --offline` PASS; `cc65-pin.sh` PASS | each under 2 | about 6.7 | none over 2 s |
| core-mutants standalone | ae19a05 | PASS, 65 mutants each detected by exactly its declared cases | 51 | 6.91 at start | n/a |
| required (documentation-corrections wrap-up, `--require-clean --out build/check-wrap`) | 93c53f1 | PASS 48/48, 48 controls (run 20261202T171508Z-45539) | not timed by the runner; about 180 (started 17:15:08Z, finished before 17:18Z) | 10.42 at end (loaded; core-mutants 111 s so the 150 s idle target is not shown met) | core-mutants 111, check-rights 46, core-tests 33, poison-differential 24, checker-selftest 21 |

## Phase 10 scheduled rows

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| fuzz-recording-parser | scheduled | L0 | 160 | `fuzz.planted-oob` | a seeded structure-aware input makes the recording parser, the ROM header validator or facade load crash, hang, return a refusal id outside the closed allowlist, refuse differently on repeat, change observable state on a refused load, allocate on a refusal, leak after destroy, or break the recording round trip |
| fuzz-snapshot-parser | scheduled | L0 | 128 | `fuzz.planted-oob` | hostile snapshot bytes make `superfriendo_restore` crash, hang, leak, allocate, return a refusal id outside the closed allowlist, change the machine on a refusal, accept an input that does not re-serialise byte-identical, or make two machines restored from the same bytes diverge (plan 11-05; see "Phase 11 snapshot fuzz"; no claim cites it) |

`fuzz-recording-parser` (plan 10-02, HRD-02) is `checks/fuzz-parsers.sh` over the in-tree driver `tests/fuzz/superfriendo_fuzz.c`: seeded
splitmix64 (the stream and the stated test vector are checked at start), structure-aware mutators over original seed inputs only
(`fixtures/l0/good.xkqr`, the single-mutation files of `consumer/tests/bad-recordings.sh`, a 65-digit `content_sha256` variant, the five
S0 images of `ensure_s0_fixtures`, the 32-byte `diag-l0` content of `scripts/gen-l0.sh`; no third-party seed, no ledger row), built with
direct Apple clang `-fsanitize=address,undefined -fno-sanitize-recover=all` into `$CHECK_OUT/fuzz`. No libFuzzer, no dependency, no
toolchain pin. The row is run standalone (`/bin/bash checks/fuzz-parsers.sh`, then `--control`), never as part of
`scripts/check.sh --lane scheduled`, which also contains `wasm-digest` and an 84 MB third-party fetch.

Default seed 20261202; iterations rec 300000, header 60000, facade 8000 (`SUPERFRIENDO_FUZZ_SEED`, `SUPERFRIENDO_FUZZ_N` override). The reach gate prints one
`REACH` line per allowlist id: every id has a count above zero or is declared unreachable by the driver with its reason (three ids:
`snes.header-truncated`, dominated by the two size gates; `snes.null-content` on the facade and `snes.null-envelope`, never passed
through `superfriendo_load`), and every target has accepted inputs (facade: both profiles), else `fuzz.reach-gap`. A new refusal literal in the
sources fails the preflight `fuzz.allowlist-drift` until the driver list is updated (a consistency check, not evidence).

Control (`--control`): the plants are applied to a `mktemp -d` copy of `c/`, `consumer/`, `include/` and `tests/fuzz/` (each old text
counted exactly once, else `ENV:`), the unmodified driver is relinked against the planted translation unit, and each must die under a
sanitizer: the recording plant (`if (n != want) return 1;` becomes `if (n == 0u) return 1;` in `consumer/recording.c`) is first reached at
index 20 of the default seed (stack-buffer-overflow in `parse_hex`), the header plant (the minimum-size guard and the truncated-header
guard of `superfriendo_core_snes_validate` both dropped in `c/core/sys.c`) at index 0 (heap-buffer-overflow in `superfriendo_core_snes_validate`; the minimum-size guard is what keeps the first corpus input in bounds); the
header plant also aborts the facade target (index 2), and each plant leaves the other target clean (checked by hand). A third scenario drops
`recording.syntax` from the allowlist and requires `FUZZ-FAIL fuzz.unknown-refusal` (first at index 4), and the clean build must pass at the
same seed and budget. All four met gives `FAIL-REASON: fuzz.planted-oob`; a missing abort gives `fuzz.control-passed` (shown once by hand by
deleting the first header edit from a scratch copy of the script: the header plant then did not abort and the control ended
`fuzz.control-passed`); a plant that changes nothing gives `fuzz.control-misapplied`.

Measured at candidate 4e619f87cb5a0edc7b5e32675c2cef74fab2d135 (local, under `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md`
items 2 and 3; standalone, not the whole lane): run 35 s (load 5.98 at start, 10.55 after), control 38 s (load 10.55 at start, 10.66 after),
so the pair is 73 s on a loaded machine (target at most 90 s). Timeout 160 s is four times the measured control. Scheduled lane estimate:
410.72 s at d03540f plus the 73 s of this row, about 484 s; stated, not run. The required lane gains no row; its reads of the new files are
`inventory-lint`, `bash32-compat`, `check-rights` and `check-ledger`.

What this does not test (not_tested): the snapshot parser (fuzzed by the separate row `fuzz-snapshot-parser`, see "Phase 11 snapshot fuzz"); coverage-guided discovery (the driver is seeded and
mutation based, and finds shallow and structural defects only); recording semantics beyond parse, content check and round trip;
`consumer/replay.c` file I/O and command-line parsing; a WASI build of the fuzzer; and the absence of defects: a clean run proves only that
the stated number of seeded inputs survived, and no claim cites this row.

`core-mutants` sweep time (plan 10-03 investigation, 2026-12-02): the required lane ran 190 to 238 s under load with `core-mutants` at 111 to 150 s of it.
Reusing the pristine test objects for the `c/core/sys.c` rows is safe (a mutated `.c` or `.inc` reaches the tests only through the per-mutant core object;
the include scan refuses reuse otherwise) and left the output byte-identical (77 detected by exactly their declared cases, none survived, `--control` unchanged),
but three alternating A/B pairs measured 69.7 s mean for both scripts (load 10 to 51), so the change was not kept. Per mutant, at load 57: copy 0.35 s,
core object 0.12 s, test build 0.35 s, 201 per-case process launches 2.75 s. The cost is the per-case launches under the owner-set weight 4;
a batch case runner or a higher job cap would be the next levers and each needs a design or cap decision. Wall time is load dependent, so the lane-budget row
stays the time control.

## Phase 10 required rows

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| claims-report | required | L0 | 30 | `claims.report-drift` | a claim, its rung or a not_tested line changes without the generated report changing |

`claims-report` (plan 10-03, HRD-03) is `checks/claims-report.sh` over the claim files (`claims/*.claim` and `claims/owner-local/*.claim`) and
`checks/inventory.tsv`. Regenerate with `/bin/bash checks/claims-report.sh --write`; the output has no dates, hashes or run results, so two runs are
byte-identical. `--check` is a drift diff against a fresh generation (`claims.report-drift`) followed by an independent coverage pass, by a different
code path (grep and awk over the committed report, not the generator), that every claim file has its section with status, profile, rung, statement and each
not_tested line verbatim and that every section has a claim file (`claims.report-uncovered`); the coverage pass is what catches a generator that drops a line
on both sides of the diff. The control plants a deleted not_tested line, a flipped rung, a removed section and an orphan section in temp copies, requires each token, and
accepts an untouched copy. The dag row has weight 1 and no edge: `claim-check` is a wildcard row, so an edge on it would be `E_CYCLE`; the row sits before
`identity-validate`, which must run last. The report lists claims and does not validate their statements. The required lane now has 49 rows.

## Phase 10 local lane windows

Run 2026-12-02 under `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md` items 2 and 3 (standing local-lane approval, continued through Phase 12);
local only, standalone rows, never the whole scheduled lane. Reported against the 150 s idle and 240 s loaded targets (idle means a 1-minute load under half of
`hw.ncpu`, here 9 of 18); the ceilings are not raised. Candidate X = 7c9ba92 for every row (clean tree, budget row `10-04` already committed). Logs are local
(ignored, `build/p10-04/`). The documentation commit Y that records this table differs from X by `docs/checks.md` only.

| lane | candidate | result | real s | load (1-min) | slowest |
|------|-----------|--------|--------|--------------|---------|
| required (`scripts/lane-budget.sh --plan 10-04`) | 7c9ba92 | PASS 49/49, 49 controls (run 20261202T192617Z-61169); `BUDGET plan=10-04 real=131.64 load1=11.37 ncpu=18 mode=loaded ceiling=240 verdict=ok` | 131.64 (user 303.62, sys 165.98) | 11.37 at start (loaded mode, so the 240 s ceiling applies; 131.64 s is also numerically under the 150 s idle target, which is not claimed as met because the load was not idle) | core-mutants 79, check-rights 30, core-tests 24, checker-selftest 15, poison-differential 13 |
| core-mutants standalone | 7c9ba92 | PASS, 77 mutants each detected by exactly their declared cases (78 rows with `none`) | 61.65 | 15.53 at start | n/a |
| claims-report `--check` | 7c9ba92 | PASS, 13 claim sections match a fresh generation and cover every claim file | 0.55 | 11.63 at start | n/a |
| fuzz-recording-parser, standalone run (seed 20261202, rec 300000, header 60000, facade 8000) | 7c9ba92 | PASS (`FUZZ-OK` x3; wall=19s by its own clock) | 18.24 | 11.63 at start | n/a |
| fuzz-recording-parser `--control` | 7c9ba92 | exit 1, last line `FAIL-REASON: fuzz.planted-oob` (the control's required result) | 19.82 | 9.95 at start | n/a |
| claim-lint, inventory-lint, bash32-compat, check-names | 7c9ba92 | each PASS (exit 0) | 0.12, 0.05, 0.79, 1.24 | 8.2 to 9.5 | n/a |
| check-rights `--history` | 7c9ba92 | PASS (`RIGHTS clean files=643 blobs=1521`, 4 reviewed false-positive dispositions) | 24.20 | 9.47 at start | n/a |

Fuzz pair at X: 38.06 s of runner wall time at load 10 to 12 (run plus control), below the 90 s target and the 73 s measured in plan 10-02. Scheduled lane
estimate: 410.72 s at d03540f plus the measured fuzz run (about 19 s), about 430 s, or about 450 s counting the control; stated, not run.

Critical path of the required lane: `core-mutants` (79 s of 131.64 s) under the owner-set weight 4, then `check-rights` (30 s); no target was missed, so no
gap-closure plan is raised. DEV2-M6 measured sweep record (mirrored from `docs/decisions/phase2-deviations.md`): baseline 65-mutant sweep 76 s at load 2.74 at
start; the 77-mutant sweep 90 s at load 6.51 at start (commit 254dd36), about 14 s (18 percent) more for 12 more rows, indicative only; a 69.7 s mean for both
scripts in the plan 10-03 A/B pairs; and this plan's standalone sweep, 61.65 s at load 15.53 at start, and 79 s inside the lane. Wall time is load dependent, so
the lane-budget row stays the time control.

## Phase 10 verifier response: limits that stay

Findings of `.planning/phases/10-evidence-hardening/10-INDEPENDENT-VERIFICATION.md` that are declared rather than fixed (full table: `.planning/phases/10-evidence-hardening/10-VERIFIER-RESPONSE.md`).

- `prism-replay.sh` has no control for its held-equals-asserted count guard or its second-m7-run digest comparison (I1): both are defence in depth and a control would need a replay that exits 0 with missing `ASSERT-OK` lines, or a non-repeatable replay; neither can be produced without changing the replay binary. The guards are read-checked only.
- The `fuzz-parsers.sh` allowlist-drift preflight compares ids with the prefixes `snes.`, `content.` and `recording.` only (I2): an id with a new prefix is not seen. Digits in an id are now covered.
- `checks/lane-budget.tsv` rows hold ceilings only (I3); the measured required-lane times are recorded in this file and in the comment above the rows, not in a column. Phase 8 criterion 3 is read that way.
- `claims-report.sh` enumerates claim files with one function in both the generator and the coverage pass (I7): a claim file in a subdirectory of `claims/` other than `owner-local/` or with a suffix other than `.claim`, is invisible to both; `reviewed=` and `evidence=` are covered only by the drift pass. Nothing else enumerates claim files, so a stray one is a review item, not a failure; the report validates nothing about statements.
- Phase 8 success criteria 1, 2 and 4 (the 256,000 spc700 run, the retained scheduled-lane log, the native vs WASI window) were read, not reproduced, by the independent verifier: it worked from a single-commit clone without the git-ignored vector cache or the log. The evidence stays the owner-run records in this file and in `docs/evidence/phase8-evidence-digest.md`.

Plan 10-05 follow-up candidate 771c2c3 (clean tree): required lane PASS 49/49, `BUDGET plan=10-05 real=102.82 load1=5.21 ncpu=18 mode=idle ceiling=150 verdict=ok`, slowest core-mutants 61 s, check-rights 24 s, core-tests 20 s; standalone core-mutants PASS 77 in 55 s (load 7.02), prism-replay run and control PASS in 15 s each, check-rights `--history` clean in 20 s; fuzz-parsers run and control (with the new reach-gate control) on 6f226a8. Two earlier attempts failed (a tree change during the run; a claim statement over 200 bytes) and are recorded in `10-VERIFIER-RESPONSE.md`.

## Phase 11 snapshot format (plan 11-01, STA-01)

The S0 machine snapshot (format id `superfriendo-save-v1`, registry rows `save_magic`, `save_ext`, `snapshot_format`, `digest_domain_state` in `docs/identifiers.tsv`) is
experimental: no ABI promise and no cross-version promise (a restore of any other version is refused). Code: `c/core/snap.inc` (header, CRC-32C, staged restore),
two facade entries `superfriendo_snapshot` and `superfriendo_restore` that only loop and map statuses, contract text in `include/superfriendo/superfriendo.h`.

- Layout: 64-byte header (magic `XKQS`, version byte 2 (1 before Phase 80; a version 1 snapshot is refused `snapshot.version`), three zero bytes, header_len, 24-byte NUL-padded profile id `s0-ntsc-lorom`, content size, content CRC-32C, the
  three facade-only scalars, payload_len), then the exact bytes of `superfriendo_core_sys_write_state` (528408 for S0), then a 4-byte CRC-32C trailer: 528476 bytes. The payload
  section table is `consumer/state_layout.h`, derived by hand and sum-checked by case `snap.layout-sum`.
- Refusal ids: `snapshot.magic`, `snapshot.version`, `snapshot.length`, `snapshot.crc`, `snapshot.profile`, `snapshot.content`, `snapshot.trailing` (structural, plan 11-01),
  `snapshot.reserved`, `snapshot.field`, `snapshot.fault` (zero words, `pad0` in {0,4}, CPU ranges; the complete per-field range table is plan 11-02) and `snapshot.facade`
  (plan 11-02). Check order: size, trailer CRC, header fields, payload validation, commit; a refusal changes nothing.
- Excluded from the payload by design and reset by every restore to their `superfriendo_core_sys_init` values: trace ring, `trace_count`, `trace_mark`, `trace_fold`,
  `trace_overflow`, `sync_policy`, `snes_line_obj_color`, `snes_line_obj_prio`, `snes_ppu_math_pad`, `snes_reserved0`, `snes_reserved`, `snes_apu_pad`, and the
  Phase 31 first-fault provenance block `fault_code`, `fault_stage`, `fault_pc`, `fault_pbr`, `fault_opcode`, `fault_clock`, `cpu_opcode`, `fault_pad`. `sizeof(superfriendo_core_sys)` is
  pinned at 529792 by a `_Static_assert` in `c/core/sys.h` and by case `snap.size-pin`: a struct change needs a format-version decision and a write_state/read_state edit.
- Binding: CRC-32C detects accidental damage only and is trivially forgeable; the content CRC in the header is not a binding to the cartridge. Identity is the runner's
  SHA-256 sidecar (plan 11-03).
- Cases (all in `checks/core-tests.expected`): `snap.crc32c-vector`, `snap.roundtrip-tracer`, `snap.write-read-write`, `snap.read-write-identity` (random payload round trip for
  every byte, including fields the three guests never touch), `snap.restore-used-machine`, `snap.header-canonical`, `snap.size-pin`, `snap.layout-sum`, `snap.capture-midframe`,
  `snap.capture-dma`, `snap.capture-queued-audible`; plan 11-02 adds `snap.field-ranges`, `snap.reserved-words`, `snap.fault-refused`, `snap.facade-fields`, `snap.refusal-leaves-state`,
  `snap.differential-preflight`, `snap.restore-then-advance`, `snap.used-machine-poison`. The facade pair has the same round trip as the installed contract case `snapshot-roundtrip` (row `s0-replay`; the
  mutant harness links the core object only, so no core case may call `superfriendo_*`). The range table above is complete as of plan 11-02, so a consumer or runner may now call `superfriendo_restore`; it is a validity check, and the CRC-32C is still not an integrity guarantee.
  Installed contract cases of plan 11-02 (row `s0-replay` and the CTest list): `snapshot-size-query`, `snapshot-too-small`, `snapshot-null-rules`, `snapshot-l0-unsupported`,
  `snapshot-before-load`, `restore-before-load`, `restore-wrong-content`, `restore-flip-regions`, `restore-refusal-twin`, `snapshot-no-allocation`.
- Limit stated now: the three capture guests leave some fields at zero (SPC700 timer stage, HDMA state, mode 7 registers); only `snap.read-write-identity` sees an omission
  there. Plan 11-02 reworked that case: it overlays the base machine and patches every ranged row to a random in-range value.

Not tested by plan 11-02 (stated, not hidden): the catch-up overflow terms near 2^64 (the clock, audio and line catch-up arithmetic at values above 2^62) are accepted or refused by
the replayed preflight conditions but never exercised by a case; intra-struct overreads (a bad index inside one struct that stays inside the allocation) are not visible to
ASan, so the hostile cases prove refusal by id, not by sanitizer; hostile cases poke struct fields on a copy and then serialize (payload offsets in `snap.inc` were found by
a poke-and-find tool and verified independently by the poke cases), so a byte offset the table and the serializer both get wrong in the same way is not detected by those cases
alone; fault values 1 and 2 are payload edits only, fault 3 is also driven by a real preflight rejection; no claim of hardware accuracy or compatibility follows from any of this.

### Per-field range table (plan 11-02, written before the validator and the cases)

Rule per row: `field | rule | consumer or producer line`. Every row was traced to a consumer (an index, a loop bound, a divisor or a decision) or to the only producer
that fixes the width; a value any real run can produce is never refused. Source files: `S` = `c/core/sys.c`, `D` = `c/apu/dsp.c`, `P` = `c/apu/spc700.c`,
`F` = `c/facade/facade.c`, `B` = `c/core/bus.inc`, `Q` = `c/core/sched.inc`. "Scheduler rows" are exactly the conditions of `snes_events_preflight`
(S:532-583) evaluated at t = the payload clock (a restore sits on an advance boundary, where `sched_settle_to(clock)` has run, so t is the clock), plus the
boundary invariants that settle establishes (event cursor and audio clock equal the clock, no pending line); a differential case proves the two validators agree
(`snap.differential-preflight`). Refusal class: `snapshot.field` unless named.

| Group | field | rule | source |
|-------|-------|------|--------|
| CPU | fault | must be 0; payload fault 1, 2 and 3 are `snapshot.fault` (the CPU-only restore accepted 1 and 2) | cpu_exec.inc:667, `snap_payload_check` |
| CPU | pins_emx | must be 0 at a boundary, class `snapshot.fault` | cpu_exec.inc:667 (in-step value only) |
| CPU | c x y s d pc, dbr pbr p, e, halt, pend | 16-bit, 8-bit, 1 bit, at most STP, 4 bits | `cpu_state_ranges_ok` (shared, unchanged) |
| system | flat_mode, flat_bytes | 0 (the S0 machine has no flat map; flat_bytes is set only with flat_mode) | S:245, B flat paths |
| system | pad0 | 0 or 4 (sampled I bit); pad1..pad7 zero (`snapshot.reserved`) | sched.inc:126, cpu_exec.inc:560,596 |
| system | memsel | at most 1 | B:295, S:1281 |
| system | hold_owner | at most SUPERFRIENDO_HOLD_EXT1 (5) | B:336 |
| system | latch_cpu latch_ppu1 latch_ppu2 latch_cpuint | at most 0xFF | B:77-81, B:245, S:251-254 |
| system | probe_enabled | at most 1 (the probe device is a test fixture; its other words are consumed only when enabled and are not indexed) | Q:7-14 |
| beam | snes_line, snes_horizontal | below 262, below 1364 | S:532 |
| beam | snes_vblank, snes_pending_frame, snes_nmi_status, snes_irq_status | at most 1 | S:533-535 |
| beam | snes_ack_pending | at most 2 | S:535 |
| beam | snes_field | at most 1 | S:1434 (only writer sets 0) |
| beam | snes_region | SUPERFRIENDO_SNES_REGION_NTSC (the profile id is `s0-ntsc-lorom`) | S:405 |
| beam | snes_nmitimen | no bit outside 0xB1 | S:1276 |
| beam | snes_h_timer, snes_v_timer | at most 0x1FF | S:536 |
| scheduler | snes_event_cursor | equal to the clock (preflight: at most t; settle ends by setting the cursor to t, so at a boundary it equals the clock) | S:533, S:1455 |
| scheduler | audio epoch, clock | epoch at most audio clock; audio clock equal to the clock (preflight: at most t; settle sets it to t) | S:493, S:516 |
| scheduler | audio remainder, reserved | below 2684659, 0 (`snapshot.reserved`) | S:494 |
| scheduler | audio frame_origin_total, samples_total, snes_apu_dsp_n | origin at most total; dsp_n equal to total; total at most clock (each sample needs at least 512 clocks of elapsed time) | S:495-496, S:500-506 |
| scheduler | snes_apu_cycles | at least total * 32 + remainder * 32 / 2684659 (the catch-up loop runs the SPC700 until the cycle count reaches that target; a smaller value makes the next advance run for an unbounded time) | S:448-456 |
| scheduler | input head, count | below 16, at most 16 | S:556 |
| scheduler | input has_last, pad_buttons, manual_latched, manual_index, manual_strobe, pad_read_pending | at most 1, 0x0FFF, 0x0FFF, 17, 1, 1 | S:557-559 |
| scheduler | auto_captured, auto_published, auto_busy | at most 0xFFFF, 0xFFFF, 1 | S:560 |
| scheduler | input_last_at | at most 2^62; with has_last 0 both input_last_at and count are 0; with count above 0, last_at at least the cursor | S:561-563 |
| scheduler | auto_start_at, auto_end_at | start non-zero needs busy 0 and end at least start; busy needs start 0 and end non-zero; idle needs end 0; non-zero values at least the cursor | S:564-568 |
| scheduler | input queue entries | each queued time at most 2^62, at least the cursor, not decreasing; each state within 0x0FFF; the last queued time equals input_last_at; applied plus the number of due entries does not overflow | S:572-583 |
| scheduler | next_line_clock | above the clock: settle leaves no pending line. The preflight alone would accept up to 262 pending lines, but the first line event it would then process is earlier than the audio clock, which `snes_audio_advance` refuses (fault); the differential case found this drift (scenario `next_line_pending_many`) and the restore refuses the whole class | S:585-601, S:1370-1384, S:493 |
| PPU | inidisp, bgmode, bg1sc, bg2sc, bg3sc, bg12nba, bg34nba, vmain, cgram_latch, tm | inidisp at most 0x8F, the rest at most 0xFF | S:676-683, 696-726 |
| PPU | vram_addr, cgram_addr | at most 0x7FFF, at most 0xFF | S:613, 684-685, 709 |
| PPU | cgram_write_high, cgram_read_high, read_pending | at most 1, 1, 9 (codes 7/8/9 are the $213F/$213C/$213D post-read selector actions added in Phase 61) | S:snes_ppu_write (CGRAM arms), snes_read_effect ($213C/$213D/$213F arms), snes_after_access |
| PPU | obsel, oam_addr, oam_latch, ofs_latch, hofs_latch, hofs[4], vofs[4] | 0xFF, 0x3FF, 0xFF, 0xFF, 0xFF, 0x3FF, 0x3FF | S:537-541 |
| PPU | w12sel w34sel wobjsel wh[4] wbglog wobjlog ts tmw tsw cgwsel cgadsub | at most 0xFF | S:542-546 |
| PPU | fixed[3], m7sel, m7[4], m7x, m7y, m7hofs, m7vofs, m7_latch | 31, 0xFF, 0xFFFF, 0x1FFF each, 0xFF | S:546-551 |
| PPU | snes_ppu_mosaic | at most 0xFF (a `$2106` write stores the 8-bit data byte; bit 4-7 are the block size and bits 0-2 the per-layer enable) | S:807 ($2106 arm), 1084 |
| PPU | snes_ppu_bg4sc | at most 0xFF (a `$210A` write stores the 8-bit data byte; bits 7-2 map base, bits 1-0 map size) | S:snes_ppu_write ($210A arm), snes_m0_bg_pixel |
| PPU | snes_ppu_stat | at most 0x3FF (bit 0 time_over, bit 1 range_over, bit 2 oam_prio_enable, bits 9:3 oam_prio_base 0..127, bit 10 always 0) | S:snes_ppu_write ($2103 arm), snes_obj_line |
| PPU | snes_ppu_beam | at most 0x1FFFFF (bits 8:0 latched OPHCT, 17:9 latched OPVCT, 18 counter_latch, 19 ophct_byte, 20 opvct_byte) | S:snes_read_effect, snes_after_access, snes_device_word |
| PPU | wrmpya, wrdiv, rddiv, rdmpy | 0xFF, 0xFFFF, 0xFFFF, 0xFFFF | S:555 |
| DMA | snes_dma_regs (88 words) | each at most 0xFF | S:1274 (data and 0xFF), 1123, 1185 |
| DMA | pending_mask, active, channel, pattern_index | at most 0xFF, 1, 8, 3 | S:1270, 1735, 1721-1727, 1824 |
| DMA | active transfer | channel below 8 and its pending bit set; pattern_index below the pattern length of the channel's mode; every pending channel has remaining in 1..65536 equal (modulo 65536) to its count registers; every other channel has remaining 0 | S:1739-1769, 1815-1824, 1844-1847 |
| DMA | snes_dma_remaining | each at most 65536 | S:1740, 1765 |
| DMA | snes_wrio_inv | at most 0xFF (the `$4201` output latch stored inverted, so zero means `$FF`; it consumes a former DMA reserved word) | S:snes_write, snes_read_effect, snes_device_word |
| DMA | snes_vram_prefetch | at most 0xFFFF (the VRAM read buffer that `$2139/$213A` return; it consumes the last former DMA reserved word) | S:snes_ppu_load_vram_prefetch, snes_device_word |
| HDMA | snes_hdma_enable, snes_hdma_state[8] | at most 0xFF, each at most 0x7F03 (bits 8-15 hold the frame-start DMAP control latch, whose bit 7 is never latched: B-to-A is a refusal) | S:552-554 |
| HDMA | snes_wram_port_addr | at most 0x1FFFF (the 17-bit `$2181-$2183` WRAM transfer address; a `$2180` access indexes `wram[]` with it and increments modulo 0x20000) | S:1943-1960, S:2168 |
| SPC700 | flat | 0 | P:93-100 (flat selects the plain RAM map) |
| SPC700 | ctl | no bit outside 0x87 | P:74 |
| SPC700 | dsp_wr_flag | at most 1 | P:80, S:458 |
| SPC700 | timer_out[3], timer_div[3] | at most 0xF; timer_div[0..1] below 128, timer_div[2] below 16 | P:105-116 |
| SPC700 | pad0[3] | zero (`snapshot.reserved`) | P:266 |
| S-DSP | v_counter[8] | below 16 shifted left 12 = 65536 (the first hostile value is 0x10000: `v_buf[v][pos]` with pos 16) | D:202-204, 230-232 |
| S-DSP | echo_pos | below 30720 (15 * 2048, the longest echo; the address adds it to reg 0x6D shifted left 8) | D:255-257, 282-283 |
| S-DSP | counter | at most 0x77FF | D:166 |
| S-DSP | noise | at most 0x7FFF (15-bit register) | D:167 |
| S-DSP | kon_latch | at most 0xFF | D:71, 162 |
| S-DSP | v_mode[8], v_on[8], v_kon_delay[8] | at most 3, 1, 5 | D:112, 117-118, 128-135 |
| S-DSP | v_env[8] | 0..0x7FF (clamped) | D:153-155 |
| S-DSP | v_buf[8][16], v_hist[8][3], fir_l[8], fir_r[8] | -16384..16383 (15-bit wrap of decoded samples; FIR taps hold the echo word shifted right 1) | D:98-99, 233-235, 262-263 |
| S-DSP | v_prev_out[8], out_l, out_r | -32768..32767 (the products below are computed in int32) | D:195, 216-217, 284-285 |
| S-DSP | pad0[8] | zero (`snapshot.reserved`) | dsp.h |
| facade | advanced | 0 or 1, and 1 exactly when the payload clock is above 0 (`snapshot.facade`) | F:225, 282, 203 |
| facade | last_audio_samples | at most min(8192, payload samples_total) | F:202, 279-286, S:472-475 |
| facade | last_master_delta | at most the payload clock | F:201 |

Not ranged, by consumer review: DSP `v_addr` (a 16-bit address, masked at every use), raw register files and RAM, SPC700 registers, `timer_stage`, `timer_target`, `dsp_addr` (masked
by 0x7F), `dsp_wr_addr`, clock words that only meet comparisons (`clock`, `accesses`, `hold_until`, `stall_total`, `inj_*`, `poll_clock`, `nmi_edge_at`, `irq_assert_at`,
`snes_dma_last_start/end`, `snes_dma_bytes_total`, frame ids and times, `snes_ppu_log` and its count, which is masked into the ring), and the excluded fields. A hostile value in
one of these changes the guest-visible result or faults gracefully (time-range or invariant fault from the scheduler), never an index or an unbounded loop.

Mutant declaration added by plan 11-01 (hand-derived, not copied from an observed set): `cpu-emx-leak` leaves `pins_emx` at its in-step value (bits 4-6, non-zero in the
S0 guests) after every instruction, while the CPU contract says it is 0 outside a step. The snapshot restore refuses `pins_emx != 0` as `snapshot.field` (11-ADVERSARIAL item 7),
so every case that restores a machine advanced by instructions must fail under this mutant: `snap.capture-dma`, `snap.capture-midframe`, `snap.capture-queued-audible`,
`snap.header-canonical` (its accepted control), `snap.restore-used-machine`, `snap.roundtrip-tracer` and `snap.write-read-write`. `snap.read-write-identity` patches `pins_emx` to 0 by
hand and `snap.layout-sum` never restores, so neither is declared; the sweep observed exactly these seven.

Mutant declaration added by plan 11-02 (hand-derived before the sweep was read): `cpu-emx-leak` also fails every new 11-02 case that restores a legally captured
machine, because each of them takes its legal baseline from a machine advanced by instructions and the restore refuses `pins_emx != 0` as `snapshot.fault`: `snap.field-ranges`
(its legal neighbours), `snap.reserved-words`, `snap.fault-refused` (its accepted baseline), `snap.facade-fields`, `snap.refusal-leaves-state` (its accepted control),
`snap.differential-preflight`, `snap.restore-then-advance` and `snap.used-machine-poison`. The 11-01 set is unchanged and `snap.read-write-identity` still patches `pins_emx` to 0
by hand, so it is not declared. No other mutant row changed and the mutant count stays 77.

## Phase 11 runner snapshot round trip (plan 11-03, STA-01)

Row `snapshot-roundtrip` (`checks/snapshot-roundtrip.sh`, control `--control`, token `snapshot.roundtrip-differs`; dag row with edges on `gen-l0-repro`, `build-relocate` and
`s0-source`, no edge on the wildcard rows). It reads the lane's moved sanitized runner (`consumer-build/superfriendo-replay`), the original S0 PASS and FAIL images and the non-silent tone image (ensured from its own ledger-bound family by `scripts/lib/ensure-tone-fixtures.sh`); in the lane a
non-current prerequisite is an `ENV:` exit (never a rebuild over files other rows read), a standalone run rebuilds as `s0-replay` does. The runner options and the accumulator table
are in `docs/runner.md`; the sidecar format id is the registry row `snapshot_sidecar_format` (`superfriendo-snapshot-sidecar-v1`).

Capture points (hand-derived in the script header, then PROVEN in the snapshot payload at the offsets of `consumer/state_layout.h`; a point whose property is absent fails with its
own token `snapshot.capture-point-empty` instead of passing vacuously). The grid is the runner's own: chunk n ends at 1364 n plus the accumulated instruction overshoot (about 5 clocks per
chunk here).

| point | recording (original PASS guest, seed 0123456789abcdef, pad 0x0a52) | chunk | property proven in the payload | derivation |
|-------|------------------------------------------------------------------|-------|-------------------------------|------------|
| `dma20` | end 120000, event at 47352 | 20 | `snes_dma_active` = 1 and the pending mask nonzero | the transcript transfer is 0x1800 = 6144 bytes at 8 clocks per byte = 49152 clocks; chunk 20 ends near 27300 to 27400, below 49152, so it is inside the window for any start that falls in the first 20 chunks (the start is observed through the payload property, not derived) |
| `mid60` | same | 60 | frames equal to the previous row, `snes_dma_active` = 0, INIDISP = 0x0F | chunk 60 ends near 82000, after the transfer and before the first frame at 98801 = 1364*262 - 258567 (completes in chunk 73) |
| `queued1` | end 90000, event at 1619 | 1 | `snes_input_count` == 1 (plan 11-09; read at the offset named `SNAP_O_snes_input_count` in `c/core/snap.inc`) and audio samples counted >= 1 | the event is queued at the top of chunk 1 (1619 <= 1364 + 256) and applies only when the clock reaches 1619; chunk 1 ends at 1400 |
| `after100` | end 470000, event at 47352 | 100 | frames >= 1 and sidecar `audio_boundary_clock` = 98801 | chunk 100 ends near 136500, after the first frame (time_consumed 98801, the `frame-red` figure of `s0-replay`); the tail completes frame 1 at 98801 + 357368 = 456169 |
| `tone620` | `tone900`: the original non-silent APU guest (`fixtures/s0/diag-s0-tone.spec`), end 900000, event at 47352 | 620 | the snapshot payload's `audio_ring` section (32768 bytes at `sec_off audio_ring`) has a nonzero byte and the straight-through `audio.s16le` up to `4 * audio_samples_total(row 619)` has a nonzero byte | the frame clock is guest-independent: frame 1 completes at 98801, frame 2 at 456169 and frame 3 at 813537, all before chunk 620 ends near 845680; the APU guest's note is present by the end of frame 3 (`apu.ipl-upload-note` runs exactly three frames), so the ring and the resumed tail are nonzero without assuming the first nonzero sample's exact clock |

The `tone620` point sets `RUN_CONTENT` to the tone image and `RUN_AUDIO_OPT` to `--allow-nonsilent-audio` (owner option A, 2026-12-10) for both the straight-through and resumed runs; the flag skips only the per-byte S0 silence gate for this deliberately sounding guest and the resumed run needs it because the gate applies to every chunk. After `compare_resume` succeeds, `run_point` calls `tone_tail_check` on the resumed `audio.s16le` (the exact tail the comparison uses) and fails with the sub-token `snapshot.tone-silent` when every byte is zero, so the audio comparison cannot pass as a constant of zeros.

Comparisons (all derived from the straight-through run, never from the resumed run), per point: (a) the final snapshot file of the straight-through run equals the resumed run's; (b) the
progress rows of the resumed run equal the straight-through rows from chunk index N on, byte for byte, indices continuing, and the resumed tail is not empty; (c) `audio.s16le` equals the
straight-through bytes from `4 * audio_samples_total(row N-1)` and `video.raw` equals the straight-through frames from the first frame after row N-1 (offsets from `streams.tsv`); (d) a snapshot
taken immediately after the restore equals the original snapshot file (restore-then-resnapshot idempotence); (e) the guest-report expectations (verdict 0x600d, the DMA tile result, both pad
captures, one applied event; hand-derived from the guest, the `frame-red` vocabulary) are satisfied by the resumed run, and the final `progress.*`, `video.frames`, `audio.*` and `guest.report.*`
lines of both runs are equal; (f) a run without the capture options produces byte-identical raw streams and equal digests (capture does not perturb). Whole-run SHA digests of a
resumed run are never compared (the contexts cannot resume; the resumed manifest says `replay_digest_scope=tail-after-resume`).

Controls (`--control`, each scenario must fail for its own reason, a scenario that passes is `snapshot.control-passed`, a plant that changed nothing is `snapshot.control-misapplied`):
`omitted-field` copies `c/` and `include/` to a work directory and makes `snes_ppu_inidisp` invisible on BOTH sides (the write side stores 0, the read side skips it), rebuilds the core and
facade, links them with the lane's own consumer objects and runs `mid60`: the guest set INIDISP to 0x0F before chunk 60 and the restored machine keeps the power-on 0 (brightness 0), so the
first resumed frame differs (observed: `final-snapshot video-bytes` differ; the progress rows and the audio count are equal, so only a stream-content comparison can see it, which is why (b) alone
would not be enough); `wrong-content` (another image: `resume.content-sha256`; the sidecar forged to the other image and a recording bound to it so the runner gates pass: core `snapshot.content`);
`flipped-bytes` (one byte in the header scalars, WRAM, VRAM, ARAM and the trailer: `resume.snapshot-sha256` while the sidecar still holds the old hash, `snapshot.crc` once the hash is
recomputed, because CRC-32C covers header and payload; flips that keep a valid CRC need a CRC-32C and stay in the contract case `restore-flip-regions`); `recording-mismatch` (a changed
event time, and a changed trailing event that differs only in the tail: `resume.recording-sha256`, before any output directory exists); `capture-point-empty` (the dma, queued-input and
after-frame properties refused on a mid-frame snapshot); `tone-silent` (the tone property refuses the all-zero mid120 snapshot, the branch `run_point` maps to `snapshot.capture-point-empty`); `tone-tail-silent`
(the silent mid120 resumed tail is refused with `snapshot.tone-silent` by the same `tone_tail_check` the tone point calls); `field-swap` (a copy of `snap.inc` with two same-size `SNAP_O_*` values swapped
must fail the core compile through the per-field static-assert guard; a compile that succeeds is `snapshot.control-passed`, and a compile that fails without the guard message is `snapshot.control-misapplied`).
The control first proves the clean comparison at `mid60` passes.

Same-size serialized-field guard. `c/core/snap.inc` carries one `_Static_assert` per `SNAP_O_*` offset, pinning every serialized field offset. A same-size reorder of two fields, which the `sizeof`
pin cannot see, fails the build. A consistent reorder of the sequential writes in `superfriendo_core_sys_write_state`/`snap_commit` that leaves every macro unchanged is NOT detected by this guard
and remains a stated limitation; detecting it needs a golden serialized vector, which is out of scope here.

Limits (stated): the four original points use the silent diagnostic guests, so their audio bytes and ring are all zero and their audio comparison proves the sample counts, not waveform content (the
audible ring is also covered at core level by `snap.capture-queued-audible`); the fifth point `tone620` proves nonzero bytes replay identically and the ring is nonzero, not a specific waveform or any
audio-fidelity claim; the fourth point `after100` was added to the plan's three because a nonzero `audio_boundary_clock` is otherwise never exercised; the shell check cannot recompute CRC-32C, so
the id predicted for each flip is `snapshot.crc`; nothing here is a hardware, accuracy or compatibility statement, and the WASI half is not run.

## Phase 11 snapshot mutants (plan 11-04, STA-01)

`checks/mutants.tsv` holds 89 mutants plus the `none` control (90 rows) after plan 11-04 (DEV2-M7 in `docs/decisions/phase2-deviations.md`: named ceiling 91, the exact count 89 now and
91 after plan 11-06's two trace-read rows; the named ceiling and `EXPECT_MUTANTS` in `checks/core-mutants.sh` change together at each step). The twelve new rows mutate one value or one guard
of one uniquely named line of `c/core/snap.inc` (eleven rows) or of the snapshot writer in `c/core/sys.c` (one row) and never delete a loop. Classes and cases (each declared set was derived by hand
from the case operands and committed before the sweep that first included the row, the derivation is in the table header):

| row | class | killed by exactly |
|-----|-------|-------------------|
| `snap-version-ignored` | header version check | `snap.refusal-leaves-state` |
| `snap-crc-skipped` | trailer CRC compare | `snap.header-canonical`, `snap.refusal-leaves-state`, `snap.roundtrip-tracer` |
| `snap-payload-len-larger` | payload length bound (larger accepted) | `snap.refusal-leaves-state` |
| `snap-profile-first-byte` | profile id compared on byte 0 only | `snap.header-canonical` |
| `snap-content-crc-removed` | content CRC binding | `snap.refusal-leaves-state` |
| `snap-restore-input-count-zero` | restore commit of the input queue count | `snap.capture-queued-audible` |
| `snap-restore-pending-frame-zero` | restore commit of `snes_pending_frame` | `snap.write-read-write` |
| `snap-restore-inidisp-zero` | restore commit of a stream-relevant PPU register | `snap.capture-midframe`, `snap.header-canonical`, `snap.read-write-identity`, `snap.write-read-write` |
| `snap-dsp-vcounter-bound` | range bound shifted by one (S-DSP voice counter) | `snap.field-ranges` |
| `snap-write-dma-bytes-total-zero` | writer-side source value | `s0.dma-stall`, `snap.layout-sum`, `snap.read-write-identity` |
| `snap-reset-trace-count-skipped` | excluded-field reset on restore | `snap.restore-used-machine`, `snap.used-machine-poison` |
| `snap-write-fault-refusal-removed` | fault refusal on the write side | `snap.fault-refused` |

Sweep records (standalone `checks/core-mutants.sh`, one run each, load is the 1-minute average at start): baseline of the 77 mutants on `ca62e05`: 48 s at load 2.30; tracer sweep of 78
at `5f35198`: 61 s at load 5.29; sweep of 89 at `1f2e0f1`: 66 s at load 6.40 (each of the twelve rows detected by exactly its declared set on the first sweep, no correction, no equivalent
row). The loads differ, so the differences are indicative and not a gate; there is no automatic time gate (DEV2-M7). The `--control` run prints `MUTANT none survived` and
`FAIL-REASON: mutants.survived` and exits 1.

What the kills prove, and what they do not: each kill proves that the named cases detect that single-line substitution. It is not a coverage statement and not a hardware, accuracy or compatibility
statement. Not tested by any mutant: the content SIZE compare (no case restores into a machine with a different image size, so a mutant of it would be equivalent against the cases), the header
length compare, the restore-side `fault` and `pins_emx` refusals, the `pad0` accepted set, an APU-side restore commit (for example the S-DSP counter), a deleted validation rule other than the one range bound,
and the runner capture and resume code of plan 11-03 (outside `c/**`, guarded by the controls of `snapshot-roundtrip`).

## Phase 11 snapshot fuzz (plan 11-05, STA-01, HRD-02)

Row `fuzz-snapshot-parser` (promoted in place from `planned` to `scheduled`, dag weight 4, exclusive, no claim cites it) is `/bin/bash checks/fuzz-parsers.sh --target snapshot`
with control `/bin/bash checks/fuzz-parsers.sh --control --target snapshot` (last line `FAIL-REASON: fuzz.planted-oob`). It is run standalone, never as part of
`scripts/check.sh --lane scheduled` (the whole lane contains `wasm-digest`, a WASM window that is not approved, and an 84 MB third-party fetch). It adds the fourth target `snap` to the
in-tree driver `tests/fuzz/superfriendo_fuzz.c` (T_NAME and the reach table grow from three to four); the default invocation of the script (the recording row) is unchanged and was
re-run: seed 20261202 digests rec 3edec295217dae22, header f6914e732c5a6ffa, facade c216661053780cc5, byte for byte what the driver of HEAD before this plan prints on the same corpus
(the Phase 10 record digests for header and facade, bfc58eb94df8815a and 43278b4880f8a9dc, predate the S0 fixture changes of Phases 8 and 9 that changed the corpus bytes; rec is unchanged).

Seeds (no committed snapshot binary): the driver loads the S0 PASS image through the facade, snapshots it right after load and after three advances (30000, 370000 and 1100000
units; clocks 0, 27520, 384898, 742266; the second seed is taken inside a DMA transfer, `dma_active` 1), and a second machine repeats the generator: the two byte streams must be equal
(a seed reproducibility check). Mutators (each applied with the structure the format has, then a fix-up): bit flip biased to the header and to the scalar regions; special bytes; the eleven
header fields; 46 payload scalar rows hand-copied from `SNAP_O_*` in `c/core/snap.inc` (every `ZO_` offset name and value is compared with the source by the preflight, `fuzz.offset-drift`;
the derived `ZX_` offsets and every table row used by `--check-corpus` are proven live); a voice made audible with a hostile phase counter (FLG, NON, `v_on`, `v_kon_delay`, `v_mode`,
`v_counter`); a DMA transfer in flight with a hostile channel, pattern index, mask and remaining count; truncate; extend; splice a span of another seed over the same offsets; zero a
whole section of `consumer/state_layout.h`; the `fault` and `pins_emx` words; a coherent input queue. The fix-up recomputes the trailer CRC-32C with probability 0.9 (an independent
table-driven CRC of the driver; `--check-corpus` compares it with the core's bitwise `superfriendo_core_crc32c` on the published vector `123456789` and on a seed); the other 0.1 keep the stale CRC and reach
`snapshot.crc`.

Hand expectations first (`--check-corpus`, 44 checks, all held on the first run): the four seeds are accepted; one WRAM byte flipped with the stale CRC is `snapshot.crc`, with the
fixed CRC it is accepted; a truncated, an extended and an empty input are `snapshot.length`, `snapshot.trailing`, `snapshot.length`; and 35 pokes with the fixed CRC each hit the
rule of their own field (line, horizontal, input head and count, DMA remaining, mask, active, channel and pattern index, DSP counter, echo_pos, v_counter 0 and 7, v_mode, v_on,
v_kon_delay, cpu fault and pins_emx as `snapshot.fault`, pad1 and the SPC pad as `snapshot.reserved`, pad0 1 as `snapshot.field` and pad0 4 accepted, the enable word, the seven header fields
as magic, version, reserved, length, profile, content, facade). A wrong copied offset would fail one of these.

Invariants per input, in order: bounded time (alarm 5 s, `fuzz.hang`); a refusal id in the closed allowlist of the eleven `snapshot.*` literals of `c/core/snap.inc` and `c/facade/facade.c`
(`fuzz.unknown-refusal`; the preflight compares the list with the sources, the prefix `snapshot.` is now part of that grep, so the limit of plan 10-05 that ids of a new prefix are not
seen is closed); the same refusal on a second machine (`fuzz.nondeterministic`); the destination machine byte-identical to its baseline after a refusal, by re-snapshot compare
(`fuzz.refusal-mutates-state`); zero allocator hook calls during a restore, refusal or success (`fuzz.alloc-on-refusal`, `fuzz.alloc-on-accept`) and live bytes back to the baseline after
every input and to zero after destroy (`fuzz.leak`); an accepted input re-serialises byte-identical, and a re-serialise that is itself refused counts too (`fuzz.noncanonical`); an accepted
input restored into two machines and advanced by one short chunk (700 to 3699 units) gives equal progress and equal snapshot bytes, or equal refusal (`fuzz.twin-differs`). Both machines are restored back to the
baseline after every accepted input (`fuzz.reset-failed`). The outcome digest is reproduced by replaying the first 200 indices in process (`fuzz.replay-digest`).

Reach gate (default seed, 2000 inputs): magic 23, version 22, length 242, trailing 181, crc 125, profile 69, content 52, reserved 72, field 404, fault 106, facade 40, accepted 664, refused 1336,
no id declared unreachable (`snapshot.profile` is reached through the header profile bytes; the L0 path of the restore is not exercised by this target and that is a declared limit).

Control: three plants in a `mktemp -d` copy of `c/core/snap.inc`, each old text counted exactly once (else `ENV:`), only `sys.c` recompiled, the UNMODIFIED driver relinked against it.
(1) The DSP `v_counter` bound dropped (`snap_words_le(..., SNAP_O_snes_dsp_v_counter, 8u, (16u << 12) - 1u) == 0u ||` becomes `0u ||`): a hostile phase counter is accepted and the next
advance of a keyed voice indexes `v_buf` out of range; UBSan stops it at `c/apu/dsp.c:104` (array-bounds) at input index 12 of the default seed (the sanitizer path needs
`UBSAN_OPTIONS=abort_on_error=1` so the driver's SIGABRT handler can print `FUZZ-REPRO`). (2) The read-side fault refusal dropped (the `fault != SUPERFRIENDO_FAULT_NONE` half of the `snapshot.fault` rule): a payload
that carries a sticky fault is accepted, and the driver reports `FUZZ-FAIL fuzz.noncanonical snap 20261202 246` by invariant (6), no sanitizer event being possible. (3) The commit moved ahead of the validate
pass (`snap_commit` called before `snap_payload_check`): `FUZZ-FAIL fuzz.refusal-mutates-state snap 20261202 2`. A plant on the `snes_dma_channel` bound is deliberately not used:
`snes_dma_service` in `c/core/sys.c` already guards the channel index and faults, so no sanitizer event exists; the DMA fields stay in the mutators and in the 11-02 range table. Then the
allowlist-drop scenario (`--selftest-allowlist-drop snapshot.crc`, `FUZZ-FAIL fuzz.unknown-refusal snap 20261202 8`), the 100-input reach-gap scenario (`fuzz.reach-gap`, `snapshot.version` unreached), and the clean
build at the same seed and budget (`FUZZ-OK snap seed=20261202 iters=2000 accepted=664 refused=1336 outcome_digest=70e13235ffda3525`). A control must be able to fail: in a scratch copy of the script plant (1) was
replaced by a whitespace-only edit of the same line; it did not abort (exit 0), the other four expectations held and the script ended `FAIL-REASON: fuzz.control-passed` (not committed). A plant that changes nothing
gives `fuzz.control-misapplied`.

Measured at candidate a84f028b35e35cc9556255e135f9cc459ceb475d (clean tree, local, under `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md` items 2 and 3; standalone, fresh
`CHECK_OUT` per run; the bookkeeping commit that follows differs from the candidate by the row, dag, text and budget files only; load labelled idle because the 1-minute load was under 6): run 24 s
(load 3.30 at start), control 32 s (3.69), pair 56 s (target at most 60 s); the recording row on the same candidate: run 18 s (3.57), control 20 s (3.24). About 10 ms per input (0.5 MB per input: the core's bitwise CRC runs
about three times per refused input and about six times per accepted one), 2200 input runs including the replay in about 20 s. Timeout 128 s is four times the slower measured time (32 s; the floor of 120 s).
The default budget of 2000 is the largest that keeps the pair under 60 s while every id is reached and the slowest plant (index 246) is found. Scheduled lane estimate: 410.72 s at d03540f plus 73 s for
`fuzz-recording-parser` (plan 10-02 record) plus 56 s for this pair, about 540 s; stated, not run. The required lane gains no row; its reads of the new text are the lint rows.

One-off exploration, not a row and not evidence of absence: seeds 1, 2 and 3 with 5000 inputs each on the same build found no failure (accepted 1554, 1581, 1586); the default seed at 3000 inputs
also passed. No defect of the shipped restore was found by this target.

What this does not test (not_tested): coverage-guided discovery (the driver is seeded and mutation based); the L0 restore path (`snapshot.profile` from an L0 machine is covered by the contract cases, not here);
a snapshot accepted under one S0 image restored over another (the content gate is covered by `snapshot.content` mutations only); the runner's snapshot and sidecar file code (`consumer/replay.c`, covered
by `snapshot-roundtrip` and its controls); a WASI build of the fuzzer; any claim: a clean run proves only that the stated number of seeded inputs survived, and no claim cites this row.

## Phase 11 trace tooling (plan 11-06, DBG-01)

Registry rows `trace_format` (`superfriendo-trace-v0`) and `trace_diff_binary` (`superfriendo-trace-diff`, used by plan 11-07) were committed alone before any file held the identifiers. The trace has
three parts: two read-only core entries (`superfriendo_core_snes_trace_read` by ordinal, window = the last 32 appended records; `superfriendo_core_snes_trace_counters`, the cumulative record and DMA byte
counts), the facade wrappers `superfriendo_trace_count` and `superfriendo_trace_read` (the public record struct `superfriendo_trace_record` equals the core record, checked by `_Static_assert` on size and every
offset; contract text in `superfriendo.h`; the facade imports no `superfriendo_core_debug_*` name and `checks/facade-imports.allow` is unchanged), and the runner's `--trace FILE` mode
(`consumer/trace.h`, included by `replay.c`, no new translation unit, so the four runner source lists are untouched). The format, the step definition ("one `superfriendo_advance(1)` call, not an
instruction"), the kind rule, the cap and the unsupported list are in `docs/runner.md` ("Trace mode"), written before the code.

The three questions of the plan, answered by core cases before the runner relied on them (all in `tests/core/snap_cases.h`):

| question | answer | case |
|----------|--------|------|
| Does stepping one unit at a time reach the same machine state at a chunk end as one normal call? | Yes, for 80 chunks of the original PASS guest (the DMA transfer and the frame-completing chunk included) with three queued pad events: complete serialized state, clock, record count and record fold are equal after every chunk. Without the stop on a frame change the stepped chunk ends at a different clock than the normal call at exactly the frame chunk, so the stop is needed (negative control in the same case). | `trace.step-equivalence` |
| Can one `advance(1)` produce more than 32 records? | Not in this guest with one unit: the largest step holds at most 32 records and every call that moved a DMA byte moved exactly one byte (two records, six when the same call ran the four-cycle store to $420B that starts the transfer). A call with a larger target can: 200 clocks in a DMA are 25 bytes, 50 records, the ring keeps the last 32 and the older ordinals are refused. The runner therefore keeps its `ovf` marker and has a test-only `--test-trace-step-units N` to exercise it end to end. | `trace.step-equivalence`, `trace.overflow-burst` |
| Does `advance(1)` overshoot? | A step ends at an instruction end (the clock after SEI is 68, after the reset call 54). | `trace.read-first-instruction` |

The kind rule (idle, cpu, dma, mixed from the record count and the DMA byte delta) is shown by `trace.kind-relation` on a hand-assembled four-byte DMA guest: 1 mixed, 3 dma, a
CPU stretch, and an idle step (no record) after the STP. On the PASS guest, 82 chunks show 3 mixed steps and 6207 dma steps (derived lower bound: the 0x1800 = 6144 byte event transfer).

State hash cost (measured on the lane's ASan+UBSan runner, 82 chunks, load 4 to 5, standalone): `--trace-hash-every 1` took 2.73 s against 0.07 s with `--trace-hash-every 1000` for the same
8816 steps, about 33 ms per hashed chunk end (one 528476-byte snapshot and one SHA-256 over the 528408-byte payload slice). The default stays 1 (every chunk end, no silent skip) and the row
uses `--trace-hash-every 20` (chunks 20, 40, 60, 80); the schedule is in the identity line.

Row `trace-determinism` (`checks/trace-determinism.sh`, control `--control`, token `trace.determinism-differs`; dag weight 2 with edges on `gen-l0-repro`, `build-relocate` and
`s0-source`, no edge on `claim-check`; the lane reuses the moved sanitized runner and the original PASS image, a non-current prerequisite is an `ENV:` exit). One recording (PASS guest, end 110000,
pad event 0x0a52 at 47352), one normal run of it with `--snapshot-at` 20, 40, 60, 80, then, per trace binary, nine checks:

| check | what it requires |
|-------|------------------|
| `determinism` | two trace runs of the same input are byte-identical (`cmp`), then `format` on the result |
| `format` | line 1, the identity line, the column header, consecutive steps, `clock` equal to the previous `ticks`, kinds, `ovf` equal to records above 32, the record list length equal to min(records, 32), consecutive chunk labels, a state hash exactly at the scheduled chunk ends, the footer counts |
| `anchor` | the first columns of step 0 (54 clocks, 7 records) and the full lines of steps 1 to 8, written in the script with the arithmetic from the guest source (SEI, CLD, LDX, TXS, LDA, STA long: cycle counts, slow-region 8 clock accesses, 6 clock internal cycles, pin bytes 73, 72, 70, 79) |
| `progress` | for all 82 chunk ends the trace's ticks, events and frames equal the rows of the normal run's `progress.tsv`, including the chunk where the first frame completes (frames 1) |
| `state-hash` | the `state_sha256` of chunks 20, 40, 60 and 80 equals the SHA-256 of `superfriendo-state-v0` plus NUL plus bytes 64 to 528471 of the `--snapshot-at` file (computed in the shell from the file) |
| `kinds` | at least 6144 dma steps with two records and no ovf, at least one mixed step, the first mixed step has 6 records and its fourth is the $420B write (pins 79, address 00420b) |
| `ovf` | with `--test-trace-step-units 200`: at least 100 steps have `ovf=1`, every mid-chunk dma step has exactly 50 records, each ovf step lists 32, the footer counts them; the default trace has none |
| `cap` | `--trace-cap 10` is `REFUSED: trace.cap`, exit 2, with neither the file nor its stage file left |
| `resume` | `--trace` with `--resume` is `REFUSED: trace.resume`, exit 2, nothing written |

The control builds four planted runners from temp copies of `consumer/` (the lane's own sanitized objects for the rest; exactly-once substitution, else `ENV:`; two compiles at a time) and
requires the matching check to fail for each: `ovf-dropped` (the ovf column always 0) fails `ovf`; `ticks-from-start` (the ticks column prints the start clock) fails `anchor` (and `format`,
`progress`, `ovf`); `hash-slice` (the hash covers the header too) fails `state-hash`; `cap-removed` fails `cap`. A clean baseline comparison runs first and ends the control as
`trace.control-baseline` if it differs. A scratch copy with the first plant reduced to a whitespace edit ended `trace.control-passed` (not committed); the real script ends with exactly
`FAIL-REASON: trace.determinism-differs`. Measured in the lane shape (prerequisites reused, load 5 to 6): run 1.09, 1.11, 1.11 s; control 7.29, 7.39, 7.30 s.

Mutants (DEV2-M7, ceiling 91 named by plan 11-04): two rows on `superfriendo_core_snes_trace_read` in `checks/mutants.tsv`, `trace-read-window-lower-bound` (`ordinal + 1u < first`, accepts the evicted ordinal) and
`trace-read-slot-mask` (`% 31` instead of `& 31`), declared before the sweep as `{trace.overflow-burst, trace.read-window}` each; both were detected by exactly that set. `EXPECT_MUTANTS` went to 91
in the same commit as the rows. The first full sweep reported two mismatches in OLD rows, not in the new ones: `bus-double-charge` and `bus-drop-emx` are now also detected by the new
case `trace.read-first-instruction` (clock 54 and pin byte 73 asserted), and a second sweep showed `bus-double-charge` is detected by `trace.read-window` too (its contiguity check); those two
declared sets were extended in `checks/mutants.tsv` with the derivation next to the rows (the second addition after the observation, which the file says). The third sweep: 91 mutants each
detected by exactly their declared cases. Sweep walls: 63 s (load 4.43 at start), 69 s at the third (load 10.97 at start, so loaded).

Not tested here: a resumed trace (refused), other guests and profiles, the WASI target (no window is approved), any DMA kind on a guest other than the PASS
guest and the hand-assembled DMA guest, mid-instruction state, L0, a faulted machine. The trace is a model artifact: no hardware, accuracy, cycle accuracy or compatibility claim.

## Phase 11 trace diff tool (plan 11-07, DBG-01)

`superfriendo-trace-diff` (`consumer/trace_diff.c`, documented in `docs/runner.md` "Comparing two traces") is a build-tree tool of the consumer project: `add_executable` without `install()`, so
`checks/check-names.sh` `names.package` and the installed file list are unchanged. Row `trace-diff` (`checks/trace-diff.sh`, control `--control`, token `trace.diff-misses`; required, L0, dag
weight 2 with edges on `gen-l0-repro`, `build-relocate`, `s0-source` and `trace-determinism`; the lane reuses the moved sanitized runner and the tool built by `build-relocate`, a non-current
prerequisite is an `ENV:` exit). It builds its inputs from the lane's runner: two real traces of the PASS guest (recording of 400 master clocks, 16 steps, 20 lines), four shifted recordings,
one `--snapshot-at 20` file of the normal 110000-clock run, and copies edited by the script. 33 scenarios, each with hand-written expected text and exit status (the arithmetic is in the
script header):

| scenario | expected |
|----------|----------|
| `same` | `SAME lines=16`, exit 0, on two separate runs of one input |
| `digit-step`, `digit-clock` | step 7 (clock 168) column step 7 to 8: `field=step`; step 10 (clock 240) clock 240 to 241: `DIVERGE step=10 clock=240 field=clock a=240 b=241` |
| `rec-addr`, `rec-value`, `rec-count` | step 6 is `STA $7E1F00`, its fifth record (index 4) `a0:797e1f00:00ff0100:8:0`: `rec[4].addr a=7e1f00 b=7e1f01`, `rec[4].value a=00 b=01`, and with that record removed `rec.count a=5 b=4` |
| `eof-b`, `eof-a`, `eof-footer`, `footer-diff` | cut after 12 steps: `step=12 clock=296 field=eof` with `a=present b=eof` and swapped; footer removed: `step=16 clock=- field=eof a=footer b=eof`; footer ticks 408 to 409: `field=footer.ticks` |
| `shift-diverge` | events at 128 and 129 (the end clock of step 5 is 128, the last access of the step ends there): `NOTE identity recording_sha256 differs` then `DIVERGE step=5 clock=112 field=events a=1 b=0` |
| `shift-same` | events at 130 and 131 are applied at the same access (the first access of step 6 ends at 136): `NOTE ...` then `SAME lines=16` (chunk-end state hash switched off) |
| `shift-hashed` | the same shift with the hash on: the final chunk-end line differs, `step=15 clock=392 field=state_sha256` (asserted by shape; a SHA-256 is not derivable by hand) |
| refusals | `refuse-version`, `refuse-empty` (`trace.version`), `refuse-columns` (`trace.columns`), `refuse-cols-short`, `refuse-cols-long`, `refuse-hex-g`, `refuse-hex-upper`, `refuse-long` (9000 extra bytes), `refuse-nul`, `refuse-after-footer` (`trace.syntax`), `refuse-open` (`trace.open`), all exit 2; `usage` exit 2 with no output |
| `--bytes` | `bytes-same` (`SAME bytes=528476`), a planted byte at 246484 (first byte of `vram`, byte+0), 246483 (last byte of `ppu_registers`, byte+47), 63 (last header byte), 64 (`clock_block` byte+0), 528472 (trailer start), `bytes-length` (cut copy: `field=length a=528476 b=528470`), `bytes-size` (`bytes.size` above 1048576 bytes) |

Finding the derivation exposed: a one-clock shift that does not cross a step end is invisible in the step columns but not in the state hash (the machine state holds the event time), so
`shift-same` asserts SAME only with the hash off and `shift-hashed` records the other result; the tool does not claim a shifted event is harmless.

Preflight (before any costly work): script syntax; tool, runner, image and profile present; the section table anchors read from `consumer/state_layout.h` (`ppu_registers` ends at 246420,
`vram` starts at 246420, `audio_ring` ends at 528408, 45 sections) against the hand count; the declared scenario list equals the implemented `scn_` functions; the tool-mutant table is
well formed with known scenarios. The tool also checks the table contiguity and sum at every `--bytes` run (`bytes.layout`); this is a run-time check, not a compile-time one, because a
`static const` array is not a constant expression in C17.

Tool-mutant sweep (`checks/trace-diff-mutants.tsv`, default mode, after the scenarios): eight one-line edits of a temp copy of the tool, built plain (no sanitizer), each required to fail
EXACTLY its declared scenario set. They are NOT rows of `checks/mutants.tsv` (c/** only; DEV2-M7 ceiling stays 91). The table was committed before the sweep existed (commit 51b542f); the
first sweep matched all eight declared sets. Mutants: `ignore-step-column` {digit-step}, `rec-index-off-by-one` {rec-addr, rec-value}, `eof-reported-as-same` {eof-a, eof-b, eof-footer},
`version-mismatch-accepted` {refuse-version}, `section-lookup-inclusive-end` {bytes-vram}, `length-check-removed` {bytes-length}, `column-count-lax` {refuse-cols-long},
`hex-accepts-uppercase` {refuse-hex-upper}. Control (`--control`, builds only the two real traces and the planted-clock copy, about 0.7 s): the clean tool must pass `same` and `digit-clock` first, then a tool whose column loop stops after
the first column must fail `digit-clock` (run over all scenarios it also fails `shift-diverge` and `shift-hashed`); the control ends with exactly `FAIL-REASON: trace.diff-misses`. A scratch copy with the plant changed to a harmless edit ended
`trace.control-passed` (not committed). Wrong-expectation probes were run by hand on six scenarios (a flipped digit, count, id, offset or NOTE text each failed exactly that scenario).

Declared limits: the diff tool compares text, it does not explain a difference; a step is one `superfriendo_advance(1)` call; the trace writer (`consumer/replay.c`, `consumer/trace.h`) is guarded by
the controls of `trace-determinism`, not by mutants (the consumer files are not rows of the c/** table); the overlong-line scenario cannot tell the line limit from the other syntax refusals
(the buffer bound is guarded by the sanitized build and an ad hoc fuzz of 1800 runs over mutated traces, which was not committed and is not required evidence); field-level names inside a
snapshot section are not provided. No hardware, accuracy or compatibility claim.

## Phase 11 claims (plan 11-08, STA-01, DBG-01)

Two claims, both rung L0 and profile `diagnostic-only`, each a statement of at most 200 bytes with no accuracy, compatibility or hardware wording; every cited id is a row of the
required lane (`claim-check` requires a PASS record for each in the same run).

| claim | statement (short) | cited rows |
|-------|-------------------|------------|
| `state-snapshot-001` | snapshot plus replay of the remainder produces the same progress, video and audio streams as straight-through replay for original S0 guests, one a non-silent APU guest, on the diagnostic-only model | `core-tests`, `core-mutants`, `consumer-ctest`, `snapshot-roundtrip` |
| `debug-trace-001` | the trace tool reports the first divergence between two runs of an original guest and reports none for identical runs | `core-tests`, `consumer-ctest`, `trace-determinism`, `trace-diff` |

Wording decisions. Every row 11-03 and 11-06 added stayed in the required lane (measured, none moved to scheduled), so no statement was weakened for that reason. The audio part of the
snapshot statement names one non-silent APU guest (quick task 261217-081): `tone620` proves the straight-through and resumed audio bytes are nonzero and replay identically, and the snapshot
payload's `audio_ring` section is nonzero, so the comparison is not a constant of zeros; the four silent points remain count-only, and the claim makes no waveform-fidelity claim. The
scheduled fuzz rows (`fuzz-snapshot-parser`, `fuzz-recording-parser`) and every WASI row are not cited and the claims say so.
The long caveat is the first `not_tested` line of each claim (model-state restore of the diagnostic machine only, chunk boundaries only, CRC-32C is accidental-damage protection and
identity rides on the sidecar SHA-256; a step is one advance call and not an instruction, text of the model machine only, a one-clock shift may not diverge, resumed runs are not
traced, no hardware trace comparison); the remaining lines carry the D-07 and ADV-18 limits (versions, other profiles, no native-versus-WASM equality, fuzz limits, the runner and trace
writer are guarded by controls and not by mutants). `docs/claims-report.md` was regenerated (`checks/claims-report.sh --write`, then `--check`; a second write is byte-identical).

Requirement status: STA-01 and DBG-01 stay Pending in `.planning/REQUIREMENTS.md` with evidence pointers; they flip only when Phase 11 closes after the independent verifier (plan 11-09).

## Phase 11 WASI snapshot half (plan 11-08, STA-01): prepared by 11-08; RUN ONCE on 2026-12-03 (see the end of this section)

As written in plan 11-08 (before the window): the WASM window for this half was NOT approved and nothing WASM was run, built or invoked by plan 11-08. What exists is the harness mode, a native-only rehearsal of its logic, a plan
printout and the read-only printer of the owner ask.

Mode `checks/wasm-replay.sh --snapshot-selftest` (modelled on `--scenario-selftest`: own `ROW_LIMIT` 150 s, own output directory `build/evidence/phase11-wasi-snapshot-replay`, a
mode-specific evidence file with its own exact key set, `superfriendo-cross-target-snapshot-evidence-v1`; the plain, `--selftest` and `--scenario-selftest` manifests, key sets and validators
are untouched: `validate_run` and `strict_run_manifest` are reused as they are, and the resume keys of the resumed manifest are checked first and stripped on a copy before the strict
validator runs). Workload: the original S0 PASS guest image (`scripts/gen-s0.sh`) with a printf-built recording `mid120` (120000 master clocks, one input event at 47352) and the five
guest-report assertions of the round-trip row; capture at chunk 60. Frog Hop cannot be used: the runner refuses `--snapshot-at` and `--resume` together with `--workload-content-sha256`
(`consumer/replay.c`, usage error), and a package-bound run of any other image is refused `package.fixture-content`.

Order: a native pre-run (host paths, the relocated native package) takes the straight-through run with `--snapshot-at 60` and `--snapshot-at end` and a native resume from its chunk-60
snapshot (re-snapshot, final snapshot and progress tail must equal the straight-through ones). Then the input tree is assembled and made read-only: the native and WASI packages,
`common/` (image, recording, expectation) and `snap/` (the NATIVE chunk-60 snapshot and its sidecar). Invocation A (WASI) runs with `--snapshot-at 60 --snapshot-at end` into a
writable `/output/a-snap`: both snapshot files must equal the native snapshot bytes. Invocation B (WASI) runs `--resume /input/snap/s60.xkqs` and re-snapshots at 60 and at the end:
the re-snapshot must equal the native chunk-60 snapshot (restore is idempotent under WASM), the final snapshot must equal the native STRAIGHT-THROUGH final snapshot, the identity
fields, tail digests and stream files must equal the native resumed run, and the progress rows must equal the straight-through rows from chunk 60 on. Per-invocation fuel (1e9),
memory (64 MiB) and the sandbox flags are unchanged from Phase 8 (the WASI sandbox sees only the read-only input directory and one writable output directory).

Fuel argument. Invocation A does the work of the Phase 8 S0 invocation (about 82000 master clocks to the capture point and 120000 in total, against 100000 for the S0 replay and
990000 for the Frog Hop window, which passed) plus two snapshot serialisations (528476 bytes each: CRC-32C and SHA-256 over them, small against 1e9). Invocation B does restore, two
re-snapshots and 38000 clocks of tail. Hand-argued only: the Phase 8 window recorded no fuel figure, so the actual consumption of A and B is UNMEASURED under WASM and the first window
records it. If the window fails on fuel or on a harness defect, the failure is recorded as found and not retried within the same approval.

Controls (native runner only, in every mode): a stale chunk-59 native snapshot against the chunk-60 bytes is rejected `wasm.snapshot-mismatch` (two comparisons); a flipped snapshot byte is
refused `resume.snapshot-sha256` before any output directory exists; a resumed manifest naming chunk 59 is rejected `wasm.resume-identity`; an evidence file with an extra key or a
missing key is rejected `wasm.evidence-format`. A WASM-side control (the WASI runner refusing a flipped snapshot) is not part of the single window.

Native rehearsal `--snapshot-selftest --native-rehearsal` (own default output directory `build/evidence/phase11-wasi-snapshot-rehearsal`): the NATIVE runner stands in for both
invocations through the same builders for arguments, staging, comparisons and evidence; it needs no wasi-sdk, no wasmtime and builds no WASM artifact (it builds the native package
once). A guard (`snap_guard`) refuses any command word naming wasmtime, wasi-sdk, wasm32-wasip1 or a `.wasm` file in rehearsal mode (`wasm.rehearsal-wasm-tool`). Measured native only:
PASS in 3.6 s to 4.6 s with a PATH that lacks wasmtime (`command -v wasmtime` fails there), `portability_evidence=none` in its evidence file, and the commands log lists no wasmtime
word. It is NOT a WASM run and gives NO portability evidence: both sides are the same native runner, so its comparisons prove the staging and refusal logic and the evidence shape,
not equality across targets. It is not a lane row (about 4 s, builds a native package, and the printer self-test is separate): it was run in plan 11-08 only, and its record is here.

`checks/wasm-replay.sh --snapshot-selftest --plan-check` prints the planned invocation list (the two WASI command lines with symbolic host paths) without executing, building or
configuring anything. The plain `--plan-check` output is unchanged by the edit (its two nondeterministic lines, a `mktemp` name and a synthetic digest derived from it, differ between
any two runs, before and after the edit alike; with those two normalised the output hash is identical: 41bdd7ef...).

`scripts/wasm-window-ask.sh` is a read-only printer (bash 3.2): it refuses a dirty tree (`REFUSED: tree.dirty`, exit 2), prints the then-current clean HEAD, the `scripts/tree-hash.sh`
tree sha256 (all tracked files including `.planning`), the exact command, the workload and the pins (wasi-sdk-27.0, wasmtime 50.0.1), one run, no retry, about 30 to 40 s, and what a pass
and a failure would and would not show. It is not committed with a hash in it. `scripts/wasm-window-ask.sh --selftest` runs in a scratch git repository: the clean tree prints the ask with
the `tree-hash.sh` value and the exact pins; a dirty tree (tracked change, then an untracked file) is refused with exit 2 and the id `tree.dirty`. A hand probe (a copy with the dirty check
removed) fails its own self-test with `ask.dirty-not-refused`. The printer is not a lane row; it is guarded by its self-test run in plan 11-08 and by the independent verifier probe.

Limit: the real WASI path of `--snapshot-selftest` (wasi-sdk configure and build, wasmtime invocation) has never been executed; only its argument construction (plan printout) and the shared
native logic (rehearsal) have. A defect in the unexecuted lines would surface at the window.

## Phase 11 local lane windows

Run 2026-12-02 under `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md` items 2 and 3 (standing local-lane approval through Phase 12); local only, standalone rows,
never the scheduled lane, no WASM window. Reported against the 150 s idle and 240 s loaded targets (idle means a 1-minute load under half of `hw.ncpu`, here 9 of 18); the
ceilings are not raised. Logs are local (ignored, `build/p11-01-*`, `build/lane-budget/11-01.log`).

Budget rule (resolves the plan-checker warning that the per-plan caps of 11-01 to 11-07 add up to about 75 s idle against the +40 s phase budget): the phase budget is
enforced as a RUNNING TOTAL of attributed required-lane seconds, not as a sum of caps. Every plan records its attributed delta (new rows plus the growth of the existing
`core-tests` and `core-mutants` rows against their B0 values) in its window record, measures before assuming its cap, and when its delta would take the total above 40 s it
uses its own written fallback (the row becomes `scheduled`, the measurement stays recorded, and plan 11-08 words its claim to cite only rows that ran in the required lane)
rather than raising a ceiling or a timeout. B0 = plan 10-05 at 771c2c3: lane 102.82 s, load 5.21, idle; `core-mutants` 61 s, `core-tests` 20 s.

| plan | candidate | result | real s | mode | load (1-min) at start | slowest rows | core-tests s (B0 20) | core-mutants s (B0 61) |
|------|-----------|--------|--------|------|-----------------------|--------------|----------------------|------------------------|
| 11-01 (`scripts/lane-budget.sh --plan 11-01`) | 4d13798 (clean tree) | PASS 49/49, 49 controls (run 20261202T212158Z-29681); `BUDGET plan=11-01 real=115.92 load1=4.15 ncpu=18 mode=idle ceiling=150 verdict=ok` | 115.92 (user 308.29, sys 128.68) | idle | 4.15 | core-mutants 70, check-rights 25, core-tests 21, poison-differential 13, checker-selftest 12 | 21 | 70 |
| 11-02 (`scripts/lane-budget.sh --plan 11-02`) | 9c74dfb (clean tree) | PASS 49/49, 49 controls (run 20261202T220805Z-43533); `BUDGET plan=11-02 real=128.74 load1=11.82 ncpu=18 mode=loaded ceiling=240 verdict=ok` | 128.74 (user 509.00, sys 189.20) | loaded (other desktop load, not this plan: 11.82 against the idle line of 9) | 11.82 | core-mutants 71, check-rights 34, core-tests 29, poison-differential 18, checker-selftest 17 | 29 | 71 |
| 11-03 (`scripts/lane-budget.sh --plan 11-03`) | 51f3f62 (clean tree, `build/check` moved aside to `build/check-aside-11-03`) | PASS 50/50 required, 50 controls (run 20261202T222739Z-6954); `BUDGET plan=11-03 real=103.55 load1=4.30 ncpu=18 mode=idle ceiling=150 verdict=ok` | 103.55 (user 417.90, sys 138.73) | idle (4.30 against the line of 9) | 4.30 | core-mutants 58, check-rights 25, core-tests 24, poison-differential 13, checker-selftest 12 (`snapshot-roundtrip` 7, `s0-replay` 9, `runner-output` 6) | 24 | 58 |
| 11-04 (`scripts/lane-budget.sh --plan 11-04`) | 6ac8279 (clean tree, `build/check` moved aside to `build/check-aside-11-04-run1`) | PASS 50/50 required, 50 controls (run 20261202T224744Z-47043); `BUDGET plan=11-04 real=113.87 load1=5.67 ncpu=18 mode=idle ceiling=150 verdict=ok` | 113.87 (user 485.36, sys 146.42) | idle (5.67 against the line of 9) | 5.67 | core-mutants 65, check-rights 27, core-tests 23, checker-selftest 14, poison-differential 14 (`snapshot-roundtrip` 7) | 23 | 65 |
| 11-05 (`scripts/lane-budget.sh --plan 11-05`) | 89b6a56 (clean tree, `build/check` moved aside to `build/check-aside-11-05`) | PASS 50/50 required, 50 controls (run 20261202T231126Z-53288); `BUDGET plan=11-05 real=111.71 load1=2.91 ncpu=18 mode=idle ceiling=150 verdict=ok` | 111.71 (user 485.83, sys 143.08) | idle (2.91 against the line of 9) | 2.91 | core-mutants 65, check-rights 26, core-tests 23, checker-selftest 13, poison-differential 13 | 23 | 65 |
| 11-06 run A (same candidate, first run) | 4936a0c | PASS 51/51 required, 51 controls (run 20261202T234114Z-36501); `BUDGET plan=11-06 real=147.74 load1=9.70 ncpu=18 mode=loaded ceiling=240 verdict=ok` | 147.74 | loaded (9.70, a virtual machine and a game were running) | 9.70 | core-mutants 82, check-rights 38, core-tests 29, checker-selftest 17, poison-differential 17; trace-determinism 11 | 29 | 82 |
| 11-06 (`scripts/lane-budget.sh --plan 11-06`) | 4936a0c (clean tree, `build/check` moved aside each run) | run B, the idle one: PASS 51/51 required, 51 controls (run 20261202T234518Z-44297); `BUDGET plan=11-06 real=129.39 load1=6.29 ncpu=18 mode=idle ceiling=150 verdict=ok` | 129.39 (user 533.86, sys 176.98) | idle (6.29 against the line of 9) | 6.29 | core-mutants 73, check-rights 31, core-tests 26, poison-differential 16, checker-selftest 13; trace-determinism 10 | 26 | 73 |
| 11-07 run 1 (first candidate with the row) | 69330b3 | PASS 52/52 required, 52 controls (run 20261203T000631Z-16121); `BUDGET plan=11-07 real=147.02 load1=5.92 ncpu=18 mode=idle ceiling=150 verdict=ok` | 147.02 (user 613.76, sys 203.19) | idle by the start load (5.92); the machine was busier during the run | 5.92 | core-mutants 86, check-rights 30, core-tests 27, poison-differential 17, checker-selftest 14; trace-determinism 12, trace-diff 12 | 27 | 86 |
| 11-07 run 2 (after the row was made cheaper) | 05521f4 | PASS 52/52 required, 52 controls (run 20261203T001056Z-42530); `BUDGET plan=11-07 real=152.97 load1=6.54 ncpu=18 mode=idle ceiling=150 verdict=over` | 152.97 (user 610.96, sys 220.13) | idle by the start load (6.54) but the 1-minute load rose to 10.75 during the run (other desktop activity), so this run is over the idle ceiling and is NOT claimed as idle evidence | 6.54 | core-mutants 82, check-rights 37, core-tests 31, poison-differential 25, identity-determinism 19; trace-determinism 12, trace-diff 8 | 31 | 82 |
| 11-07 run 3 (the one re-measure, same candidate as run 2) | 05521f4 (clean tree, `build/check` moved aside) | PASS 52/52 required, 52 controls (run 20261203T001547Z-51325); `BUDGET plan=11-07 real=132.60 load1=8.11 ncpu=18 mode=idle ceiling=150 verdict=ok` | 132.60 (user 538.66, sys 181.23) | idle (8.11 against the line of 9, close to it) | 8.11 | core-mutants 75, check-rights 29, core-tests 25, checker-selftest 14, poison-differential 14; trace-determinism 11, trace-diff 7 | 25 | 75 |
| 11-08 final (candidate X `ee6314c`, clean tree, `build/check` moved aside to `build/check-aside-11-08`) | ee6314c | PASS 52/52 required, 52 controls (run 20261203T003029Z-18736, tree 1bd55ce7cc491f6b, worktree clean); `BUDGET plan=11-08 real=135.42 load1=5.11 ncpu=18 mode=idle ceiling=150 verdict=ok` | 135.42 (user 546.14, sys 186.35) | idle (5.11 against the line of 9; the load shown by `uptime` after the run, 9.86, is this lane's own parallelism) | 5.11 | core-mutants 75, check-rights 31, core-tests 27, poison-differential 16, checker-selftest 14; trace-determinism 11, trace-diff 8, snapshot-roundtrip 8 | 27 | 75 |
| 11-09 run 1 (candidate 1643801, first lane with the response fixes) | 1643801 (clean tree, `build/check` moved aside) | PASS 52/52 required, 52 controls (run 20261203T012825Z-1276); `BUDGET plan=11-09 real=180.49 load1=11.29 ncpu=18 mode=loaded ceiling=240 verdict=ok` | 180.49 (user 790.61, sys 284.09) | loaded (11.29 at start: a game, a virtual machine and WindowServer, not this plan); NOT claimed as idle | 11.29 | core-mutants 101, trace-determinism 47, check-rights 46, core-tests 32, trace-diff 23 | 32 | 101 |
| 11-09 run 2 (same candidate) | 1643801 (clean tree, `build/check` moved aside to `build/check-aside-11-09-run1`) | PASS 52/52 required, 52 controls (run 20261203T013222Z-14774); `BUDGET plan=11-09 real=152.55 load1=7.91 ncpu=18 mode=idle ceiling=150 verdict=over` | 152.55 (user 672.06, sys 234.00) | idle by the start load (7.91) but the machine got busier during the run; OVER the idle ceiling by 2.55 s, so it is a miss, not idle evidence | 7.91 | core-mutants 85, trace-determinism 42, check-rights 35, core-tests 30, trace-diff 19 | 30 | 85 |
| 11-09 run 3 (candidate after the cost fix, `ca67711`) | ca67711 (clean tree, `build/check` moved aside to `build/check-aside-11-09-run2`) | PASS 52/52 required, 52 controls (run 20261203T013616Z-34757, tree b21470a46fe9b0e5, worktree clean); `BUDGET plan=11-09 real=140.10 load1=6.56 ncpu=18 mode=idle ceiling=150 verdict=ok` | 140.10 (user 575.79, sys 208.36) | idle (6.56 against the line of 9; the load shown by `uptime` right after the run is this lane's own parallelism) | 6.56 | core-mutants 79, check-rights 31, core-tests 27, trace-determinism 21, poison-differential 16; snapshot-roundtrip 8, trace-diff 10 | 27 | 79 |

Plan 11-01 attributed delta: core-mutants +9 s (61 to 70: eleven new core cases run under each of 77 mutants), core-tests +1 s (20 to 21), no new row; attributed total +10 s, wall
delta against B0 +13.1 s (the rest is load and noise: check-rights +1, build-relocate +1, poison-differential +2, s0-replay -1, consumer-ctest -1). RUNNING TOTAL after 11-01: 10 s of 40 s.
The remaining 30 s must cover 11-02 to 11-08; the next plans that add mutants (11-04) or cases will grow `core-mutants` in the same way, so each must measure and fall back as above.
Standalone `core-mutants` at 4d13798: PASS, 77 mutants each detected by exactly their declared cases, 62 s at load 3.02 at start. First sweep with the new cases (before the
`cpu-emx-leak` declaration): `mutants.mismatch` on exactly that row, now declared with its derivation above. The documentation commit that records this table differs from the
candidate by `docs/checks.md` only.
Plan 11-02 lane record. Two earlier runs of the same plan on the first candidate failed the idle ceiling: 163.26 s (load 6.77, core-mutants 107 s) and, re-measured once,
173.79 s (load 7.63, core-mutants 118 s), both `verdict=over` against 150 s. The cause is the sweep: every new core case runs under each of 77 mutants (about 1.7 s of new
case time per mutant, 130 s of added CPU), which the plan had assumed would be small. Remedy within the written budget rule, without raising a ceiling or moving a row: the mutant
sweep job bound goes from `min(4, hw.ncpu)` to `min(8, hw.ncpu)` (standalone 89 s to 59 s, results still printed in table order, same 77 declared sets) and `snap.field-ranges` compares
the raw destination struct instead of two serializations per refusal. The third run is the row above: 128.74 s, but in `loaded` mode because the machine was busy with other desktop
processes (WindowServer, a virtual machine); it passes the loaded ceiling of 240 s and is also under 150 s, but it is not an idle measurement and is not claimed as one. An idle
re-measurement was not possible in this session; the owner or the next plan should re-measure when the load is under 9.
Plan 11-02 attributed delta against B0: core-tests +9 s (20 to 29), core-mutants +10 s (61 to 71, after the job-bound change; it would be +57 s at the old bound), no new row; attributed
total +19 s, of which 11-02 added +9 s. RUNNING TOTAL after 11-02: 19 s of 40 s, measured under load (so an upper bound). The `s0-replay` (13 s) and `consumer-ctest` (7 s) rows carry
the ten new installed-consumer cases and 9 more ctest names; their B0 values were not recorded in this table, so their growth is inside the wall delta only (+25.9 s against B0 under
load 11.82) and not attributed. The remaining 21 s must cover 11-03 to 11-08.

Plan 11-03 lane record and decision. The row `snapshot-roundtrip` stays `required`. Measured on its own with the lane prerequisites reused (the in-lane shape; 1-minute load 3.4 to 5.3,
idle): run 1.93 s, 1.94 s, 1.97 s and control 3.95 s, 4.00 s, 4.03 s (three of each), well under the 25 s line, so no shortening and no scheduled fallback were needed; the in-lane
row took 7 s with its control. The timeout stays at the floor of 60 s (four times the slower measurement is 16 s). The whole lane at 51f3f62 passed in 103.55 s idle, which is the
first idle re-measurement of this phase and supersedes the loaded 11-01/11-02 figures for the two growing rows: against B0 `core-tests` is +4 s (20 to 24), `core-mutants` is -3 s (61 to 58,
the job-bound change of plan 11-02 pays for the cases of 11-01 and 11-02), and the new row adds +7 s: attributed delta of plan 11-03 +7 s (row) and +1 s for the two growing rows
against B0 over the phase. RUNNING TOTAL after 11-03: 8 s of 40 s measured idle (4 + -3 for `core-tests` and `core-mutants` against B0, plus 7 for the new row); the
conservative upper bound that keeps the loaded 11-02 figure (19 s) is 26 s of 40 s. The remaining 14 to 32 s must cover 11-04 to 11-08; plans that add mutants or cases still
measure first. Plan 11-08 may cite `snapshot-roundtrip` as required-lane evidence for the four points above and for nothing else.

Plan 11-04 lane record and decision. Two runs of the same candidate (6ac8279, clean tree), both `mode=idle` by the script rule (load1 under 9). First run (`build/check-aside-11-04`): 20261202T224317Z-30036,
`BUDGET plan=11-04 real=139.24 load1=7.65 ncpu=18 mode=idle ceiling=150 verdict=ok`, core-mutants 76 s, check-rights 32, core-tests 26, poison-differential 26, identity-determinism 17,
`snapshot-roundtrip` 13: the rows this plan did not touch (poison-differential 14 to 26, snapshot-roundtrip 7 to 13) doubled, and the 1-minute load rose from 7.65 to 12.1 during the run
(other desktop processes), so it is a contended measurement, recorded and not used for attribution. Re-measured once after the load fell (record in the table above): 113.87 s at load 5.67,
core-mutants 65 s, core-tests 23 s, the unchanged rows back at their earlier values. The first run's core-mutants figure (76 s) is just above the "about 75 s" line of the plan; its critical path is
the sweep itself (89 mutants at the job bound min(8, ncpu), about 0.7 s per mutant per 8 jobs plus a per-mutant rebuild because the `c/core/sys.c` rows keep `REUSE_TEST_OBJECTS=0`), the three slowest
rows of the lane are core-mutants, check-rights and core-tests in both runs. No ceiling, timeout or job bound was edited.

Standalone sweeps (load at start): baseline 77 mutants 48 s (2.30), 78 mutants 61 s (5.29), 89 mutants 66 s (6.40). The twelve rows add about 12 mutant runs (about 0.7 to 0.8 s each at 8 jobs, so
about 9 s of sweep wall in a quiet moment); in the idle re-measured lane the whole row is +4 s against B0 (61 to 65), because the 11-02 job-bound change had given back 3 s by 11-03.

Attributed delta against B0 (idle re-measure): core-tests +3 s (20 to 23), core-mutants +4 s (61 to 65), `snapshot-roundtrip` +7 s (11-03, unchanged); plan 11-04 itself added no row and about +7 s
to `core-mutants` against the 11-03 figure of 58 s and -1 s to `core-tests`. RUNNING TOTAL after 11-04: 14 s of 40 s measured idle; the conservative upper bound that keeps the largest observation
of each growing row (loaded 11-02 `core-tests` +9, the contended first 11-04 run for `core-mutants` +15, `snapshot-roundtrip` +7) is 31 s of 40 s. The remaining 9 to 26 s must cover 11-05 to 11-08:
11-05 (fuzz, scheduled), 11-06 (two more mutants, about +1.5 s of sweep, plus the trace cases and rows), 11-07 and 11-08 must measure first and use their written fallback (row to scheduled) when
the conservative total would pass 40 s. Fallback not needed for this plan.

Plan 11-05 lane record. The row `fuzz-snapshot-parser` is `scheduled`, so the required lane gains nothing from it: one run of the clean candidate 89b6a56 took 111.71 s at load 2.91 (idle), against 113.87 s for 11-04 (core-mutants 65 and
core-tests 23, both equal to 11-04; no row added, no case added, the lint rows read the new text in milliseconds). Attributed delta of plan 11-05: 0 s. RUNNING TOTAL after 11-05: 14 s of 40 s measured idle; conservative upper
bound 31 s of 40 s, unchanged. The remaining 9 to 26 s must cover 11-06 to 11-08. The standalone scheduled pair (run 24 s, control 32 s, 56 s at load 3.3 to 3.7 on a84f028, see "Phase 11 snapshot fuzz") is outside this
budget by design and is not run by `scripts/check.sh --lane required`.

Plan 11-06 lane record. Two runs of the clean candidate 4936a0c: run A at load 9.70 was `loaded` (147.74 s, under 150 s anyway), run B was re-measured once the machine calmed down and is the idle figure (129.39 s at load 6.29, under 150 s). Row `trace-determinism` is required, L0, dag weight 2, 10 s in the lane (11 s in run A; standalone shape 1.1 s run, 7.3 s control with the prerequisites reused). `core-mutants` 73 s (B0 61: 91 mutants, five new core cases under each, the two new rows) and `core-tests` 26 s (B0 20: five new cases). Wall delta against B0 +26.6 s idle (the rest is load and noise, mainly check-rights +5 and poison-differential +3 against the B0 run). The timeout of the new row (60 s) is 6 times its lane time; no ceiling and no timeout was edited.
Attributed delta against B0 for RUNNING TOTAL: core-tests +6, core-mutants +12, new row +10, so 28 s of 40 s measured idle at load 6.29 (run A under load 9.70 gave 41 s on the same three rows, 9+21+11, which is load inflation and not claimed; the idle figure is the measurement). The earlier plans carried 14 s (11-05), so 11-06 added 14 s, of which the mutant sweep growth is the larger part. 12 s remain for 11-07 and 11-08: 11-07 (a diff tool, no new core case expected) must measure first and use its written fallback (the row scheduled) if its own delta would take the total past 40 s. Fallback not needed for this plan.

Plan 11-07 lane record. Row `trace-diff` is required, L0, dag weight 2. Run 1 (candidate 69330b3): row 12 s in the lane, lane 147.02 s. The row was then made cheaper (the control builds only the two real
traces and the planted-clock copy, the eight sweep variants compile in parallel; standalone with the prerequisites reused: run 9.8 s to 5.6 s including the sweep, control 3.7 s to 0.65 s), commit 05521f4.
Run 2 of that candidate gave 152.97 s and `verdict=over`: the start load was 6.54 but the machine load rose to 10.75 during the run (check-rights 37 s against 29 to 30, poison-differential 25 s against 14 to 17,
identity-determinism 19 s), so it is reported as it came and not claimed as idle. Run 3 is the single re-measure of the same candidate: 132.60 s at load 8.11 (idle by the line of 9, close to it), PASS 52/52,
`trace-diff` 7 s, `trace-determinism` 11 s, `core-tests` 25 s, `core-mutants` 75 s. This plan adds no core case and no mutant, so its attributed delta is the new row: 7 s, and the differences of `core-tests`
(25 against 26 in 11-06) and `core-mutants` (75 against 73) are noise. RUNNING TOTAL after 11-07 by the method of the earlier records: 28 + 7 = 35 s of 40 s; 5 s remain for plan 11-08. Accounting caveat found
while recording this: the 11-06 total of 28 s was core-tests +6, core-mutants +12 and the new row 10, which does not include the 7 s of `snapshot-roundtrip` that the 11-05 total (14 s = 3 + 4 + 7) did include.
A sum of all rows added to the lane since B0 at run 3 is core-tests +5, core-mutants +14, `snapshot-roundtrip` 7, `trace-determinism` 11, `trace-diff` 7 = 44 s, while the wall delta of the lane against B0 is
+29.8 s at idle (132.60 against 102.82), because rows run in parallel. The owner or the orchestrator decides which of the two measures the phase budget means; the ceilings (150 s idle, 240 s loaded) and the
row timeouts were not edited, and no fallback to the scheduled lane was taken because the measured wall time is inside the ceiling.

## Phase 11 final lane, cumulative accounting and budget verdict (plan 11-08)

Budget ruling (orchestrator, resolving the plan 11-07 question, recorded here as instructed): the phase budget of +40 s idle means the WALL-CLOCK delta of the required lane against B0
(102.82 s idle, plan 10-05 at 771c2c3), measured idle (1-minute load at start at most 6, re-measured once if contended), because rows run in parallel. The sum of attributed row deltas
is reported as well as a conservative figure (44 s at 11-07), but it is not the budget measure. The hard ceilings stay 150 s idle and 240 s loaded and are never raised. If a plan would
push the wall delta over +40 s or the lane over a ceiling, its written fallback is to move a row to the scheduled lane.

Final required lane, candidate X = `ee6314c` (the commit holding the `11-08` lane-budget row; tree clean; `git diff --name-only X Y` of the documentation commit lists only this file):
PASS 52/52 required, 52 controls, 135.42 s, load 5.11 at start (idle), run 20261203T003029Z-18736. Slowest rows: core-mutants 75, check-rights 31, core-tests 27, poison-differential 16,
checker-selftest 14 (the critical path is the mutant sweep plus the rows that wait for it; no row of this plan changed it).

| measure | value | against |
|---------|-------|---------|
| wall delta of the lane against B0 | +32.6 s (135.42 against 102.82) | +40 s idle budget: INSIDE, 7.4 s remain |
| lane wall time | 135.42 s at load 5.11 (idle) | 150 s idle ceiling: inside (14.6 s); 240 s loaded ceiling: inside |
| sum of attributed row deltas (conservative, not the budget) | 48 s: core-tests +7 (20 to 27), core-mutants +14 (61 to 75), snapshot-roundtrip 8, trace-determinism 11, trace-diff 8 | reported only; rows run in parallel |

Per-plan wall deltas against B0 (the measured runs of the table above): 11-01 +13.10 s (idle), 11-02 +25.92 s (loaded, not an idle figure), 11-03 +0.73 s, 11-04 +11.05 s, 11-05 +8.89 s,
11-06 +26.57 s (run B, idle), 11-07 +29.78 s (run 3, idle), 11-08 +32.60 s (idle). Plan 11-08 added no row to the required lane (the claims add two claim files that `claim-check` reads,
0 s; `claims-report` 4 s as before) and grew the lane by the +2.8 s noise and growth of the existing rows over the 11-07 run. VERDICT: the phase passes the +40 s idle budget by the
wall-clock measure (+32.6 s) and both ceilings; by the conservative sum (48 s) it would not, which is why the ruling above names the wall-clock measure. No ceiling, timeout or job bound
was edited and no fallback to the scheduled lane was needed. Plans after this one (11-09 triage, Phase 12) have 7.4 s of wall budget left and must measure first.

Standalone runs on the same clean candidate X (logs `build/p11-08/*.log`, git-ignored; each started after the lane, load shown by `uptime` at the end of the run):
`checks/core-mutants.sh`: `91 mutant(s) each detected by exactly its declared cases` (plus the `none` control), 69.9 s real; `checks/claims-report.sh --check`: 15 claim sections match; snapshot fuzz
`checks/fuzz-parsers.sh --target snapshot`: `FUZZ-OK snap seed=20261202 iters=2000 accepted=664 refused=1336 outcome_digest=70e13235ffda3525`, corpus 44 checks, 24.6 s, and its `--control`
ends `FAIL-REASON: fuzz.planted-oob` (exit 1, clean run line repeated), 34.3 s; recording fuzz `checks/fuzz-parsers.sh`: rec 300000 (digest 3edec295217dae22), header 60000
(bfc58eb94df8815a), facade 8000 (43278b4880f8a9dc), 18.6 s, and its `--control` ends `FAIL-REASON: fuzz.planted-oob`, 21.1 s. Individually: claim-lint, inventory-lint, bash32-compat,
check-names, facade-imports and `check-rights --history` (`RIGHTS clean files=685 blobs=1694`) PASS. The fuzz rows are scheduled and no claim cites them; the numbers are the seeded
inputs that survived, not coverage.

## Phase 11 verifier response (plan 11-09)

Findings of `.planning/phases/11-save-states-and-trace-tooling/11-INDEPENDENT-VERIFICATION.md` (verdict PASS WITH WARNINGS, no blocker). The full table, one row per finding with
evidence, is `.planning/phases/11-save-states-and-trace-tooling/11-VERIFIER-RESPONSE.md`; this section records what changed in the checks and the limits that stay.

Changes in the checks (all with a hand-derived expectation and a negative control; the source of each is the commit named in the response):

- `snapshot-roundtrip` (W1, W6): the runner refuses a resume whose sidecar `next_event` is not `events_applied` plus the serialized queue count (new control `next-event-tampered`: the pad90
  chunk 1 snapshot has count 1 and cursor 1, the sidecar edit 1 to 0 must be `REFUSED: resume.accumulator next_event` with exit 2 and no output directory, after the untampered resume exits 0);
  the preflight pins the consumer constant `SNAP_FILE_INPUT_COUNT_AT` (131428) to `64 + SNAP_O_snes_input_count`; the capture properties read their offsets by name from `c/core/snap.inc`
  and the queued property requires a count of exactly 1. A read of the neighbouring `has_last` word in place of the count passes the default run and is caught by `--control`
  (`snapshot.control-passed capture-point-empty`, shown by planting it).
- Core cases (W2, no new mutant, ceiling 91 unchanged): hostile rows for each magic byte and `header_len`, `advanced = 2` at clock 0, an input count of 17 over sixteen events at one time, a queue
  `[5000, 9000, 7000]` with `last_at` 7000, and a forced `dsp_wr_flag = 1` in the identity row. The six verifier mutants were re-run against the extended cases in a scratch copy (`checks/mutants.tsv`
  with only those rows, same script): each is detected by its own cases and none survives (sets in the response). The 91 registered mutants are each still detected by exactly their declared cases.
- `trace-determinism` (W3): a 128-clock DMA step (exactly 32 records, `ovf=0`, not counted in the footer) and a run of exactly N steps (cap N passes, cap N - 1 is refused), N read from the footer of
  the default trace; three more plants (`ovf-col-ge`, `ovf-count-ge`, `cap-gt`), each caught by its own boundary check only (the control runs that check alone for these three).
- `trace-diff` (W5): 15 scenarios (lines of exactly 8192 and 8193 bytes, a footer without its LF, 33 and 32 records, `ovf=2`, an identity field without `=`, one per record sub-field) and 13 tool
  mutants (21 in all, each failing exactly its declared set; the `rec-index-off-by-one` set grew by the scenarios that name `rec[4]`). The clean tool already refused the 8193-byte line; the
  one-byte overflow existed only in the verifier's mutant, and the new scenarios plus the mutant `line-limit-off-by-one` now pin the boundary.
- `checks/wasm-replay.sh --snapshot-selftest --expect-tree HASH` (W7): refuses with `wasm.source-mismatch` before any build or runtime when `scripts/tree-hash.sh` differs from HASH; the window
  printer prints the command with the tree hash and its `--selftest` runs the refusal. The hash covers tracked and untracked-not-ignored files; git-ignored files (`build/`, `.tools`) are not bound.
- Plain `checks/wasm-replay.sh --plan-check` is byte-stable (I2): the scratch path and the digest of the fresh synthetic archive printed by the toolchain self-test are replaced by fixed words.
- `claim-lint` (W9): three more always-banned phrasings (`matches real console`, `faithful to the console`, `restores any game` and its variants). It stays a lexical tripwire: a reworded
  over-claim passes, review of claim text is still required.

Limits that stay:

- The default run of `snapshot-roundtrip` does not exercise the three identity gates (snapshot SHA-256, recording SHA-256, content SHA-256) of the resume path; only `--control` does (W4). The lane
  inventory row runs both; a lane that dropped the control would lose them silently.
- The sidecar is not integrity protected beyond its three SHA-256 equalities; `chunk_index` and `audio_boundary_clock` are range checked only (W1 remainder, `docs/runner.md`).
- The validator accepts `dsp_wr_flag` 1 (range 0..1) although a boundary never produces it; the commit is now pinned by the identity row, the range is not tightened (W2).
- `consumer/replay.c` and `consumer/trace.h` have plants and controls, not registered mutants (DEV2-M7 covers `c/**` only), so the guard of an unplanted line there is the scenario set, not a sweep.
- The diff tool compares text: two footer-less equal traces report SAME, and traces of different recordings that agree on every step column print a NOTE identity line and then SAME (exit 0).
- The lane-budget result is inside the +40 s wall measure by 7.4 s at 11-08, a margin smaller than the run-to-run spread seen for one candidate (152.97 s and 132.60 s at 11-07); user CPU time of the
  lane grew from 303.6 s (10-04) to 546.1 s (11-08), which the wall measure does not show (W8). The ruling stands, the figures are reported as they are.
- The WASI half, the lane timings and everything under git-ignored `build/` were read, not reproduced, by the verifier (a one-commit clone); the verifier is context-fresh, not an independent
  organisation, tool or hardware.

Lane record of plan 11-09 (the follow-up to the frozen candidate `ea2504b`: one consumer source change, checks, tests, claims and docs changed, so the lane was re-run; row `11-09 150 240` added in 1643801).
Run 1 (loaded) passed in 180.49 s; run 2 missed the idle ceiling by 2.55 s (152.55 s): the miss rule was applied without raising a ceiling, a timeout or a row. The measured cause was this plan's own
rows: `trace-determinism` 11 to 42 s (the four older plants also ran the two new boundary checks, two more trace runs each) and `trace-diff` 8 to 19 s (21 tool mutants ran their 48 scenarios one after
another), plus noise in `core-mutants` (+4 s) and `check-rights` (+4 s). The fix kept every check and every declared set: the older plants skip the boundary checks (the three newer plants run only
the one that catches them) and the tool-mutant scenarios run in parallel with a stderr directory per variant. Run 3 on the fixed candidate: `PASS (52/52 required, 52 controls)`, 140.10 s at
load 6.56 (idle), 10 s inside the 150 s ceiling and far inside 240 s. Standalone `trace-diff` 7 s, `trace-determinism --control` 20 s, snapshot-roundtrip default 8 s and `--control` 13 s.
Cumulative phase accounting (wall-clock measure of the 11-08 ruling): 140.10 against B0 102.82 = +37.3 s of the +40 s idle budget, 2.7 s remain (11-08: +32.6 s). This plan added +4.7 s of wall time
(core-tests +0, core-mutants +4, trace rows about +12 s in row time, which run beside the mutant sweep) by its cases, controls and scenarios; the sum of attributed row deltas is higher and is not
the budget measure. Plans after this one have 2.7 s of wall budget left and must measure first; the fallback stays the scheduled lane. Final-tree checks on `ca67711`: claim-lint, inventory-lint,
bash32-compat, check-names, facade-imports, `claims-report --check` and `--control`, lane-accounting cases, `check-rights --history` (`RIGHTS clean files=690 blobs=1722`) all pass; the 91 mutants
were each detected by exactly their declared cases in the standalone sweep after the case edits and in lane runs 1 to 3.

## Phase 12 mutant harness (plan 12-01, DEV2-M8)

The ruling `DEV2-M8` (`docs/decisions/phase2-deviations.md`) keeps the required table `checks/mutants.tsv` at 91 mutants plus `none` and puts the Phase 12 mutants in two
separate tables of at most 8 rows each (`checks/mutants-hirom.tsv`, `checks/mutants-sram.tsv`, created by plan 12-06). `checks/core-mutants.sh` gained flags for that; every default is
unchanged (no flag prints the same preflight line and the same `91 mutant(s) each detected by exactly its declared cases` result as before).

| Flag or mode | Meaning | Refusal (exit 1 unless noted) |
|--------------|---------|-------------------------------|
| `--table PATH` | the table to sweep (default `checks/mutants.tsv`) | `ENV:` exit 2 when missing |
| `--expect N` | the exact mutant count of that table (default 139, positive integer) | `mutants.count` (count differs), `mutants.control-missing` (not exactly one `none` row), usage exit 2 |
| `--id NAME` | the row the `--control` preflight corrupts (default `bus-double-charge`) | `mutants.id-unknown` (exit 2); the control also requires the corrupted table to differ from the original |
| `--exclude-prefix P1,P2` | cases whose name starts with a listed prefix are not run, by any mutant or by the survival control; `excluded=K` is printed in the preflight and final lines | `mutants.excluded-declared` (a row declares an excluded case); empty entry is a usage error (exit 2) |
| `--param-control` | preflight-level scenarios on temp tables, no build (under a second): count mismatch, missing `none`, exclusion count against `grep -c '^apu\.' checks/core-tests.expected`, excluded-declared refusal, the forwarded preflight control with a real and with an absent `--id` | ends `core-mutants: param control ok`; a scenario that does not fail as declared ends `mutants.param-control NAME` |

The forwarding change: the `--control` preflight child call now passes `--expect` (and `--exclude-prefix`), so the control of an 8-row table fails for its declared reason
(`mutants.not-applied ROW source match count=0`) and not at the row-count rule. A table whose rows declare only `core=` sets used to die in the `none` survival control because the
vector objects were not built; the control now builds them for the `none` row (`HAS_VECTOR_MUTANT` is set when the control runs).

The required inventory row `core-mutants` passes `--exclude-prefix cart.,sram.` in both its command and its control, so cases named `cart.*` and `sram.*` added by plans 12-02 to 12-05
(several with 4 MiB images) are never run by the 91-mutant sweep or the `none` survival control and the 91 declared sets cannot change. A kill proves only that the cases detect one
single-line substitution, not coverage and not a hardware claim.

`checks/fuzz-parsers.sh --preflight` runs the script-syntax check, the file-exists loop and the two consistency preflights (closed refusal allowlist, `ZO_` offsets) without a compile;
`--preflight-control` drops every driver row of one id (`snes.header-ambiguous`) from a temp copy and requires `fuzz.allowlist-drift`. Plans that add refusal literals prove the
allowlists with `--preflight` in the same change instead of a full fuzz build.

Measured in plan 12-01 (standalone, load about 7 at start, so loaded, not idle): `core-mutants.sh --control --exclude-prefix cart.,sram.` 9 s (exit 1, `MUTANT none survived`,
`FAIL-REASON: mutants.survived`, `excluded=0` because no `cart.*` or `sram.*` case exists yet); the unmodified default sweep 84 s, `91 mutant(s) each detected by exactly its declared
cases`, load average 6.66 at start and 11.94 at the end (it was the only sweep and ran beside other activity of the machine).

## Phase 12 local lane windows

Local required-lane windows on candidates of `main` under `docs/decisions/standing-local-lane-approval-2026-12-02.md` (through the close of Phase 12). Phase budget (12-CONTEXT D-10):
required additions at most +6.0 s, judged on the median of three idle runs; ceilings 150 s idle and 240 s loaded (`checks/lane-budget.tsv`, row `12-01` and the Phase 12 comment line), never raised.
"Idle" below means load average 1 at start of at most 6 (the runner's own `mode` column says `idle` for any load below half of the 18 CPUs, so it is shown separately); the owner's
machine was in use throughout (a game and indexing were running), which is why the load is never near zero.

| Plan | Candidate | Result | Real s | Runner mode | Load1 at start | Slowest rows (s) | core-tests | core-mutants | s0-replay | check-ledger |
|------|-----------|--------|--------|-------------|----------------|------------------|-----------:|-------------:|----------:|-------------:|
| 12-01 baseline attempt 1, discarded (loaded start) | 476e529 | PASS 52/52, 52 controls | 223.14 | loaded | 11.19 | core-mutants 144, check-rights 43, core-tests 33 | 33 | 144 | 16 | 10 |
| 12-01 baseline attempt 2, discarded (loaded start, back to back) | 476e529 | PASS 52/52, 52 controls; over the loaded ceiling by 6.01 s | 246.01 | loaded | 17.69 | core-mutants 138, check-rights 60, core-tests 46 | 46 | 138 | n/r | n/r |
| 12-01 baseline attempt 3, discarded (loaded start, back to back) | 476e529 | PASS 52/52, 52 controls; over the loaded ceiling by 0.57 s | 240.57 | loaded | 16.09 | core-mutants 138, check-rights 58, core-tests 42 | 42 | 138 | n/r | n/r |
| 12-01 idle run 1 | 476e529 | PASS 52/52, 52 controls; over the idle ceiling by 18.75 s | 168.75 | idle (5.90 is below 9) | 5.90 | core-mutants 102, check-rights 37, core-tests 28 | 28 | 102 | 15 | 7 |
| 12-01 idle run 2 | 476e529 | PASS 52/52, 52 controls | 132.26 | idle | 5.47 | core-mutants 76, check-rights 31, core-tests 24 | 24 | 76 | 10 | 7 |
| 12-01 idle run 3 | 476e529 | PASS 52/52, 52 controls | 132.12 | idle | 5.71 | core-mutants 74, check-rights 32, core-tests 26 | 26 | 74 | 10 | 7 |
| 12-02 run 1, loaded (load rose from 6.14 to 13.4 during the run), not a measurement | bb05be0 | PASS 52/52, 52 controls; over the idle ceiling by 13.19 s | 163.19 | idle (6.14 is just above the 6.0 cut, load 13.4 by the end) | 6.14 | core-mutants 94, check-rights 37, core-tests 30 | 30 | 94 | 12 | 8 |
| 12-02 run 2 | bb05be0 | PASS 52/52, 52 controls | 129.90 | idle | 5.74 | core-mutants 73, check-rights 30, core-tests 25 | 25 | 73 | 10 | 7 |
| 12-03 run 1 | 980cab6 | PASS 52/52, 52 controls | 132.36 | idle | 3.54 | core-mutants 76, check-rights 29, core-tests 25 | 25 | 76 | 11 | 7 |
| 12-04 run 1 | baa1e17 | PASS 52/52, 52 controls | 128.63 | idle | 4.38 | core-mutants 73, check-rights 29, core-tests 25 | 25 | 73 | 10 | 7 |
| 12-05 run 1 | dc9349e | PASS 52/52, 52 controls | 130.81 | idle | 2.83 | core-mutants 74, check-rights 30, core-tests 25 | 25 | 74 | 12 | 8 |

(`n/r`: not read for the discarded attempts 2 and 3.) The three idle runs were started one at a time after waiting for the 1-minute load average to fall below 6 (waits of 180 s, 210 s and
120 s); the candidate `476e529` is the tree after the lane-budget row commit, clean at each start. The first three attempts were started back to back, so each inherited the previous
run's own tail of load, and they are not baselines.

Row medians of the three idle runs (s): core-tests 26, core-mutants 76, s0-replay 10, check-ledger 7, s0-source 5, consumer-ctest 8.

**B12m = 132.26 s** (median real seconds of the three idle runs 168.75, 132.26, 132.12). Phase 12 target: **B12m + 6.0 s = 138.26 s** (median of three idle runs at the phase close).
The spread of one candidate was 36.6 s here (11-09 saw 152.97, 132.60 and 140.10 for one candidate), which is larger than the whole +6 s budget: a single run can neither meet nor miss the target.
Idle run 1 exceeded the idle ceiling although this plan added nothing to the lane (the only lane-visible edit is the argument `--exclude-prefix cart.,sram.`, which excludes no case today,
`excluded=0`): its `user` seconds were 732 against 570 and 557 for runs 2 and 3, every slow row was proportionally slower, and the load average rose from 5.9 to 10.9 during the run (owner
activity), so the cause read from the row timings is contention, not a row. No ceiling, timeout or row was changed; run 1 stays in the median as measured. Plans 12-02 onward judge their
additions against 132.26 s and their per-row medians.

Standalone, loaded (load about 7 at start): `core-mutants.sh` default sweep 84 s, 91 mutants each detected by exactly its declared cases; `--control --exclude-prefix cart.,sram.` 9 s.

Plan 12-02 (HiROM core, candidate `bb05be0`, clean tree, started one at a time after the 1-minute load fell): standalone first, the eight `cart.*` core cases cost 0.06 to 0.08 s each as separate processes
(about 0.5 s together, process start included) and the contract case `create-cart-profiles` plus its control about 0.1 s, so the attributed addition is about 0.6 s against the plan cap of 1.0 s. Run 1 started
at load 6.14 and the owner's machine rose to 13.4 during it (every slow row proportionally slower: core-mutants 94 s against the 73 to 76 s of the quiet runs, whose 91 declared sets are unchanged by
construction), so it is recorded and not used. Run 2 (load 5.74 at start) gave 129.90 s against B12m 132.26 s; the per-row seconds against the B12m medians are core-tests 25 (26), core-mutants 73 (76),
s0-replay 10 (10), check-ledger 7 (7): no row moved by more than run-to-run noise, and the real-seconds difference of -2.36 s is inside the 36 s spread of one candidate, so it is not an improvement. Running
total of required additions after this plan: about 0.6 s of the +6.0 s phase target (reserve about 5.4 s); ceilings 150 s idle and 240 s loaded unchanged. The required sweep reports
`core-mutants: 91 mutant(s) each detected by exactly its declared cases excluded=8` (8 equals `grep -c '^cart\.' checks/core-tests.expected`), and `--control --exclude-prefix cart.,sram.` exits 1 with
`MUTANT none survived` and `FAIL-REASON: mutants.survived`.

Plan 12-03 (generator and HiROM guest, candidate `980cab6`, clean tree, `build/check` moved aside to `build/check.pre-12-03`, one run, load 3.54 at start, `mode=idle`): `BUDGET plan=12-03 real=132.36 load1=3.54 ncpu=18 mode=idle
ceiling=150 verdict=ok`, `CHECK RESULT: PASS (52/52 required, 52 controls)`. Row seconds against the B12m medians: core-tests 25 (26), core-mutants 76 (76), s0-replay 11 (10), check-ledger 7 (7), s0-source 5 (5), consumer-ctest 6 (8);
the real-seconds difference against B12m is +0.10 s, far inside the 36 s spread of one candidate and the 1 s granularity of the row seconds, so it measures nothing. Critical path read from `timing.txt` of the run: core-tests (27 to 52 s) then
core-mutants (52 to 128 s) then identity-validate and claim-check; `check-ledger` (1 to 8 s) and `s0-replay` (56 to 67 s) are off it, and the sweep excludes the new `cart.*` cases (`excluded=11`, equal to `grep -c '^cart\.' checks/core-tests.expected`),
so none of the additions is on the critical path except through the three cheap core cases. Standalone attribution (process start included): the three new core cases about 0.17 s, the four facade contract cases about 0.32 s, and the
two extra ledger rows four `gen-cart.c` compiles of about 0.06 s each, 0.25 s in `check-ledger` (traced with a compiler shim: 4 `gen-cart.c`, 10 `gen-s0.c` and 8 other generator compiles in one run); the sum, about 0.7 s, is above the plan cap of 0.5 s when
read as process time and inside it as measured in the lane (row deltas of 1 s granularity, lane +0.10 s). Both readings are recorded; the running total of attributed additions is about 1.3 s of the +6.0 s target (plan figure after this plan: 2.0 s,
reserve about 4.7 s), and the phase-close median of three idle runs (plan 12-07) is the measurement that counts. No ceiling, timeout or row was edited; only one idle run was taken, so no median is claimed.

Plan 12-04 (battery SRAM, candidate `baa1e17`, clean tree, `build/check` moved aside to `build/check.pre-12-04`, one run started after the 1-minute load was below 6, `mode=idle`): `BUDGET plan=12-04 real=128.63 load1=4.38 ncpu=18 mode=idle
ceiling=150 verdict=ok`, `CHECK RESULT: PASS (52/52 required, 52 controls, lane=required)`. Row seconds against the B12m medians: core-tests 25 (26), core-mutants 73 (76), s0-replay 10 (10), check-ledger 7 (7), s0-source 5 (5), consumer-ctest 6 (8);
the real-seconds difference against B12m is -3.63 s, inside the 36 s spread of one candidate and the 1 s granularity of the row seconds, so it is not an improvement and measures nothing. Critical path from `timing.txt`: core-tests (27 to 52 s) then core-mutants (52 to 125 s)
then identity-validate (125 to 129 s); `check-ledger` and `s0-replay` (56 to 66 s) are off it, and the sweep excludes the ten `sram.*` cases with the eleven `cart.*` cases (`excluded=21`, equal to `grep -c '^cart\.\|^sram\.' checks/core-tests.expected`), so the new
cases reach the critical path only through core-tests. Standalone attribution, each case as its own process with process start included: the ten `sram.*` cases 0.06 to 0.08 s each, about 0.7 s together (plan cap 1.0 s), plus about 0.05 s for the facade status smoke inside `create-cart-profiles`.
Running total of attributed additions: about 2.0 s of the +6.0 s phase target (plan figure after this plan: 3.0 s, reserve about 4.0 s); the phase-close median of three idle runs (plan 12-07) is the measurement that counts; only one idle run was taken here, so no median is claimed. No ceiling, timeout or row was edited.
Required sweep after the change: `core-mutants: 91 mutant(s) each detected by exactly its declared cases excluded=21`; `--control --exclude-prefix cart.,sram.` exits 1 with `MUTANT none survived`, `FAIL-REASON: mutants.survived` and a visible `excluded=` count.

Plan 12-05 (SRAM guest and power cycle, candidate `dc9349e`, clean tree, `build/check` moved aside to `build/check.pre-12-05`, one run started at 05:21:45 UTC with load 2.83, `mode=idle`): `BUDGET plan=12-05 real=130.81 load1=2.83 ncpu=18 mode=idle
ceiling=150 verdict=ok`, `CHECK RESULT: PASS (52/52 required, 52 controls, lane=required)`. Row seconds against the B12m medians: core-tests 25 (26), core-mutants 74 (76), s0-replay 12 (10), check-ledger 8 (7), s0-source 5 (5), consumer-ctest 7 (8);
the real-seconds difference against B12m is -1.45 s, inside the 36 s spread of one candidate and the 1 s granularity of the row seconds, so it measures nothing. Critical path as before: core-tests (27 to 52 s) then core-mutants (52 to 126 s) then identity-validate;
`s0-replay` (56 to 68 s) and `check-ledger` (0 to 8 s) are off it, and the sweep excludes the three new `sram.guest-*` cases with the rest (`excluded=24`, the `cart.` plus `sram.` count of `checks/core-tests.expected`), so the cases reach the critical path only
through core-tests. Standalone attribution, each case as its own process with process start included: `sram.guest-power-cycle` 0.13 s, `sram.guest-fail` 0.10 s, `sram.guest-controls` 0.19 s (0.42 s together; the boot 1 run is 1483430 master clocks, about 4.2
frames of the 8-frame watchdog, and boot 2 973600); the eight facade contract cases 0.08 to 0.11 s each (about 0.8 s) and the two control cases about 0.2 s in `s0-replay --control`; two more generated ledger rows, each built twice, about 0.3 s in `check-ledger`
(a `gen-cart.c` compile of about 0.06 s per build). Sum about 1.7 s against the plan cap of 2.0 s. Running total of attributed additions: about 3.7 s of the +6.0 s phase target (plan figure after this plan: 5.0 s, reserve about 2.3 s); the phase-close median of
three idle runs (plan 12-07) is the measurement that counts, and only one idle run was taken here, so no median is claimed. Ceilings 150 s idle and 240 s loaded unchanged; no row, timeout or run list was edited besides the two cases' lines in `s0-replay` and
the two enumerating comment lines of `checks/inventory.tsv`. Required sweep: `core-mutants.sh --exclude-prefix cart.,sram. --preflight` reports 91 mutants and `excluded=24`.

### Phase 12 HiROM core

Plan 12-02 (CRT-01). Machine profile `s0-ntsc-hirom`: core and facade only (`superfriendo_create`, `superfriendo_load`, `SUPERFRIENDO_SUPPORTED_PROFILES`). It has no `profiles/*.profile` record, is not in `checks/s0-profile.sh`, the
package or WASI lists, the runner (`consumer/replay.c` stays `s0-ntsc-lorom` only), recordings or snapshots, and it is not confirmed by the owner gate G4. The header is experimental and promises no ABI.
Limits: HiROM map bytes `$21` and `$31` only (the speed bit is ignored; FastROM timing effects are not modelled), ROM 64 KiB to 4 MiB, a power of two or the sum of two distinct powers of two (the two-part
mirroring rule), no cartridge RAM (a non-zero `$FFD8` is
`snes.sram-unsupported`, and the core entry with `sram_allowed` 1 under HiROM is a permanent `snes.sram-unsupported`), no coprocessor, a 512-byte copier prefix stripped, ExHiROM (`$25`, `$35`) refused.

Translation (one expression, `c/core/bus.inc`, selected by the cart mapping tag 1): `index = ((bank & 0x3F) << 16) | off16`, mapped by `snes_map_offset` (power of two: the existing mask; two-power sum: the
larger block low, the smaller repeated to the next power of two). The existing guard is unchanged and evaluated first:
no ROM below `$8000` in `$00-$3F` and `$80-$BF`, none in `$7E`/`$7F`. The LoROM formula and its acceptance set are untouched: `superfriendo_core_snes_validate` and `superfriendo_core_snes_power_on` are the (mapping 0,
`sram_allowed` 0) wrappers, and the frozen pin `cart.lorom-validate-pin` (49 hand-patched images, committed and passing before any line of the validator changed) still passes.
Cart block: `superfriendo_core_cart` after the ROM view in `superfriendo_core_snes` (mapping, `sram_size`, `sram_allowed`, one reserved word, `sram[32768]`), envelope storage that no snapshot serializes;
`sizeof(superfriendo_core_sys)` 529792 and the snapshot size 528476 are unchanged; power-on zero-fills the whole array on every load.

Table rows (cases `cart.hirom-peek-table`, `cart.hirom-peek-128k`, `cart.lorom-map-unchanged`; literal expected values, each row with an alias audit against a `<< 15` shift, a `0x1F` mask and the
LoROM formula; rows and their source status from `docs/cart-map-sources.md`):
`$C0-$FF` linear view (agree: manual, fullsnes, wiki); `$00-$3F` and `$80-$BF` at `$8000-$FFFF` show the upper half of bank `$C0+n` (agree); `$01:0100` is the WRAM mirror and `$7E:8100` is WRAM
(agree); the mirror of `$C0-$FD` at `$40-$7D` (two-source: the manual's Mode 21 figure is silent, fullsnes and the wiki state it; recorded as a community-sourced convention, `not_tested`); masking the
bank with `0x3F` (one-source: only the wiki gives the pin list; `not_tested`); mirroring of images smaller than 4 MiB by the two-part rule (two-source; the two-part mirroring rule).
The `$40-$7D` and bank-mask rows are the rows to label community-sourced in any later claim text; the primary-sourced rows are the `$C0-$FF` view and the `$00-$3F`/`$80-$BF` upper half.

Refusal ids under the HiROM profile, in order: `snes.null-content`, `snes.size-too-small`, `snes.size-over-cap`, then the copier strip (`(size & 0x7FFF) == 0x200`) and the shape test on the
stripped size (`snes.size-unsupported-shape` for a size needing three or more powers of two), `snes.header-truncated` (fewer than
64 KiB), `snes.header-ambiguous` (a LoROM-looking header at `$7FC0` and a HiROM header at `$FFC0`), then the map byte at `$FFD5` (`$21`/`$31` accepted, `$25`/`$35` `snes.mapping-unsupported`,
`$20`/`$30` or a LoROM-looking header at `$7FC0` `snes.mapping-profile-mismatch`, otherwise `snes.header-missing`), `snes.cartridge-unsupported`, `snes.sram-unsupported`, region
(`snes.region-ambiguous`, `snes.region-not-ntsc`), `snes.reset-vector-invalid`, `snes.declared-size-invalid`, `snes.declared-size-mismatch` (the declared size is compared
against the next power of two of the stripped size, so it does not detect a truncated prefix). The complement/checksum pair is metadata (Phase 56, HEADER-01): a consistent pair records
`verified` or `mismatch` against the folded normalized-view sum, an inconsistent pair or a `0x0000`/`0xFFFF` field records `absent`, and none of the three is a refusal, so the pair has no refusal id at all. `snes.mapping-profile-mismatch`
exists only under the HiROM profile; the fuzz driver creates only `s0-ntsc-lorom`, so the id carries a declared-unreached reason in HDR_IDS and FAC_IDS (`fuzz-parsers.sh --preflight`).
Where a profile's own map byte does not declare one of its map modes, both profiles refuse a conforming chip header at `$7FC0` or `$FFC0` (consistent checksum pair included;
`docs/cart-map-sources.md` row 18) as `snes.mapping-unsupported`, ahead of the profile-mismatch and inference answers (Phase 81, case `cart.chip-header`).

Snapshots: a HiROM machine has none. `superfriendo_core_snes_snapshot_refusal` returns `snapshot.profile` for any mapping other than LoROM; the facade calls it before the size query in `superfriendo_snapshot` and before parsing
in `superfriendo_restore`, and the core writer and restore call it again (cases `cart.snapshot-gate` and the contract case `create-cart-profiles`).

Mutants of this code are not in the required table (`checks/mutants.tsv` stays 91 plus `none`); they live in the separate scheduled table of plan 12-06 (DEV2-M8). The required sweep excludes `cart.*` and `sram.*`.
Nothing here is a hardware observation, a compatibility statement or a claim about real or commercial HiROM cartridges.

### Phase 12 cartridge generator and HiROM guest

Plan 12-03 (CRT-01). `tools/gen-cart.c`, `scripts/gen-cart.sh` and `fixtures/s0/diag-cart.spec` are a separate generator for cartridge guest images: no assembler, no toolchain pin, no third-party byte.
As of plan 12-03, `tools/gen-s0.c`, `scripts/gen-s0.sh`, `fixtures/s0/diag-s0.spec`, `checks/s0-source.sh` and the five S0 ledger rows were byte-identical to `753297c` (`git diff --quiet 753297c -- ...` and a row diff by id); that identity holds for the commit it described, and plan 54-01 edits the generator, the script, the checker and the ledger (now seven rows). `checks/s0-source.sh`
still regenerates the seven images byte-identically. The compile line is `clang -std=c17 -O2 -Wall -Wextra -Werror -pedantic` (the gen-s0 flags; the byte emitter is small, so the optimisation level is not performance-critical either way).
The spec reader is strict: an unknown, duplicate, invalid or missing key is an error. Licence was `unselected` when this plan landed; since the owner decision G10 (2026-12-03) original rows carry `Apache-2.0` (redistribution `repo-internal`, approval `n-a-original`, D-25 vocabulary), enforced by `checks/check-ledger.sh` (`ledger.licence`).

Ledger rows: the committed spec row `cart-diag-source` and two `generated-build-only` rows, `cart-hirom-pass` and `cart-hirom-fail` (128 KiB each, source the spec, build command the script, toolchain as the S0 rows). The images are never
committed. `scripts/gen-cart.sh` has a ledger mode (`GSD_LEDGER_FIXTURE_ID` and `GSD_LEDGER_FIXTURE_PATH`) that writes only the named row's image and rejects every other id/path pair (`gen-cart: unknown fixture-ledger identity`).
`checks/check-ledger.sh` builds each generated row twice; a traced run showed four `gen-cart.c` compiles for the two rows (the S0 rows cost ten), about 0.06 s per build. `ensure_cart_fixtures` (beside `ensure_s0_fixtures`)
writes into its own directory `CHECK_OUT/fixtures/cart-source/run-a`, verifies each image against its ledger hash and regenerates through a temporary directory with an atomic rename; `core-tests`, `core-mutants`
and, unguarded, `s0-replay` call it (the lane runs `s0-replay` with `REUSE_CURRENT_PREREQUISITES=1`, where no cart image is built by the reuse block). `checks/dag.tsv` names the write set `fixtures/cart-source`.

The guest (128 KiB, map byte `$21`, header at file `0xFFC0`, reset vector `0x8000` at file `0xFFFC`, size code 7) uses no PPU, NMI, IRQ or DMA, and every vector word points at its own idle loop. It reads twelve cells, sets failure bit
i when read i differs from its expected tag, and writes the report at `$7E:1F00` (version 1, failure word, then the verdict word last: `0x600d` pass, `0xdead` fail). Marker cells are unique one-byte tags in a constant `0x55` fill:
`A1` at file `0x000100`, `A2` at `0x008F00`, `A3` at `0x010100`, `A4` at `0x018100`.

| Read | CPU address | Expected tag | File offset | Source status |
|-----:|-------------|--------------|-------------|---------------|
| 0 | `$C0:0100` | A1 | `0x000100` | primary (linear view) |
| 1 | `$40:0100` | A1 | `0x000100` | community-sourced mirror, not tested against hardware |
| 2 | `$C0:8F00` | A2 | `0x008F00` | primary |
| 3 | `$00:8F00` | A2 | `0x008F00` | primary (upper half of bank `$C0`) |
| 4 | `$80:8F00` | A2 | `0x008F00` | primary |
| 5 | `$40:8F00` | A2 | `0x008F00` | community-sourced mirror, not tested against hardware |
| 6 | `$C1:0100` | A3 | `0x010100` | primary |
| 7 | `$41:0100` | A3 | `0x010100` | community-sourced mirror, not tested against hardware |
| 8 | `$C1:8100` | A4 | `0x018100` | primary |
| 9 | `$01:8100` | A4 | `0x018100` | primary |
| 10 | `$C2:0100` | A1 | `0x000100` | community-sourced image-size mirror, not tested against hardware |
| 11 | `$C3:8100` | A4 | `0x018100` | community-sourced image-size mirror, not tested against hardware |

The fail twin is the same program with read 3 expecting A3: it reports `0xdead` with failure bits `0x0008`. The two images differ at exactly three file offsets, `0x807E` (the expected tag), `0xFFDC` and `0xFFDE` (the
complement and checksum low bytes); `cart.hirom-twin-diff` lists them as literals and compares every other byte. Through the core (`cart.hirom-guest-pass`, `cart.hirom-guest-fail`, checked peek of the report) and through the
facade (contract cases `hirom-guest-pass` and `hirom-guest-fail` on `s0-ntsc-hirom`, advanced in chunks under a 3-frame watchdog) the pass image reports `0x600d` with no failure bits and the twin `0xdead` with `0x0008`; the same image under
`s0-ntsc-lorom` is refused as `snes.header-missing` and a following advance is `BAD_STATE` (`hirom-under-lorom`). The control `hirom-guest-wrong-expectation-control` feeds the twin the pass expectation and must end `s0.assertions`
(`S0-CONTROL ... ok` in `checks/s0-replay.sh --control`). Negative control run during the plan: a `<< 15` bank shift in `c/core/bus.inc` made the pass guest report `0xdead` with failure bits `0x07c0` (reads 6 to 10), reverted
with no diff.

Alias audit (every build, so every ledger build): each expected tag must differ from the byte that a 15-bit bank shift, a `0x1F` bank mask, the LoROM formula applied to the same address and a bank-ignoring fallback would read,
unless that formula lands on the same file offset (it then cannot tell); each tag differs from the fill and from the other tags; each of the shift, LoROM and bank-ignoring alternatives is told apart from the truth by at least one read
(the `0x1F` mask cannot differ on an image of 128 KiB or less). A failing audit exits non-zero with `cart.alias`. `scripts/gen-cart.sh --selftest` prints `CONTROL NAME detected` for each of: strict reader (unknown, duplicate, missing key), alias audit (tag equal
to the fill, two markers sharing a tag, a read set that tells no formula apart), fail twin expectation equal to the pass expectation, determinism (two builds identical) and the ledger refusal of an unknown id/path pair.

`not_tested`: the guest depends on the `$40-$7D` mirror (reads 1, 5, 7) and the image-size mirror (reads 10, 11), each a convention recorded as two-source in `docs/cart-map-sources.md`, and the pass verdict therefore rests on
community statements for those reads; nothing here was observed on a cartridge. The guest does not exercise cartridge RAM, FastROM timing, ExHiROM, coprocessors or any peripheral. A pass shows that the model is self-consistent with the
documented table and that the 65816 core runs code from a HiROM reset vector; it is not a hardware observation and states nothing about any real or commercial cartridge.

### Phase 12 battery SRAM

Plan 12-04 (CRT-02 stays Pending until plan 12-05 and the independent check of plan 12-07). Machine profile `s0-ntsc-lorom-sram`: core and facade only (`superfriendo_create`, `superfriendo_load`, `SUPERFRIENDO_SUPPORTED_PROFILES`, `superfriendo_sram_export`, `superfriendo_sram_import`).
It has no `profiles/*.profile` record, is not in `checks/s0-profile.sh`, the package or WASI lists, the runner, recordings or snapshots, is not G4-confirmed, and `profile_scoped_claims` stays none. The confirmed `s0-ntsc-lorom`
acceptance set did not move: `cart.lorom-validate-pin` passed on the refactored validator unchanged, and a cartridge with RAM under that profile is still `snes.cartridge-unsupported` or `snes.sram-unsupported`. A HiROM machine
(`sram_allowed` 1 with mapping 1) is still `snes.sram-unsupported`, pinned by `cart.hirom-validate-accept` and `sram.validate-pairs`.

Provenance and `not_tested`: the placement (rows 14 to 16 of `docs/cart-map-sources.md`), the absence of a copy at `$8000-$FFFF`, the absence of write protection and blank-is-zero (row 17) are model conventions with weak
or no sources, not hardware observations. `not_tested`: boards that mirror battery RAM into `$8000-$FFFF`, boards with RAM at `$0000-$FFFF`, the `$60-$6F` extension, RAM power-up content, reset and power-loss behaviour, any commercial cartridge
or save file.

Window. Banks `$70-$7D` and `$F0-$FF`, offsets `$0000-$7FFF`; one helper (`bus_snes_sram_index` in `c/core/bus.inc`) is asked before the ROM helper in both the read and the write path, because the ROM helper answers the same
addresses with its low-half mirror. Index = `((offset & 0x7FFF) & (sram_size - 1)) & 32767`, with `sram_size` = `1024 << header byte $7FD8` (2048 to 32768, a power of two); the same bytes appear in every bank of the window,
`$70:8000` and above stay ROM, `$7E`/`$7F` stay work RAM, the access cost is the cost of the row (no new timing constant).

Header rules under the battery profile (cartridge type `$7FD6`, RAM size byte `$7FD8`): type `$00` needs byte 0 and type `$02` needs 1 to 5; any other type (including `$01` and every coprocessor nibble) is `snes.cartridge-unsupported`; a size
byte above 5 is `snes.sram-unsupported`; the inconsistent pair is `snes.sram-type-mismatch`. Precedence: cartridge-unsupported, then size range, then mismatch. Every other header field has the same ids under both profiles.
Blank RAM is all zero (`docs/power-on.tsv`, row `cart-sram=00`: host-provided, not seed derived); every load zero-fills the whole 32768-byte array and sets size and flags, so a no-RAM load after a RAM load clears both.

File format `superfriendo-sram-v1` (`c/core/sram.inc`; experimental, no cross-version promise; all little endian):

| Offset | Size | Field |
|-------:|-----:|-------|
| 0 | 4 | magic `58 4B 51 42` |
| 4 | 1 | version `01` |
| 5 | 3 | zero |
| 8 | 4 | header length, 48 |
| 12 | 24 | profile id `s0-ntsc-lorom-sram` (18 bytes) NUL padded |
| 36 | 4 | RAM size N |
| 40 | 4 | CRC-32C of the loaded cartridge bytes |
| 44 | 4 | reserved, zero |
| 48 | N | payload |
| 48 + N | 4 | CRC-32C over all earlier bytes (bytes 0 to 47 + N) |

Total 48 + N + 4 bytes: 2100 for N = 2048 and 32820 for N = 32768. CRC-32C is reflected with polynomial `0x82F63B78`, initial value `0xFFFFFFFF`, final xor `0xFFFFFFFF`; check values: `123456789` gives `0xE3069283`, 32 zero bytes
`0x8A9136AA`, 32 bytes of `0xFF` `0x62A8AB43`. The test side uses its own implementation, not `superfriendo_core_crc32c`. CRC-32C detects accidental damage only: it is forgeable and is not identity, and the content CRC is not a binding to a cartridge.

Import gate (`superfriendo_core_snes_sram_gate`): 0 ready, 1 unsupported (machine disabled, not the battery profile, or RAM size 0), 2 not at power-on (the clock is not 0, so any advance closes it). The facade maps L0 and state 1 to UNSUPPORTED with
`sram.unsupported`, before load and state 2 to BAD_STATE (the refusal id is left untouched); the core answers `sram.unsupported` for both unusable states. Refusal order after the gate: `sram.length` (size below 52, or not 48 + N + 4, or a
NULL buffer at the core; the facade answers a NULL buffer with INVALID_ARGUMENT before the core is asked, verifier F-A8), `sram.crc` (trailer), `sram.magic`, `sram.version`, `sram.header` (header length not 48), `sram.profile` (the 24 bytes differ from the profile id padded with NUL, so a non-zero byte after the first NUL is included),
`sram.size` (the header size differs from the cartridge-derived size), `sram.content` (the content CRC differs from the loaded cartridge's), `sram.reserved` (bytes 5 to 7 or the reserved word not zero). Every field is validated against
the buffer without assigning; only then is the payload copied by loop, so a refusal leaves the whole machine envelope unchanged (`sram.import-refusals` compares the envelope with a twin copy, with the trailer recomputed by the independent helper
for every field case). Export is available at any boundary after load, is idempotent, and is UNSUPPORTED when the cartridge has no RAM.

Snapshot stance: a snapshot of a battery-profile machine is refused (`snapshot.sram-unsupported`; `superfriendo_snapshot` UNSUPPORTED before the size query, `superfriendo_restore` with the id) because the snapshot format `superfriendo-save-v1` does not carry
cartridge RAM; HiROM stays `snapshot.profile`. A battery file is restored with `superfriendo_sram_import`, never with a snapshot. `SUPERFRIENDO_S0_SNAPSHOT_BYTES`, the format and the 14 snapshot mutants are unchanged.

Evidence in this plan: ten `sram.*` core cases (the tracer and nine more), the facade status smoke inside `create-cart-profiles`, the fuzz allowlist rows `snes.sram-type-mismatch` and `snapshot.sram-unsupported` (declared unreached: the fuzz
driver creates only `s0-ntsc-lorom`), and the required mutant sweep unchanged at 91 with `--exclude-prefix cart.,sram.`. A guest and the power-cycle contract cases follow in plan 12-05; the independent re-derivation of this format is plan 12-07.

### Phase 12 SRAM guest and power cycle

Plan 12-05 (CRT-02 stays Pending until the independent check of plan 12-07). An original guest (`tools/gen-cart.c`, spec section `[sram-guest]` of `fixtures/s0/diag-cart.spec`, keys `sg_*`) exercises the battery
RAM of plan 12-04: a 32 KiB LoROM image, map byte `$20`, type `$02`, size code 5, RAM size byte 1 (2048 bytes), constant fill `0x55`, generated beside the HiROM images by `scripts/gen-cart.sh` (images `diag-sram-pass.sfc`
and `diag-sram-fail.sfc`; ledger rows `cart-sram-pass` and `cart-sram-fail`, generated-build-only, never committed). The spec edit re-pinned `cart-diag-source` and the `source_sha256` and `build_cmd_sha256` columns of the
four generated cart rows in one commit; the two HiROM image hashes are unchanged (`86dc8fce...` and `a7ce668d...`), and `tools/gen-s0.c`, `scripts/gen-s0.sh` and `fixtures/s0/diag-s0.spec` are untouched.

Guest. It reads byte 0 of `$70:0000`: 0 is a blank boot (kind 1), the tag `0xA5` a written boot (kind 2), anything else sets failure bit `0x0010` and ends. Boot 1 checks that cells 0 to 2047 are zero (bit `0x0001`) and
writes `p(i) = (i & 0xFF) xor 0xA5`. Both boots read every cell back, compare each byte with `p(i)` (bit `0x0004`; the sum alone is weak because two different arrays can share a sum), add the bytes into a 16-bit sum (bit
`0x0002` when it differs from the spec literal), compare the mirror cells (bit `0x0008`: for k in `0x000, 0x001, 0x07F, 0x123, 0x7FF`, `$70:0800+k`, `$7D:0000+k`, `$F0:0000+k` and `$FF:0000+k` must equal `$70:0000+k`) and
store the versioned report at `$7E:1F00` (version 1, failure word at offset 3, boot kind word at offset 5, sum word at offset 7, verdict word at offset 1 written last; the facade copies these 16 bytes unchanged).

| Failure bit | Meaning |
|------------:|---------|
| `0x0001` | boot 1 found a non-zero cell (blank check) |
| `0x0002` | the 16-bit sum differs from the expected literal |
| `0x0004` | a cell differs from `p(i)` |
| `0x0008` | a mirror cell differs from its cell |
| `0x0010` | the discriminator byte is neither 0 nor `0xA5` |

Hand derivation: `p` over one 256-cell block is a permutation of 0..255, whose sum is 255 * 256 / 2 = 32640; eight blocks (2048 cells) sum to 261120 = `0x3FC00`, so the low 16 bits are `0xFC00` (the pass literal).
The fail twin carries `0xFC01` and reports `0xdead` with bit `0x0002` only. `p(0) = 0xA5` is non-zero (a written cell 0 differs from blank), `p(1) = 0xA4`, `p(255) = 0x5A`, `p(100) = 0xC1`; the mirror cells hold
`0xA5, 0xA4, 0xDA, 0x86, 0x5A` (none zero, none the ROM fill). The generator audit refuses `cart.alias` when `p(0)` equals the blank value or the fill byte or differs from the written tag, when a mirror cell equals
blank or fill, and `cart.expect` when the summed pattern differs from the pass literal; `scripts/gen-cart.sh --selftest` proves three of these with sabotaged specs (xor `0x00`, a wrong sum literal, an equal twin sum).

Core cases (prefix `sram.guest-`, excluded from the required mutant sweep by `--exclude-prefix cart.,sram.`): `sram.guest-power-cycle` (boot 1 passes with kind 1 and sum `0xFC00`, exports 2100 bytes whose payload equals the
literal pattern and whose trailer equals the independent CRC-32C; a NEW machine with the file imported before its first advance reports kind 2 and passes), `sram.guest-fail` (twin: `0xdead`, bits `0x0002`, kind 1; the images
differ at exactly `0x025F`, `0x7FDC` and `0x7FDE`, each a literal, every other byte compared by a loop) and `sram.guest-controls`.

Controls and what each proves: (a) boot 2 on a new machine without the file reports kind 1: a power cycle without a file loses the data; (b) a file with payload byte 100 changed from `0xC1` to `0xC0` and the trailer
recomputed independently is ACCEPTED by the import and the guest then reports `0xdead` with bits `0x0006` (sum `0xFBFF` and a pattern mismatch), kind 2: the importer checks the container, the guest judges the content; (c) a
reload of the SAME machine with a new seed and no import has an all-zero array before the run and reads blank (kind 1): the zero-fill is real; (d) the comparison rejects the impossible expectation `0xFC01` against the pass
image. `sram.guest-fail` is the twin control.

Facade cases through `checks/s0-replay.sh` (the required row `s0-replay`, no new row; `superfriendo-contract s0-case NAME`, installed from a relocated prefix; zero `ASSERT-OK` lines, so only the case and control lists changed):
`sram-power-cycle`, `sram-reload-same-machine`, `sram-no-import`, `sram-flipped-byte`, `sram-fail-twin`, `sram-wrong-size-files`, `sram-facade-status` and `sram-snapshot-refused`, plus the expected-failure controls
`sram-power-cycle-wrong-expectation-control` and `sram-wrong-size-files-wrong-id-control` (both end `EXPECTED-FAIL: s0.assertions`). The contract side has its own bitwise CRC-32C, self-checked against `123456789` giving
`0xE3069283`, and its own pattern function. `sram-wrong-size-files` refuses lengths 0 (non-NULL pointer), 51, 52, 2099 and 2101 and a 4148-byte file as `sram.length`, headers claiming 4096 and 3000 bytes with a consistent
length and recomputed trailer as `sram.size`, one-byte flips in header, payload and trailer as `sram.crc`, and a NULL buffer as INVALID_ARGUMENT, and after every refusal the export is byte-identical to the one taken before.
`sram-facade-status` is the status table: L0 UNSUPPORTED with `sram.unsupported`; the battery profile before load BAD_STATE for both calls; a loaded cartridge without RAM under the battery profile UNSUPPORTED; a loaded machine
under `s0-ntsc-lorom` UNSUPPORTED; for the RAM cartridge NULL `needed` and a NULL buffer with capacity 5 INVALID_ARGUMENT, the size query OK with 2100, capacity 2099 BUFFER_TOO_SMALL with only `needed` written, the exact
buffer OK, two equal exports, import of the own export OK at clock 0 and BAD_STATE after one advance with the refusal id untouched. `sram-snapshot-refused`: `superfriendo_snapshot` UNSUPPORTED with `needed` untouched (size
query and full buffer, buffer untouched) and `superfriendo_restore` of a 528476-byte snapshot taken from a loaded `s0-ntsc-lorom` machine UNSUPPORTED with `snapshot.sram-unsupported`, the export unchanged.

The existing `refusal-sram` and `refusal-unsupported-chip` cases (`dd`-built images under `s0-ntsc-lorom`) pass unchanged.

Limits (`not_tested`): SRAM bytes are outside `write_state`, so the state digests, the replay digests and snapshots do not carry the cartridge RAM array; the trace shows the value of each RAM cell the guest reads or writes (verifier F-A3) but not the cells it never touches; the exported file and the guest report show the whole array. The window
placement, the mirrors, blank-is-zero and the absence of write protection are model conventions (rows 14 to 17 of `docs/cart-map-sources.md`: weakly sourced, community-sourced, not tested against hardware); the guest
shows that the model is self-consistent with that convention and that a program can save and find its data through the exported file, not that any real cartridge or save file behaves this way. Reset, power-loss timing
and RAM power-up content are not modelled. No runner flag `--sram-in` or `--sram-out` exists and `s0-ntsc-lorom-sram` stays a core and facade profile (not G4-confirmed, no profile record).

### Phase 12 mutant tables

Plan 12-06 (CRT-01, CRT-02). `DEV2-M8` (`docs/decisions/phase2-deviations.md`) is the ruling: the required table `checks/mutants.tsv` is byte-identical to the commit before Phase 12 (91 mutants plus `none`, `EXPECT_MUTANTS` 91);
the new mutants live in `checks/mutants-hirom.tsv` and `checks/mutants-sram.tsv`, eight rows each plus a `none` control row (`core=-;mini=-;sample=-`), counted separately from the 91. Each row changes a value or a guard on
one uniquely named line (each `old` text occurs exactly once; the preflight checks it), never deletes a loop, never creates an out-of-bounds index (every SRAM index is also masked by the 32768-byte array size) and skips equivalent
mutants. Both tables sweep every case of the core test binary (no `--exclude-prefix`), so shared-code mutants are also killed by older cases and the declared sets say so. Every declared set was derived by hand from the committed case
bodies and committed before the first sweep that includes the row (commits `364b39b` for the two tracer rows and `ab9df10` for the other fourteen, derivation in the commit messages and in the table header comments); no
declared set was corrected after a sweep (observed equals declared for all sixteen rows on the first run). A kill proves only that the cases detect that single-line substitution: it is not coverage and not a hardware claim, the
rows are scheduled and not required, and no claim cites either row (E2).

HiROM table (`core-mutants-hirom`, `--expect 8 --id hirom-bank-shift`):

| Row | Mutation | Killed by (exactly) | Cannot be killed by |
|-----|----------|---------------------|---------------------|
| `hirom-bank-shift` | bank shift 16 to 15 | `cart.hirom-tracer`, `-peek-table`, `-peek-128k`, `cart.lorom-map-unchanged` (row 5), `cart.power-on-cart-fields`, `cart.hirom-guest-pass`, `-guest-fail` | validate-only and file-only cases, `sram.*` |
| `hirom-bank-mask` | bank mask `0x3F` to `0x1F` | `cart.hirom-peek-table` only | every 64 KiB and 128 KiB image (the guest masks bank bit 5 away): the deliberate demonstration that the 4 MiB table is needed |
| `hirom-selector` | mapping tag test `== 1` to `== 2` (HiROM reads use the LoROM formula) | same seven cases as the bank shift (the guests also lose the reset vector at `$00:FFFC`) | validate-only cases |
| `hirom-header-offset` | header offset `0xFFC0` to `0x7FC0` | thirteen cases: ten `cart.*` (all but `lorom-validate-pin`, `lorom-map-unchanged`, `admit-descriptor`; includes `region-class`) and `sram.validate-pairs`, `sram.import-gate`, `sram.snapshot-predicate` | LoROM validator and mapping-0 cases |
| `hirom-31-accept` | validator mode test drops `$31` | `cart.hirom-validate-accept` | all others (no other case builds `$31` under HiROM) |
| `exhirom-accept` | refusal of `$25` removed | `cart.hirom-validate-accept` | all others |
| `ambiguity-drop` | ambiguity guard never true | `cart.hirom-validate-accept` | all others |
| `profile-mismatch-drop` | LoROM-looking-header branch never true | `cart.hirom-validate-accept`, `cart.power-on-cart-fields` | all others |

SRAM table (`core-mutants-sram`, `--expect 8 --id sram-bank-bound`):

| Row | Mutation | Killed by (exactly) | Cannot be killed by |
|-----|----------|---------------------|---------------------|
| `sram-bank-bound` | upper bank bound `0x7D` to `0x7E` ($7E joins the window) | `sram.window-map` and the three guests (the guest report at `$7E:1F00` lands inside its own SRAM cells) | `sram.window-tracer` (no `$7E` access), `sram.zero-fill-reload` |
| `sram-index-mask` | `& (sram_size - 1)` to `& 0x7FFF` (no mirror on a 2 KiB cartridge) | `sram.window-tracer`, `sram.window-map` and the three guests | 32 KiB cases (masks agree), `sram.import-gate` (index 0 only) |
| `sram-write-dropped` | SRAM store in `snes_write` stores 0 | `sram.window-tracer`, `-window-map`, `-zero-fill-reload`, `-import-gate` and the three guests | cases that set `cart.sram` directly (`export-import-identity`, `import-refusals`) |
| `sram-f0-alias` | alias lower bound `0xF0` to `0xF1` | `sram.window-tracer`, `-window-map` and the three guests | cases that touch banks $70-$7D only |
| `sram-size-shift` | `1024u <<` to `2048u <<` | ten cases: `window-tracer`, `validate-pairs`, `window-map`, `zero-fill-reload`, `export-import-identity`, `import-refusals`, `import-gate`, three guests | `no-sram-regression` (size byte 0), `snapshot-predicate` (depends on `sram_allowed` only) |
| `sram-type-mismatch` | type/size consistency guard never true | `sram.validate-pairs` only | all others build consistent pairs |
| `sram-import-size` | import length test `!=` to `<` | `sram.import-refusals` only (the 2101-byte row now fails the CRC test instead) | all others import only 2100-byte files |
| `sram-zero-fill` | zero-fill bound to `0x4000` | `sram.zero-fill-reload` and `cart.power-on-cart-fields` (it sweeps every case, 12-01 finding) | `sram.guest-controls` (only indices below 2048 are dirty), cases on calloc or fresh memory |

Equivalent and rejected mutants: `bank & 0x3F` to `bank & 0x7F` is equivalent for ROM up to 4 MiB (bank bit 6 shifts to index bit 22 and is masked away) and is not a row; the `0x1F` mask is killable only by the 4 MiB peek table. The plan
listed the predicate `snes_header_looks_hirom` for the `$31` row; that predicate only feeds the ambiguity test and no case has a `$31` decoy, so a mutant there would survive. The row was moved to the validator line that decides `$31` acceptance.
Source status: the HiROM bank and offset formula follow `docs/cart-map-sources.md` rows 8 to 13; the SRAM window placement, mirror, mask and bank range lines are model convention (weakly sourced, standing ruling), and their mutants are declared
all the same.

Standalone sweeps (local, clean tree, candidate `ab9df10`, `CHECK_OUT` under `build/mut12-full-*`, one after the other, `mode=idle`; load1 2.90 at the start of the HiROM sweep and 3.63 at the start of the SRAM sweep): HiROM 7 s wall
(8 mutants, about 240 cases each, 1 s granularity) and SRAM 7 s wall, both ending `core-mutants: 8 mutant(s) each detected by exactly its declared cases`. The tracer sweeps of one row each (candidate `364b39b`, load1 3.42) took 6 s each.
Controls: `--control` on each table reports `MUTANT none survived` with `FAIL-REASON: mutants.survived` (exit 1) and the forwarded preflight control rejects the corrupted row (`mutant-table preflight rejected a missing source
replacement before builds`). The `ambiguity-drop` mutant also makes `cart.hirom-validate-accept` dereference the NULL answer of the decoy check (`strcmp` of a NULL id), so that case ends in a segmentation fault instead of a message: still
a detection, recorded as a hygiene note for a later case edit (no case was changed in this plan).

Why scheduled: a mutant costs one process per case, and the two tables hold 16 rows over about 240 cases. With the recorded marginal of at least 1.17 s per row (12-ADVERSARIAL B4) the sweeps cost at least 19 s of required-lane wall time
and the measured standalone cost is 14 s, against a remaining required-lane reserve of about 1.0 s of the plan arithmetic (about 2.3 s of the +6.0 s target after plan 12-05): they cannot be required. The two scheduled rows are
`core-mutants-hirom` and `core-mutants-sram` (timeout 30 s, about four times the measured 7 s, controls with id `mutants.survived`); neither is cited by any claim. No required row, command, case, fixture or check script changed in this
plan, so no lane window was run (the required lane work is unchanged; the running total of attributed additions stays at about 3.7 s) and the whole scheduled lane was not run: only the two standalone sweeps and their controls.

Size table (`core-mutants-size`, `--expect 2 --id size-map-naive`):

| Row | Mutation | Killed by (exactly) | Cannot be killed by |
|-----|----------|---------------------|---------------------|
| `size-map-naive` | mapped span `snes_next_pow2(byte_count)` to `byte_count` | `cart.size-map`, `cart.size-mirror`, `cart.size-copier` | `cart.size-shape` and `cart.size-shape-fixture` (validate-only or a refused power-on), every power-of-two or HiROM image, the 49-row pin's power-of-two rows, `sram.*` |
| `size-bus-guard` | bus shape guard back to the power-of-two-only test | `cart.size-map`, `cart.size-mirror`, `cart.size-copier` | the same validate-only cases and every power-of-two image (the two guards agree there) |

The two rows are Phase 55's pre-fix-bus and restored-guard controls (SIZE-02): a validator-only or bus-only change must
fail the fixture for its own reason. Each row's `old` text occurs exactly once, and each declared `core=` set was derived by
hand from the committed case bodies and committed before the first sweep. The six Phase 55 core cases are `cart.size-map`,
`cart.size-shape`, `cart.size-mirror`, `cart.size-copier`, `cart.size-shape-fixture` and `cart.size-snapshot`; the snapshot
case round-trips the 3 MiB + 512 image (528476 bytes), asserts the restored descriptor is zeroed and the stripped view and
size pins are unchanged. The row is scheduled, not required, and no claim cites it.

### Phase 12 final lane, cumulative accounting and budget verdict

Plan 12-07 (CRT-01, CRT-02 stay Pending until the phase closes). Candidate X is `0b59018` (the commit that adds the `12-07  150  240` row of `checks/lane-budget.tsv`; it holds both claims, `cart-hirom-001` and
`cart-sram-001`, committed in `5f173c9`). The tree was clean at the start of each run (`git status --porcelain` empty), `build/check` was moved aside to `build/check.pre-12-07-runN` (never deleted), and each run was
started by a script that waits for the 1-minute load average to be at most 6 and for a pause of at least 150 s after the previous run ended, so no run inherited the tail of the one before. Each run is
`scripts/lane-budget.sh --plan 12-07` (one at a time, never concurrently; the machine was in use by the owner throughout, so the load is never near zero).

| Run | Candidate | Result | Real s | Runner mode | Load1 at start | Load1 at end (own load plus owner) | Slowest rows (s) |
|-----|-----------|--------|-------:|-------------|---------------:|-----------------------------------:|------------------|
| 1 | 0b59018 | `CHECK RESULT: PASS (52/52 required, 52 controls, lane=required)` | 126.76 | idle | 3.53 | 10.33 | core-mutants 72, check-rights 30, core-tests 25, trace-determinism 19, checker-selftest 13 |
| 2 | 0b59018 | PASS 52/52, 52 controls | 128.15 | idle | 3.70 | 9.15 | core-mutants 72, check-rights 30, core-tests 25, trace-determinism 19, checker-selftest 13 |
| 3 | 0b59018 | PASS 52/52, 52 controls | 126.36 | idle | 3.06 | 9.89 | core-mutants 71, check-rights 30, core-tests 25, trace-determinism 19, checker-selftest 13 |

No run was discarded. The three `BUDGET` lines end `mode=idle ceiling=150 verdict=ok`. Every run reports both new claims as claim-checked in the same run (`claim-summary.txt`: `claim cart-hirom-001 rung=L0/diagnostic
profile=diagnostic-only worktree=clean` and the same for `cart-sram-001`; `claim-check` PASS), and no run reports a mutant, fuzz or scheduled row as evidence of either claim.

Median real seconds: **126.76 s**. B12m is 132.26 s, so the median minus B12m is **-5.50 s** against the phase target of +6.0 s (B12m + 6.0 = 138.26 s): the target is met with 11.5 s to spare, and every run is below the 150 s idle
ceiling (margin 21.85 s for the slowest, 128.15 s). Reading the number honestly: the lane has a spread of 36 s for one candidate (Phase 12 baseline), so a median below the baseline does not show that the additions were free; the
attributed costs below (about 3.7 s of added work) are the better estimate of what the phase added, and the median shows that the total stays inside the target on a quiet machine. Loaded behaviour was not measured (the loaded
ceiling of 240 s is unchanged and every run here started at load below 6).

Row seconds of the three runs (`timing.txt`; medians against the B12m medians in brackets): core-tests 25, 25, 25 -> 25 (26); core-mutants 72, 72, 71 -> 72 (76); s0-replay 11, 11, 11 -> 11 (10); check-ledger 7, 7, 7 -> 7 (7);
s0-source 4, 4, 4 -> 4 (5); consumer-ctest 6, 7, 7 -> 7 (8). Critical path as in plans 12-03 to 12-05: core-tests (26 to 51 s) then core-mutants (51 to 123 s) then identity-validate and claim-check; `s0-replay` (55 to 66 s) and
`check-ledger` (0 to 7 s) are off it. The only rows that moved against the baseline in the direction of cost are s0-replay (+1 s) and, below the 1 s granularity, check-ledger; the faster rows (core-mutants -4 s) are noise of the
same size as the 36 s spread and are not an improvement from this phase.

Cumulative accounting (attributed additions are standalone process times read in each plan, with process start included; the real-second deltas of the single-run windows were inside the spread and measured nothing):

| Plan | Change to the required lane | Attributed addition (s) | Running total (s) | Plan cap (s) | Window real s (load1) |
|------|-----------------------------|------------------------:|------------------:|-------------:|-----------------------|
| 12-01 | harness arguments only (`excluded=0`), baseline | 0.0 | 0.0 | 0.0 | idle median B12m 132.26 |
| 12-02 | eight `cart.*` core cases, `create-cart-profiles` and control | 0.6 | 0.6 | 1.0 | 129.90 (5.74) |
| 12-03 | three core cases, four contract cases, two ledger rows | 0.7 | 1.3 | 0.5 (read as process time 0.7, inside it as measured in the lane) | 132.36 (3.54) |
| 12-04 | ten `sram.*` cases, facade status smoke | 0.7 | 2.0 | 1.0 | 128.63 (4.38) |
| 12-05 | three guest cases, eight contract cases and two controls, two ledger rows | 1.7 | 3.7 | 2.0 | 130.81 (2.83) |
| 12-06 | none (two scheduled rows, tables only) | 0.0 | 3.7 | 0.0 | not run |
| 12-07 | none (two claims, a lane-budget row, a scheduled-script fix) | 0.0 | 3.7 | 0.0 | three idle runs above, median 126.76 |

Running total 3.7 s against the plan figure of 5.0 s of caps and the target of 6.0 s; the median measurement above (-5.50 s against B12m) agrees that nothing exceeded the target. Verdict against both ceilings: idle ceiling 150 s
met by all three runs; loaded ceiling 240 s unchanged and not exercised. No ceiling, timeout or required row was edited in this plan; the miss rule (re-measure once, read the rows, cheapen, move named cases to scheduled and weaken
the claim wording) was not triggered.

Standalone runs on the final tree (local, one after another, logs under `build/standalone12-07/`, never the whole scheduled lane; the first sweep started at load 7.8, so these seconds are loaded and recorded as such):
required sweep `core-mutants.sh --exclude-prefix cart.,sram.` 61 s, `core-mutants: 91 mutant(s) each detected by exactly its declared cases excluded=24` (24 equals `grep -c '^cart\.\|^sram\.' checks/core-tests.expected`: 11 `cart.`
plus 13 `sram.`); `fuzz-parsers.sh` 18 s (`FUZZ-OK rec`, `header`, `facade` at seed 20261202, 300000, 60000 and 8000 inputs); `fuzz-parsers.sh --target snapshot` 23 s (`FUZZ-OK snap`, 2000 inputs);
`fuzz-parsers.sh --control --target snapshot` 33 s (exit 1, last line `FAIL-REASON: fuzz.planted-oob`, the reach gate fired and the clean run passed). The declared-unreached reasons are live: the REACH lines of the runs read
`snes.mapping-profile-mismatch 0` and `snes.sram-type-mismatch 0` for the header and facade targets and `snapshot.sram-unsupported 0` for the snapshot target, and the reach gate fails a declared id that is reached.
Core-tests: 249 cases read from the binary list (`list.out` and `executed.names` both 249 lines; 225 at the Phase 11 close plus 24).

Defect found by the final fuzz runs (Rule 1, fixed in commit `b49c094`): `fuzz-parsers.sh --control` (default target) exited 2 after 3 s with `ENV: plant text found 2 times in c/core/sys.c` because the HiROM validator of plan 12-02 repeats
the minimum-size guard line that the header plant edits, and `plant` requires exactly one occurrence. The preflight did not catch it (it checks the allowlist and offsets, not the plant texts), and the row is scheduled, so no required run
was affected. `plant_after` now anchors the first plant on the definition of `snes_validate_lorom` (the validator the fuzz driver reaches); the control then ends `FAIL-REASON: fuzz.planted-oob` (21 s, exit 1, both header and recording
plants abort under AddressSanitizer). `git diff --name-only 0b59018..b49c094` lists `checks/fuzz-parsers.sh` only, which no required row runs; the lane windows above therefore stand for the final tree's required behaviour. A preflight
check of the plant texts would catch the next drift earlier and is not added here.

The two Phase 12 sweeps (`core-mutants.sh --table checks/mutants-hirom.tsv --expect 8 --id hirom-bank-shift` and the SRAM table with `--id sram-bank-bound`) were not rerun: `git diff --name-only 912ff01..HEAD -- c tests/core
checks/core-mutants.sh checks/mutants-hirom.tsv checks/mutants-sram.tsv` lists nothing, so nothing they read changed after plan 12-06 (their 7 s runs of that plan stand). The two Phase 12 sweeps and all fuzz rows are scheduled and cited by no claim.

### Phase 12 plan 12-08: verifier triage, final tree window

Changed files since the 12-07 final candidate `915bcee` (`git diff --name-only 915bcee..HEAD`, planning text excluded): `tests/core/cart_cases.h`, `claims/cart-sram-001.claim`, `docs/claims-report.md`, `docs/checks.md`, `docs/decisions/phase12-pal-source-gate-2026-12-02.md`
and (before the run) `checks/lane-budget.tsv`. A test file and a claim changed, so the lane was re-run once on the clean tree: candidate `ff96ed9` (the commit that adds the `12-08  150  240` row; ceilings unchanged), tree clean, a polluted `build/check`
moved to `build/check.pre-12-08-run1` (not deleted), started by a script that waited for the 1-minute load to be at most 6.

| Run | Candidate | Result | Real s | Runner mode | Load1 at start | Rows (start, seconds) |
|-----|-----------|--------|-------:|-------------|---------------:|-----------------------|
| 1 | ff96ed9 | `CHECK RESULT: PASS (52/52 required, 52 controls, lane=required)` | 132.97 | idle | 5.54 | core-tests 28 + 27, core-mutants 55 + 74, s0-replay 60 + 12, check-ledger 1 + 8 |

`BUDGET plan=12-08 real=132.97 load1=5.54 ncpu=18 mode=idle ceiling=150 verdict=ok`. Against B12m (132.26 s) the single run is +0.71 s, inside the +6.0 s target (limit 138.26 s) with 5.29 s to spare, and 17.03 s under the 150 s idle ceiling.
This is ONE run, not a median: the 12-07 median of three on the previous candidate was 126.76 s, and the 36 s spread of one candidate (Phase 12 baseline) is larger than the difference, so the run is read as "inside the target", not as
a measurement of what the new rows cost. Row view against the 12-07 medians: core-tests 27 s (25, B12m 26), core-mutants 74 s (72, B12m 76), s0-replay 12 s (11), check-ledger 8 s (7); the cases added in this plan are
three WRAM peeks, two ROM peeks and one SRAM refusal row, which cost milliseconds, so the +1 to +2 s on core-tests is read as run-to-run noise. If the whole 2 s were charged to this plan it would be 3.7 + 2.0 = 5.7 s, still
inside the 6.0 s target. The plan cap of 0 s is therefore not breached by an attributable measurement; it is not proven by the window either (noted, not rounded). Loaded behaviour was not measured; no ceiling, timeout or required row
was edited. The miss rule was not triggered.

Test-side effect of the verifier fixes (core-tests alone, load 2.8 to 4.3, run once on `0605b38`): 249 cases match `checks/core-tests.expected` (no case added or renamed; rows were added inside `cart.hirom-peek-table` and
`sram.import-refusals`). The required sweep `core-mutants.sh --exclude-prefix cart.,sram.` still reports `core-mutants: 91 mutant(s) each detected by exactly its declared cases excluded=24`, and both Phase 12 tables still report
`8 mutant(s) each detected by exactly its declared cases` (the new rows did not move any declared set).

Verifier response additions to the docs: the `sram.length` sentence now says the facade answers a NULL buffer with INVALID_ARGUMENT before the core is asked (F-A8); the cartridge RAM limit says the trace shows the value of each RAM cell the
guest reads or writes (F-A3). F-A9, noted for readers: `core-tests` and `s0-replay` use the images that `check-ledger` pins in `build/check/work`, so an edit of a fixture spec changes nothing in those two rows until `check-ledger` runs
and the images are regenerated; the ledger row is what ties spec to image (by design, not changed).

### Phase 11 WASM window result (2026-12-03) and idle lane readings on 37678e6

The window approved by the owner ("follow ur recs", `docs/decisions/phase11-wasm-window-2026-12-03.md`) ran ONCE on `37678e6` (tree sha256 `88561b30...5a8d`): `checks/wasm-replay.sh --snapshot-selftest --expect-tree <tree>`,
19.79 s wall, exit 0, PASS; WASI snapshots and tail equal the native ones for ONE recording; four control kinds rejected, the flipped snapshot byte refused `resume.snapshot-sha256`. Digest and hashes:
`docs/evidence/phase11-wasm-window-digest.md`. Determinism control only; no full-lane, throughput, hosted CI, browser or hardware-accuracy claim; fuel use was not recorded. The window is consumed.

Required-lane readings on `37678e6` (docs-only commits since the last code change; the lane was not re-run for this record). All three are reported, none enforced:

| Run (2026-12-03) | Result | Real s | Load1 at start | Notes |
|------------------|--------|-------:|---------------:|-------|
| 1 | not recorded here (rows stalled) | 2600 | heavy | a Virtualization.framework VM and heavy load were present; cheap unrelated rows stalled equally; environmental, not a defect reading |
| 2 | not recorded here (rows stalled) | 1073 | heavy | same environment |
| 3 | PASS 52/52 required, 52 controls | 155.03 | 4.7 | Spotlight indexing active (about 55% CPU), so not a quiet machine; core-mutants 81 s, check-rights 39 s |

Against the 150 s idle target the third reading misses by about 5 s (the ceiling is unchanged and the row is a report, not a gate). The earlier idle Phase 12 reading on `ff96ed9` was 132.97 s at load 5.54, so run 3
is about 22 s slower with similar load; the rows that grew are the two named above and the cause was not isolated (one reading, background indexing). No ceiling, timeout or required row was edited.

## D7 stream export helper

`superfriendo-stream-export` (`consumer/stream_export.c`) is a dependency-free build-tree consumer tool and is not installed. It reads the exact 21-column `streams.tsv` header, checks contiguous frame/sample indices and byte offsets, supported raw formats, descriptor-derived sizes and exact raw-file lengths before creating an output. `ppm RUN_DIR FRAME_INDEX OUTPUT.ppm` converts one little-endian 15-bit frame to P6 RGB; `wav RUN_DIR OUTPUT.wav` wraps signed S16LE stereo samples as PCM RIFF/WAVE. Row `stream-export` is required, L0, weight 1 after `build-relocate`; its synthetic test covers a selected frame, primary colors, PCM passthrough, the WAV header and a wrong-header refusal control. The tool does not display images or play audio. Its only recorded sample run is rendered L0 diagnostic output and proves no hardware, accuracy, playability or compatibility behavior.

## Phase 23 boot-envelope rows

The original boot-envelope guest (`fixtures/boot/`, plans 23-01 to 23-03) is registered as four rows: one scheduled and three owner-local.
None is in the required lane, so the install-free required lane count and `checks/core-tests.expected` are unchanged. Each row has a
control that ends with its own reason and exit 1.

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| `boot-expected` | scheduled | L0 | 60 | `boot.expected-stale` | the committed model-derived boot expectations (`fixtures/boot/expected-boot.expect`, `expected-boot-pixels.expect`) or the recording's header binding stop equalling what the authored guest spec and `tools/boot-model.c` derive; no cc65 is needed, and the control mutates one expectation and requires `boot.expected-stale` |
| `boot-build` | owner-local | L0 | 300 | `boot.control-detected` | the guest stops building reproducibly with the pinned cc65 (`boot.nonrepro`), to the pinned ROM hash (`boot.rom-hash`), with a valid LoROM header (`boot.header`), or with an identity record naming the pinned binaries and the recording's ROM (`boot.identity`, `cc65.binary-mismatch`); five controls (ROM pin, header checksum byte, expectation, foreign assembler, edited identity record) |
| `boot-cases` | owner-local | L0 | 300 | `boot.cases-control-detected` | the owner-local `boot.handshake`, `boot.handshake-control`, `boot.upload-control`, `boot.frame`, `boot.frame-control` and `boot.wrong-register` cases stop running, are skipped or renamed, or a case does not fail when its intended ROM is swapped for another; the names are listed in `checks/boot-cases.expected` and are deliberately absent from `checks/core-tests.expected` |
| `boot-replay` | owner-local | L4 | 300 | `boot.replay-control-detected` | the guest stops replaying through the integrated core with its model-derived report fields and hand-derived pixels on the model-derived last static frame, or the oracle stops failing on a wrong pixel, a missing semantic assertion, a bad `guest.wram` field or a changed ROM; four controls (`boot.pixel-wrong`, `boot.verdict-guard`, `boot.expect-refused`, `boot.content`) |

Pinned cc65. The three owner-local rows build generated ROMs, so they need the git-ignored pinned prefix from
`/bin/bash scripts/cc65-toolchain.sh --install` (the only networked step, never run by a check). When the prefix is absent each row exits 2
with that install command: it never passes and never skips quietly. A Homebrew or `PATH` `ca65` is never used. The scheduled
`boot-expected` row needs no cc65 and runs offline.

Shared consumer build. `boot-replay` uses `consumer_ensure` (`scripts/lib/consumer-stamp.sh`), the same `consumer-build` tree as
`scenario-replay` and `prism-replay`. The rebuild is build-relocate's `rm -rf` of `consumer-build`, so `checks/dag.tsv` orders
`boot-replay` after `prism-replay` and the rows never overlap under `--workers N` above 1.

Evidence boundary. All four rows are L0/L4 diagnostic and model-level evidence. No row claims commercial compatibility, hardware
accuracy, audio fidelity, or that a game boots; the `boot-replay` digests are a repeatability observation only. The L4 claim record is
`claims/owner-local/boot-envelope-001.claim`, citable only on its recorded owner-local run, and its SPC700 line carries the exact IPL
fidelity `not_tested` line required by `checks/audio-claim-ipl.sh`.

## Phase 24 exact-module delivery row

The exact Libretro module built from the current source and linked against the relocated package delivers the Phase 23
boot-envelope guest as five separately asserted observations (plan 24-05). It is registered as one owner-local row. It is not
in the required lane, so the install-free required lane stays at 53 rows and neither `checks/core-tests.expected` nor
`checks/lane-budget.tsv` changes.

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| `libretro-boot` | owner-local | L4 | 300 | `libretro.boot-control-detected` | the exact optional module stops delivering the boot-envelope guest's report, progress, frame, input and audio as separate signals, stops delivering the 121-frame `boot-live` guest's report, motion, colour and non-silent audio or its static/muted `boot-live-control` through the exact module, a refused load changes a live session, a signal control stops failing for its intended reason, the frame-at/audio-export capture cases, the fault-line/fault-absence assertions or the all-unset behavioural identity (no capture file, log line or allocation, unchanged delivery) stop proving their contract, or the save-state case stops proving ROM-only LoROM round-trip parity (size 528476, the superfriendo-save-v1 header, four following frames' video and audio digests), the battery-profile refusal, the wrong-length/corrupt-CRC/different-content refusals or the five save-state controls, the non-silent tone save-state case stops proving nonzero reference audio, the full post-restore serialized-byte identity, post-reset ring zero and three-frame parity with a fresh load or its `state`/`audio`/`reload` controls stop failing for their intended reason, or a `live-colour`/`live-motion`/`live-tone` mutation or the `boot-live-control-control` case stops failing for its intended reason; the tested module's SHA-256 or byte size changes during the case |

Five separate signals. `libretro.boot-guest` asserts the run=7 `superfriendo:guest` report; `libretro.boot-status` asserts the
`superfriendo:progress` ticks/delta/reported/frames/events line for each run; `libretro.boot-video` asserts the frame-6 XRGB frame
against the direct core plus eleven hand-derived named pixels; `libretro.boot-input` asserts the seven input polls and the
`superfriendo:input ... mask=0x0a52` lines; `libretro.boot-audio` asserts the seven audio batches, the per-run accepted sample counts
and a zero (`nonzero=0`) stream. `libretro.boot-refused-load` starts a live session, attempts NULL, zero-size and valid-size
second loads (refused as `content-size` twice, then `session-already-loaded`) and requires the five observations to stay
byte-identical to a fresh unchallenged session over the same nine-run window. Each signal has its own changed-expectation
control under `--control`; each must fail for its own signal reason (`libretro.boot-<signal>`, printed as a `CONTROL:`
line so the control log's only `FAIL-REASON` line is the token), and the run ends with
`FAIL-REASON: libretro.boot-control-detected` and exit 1.

Live guest (W-1). `libretro.boot-live` runs the extended `boot-live` guest for 121 frames through the exact
module and asserts the direct-core report/progress/input/audio-count signals, the whole last frame, the
per-run `superfriendo:audio` ring bookkeeping with the direct-core `nonzero=` counts, the hand-derived colour
step at `video.f16`/`f17`, the motion at `video.f119`/`f120` and the unchanged BG3/backdrop pixels, and at least
60,000 non-silent audio frames. `libretro.boot-live-control` runs the static/muted `boot-live-control` ROM for
the same 121 frames and requires the same direct-core signals and whole frame, silence (`nonzero=0`) and no
colour step or motion (the static OBJ pixel at `(8,72)` is equal at `f16`/`f17` and `f119`/`f120`). Under
`--control`, `live-colour`, `live-motion` and `live-tone` each flip exactly one live expectation (they must fail
as `libretro.boot-live-<name>`), and `boot-live-control-control` runs the control ROM with one equality inverted
(exit 1 as `libretro.boot-live-control`), so neither live case is vacuous. This closes the v1.7 audit W-1: the
extended guest is proven through the exact module, not only through the owner-observed run or the installed consumer.

Save-state parity. `libretro.boot-save-state` loads the same base boot ROM, runs three frames, requires
`retro_serialize_size` = 528476, serializes the experimental `superfriendo-save-v1` snapshot (magic `XKQS`, version 1,
header length 64, profile `s0-ntsc-lorom`, the loaded content size and payload length 528408), refuses a short and
a long buffer, a trailer-CRC-corrupted snapshot and a snapshot restored into a different-content session
(`snapshot.content`), accepts a `needed + 16` buffer and leaves its 16 tail bytes untouched, and refuses the
battery profile (2048-byte raw SAVE_RAM selected; size 0 and every call false). It then records four
post-snapshot runs' XRGB-frame and accepted-audio digests, restores the snapshot, runs the same four frames and
requires exact per-run digests, and requires the pre-load and post-unload calls to report unavailable. A
fault-module session proves the size/serialize/unserialize cycle adds no allocation attempt. The five
`size|roundtrip|battery|refusal|no-session` controls each flip exactly one expected value; each must fail for
`libretro.boot-save-state-<mode>`, and a control that breaks setup exits 2, so it is never counted as detected.

Non-silent tone save state. `libretro.boot-save-state-tone` loads the generated original non-silent APU guest
(`fixtures/s0/diag-s0-tone.spec`, ensured from its own ledger-bound family) and requires its first three frames to
deliver nonzero reference audio (a nonzero-sample counter in the save-state audio callback), saving those three frames'
XRGB and audio digests as the fresh-load reference. It then serializes the snapshot, records four continuation frames,
restores, and immediately re-serializes into a dedicated 528476-byte buffer that must equal the snapshot byte for byte
(the full post-restore serialized APU/state backstop), and the same four frames must reproduce their digests exactly.
It calls `retro_reset` and requires the serialized `audio_ring` section (payload offset 495640, 32768 bytes) to be all
zero, then runs three frames whose video and audio digests must equal the fresh load's first three exactly (no absolute
post-reload silence is asserted). The `state|audio|reload` controls each flip exactly one expected value (one
re-serialized byte, the nonzero-reference expectation, the post-reset frame identity) and must fail as
`libretro.boot-save-state-tone-<mode>`; a control that breaks setup exits 2.

Pinned cc65. The row builds a generated boot ROM, so it needs the git-ignored pinned prefix from
`/bin/bash scripts/cc65-toolchain.sh --install` (the only networked step, never run by a check). When the prefix is absent the
row exits 2 with that install command: it never passes and never skips quietly, and a Homebrew or `PATH` `ca65` is never used.

Out-of-repo scratch. The row prepares the relocated package, exact module, fault module and mock with
`checks/libretro-link.sh --prepare` under an invocation-owned `mktemp` directory outside the repository. The guard is
enforced at both ends: `checks/libretro-boot.sh` refuses a scratch directory under the repository root, and
`checks/libretro-link.sh --prepare` refuses a prepared directory under the source tree, each with exit 2. A resolved
package path under the source tree is also refused (`libretro.link-source-tree-import`). The prepared ROM stays in the
same invocation-owned directory; `fixtures/LEDGER.tsv` is unchanged and no generated ROM is committed.

Module identity. The row records the tested module's SHA-256 and byte size before and after the case and fails
(`libretro.boot-tested-module-changed`) if either moves, so the claim is about the exact artifact, not a re-implementation or a
source-tree import.

Evidence boundary. This row is L4 diagnostic and model-level evidence: it proves the model delivers the boot-envelope guest's
signals through the consumer boundary, and does not claim commercial compatibility, hardware accuracy, audio fidelity, or that
a game boots. The L4 claim record is `claims/owner-local/libretro-boot-envelope-001.claim`, citable only on its recorded
owner-local run.

## Phase 25 request-intake and record controls

`checks/phase21-transaction-controls.sh` stays one scheduled L0 row
(`phase21-transaction-controls`, 120 s, `no-control: ...`) and gains a
`--request-controls` mode. `--record-controls` is extended. Both modes run
inside the existing row command, so `checks/inventory.tsv` and `checks/dag.tsv`
are unchanged and no new row is registered.

| mode | runs | what it covers |
|------|------|----------------|
| `--request-controls` | `phase21_transaction_test.RequestIntakeTests` | bounded owner request, separate evidence manifest, owner-originated confirmation, the version-2 battery profile contract and the agent-synthesized-request refusal |
| `--assessment-controls` | `phase21_transaction_test.AssessmentTests` | six-area dispositions, all-six eligibility, each ineligible disposition with zero effects, unbound/wrong-role invalidity, and the evidence-only no-execution spy |
| `--attempt-controls` | `phase21_transaction_test.AttemptGateTests` | one guarded launch, the no-input direct child, hash-verified deadline rollback, the tightened success gate, nine separate signals and every proxy negative |
| `--record-controls` | `phase21_transaction_test.RecordTests` | the v2 observation record, every perceptual invariant, the consumed-attempt zero-effect record and the no-retry rejection, and both archive and synthetic verification |
| `--verify-record` | `phase21_owner_smoke.py --verify-record` | the archived Phase 21 v1 record, by default, or a task-owned v2 record when a path argument is given |

### Owner-originated request

The request is a bounded (64 KiB) JSON object read from an already-open
descriptor, never a path argument. Its accepted keys are exactly `version` (the
integer `2`), `locator`, `image_revision`, `profile` and the optional `runtime`.
Duplicate keys, unknown keys (including any evidence, scene or confirmation key)
and wrong-typed `version`/`locator`/`image_revision` values refuse with
`runtime.request-missing`; a version other than `2` (including a historical
version-1 request) also refuses with `runtime.request-missing`.

`profile` is an owner-supplied input, never inferred from the image. It must be
exactly the battery profile `s0-ntsc-lorom-sram`; a missing, wrong-typed or
non-battery profile refuses with the fixed reason
`runtime.profile-unsupported`. That refusal is recorded as a zero-effect
observation before the handoff lock, private root, admission, owner-route
resolution, install or spawn, so a non-battery request is never coerced into the
battery profile. The admission receipt's `profile` is compared with the
request-bound profile; a mismatch or missing value is `scene-receipt-invalid`,
never a coercion. A bad locator refuses with `runtime.image-unresolved`; a bad
route refuses with `runtime.route-unverified`.

Historical version-1 text: the request previously carried `version=1`,
`locator`, `image_revision` and optional `runtime` with no profile. That shape is
retained here as history; the tracked `TRIAL-01` requirement records the same
version-2 supersession.

A well-formed request is not sufficient by itself. Before private admission or
host inspection the harness opens the controlling terminal, generates a fresh
nonce, prints the exact challenge phrase and requires the exact phrase back
within a bounded deadline. A missing terminal, missing line, timeout or mismatch
refuses with `runtime.request-missing` and writes a zero-effect record before
any admission, install or spawn. The request fd and the terminal confirmation
are two independent inputs; neither alone authorizes the run. The only synthetic
confirmation seam is a keyword-only `confirmation_source` parameter on
`read_owner_confirmation`; the production `_main` path never supplies it, and no
CLI flag, environment variable or request key can reach it. The negative control
feeds a well-formed request with no confirmation and proves refusal before
admission, install or spawn; a synthetic confirmation is control evidence only
and is never recorded as a real owner run.

Evidence and scene rows are no longer part of the request. They arrive in a
separate owner-supplied manifest read from a second already-open descriptor,
bounded at 256 KiB, with duplicate and unknown keys rejected. Manifest
validation errors report only `scene-receipt-invalid` or
`scene-evidence-stale`.

### Six-area assessment

The assessment disposes exactly six areas independently: `cpu-bus`,
`interrupts-dma`, `ppu`, `apu`, `sram` and `controller`. Each area receives one
of `supported`, `not-needed`, `unsupported`, `unknown`, `blocked` or
`not-assessed`. Eligibility requires all six areas to be `supported` or
`not-needed`; a single `not-assessed` area is structurally invalid and can never
be eligible.

Precedence is fixed: any `blocked` area yields `analysis-blocked`; otherwise any
`unsupported` yields `unsupported-feature`; otherwise any `unknown` yields
`unknown-demand`; otherwise all-`supported`/`not-needed` is eligible with reason
`none`. A `supported` area requires a bound `demand` evidence row plus a bound
`model` evidence row; a `not-needed` area requires a bound `demand` row plus a
bound `absence` row. A missing, duplicate, extra or unbound area — or a support
row whose role does not match the disposition — is `scene-receipt-invalid`.
Evidence is revision-matched to the image and model revisions and to its
`source_identity`; stale rows are `scene-evidence-stale`.

The assessment is evidence-only. It consumes the owner-supplied manifest copied
into task scratch and tracked evidence read through `git`; the only image read
is the existing bounded `checks/phase21-admission.sh --probe` header/validator
probe. The assessment never executes, disassembles or replays the owner image,
and it never enters the shared transaction or spawns a child.

### v2 observation record

The live builder emits `phase25-owner-observation-v2`: the v1 allowlist plus a
`perceptual` object with exactly `owner_confirmed` (boolean) and `screen_kind`
(one of `game-authored`, `blank`, `backdrop`, `not-established`, `unknown`).
`owner_confirmed=true` requires `visible_screen=observed` and
`screen_kind=game-authored`; `screen_kind=game-authored` requires
`visible_screen=observed`; and a blocked, refused, unknown or invalid no-launch
record must carry `owner_confirmed=false` and `screen_kind=not-established`.
A run-stage `eligible` record additionally requires `owner_confirmed=true` and
`screen_kind=game-authored`, and its `video` and `guest_progress` signals must
be `observed`. The builder derives `owner_confirmed`/`game-authored` from a
validated `eligible` result rather than from any single proxy; a
non-`game-authored` classification forces `visible_screen=not-observed`.
Private image, source, module, process, window and log values are rejected by
the same exact-key allowlist.

The archived Phase 21 record is read from
`.planning/milestones/v1.3-phases/21-close-owner-local-first-screen-evidence-debt/21-OBSERVATION.md`
with the retained read-only v1 validator, so `--verify-record` prints
`RECORD OK` without rewriting it. `OBSERVATION_PATH` remains the live write path
and is never pointed at the archive. A path argument to `--verify-record`
validates a task-owned synthetic v2 record with the v2 validator; `--record-controls`
exercises both. `runtime.attempt-consumed` is a fixed observation reason: a
consumed attempt refused before any effect is representable with zero effects and
cannot be retried, and a record that pairs a consumed attempt with a second
install or spawn is invalid.

All of these controls are synthetic. They do not run the owner's image, do not
qualify a first screen, and make no compatibility, hardware or release claim.

## Phase 26 no-launch outcome

No owner guarded request or six-area evidence was staged for Phase 26. The
expected and passing outcome is the fail-closed no-launch path: the harness
records a validated `runtime.request-missing` with zero install, launch,
restore and shutdown effects, and the trial is deferred. This is an L5
owner-local observation, never a claim, and it is never cited by tracked docs or
CI as compatibility evidence.

`checks/phase21_owner_smoke.py` adds a request-absent short-circuit in `_main`:
when `--request-fd` is absent for `--assess` or `--run`, `run_no_launch` builds,
validates and writes the zero-effect record and returns 0 before acquiring the
handoff lock, creating a private root, running retained controls, resolving the
owner route, running admission, or entering the transaction. The record carries
every control `not-run`, every timing 0, admission and scene `not-assessed` with
reason `runtime.request-missing`, all six areas `not-assessed`, all four effects
0, `attempt_state` `not-started`, `attempt_count` 0, all cleanup booleans true,
all nine signals `not-observed`, and perceptual `owner_confirmed` false with
`screen_kind` `not-established`.

The live write path is the tracked Phase 26 record,
`.planning/phases/26-assessment-and-conditional-attempt/26-OBSERVATION.md`.
`--record-path` is a write option with its own `write_path` argparse destination
so it never collides with the read-only `--verify-record` positional
`record_path`; `--record-path` is rejected with `--verify-record`. The archived
Phase 21 v1 record under
`.planning/milestones/v1.3-phases/21-close-owner-local-first-screen-evidence-debt/21-OBSERVATION.md`
stays byte-unchanged and is only ever read.

`checks/phase21-transaction-controls.sh` gains a `--no-launch` mode that runs
only `phase21_transaction_test.NoLaunchTests`. Those controls prove the record
validates as `phase25-owner-observation-v2`, every effect is 0, the attempt is
not started or consumed, controls are `not-run`, cleanup is all true, and the
private-root, admission, transaction and confirmation boundaries are never
reached on the no-request path. Negative mutations reject any effect, a consumed
attempt, a confirmed screen, a private key, or a changed signal set; an
open-path audit shows only the task-owned record path is touched; and a tracked
record check rejects any 64-hex identity, absolute private path or extra key.

This is the expected Phase 26 result, not a failure. The actual owner trial
remains deferred until the owner supplies the guarded request and
revision-matched six-area evidence. `checks/inventory.tsv`, `checks/inventory.ids`
and `checks/dag.tsv` are unchanged: the existing scheduled
`phase21-transaction-controls` row runs the whole retained module (so
`NoLaunchTests` and `AttemptGateTests` run there), and `--no-launch` and
`--attempt-controls` are targeted modes inside the same command. The required
lane count is unchanged.

## Phase 26 conditional-attempt success gate

When the assessment is eligible, exactly one task-owned windowed launch of the
exact module and exact image runs, stops at the first visible screen or the
bounded deadline, and sends no gameplay input. `build_child_argv` carries no
replay, appendconfig or input option, the direct child is spawned with
`stdin=subprocess.DEVNULL`, and the installed-module check refuses any argv that
contains a replay, appendconfig, input, record or BSV option. Install, launch,
shutdown and restore are counted; an eligible record requires exactly
`install=1, launch=1, shutdown=1, restore=0`, and a second attempt after a
consumed attempt refuses with `runtime.attempt-consumed` and does not retry.

Success is machine-checkable and honest. A run is `eligible` only when all six
areas are eligible and all of the following hold:

- `visible_screen=observed`, which the tightened observer sets only after a
  non-vacuous `game-authored` model frame and a positive owner confirmation of
  the task child's verified window;
- `video=observed`, which requires a `mode=real` `256x224` line with a parsed
  `bytes=` value greater than 0 (a 512x448, zero-dimension, non-real-mode,
  missing-`bytes` or `bytes=0` line does not set it);
- `guest_progress=observed`, which requires a positive machine ticks or frames
  delta.

The observer fails closed when no model-frame provider is supplied: without a
`screen_frame` payload it records `visible_screen=not-observed` and never
prompts, so a visible window alone can never succeed. No production model-frame
producer exists yet, so an eligible run without a provider records
`visible_screen` not-observed and success is reachable only through the
synthetic fixture; it is never reported as an owner run.

The nine signals are recorded separately and never inferred from one another:
`callback_readiness`, `guest_progress`, `title_progress`, `input`,
`guest_response`, `video`, `visible_screen`, `audio_samples` and
`audible_output`. A record must carry exactly these nine keys. Each of the
following is explicitly not success: exit 0; load success or a marker;
`callback_readiness` with all readiness values 1; pixels alone; a frame hash (not
a tracked field); a screenshot; a visible window alone; an audio callback or
nonzero `audio_samples`; and inferred `title_progress`. `--attempt-controls`
proves each proxy yields a non-success status and never sets
`perceptual.owner_confirmed` true, and that a missing model frame, a 512x448
video line or a missing progress signal cannot record success.

A failure or bounded-deadline stop stops only the task-owned child, restores the
exact pre-install backup atomically and verifies the restore by hash. The
controls prove the destination is byte-identical after a deadline-only stop and
that the child is reaped. All of these controls are synthetic: they do not run
the owner image and make no compatibility, hardware or release claim.

## Phase 25 decoy rehearsal

`checks/phase25-decoy-rehearsal.sh` is one owner-local L4 row. It is not in the
required lane, so the install-free required lane count is unchanged.

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| `phase25-decoy-rehearsal` | owner-local | L4 | 600 | `phase25.decoy-rehearsal-control-detected` | the task-owned decoy rehearsal stops proving zero owner effects or hash-verified rollback, or the rollback mutation is not detected (needs macOS arm64 and the installed `/Applications/RetroArch.app`; exits 2, never skips, when absent) |

The rehearsal runs the Plan 25-01 agent-synthesized-request negative control
first: a well-formed request with no owner confirmation must refuse with
`runtime.request-missing` and zero effects before any install path. It then
builds the exact module from the current source with
`checks/libretro-link.sh --prepare`, copies `/Applications/RetroArch.app` into
task-owned scratch as a read-only source, asserts the copied executable, and
launches that copy rather than the installed bundle. An absent bundle exits 2;
no stand-in is accepted as a pass.

The shared transaction receives only task-owned paths: the fake core directory,
the fake candidate, the task config, the synthetic image snapshot, the task
config and the copied app executable. It spawns a task-owned fake owner process
and a task-owned child. The transaction installs the exact module over the fake
installed module, launches the copied app, then rolls back; the fake core
directory must be byte-identical to its pre-run fingerprint and the backup must
be verified by hash.

### Zero owner effects

The owner's real core, config and save paths are only stat'ed. The proof is a
metadata-only fingerprint (size, mtime, inode, mode, uid, gid) taken before and
after, a read-only process snapshot of any owner RetroArch process, and an
open-path audit that records every `open` the transaction performs and requires
that none resolves under an owner path. The transaction never reads an owner
file's contents.

This is the chosen resolution of the CONTEXT "never read" versus "byte-identical"
tension: the harness never reads owner file contents, so a byte-level comparison
of the owner's real paths is neither possible nor needed; the metadata
fingerprint plus the open-path audit proves no owner effect, while byte-level
identity is proven on the task-owned stand-in tree, where the fake core
directory is hashed before and after.

### Control

`--control` runs three injected cases under the same task-owned root layout:

- `rollback-mutation` skips the restore and requires `rollback-blocked` with
  `runtime.rollback-failed`, the exact backup and journal retained, and the
  candidate left in place.
- `install-permission` forces the stage ownership probe to fail and requires
  `blocked` with `runtime.install-failed`, zero install, launch and restore
  effects, the destination byte- and metadata-unchanged, and no journal or
  backup left behind.
- `rollback-blocked` skips the restore and requires the exact backup, journal
  and `started` attempt state to be retained while the result stays
  `rollback-blocked` and never claims a clean restore.

When all three mutations are detected the rehearsal prints
`FAIL-REASON: phase25.decoy-rehearsal-control-detected` and exits 1; if any
mutation is not detected it prints a `control-not-detected` failure and exits 2.
The rehearsal labels its injected synthetic owner confirmation and never claims
a real owner run.

Evidence boundary. The row is L4 synthetic, task-owned evidence. It does not run
the owner's image, does not install into the owner's cores, does not launch the
installed bundle, and makes no compatibility, hardware or release claim.

## Phase 32 live guest rows

The additive live-guest variant (`fixtures/boot/`, plans 32-02/32-03; GUEST-01/02/04/05) is proven headless
through a model-derived live expectation, an install-free preflight and an owner-local dense-analysis row.
`boot-live` and `boot-live-control` are new `-D VARIANT_LIVE` / `-D VARIANT_LIVE_CONTROL` arms of the existing
boot guest; the base, `boot-tile16` and `boot-mosaic` ROMs stay byte-identical and their pins are unchanged. The
required lane gains one row; the owner-local build/replay/dense-analysis row is `boot-live`.

| id | lane | rung | timeout_s | control reason | what it catches |
|----|------|------|-----------|----------------|-----------------|
| `boot-live-expected` | required | L0 | 120 | `live.expected-stale` | the committed live report, 24-byte `$7E:1F40` shadow and 121-frame count stop equalling what `tools/boot-model.c` derives from `consts.inc`, `inputs.spec` and the measured `LIVE_FIRST_VIDEO_FRAME`/`LIVE_GUEST_ORIGIN`; a live ROM pin or recording binding drifts; one of the three base pins changes; or the shared `boot-assets` blob stops regenerating byte-identically to its ledger row. No cc65 is needed; the control mutates one live expectation and requires `live.expected-stale` |
| `boot-live` | owner-local | L4 | 300 | `live.control-detected` | the live guest stops replaying with its model-derived report/shadow and hand-derived pixels, the strict default stops refusing the sounding guest with `s0.audio-nonsilent`, the dense per-frame video analysis (motion, colour, difference, 64-frame period) or the live audio assertion (non-zero count, RMS, Goertzel) fails, or the control stops rejecting the static control ROM, a reduced-end recording, a perturbed measured origin, truncated video/audio or a flipped silent sample (needs the local pinned cc65 prefix; exits 2, never skips, when absent) |

Install-free. `checks/boot-live.sh --offline` compiles only the C17 model and the boot-assets generator, so it
runs in the required lane without the pinned cc65. It runs `scripts/boot-expected.sh --check boot-live` (model
derivation, hand-derived pixels and recording binding), checks both live pin files are 81-byte
`<64-hex>  boot-guest.sfc` lines, requires `git diff` and `git diff --cached` to be empty for the three base
pins, and regenerates `boot-assets.bin` twice into a temporary directory to compare it with the `boot-assets`
ledger hash. It never builds a ROM, runs the emulator or reads an emulator output.

Model independence. `expected-boot-live.expect` is emitted by `tools/boot-model.c` from the authored files and
the measured frame mapping (frames 121, `LIVE_FIRST_VIDEO_FRAME` 3, `LIVE_GUEST_ORIGIN` 1, last guest frame 120,
shadow x 224, phase 7, the original DSP program's `LIVE_*` values, and the two headless-audio count asserts).
`expected-boot-live-pixels.expect` is hand-derived from the same constants and the published-frame lag (at
`video.fN` the pixels reflect guest frame `N - LIVE_GUEST_ORIGIN`): the colour step `video.f16`/`video.f17`, the
end-of-run motion `video.f119`/`video.f120`, the final `LIVE_COLOUR_3`, and one unchanged BG3/backdrop pixel.
Neither file is transcribed from a run.

Dense per-frame analysis (owner-local). `tools/boot-live-analyze.c` is dependency-free C17 and never links the
core. `checks/boot-live.sh` builds `boot`, `boot-live` and `boot-live-control` with the pinned cc65, proves the
strict default still refuses the sounding live guest with `s0.audio-nonsilent`, replays the live recording twice
through the sanitized installed consumer with the owner-authorized `--allow-nonsilent-audio` opt-in (30/30
model-derived and hand-derived assertions, identical report fields, named pixels and digests), then captures
`video.raw` (15-bit LE, 256x224, 114,688 B per frame) and `audio.s16le` (S16LE stereo, 32,000 Hz) through
`--output-dir` for the live, base and control runs. The tool validates each file's size, frame count and sample
count before indexing, then proves for every live frame `f` in `[LIVE_FIRST_VIDEO_FRAME - 1, frames-1]`: exactly
one 16x16 object at `x = ((f - LIVE_GUEST_ORIGIN) & 63) * 4`, every object pixel equal to
`LiveColours[((f - LIVE_GUEST_ORIGIN) >> 4) & 3]`, no table colour outside the object rectangle, consecutive live
frames differ, and frames 64 apart are byte-identical. Live audio must carry at least `LIVE_AUDIO_NONZERO_MIN`
non-zero sample frames, an RMS at or above the authored floor and a Goertzel peak at `LIVE_AUDIO_EXPECTED_HZ`
within `LIVE_AUDIO_TOLERANCE_HZ` and above its neighbours; base and control audio are proved silent by the same
tool. A malformed or truncated file is refused with a stable `live.*` reason; the tool's `selftest` fires every
refusal reason with a deliberately wrong synthetic buffer, including the tone, RMS and non-zero audio cases.

Controls. `--control` runs the unmutated row first, then mutates one thing at a time and requires each own
reason: the strict default refusing the sounding guest (`s0.audio-nonsilent`, the negative control for the
opt-in flag), the live expectation on the static/muted control ROM (`ASSERT-FAIL live-frame`, the shadow never
advances), a reduced-end recording (`ASSERT-FAIL video-frames`), a perturbed measured `LIVE_GUEST_ORIGIN`
(`live.video-motion`, which a shortened recording cannot catch), a truncated `video.raw` (`live.video-size`), a
truncated `audio.s16le` (`live.audio-size`) and one flipped byte of the silent base audio (`live.audio-silent`).
The control ends with `live.control-detected` (exit 1); a missed mutation is `live.control-missed` (exit 2).

Evidence boundary. This row is L4 diagnostic, model-level evidence. It does not claim commercial compatibility,
hardware accuracy, audio fidelity, or that a game boots. The live audio is the S-DSP model's own stream for an
original tone; `--allow-nonsilent-audio` relaxes only the per-byte silence observation for that named diagnostic
guest, and every other S0 audio count, format and time check stays enforced. The live row is owner-local and is
not a required-lane row or a phase pass condition.

## Phase 43 admission taxonomy row

`admission-sweep` is a required row (Phase 43; ADMIT-01, ADMIT-02, ADMIT-03) that classifies load admission from the
outcome only: the facade status, the core's static refusal id and whether a frame was published. The
build-tree tool `superfriendo-admit` (`consumer/admission.c`, built by `checks/build-relocate.sh` from the
moved sanitized prefix, not installed) prints one line, with nine fields in the locked order `profile`, `class`,
`reason`, `stage`, `admitted`, `fallback`, `mapping`, `region`, `size`:

```
ADMIT profile=<id> class=<class> reason=<reason> stage=<stage> admitted=<admitted> fallback=<fallback> mapping=<mapping-source> region=<region-source> size=<size-source>
```

The five classes are `region`, `size`, `header`, `cartridge` and `content-size`; every content-refusal id of
`c/core/sys.c` maps to exactly one, and `snes.null-envelope` (a null argument, not a content result) is
excluded. The three stages are `refused-at-load`, `loaded` (accepted, no advance) and `rendered` (an advance
completed a frame). `mapping`, `region` and `size` are the descriptor's source words (`declared`, `inferred`,
`inferred-ntsc` or `none`; an inferred region is always the NTSC assumption and prints `inferred-ntsc`), and
`admitted` is the checked OR-fold of the three (any `inferred` or `inferred-ntsc` -> `inferred`; else all three
`declared` -> `declared`; else `none`); a refusal prints the fixed none tail. The check runs the tool over the
ledger-pinned generated images under `fixtures/s0-source/run-a` (including the declared-NTSC `diag-s0-region-0d.sfc`
and the inferred-NTSC `diag-s0-region-ff.sfc`), four one-byte mutations of the pass image, a zero-filled 32 KiB
image, the three ledger-pinned
size images under `fixtures/size-source/run-a` (`diag-size-3m.sfc` admitted with `fallback=mirrored`,
`diag-size-3m-copier.sfc` admitted with `fallback=mirrored,copier-stripped`, and `diag-size-shape.sfc` refusing
`class=size reason=snes.size-unsupported-shape`) and a sparse 4194305-byte over-cap file (classified by length as
`class=content-size reason=snes.size-over-cap`), all in a task-owned `mktemp` directory, and compares the exact
nine-field line for sixteen cases (including the stage control `--advance 0` and a same-class, different-reason pair;
`diag-s0-copier.sfc` is admitted with `fallback=copier-stripped`, and `diag-s0-nonpow2.sfc` refuses
`class=content-size reason=snes.declared-size-mismatch`). The Phase 56 mutations pin the new marker rules:
`0x7FD5 = 0x00` is now an inferred admission (`admitted=inferred fallback=ntsc-assumed,mapping-inferred,header-inferred
mapping=inferred-lorom region=inferred-ntsc size=inferred`) because exactly one mapping candidate qualifies, the
zero-filled image has no reset vector at or above `0x8000` for either mapping and so refuses
`class=header reason=snes.header-missing`, the title byte at `0x7FC0 = 0x00` admits with
`fallback=checksum-mismatch` (the pair is metadata), and `0x7FD6 = 0x01` still refuses `snes.cartridge-unsupported`.
It asserts the admitted fold on every emitted line (`admission.admitted-fold`),
diffs the tool table against every `return "snes...."` literal of `c/core/sys.c` in both directions
(`admission.completeness`, 17 ids), and requires every class, stage and source-word name in `docs/admission.md`
(`admission.doc`). `--control` re-points the `pass-7fd6.sfc` cartridge expectation to
`class=content-size reason=snes.size-over-cap`, requires the comparison to fail with
`FAIL-REASON: admission.class-mismatch`, prints `admission.taxonomy-control-detected` and exits 1 when the
altered class is detected, and prints `admission.taxonomy-control-missed` (also exit 1) when nothing was
detected, when the rejection is not `admission.class-mismatch`, or when the unaltered line does not match
(the stuck-on probe).

Privacy. The tool reads only the file named by `--content`, prints no path and writes nothing; the check never
reads an owner ROM, save, path or capture. This is model-level admission evidence, not a compatibility,
accuracy or timing result. The row adds one required-lane invocation (60 s timeout) and depends on
`build-relocate` and `s0-source`.

## Phase 64 DMA/HDMA control decode audit

The `$43n0` address-adjust field (bits 4-3: `00` increment, `01`/`11` fixed, `10` decrement; bit 5 unused;
bit 6 HDMA-indirect only) is decoded in full and audited field by field in `docs/dma-decode-audit.md`, which
records every general-DMA and HDMA control field against the snes.nesdev.org `DMA_registers` and `HDMA` pages
and fullsnes, with the model `file:line` and each residual (AUDIT-01, AUDIT-03). The four cases
`dma.fixed-vram`, `dma.fixed-oam`, `dma.decrement` and `dma.adjust-unused-bits` pin the address-adjust field;
`sys-dma-adjust-superseded` and `sys-dma-adjust-3-fixed` are their exact-kill mutants. The superseded
`0x41`/`0x21` pins were corrected in Phase 63 (`tests/core/core_tests.c:4208` writes `0x09`,
`tests/core/core_tests.c:4227` writes `0x11`), and the sweep of every required-lane `$4300` write found no other pin. The `fixtures/s0/diag-s0.spec` comment edit makes the current spec file no longer byte-identical to the
historical `753297c` identity described under the `### Phase 12 cartridge generator and HiROM guest` heading,
although the seven generated S0 images stay byte-identical. This is model-level decode evidence, not a hardware,
accuracy or compatibility result.

## Phase 66 release-channel rows

The release channel is registered as two rows (owner decision 2026-12-19; the human contract is
`docs/release.md`).

| id | lane | rung | timeout_s | control token | what it catches |
|----|------|------|-----------|---------------|-----------------|
| release-check | required | L0 | 60 | `release.asset-set` | the seven-name release asset set, the `.info` sentinel or metadata, the 25-symbol export list or the container decision drifts from the release contract; the row builds nothing |
| release-channel | owner-local | L0 | 900 | `release.exports` | the full host build, the staged pair, the injected version or the export set drifts from the release contract; the row builds into an invocation-owned scratch directory outside the tree |

`release-check` runs `scripts/release.sh --check` on every required-lane run; its control renames one
asset in an invocation-owned copy and requires `release.asset-set`. `release-channel` runs the full
host build with an explicit `--version 0.0.0-local`; its control exercises
`scripts/lib/release-assert.sh` with a 24-symbol actual list and requires `release.exports`.

`libretro-link` is host-neutral: the same build seam supports Darwin/arm64 and Linux/x86_64, selects
the per-host tools, arch flag, module suffix and symbol/dependency inspection branch, and keeps every
macOS assertion unchanged.

## Phase 69 observation tool and visibility definition

`superfriendo-observe` is a build-tree target (`consumer/observe.c`) built by `checks/build-relocate.sh` from the
moved sanitized prefix and never installed (the `superfriendo-admit` pattern; `checks/check-names.sh` pins the
installed file list). It advances one content image through N completed frames and prints exactly one
tab-separated six-field record on stdout, in the locked order `frames_observed`, `first_visible_frame`,
`distinct_nonbackdrop_at_first`, `backdrop_at_first`, `halt_at_end`, `category`:

```
frames_observed=3	first_visible_frame=0	distinct_nonbackdrop_at_first=1	backdrop_at_first=0x0000	halt_at_end=0	category=advancing
```

The fields are:

- `frames_observed` is the number of completed frames the tool advanced through, capped at `--frames`
  (default 1500, range 0..1000000).
- `first_visible_frame` is the 0-based completed-frame ordinal of the first visible frame, or `none` when no
  frame was visible.
- `distinct_nonbackdrop_at_first` is the count of distinct non-backdrop 15-bit pixel values in that first
  visible frame, and 0 when no frame was visible.
- `backdrop_at_first` is the boundary backdrop of that frame, or the final boundary's backdrop when no frame
  was visible, in the model's packed 15-bit form `red | green<<5 | blue<<10` printed as four hex digits. It is
  the accessor's `backdrop_rgb565` field (the `_rgb565` suffix is historical), the same form as a
  `superfriendo_read_video` pixel (`SUPERFRIENDO_VIDEO_FORMAT_15BIT_LE`), not 16-bit 565.
- `halt_at_end` is the raw CPU halt value after the final advance: 0 run, 1 WAI, 2 STP.
- `category` has the strict precedence `fault` (a core fault was recorded) > `advancing` (a visible frame was
  found) > `halted` (halt is not run) > `spinning` (halt is run and no visible frame).

**Sampled pc/pbr mode (Phase 73; STALL-01).** `--sample-pc N` (decimal `1..1000000`; absent = off) prints the
lazy header `frame<TAB>pc<TAB>pbr<TAB>halt` and then one tab-separated row per completed frame whose 0-based
ordinal (`progress.frames - 1`, the same ordinal `first_visible_frame` reports) is a multiple of `N`, formatted
`ordinal<TAB>0xhhhh<TAB>0xhh<TAB>0/1/2` (`pc`, `pbr` and the raw `halt`). The six-key record still prints last, so
one run gives the category and the frame-ordinal locus together. The header prints only when the first row does,
so a refused load still prints nothing on stdout. The mode reads only `superfriendo_read_observation`; it changes
no core field, no serialized state and no facade header, and the tool remains non-installed. The default mode and
`--self-test` are byte-identical (`OBSERVE-SELFTEST ok cases=10`), and the sampled output carries only the ordinal,
`pc`, `pbr` and `halt` — never a path or a content hash.

**Visibility definition.** A frame is visible when it is the first completed frame with at least one 15-bit
pixel differing from the frame-boundary backdrop, where the backdrop is CGRAM entry 0 scaled by `INIDISP` with
the renderer's floor rule (`((channel * brightness) / 15)` per 5-bit channel) and `0x0000` under forced blank or
brightness 0. The definition shares only the backdrop comparison with `classify_first_screen`; that function's
eight-distinct floor and guest WRAM shadow are not the threshold, so a solid non-backdrop first screen reads as
visible rather than blank.

**Visibility caveat (`not_tested`).** The reported backdrop is the pre-colour-math value sampled at the frame
boundary. The renderer applies colour math to the backdrop (layer 5) and can change `INIDISP` or `CGRAM` per
line through HDMA; neither is modeled by the accessor. A screen whose uniform backdrop is darkened, whitened or
otherwise colour-mathed (a common fade technique) therefore renders pixels that differ from the reported
backdrop, and `classify_frame` can report `advancing` on a screen that draws only the backdrop, including a
fully black screen produced by colour-math subtraction. The triage reader must not over-trust `advancing` for a
uniform screen.

**Self-test.** A synthetic `classifier_self_test` runs unconditionally at tool start, before any content read,
and as the required-lane consumer CTest case `observe_classifier_self_test` (its `PASS_REGULAR_EXPRESSION` is
`OBSERVE-SELFTEST ok cases=10`, so the marker proves all ten cases ran). The six frame cases are: all-backdrop
(not visible, distinct 0); solid non-backdrop (visible, distinct 1); solid black `0x0000` over a non-black
backdrop (visible, distinct 1); a backdrop-majority frame with exactly eight distinct non-backdrop values placed
at pixel indices 1..8 so pixel (0,0) stays the backdrop (visible, distinct 8, the discriminator against a modal
or pixel-(0,0) heuristic); a frame whose pixel (0,0) equals the backdrop while a distant pixel differs (visible,
distinct 1, the discriminator against a corner-sampling heuristic); and a three-frame sequence all-backdrop,
all-backdrop, one non-backdrop pixel (first-visible ordinal 2, at-first count 1). A four-tuple table proves the
category precedence with all four outcomes reachable; its fault case also drives the production advance-failure
decision and record printer with a forced first-fault record, so a failed advance that carries a fault is proved
to print `category=fault` (the public facade cannot raise a real core fault, so the forced record stands in at
the same seam the runner's `--fault-selftest` uses). The self-test reads no content, calls no allocator hook and
prints only its marker or a `FAIL-REASON: observe.self-test` line.

The record shape, refused-load silence and the no-path/no-hash privacy contract are pinned by the required-lane
CTest `observe_record_shape`. The accessor's validation order and no-allocation property are pinned by the four
`contract_s0_observation-*` cases: before-load is `BAD_STATE`, a NULL machine or output is
`INVALID_ARGUMENT`, L0 is `UNSUPPORTED` (each with the output untouched), and a loaded S0 machine's repeated
reads call no allocator hook.

**Privacy contract.** The tool reads only the file named by `--content`, prints no path and no content hash,
reads no audio and writes nothing. A refused load prints no record on stdout and exits non-zero; its refusal
detail goes to stderr and never names a path.

**Evidence boundary.** This is model observation evidence from the deterministic core, not a compatibility,
hardware-accuracy, timing or audio-fidelity claim.

## Phase 70 first-frame fixtures

The first-frame family is six original 32 KiB LoROM images generated by `tools/gen-firstframe.c` from the
strict spec `fixtures/first-frame/first-frame.spec` through `scripts/gen-firstframe.sh` (FIXT-01, FIXT-02). Each
image boots the same prologue and handler and differs only in its declared guest bytes, so the family proves
the boot path that clears forced blank and makes a frame visible. The six core cases read state directly:

| Image | Case id | Expected classification |
|-------|---------|-------------------------|
| `firstframe-nmi` | `firstframe.nmi` | advancing; first visible frame 3 |
| `firstframe-wai` | `firstframe.wai` | advancing; first visible frame 3 (the NMI wakes the WAI) |
| `firstframe-nmi-bright0` | `firstframe.brightness-zero` | spinning |
| `firstframe-nmi-never` | `firstframe.never-clear` | spinning |
| `firstframe-nmi-stp` | `firstframe.stp` | halted |
| `firstframe-wai-control` | `firstframe.wai-control` | halted |

**Hand-derived frame arithmetic.** With the canonical seed `0x0123456789ABCDEF` the power-on phase is
`phase0 = 258567`; a frame is 262 lines times 1364 clocks, so the frame boundaries fall at 98801, 456169 and
813537, and vblank begins at line 224 so NMI #1 is at 46969, NMI #2 at 404337 and NMI #3 at 761705. The NMI
handler acknowledges `$4210`, increments its counter and on count 2 writes `$2100 = 0x0F`, clearing forced
blank; the expected frames are therefore black, black, red `0x001F` at (0,0), with counts 1/2/3 and flags
0/1/1. Each case comment carries the same arithmetic, and the cases assert `phase0` explicitly so a future
seed change fails loudly rather than silently shifting the expected frame.

**Two conventions, one frame.** The core cases assert the 1-based progression: frames 1 and 2 are black and
frame 3 is the first visible frame. The Phase 69 observe tool reports that same frame as
`first_visible_frame = 2`, because its field is the 0-based ordinal of completed frames. Both conventions name
the third completed frame; the cases read state directly and never call observe.

**Why the guest paints BG1.** The guest sets a black `CGRAM[0]` backdrop and fills BG1 tile 0 with colour 1 at
`CGRAM[1] = 0x001F`, with BG1 enabled in Mode 1 (TM bit 0). A guest that enabled no layer and painted the
backdrop would produce a frame whose every pixel equals the frame-boundary backdrop, and the locked visibility
definition declares such a frame *not visible* — all six images would classify spinning or halted. A solid
non-backdrop first screen reads as visible under that definition, so the guest needs a real layer.

**Required-lane row.** `firstframe-source` is a required-lane row at rung L0 with a 60 s timeout; it runs
`/bin/bash checks/firstframe-source.sh` and its control `/bin/bash checks/firstframe-source.sh --control` must
exit 1 with the token `firstframe.source` after planting byte drift. The row sits after `dma-source` and before
`identity-validate`, and `core-tests`, `core-mutants` and `core-mutants-b` depend on it and call
`ensure_firstframe_fixtures` so the images are built before the cases run. The roadmap and FIXT-04 spell the row
`first-frame-source`; the locked id here is `firstframe-source`, matching the case prefix and the
`fixtures/firstframe-source` directory.

**Mutant.** `sys-wai-nmi-wake` targets `c/core/sched.inc`, removing the NMI term from `sched_wai_wake` so a WAI
guest is only woken by an IRQ edge. The WAI guest executes WAI at file 0x007A and the NMI at 46969 must wake it,
so the mutation leaves the guest in WAI, never runs the handler, never clears forced blank and never reaches
frame 3; the NMI variant is polling-driven and the WAI-without-NMI control has no NMI edge to lose, so the
declared set is exactly `core=firstframe.wai`. The row is appended last so shard assignment stays stable, and
`EXPECT_MUTANTS` is 139.

**Evidence boundary.** This is model-level evidence from the deterministic core, not a compatibility,
hardware-accuracy, timing or audio-fidelity claim.

## Phase 74 APU mix fixtures

The apu-mix family is three original 32 KiB LoROM images generated by `tools/gen-apumix.c` from the strict
spec `fixtures/apu-mix/apu-mix.spec` through `scripts/gen-apumix.sh` (AUD-02). Each boots the same 65816 guest,
which drives the clean-room IPL through `$2140-$2143` to upload an SPC700 program; the program sets the DSP
registers (`FLG $6C=$20`, `DIR $5D=$02`, `MVOL $7F`, per-voice `VOL $7F`, pitch `$1000`, GAIN `$7F`) and keys
the voices last, then replies on the port. The three images differ only in declared blob byte deltas: `apumix-sparse`
sets KON to key voices 4 and 6 only, and `apumix-muted` sets `MVOL L/R` to 0. The four white-box core cases read
DSP state directly and assert each hand-derived literal; the core's own output is never the oracle:

| Image | Cases | Expected outcome |
|-------|-------|------------------|
| `apumix-dense` | `apu.mix-dense`, `apu.mvol-dense` | nibbles 7,6,5,4,3,2,1,1 sum 116,932, clamped to 32,767 at the second add; MVOL 127/128 gives 32,511 |
| `apumix-sparse` | `apu.mix-sparse`, `apu.mvol-sparse` | KON `$50` keys voices 4 and 6 (12,096 + 4,032 = 16,128); 16,002 after MVOL |
| `apumix-muted` | `apu.mix-dense` (muted check) and the runner observation | KON `$FF` runs every voice but MVOL L/R = 0 mutes the master stage; the stream is exactly zero |

**Hand-derived mix arithmetic.** A range-12 BRR nibble `n` decodes to `n*2048`; GAIN `$7F` gives envelope 2032; the
f=0 B-spline weights `(341, 1365, 342, 0; sum 2048)` applied to a constant block give `floor(sum/2048)*2 = 4096n`, so
`out = floor(4096n*2032/2048) = 4064n` and each voice contributes `floor(4064n*127/128)`. The dense nibbles
`7,6,5,4,3,2,1,1` contribute 28,225/24,193/20,161/16,129/12,096/8,064/4,032/4,032; the per-add 16-bit clamp saturates
the second add at 32,767 before the master stage. The probe header `tests/core/apu_mix_probe.h` carries the same
derivation and the per-voice contribution oracle.

**Required-lane row.** `apumix-source` is a required-lane row at rung L0 with a 60 s timeout; it runs
`/bin/bash checks/apumix-source.sh` and its control `/bin/bash checks/apumix-source.sh --control` must exit 1 with the
token `apumix.source`. It depends on `build-relocate` for the relocated runner and profile record, and `core-tests`,
`core-mutants` and `core-mutants-b` depend on it and call `ensure_apumix_fixtures` so the images exist before the cases
run. The check
proves two clean builds are byte-identical, the LoROM header/reset vector/checksum parse independently, the dense BRR
blocks carry the `$C3` header and the declared nibbles, sparse and muted differ from dense only at the declared KON and
MVOL offsets, and every generated row binds to its ledger id/path/sha256 (with the generator rejecting a wrong id/path
without writing output). It also observes the relocated runner: the dense run uses `--audio-only` (240 frames of video
exceed the runner's 16 MiB per-stream buffer) and asserts `audio.s16le` is exactly 511,160 bytes, `video.raw` is 0 bytes,
`streams.tsv` has no `video` rows and `AUDIO-STATS` prints `frames=127790 peak=32511 clip_fraction_ppm=0`; sparse prints
`peak=16002`; muted prints the exact zero line. The `--control` path maps each row to a different row, feeds a mutated
`peak=32510` line to the matcher, and plants byte drift in the second build.

**Mutant.** `cpu-rep-operand-addr` targets the REP immediate read in `c/core/cpu_exec.inc`; the apu-mix guest enters
native mode with `REP #$10` before its 16-bit upload index, so a REP operand fault breaks the guest and the four apu
cases join that row's declared set (the extra cart kills stay excluded).

**Evidence boundary.** This is model-level evidence from the deterministic core, not a compatibility,
hardware-accuracy, timing or audio-fidelity claim.
