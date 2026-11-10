---
phase: 01-executable-foundations-and-language-tracer
plan: 16
subsystem: language-decision-evidence
tags: [language-decision, gate-2a, rust, libfuturo, thresholds, evaluator, measured-lane, nm]

requires:
  - phase: 01-executable-foundations-and-language-tracer
    provides: G1 record and pinned toolchain (01-02, 01-14), language record with pre-registered thresholds and the C17 column (01-13), Rust skeleton, equivalence and purity rows (01-14, 01-15)
provides:
  - scripts/libfuturo-spike.sh --impl rust --route imported|corrosion, both run clean against libfuturo's own canonical command in a scratch clone
  - checks/language-record.sh threshold evaluator (T1..T8), --control-verdict, tokens record.pending-cells, record.verdict-inconsistent, record.confidence-cap, record.unevaluated-unnamed
  - measured-lane row measure-tracer-rust and the Rust column of LANGUAGE-DECISION.md (c)
  - the proposed verdict, recommended=C17, confidence=low, status=proposed, evidence_complete=yes
affects: [01-17]

tech-stack:
  added: []
  patterns:
    - "The verdict is computed, not written: the evaluator reads (b), (c) and (a) and fails the record when recommended= disagrees without override_reason="
    - "A cell that cannot be measured says so in words that make the evaluator report the trigger unevaluated, never a silent pass"
    - "A spike run that trips the owner-checkout guard is discarded and repeated, never accepted"

key-files:
  created: []
  modified:
    - scripts/libfuturo-spike.sh
    - checks/language-record.sh
    - checks/measure-tracer.sh
    - checks/rust-purity.sh
    - checks/inventory.tsv
    - .planning/phases/01-executable-foundations-and-language-tracer/LANGUAGE-DECISION.md

key-decisions:
  - "No language is chosen or confirmed: the verdict box says recommended=C17 confidence=low status=proposed, computed by the pre-registered rule; gate G2 stays with the owner at plan 01-17"
  - "Criterion 1 is recorded as fail for Rust because the full required lane under XKQ_CORE_IMPL=rust is 24/26 and the criterion says 'with the required result inventory passing'; this is the one judgement call in the plan and it decides T1 (see Deviations)"
  - "The imported route is the cleanest gate 2a route (0 new fetches, 15 lines) over corrosion (11 lines, 1 pinned fetch); both are far under the 60-line threshold"

patterns-established:
  - "Evaluator output is one THRESHOLDS line: triggered, unevaluated, findings, recommendation"

requirements-completed: [FND-08]

duration: ~2h
completed: 2026-11-09
status: complete
actuals:
  tokens: 90000
  tasks: 2
  commits: 4
commits: 4
plan_head_before: 81b3e9116906b7cd9290230baf1b442b61f59934
plan_head_after: da1e28c0311a63db4d93bb4abbc2bdc78cc30218
---

# Phase 1 Plan 16: Gate 2a for Rust, the Rust measured column and the proposed verdict Summary

**Both Rust routes pass libfuturo's own relocated-consumer check in a scratch clone, and the pre-registered rule now computes the proposed verdict from the measured record: recommended=C17, confidence=low, status=proposed, because the Rust build does not pass two of the 26 required rows. No language is chosen; G2 is the owner's at plan 01-17.**

## Accomplishments

### Task 1 (tracer; commit 4087d4a): gate 2a Rust routes

- `scripts/libfuturo-spike.sh` gained `--impl rust --route imported` and `--route corrosion`, both applied only inside a scratch `git clone --local` of libfuturo, both with the pinned repo-local toolchain from `scripts/lib/rust-env.sh` (absolute homes, `RUSTUP_TOOLCHAIN=1.99.1`, `RUSTUP_AUTO_INSTALL=0`), cargo always `--locked --offline` with an absolute `--target-dir` outside `rs/`.
  - Imported: an `add_custom_command` runs cargo on this repo's `rs/` and an IMPORTED STATIC target wraps the staticlib plus `include/`; the same create/destroy probe as the C baseline links it.
  - Corrosion: `FetchContent_Declare(Corrosion ... GIT_TAG 1499b14e4906a2890f5cee1547c8848db261753d)`, the 40-hex commit of the v0.6.1 tag (lightweight tag, resolved once with `git ls-remote` and written literally), then `corrosion_import_crate(... CRATES xkq-facade FROZEN)`.
  - Every path writes `toolchain_required=` and `toolchain_declined=` (computed against the G1 record), the owner-checkout fingerprint (EXIT trap), `measured=`, `route_built=` (decided after the hook ctest) and the `findings=` key.
- Results (both from the accepted runs; `owner_checkout_unchanged=yes`, `libfuturo_check_exit=0`, libfuturo ctest 42 of 42 including the two hook tests, `route_built=yes`, `findings=none`, `toolchain_declined=no`):

| route | CMake lines added | new fetches | hash pin | wall s (one sample, load) |
|-------|-------------------|-------------|----------|---------------------------|
| imported | 15 | 0 | staticlib sha256 5dcc1564...cbd65 (6165336 bytes) | 295.6 (17.4 to 12.4) |
| corrosion | 11 | 1, corrosion@1499b14e... | commit pin | 282.0 (10.7 to 12.8) |

  Toolchain needed by either route: `rust-1.99.1,cargo,rust-std-host`, all inside the G1 acceptance. The criterion 2 Rust cell reads `pass (imported)`; no veto, no finding. Both routes were prototyped first in a scratch mini-project outside the repo (including under `env -i`) and neither created `rs/target`.
- **Guard history, stated honestly:** the imported route took two runs. The first tripped `spike.owner-checkout-changed`: someone else made two commits in `/Users/jon/projects/libfuturo` while it ran (HEAD 2dc7be9 to ad84ba5, status fingerprint changed); that run was kept only as a diagnosis copy and not used, and the guard was not relaxed. The second run and the single corrosion run were clean (HEAD ad84ba5 before and after). The owner's checkout is actively used (it was at 46ba5b9 when this plan finished); nothing was committed, pushed or edited there by this plan.
- Tracer gate: auto mode is on, so `<verify>` was re-run end to end after the commit and passed before expansion.

### Task 2 (commits 45129da, 193316c, da1e28c): evaluator, Rust column, verdict

- `checks/language-record.sh` evaluates T1..T8 exactly as section (e) states (section (e) is byte-unchanged and still pinned to `thresholds_commit`). It prints `THRESHOLDS triggered=LIST unevaluated=LIST findings=LIST recommendation=C17|Rust`, prints `THRESHOLDS not-evaluated pending=CELL,...` while cells are pending and `evidence_complete=yes` is absent, fails `record.pending-cells` after that, fails `record.verdict-inconsistent` when `recommended=` differs from the evaluation without `override_reason=`, enforces the confidence cap (unevaluated forces low, any `gate2a-*` finding caps at medium) and requires each unevaluated trigger to be named in the Judgement. `--control-verdict` flips `recommended=` in a temp copy and exits 1 with `FAIL-REASON: record.verdict-inconsistent`.
- Acceptance probes on temp copies, all as specified: a pending (c) cell plus `evidence_complete=yes` gives `FAIL-REASON: record.pending-cells`; without it, `THRESHOLDS not-evaluated pending=c.staticlib-bytes.Rust`; a `finding: no route built ...` criterion 2 cell leaves T2 out of `triggered=` and puts `gate2a-build-failed` in `findings=`; the `fail: no route exists without a declined toolchain ...` cell puts T2 in `triggered=` with `recommendation=C17`; a synthetic criterion 1 `pass` gives recommendation Rust and then fails `record.verdict-inconsistent` against the written C17.
- Row `measure-tracer-rust` (measured lane, rung L0, timeout 1200, no-control text as the plan states) is registered; `scripts/check.sh --lane measured` passed 2/2 on commit 193316c (`measure-tracer` 68 s, `measure-tracer-rust` 65 s) and its values are transcribed into (c) with `source_tree_sha256=f66da7ec...c27b`, `worktree=dirty` (only the untracked orchestrator file `.planning/state.json`, disclosed in the record), `core_impl=rust`. The same run re-measured C17 on the same tree and reproduced it.
- Rust column values: skeleton LOC 714 (1.60x), clean build 0.53 s, incremental 0.20 s, staticlib 6165336 bytes (784x), 1167 non-prefixed global symbols (C17 0), sanitizer coverage on the consumer only, 4 undefined names in the wasm32v1-none core rlib, hook 15 lines and 0 new fetches. Criterion 4 Rust is `pass` from the G1 record (with its delegated-reply caveat quoted); criterion 3 stays `pass`.
- **Evaluation:** `THRESHOLDS triggered=T1 unevaluated=T7 findings=none recommendation=C17`. Verdict box: `recommended=C17`, `confidence=low`, `status=proposed`, owner line unchanged, `evidence_complete=yes` (written last). Judgement, (d), (f), (g) rewritten; Judgement names T7 as unevaluated and states the sensitivity of T1.
- Final checks: `scripts/check.sh --lane required` ends `CHECK RESULT: PASS (26/26 required, 26 controls, lane=required)`; `scripts/check.sh --lane tracer-rust` passes 4/4; `language-record --control` and `--control-verdict` both exit 1 with their tokens.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Plan 01-15's non-prefixed and undefined symbol counts were undercounts.**
- **Found during:** Task 2, diagnosing why the Rust required lane failed (check-names reported `nm failed on the library`).
- **Issue:** Apple `nm` (LLVM 21) errors on 23 of the 377 members of the Rust archive that rustc 1.99.1 (LLVM 23) built and silently lists only the rest. The 153 non-prefixed and 204 undefined figures in the record were therefore wrong; with `nm --no-llvm-bc` the same archive has 1175 global defined symbols, 1167 non-prefixed (819 Rust-mangled, 348 other) and 9 undefined names. The C17 count stays 0.
- **Fix:** `--no-llvm-bc` in `checks/rust-purity.sh` (three calls) and `checks/measure-tracer.sh` (two calls); the record cell is corrected in place with the correction stated; the 351 figure in the 01-14 summary and the 153/204 in the 01-15 summary are superseded by this.
- **Files modified:** checks/rust-purity.sh, checks/measure-tracer.sh (neither is in this plan's `files_modified` for rust-purity; disclosed). **Commit:** 193316c.

**2. [Rule 3 - Blocking] `measure-tracer --impl rust` aborted because the Rust required lane does not pass.**
- **Issue:** under `XKQ_CORE_IMPL=rust` the full required lane is 24/26: `check-names` (E_ENV from the nm problem above; once nm reads the archive it reports `names.symbol` for 1167 globals, shown by running the unmodified row with an nm shim) and `identity-determinism` (`artifact.consumer.sha256` differs between two runs on one tree; the Rust archive is byte-identical, the strings of the two consumer binaries are identical, 33 bytes differ; cause not diagnosed). Plan 01-14 and 01-15 never ran the whole required lane under Rust.
- **Fix:** for `--impl rust` only, a non-passing nested lane is recorded as `check_required_wall_s=not measured: ...` plus `required_lane_failed_rows`, instead of aborting; the C column still aborts. No check was changed to make the Rust lane pass: hiding the Rust runtime symbols (a partial link or a symbol list) or fixing the link difference is design work (Rule 4) that this plan neither owns nor tried. **Commit:** 193316c.

### Interpretation that decides a trigger (read this first)

**3. [Interpretation] Criterion 1 for Rust is recorded as `fail`, so T1 fires and the mechanical recommendation is C17.**
- The plan expected `pass` from `tracer-rust-equivalence` alone. That row proves the consumer side (same digests, same assertions, `consumer_edits=0`), but criterion 1 reads "... with the required result inventory passing", and that inventory is 24/26 under Rust. I applied the criterion's wording literally rather than the plan's expectation, with the consumer-side `pass` evidence written beside it in the same cell. T1 would not fire if the two rows passed; then the rule would give Rust. I did not use `override_reason=` to soften or flip this, and I did not choose for the owner: the verdict is `proposed`, confidence low, and the record states the sensitivity so the owner can confirm, amend the reading or amend a threshold at G2 (amendments are the owner's, recorded as such).
- T7 is consequently unevaluated (a failing lane's wall time is not transcribed), which forces `confidence=low` by the pre-registered rule; the 60.62 s of that run is mentioned only as a fact.

### Interpretation

**4. [Interpretation] Cleanest route = imported.** Fewest fetches first (0 against 1), lines second (15 against 11). Either way T6 does not fire (both far below 60, every fetch commit-pinned); the choice is stated in the record.

**5. [Interpretation] Dirty-tree provenance.** The measured lane ran with `.planning/state.json` untracked (it predates this plan and belongs to the orchestrator), so `worktree=dirty` is recorded with that explanation instead of moving or committing the file.

**6. [Interpretation] `route_built` and `findings` are decided after the hook's own ctest, from the probe binary,** so a hook that fails inside libfuturo's ctest is `gate2a-build-failed`, not `gate2a-built-check-failed`. The C baseline outcome is unchanged.

No locked decision changed and no architectural change was made. Auto-fix attempts per task stayed below the limit of three.

## Not proven / limits

- The 295.6 s, 282.0 s and 281.3 s libfuturo wall times are single samples under different loads, mostly libfuturo's own check; they are not comparable and not performance claims. The build times are medians of 3 on a tiny skeleton.
- Gate 2a proves that a build hook fits libfuturo's required check; adapter behaviour is Phase 5 (D-06). The hook registered its probe with plain `add_test`, not libfuturo's `add_required_consumer_test`, as in 01-13.
- Why identity-determinism fails under Rust is not known; whether symbol hiding and a link-level fix would make both rows pass was not tried.
- T7 was not evaluated; no wall time of a passing Rust lane exists.
- Criterion 5 stays deferred to Phase 4 (D-08). The wasm32v1-none object-level facts are not a native-versus-wasm digest comparison.
- No language is chosen or confirmed.

## New names added (not registered beyond the inventory row)

- Check id: `measure-tracer-rust` (measured lane). Tokens: `record.pending-cells`, `record.verdict-inconsistent`, `record.confidence`, `record.confidence-cap`, `record.unevaluated-unnamed`.
- Flags: `language-record.sh --control-verdict`; `libfuturo-spike.sh --impl rust --route imported|corrosion`.
- Output lines: `THRESHOLDS triggered=... unevaluated=... findings=... recommendation=...`, `THRESHOLDS not-evaluated pending=...`, `CONTROL verdict-flip`.
- Record keys: `evidence_complete`, `override_reason` (optional), `measure_rust.*`. Spike keys: `toolchain_required`, `toolchain_declined`, `route_built`, `staticlib_sha256`, `rustc_version`, `source_fetch`. Measure rows: `required_lane_failed_rows`.

## Known Stubs

None. Every (b) and (c) cell is filled except criterion 5, which is deferred by design.

## Threat Flags

None beyond the plan's threat model. T-01-36: scratch `git clone --local` only, fingerprint before and after on every path, nothing pushed (one run tripped on others' commits and was discarded). T-01-37: Corrosion pinned to a 40-hex commit, fetched only inside the deleted scratch clone, counted as a new fetch. T-01-38: the evaluator fails an inconsistent verdict unless an `override_reason=` explains it; none was used. T-01-SC: no package installs; cargo `--locked --offline` with zero dependencies.

## Self-Check: PASSED

- FOUND: scripts/libfuturo-spike.sh, checks/language-record.sh, checks/measure-tracer.sh, checks/rust-purity.sh, checks/inventory.tsv row measure-tracer-rust, LANGUAGE-DECISION.md with `status=proposed`
- FOUND commits: 4087d4a, 45129da, 193316c, da1e28c (ancestors of HEAD; `git rev-list --count` from `plan_head_before` = 4)
- `scripts/check.sh --lane required`: PASS 26/26 with 26 controls; `scripts/check.sh --lane tracer-rust`: PASS 4/4; `scripts/check.sh --lane measured`: PASS 2/2; language-record passes with `--control` and `--control-verdict` both exiting 1 with their tokens; no `rs/target`; no untracked non-ignored output of this plan (build/ and .toolchain/ are git-ignored; `.planning/state.json` predates the plan).
