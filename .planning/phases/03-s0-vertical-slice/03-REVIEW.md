---
phase: 03-s0-vertical-slice
reviewed: 2026-11-11T20:56:01Z
depth: standard
files_reviewed: 51
files_reviewed_list:
  - AGENTS.md
  - c/core/bus.inc
  - c/core/sched.inc
  - c/core/sys.c
  - c/core/sys.h
  - c/facade/facade.c
  - checks/check-ledger.sh
  - checks/check-rights.sh
  - checks/core-mutants.sh
  - checks/core-tests.expected
  - checks/core-tests.sh
  - checks/facade-imports.allow
  - checks/facade-imports.sh
  - checks/identity-validate.sh
  - checks/inventory.ids
  - checks/inventory.tsv
  - checks/lane-budget.tsv
  - checks/mutants.tsv
  - checks/refusal-twin.sh
  - checks/rights-detectors.sh
  - checks/s0-profile.sh
  - checks/s0-replay.sh
  - checks/s0-source.sh
  - checks/scheduler-adr.sh
  - claims/s0-diagnostic-001.claim
  - consumer/expect.c
  - consumer/expect.h
  - consumer/recording.c
  - consumer/recording.h
  - consumer/replay.c
  - consumer/tests/contract.c
  - docs/adr/0002-bus-contract.md
  - docs/adr/0003-scheduler-and-stall-seam.md
  - docs/checks.md
  - docs/decisions/phase3-initial-target-proposal.md
  - docs/decisions/phase3-timing.md
  - docs/identifiers.tsv
  - docs/lessons.md
  - docs/power-on.md
  - docs/power-on.tsv
  - docs/rights-guard.md
  - fixtures/LEDGER.tsv
  - fixtures/s0/diag-s0.spec
  - include/xkq/xkq.h
  - profiles/diagnostic-only.profile
  - profiles/s0-ntsc-lorom.profile
  - scripts/gen-s0.sh
  - scripts/lib/ensure-s0-fixtures.sh
  - scripts/lib/identity.sh
  - tests/core/core_tests.c
  - tools/gen-s0.c
findings:
  critical: 0
  warning: 1
  info: 0
  total: 1
  necessity: 0
status: issues_found
---

# Phase 03: Code Review Report

**Reviewed:** 2026-11-11T20:56:01Z  
**Depth:** standard  
**Files Reviewed:** 51  
**Status:** issues_found

## Summary

The Phase 03 core, facade, headless consumer, checker scripts, fixture generator, and supporting contracts were reviewed. One warning affects the L0 audio assertion oracle: malformed chunks can still contribute their claimed sample count. The current candidate remains diagnostic-only; G4 is pending and the evidence does not qualify a hardware profile.

## Narrative Findings (AI reviewer)

## Warnings

### WR-01: Malformed audio chunks still inflate expectation totals

**File:** `consumer/expect.c:262-272`  
**Classification:** WARNING  
**Issue:** When a chunk has the wrong channel count or fewer bytes than `samples * 4`, the helper sets its local `n` to zero to avoid decoding the malformed payload. It then still adds `d->samples` to `audio_samples_total` and stores `d->samples` as the chunk's observed count. An assertion on `audio.samples_total` can therefore pass using a descriptor's claimed count even though no sample frames were decoded. `consumer/replay.c:598-619` performs the detailed chunk validation only for S0; it calls this helper for L0 chunks without an equivalent validation, weakening the L0 replay oracle.
**Fix:** Validate channel count, format, and payload length for every profile before recording a chunk, and make malformed observations fail or remain unobserved. Accumulate only the validated sample count (`n`), not the untrusted descriptor count.

---

_Reviewed: 2026-11-11T20:56:01Z_  
_Reviewer: the agent (gsd-code-reviewer)_  
_Depth: standard_
