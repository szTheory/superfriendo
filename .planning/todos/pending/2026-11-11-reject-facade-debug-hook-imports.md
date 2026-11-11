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

This is a documented transfer of unimplemented preventive work, not a completed
code fix, accepted risk, public ABI claim, or permission to start Phase 3.
