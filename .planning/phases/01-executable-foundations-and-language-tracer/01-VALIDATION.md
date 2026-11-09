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

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | The project's own runner `scripts/check.sh` (bash 3.2, awk reconciliation); CTest 4.4.3 runs the C consumer cases inside wrapper rows; no external test library |
| **Config file** | `checks/inventory.tsv` (all rows), `checks/tests.expected` (wrapped CTest names) — none exist yet; Wave 0 creates them |
| **Quick run command** | `bash checks/<id>.sh` (each check script is directly runnable) |
| **Full suite command** | `scripts/check.sh --lane required` |
| **Estimated runtime** | ~10 seconds (C17 prototype build+install+consumer measured at ~1.2 s) |

---

## Sampling Rate

- **After every task commit:** Run the single affected `checks/<id>.sh`
- **After every plan wave:** Run `scripts/check.sh --lane required` (plus `--require-clean` once the tree is clean)
- **Before `/gsd-verify-work`:** Full required lane green on a clean tree, identity record and claim lines present, `LANGUAGE-DECISION.md` complete, G2 checkpoint presented
- **Max feedback latency:** 30 seconds

---

## Per-Task Verification Map

Populated by the planner from the final PLAN.md task list. Requirement-to-check mapping (proposed check ids, from research):

| Requirement | Behavior | Test Type | Automated Command | File Exists | Status |
|-------------|----------|-----------|-------------------|-------------|--------|
| FND-01 | Runner exits 0 on all-pass, non-zero on any failure | integration | `checks/checker-selftest.sh` | ❌ W0 | ⬜ pending |
| FND-02 | Removed/unregistered/skipped/cancelled/timeout/duplicate/stale/extra-record rows each fail with the right `E_*` | integration | `checks/checker-selftest.sh`, `checks/inventory-lint.sh` | ❌ W0 | ⬜ pending |
| FND-03 | Control passes only on exit 1 + `FAIL-REASON` | integration | `checker-selftest` control cases; `l0-controls` row | ❌ W0 | ⬜ pending |
| FND-04 | Identity record deterministic; stale/foreign artifact rejected; no path leaks | integration | `checks/identity-determinism.sh`, `checks/check-identity.sh` | ❌ W0 | ⬜ pending |
| FND-07 | Prefix applied to symbols/ids/package names/magics; ADR exists | static | `checks/check-names.sh` | ❌ W0 | ⬜ pending |
| FND-08 | `LANGUAGE-DECISION.md` sections and thresholds present, status field | static | `checks/language-record.sh` | ❌ W0 | ⬜ pending |
| FIX-01 | Every binary has a ledger row and vice versa | static+control | `checks/check-ledger.sh` | ❌ W0 | ⬜ pending |
| FIX-02 | `gen-l0.sh` output hash equals ledger; two builds identical | integration | `checks/gen-l0-repro.sh` | ❌ W0 | ⬜ pending |
| FIX-04 | Rights tripwire fires on ROM-shaped blobs and secrets; passes clean tree | static+control | `checks/check-rights.sh --root <tmp>` | ❌ W0 | ⬜ pending |
| PRF-02 | Claim lint rejects banned phrases, accepts the L0 claim | static+control | `checks/claim-lint.sh` | ❌ W0 | ⬜ pending |
| PRF-03 | Claim rung equals highest cited passed check rung | static | `checks/claim-check.sh` | ❌ W0 | ⬜ pending |
| PRF-04 | Refused load/unsupported profile leaves state unchanged, incl. alloc failure at every ordinal | integration (ASan+UBSan) | `ctest` row `consumer-refusal` | ❌ W0 | ⬜ pending |
| COR-01 | Core object imports/sections/float/asm/clock purity; planted violations fail | static+mutation control | `checks/core-purity.sh`, `checks/facade-imports.sh` | ❌ W0 | ⬜ pending |
| RUN-02 | Recording parser accepts good, refuses every violation; replay deterministic | unit+integration | `ctest` rows `recording-parse`, `l0-replay` | ❌ W0 | ⬜ pending |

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

---

## Validation Sign-Off

- [ ] All tasks have `<automated>` verify or Wave 0 dependencies
- [ ] Sampling continuity: no 3 consecutive tasks without automated verify
- [ ] Wave 0 covers all MISSING references
- [ ] No watch-mode flags
- [ ] Feedback latency < 30s
- [ ] `nyquist_compliant: true` set in frontmatter

**Approval:** pending
