---
phase: 02-65c816-cpu-and-bus-contract
reviewed: 2026-11-10T22:28:38Z
depth: standard
files_reviewed: 89
files_reviewed_list:
  - CMakeLists.txt
  - c/core/bus.inc
  - c/core/cpu_exec.inc
  - c/core/cpu_modes.inc
  - c/core/cpu_special.inc
  - c/core/cpu_tables.inc
  - c/core/power_on.inc
  - c/core/sched.inc
  - c/core/sys.c
  - c/core/sys.h
  - checks/build-relocate.sh
  - checks/check-ledger.sh
  - checks/check-names.sh
  - checks/checker-selftest.sh
  - checks/claim-check.sh
  - checks/core-mutants.sh
  - checks/core-purity-mutations.sh
  - checks/core-purity.sh
  - checks/core-tests.expected
  - checks/core-tests.sh
  - checks/cpu-implemented.txt
  - checks/cpu-optable.sh
  - checks/cpu-tables-repro.sh
  - checks/cpu-vectors-controls.sh
  - checks/cpu-vectors.pins
  - checks/cpu-vectors.sh
  - checks/identity-determinism.sh
  - checks/identity-validate.sh
  - checks/inventory.ids
  - checks/inventory.tsv
  - checks/lane-budget.tsv
  - checks/mutants.tsv
  - checks/power-on-golden.sh
  - checks/rights-detectors.sh
  - checks/scheduler-adr.sh
  - checks/seed-sweep.sh
  - checks/ssts65816-upstream-pin.sh
  - checks/ssts65816-waivers.tsv
  - claims/RUNGS.md
  - claims/core-bus-001.claim
  - claims/core-power-on-001.claim
  - claims/core-scheduler-001.claim
  - claims/cpu-65816-001.claim
  - docs/adr/0002-bus-contract.md
  - docs/adr/0003-scheduler-and-stall-seam.md
  - docs/checks.md
  - docs/cpu/design.md
  - docs/cpu/mini-vectors.md
  - docs/cpu/opcodes.tsv
  - docs/cpu/recipes.tsv
  - docs/decisions/G3-ssts65816.md
  - docs/decisions/phase2-deviations.md
  - docs/identifiers.tsv
  - docs/lessons.md
  - docs/power-on.md
  - docs/power-on.tsv
  - docs/rights-guard.md
  - fixtures/LEDGER.tsv
  - fixtures/cpu/controls.txt
  - fixtures/cpu/mini-vectors.jsonl
  - fixtures/cpu/parser-cases.txt
  - fixtures/licenses/MIT.txt
  - fixtures/seed/golden-v1.tsv
  - fixtures/seed/sweep-seeds.txt
  - fixtures/third-party/ssts-65816/MANIFEST.tsv
  - fixtures/third-party/ssts-65816/sample.jsonl
  - profiles/cpu-65816-flat.profile
  - scripts/g3-precondition.sh
  - scripts/gen-cpu-tables.sh
  - scripts/item-b-precondition.sh
  - scripts/lane-budget.sh
  - scripts/lib/coretests.sh
  - scripts/lib/identity-runs.sh
  - scripts/lib/identity.sh
  - scripts/lib/purity.sh
  - scripts/ssts65816-fetch.sh
  - scripts/ssts65816-select.sh
  - scripts/tree-hash.sh
  - tests/bus/unmapped.expect
  - tests/checks/identity-runs.sh
  - tests/checks/relocate-build-reuse.sh
  - tests/checks/tree-hash.sh
  - tests/core/CMakeLists.txt
  - tests/core/core_tests.c
  - tests/core/cpu_vectors.c
  - tests/core/poweron_ref.c
  - tests/core/poweron_ref.h
  - tests/core/vecjson.c
  - tests/core/vecjson.h
findings:
  critical: 1
  warning: 2
  info: 1
  total: 4
  necessity: 0
status: issues_found
---

# Phase 02: Code Review Report

**Reviewed:** 2026-11-10T22:28:38Z
**Depth:** standard
**Files Reviewed:** 89
**Status:** issues_found

## Summary

Static review covered the 89 changed non-planning paths listed above; `AGENTS.md` was context only. No runtime commands, builds, tests, or lanes were run under the existing H8 stop. `c/core/cpu_tables.inc` was checked against its generator and recipe source with spot checks, and the large vendored vector sample received structural and spot inspection rather than exhaustive line review. No ignored caches or full upstream vector payload were reviewed.

The confirmed core issue is that an unrestricted u64 hold can wrap the master clock when an access cost is added. A separate width mismatch truncates long stalls in trace records. The identity hash also loses trailing newlines in symlink targets, and the rung guide still describes the pre-Phase-2 claim set. The existing H8/Plan 02-11 Task 3 stop remains: the scheduled vector/seed runs and required checks passed, but both recorded idle budget measurements exceeded the 150-second ceiling (175.81 and 234.72 seconds). This review does not clear that stop.

## Critical Issues

### CR-01: An accepted hold can wrap the master clock

**File:** `c/core/bus.inc:249-252`
**Issue:** `xkq_core_bus_hold` accepts any `uint64_t until`, including values near `UINT64_MAX`. The next access uses that value as `start` and stores `start + cost` in `s->clock` (`bus.inc:197,232,243`). For example, a hold at `UINT64_MAX - 3` followed by an 8-clock access wraps the clock to a small value. This violates the monotone-time invariant; a subsequent `xkq_core_sys_run` can run far past the requested interval or report progress from a regressed clock. The target guard in `sched.inc:79` limits only the requested target, not holds or the debug injector's `clock + inj_len` calculation.
**Fix:** Bound requested holds and injected lengths before addition so `start + maximum access cost` stays within the scheduler's supported time range, and guard every time addition before updating state. Refuse or fault on an out-of-range request instead of accepting a deadline that can wrap.

## Warnings

### WR-01: Long stalls are truncated in each trace record

**File:** `c/core/bus.inc:163-167`
**Issue:** `start - s->clock` is a `uint64_t` and is added intact to `stall_total`, but `bus_stall` returns `(uint32_t)st`. A legal hold more than `UINT32_MAX` clocks away therefore records a truncated per-access stall and folds only that truncated value, while the state total records the full delay. The hold API has no documented 32-bit limit.
**Fix:** Either widen the per-record stall field and trace encoding (updating the D-12 record contract), or reject any hold whose resulting per-access stall cannot be represented before applying it.

### WR-02: Symlink target hashing drops trailing newline bytes

**File:** `scripts/tree-hash.sh:32-34`
**Issue:** Command substitution strips trailing newline bytes from `readlink` output. A symlink to `target` and a symlink to `target` followed by one or more newline bytes therefore produce the same target string and the same content digest. Two different clean Git trees can consequently share `source_tree_sha256`, weakening the source identity used by check records and build IDs. The hash regression fixture covers spaces, tabs, backslashes, and dangling links but not newline-ending symlink targets.
**Provenance:** This expression predates the Phase 2 batching optimization; that optimization preserved the old symlink behavior. The defect is in the current identity mechanism, rather than a regression introduced by batching regular files.
**Fix:** Hash the `readlink` output as a stream instead of capturing it in command substitution, so its newline terminator preserves distinctions between targets with different trailing newline bytes. Add a fixture with two links whose targets differ only by trailing newline bytes and require different tree hashes.

## Info

### IN-01: The rung guide describes a stale claim set

**File:** `claims/RUNGS.md:6-7`
**Issue:** The guide says “the only claim is diagnostic-only at rung L0,” but this change adds current Phase 2 claims and `cpu-65816-001.claim` is L1. Readers can use this as an incorrect summary of the project's current claim scope.
**Fix:** Say that the earlier harness claim is L0 and that Phase 2 adds model-contract L0 claims plus a component-only CPU L1 vector claim; retain the statement that no hardware profile is confirmed.

---

_Reviewed: 2026-11-10T22:28:38Z_
_Reviewer: the agent (gsd-code-reviewer)_
_Depth: standard_
