---
phase: 01-executable-foundations-and-language-tracer
plan: 13
subsystem: language-decision-evidence
tags: [language-decision, pre-registered-thresholds, measured-lane, libfuturo-gate-2a, c17-baseline]

requires:
  - phase: 01-executable-foundations-and-language-tracer
    provides: canonical runner and inventory (01-03), C17 skeleton and relocated consumer (01-04), alloc-injection (01-08), identity record (01-12), G1 record (docs/decisions/G1-toolchain.md)
provides:
  - LANGUAGE-DECISION.md with sections (a) to (g) and Judgement, thresholds T1..T8 pinned to thresholds_commit, C17 column measured
  - checks/language-record.sh, required row language-record (26th required row)
  - checks/measure-tracer.sh --impl c|rust, measured row measure-tracer
  - scripts/libfuturo-spike.sh (--impl c --route imported), scratch-clone gate 2a with the owner-checkout guard
affects: [01-14, 01-15, 01-16, 01-17]

tech-stack:
  added: []
  patterns:
    - "Pre-registration by git history: the record's thresholds section must equal its text at thresholds_commit, and every measured cell must have been pending at that commit"
    - "Measurement rows bind themselves to the tree they measured (source_tree_sha256, worktree, core_impl) because the measured lane runs no identity-validate"
    - "A guard that cannot tell this script from another actor is never accepted as a pass; the run is repeated"

key-files:
  created:
    - .planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md
    - checks/language-record.sh
    - checks/measure-tracer.sh
    - scripts/libfuturo-spike.sh
  modified:
    - checks/inventory.tsv

key-decisions:
  - "No language is chosen or implied: recommended=pending, confidence=pending, status=proposed; G2 stays with the owner at plan 01-17"
  - "The hook for libfuturo registers its probe with a plain add_test, not add_required_consumer_test, because the latter would add to libfuturo's required-test manifest that its own check compares against a fixed list"
  - "Skeleton LOC for C counts the core header with the .c files (447 non-comment lines, 558 raw); the Rust column uses .rs files only, same comment-stripping method"
  - "A first spike run that tripped the owner-checkout guard on someone else's concurrent commit was discarded and repeated; the guard was not relaxed"

patterns-established:
  - "language-record --control runs five planted mutations (moved threshold, missing section, passed criterion 5, bad status, filled cell at the thresholds commit), each through the real check, and ends with the row's control token"

requirements-completed: [FND-08]

duration: ~25min
completed: 2026-11-09
status: complete
actuals:
  tokens: 13600
  tasks: 3
  commits: 6
commits: 6
plan_head_before: b85df7fcd198486984099643bd69de8c74df4d5c
plan_head_after: e255749d5e7f45cb2e1d1be5b7f01a2cd4613c64
---

# Phase 1 Plan 13: Language decision record and C17 column Summary

**A one-page language decision record whose flip thresholds are fixed in git history before any measurement, with the C17 column measured on the real slice and the C17 libfuturo build-hook baseline run in a scratch clone; no language is chosen.**

## Accomplishments

- **Task 1 (tracer; commits 59548e9, 27d3c8b).** `LANGUAGE-DECISION.md` has the headings (a) Verdict, (b) Gate criteria, (c) Measured comparison, (d) Not proven, (e) Flip triggers (pre-registered), (f) Reversal cost by phase, (g) Build-system consequence and Judgement, in that order, with no weighted score. Section (e) holds the rule exactly as the plan states it: baseline Rust (advisory), triggers T1..T8, "No trigger fires" stays Rust, criterion 5 and toolchain cost are not triggers. Criterion 5 reads `deferred to Phase 4 per D-08` with the Phase 1 evidence labelled as measured. (g) carries the time-boxed `dual_core_exception=` line. The scaffold was committed alone (59548e923cdefc7447928ef8d3242711475c6786, every (b) and (c) cell `pending`), then `thresholds_commit=` was set to that hash. `checks/language-record.sh` checks structure, status, criterion 5, the 40-hex reachable thresholds commit, byte equality of (e) with its text at that commit, all (c) cells pending at that commit, and a dated `owner_decision=` for `status=confirmed`. `--control` plants five mutations and each is detected with its own token before ending in `record.thresholds-changed`. Registered as required row `language-record` before `claim-lint` (timeout 30; it takes 1 s).
- **Task 2 (commits 1b9b3dd, 65a0390).** `checks/measure-tracer.sh --impl c|rust` writes `measure-IMPL.tsv` with the `source_tree_sha256`, `worktree` and `core_impl` binding rows, then one `metric value unit method` row per (c) metric plus machine rows; `measure.tree-changed` and `measure.impl-mismatch` refusals; it exports `XKQ_CORE_IMPL` and, for rust, sets `CARGO_TARGET_DIR` and sources `scripts/lib/rust-env.sh` (exit 2 naming `scripts/bootstrap-rust.sh` when absent, verified). Registered as measured row `measure-tracer` (timeout 900). It ran via `scripts/check.sh --lane measured` on the clean committed tree and its C17 values were transcribed into the record with the tree hash cited.
- **Task 3 (commit d1f8922, record edit e255749).** `scripts/libfuturo-spike.sh --impl c --route imported` fingerprints the owner's libfuturo checkout, builds the relocated prefix into a fresh temp CHECK_OUT, clones libfuturo with `git clone --local` into a temp dir, appends the hook (7 CMake lines) and a 17-line probe there only, runs libfuturo's own `scripts/check.sh`, writes `build/spike/libfuturo-c-imported.txt` and re-fingerprints from an EXIT trap on every path. The scratch clone is deleted. Rust routes are not implemented here (exit 2; plan 01-16).

## Measured values (C17 column)

Transcribed from `build/check/work/measure-c.tsv` (commit `1b9b3dd934f67c475bb46f845ae8bfe5f2a2de9d`, `source_tree_sha256=4772942dcf7cf909c88675e1456b43f16667beac5d90e962cb157a72c1b059a2`, `worktree=clean`, `core_impl=c`; macOS arm64, 18 CPUs, load average 6.35 at the start and 7.30 at the end):

| Metric | C17 |
|--------|-----|
| skeleton LOC | 447 (3 files, 558 raw lines) |
| clean build s | 0.49 (median of 3: 0.49 0.48 0.49) |
| incremental build s | 0.07 (median of 3: 0.12 0.07 0.07) |
| check.sh required wall s | 66.44 (one sample, 26/26 required, 26 controls) |
| staticlib bytes | 7864 |
| sanitizer coverage | ASan and UBSan, library 33 and consumer 38 runtime references; LSan and MSan unsupported on macOS |
| toolchain download, unpacked, install | 0, 0, 0 (preinstalled Apple clang, CMake; llvm@21 preinstalled for wasm) |
| steps to a wasm build | 2 (clang --target=wasm32, llvm-nm -u) |
| wasm32 core object undefined symbols | none |
| non-prefixed global symbols | 0 |
| consumer edits needed | 0 (baseline) |

`MEASURE required_lane_wall_s=66.44` (full required lane, 26 rows with controls, one sample under load average 6 to 7.3). Later timeout and CI budgets should cite this and the row margins below, not the single sample as a benchmark.

Gate 2a C17 baseline (`build/spike/libfuturo-c-imported.txt`, second run): 7 CMake lines added to libfuturo, 17-line C probe, 0 new network fetches, `libfuturo_check_exit=0`, `route_built=yes`, `hook_probe_ctest_exit=0`, `wall_s=281.3` (load 9.19 to 11.66, one sample), `owner_head_before` = `owner_head_after` = `baab31d90b54c27572df16ff0fd2354978db5710`, `owner_checkout_unchanged=yes`. libfuturo's ctest ran 42 of 42 tests including the two hook tests.

## Verification

- `scripts/check.sh --lane required --require-clean` on the final committed tree: `CHECK RESULT: PASS (26/26 required, 26 controls, lane=required)`; language-record 1 s of 30 s; identity-determinism 13 s, checker-selftest 11 s (machine load about 6 to 12 during the run).
- `scripts/check.sh --lane measured`: `PASS measure-tracer 69s` (timeout 900).
- `checks/language-record.sh` passes; `--control` prints five `CONTROL ... detected` lines and exits 1 with `FAIL-REASON: record.thresholds-changed`.
- `git show 59548e9:...LANGUAGE-DECISION.md` has every (c) cell `pending`; the (e) section is unchanged since.
- `git rev-parse HEAD` in the owner's libfuturo checkout after the task equals `owner_head_before` of the accepted run. Nothing was committed or pushed there; the scratch clone and temp dirs are gone.
- `checks/inventory-lint.sh` and `checks/bash32-compat.sh` pass with the new scripts.

## Deviations from Plan

### Interpretation and findings

**1. [Interpretation] Libfuturo hook registers with plain `add_test`.** The plan allows "libfuturo's own required-consumer test helper if one exists, else a plain add_test". The helper exists (`add_required_consumer_test`), but it appends to libfuturo's required-test and required-target manifests, which `scripts/check.sh` there compares against a fixed canonical list (exit 3 on a difference). The hook therefore uses two plain `add_test` entries (build the probe target, run it) with a DEPENDS property. libfuturo's ctest ran them and its canonical command still exited 0.

**2. [Interpretation] `core_impl` detection and row order.** The plan lists the three binding rows first. Because `core_impl` is known only after the first build, `measure-tracer` collects metrics in a temp file and writes the final file once at the end (binding rows first); a failed run leaves no stale `measure-IMPL.tsv`.

**3. [Finding, not fixed] The first gate 2a run tripped the owner-checkout guard.** While it ran (about 4.5 minutes) someone else committed in `/Users/jon/projects/libfuturo` (HEAD moved from `f5635a0` to `baab31d`, 18:21:48 -0500, "docs(02): capture browser host decisions"; the status fingerprint was equal). The guard did its job and reported `owner_checkout_unchanged=no` with exit 1; that run was not used as evidence and the script was repeated unchanged apart from added diagnosis keys (`owner_head_moved`, `owner_status_changed`, `owner_commits_during_run`, written only on a trip). The guard cannot distinguish this script from another person or session working in the checkout, so a long run in an actively used checkout can collide; a trip is never accepted. The second run was clean.

**4. [Rule 3 - Blocking] Could not persist the per-plan commit ledger.** The sandbox refuses compound git commands, so the ledger file under the git dir was not written. `plan_head_before` is the base commit named in the dispatch (`b85df7f...`), verified at start with `git rev-parse HEAD`; `commits` is `git rev-list --count` from it to HEAD (6) before this SUMMARY was committed.

**5. [Interpretation] Per-run `findings=` keys for plan 01-16.** The C spike also writes `toolchain_required=none`, `toolchain_declined=no`, `route_built=` and `findings=none|gate2a-built-check-failed|gate2a-build-failed|gate2a-unmeasured` so the same keys exist for the Rust routes.

No locked decision changed. No auto-fix attempts were needed beyond the discarded run.

## Not proven / limits

- The Rust column, the Rust spike routes and the verdict are not in this plan; `recommended`, `confidence` and the Rust cells stay `pending`. `--impl rust` of `measure-tracer.sh` and the Rust routes of the spike are written to the plan's contract but untested here (no Rust toolchain, plan 01-14 acquires it); only the exit-2 absent-helper path was exercised.
- STACK criterion 5 is deferred to Phase 4; the only Phase 1 wasm evidence is the C core's wasm32 object with `llvm-nm -u` empty.
- The timings are single-machine facts under load (load average 6 to 12 on 18 CPUs); the wall times are single samples. The build times are medians of 3 and are so small (0.49 s, 0.07 s) that they will not separate the columns on their own.
- Gate 2a evidence covers the build hook only; adapter behaviour is Phase 5.

## New names added (not registered; no registry row edited)

- Check ids: `language-record` (required), `measure-tracer` (measured).
- Tokens: `record.structure`, `record.status`, `record.criterion5`, `record.thresholds-changed`, `record.measured-before-thresholds`, `record.unconfirmed`, `record.control-undetected`, `measure.tree-changed`, `measure.impl-mismatch`, `measure.step-failed`, `spike.owner-checkout-changed`, `spike.prefix`.
- Flags: `language-record.sh --record PATH`, `--control`; `measure-tracer.sh --impl c|rust`; `libfuturo-spike.sh --impl --route --prefix --libfuturo --timeout-s`.
- Files: `build/check/work/measure-IMPL.tsv`, `build/spike/libfuturo-IMPL-ROUTE.txt` and `.log`. Record keys: `recommended`, `confidence`, `status`, `owner_line`, `g1`, `thresholds_commit`, `dual_core_exception`, `measure_c.*`.
- Scratch-clone hook names: CMake target `xkq_probe`, ctest names `xkq_build_probe` and `xkq_probe` (scratch clone only).
- Spike output keys beyond the plan: `prefix_source`, `cmake_lines_removed`, `probe_c_lines`, `route_built`, `hook_probe_ctest_exit`, `findings`, `note`, `machine_load_start`, `machine_load_end`, `owner_head_moved`, `owner_status_changed`, `owner_commits_during_run`.
- Measure metric names: `skeleton_loc`, `clean_build_s`, `incremental_build_s`, `staticlib_bytes`, `nonprefixed_global_symbols`, `check_required_wall_s`, `sanitizer_coverage`, `toolchain_download_mb`, `toolchain_unpacked_mb`, `toolchain_install_s`, `wasm32_core_undefined_symbols`, `steps_to_wasm_build`, `libfuturo_hook_cmake_lines`, `libfuturo_new_network_fetches`, `libfuturo_hash_pin`, `consumer_edits_needed`, `machine_cpus`, `machine_load_avg_start`, `machine_load_avg_end`.

## Known Stubs

None. The `pending` cells in the Rust column and `recommended=pending`, `confidence=pending` are intentional placeholders owned by plans 01-14 to 01-16; the language-record check keeps the (c) table honest about them.

## Threat Flags

None beyond the plan's threat model. T-01-30 (read-only `git clone --local`, owner HEAD and status fingerprinted before and after, failure token on any change, nothing pushed) was exercised, including a real guard trip. T-01-31 (thresholds pinned to a commit and compared) is enforced by the required row and its control. T-01-32 (libfuturo's own pinned fetch inside a deleted scratch clone) was accepted as planned.

## Self-Check: PASSED

- FOUND: LANGUAGE-DECISION.md, checks/language-record.sh, checks/measure-tracer.sh, scripts/libfuturo-spike.sh, checks/inventory.tsv rows
- FOUND commits: 59548e9, 27d3c8b, 1b9b3dd, 65a0390, d1f8922, e255749 (ancestors of HEAD)
- STATE.md and ROADMAP.md were not modified; `build/` removed.
