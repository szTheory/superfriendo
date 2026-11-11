---
status: diagnosed
trigger: "Phase 3 preapproval correctness passes, loaded runtime gate fails"
trigger_origin: tool-observed preapproval result
created: 2026-11-11T22:04:15.151641+00:00
updated: 2026-11-11T22:09:58+00:00
goal: find_root_cause_only
---

## Current Focus

bug_class: heisenbug-mandelbug (host-dependent runtime, correctness deterministic)
hypothesis: Broad host-dependent slowdown is the leading explanation for the overrun; per-blob Git startup is a confirmed removable contributor. Exact causal decomposition of the failed run remains inconclusive.
test: One instrumented copy of the none control, unchanged case isolation and compilation flags; then one same-blob individual-versus-batch extraction comparison if needed.
expecting: Hosted-build versus case-loop times bound the possible mutant saving; identical extraction hashes establish Git batching equivalence for the sampled bytes only.
next_action: Parent reviews diagnosis and decides any next implementation scope. No experiments remain authorized here; retain failed runtime gate and every retry/resource stop. No owner acknowledgement is needed merely to preserve that stop.
candidate_causes: code (repeated common compilation and per-blob startup); environment (higher host contention); data (historical blob growth); config (unchanged 240s loaded ceiling).
and_gate: Unknown for exact overrun; fixed overhead plus host contention may jointly exceed the ceiling. Do not claim a complete causal decomposition without same-host equal-workload evidence.
constraints: Preserve 39 rows/controls, fourteen mutants plus none, process isolation, four jobs, 150/240 ceilings and all retry stops.

reasoning_checkpoint:
  hypothesis: The unchanged history extractor creates redundant processes; repeated compilation exists but its measured share is small. Neither proves a code cause for the full319.13s elapsed result.
  confirming_evidence:
    - Same829 blobs produced byte-identical output with11.977s individual versus0.212s batch extraction.
    - None-control hosted/vector compile-link0.335s versus1.276s case loop;139 isolated cases and both vector suites retained.
    - Broad unchanged-row slowdown accompanies load27.57→51.00; history input growth is only2.5% in count and2.6% in bytes.
  falsification_test: Exact failed-load stage instrumentation showing hosted compile dominance or no Git-extraction saving would invalidate extrapolation; this run is not authorized and was not attempted.
  fix_rationale: No fix applied. A same-run binary-safe Git batch transport can remove directly measured setup while retaining detector inputs; sharing hosted objects removes much less observed cost and does not change case isolation.
  blind_spots: No stage breakdown exists at load51; no matched-load old/new lane comparison; profile load12–18 and one extra history blob; individual case time includes real test work, so startup alone is not isolated; no detector or end-to-end batch implementation was verified.
  candidate_causes: code (Git/grep process startup; common hosted compilation); environment (scheduler/resource contention); data (history growth); config (same loaded ceiling spans very different loads).
  and_gate: Plausible but unproven fixed-overhead-plus-contention interaction; do not present a confirmed multicausal explanation for the entire overrun.

## Eliminated

- hypothesis: A new core/mutant/rights implementation change between pre-review and candidate caused the regression.
  evidence: None of c/core,tests/core,consumer/sha256.*,checks/core-mutants.sh,checks/check-rights.sh changed. Seven nonplanning paths are consumer replay/expect, their checks/inventory and docs. Existing overhead is real, but not a newly introduced change in these components.
  timestamp: 2026-11-11T22:09:58+00:00
- hypothesis: Sharing hosted compilation alone can recover79.13s while preserving the gate.
  evidence: The entire original mutant row including its none control is56s, below79.13s. The focused build share is0.335s of3.827s and includes linking, which cannot all be shared across mutated cores.
  timestamp: 2026-11-11T22:09:58+00:00

## Symptoms

expected: Exact committed candidate passes all required checks and the same-log 150s idle / 240s loaded budget.
actual: Clean eadd786 candidate passes 39/39 rows and 39 controls; same-log real319.13s is over loaded240s.
error: BUDGET plan=03-14 real=319.13 load1=51.00 ncpu=18 mode=loaded ceiling=240 verdict=over.
timeline: Pre-review bcc1ad9 passed228.03s loaded at load27.57; earlier270.89s attempt failed correctness and runtime. Review-fixed eadd786 now passes correctness but costs319.13s under much higher host load. Seven nonplanning consumer/check/doc paths changed; core, fixture, profile, rights and mutant semantics unchanged.
repro: /usr/bin/time -p /bin/bash /tmp/superfriendo-phase03-final-regression.sh > build/lane-budget/03-preapproval.log 2>&1; parse that SAME log using scripts/lane-budget.sh --plan03-14 --from-log. The whole-lane repro is measured and currently stopped from further retries; use bounded focused stage experiments for diagnosis.

## Evidence

- timestamp: 2026-11-11T22:09:58+00:00
  checked: Read-only historical object metadata at bcc1ad9,eadd786 and current HEAD; /tmp/superfriendo-phase03-runtime-profile/metadata-summary.json
  found: One Git ref. Historical blobs808→828 (+2.48%); historical bytes17,574,793→18,037,478 (+2.63%); indexed distinct blobs345→354. Current documentation-only HEAD has829 historic blobs/18,052,737bytes and356 indexed distinct blobs. Nonplanning change list exactly matches seven recorded consumer/check/doc paths.
  implication: History growth contributes work, but its volume increase is much smaller than rights29→44s (+51.7%). Metadata does not profile individual detector complexity, so growth alone is not strictly eliminated. The extraction probe differs from failed candidate by one historic blob/15,259bytes.

- timestamp: 2026-11-11T22:09:45+00:00
  checked: Single authorized same-blob extraction comparison; /tmp/superfriendo-phase03-runtime-profile/git-extract/summary.json and /tmp/superfriendo-phase03-git-extract-profile.py
  found:829 historic blobs,18,052,737 bytes; original Bash membership grep plus individual Git extraction11.977s (user4.496,sys6.077); one Git --batch binary-size-framed reader plus writes0.212s; saved11.766s. All829 output files compared byte-for-byte, ordered aggregate digest a7d4cc2cd27cbc4123dc7a93e7d6e943b40dd78749a80a0007f59b155caccf2e. Load1 at completion17.55. No detectors executed or changed.
  implication: Per-blob subprocess overhead is confirmed removable setup cost. This compares identical inputs within the probe, not identical host load to failed gate. Current HEAD adds a documentation commit and has829 selected blobs versus failed gate828; it is not an exact replay of the old history universe. Binary-safe reader is a /tmp Python prototype only; adding Python as a required dependency is not proposed or authorized.
- timestamp: 2026-11-11T22:09:45+00:00
  checked: scripts/check.sh row timing semantics and source diffs
  found: PASS row durations include each control; core-mutants56s includes all14 main mutants plus none. No diff between bcc1ad9/eadd786 in core, hosted core tests, sha256, mutant runner or rights runner. Rows run serially; mutant jobs are bounded at4.
  implication: Even deleting the entire56s mutant row cannot recover79.13s. Rights44s plus mutant56s together total100s, so recovering79.13s solely there would require removing79% of their total while retaining all cases, all mutated-core builds and all detectors. Measured narrow savings do not support that claim.

- timestamp: 2026-11-11T22:08:05+00:00
  checked: The single authorized instrumented none control; /tmp/superfriendo-phase03-runtime-profile/{none.log,stages.log,summary.json,none-instrumented.sh}
  found: Expected rc1 and exact none-survived refusal;139 isolated core cases with zero failures, mini/sample also executed. Total3.827s (user1.66,sys0.98); core_compile0.104s; hosted_compile_link0.239s; isolated_cases1.276s; vector_compile_link0.096s; mini0.271s; sample0.020s. Load1 at completion12.20 versus original51.00. Compilation flags, copied sources, case-per-process execution and check semantics retained; only /tmp copy timed, trap cleanup replaced with no-op to retain artifacts and avoid signaling processes.
  implication: On this observation, case-loop work is3.8x hosted/vector build combined; hosted build timing includes linking, so0.239s is an upper bound for reusable hosted compilation. Sharing compilation remains a small optimization candidate, not measured evidence for recovering79.13s at the failed load. No further none-control or mutant run authorized.

- timestamp: 2026-11-11T22:06:50+00:00
  checked: Init and recall
  found: No project-local skills or knowledge-base file; MemPalace CLI unavailable. Configured gsd-debugger skills query returned no entries. Common-pattern match is Environment/Config. SBFL skipped because this is elapsed-time failure without a per-test coverage spectrum.
  implication: Continue measured stage profiling, not correctness localization or a whole-lane retry. Diagnosing-bugs feedback-loop reruns are explicitly superseded by the caller's no-retry limit; existing same-log budget failure is the red signal.
- timestamp: 2026-11-11T22:06:50+00:00
  checked: Existing successful and over-budget logs
  found: core-mutants38→56s; rights29→44s; ledger16→25s; checker-selftest10→17s; core-tests19→18s; unchanged purity-mutations13→13s. Both lanes preserve 39 rows/controls. Total228.03→319.13s, CPU user91.02→114.80 and sys116.61→146.72s.
  implication: Broad slowdown supports environment contribution, but not uniform scaling. Historical volume and stage costs still need measurement before assigning the exact91.10s regression to load alone.

- build/lane-budget/03-preapproval.log: run20261111T215310Z-35116, clean eadd786f3d818d60313f6c79735c88340e9f269e, 39rows/controls PASS; REGRESSION_GATE_EXIT0; real319.13 user114.80 sys146.72.
- Same-log parser: loaded51.00 /18CPUs, ceiling240, over. Slowest core-mutants56s, check-rights44s, ledger25s, core-tests18s, checker-selftest17s.
- System process-name/CPU read only: heavy virtualization executable, other host work; no authority to stop it. Observed cmake/parent exited before attribution; no proved abandoned project process found. No processes changed, no foreground activation.
- Current core-mutants starts a new binary for each of139cases per mutant, compiles common hosted tests for every mutant, all14mutations target .inc implementation files (not sys.h). Cases use _Noreturn exit1, so naive all-in-one process batching would change failure isolation and exact-set detection; preserve that contract.
- Rights history batch-checks types but uses one git cat-file blob process plus membership grep per historic blob; potential process-startup target, not yet a measured root cause.

## Ranked hypotheses and predictions

1. Host contention causes broad slowdown: same immutable-workload stages grow across rows, with no attributable project leftovers. Do not stop unrelated work or invent a host-readiness gate.
2. Redundant mutant compilation contributes avoidable time: sharing only immutable hosted test/vector objects within ONE current run could reduce compile stages while keeping each mutated core, case process and exact detector set independent. Measure compile share before any patch; no persistent cache, changed includes, altered compile flags or skipped baseline.
3. Per-blob Git processes dominate rights cost: bounded same-input extraction comparison predicts batched object read cuts process overhead without changing blob/path/line/literal or detector behavior. Security-sensitive change would require complete detector verification/review; diagnosis only now.

## Authority and constraints

Phase approval includes scoped diagnosis/reversible fixes and focused tests. This session is DIAGNOSE ONLY: no implementation edits, no threshold/retry renewal, no dependency/cache/concurrency additions. No further whole required/scheduled/vector/mutant sweeps; at most bounded focused stage/none-control experiments for actual timings, background four jobs. Do not kill unrelated processes, take focus, change host settings, wait on a new readiness heuristic or request routine acknowledgements. Return concrete root cause/proposal and evidence; parent decides implementation scope and any material owner question.

## Resolution

root_cause: INCONCLUSIVE for exact319.13s/79.13s-over result. No emulator/core correctness defect or newly introduced mutant/rights code regression identified. Host contention is supported by broad unchanged-row slowdown and different observed loads but has not been isolated experimentally. Confirmed code inefficiency is per-history-blob Git plus membership-grep startup; repeated hosted compilation is confirmed structurally with a small measured share.
fix: Not applied (diagnose-only). Least disruptive supported proposal is same-run binary-safe Git batch extraction and in-memory index membership, preserving complete manifest order/path/blob identity, exact dispositions, all detectors and controls, and fail-closed missing/truncated responses. Prototype Python is measurement-only; production proposal must use the existing dependency/toolchain policy. Treat immutable hosted-object sharing as secondary and preserve separate mutated-core objects, links and each case process; reject naive all-in-one case batching.
verification: Existing eadd786 correctness PASS39/39 plus39 controls; runtime FAIL319.13 against240. Single none profile expected refusal,139 isolated cases zero failures, mini/sample retained; byte equality of829 historical extraction outputs. No new lane, mutant sweep, detector sweep or implementation verification performed. No process stopping, host setting, threshold, cache, dependency, concurrency or retry change.
savings_assessment: Git extraction saves11.766s on the focused current-host sample; common build share is0.335s per none including nonshareable links. Extrapolating that sample across all15 core hosted builds and5 vector builds totals4.065s of serial build/link time before removing the mandatory first compile and links; actual four-job critical-path saving would be smaller on that workload. This is not an upper bound at load51. Combined measured savings are far below79.13s. No evidence-supported low-risk optimization can presently be promised to close the failed-run deficit without weakening checks; original-load stage effects remain unknown.
files_changed: [.planning/debug/phase3-required-runtime.md]; /tmp-only profiling harnesses/artifacts; ignored generated fixture output in build/check/20261111T215310Z-35116/work
owner_next_action: Parent decides whether to scope a targeted extractor implementation/review and bounded verification, or report host-dependent runtime blockage. Preserve full-lane retry stop; no user confirmation is required to keep it stopped.
