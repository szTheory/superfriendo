---
phase: "01"
slug: executable-foundations-and-language-tracer
# status lifecycle: draft (seeded by plan-phase) → validated (set by validate-phase §6)
status: draft
nyquist_compliant: false
wave_0_complete: false
created: "2026-11-09"
---

# Phase 01 — Validation Strategy

> Per-phase validation contract for feedback sampling during execution.
> Source: `01-RESEARCH.md` § Validation Architecture.
> Plan revision: 3 (2026-11-09). Revision 2 added `measure.impl-mismatch`, `wasm.plant-undetected`, `poison.marker`, `identity.mini-run`; revision 3 added the rights one-primary-finding precedence (`suppressed=N`), the facade import categories with `-fno-stack-protector` and `facade.plant-undetected`, `scripts/lib/rust-env.sh` with absolute cargo target dirs (no `rs/target`), the D-06 T2 rule via `toolchain_declined` with `gate2a-*` findings, always-written owner-checkout fingerprints, and claim-lint `quoted-skipped=N`.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | The project's own runner `scripts/check.sh` (bash 3.2, awk reconciliation); CTest 4.4.3 runs the C consumer cases inside wrapper rows; no external test library |
| **Config file** | `checks/inventory.tsv` (all rows), `checks/tests.expected` (wrapped CTest names) — none exist yet; Wave 0 creates them |
| **Quick run command** | `/bin/bash checks/<id>.sh` (each check script is directly runnable; standalone defaults `CHECK_OUT=build/check/work` and `CHECK_BUILD_ID` from `scripts/tree-hash.sh`, plan 01-03) |
| **Full suite command** | `scripts/check.sh --lane required` |
| **Estimated runtime** | Row level: seconds for static rows; a `build-relocate` chain is the slowest per-task command (the C17 prototype build+install+consumer was measured at ~1.2 s). Full lane: NOT measured; the earlier ~10 s figure was an extrapolation. The full lane rebuilds the library in several rows (build-relocate, identity-determinism runs a mini lane twice, consumer-ctest) and per-row timeouts (up to 300 s) are ceilings, not estimates. Plan 01-13's `measure-tracer` records the real `check.sh required wall s` |

---

## Sampling Rate

- **After every task commit:** Run the task's row-level `<automated>` command: the affected `checks/<id>.sh` plus its `--control` (expected exit 1), preceded by the build rows it depends on (`gen-l0-repro`, `build-relocate`)
- **After every plan wave:** Run `scripts/check.sh --lane required` (plus `--require-clean` once the tree is clean). Every plan is its own wave, so the last task of each plan carries the full lane as its wave gate
- **Known exceptions (full lane inside a non-final task):** plan 01-03 Task 1 (the runner itself is the tracer), plan 01-11 Task 1 (`claim-check` reads the same run's results), plan 01-12 Task 1 (`identity-validate` binds the same run's results), plan 01-14 Task 2 (proves the C17 required lane is unchanged by the Rust path)
- **Before `/gsd-verify-work`:** Full required lane green on a clean tree, identity record and claim lines present, `LANGUAGE-DECISION.md` complete, G2 checkpoint presented
- **Max feedback latency:** 30 seconds target for row-level task commands; the full lane is a wave gate and is not held to this target until measured

---

## Per-Task Verification Map

Populated by the planner from the final PLAN.md task list (17 plans, revision 3; 2026-11-09). Every check row also runs inside `scripts/check.sh --lane required` unless its lane says otherwise; each row's control is part of the same inventory row. "Full lane" in the command column marks the wave gate.

| Task ID | Plan | Wave | Requirement | Test Type | Automated Command | Control / failure signal | File Exists | Status |
|---------|------|------|-------------|-----------|-------------------|--------------------------|-------------|--------|
| 01-01-T1 | 01 | 1 | FND-07 | static | `test "$(grep -c '^candidate=' docs/adr/0001-prefix-probe.txt)" -ge 21` | fewer than 21 probe lines | ❌ W0 | ⬜ pending |
| 01-01-T2 | 01 | 1 | FND-07 | owner decision | checkpoint (blocking-human; prefix plus DEV-01..03, AMD-01..02) | n/a | n/a | ⬜ pending |
| 01-01-T3 | 01 | 1 | FND-07 | static | registry/ADR/deviations greps and `git check-ignore` | non-zero exit | ❌ W0 | ⬜ pending |
| 01-02-T1 | 02 | 1 | FND-08 | owner decision (G1) | checkpoint (blocking-human) | n/a | n/a | ⬜ pending |
| 01-02-T2 | 02 | 1 | FND-08 | static | decision line + `bootstrap-rust.sh --dry-run` | non-zero exit | ❌ W0 | ⬜ pending |
| 01-03-T1 | 03 | 1 | FND-01 | integration (tracer) | `scripts/check.sh --lane required` (exception: runner is the tracer) | `bash32.construct` | ❌ W0 | ⬜ pending |
| 01-03-T2 | 03 | 1 | FND-02, FND-03 | integration | `/bin/bash checks/checker-selftest.sh` + `--control` (synthetic rows use absolute `$T/checks/NAME.sh`; E_MISSING resolves against `--checks-dir`) | `selftest.case-mismatch` | ❌ W0 | ⬜ pending |
| 01-03-T3 | 03 | 1 | FND-02 | static | `/bin/bash checks/inventory-lint.sh`, full lane | `inventory.removed-without-tombstone` | ❌ W0 | ⬜ pending |
| 01-04-T1 | 04 | 2 | FIX-02, COR-01 | integration (tracer) | `/bin/bash checks/gen-l0-repro.sh && /bin/bash checks/build-relocate.sh` + `--control` | `gen-l0.nonrepro`, `relocate.not-under-prefix` | ❌ W0 | ⬜ pending |
| 01-04-T2 | 04 | 2 | COR-01 | integration | two-directory build + `cmp` of `libxkq.a`, full lane | archives differ | ❌ W0 | ⬜ pending |
| 01-05-T1 | 05 | 3 | RUN-02 | integration (tracer) | build chain + `/bin/bash checks/l0-replay.sh` + `--control` | `l0.frames` | ❌ W0 | ⬜ pending |
| 01-05-T2 | 05 | 3 | RUN-02 | unit (CTest) | `/bin/bash checks/consumer-ctest.sh`, full lane | `ctest.inventory` | ❌ W0 | ⬜ pending |
| 01-06-T1 | 06 | 4 | RUN-02 | integration (tracer) | build chain + `/bin/bash checks/sha256-vectors.sh` + `--control`, `l0-replay.sh` | `sha256.vector` | ❌ W0 | ⬜ pending |
| 01-06-T2 | 06 | 4 | RUN-02, FIX-02 | integration | `/bin/bash checks/l0-replay.sh`, full lane | `l0.assertions` | ❌ W0 | ⬜ pending |
| 01-07-T1 | 07 | 5 | FND-03 | integration (tracer) | build chain + `/bin/bash checks/l0-controls.sh` + `--control` | `controls.no-failure` | ❌ W0 | ⬜ pending |
| 01-07-T2 | 07 | 5 | RUN-02 | integration | `/bin/bash checks/seed-determinism.sh`, `/bin/bash checks/poison-differential.sh` + `--control` (planted uninitialised field on a probe build; the control skips the live-tree marker check), full lane | `seed.nondeterministic`, `poison.diverged`, `poison.marker` (live tree only) | ❌ W0 | ⬜ pending |
| 01-08-T1 | 08 | 6 | PRF-04 | integration (tracer) | build chain + `/bin/bash checks/refusal-twin.sh` + `--control` | `refusal.state-changed` | ❌ W0 | ⬜ pending |
| 01-08-T2 | 08 | 6 | PRF-04, COR-01 | integration | `/bin/bash checks/alloc-injection.sh` + `--control`, `consumer-ctest.sh` | `alloc.no-failure-observed` | ❌ W0 | ⬜ pending |
| 01-08-T3 | 08 | 6 | PRF-04 | unit (CTest) | `/bin/bash checks/consumer-ctest.sh` (contract_*), full lane | `ctest.inventory` | ❌ W0 | ⬜ pending |
| 01-09-T1 | 09 | 7 | COR-01 | static (tracer) | `/bin/bash checks/core-purity.sh` + `--control` | `purity.section` | ❌ W0 | ⬜ pending |
| 01-09-T2 | 09 | 7 | COR-01 | static + mutation | `/bin/bash checks/core-purity-mutations.sh`, `/bin/bash checks/facade-imports.sh` + `--control` (facade compiled with `-fno-stack-protector`; allowed: core-defined `xkq_core_*` refs + allowlisted memory primitives; controls: allowlist minus memset, planted `printf`, planted `clock_gettime`) | `mutations.undetected`, `facade.import-unlisted` (wrong-reason sentinel `facade.plant-undetected`) | ❌ W0 | ⬜ pending |
| 01-09-T3 | 09 | 7 | COR-01 | static + mutation | `/bin/bash checks/wasm-core-object.sh` (`llvm-nm -u` empty) + `--control` (planted memset and host call), full lane | `wasm.import` (wrong-reason sentinel `wasm.plant-undetected`) | ❌ W0 | ⬜ pending |
| 01-10-T1 | 10 | 8 | FIX-01, FIX-02 | static (tracer) | `/bin/bash checks/check-ledger.sh` + `--control` | `ledger.hash` | ❌ W0 | ⬜ pending |
| 01-10-T2 | 10 | 8 | FIX-04 | static | `/bin/bash checks/check-rights.sh --history` + `--control` (one primary finding per file by token precedence; 32 KiB plant yields only `rights.rom-header`) | `rights.rom-header` (summary `suppressed=N`) | ❌ W0 | ⬜ pending |
| 01-10-T3 | 10 | 8 | FIX-01, FIX-04 | static + control | `/bin/bash checks/rights-detectors.sh`, full lane | `detectors.missed` | ❌ W0 | ⬜ pending |
| 01-11-T1 | 11 | 9 | PRF-02, PRF-03, PRF-04 | static (tracer) | `scripts/check.sh --lane required` (exception: reads the run's results) | `claim.evidence-not-passed` | ❌ W0 | ⬜ pending |
| 01-11-T2 | 11 | 9 | PRF-02 | static + corpus | `/bin/bash checks/claim-lint.sh` + `--corpus` + `--control` (quoted owner replies `owner_reply=` / `> owner: ` skipped and counted as `quoted-skipped=N`) | `lint.corpus-mismatch` | ❌ W0 | ⬜ pending |
| 01-11-T3 | 11 | 9 | FND-07 | static | `/bin/bash checks/check-names.sh`, full lane | `names.symbol` | ❌ W0 | ⬜ pending |
| 01-12-T1 | 12 | 10 | FND-04 | integration (tracer) | `scripts/check.sh --lane required` (exception: binds the run's results) | `identity.build-id` | ❌ W0 | ⬜ pending |
| 01-12-T2 | 12 | 10 | FND-04 | integration | `/bin/bash checks/identity-determinism.sh` (mini runs over a mini checks dir, exit 0, no RECONCILE) + `--control` | `identity.nondeterministic`, `identity.mini-run` | ❌ W0 | ⬜ pending |
| 01-12-T3 | 12 | 10 | PRF-02 | integration | full lane (claim summary; claim lines carry worktree=clean\|dirty) | summary line absent, `identity.claim-worktree` | ❌ W0 | ⬜ pending |
| 01-13-T1 | 13 | 11 | FND-08 | static (tracer) | `/bin/bash checks/language-record.sh` + `--control` | `record.thresholds-changed` | ❌ W0 | ⬜ pending |
| 01-13-T2 | 13 | 11 | FND-08 | measured lane | `scripts/check.sh --lane measured` | no-control (measurement); `measure.tree-changed`, `measure.impl-mismatch` | ❌ W0 | ⬜ pending |
| 01-13-T3 | 13 | 11 | FND-08 | spike (network, outside check) | spike output greps (result or `measured=no-network`; `owner_checkout_unchanged=yes` required on both branches, the EXIT trap always re-fingerprints), full lane | `spike.owner-checkout-changed` | ❌ W0 | ⬜ pending |
| 01-14-T1 | 14 | 12 | FND-08 | tracer-rust lane | `/bin/bash checks/rust-toolchain.sh` + `--control` (or marker `Rust untraced (G1 declined)`); toolchain resolved via `scripts/lib/rust-env.sh` (absolute homes, PATH, `RUSTUP_TOOLCHAIN`, `RUSTUP_AUTO_INSTALL=0`) | `rust.version` | ❌ W0 | ⬜ pending |
| 01-14-T2 | 14 | 12 | FND-08, COR-01 | integration (tracer) | `XKQ_CORE_IMPL=rust` build chain + `l0-replay.sh` + `test ! -e rs/target`, full lane (exception: proves C17 lane unchanged) | ASSERT-FAIL in Rust replay; `rs/target` created | ❌ W0 | ⬜ pending |
| 01-15-T1 | 15 | 13 | FND-08 | integration (tracer) | `/bin/bash checks/tracer-rust-equivalence.sh` + `--control` | `rust.digest-mismatch` | ❌ W0 | ⬜ pending |
| 01-15-T2 | 15 | 13 | COR-01 | static + mutation | `scripts/check.sh --lane tracer-rust` + `test ! -e rs/target` (every cargo run uses an absolute target dir under CHECK_OUT) | `rust.core-deps`, `mutations.undetected` | ❌ W0 | ⬜ pending |
| 01-16-T1 | 16 | 14 | FND-08 | spike (network, outside check) | spike output greps for both Rust routes (incl. `toolchain_declined=yes\|no`) + `test ! -e rs/target` | `spike.owner-checkout-changed` | ❌ W0 | ⬜ pending |
| 01-16-T2 | 16 | 14 | FND-08 | static | `/bin/bash checks/language-record.sh` + `--control-verdict`, full lane (T2 = D-06 veto: every route `toolchain_declined=yes`; build/check failure under an accepted toolchain is a `gate2a-*` finding capping confidence at medium) | `record.verdict-inconsistent`, `record.pending-cells` | ❌ W0 | ⬜ pending |
| 01-17-T1 | 17 | 15 | FND-08 | owner decision (G2) | checkpoint (blocking-human) | n/a | n/a | ⬜ pending |
| 01-17-T2 | 17 | 15 | FND-08 | static | `/bin/bash checks/language-record.sh` | `record.unconfirmed` | ❌ W0 | ⬜ pending |
| 01-17-T3 | 17 | 15 | FND-08 | integration | `/bin/bash checks/inventory-lint.sh`, full lane | inventory tombstone / E_ORPHAN / required lane | ❌ W0 | ⬜ pending |

Requirement-to-check summary (original research mapping, kept for traceability):

| Requirement | Behavior | Test Type | Automated Command | File Exists | Status |
|-------------|----------|-----------|-------------------|-------------|--------|
| FND-01 | Runner exits 0 on all-pass, non-zero on any failure | integration | `checks/checker-selftest.sh` | ❌ W0 | ⬜ pending |
| FND-02 | Removed/unregistered/skipped/cancelled/timeout/duplicate/stale/extra-record rows each fail with the right `E_*` | integration | `checks/checker-selftest.sh`, `checks/inventory-lint.sh` | ❌ W0 | ⬜ pending |
| FND-03 | Control passes only on exit 1 + `FAIL-REASON` | integration | `checker-selftest` control cases; `l0-controls` row | ❌ W0 | ⬜ pending |
| FND-04 | Identity record deterministic; stale/foreign artifact rejected; no path leaks | integration | `checks/identity-determinism.sh`, `checks/identity-validate.sh` | ❌ W0 | ⬜ pending |
| FND-07 | Prefix applied to symbols/ids/package names/magics; ADR exists | static | `checks/check-names.sh` | ❌ W0 | ⬜ pending |
| FND-08 | `LANGUAGE-DECISION.md` sections and thresholds present, status field | static | `checks/language-record.sh` | ❌ W0 | ⬜ pending |
| FIX-01 | Every binary has a ledger row and vice versa | static+control | `checks/check-ledger.sh` | ❌ W0 | ⬜ pending |
| FIX-02 | `gen-l0.sh` output hash equals ledger; two builds identical | integration | `checks/gen-l0-repro.sh` | ❌ W0 | ⬜ pending |
| FIX-04 | Rights tripwire fires on ROM-shaped blobs (pair and confirmed byte-sum tiers) and token-shaped secrets; passes clean tree and bare prefixes | static+control | `checks/check-rights.sh --root <tmp>`, `checks/rights-detectors.sh` | ❌ W0 | ⬜ pending |
| PRF-02 | Claim lint rejects banned phrases, accepts the L0 claim | static+control | `checks/claim-lint.sh` | ❌ W0 | ⬜ pending |
| PRF-03 | Claim rung equals highest cited passed check rung | static | `checks/claim-check.sh` | ❌ W0 | ⬜ pending |
| PRF-04 | Refused load/unsupported profile leaves state unchanged, incl. alloc failure at every ordinal | integration (ASan+UBSan) | `checks/refusal-twin.sh`, `checks/alloc-injection.sh`, CTest `contract_*` | ❌ W0 | ⬜ pending |
| COR-01 | Core object imports/sections/float/asm/clock purity; planted violations fail | static+mutation control | `checks/core-purity.sh`, `checks/facade-imports.sh` | ❌ W0 | ⬜ pending |
| RUN-02 | Recording parser accepts good, refuses every violation; replay deterministic | unit+integration | CTest `recording_accept_good`, `recording_refuse_*` via `checks/consumer-ctest.sh`; `checks/l0-replay.sh` | ❌ W0 | ⬜ pending |

*Status: ⬜ pending · ✅ green · ❌ red · ⚠️ flaky*

---

## Wave 0 Requirements

- [ ] `scripts/check.sh`, `checks/inventory.tsv`, `checks/checker-selftest.sh` — runner and self-test (FND-01..03)
- [ ] `checks/tests.expected` and the `ctest -N` diff wrapper
- [ ] `consumer/` harness skeleton (assertions, allocation hook, SHA-256, recording parser)
- [ ] `fixtures/LEDGER.tsv`, `checks/check-ledger.sh`, `checks/check-rights.sh`
- [ ] `claims/RUNGS.md`, `claims/l0-harness-001.claim`, `profiles/diagnostic-only.profile`, `tests/lint/{good,bad}/`
- [ ] Framework install: none on the C17 path; Rust toolchain only after owner gate G1

---

## Manual-Only Verifications

| Behavior | Requirement | Why Manual | Test Instructions |
|----------|-------------|------------|-------------------|
| Owner confirms the implementation language (gate G2) | FND-08 | Material product/authority decision; Phase 1 closes only on owner confirmation | Review `LANGUAGE-DECISION.md`, record the decision |
| Owner accepts Rust toolchain acquisition (gate G1) | FND-08 | External acquisition needs owner authority | Approve or decline in the plan's decision checkpoint |
| Owner selects the neutral prefix and acknowledges Phase 1 deviations (plan 01-01 Task 2: DEV-01..03, AMD-01..02) | FND-07 | Amends locked decision text; only the owner may do so; the prefix becomes one-way once recordings are committed | Reply at the 01-01 decision checkpoint; the reply is quoted verbatim in `docs/decisions/phase1-deviations.md` and the ADR |

---

## Validation Sign-Off

- [ ] All tasks have `<automated>` verify or Wave 0 dependencies
- [ ] Sampling continuity: no 3 consecutive tasks without automated verify
- [ ] Wave 0 covers all MISSING references
- [ ] No watch-mode flags
- [ ] Feedback latency < 30s
- [ ] `nyquist_compliant: true` set in frontmatter

**Approval:** pending
