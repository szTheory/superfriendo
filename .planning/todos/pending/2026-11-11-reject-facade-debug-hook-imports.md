---
created: 2026-11-11
title: Enforce facade debug-hook import boundary before Phase 3 facade expansion
area: security
owner: Phase 3 implementation and verifier
source: Phase 02 security audit / T-02-02
status: pending
files:
  - checks/facade-imports.sh
  - checks/facade-imports.allow
  - c/facade/facade.c
---

The Phase 2 audit found that the facade import checker accepts every defined
`xkq_core_*` reference. Current facade and installed header expose no debug entry,
and debug hooks default off, so no current interface exposure was found. The
promised guard against a future debug reference is nevertheless absent.

Before ANY Phase 3 facade expansion, explicitly allowlist permitted core entries
or reject debug-hook references, retaining existing host-import/section checks.
Add a planted reference to a real defined debug hook: the old checker must miss
it and the revised checker must reject it with a precise failure token. Preserve
all current positive checks and existing planted controls. Plan this work as a
predecessor of facade integration, with its focused evidence and canonical gate.

The guard and real-symbol control were implemented in Phase 03 Plan 03-01. This
todo remains pending until the accountable Phase 3 verifier reviews the committed
change and its evidence; the unchanged Phase 2 audit is historical and does not
verify this implementation.

## Execution evidence

- **Implementation owner:** Phase 3 plan executor, responsible for the checker,
  exact failure token and real-symbol plant.
- **Verifier:** the accountable Phase 3 verifier, responsible for independent
  review before this todo is resolved.
- **Old miss:** `build/check/work/facade-imports-control-logs/debug-reference.old-miss.log`
  records the pre-fix checker accepting `xkq_core_debug_set_flat` as a defined
  core reference and exiting 0.
- **New catch:** `build/check/work/facade-imports-control-logs/debug-reference.new-catch.log`
  records `FINDING facade.debug-import xkq_core_debug_set_flat` and
  `FAIL-REASON: facade.debug-import`. The current `--control` also requires the
  real symbol in the plain core's defined-symbol set before it counts detection.
- The required inventory row and control token are unchanged. See
  `docs/checks.md` and `.planning/phases/03-s0-vertical-slice/03-01-SUMMARY.md`
  for the boundary contract and run evidence.
