# Phase 4 runtime evidence

Recorded 2026-11-12 for the owner-approved local runtime windows. This is a
measurement record; a throughput pass does not override a required-lane failure.

## Bound candidate and approval

- Commit: `e9b43808e85a71038c49abb638bf42eb7f78be65`
- Source tree: `ef8fe586d6267e0e1b43b31930fc77908a6b2c2b01979d4b42529693e003fdd8`
- Package manifest: `e576d86c9cf49b2b94acbb22db32d17a3d95664bfb689284d16e311d03e0d641`
- Source identity: `21a5a86384f56db6da6632f98007510ed1aa0b598b736ef390b4396f15a5fa2a`
- Runner: `ff565c47e715191291d2d9c437b0a57c0259b9f82c971a7bdd3da695dcabe20f`
- Library: `06f429b70d8969fa0683260d617fda1a000fcdf23ae31ca28d6f55bada860cae`
- Header: `d4870dce854d8577eddb746c7e32f8a44a00cf9e92c2d588c0ff9093a7d51732`
- Profile: `5271a745e58230037dfea980dfc0ea0dbaa31bebacc0d5b8d48aee969f359522`
- Content / recording / expectation:
  `a8f3e9eb6a3a43ad4e0f36f4b9c359509afb3f15a91e4c8cf939e7ab1bb4478a` /
  `5f5194a32ceb1b723592f69a8415a0671faeffa9950e9c4005a32de005e8d988` /
  `d5ad0b16cf228a4294b7f810bf355ce1a7cc52838893f68036a96e5ba205c14c`
- Host/toolchain: macOS 26.6.2, arm64 Mac17,9, 18 CPUs; AppleClang
  21.0.0.21000101; CMake 4.4.3; maximum four build jobs.
- Workload: `s0-ntsc-lorom`, seed `0123456789abcdef`, input at master clock
  47352 on port 0 with state `0a52`, requested end 100000, raw video and audio
  observed in memory with no output files.
- Approval: one required-lane run, three throughput samples, zero warmups,
  60 seconds per sample, 180 seconds total, stop on first failure, no retries,
  hosted runs zero. Exact reply and consumption receipts are in ignored local
  evidence under `build/evidence/phase4-runtime-e9b43808e85a/`.

## Required-lane result

The canonical command
`/bin/bash scripts/check.sh --lane required --require-clean` ran once from the
bound snapshot. It returned exit 3 after **555.93 seconds**, with **26 of 42
required rows passing**, 26 controls passing and a failed aggregate budget. It
exceeded the unchanged loaded target of 240 seconds by 315.93 seconds. `uptime`
before the run showed load averages 21.27, 23.09 and 18.71 on an 18-CPU host;
the unchanged 150-second idle / 240-second loaded limits were not adjusted.

The slowest rows were `check-rights` (120s, timed out), `check-ledger` (78s),
`checker-selftest` (47s), `core-tests` (32s) and `core-purity-mutations` (31s).
The observed failures were:

- `checker-selftest`: `relocate-reuse-contract` case mismatch.
- `check-ledger`: planted mutation was not detected (`E_CONTROL_WRONG_REASON`).
- `check-rights`: row timeout at 120s.
- `core-purity`, `core-tests`, `core-mutants`, `poison-differential` and
  `language-record`: mutation/cleanup operations encountered read-only files or
  mutations were not applied.
- `facade-imports` and `wasm-core-object`: planted control was not detected;
  the latter also reported read-only cleanup residue.
- `check-names`: package paths under `share/xkq` were outside its current
  installed-path allowlist.
- `s0-replay`: the wrong-glyph assertion failed (`video.f1.px(3,0)` was 992,
  expected 31).
- `claim-check`, `runner-output` and `identity-validate`: dependent evidence was
  unavailable after producer failures; the runner reported missing frame-tap
  source artifacts.
- `perf-throughput`: its required control did not emit the expected failure
  marker because the runtime self-test failed while trying to edit a read-only
  copied `tree-hash.sh` helper, and the wrapper treated that failure as success.

The failures and permission messages are retained in
`build/evidence/phase4-runtime-e9b43808e85a/required.log`. The immutable snapshot
uses `chmod -R a-w`; scratch copies of its files therefore inherit read-only
modes where the controls expect to plant mutations. The shared `build/check`
directory also contained stale read-only WASI replay outputs that obstructed
cleanup. These are failure causes to correct and review before proposing a new
candidate; they do not change the observed failed result. The wrong-glyph,
package-path and 120-second rights-timeout findings also remain open. No second
required-lane run is authorized by the consumed window.

## Throughput result

Exactly three approved fresh lifecycles ran. Every sample passed the guest
semantic assertions and reported the same candidate, installed package,
content, recording, expectation and profile identities. Each advanced 100004
master clocks (four-clock overshoot), observed one frame, 149 audio samples and
74 audio chunks. Timing covers create/load/advance/observe/assert/destroy; it
excludes fixture reads, package verification, file output and final report
printing.

| Sample | Elapsed ns | Master clocks / host second |
|--------|------------|-----------------------------|
| 1 | 6712000 | 14899284 |
| 2 | 6277000 | 15931814 |
| 3 | 6028000 | 16589913 |

All samples had these repeatability-observation digests:

- Progress: `ca144a13780d1cbb6012564684b641d4877a739735bc7d3710783867999b9bd1`
- Raw video: `53d6b099bf85d13db55314b7f762a1d2b0bb5c4ba83b303c3e2856cc907466b8`
- Raw audio: `6bbfbc0ab7d60c58c46159b42e79d7bae8440696b03d81358621dd6e22cd1ca7`

The host load averages recorded immediately before the samples were 29.71,
30.00 and 30.32 (five-minute 32.63; fifteen-minute 29.57–29.55). This context
may affect short host-time measurements; there was no load-based readiness gate
or retry. Logs and consumption receipts are under the ignored evidence path
above. The profile remains `candidate-not-qualified`; these rates are not a
universal performance target or hardware-accuracy evidence.

## Disposition

The runtime todo stays **pending** because the required lane failed both row
checks and its unchanged aggregate budget. Throughput evidence is separate and
does not satisfy that gate. Focused Plan 09 fixes address writable scratch
copies, stale WASI cleanup residue, installed-path expectations and the two S0
negative assertions; their focused checks pass. They were made after the bound
run and do not establish a full-lane pass. The `check-rights` timeout still has
no verified cause or approved limit change. A new full run therefore needs a
fresh clean candidate, independent review, a focused diagnosis of that timeout
and a new exact owner-approved window. No production optimization or hosted
run is authorized by this record.

## Focused runtime reduction work (2026-11-13)

The owner asked to reduce the required-lane runtime before considering another
one-shot run, and to add cheap consistency checks ahead of expensive work when
they can catch setup mistakes.

`checks/core-mutants.sh --preflight` now checks the mutation table's shape,
exact source replacements, declared core case names and vector opcode targets
without creating fixtures or compiling. The normal mutation command runs this
preflight before building; its control plants a missing replacement and proves
the preflight rejects it before builds. The full mutant row still runs each test
case independently and retains all 14 mutants plus the no-op survival control.

The row now compiles unchanged test and vector translation units once in a
private temporary directory and relinks them with each mutant's separately
built core object. This path is enabled only while mutations target `.inc`
files and shared test inputs do not include `.inc` or other `.c` files or use
path/time-sensitive predefined macros; other mutation targets use the prior
per-mutant source compilation path. No objects are kept across invocations or
candidates, and the worker cap remains four.

Focused `core-mutants` measurements were 88 seconds before and 71 seconds after
the change, with all declared failing-case sets unchanged. Host load differed
between samples, so this is directional row evidence, not a controlled
whole-lane estimate. The fast preflight and mutant row passed; the missing-source
control was rejected and the no-op mutant remained a detected survivor. No full
required-lane or throughput window ran. The 150-second idle and 240-second
loaded targets, no-retry rule and exact candidate approval requirement remain
unchanged. Rebuild the package and prepare a new candidate proposal only after
the focused checker review and rights scans pass.

## Focused follow-up (2026-11-13)

The first independent review found that `--control` could run S0 fixture
generation before its injected bad-table preflight when fixtures were missing
or stale. Commit `ced750a` moves the negative preflight control ahead of fixture
setup. A fresh-output `--control` run confirmed the bad table is rejected
before fixture generation, then the `none` mutant still survived as expected.
The focused re-review is clean; see
`04-RUNTIME-OPTIMIZATION-REVIEW.md`.

The required `check-rights.sh --history` scan passed in 32.21 seconds on the
current candidate with 422 working-tree files and 1,063 historical blobs. The
host had load 12.79 on 18 CPUs before the scan. This shows the isolated scan
completed under the existing 120-second row limit in that environment; it does
not establish the cause of the earlier in-lane timeout. No timeout or aggregate
budget changed, and the previous full-run allowance remains consumed.

The clean runtime proposal must bind the latest commit after this follow-up.
No full required-lane, throughput or hosted run occurred.

## Consumed snapshot-setup attempt (2026-11-13)

The owner authorized one required-lane attempt for the exact proposal bound to
commit `54572720be0e001641f81e2415356cec048ad155`. The attempt was consumed
during setup after 0.30 seconds: `required.log` contains
`mkdir: build/check: No such file or directory`, and no required row started.
The captured pre-run load averages were 13.49, 10.56 and 11.83 on the
18-CPU host. `consumption.tsv` records the single start and exit; this allowance
is not reusable.

Cause: the runtime snapshot linked its `build/check` path to the host checkout's
`build/check`. That path was absent, so the link was dangling when the canonical
check runner tried to wipe and recreate its output. The runner now receives a
real, empty `build/check` directory inside its disposable snapshot. Its
synthetic control simulates the wipe/recreate sequence and preserves a
pre-existing caller-owned host output marker. The focused review initially
found an unnecessary refusal when host output already existed; that guard was
removed and the strengthened control then passed review with no open findings.
The approval, snapshot, Bash 3.2 and plan controls passed locally. The
historical 319.13-second lane estimate remains above the unchanged 240-second
loaded target; this harness repair makes no new runtime qualification claim.

No row executed in this attempt, and no retry occurred. No throughput or
hosted run was authorized for this candidate. Any further required-lane attempt
needs a new clean candidate and a new exact owner approval. The full lane
remains unqualified.

## Owner-approved run after the snapshot repair (2026-11-13)

The owner approved one run for the exact clean proposal bound to commit
`9038d34eca8341323d61719d617b06bdc901224e`. That single allowance was
consumed. The canonical required lane took **397.66 seconds**, passed **41 of
42 required rows** and **41 controls**, then failed `identity-validate` because
`s0.guest_fail_verdict` was absent. The measured lane remains over both the
150-second idle and 240-second loaded ceilings. Its start load was 7.75 on 18
CPUs, so the applicable budget was idle/150 seconds. No row timed out. The run
log and one-run receipt are under
`build/evidence/phase4-runtime-9038d34eca83/`.

The slowest rows were `core-mutants` (87s), `check-rights` (50s), `core-tests`
(28s), `check-ledger` (23s), and `poison-differential` (20s). The identity
failure came from extracting the FAIL guest verdict from the deliberately
wrong-expectation replay. That rejected invocation suppresses report fields.
The successful graphics-fail replay already observes `dead`; the focused fix
now saves that report, reads it for identity, and refuses to emit a sidecar
unless it contains pass=`600d`, fail=`dead`, and report version `1`. The
focused S0 row and its negative controls passed, and the independent review
found no issues. See `04-S0-IDENTITY-FIX-REVIEW.md`.

The measured `check-rights` row was 50s in this lane. A C17 batch reader now
extracts the same historical Git blobs from one `cat-file --batch` stream;
the focused history scan passed with 426 working-tree files and 1,071
historical blobs in about 28 seconds. Its exact ROM control passed, and the
rights/ledger detector suite passed all 35 cases, including history-only
negative cases. The standalone timing did not record a comparable load sample,
so it is not a controlled savings claim and does not establish a full-lane
runtime improvement.

The source fix and rights optimization do not renew the consumed run. No
throughput or hosted window ran. The runtime todo remains pending, all row and
aggregate limits remain unchanged, and another required lane needs a new
clean, reviewed candidate plus a new exact owner approval.

## Same-run consumer build reuse (2026-11-13)

The canonical inventory now generates the source-owned S0 fixtures before
`build-relocate`. That producer configures and builds the moved-prefix C
consumer with the current L0 and S0 inputs. `consumer-ctest` verifies the
current run's passing L0/S0/relocation rows, the run ID and source-tree digest,
the exact CMake cache values, the built executables, and the imported library's
moved-prefix path before it reuses the build. A standalone `consumer-ctest`
still configures and builds its own fixtures.

The focused direct-script integration in
`build/evidence/phase4-runtime-consumer-reuse/` used the actual source-tree
digest and generated fixtures with a synthetic same-run results file; it was
not a required-lane run. It passed the relocated ASan+UBSan smoke, all 52
inventoried CTest cases, and the state-change, skip, refusal-exit, stale-receipt,
changed-cache, inventory mismatch, and wrong-prefix controls. The canonical
CTest suite reported 52/52 passing in 4.31 seconds. Standalone configure/build
and all 52 cases also passed. The history scan passed in 21 seconds across 426
working files and 1,080 historical blobs; all 35 rights/ledger detector cases
passed, and both planted rights controls were detected. A focused source review
found no remaining issues.

This removes a duplicate configure/build boundary from the CTest row, while
moving fixture generation into `build-relocate`. It does **not** yet establish
aggregate savings or qualify the required lane; a later approved lane must
measure the changed row split and total. No full lane, throughput window or
hosted run occurred. The 150-second idle and 240-second loaded limits and
one-run approval rule are unchanged; the runtime todo remains pending.

## Narrow ledger hash control (2026-11-13)

The ledger control previously copied the whole enforcement set and reran the
complete ledger check after changing one byte in `fixtures/l0/good.xkqr`. It
now builds a minimal temporary Git repo with that real fixture and its real
ledger row, flips one byte, and invokes the real checker. The control still
requires exactly one `ledger.hash` finding and exit 1. The positive checker is
unchanged: it validated all 19 rows and still runs each generated row twice
with its row-specific ID/path mapping.

Focused timings in `build/evidence/phase4-runtime-ledger-control/` were 11.32s
for the standalone positive check and 0.35s for the narrowed control. The
previous canonical lane measured 23s for the combined ledger row/control on a
different run; these are directional observations, not a controlled savings
claim. Bash syntax, inventory, Bash 3.2 compatibility, the exact ledger hash
control, all 35 rights/ledger detector cases and their planted-nothing control
passed. The rights-history scan passed four times across 426 working files and
1,088 historical blobs, ranging from 20.28s to 40.99s (with intermediate runs
at 28.11s and 33.44s). Its planted ROM control still produced exactly one
`rights.rom-header` finding.

No required lane or throughput run occurred. The previous required-lane
allowance remains consumed, all 150/240-second limits and row controls remain
unchanged, and the profile is still unqualified. This narrows the targeted
hash control but does not establish aggregate runtime savings; decide whether
another exact proposal is worthwhile only after reviewing the updated clean
candidate.

## RUN-05 WASI replay re-run (2026-12-01)

The native/WASI replay re-run authorised by Q4 of `docs/decisions/phase4-owner-batch-2026-12-01.md` passed on
2026-12-01. Its evidence file is `build/evidence/phase04-wasi-replay/run.2w6ORD/evidence/evidence.tsv`, retained
outside `build/check` so a lane wipe cannot remove it.

- Source: `source_commit` dfbb9e5667cd81576626d6b59c69542022825261, `source_tree_sha256`
  f3ca831bdb1392aef64b6511ce4c27e009003660dcde44504bd9654f0c29021e (both from that file).
- Toolchains: native AppleClang 21.0.0.21000101; WASI Clang 20.1.8 from the pinned local SDK; wasmtime 50.0.1;
  fuel 1000000000, 30s guest timeout, 64 MiB memory cap; profile `s0-ntsc-lorom`, seed `0123456789abcdef`.
- Both runs exited 0 (`native_exit_status=0`, `wasi_exit_status=0`). The four native/WASI digest pairs
  (`progress.tsv`, `video.raw`, `audio.s16le`, `streams.tsv`) are equal. Replay digests:
  `replay_digest.progress=ca144a13780d1cbb6012564684b641d4877a739735bc7d3710783867999b9bd1`,
  `replay_digest.video=53d6b099bf85d13db55314b7f762a1d2b0bb5c4ba83b303c3e2856cc907466b8`,
  `replay_digest.audio=6bbfbc0ab7d60c58c46159b42e79d7bae8440696b03d81358621dd6e22cd1ca7`.
- Result: RUN-05 = verified, `determinism_control_only`. This is a determinism control for one recording; it is
  not a full-lane, throughput, hosted, browser or hardware claim.
- An earlier attempt failed precondition validation: Finder `.DS_Store` files inside the git-ignored
  `.tools/wasi-sdk-27.0` tree broke the pinned manifest check. As stated by the owner request, they were deleted
  and the four SDK directories were made read-only so Finder cannot recreate them. This task did not re-run the
  replay or alter the SDK tree.
- This supersedes the earlier note that the retained evidence file was missing and no replay re-run was
  authorised, for RUN-05 only. Q4 authorised the RUN-05 re-run only; it granted no required-lane, throughput or
  hosted window.

## Consumed required-lane window at c7e1097b78e0 (2026-12-01)

- The one owner-approved required-lane window ("yes i approve", 2026-12-01) ran at candidate c7e1097b78e0: run `20261201T221355Z-22343`, tree `8ff458d74b6b6c0e`, approval_sha256 `392f4b2c9d682ad816fe4c216e83147f110b736fe7efc12c814320ac3d87727f`.
- Wall 83.19 s at load average 42.85 on 18 CPUs (loaded mode, ceiling 240, budget verdict ok). 42/42 required rows PASS, 42 controls PASS, identity_exit=0.
- Final verdict FAIL, exit 3 (consumption row `required 1/1 exit=3,budget_exit=1,identity_exit=0`), solely from `RECONCILE E_ORPHAN` for ci-workflow.sh, installed-runner.sh and package-manifest.sh: scripts no inventory row referenced.
- The same three orphans were already present in the earlier 9038d34 lane log, so this was a latent inventory defect, not a row or scheduler fault, and the required lane could never have ended PASS before this fix.
- The window is consumed (consumption.tsv) and must not be retried or reused. Post-run cleanup printed two harmless `rm: Directory not empty` warnings for the snapshot under `.runtime-lock`.
- Fix (quick 261201-nzm): three scheduled rows (package-manifest, installed-runner, ci-workflow) added; the required lane is still exactly 42 rows and no timeout or target changed. `scripts/tests/lane-accounting.sh` was added as a no-execution preflight. The tracked change moves the candidate, so a new candidate must be frozen.
- Not a qualification: a passing required lane is still required; the 150/240-second targets and all timeouts are unchanged; the 83.19 s figure measures one failed-verdict run under load, not qualification. No throughput or hosted run occurred, and any new window needs its own one-line yes on the re-frozen candidate.

## Consumed required-lane and throughput windows at 5278d4bd54dc (2026-12-01)

Both windows below were run by the owner-approved agent on one local machine under host load. They are consumed and
must not be retried or reused. Exact receipts are in ignored local evidence under
`build/evidence/phase4-runtime-5278d4bd54dc/` (`approval.tsv`, `consumption.tsv`, `required.log`, `run-required.out`,
`run-throughput.out`, `throughput-1..3.log`, `host-throughput-1..3.txt`, `uptime.before`).

### 1. Bound candidate and approval

- Commit `5278d4bd54dc6c2a3c55052152196b1a9ba59c5a`; source tree `7ea63574cb2de5894fa2bbd39b948d267e48b68028c69fa1b61bf6cf3eb3b330`.
- Package manifest `3573d80fac7021b0eb3235ce4bd55ca0754f7df11eea7ef9e830f436d310b9a4`; runner `059dcf4d543a678eeb2918410a27d2a1de7b909553c2b3f3d2e7ba75ae6e2d8a`; source identity `12df656cb10bd819a7b893c8161e06cd8ab1a0dbae5aae73b923aa80ce379da8`.
- Owner reply "yes approve", recorded 2026-12-01T22:26:00Z. Scope as recorded:
  `owner-approved-one-local-required-lane-run-and-three-throughput-samples-for-candidate-5278d4bd54dc-as-proposed-by-agent-no-hosted-run`.
  `required_runs=1`, `throughput_runs=3`, `hosted_runs=0`, `throughput_warmups=0`, 60 s per sample and 180 s total,
  stop on first failure, no retry. Build-job cap 8 (`max_build_jobs=8`, `docs/decisions/phase4-build-cap-2026-12-01.md`), default workers 4.
- Host/toolchain: macOS 26.6.2, arm64 Mac17,9, 18 CPUs; AppleClang 21.0.0.21000101; CMake 4.4.3; `idle_limit_seconds=150`, `loaded_limit_seconds=240`.

### 2. Required-lane window

- Command `/bin/bash scripts/check.sh --lane required --require-clean`. Result:
  `CHECK RESULT: PASS (42/42 required, 42 controls, lane=required) run=20261201T222625Z-61695`.
- Wall time 98.17 s (user 115.15 s, sys 163.41 s). Start load averages 31.24 28.35 28.38 on 18 CPUs.
  `BUDGET plan=03-14 real=98.17 load1=31.24 ncpu=18 mode=loaded ceiling=240 verdict=ok`.
- Slowest rows: check-rights 44 s, checker-selftest 29 s, core-tests 21 s, poison-differential 21 s, identity-determinism 17 s.
- Consumption row `required 1/1 exit=0,budget_exit=0,identity_exit=0`. The window is consumed.
- For comparison, the 9038d34 serial measurement was 397.66 s at load1 7.75 (idle classification, failed verdict). The load,
  scheduler, build-job cap and candidate all differed, so this is a record of two results, not a causal claim about the scheduler.

### 3. Earlier window at c7e1097b78e0

The previous window (section "Consumed required-lane window at c7e1097b78e0") took 83.19 s with all 42 rows and
42 controls passing but ended FAIL from the latent `RECONCILE E_ORPHAN` defect fixed in 5278d4b (quick 261201-nzm).
That section is unchanged. This window is the first required-lane run whose final verdict is PASS.

### 4. Throughput window (installed runner, three fresh invocations)

Sample order is the per-sample log order. Each sample: 100,004 master clocks executed (requested 100000, overshoot 4),
1 frame, 149 audio samples, 74 audio chunks, guest verdict `600d`, failure bits `0000`, all semantic and identity assertions OK.

| Sample | Host elapsed | Master clocks / host second | One-minute load before |
|--------|--------------|-----------------------------|------------------------|
| 1 | 3,934,000 ns | 25,420,437 | 17.61 |
| 2 | 3,219,000 ns | 31,066,790 | 17.32 |
| 3 | 3,377,000 ns | 29,613,266 | 16.65 |

Progress, raw-video and raw-audio repeatability digests are equal across all samples and equal to the earlier
observations (progress `ca144a13780d1cbb6012564684b641d4877a739735bc7d3710783867999b9bd1`, video
`53d6b099bf85d13db55314b7f762a1d2b0bb5c4ba83b303c3e2856cc907466b8`, audio
`6bbfbc0ab7d60c58c46159b42e79d7bae8440696b03d81358621dd6e22cd1ca7`). Consumption rows 1/3, 2/3 and 3/3 pass, then `3/3 complete`.
These are installed-runner measurements of one identified diagnostic profile (`s0-ntsc-lorom`) on one host under load.

### 5. Stale lock note

The first throughput command was refused with `runtime.concurrent-or-locked` before it started, so nothing was consumed.
Cause: Finder had written a `.DS_Store` into the leftover `.runtime-lock` directory. The directory held nothing else and
no process owned it, so it was removed by hand and the command was re-issued under the same approval.

### 6. Recurring environment hazard

Finder `.DS_Store` files have now broken a precondition in three places: `.tools/` (RUN-05 SDK manifest, earlier on 2026-12-01),
`build/evidence/`, and `.runtime-lock`. Recommend closing Finder windows on the repository (and optionally changing the owner's
own Finder setting) before any window.

### 7. What this does and does not show

- The loaded-mode 240 s ceiling is met by a passing lane (98.17 s, verdict ok). The host was loaded (mode=loaded), so the
  idle 150 s target was not at issue; it is neither claimed met nor measured on an idle host.
- No target, row timeout, row, control or mutant changed. (`checks/lane-budget.tsv` gained 04-08..04-10 plan rows with the
  same 150/240 values since 9038d34; no existing value changed.)
- Local evidence from one machine under load. No hardware-accuracy, hosted CI, browser, release or ABI claim. The profile
  remains unqualified. Hosted CI (FND-05, FND-06) remains unevidenced; a local pass does not substitute for a hosted run.
- The installed package for this candidate (manifest `3573d80f...`) is later than the one sealed in 04-HANDOFF (`e576d86c...`);
  the handoff is re-sealed once the candidate stops moving.

## Hosted run result at 0d373547c6ac (2026-12-01)

- Run 46765782584 (attempt 1, `workflow_dispatch`) concluded failure.
- The step `Install the pinned LLVM 21 bottle` failed after 3 s with the observed
  message `Invalid tap name: '/users'`: the formula checksum printed `llvm@21.rb: OK`, then `Invalid tap name: '/users'` 0.87 s later; no bottle checksum line appeared, so the bottle was not reached. The failing command is not named in the log (`brew --cache --force-bottle` with a path is most likely, `brew install --force-bottle --formula` with a path possible; neither confirmed).
  The required lane never started.
- No hosted lane wall time was measured; the 150/240-second targets have no hosted
  verdict. `hosted_consumed=yes`; the run was not rerun.
- Details: [`04-CI-REVIEW.md`](04-CI-REVIEW.md) and
  `docs/decisions/phase4-runtime-windows.md`.

## Hosted run result 2 at 0866d9e253dc (2026-12-01)

- Run 46772683523 (attempt 1, `workflow_dispatch`, window 2) concluded failure.
- The step `Install the pinned LLVM 21 bottle` failed after about 24 s with
  `ENV: pinned LLVM installation exceeds 4 GiB`, after the install itself had
  succeeded: the size was measured with a symlink-following `du` (5,221,488 KB)
  against real usage of 1,598,436 KB. The Wasmtime step, toolchain validation and
  the lane were skipped.
- No hosted lane wall time was measured; the 150/240-second targets have no hosted
  verdict. `hosted_consumed=yes`; the run was not rerun.
- Details: [`04-CI-REVIEW.md`](04-CI-REVIEW.md) and
  `docs/decisions/phase4-runtime-windows.md`.

## Hosted run result 3 at fe75ff4a1ff2 (2026-12-02)

- Run 46786464626 (attempt 1, `workflow_dispatch`, window 3) concluded failure.
- The required lane passed on the hosted runner: 42/42 required rows and 42 controls
  in 73 s (one sample on a 5-CPU runner; a measurement against the unchanged
  150/240-second targets, not a closure of FND-05 or FND-06).
- `Collect required evidence` failed in under 1 s (`ci.evidence.copy-environment`:
  a file copied onto itself) and the retained artifact has no run identity, so the
  repo's `--evidence-check` refuses with `ci.evidence.source-tree`. The hosted
  evidence is incomplete. `hosted_consumed=yes`; the run was not rerun.
- Details: [`04-CI-REVIEW.md`](04-CI-REVIEW.md) and
  `docs/decisions/phase4-runtime-windows.md`.


> Note (2026-12-02): the S0 profile hash quoted in this record (`5271a745...`) is historical. The APU labels were revised by `docs/decisions/G4-profile-revision-apu-labels.md`; this record stays valid for what it was.
