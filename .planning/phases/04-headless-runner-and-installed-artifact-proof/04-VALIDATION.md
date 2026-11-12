---
phase: "04"
slug: "headless-runner-and-installed-artifact-proof"
status: draft
nyquist_compliant: false
wave_0_complete: false
created: "2026-11-12"
---

# Phase 4 — Validation Strategy

## Test Infrastructure

Use the existing Bash inventory/control runner, C17 semantic tests and CMake/CTest
installed consumer. No new framework is selected. Canonical required command:
`/bin/bash scripts/check.sh --lane required --require-clean`.

Focused commands must be assigned to actual new/extended inventory rows by the
planner; no measured sub-30-second aggregate latency is promised. Read the
research requirement map and reuse installed consumer checks. New commands must
exist before their plan consumers run; missing tools/evidence fail visibly.

## Sampling Rate and Resource Stops

- The original `$gsd-autonomous --from 2` request and resumed Phase 4 go-ahead
  authorize routine local implementation, required focused builds/tests, reviews,
  fixes and bounded retests without per-command approval. Read-only plan-authoring
  limits do not impose a new stop on this local execution. Pending audio scope,
  exact missing-tool acquisition, G5 external writes/hosted resources and consumed
  full-run/performance windows retain their separate actual-owner gates.
- After a behavior change: its focused positive and meaningful negative controls,
  under the existing approved scope; background execution, at most four jobs.
- After documentation/planning changes: static structure/reference/diff checks.
- Do not automatically repeat the full lane after every wave or metadata edit.
- The existing full-run retry stop is retained. A new required-lane, second-target
  execution or throughput window must be concretely scoped and authorized when
  it crosses an existing stop or missing-tool authority gate. Runtime length
  alone is not a permission gate for otherwise authorized focused checks.
- Preserve 150s idle / 240s loaded numeric targets, row timeouts, all existing
  checks/controls and fourteen core mutants plus none. The historical 319.13s
  result stays over; Phase 3 exit deferral is not Phase 4 runtime qualification.
- Measure emulated throughput on equal content/recording/profile/output separately
  from harness wall time. No unmeasured performance threshold or optimization.

## Per-Task Verification Map

Ten executable plans contain 23 actual tasks. Each verify includes a fails_when
sibling immediately after automated, naming the attributable negative/control seam. All rows below are plans,
not evidence. Preparation checks in 05/07/08 are explicitly non-qualifying for
runtime, hosted CI or performance.

| Task | Wave | Requirements | Threat ref | Secure behavior / capability | Exact automated command | Prerequisite / producer | Status |
|---|---|---|---|---|---|---|---|
| 04-01-01 | 1 | RUN-01, RUN-03 | T-04-01, T-04-02 | Run one original S0 recording through the installed runner into separate files | `/bin/bash checks/runner-output.sh --happy-path` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed after audio descriptor correction, 2026-11-12 |
| 04-01-02 | 1 | RUN-01, RUN-03 | T-04-01, T-04-02 | Make output publication, failures and competing invocations observable | `/bin/bash checks/runner-output.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed after audio descriptor correction, 2026-11-12 |
| 04-01-03 | 1 | RUN-01, RUN-03 | T-04-01, T-04-02 | Make the runner path a required, documented check | `/bin/bash checks/inventory-lint.sh && /bin/bash checks/runner-output.sh --selftest && /bin/bash checks/claim-lint.sh && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | components passed; rights history rerun after checker change, 2026-11-12 |
| 04-02-01 | 2 | PKG-01, PKG-03, RUN-03 | T-04-03, T-04-04 | Install one complete hash-manifest package and validate its moved bytes | `/bin/bash checks/package-manifest.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed 2026-11-12: no-config and Release selftests each validated the moved nine-payload inventory, stable manifest and seven package controls; post-commit no-config run also passed |
| 04-02-02 | 2 | PKG-01, PKG-03, RUN-03 | T-04-03, T-04-04 | Bind completed run evidence and identity validation to package and workload bytes | `/bin/bash checks/package-manifest.sh --selftest && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed 2026-11-12: package-bound S0 evidence and focused identity validation passed; independent-run identity stable; semantic-failure and stale-input/raw-output controls rejected; changed runner/library/header/profile refused before replay; rights history clean with four exact dispositions. `runner-output.sh --selftest` also passed after caller update |
| 04-03-01 | 3 | PKG-01, PKG-02, PKG-03, COR-08 | T-04-05, T-04-06 | Prove one moved sanitized runner and independent consumer recording end to end | `/bin/bash checks/installed-runner.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-03-02 | 3 | PKG-01, PKG-02, PKG-03, COR-08 | T-04-05, T-04-06 | Prove installed API ownership and transactional lifecycle failures | `CHECK_OUT=build/check/phase04-installed /bin/bash checks/installed-runner.sh --selftest && CHECK_OUT=build/check/phase04-installed /bin/bash checks/consumer-ctest.sh && /bin/bash checks/inventory-lint.sh && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | pending, not run |
| 04-04-01 | 4 | RUN-04, RUN-03 | T-04-07, T-04-08 | Exercise one real nonzero synthetic stereo signal through the production observer | `/bin/bash checks/audio-observer.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed 2026-11-12: moved-consumer observer assertions distinguish a hand-authored changing signal from equal-count silence, stuck samples and an omitted chunk |
| 04-04-02 | 4 | RUN-04, RUN-03 | T-04-07, T-04-08 | Add malformed signal controls and accountable inventory | `/bin/bash checks/audio-observer.sh --selftest && /bin/bash checks/inventory-lint.sh && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed 2026-11-12: 16 named cases, evaluator-bypass detection, absent/pending scope controls, inventory and rights checks; focused L0 and counted-silence S0 compatibility passed |
| 04-04-03 | 4 | RUN-04, RUN-03 | T-04-07, T-04-08 | Record the actual bounded RUN-04 interpretation before closing audio coverage | `/bin/bash checks/audio-observer.sh --scope-record-check` | Actual owner reply; validator produced earlier in this plan | passed2026-11-12: actual observer-only owner reply bound to unchanged profile; scope-record-check exits0 |
| 04-05-01 | 4 | RUN-05 | T-04-09, T-04-10 | Produce an executable-target recipe and fail-closed tool preflight | `/bin/bash checks/wasm-replay.sh --plan-check` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed 2026-11-12: recipe and installed tools pass; `RUN-05=unverified replay_not_executed`; plan-check confirms canonical C runner/parser/core linkage without configure/build/run; scoped independent guard review SECURED at 8afc7f4 |
| 04-05-02 | 4 | RUN-05 | T-04-09, T-04-10 | Decide the exact project-local WASI toolchain acquisition | `/bin/bash scripts/wasm-toolchain.sh --approval-check` | Actual owner reply; validator produced earlier in this plan | passed 2026-11-12: original archive/path approval plus follow-up confirmation of corrected pinned license basis recorded; approval-check exits 0 |
| 04-05-03 | 4 | RUN-05 | T-04-09, T-04-10 | Acquire and inspect only the approved isolated tool archive | `/bin/bash scripts/wasm-toolchain.sh --selftest-plan && /bin/bash scripts/wasm-toolchain.sh --install-approved && /bin/bash scripts/wasm-toolchain.sh --preflight` | The preceding G1 decision approves this exact archive/path/disk ceiling; network/tool acquisition is allowed only within that recorded scope. | passed 2026-11-12: 12,817-member archive hash/size matched; empty notice inventory bound to corrected basis and owner receipt; installer transaction controls include missing-extract resume and `wasm-ld` alias; installed tree validation passed; peak guard <=2 GiB passed; installed allocated footprint 525,709,312 bytes; SDK clang/LLD 20.1.8 and Wasmtime 50.0.1 preflight passed; no target build/replay |
| 04-06-01 | 5 | RUN-05, RUN-01, RUN-03 | T-04-11, T-04-12 | Run one original S0 recording with the same installed C runner on both targets | `/bin/bash checks/wasm-replay.sh --selftest` | 04-05's exact G1 approval, SDK installation and tool preflight pass; execution is limited to this focused proof, with no new full lane or throughput window. | historical pass recorded 2026-11-12: native AppleClang 21 and wasi-sdk Clang 20.1.8 Release packages passed the same generated S0 assertions and matched raw streams/descriptors/digests within Wasmtime caps. The canonical output cleanup later removed `evidence/evidence.tsv`; only partial input copies remain. No replay rerun is authorized. |
| 04-06-02 | 5 | RUN-05, RUN-01, RUN-03 | T-04-11, T-04-12 | Prove mismatched, missing and interrupted target evidence cannot qualify | `/bin/bash checks/wasm-replay.sh --selftest && /bin/bash checks/inventory-lint.sh && /bin/bash checks/claim-lint.sh && /bin/bash checks/check-rights.sh --history` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed 2026-11-12: clean pair accepted; collision and concurrent isolated runs behaved correctly; changed stream/digest/workload/profile, missing stream/completion/runtime/module, an interrupted staging file, resume requests and a Wasmtime trap were rejected. Inventory, claim, rights-history, static-plan, syntax and import-free core-object checks passed. |
| 04-07-01 | 5 | FND-05, FND-06 | T-04-13, T-04-14 | Prepare one complete canonical hosted path and its local policy controls | `/bin/bash checks/ci-workflow.sh --selftest` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed 2026-11-12: local workflow/policy selftest and YAML, inventory, claim and rights controls passed; this is not hosted evidence |
| 04-07-02 | 5 | FND-05, FND-06 | T-04-13, T-04-14 | Approve exact private hosting, upload and bounded hosted resource scope | `/bin/bash checks/ci-workflow.sh --authority-check` | Actual owner reply; validator produced earlier in this plan | owner approved exact private target, tracked source/full-history upload and recurring-trigger exposure on 2026-11-12; repo returned 404 and connector lacks create/full-history push, so no external write occurred; hosted run remains separately gated |
| 04-08-01 | 6 | PRF-10, FND-06 | T-04-15, T-04-16 | Prepare one identity-bound throughput path and concrete runtime proposal without running it | `/bin/bash checks/perf-throughput.sh --selftest-math && /bin/bash scripts/phase4-runtime.sh --plan-check` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | passed 2026-11-12: arithmetic/workload selftest and retained-log/limits plan-check passed; synthetic `--approval-check` covers approval/hash/schema/source snapshot/helper/symlink evidence/single-use refusals; throughput inventory control emits expected `throughput.runtime-control`; inventory, Bash 3.2, history rights and all 35 detector controls passed; independent review has no critical/warning findings. No runtime window had yet been consumed at this plan boundary |
| 04-08-02 | 6 | PRF-10, FND-06 | T-04-15, T-04-16 | Authorize exact independent runtime windows while preserving failure stops | `/bin/bash scripts/phase4-runtime.sh --approval-check` | Actual owner reply; validator produced earlier in this plan | passed: owner approved one required-lane run and exactly three throughput samples bound to commit `e9b43808e85a71038c49abb638bf42eb7f78be65`; both windows were consumed once in Plan 09 |
| 04-09-01 | 7 | PRF-10, FND-06 | T-04-17, T-04-18 | Run the single approved required candidate and inspect its measured path | `/bin/bash scripts/phase4-runtime.sh --run-required` | 04-08 records an unconsumed owner-approved local full-run window bound to the exact clean candidate/artifacts; all final scoped fixes and reviews are already in that candidate. | ran once; failed honestly: exit 3 after 555.93s, 26/42 required rows and 26 controls passed, aggregate exceeded unchanged loaded 240s target by 315.93s; no retry; see `04-RUNTIME.md` |
| 04-09-02 | 7 | PRF-10, FND-06 | T-04-17, T-04-18 | Measure approved equal-workload throughput and explicitly disposition runtime debt | `/bin/bash checks/perf-throughput.sh --run-approved && /bin/bash checks/inventory-lint.sh` | A distinct unconsumed three-sample throughput allowance binds the exact candidate/output/workload; any preceding failure stop permits this independent measurement explicitly, otherwise halt. | passed the exact three approved fresh samples and inventory check; rates 14,899,284 / 15,931,814 / 16,589,913 master clocks per host second; required-lane runtime debt remains pending |
| 04-10-01 | 8 | FND-05, FND-06, PKG-02, PKG-03 | T-04-19, T-04-20 | Run the exact approved private CI candidate once and retain its evidence | `/bin/bash checks/check-rights.sh --history && /bin/bash checks/ci-workflow.sh --execute-approved` | Actual G5 authority approves exact private repo/payload/tooling/actions and one hosted run; the hosted runtime allowance is unconsumed and binds the exact final reviewed candidate. Both records must be rechecked immediately before external writes. | blocked before external action: G5 scope approved, but repository endpoint returned 404, connector lacks repository-creation/full-history-push, source commit is not bound, and the separate hosted window is unapproved; no upload or hosted run |
| 04-10-02 | 8 | FND-05, FND-06, PKG-02, PKG-03 | T-04-19, T-04-20 | Seal evidence limits and provide the next consumer's concrete handoff | `/bin/bash checks/ci-workflow.sh --evidence-check && /bin/bash checks/inventory-lint.sh && /bin/bash checks/claim-lint.sh` | Earlier plan dependency, or current task creates checker before verify; standalone checker bootstraps exact focused prerequisites | local handoff and no-hosted-run review written; evidence check fails closed with `ci.evidence.directory-missing`; inventory/claim lint pass. No local policy result substitutes for hosted execution |

## Evidence Update: 04-01 Audio Descriptor Correction (2026-11-12)

- The header-aware positive check first ran against the uncorrected installed writer. Guest assertions passed, then the check reported `74 1 74 0 21 22 74 1`: a 21-column header and 74 audio rows with 22 fields. The captured pre-fix output is `build/evidence/phase04-runner/audio-schema-red.log`.
- The fix writes the audio format, rate, channels and samples under the declared `format`, `rate`, `channels` and `samples` headers; all rows now have exactly 21 fields. Format is checked against the public `XKQ_AUDIO_FORMAT_S16LE_STEREO` value (1).
- Post-fix `runner-output.sh --happy-path`, `--selftest`, and the applied missing-manifest `--control` passed. The control still reports `runner.output` only after a clean copied twin passes.
- Raw-file hashes for progress/video/audio stayed `a804e00804806b59f2190d5b1eced739dd02cd914b7a08218697babac0b53d5b`, `236a0beee81016fff117933bb6c7edfde3d37a223efc339110b65e0cf6f8fbc5`, and `1d6abd4f83637b8431cc34623aa7c24f1e6e313c8e4b26bac9a429e4825634f3`. The separate replay observation digests also stayed `ca144a13780d1cbb6012564684b641d4877a739735bc7d3710783867999b9bd1`, `53d6b099bf85d13db55314b7f762a1d2b0bb5c4ba83b303c3e2856cc907466b8`, and `6bbfbc0ab7d60c58c46159b42e79d7bae8440696b03d81358621dd6e22cd1ca7`.
- The `streams.tsv` raw-file SHA-256 changed from `44ec866d8cf8c3b110b990b940d99ce5b90d581fbddff88f85eb3380fd8b459a` to `a17c5b3332b9506e0a70aa8c4b4307181e18e4c8464313015c475d2904f37fb6`. The manifest build ID changed from `cf376ec4b4074061` to `acf1570d67ad0821` for the source edit; profile `s0-ntsc-lorom`, seed `0123456789abcdef`, and semantic verdict `PASS` stayed the same.
- `checks/check-rights.sh --history` retained exactly four blob/path/line/literal false-positive dispositions; its attributable ROM-header control and all 35 detector cases passed. The descriptor correction did not alter those historical dispositions.

## Evidence Update: 04-04 Tasks 1–2 (2026-11-12)

- The installed moved consumer built noninstalled `xkq-audio-observer`, which compiles the production `consumer/expect.c`. The hand-authored alternating S16LE stereo samples produced four sample frames, four nonzero frames, a left-channel sign change at index 1 and eight distinct channel values; all four independently calculated assertions passed.
- Equal-count silence failed the nonzero, sign-change and distinct-value assertions. Constant nonzero samples passed count/nonzero but failed sign-change and distinct-value assertions. An omitted second chunk failed the two-chunk, second-chunk and cumulative-sample assertions.
- The 16-case observer inventory also passed null/shape/format/channel/alignment/truncation/count controls, zero-count NULL acceptance without a signal claim, bounded cumulative-overflow controls and the evaluator-bypass control. Duplicate index was a genuine RED against the documented read-order contract; the observer now refuses repeated/skipped indexes before updating totals. A valid sequential zero-count chunk remains accepted.
- Task 1 only added coverage for behavior the observer already implemented, so it did not manufacture a failing RED. Task 2's repeated-index regression was the genuine behavior RED and is separately classified below.
- `/bin/bash checks/inventory-lint.sh` passed. `checks/check-rights.sh --history` preserved four exact historical dispositions; its ROM-header control and the rights-detector negative control each reported their expected detection reason.
- Focused `checks/l0-replay.sh` passed 20 hand-derived assertions and its five audio-shape controls on the same moved build. A source-generated S0 replay passed the exact 744-sample / 2,976-byte counted-silence assertions and observed the valid zero-count chunk at index 367. This does not establish machine waveform production.
- `/bin/bash checks/audio-observer.sh --scope-record-check` returned `audio.scope-owner` for the absent actual reply and created no build output. Absent/pending synthetic records also failed closed; those fixtures carry no owner authority. Historical pre-approval evidence; actual observer-only approval and a passing scope-record-check are now recorded on2026-11-12.
- RED evidence for `audio-observer.repeated-index-refused` is retained at `build/evidence/phase04-audio-observer/repeated-index-red.json` and was accepted by the GSD RED classifier. The actual owner reply is now recorded and validates; resume Task3 summary/bookkeeping without repeating the decision. Phase4 closure remains incomplete.

Read [04-SOURCE-AUDIT.md](04-SOURCE-AUDIT.md) for the exact interface/command
producer map, 15 edge dispositions (nine explicit, six flagged unresolved), seven
descriptor-less flagged-unverified prohibitions and all source/decision coverage.
No missing evidence or material gate is silently treated as passed. Every new
command/mode has a same-task or prior-task producer; no fake tests/core path or
standalone stale newest-lane identity result is used.

## Wave 0 Requirements

- [ ] New or extended runner/raw-stream positive and negative-control rows registered.
- [ ] Original synthetic audio oracle fixtures and signal controls, subject to actual scope decision.
- [ ] Package/manifest identity and relocation controls built on the existing moved-prefix path.
- [ ] Second-target executable build/runtime and exact prerequisite/tool acquisition decision.
- [ ] Hosted CI authority plus canonical workflow/control checks before actual hosted run.
- [ ] Separate throughput and harness wall-time commands/workload identity and scoped run proposal.

This draft grants no new framework/dependency/tool acquisition, external-write
authority or consumed full-run/performance allowance. Routine Phase4 local
implementation and focused verification/review/fixes already have the original
autonomous and current Phase4 authorization; actual material prerequisites remain
explicitly blocked until their owner decisions.

## Manual-Only Verifications

| Decision | Why owner-only | Boundary |
|---|---|---|
| RUN-04 interpretation | S0 is intentionally silent; observer proof differs from waveform production | resolve before requirement closure |
| G1 precise missing tools | Acquisition changes machine/dependency scope | concrete proposal before installation |
| G5 hosting/visibility/actions | Repository upload/hosted resources require authority | completed local workflow before external write |
| Explicit new run window | Existing full-run stop remains | concrete workload, bounds and no-blind-retry proposal |

Routine implementation, focused verification, reviews/fixes and bookkeeping
within an approved scope do not create additional manual gates.

## Validation Sign-Off

- [ ] Every actual task has automated verification or its explicit authority prerequisite.
- [ ] No three consecutive tasks lack feedback.
- [ ] Every missing command/file has an earlier Wave-0 producer.
- [ ] No watch mode or foreground app activation by default.
- [ ] Measured latency is recorded honestly rather than promised.
- [ ] Coverage audit sets nyquist_compliant only from actual final evidence.

Approval: draft; the 04-01 rows have implementation evidence above. Remaining phase rows stay pending or owner-gated as marked; this plan did not run the full lane, scheduled vectors, performance work, or hosted checks.
