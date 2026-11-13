---
created: 2026-11-11
title: Qualify required-check runtime on an identified controlled workload in Phase 4
area: validation
owner: Phase 4 planner, implementer and verifier
source: Owner-approved Phase 3 aggregate runtime-gate deferral
status: pending
files:
  - scripts/phase4-runtime.sh
  - scripts/check.sh
  - scripts/lane-budget.sh
  - checks/lane-budget.tsv
  - docs/decisions/phase3-runtime-gate-proposal.md
---

The owner selected "Defer timing gate to Phase 4 (Recommended)" after the clean,
reviewed eadd786 run passed all 39 required checks/controls but measured 319.13s
against loaded240s at load51/18CPUs. The budget result remains over; the targets
remain150s idle/240s loaded. No extra full-run window was granted.

Include this follow-up in Phase4 planning and disposition before phase close:

- Establish a reproducible required-check wall-time baseline with exact source,
  content, recording, profile, output, host and resource conditions recorded.
- Keep validation-harness cost distinct from PRF-10 emulated throughput; this
  deferral completes neither measurement and implies no hardware accuracy.
- Preserve every required check/control,14mutants+none,fourjobs and row timeouts.
  Do not silently raise targets or renew a stopped run window.
- Evaluate the measured Git-history extraction opportunity before any patch:
  identical829blobs took11.977s individually versus0.212s batched, but this was
  a measurement-only Python prototype and does not authorize a dependency,
  detector change, persistent cache, extra concurrency or a guaranteed79s saving.
- Any production optimization needs equal-workload evidence and complete rights
  detector/security verification. Any further policy change requires its actual
  authority; no blind retry, unrelated process stop or invented readiness rule.

See the approved decision, Phase3 preapproval runtime record and diagnosed
session for exact limits, evidence and consumed probes. G4/profile authority is
independent from this runtime follow-up.

## Phase 4 disposition (2026-11-12)

Status remains **pending**. The one owner-approved candidate run took 555.93s,
passed 26/42 required rows, and exceeded the unchanged loaded 240s target. The
run exposed read-only candidate-snapshot copies breaking mutation controls,
read-only `build/check` cleanup residue, a package-path allowlist mismatch and
an S0 replay assertion failure. No full-lane retry was authorized or performed.
The separately approved three throughput samples passed, but throughput does
not satisfy the wall-time gate.

**Owner:** project owner. **Next action:** if another full-lane qualification is
wanted, first review a corrected, focused candidate and a new exact one-run
proposal. A new run needs a new approval; the consumed allowance does not renew
it. Hosted CI remains a separate unapproved window.

## Focused reduction update (2026-11-13)

Status remains **pending**. Before another full lane, a cheap `core-mutants`
preflight now validates all 14 source replacements, the no-op control and the
declared core/vector test targets before compiling any mutant. The normal row
also shares unchanged test translation-unit objects only within that invocation
and only while the mutation/include contract proves them independent; path/time
macros, included `.inc`/`.c` sources and duplicate suite declarations are
checked before that path is enabled. Future table changes outside `c/core/*.inc`
take the old per-mutant compile path.

The focused row passed all 14 mutants and its controls. One before/after sample
measured 88s and 71s respectively, but host load differed, so this does not
prove the required lane meets 150/240s. The full lane was not run and no retry
allowance was used. Next: complete the checker rights/review gates, rebuild the
installed package for the resulting clean commit, then prepare a fresh exact
proposal. The owner must separately authorize any full-lane run.

The focused review found and fixed one control-ordering gap: the injected bad
table is now rejected before cold or stale fixture generation can compile. The
re-review is clean. On the current candidate, the standalone history rights
scan passed in 32.21s at load 12.79/18 CPUs (422 files, 1,063 historical
blobs). That does not prove why the prior full-lane row timed out. The final
proposal must be regenerated for the latest clean commit; preserve the 120s
rights-row limit, 150/240s lane targets, and no-retry rule.

The one required-lane attempt approved for commit
`54572720be0e001641f81e2415356cec048ad155` was consumed in setup after 0.30s.
A dangling `build/check` symlink caused `mkdir: build/check: No such file or
directory`; no required row ran. The snapshot now owns a real output directory,
and its synthetic control proves the wipe/recreate leaves a pre-existing host
output marker unchanged. The focused review is clean. This attempt does not
renew the allowance: prepare and review a new exact proposal before asking for
a new one-run approval. Keep the 319.13s historical estimate and 240s target
distinct; this setup fix does not claim the runtime gate is met.
