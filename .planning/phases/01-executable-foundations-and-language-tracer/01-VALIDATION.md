---
phase: "01"
slug: executable-foundations-and-language-tracer
# status lifecycle: draft (seeded by plan-phase) → validated (set by validate-phase §6)
status: validated
nyquist_compliant: true
wave_0_complete: true
created: "2026-11-09"
---

# Phase 01 — Validation Strategy

> Per-phase validation contract for feedback sampling during execution.
> Source: `01-RESEARCH.md` § Validation Architecture.
> Plan revision: 3 (2026-11-09). Revision 2 added `measure.impl-mismatch`, `wasm.plant-undetected`, `poison.marker`, `identity.mini-run`; revision 3 added the rights one-primary-finding precedence (`suppressed=N`), the facade import categories with `-fno-stack-protector` and `facade.plant-undetected`, `scripts/lib/rust-env.sh` with absolute cargo target dirs (no `rs/target`), the D-06 T2 rule via `toolchain_declined` with `gate2a-*` findings, always-written owner-checkout fingerprints, and claim-lint `quoted-skipped=N`.
> Validated 2026-11-09 by the Nyquist audit after phase completion (see "Audit Record" at the end). Gate G2 was answered `confirm-c17`: the Rust skeleton was deleted and every Rust-specific row is a `retired` tombstone in `checks/inventory.tsv`.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | The project's own runner `scripts/check.sh` (bash 3.2, awk reconciliation); CTest 4.4.3 runs the C consumer cases inside wrapper rows; no external test library |
| **Config file** | `checks/inventory.tsv` (all rows), `checks/tests.expected` (39 wrapped CTest names), `checks/inventory.ids` (append-only id baseline, WR-03) |
| **Quick run command** | `/bin/bash checks/<id>.sh` plus `/bin/bash checks/<id>.sh --control` (expected exit 1 with `FAIL-REASON: <control_reason>`); each check script is directly runnable (standalone defaults `CHECK_OUT=build/check/work` and `CHECK_BUILD_ID` from `scripts/tree-hash.sh`) |
| **Full suite command** | `scripts/check.sh --lane required` |
| **Estimated runtime** | Measured 2026-11-09 (audit run `20261110T024010Z-9149`): required lane 1:12 wall (verifier: 1:21). Slowest rows: checker-selftest 17 s, identity-determinism 12 s, check-rights 6 s, core-purity-mutations 6 s, consumer-ctest 5 s; every other row 3 s or less. Measured lane (`measure-tracer`): 71 s |

---

## Sampling Rate

- **After every task commit:** Run the task's row-level command: the affected `checks/<id>.sh` plus its `--control` (expected exit 1), preceded by the build rows it depends on (`gen-l0-repro`, `build-relocate`)
- **After every plan wave:** Run `scripts/check.sh --lane required` (plus `--require-clean` once the tree is clean). Every plan was its own wave, so the last task of each plan carried the full lane as its wave gate
- **Known exceptions (full lane inside a non-final task):** plan 01-03 Task 1 (the runner itself is the tracer), plan 01-11 Task 1 (`claim-check` reads the same run's results), plan 01-12 Task 1 (`identity-validate` binds the same run's results), plan 01-14 Task 2 (proved the C17 required lane unchanged by the Rust path; retired with the Rust skeleton)
- **Before `/gsd-verify-work`:** Full required lane green on a clean tree, identity record and claim lines present, `LANGUAGE-DECISION.md` complete, G2 checkpoint presented (all met; G2 = `confirm-c17`)
- **Max feedback latency:** every row-level command is at or under 17 s (target 30 s); the full lane (1:12) is a wave gate and is not held to the row-level target

---

## Per-Task Verification Map

Populated by the planner from the final PLAN.md task list (17 plans, revision 3; 2026-11-09) and re-checked against `checks/inventory.tsv` by the Nyquist audit. Every check row also runs inside `scripts/check.sh --lane required` unless its lane says otherwise; each row's control is part of the same inventory row. "Full lane" in the command column marks the wave gate.

| Task ID | Plan | Wave | Requirement | Test Type | Automated Command | Control / failure signal | File Exists | Status |
|---------|------|------|-------------|-----------|-------------------|--------------------------|-------------|--------|
| 01-01-T1 | 01 | 1 | FND-07 | static | `test "$(grep -c '^candidate=' docs/adr/0001-prefix-probe.txt)" -ge 21` (direct command, not an inventory row; 27 candidate lines) | fewer than 21 probe lines | ✅ | ✅ green |
| 01-01-T2 | 01 | 1 | FND-07 | owner decision | checkpoint (blocking-human; prefix plus DEV-01..03, AMD-01..02); evidence `docs/adr/0001-neutral-identifier-prefix.md` + `docs/decisions/phase1-deviations.md` (all five `ack=yes`) | n/a | n/a (owner decision) | ✅ done (owner) |
| 01-01-T3 | 01 | 1 | FND-07 | static | `check-names` row (registry, ADR derivation rule, magics, brand leak) and `check-rights` row (`.gitignore` D-26 denylist block); both in the required lane | `names.symbol`, `rights.rom-header` | ✅ | ✅ green |
| 01-02-T1 | 02 | 1 | FND-08 | owner decision (G1) | checkpoint (blocking-human); evidence `docs/decisions/G1-toolchain.md` (`decision=accepted`; reply "follow ur recs" resolved to `accept` via the delegated recommendation, as the file states; superseded in effect by G2) | n/a | n/a (owner decision) | ✅ done (owner) |
| 01-02-T2 | 02 | 1 | FND-08 | static | RETIRED: `bootstrap-rust.sh --dry-run` plus decision line; `scripts/bootstrap-rust.sh` was deleted at G2 (the decision line itself is still in `docs/decisions/G1-toolchain.md`) | non-zero exit | retired | retired (superseded by G2: Rust skeleton deleted) |
| 01-03-T1 | 03 | 1 | FND-01 | integration (tracer) | `scripts/check.sh --lane required` (exception: runner is the tracer); `bash32-compat` row | `bash32.construct` | ✅ | ✅ green |
| 01-03-T2 | 03 | 1 | FND-02, FND-03 | integration | `/bin/bash checks/checker-selftest.sh` + `--control` (synthetic rows use absolute `$T/checks/NAME.sh`; E_MISSING resolves against `--checks-dir`) | `selftest.case-mismatch` | ✅ | ✅ green |
| 01-03-T3 | 03 | 1 | FND-02 | static | `/bin/bash checks/inventory-lint.sh`, full lane | `inventory.removed-without-tombstone` | ✅ | ✅ green |
| 01-04-T1 | 04 | 2 | FIX-02, COR-01 | integration (tracer) | `/bin/bash checks/gen-l0-repro.sh && /bin/bash checks/build-relocate.sh` + `--control` | `gen-l0.nonrepro`, `relocate.not-under-prefix` | ✅ | ✅ green |
| 01-04-T2 | 04 | 2 | COR-01 | integration | two-directory build + `cmp` of `libxkq.a` (plan command re-run by the audit: identical, sha256 `960932cb...8d09` both); in the lane the same property is held by `identity-determinism` (two runs into two out dirs, identity records with `artifact.lib_plain.sha256` byte-identical) | archives differ; `identity.nondeterministic` | ✅ | ✅ green |
| 01-05-T1 | 05 | 3 | RUN-02 | integration (tracer) | build chain + `/bin/bash checks/l0-replay.sh` + `--control` | `l0.assertions` (the plan 01-05 token `l0.frames` was superseded by plan 01-06; the control now fails with `l0.assertions`) | ✅ | ✅ green |
| 01-05-T2 | 05 | 3 | RUN-02 | unit (CTest) | `/bin/bash checks/consumer-ctest.sh`, full lane (39 names in `checks/tests.expected`) | `ctest.inventory` | ✅ | ✅ green |
| 01-06-T1 | 06 | 4 | RUN-02 | integration (tracer) | build chain + `/bin/bash checks/sha256-vectors.sh` + `--control`, `l0-replay.sh` | `sha256.vector` | ✅ | ✅ green |
| 01-06-T2 | 06 | 4 | RUN-02, FIX-02 | integration | `/bin/bash checks/l0-replay.sh`, full lane | `l0.assertions` | ✅ | ✅ green |
| 01-07-T1 | 07 | 5 | FND-03 | integration (tracer) | build chain + `/bin/bash checks/l0-controls.sh` + `--control` | `controls.no-failure` | ✅ | ✅ green |
| 01-07-T2 | 07 | 5 | RUN-02 | integration | `/bin/bash checks/seed-determinism.sh`, `/bin/bash checks/poison-differential.sh` + `--control` (planted uninitialised field on a probe build; the control skips the live-tree marker check), full lane | `seed.nondeterministic`, `poison.diverged`, `poison.marker` (live tree only) | ✅ | ✅ green |
| 01-08-T1 | 08 | 6 | PRF-04 | integration (tracer) | build chain + `/bin/bash checks/refusal-twin.sh` + `--control` | `refusal.state-changed` | ✅ | ✅ green |
| 01-08-T2 | 08 | 6 | PRF-04, COR-01 | integration | `/bin/bash checks/alloc-injection.sh` + `--control`, `consumer-ctest.sh` | `alloc.no-failure-observed` | ✅ | ✅ green |
| 01-08-T3 | 08 | 6 | PRF-04 | unit (CTest) | `/bin/bash checks/consumer-ctest.sh` (contract_*), full lane | `ctest.inventory` | ✅ | ✅ green |
| 01-09-T1 | 09 | 7 | COR-01 | static (tracer) | `/bin/bash checks/core-purity.sh` + `--control` | `purity.section` | ✅ | ✅ green |
| 01-09-T2 | 09 | 7 | COR-01 | static + mutation | `/bin/bash checks/core-purity-mutations.sh`, `/bin/bash checks/facade-imports.sh` + `--control` (facade compiled with `-fno-stack-protector`; allowed: core-defined `xkq_core_*` refs + allowlisted memory primitives; controls: allowlist minus memset, planted `printf`, planted `clock_gettime`) | `mutations.undetected`, `facade.import-unlisted` (wrong-reason sentinel `facade.plant-undetected`) | ✅ | ✅ green |
| 01-09-T3 | 09 | 7 | COR-01 | static + mutation | `/bin/bash checks/wasm-core-object.sh` (`llvm-nm -u` empty) + `--control` (planted memset and host call), full lane | `wasm.import` (wrong-reason sentinel `wasm.plant-undetected`) | ✅ | ✅ green |
| 01-10-T1 | 10 | 8 | FIX-01, FIX-02 | static (tracer) | `/bin/bash checks/check-ledger.sh` + `--control` | `ledger.hash` | ✅ | ✅ green |
| 01-10-T2 | 10 | 8 | FIX-04 | static | `/bin/bash checks/check-rights.sh --history` + `--control` (one primary finding per file by token precedence; 32 KiB plant yields only `rights.rom-header`) | `rights.rom-header` (summary `suppressed=N`) | ✅ | ✅ green |
| 01-10-T3 | 10 | 8 | FIX-01, FIX-04 | static + control | `/bin/bash checks/rights-detectors.sh`, full lane | `detectors.missed` | ✅ | ✅ green |
| 01-11-T1 | 11 | 9 | PRF-02, PRF-03, PRF-04 | static (tracer) | `scripts/check.sh --lane required` (exception: reads the run's results); `claim-check` row (7-claim rejection sweep in main mode) | `claim.evidence-not-passed` | ✅ | ✅ green |
| 01-11-T2 | 11 | 9 | PRF-02 | static + corpus | `/bin/bash checks/claim-lint.sh` + `--corpus` + `--control` (quoted owner replies `owner_reply=` / `> owner: ` skipped and counted as `quoted-skipped=N`) | `lint.corpus-mismatch` | ✅ | ✅ green |
| 01-11-T3 | 11 | 9 | FND-07 | static | `/bin/bash checks/check-names.sh`, full lane | `names.symbol` | ✅ | ✅ green |
| 01-12-T1 | 12 | 10 | FND-04 | integration (tracer) | `scripts/check.sh --lane required` (exception: binds the run's results); `identity-validate` row | `identity.build-id` | ✅ | ✅ green |
| 01-12-T2 | 12 | 10 | FND-04 | integration | `/bin/bash checks/identity-determinism.sh` (mini runs over a mini checks dir, exit 0, no RECONCILE) + `--control` | `identity.nondeterministic`, `identity.mini-run` | ✅ | ✅ green |
| 01-12-T3 | 12 | 10 | PRF-02 | integration | full lane (claim summary; claim lines carry worktree=clean\|dirty); `identity-validate` summary lint | summary line absent, `identity.claim-worktree` | ✅ | ✅ green |
| 01-13-T1 | 13 | 11 | FND-08 | static (tracer) | `/bin/bash checks/language-record.sh` + `--control` | `record.thresholds-changed` | ✅ | ✅ green |
| 01-13-T2 | 13 | 11 | FND-08 | measured lane | `scripts/check.sh --lane measured` (`measure-tracer --impl c`; re-run by the audit: PASS 1/1, 71 s; runs a nested full required lane and wipes `build/check`) | no-control (measurement); `measure.tree-changed`, `measure.impl-mismatch` | ✅ | ✅ green |
| 01-13-T3 | 13 | 11 | FND-08 | spike (network, outside check) | `scripts/libfuturo-spike.sh --impl c --route imported` and output greps (`owner_checkout_unchanged=yes`); not in any lane; re-run by the verifier (exit 0, `hook_probe_ctest_exit=0`, `cmake_lines_added=7`, `network_fetches_new=0`); not re-run by the audit | `spike.owner-checkout-changed` | ✅ script (output file `build/spike/libfuturo-c-imported.txt` is git-ignored and absent from the main checkout, see Audit Record W3) | ✅ green (verifier re-run; manual/owner-local lane) |
| 01-14-T1 | 14 | 12 | FND-08 | tracer-rust lane | RETIRED: `checks/rust-toolchain.sh` + `--control`; row `rust-toolchain` is a tombstone, script deleted | `rust.version` (no longer exists) | retired | retired (superseded by G2: Rust skeleton deleted) |
| 01-14-T2 | 14 | 12 | FND-08, COR-01 | integration (tracer) | RETIRED: `XKQ_CORE_IMPL=rust` build chain; the property it proved (the C17 required lane is unchanged) is now simply the required lane, and `test ! -e rs` holds | ASSERT-FAIL in Rust replay; `rs/target` created | retired | retired (superseded by G2: Rust skeleton deleted) |
| 01-15-T1 | 15 | 13 | FND-08 | integration (tracer) | RETIRED: `checks/tracer-rust-equivalence.sh` + `--control`; row is a tombstone | `rust.digest-mismatch` (no longer exists) | retired | retired (superseded by G2: Rust skeleton deleted) |
| 01-15-T2 | 15 | 13 | COR-01 | static + mutation | RETIRED: `scripts/check.sh --lane tracer-rust` (`rust-purity`, `rust-purity-mutations`); rows are tombstones. The C17 purity layer (01-09) carries COR-01 | `rust.core-deps`, `mutations.undetected` (Rust form) | retired | retired (superseded by G2: Rust skeleton deleted) |
| 01-16-T1 | 16 | 14 | FND-08 | spike (network, outside check) | RETIRED for the Rust routes: both Rust spike outputs (`build/spike/libfuturo-rust-*.txt`) are frozen evidence cited by `LANGUAGE-DECISION.md`; the skeleton they spiked is deleted, so they cannot be re-run. `test ! -e rs` holds | `spike.owner-checkout-changed` | retired | retired (superseded by G2: Rust skeleton deleted) |
| 01-16-T2 | 16 | 14 | FND-08 | static | `/bin/bash checks/language-record.sh` + `--control-verdict` (audit re-run: `CONTROL verdict-flip detected`, exit 1, `record.verdict-inconsistent`), full lane (T2 = D-06 veto: every route `toolchain_declined=yes`; build/check failure under an accepted toolchain is a `gate2a-*` finding capping confidence at medium) | `record.verdict-inconsistent`, `record.pending-cells` | ✅ | ✅ green |
| 01-17-T1 | 17 | 15 | FND-08 | owner decision (G2) | checkpoint (blocking-human); evidence `LANGUAGE-DECISION.md`: `status=confirmed`, `owner_reply=confirm-c17`, `owner_decision=confirm-c17 2026-11-09` | n/a | n/a (owner decision) | ✅ done (owner) |
| 01-17-T2 | 17 | 15 | FND-08 | static | `/bin/bash checks/language-record.sh` (audit mutation: record copy without `owner_decision=` fails with `record.unconfirmed`) | `record.unconfirmed` | ✅ | ✅ green |
| 01-17-T3 | 17 | 15 | FND-08 | integration | `/bin/bash checks/inventory-lint.sh`, full lane (5 Rust rows are `retired` tombstones; every id in `checks/inventory.ids` is still in the inventory) | inventory tombstone / E_ORPHAN / required lane | ✅ | ✅ green |

Requirement-to-check summary (original research mapping, kept for traceability; every row verified live by the Nyquist audit):

| Requirement | Behavior | Test Type | Automated Command | File Exists | Status |
|-------------|----------|-----------|-------------------|-------------|--------|
| FND-01 | Runner exits 0 on all-pass, non-zero on any failure | integration | `checks/checker-selftest.sh`, `checks/bash32-compat.sh`; lane exit codes seen: 0 (green), 1 and 2 (mutated clones) | ✅ | ✅ green |
| FND-02 | Removed/unregistered/skipped/cancelled/timeout/duplicate/stale/extra-record rows each fail with the right `E_*` | integration | `checks/checker-selftest.sh` (13 distinct `E_*` codes), `checks/inventory-lint.sh` | ✅ | ✅ green |
| FND-03 | Control passes only on exit 1 + `FAIL-REASON` | integration | `checker-selftest` control cases; `l0-controls` row; 26 required rows, 26 controls (`no-control:` refused on required rows, WR-04) | ✅ | ✅ green |
| FND-04 | Identity record deterministic; stale/foreign artifact rejected; no path leaks | integration | `checks/identity-determinism.sh`, `checks/identity-validate.sh` | ✅ | ✅ green |
| FND-07 | Prefix applied to symbols/ids/package names/magics; ADR exists | static | `checks/check-names.sh` (see Audit Record W4 on registry completeness) | ✅ | ✅ green |
| FND-08 | `LANGUAGE-DECISION.md` sections and thresholds present, status field | static | `checks/language-record.sh` (+ owner decision G2 recorded) | ✅ | ✅ green |
| FIX-01 | Every binary has a ledger row and vice versa | static+control | `checks/check-ledger.sh` | ✅ | ✅ green |
| FIX-02 | `gen-l0.sh` output hash equals ledger; two builds identical | integration | `checks/gen-l0-repro.sh` (and the ledger regeneration in `check-ledger`) | ✅ | ✅ green |
| FIX-04 | Rights tripwire fires on ROM-shaped blobs (pair and confirmed byte-sum tiers) and token-shaped secrets; passes clean tree and bare prefixes | static+control | `checks/check-rights.sh --history`, `checks/rights-detectors.sh` (see Audit Record W5 on WR-05) | ✅ | ✅ green |
| PRF-02 | Claim lint rejects banned phrases, accepts the L0 claim | static+control | `checks/claim-lint.sh` | ✅ | ✅ green |
| PRF-03 | Claim rung equals highest cited passed check rung | static | `checks/claim-check.sh` | ✅ | ✅ green |
| PRF-04 | Refused load/unsupported profile leaves state unchanged, incl. alloc failure at every ordinal | integration (ASan+UBSan) | `checks/refusal-twin.sh`, `checks/alloc-injection.sh`, CTest `contract_*` | ✅ | ✅ green |
| COR-01 | Core object imports/sections/float/asm/clock purity; planted violations fail | static+mutation control | `checks/core-purity.sh`, `checks/core-purity-mutations.sh`, `checks/facade-imports.sh`, `checks/wasm-core-object.sh` | ✅ | ✅ green |
| RUN-02 | Recording parser accepts good, refuses every violation; replay deterministic | unit+integration | CTest `recording_accept_good`, `recording_refuse_*`, `recording_long_run_*` via `checks/consumer-ctest.sh`; `checks/l0-replay.sh`, `checks/l0-controls.sh`, `checks/seed-determinism.sh`, `checks/poison-differential.sh` | ✅ | ✅ green |

*Status: ⬜ pending · ✅ green · ❌ red · ⚠️ flaky · retired (superseded by G2, tombstone row in `checks/inventory.tsv`) · ✅ done (owner) (owner decision recorded in the named evidence file)*

---

## Wave 0 Requirements

- [x] `scripts/check.sh`, `checks/inventory.tsv`, `checks/checker-selftest.sh` — runner and self-test (FND-01..03)
- [x] `checks/tests.expected` and the `ctest -N` diff wrapper (`checks/consumer-ctest.sh`)
- [x] `consumer/` harness skeleton (assertions `expect.c`, allocation hook in `replay.c` and `tests/contract.c`, SHA-256 `sha256.c`, recording parser `recording.c`)
- [x] `fixtures/LEDGER.tsv`, `checks/check-ledger.sh`, `checks/check-rights.sh`
- [x] `claims/RUNGS.md`, `claims/l0-harness-001.claim`, `profiles/diagnostic-only.profile`, `tests/lint/{good,bad}/`
- [x] Framework install: none on the C17 path. The Rust toolchain acquisition path was owner-gated (G1) and is moot after G2 (`confirm-c17`); `scripts/bootstrap-rust.sh` is deleted

---

## Manual-Only Verifications

| Behavior | Requirement | Why Manual | Test Instructions |
|----------|-------------|------------|-------------------|
| Owner confirms the implementation language (gate G2) | FND-08 | Material product/authority decision; Phase 1 closes only on owner confirmation | DONE: `LANGUAGE-DECISION.md` has `status=confirmed`, `owner_reply=confirm-c17`, `owner_decision=confirm-c17 2026-11-09`. The decision is a human act; `checks/language-record.sh` checks the record's shape (a confirmed status needs a dated owner decision) and cannot confirm that the owner made it. To revoke or amend, the owner edits the record and the row fails until the record is consistent again |
| Owner accepts Rust toolchain acquisition (gate G1) | FND-08 | External acquisition needs owner authority | DONE: `docs/decisions/G1-toolchain.md` `decision=accepted` (reply "follow ur recs", resolved to `accept` via the delegated recommendation; the file says so). Superseded in effect by G2: `.toolchain/` is git-ignored and used by no inventory row; removing it (`rm -rf .toolchain`) is the owner's call |
| Owner selects the neutral prefix and acknowledges Phase 1 deviations (plan 01-01 Task 2: DEV-01..03, AMD-01..02) | FND-07 | Amends locked decision text; only the owner may do so; the prefix becomes one-way once recordings are committed | DONE: reply quoted verbatim in `docs/decisions/phase1-deviations.md` and `docs/adr/0001-neutral-identifier-prefix.md` (prefix `xkq`; five acknowledgements, all `ack=yes`) |
| libfuturo gate 2a C17 spike (network and a sibling checkout, outside any lane) | FND-08 | Network and the owner's libfuturo checkout; D-06 keeps it out of the required lane | `bash scripts/libfuturo-spike.sh --impl c --route imported`, expect `libfuturo_check_exit=0`, `hook_probe_ctest_exit=0`, `owner_checkout_unchanged=yes`. Last re-run by the verifier from a scratch clone (7 CMake lines, 0 new fetches); output file is git-ignored |
| WR-05: `.gitignore` line `id_*` hides `id_*`-named files from git, the tree hash and the rights/ledger scans | FIX-04, FND-04 | The pattern is part of the pinned 15-line D-26 denylist and also protects key files such as `id_rsa`; narrowing it is an owner decision, not an autonomous change | Owner decides: narrow the pattern (update the pinned block in `checks/check-rights.sh` in the same commit) or accept the hole. No Phase 1 truth depends on it today |

---

## Validation Sign-Off

- [x] All tasks have `<automated>` verify or Wave 0 dependencies (the nine tasks without a live automated command are the three owner decisions 01-01-T2, 01-02-T1 and 01-17-T1, which are manual-only above, and six Rust-specific tasks 01-02-T2, 01-14-T1, 01-14-T2, 01-15-T1, 01-15-T2 and 01-16-T1 that are retired tombstones; see the map)
- [x] Sampling continuity: no 3 consecutive tasks without automated verify (held at execution time: each plan's SUMMARY records its verify and the full lane passing; the retired Rust run 01-14..01-16-T1 is historical and now shows as consecutive tombstones)
- [x] Wave 0 covers all MISSING references
- [x] No watch-mode flags
- [x] Feedback latency < 30s (row level; slowest row 17 s)
- [x] `nyquist_compliant: true` set in frontmatter

**Approval:** approved 2026-11-09 (Nyquist audit; required lane PASS 26/26 with 26 controls, run `20261110T024010Z-9149`)

---

## Audit Record (Nyquist audit, 2026-11-09)

**Result:** 14 of 14 Phase 1 requirement IDs COVERED (0 PARTIAL, 0 MISSING). No new tests were needed, so no inventory row, control or `checks/inventory.ids` entry was added. 0 gaps escalated.

**Lane results (run by the audit):**

- `scripts/check.sh --lane required`: `CHECK RESULT: PASS (26/26 required, 26 controls, lane=required) run=20261110T024010Z-9149`, 1:12 wall, `RUN-COMPLETE required=26 passed=26`, every row's `control_outcome=PASS`.
- `scripts/check.sh --lane measured`: `PASS measure-tracer 71s`, `CHECK RESULT: PASS (1/1 required, 0 controls, lane=measured)`.
- Direct commands: `checks/language-record.sh` (exit 0, `status=confirmed`), `checks/language-record.sh --control-verdict` (exit 1, `record.verdict-inconsistent`, verdict flip detected), `checks/inventory-lint.sh` (ok), probe count (27 >= 21), `test ! -e rs` (true), two-directory `libxkq.a` `cmp` (identical).

**Independent mutation evidence** (scratch `git clone --local` copies under the scratchpad, deleted afterwards; the real tree was not modified, `git status` shows only the untracked `.planning/state.json`). Each planted defect was caught by the row and token that owns its requirement:

| Requirement | Planted defect | Row that failed | Token |
|-------------|----------------|-----------------|-------|
| PRF-04 | facade `xkq_load` touches session state before validation | `refusal-twin`, `alloc-injection` | `refusal.state-changed`, `alloc.session-changed` |
| RUN-02 | parser accepts uppercase hex | `consumer-ctest` | `refusal.none` (`recording_refuse_hex-case`) |
| RUN-02 | parser accepts an event at `end` (WR-02) | `consumer-ctest` | `recording_refuse_after-end-at-end` failed |
| FIX-01 | committed fixture bytes drift from the ledger | `check-ledger` | `ledger.hash` |
| FIX-02 | generator output made time dependent | `gen-l0-repro`, `check-ledger` | `gen-l0.nonrepro`, `ledger.nonrepro` |
| PRF-03 | claim rung inflated to L1 over L0 evidence | `claim-check` | `claim.rung-mismatch` (finding; first token reported was `claim.evidence-not-passed` because of the other planted defects) |
| FND-07 | unprefixed exported function; working name in a source file | `check-names` | `names.symbol`, `names.brand-leak` |
| FND-08 | record copy without `owner_decision=`; record copy with a bad status | `language-record --record` | `record.unconfirmed`, `record.status` |
| FND-01 | any failing row | runner | exit 1 (row failure), exit 2 (build chain `E_ENV`) |
| FND-04 | planted failures break the claim summary | `identity-validate` | `identity.summary-missing`, `identity.build-id` |

COR-01, FIX-04, FND-02 and FND-03 mutations (global in core, `stdio.h`, ROM-header file, secret, removed row, over-claim) were run by the verifier in 01-VERIFICATION.md and are not repeated here.

**Warnings (none blocking):**

- W1. The audit lane ran on a dirty tree (`worktree=dirty (not citable: worktree dirty)`) only because of the untracked orchestrator file `.planning/state.json`. Rerun `scripts/check.sh --lane required --require-clean` on the committed tree before citing the result as milestone evidence.
- W2. 01-01-T1 (probe count) is a direct static command with no inventory row, so nothing in the lane fails if `docs/adr/0001-prefix-probe.txt` is deleted. FND-07 itself is enforced by `check-names`; the probe is historical evidence for an owner decision. Left as is.
- W3. 01-13-T3 (libfuturo C17 spike) is network and sibling-checkout bound and sits outside every lane. The audit did not re-run it; the verifier did. Its output file `build/spike/libfuturo-c-imported.txt`, cited in `LANGUAGE-DECISION.md`, is git-ignored and absent from the main checkout, so a fresh checkout cannot show it without a re-run. The Rust spike outputs survive in `build/spike/` as frozen evidence.
- W4. FND-07: `docs/identifiers.tsv` (19 rows) is described by the ADR as authoritative for every later identifier, but the test binary name, `XKQ_*` cache and environment variables, recording refusal ids and check tokens are not registered and nothing enforces completeness (verifier W1). The requirement is met in substance (all carry the `xkq` prefix and `check-names` passes); the registry's completeness claim is not enforced. A Phase 2 or Phase 4 planner should extend the registry and the check, or soften the ADR sentence.
- W5. FIX-04: WR-05 stays open as an owner decision (`.gitignore` `id_*`, see Manual-Only).
- W6. Control-token drift: the plan 01-05 token `l0.frames` no longer exists (the `l0-replay` control reports `l0.assertions`); the map text was updated. `language-record` prints `unevaluated=T7` (Rust wall time) because the Rust column is gone; with `status=confirmed` and the verdict box consistent this is expected and not a finding.
- W7. Dead Rust residue remains in the tree (`scripts/lib/rust-env.sh`, `rust` branches in a few scripts, the `tracer-rust` lane name, review finding IN-01). Owner call; it affects no row.
