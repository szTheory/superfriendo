---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "08"
subsystem: runtime-qualification
tags: [c17, cmake, throughput, runtime-window, evidence]
requires:
  - phase: 04-headless-runner-and-installed-artifact-proof
    provides: installed C runner, package identity, canonical required lane, and hosted-workflow proposal
provides:
  - locally reviewable, fail-closed proposals for independent required-lane and throughput windows
  - synthetic checks for exact approval, immutable source/package snapshots, evidence safety, and throughput report schema
affects: [04-09, 04-10]
actuals:
  tokens: 9000
  tasks: 1
  commits: 9
tech-stack:
  added: []
  patterns: [single-use approval records, content-addressed runtime snapshots, strict throughput report schema]
key-files:
  created:
    - checks/perf-throughput.sh
    - docs/decisions/phase4-runtime-windows.md
    - docs/performance.md
    - scripts/phase4-runtime.sh
  modified:
    - consumer/replay.c
    - checks/inventory.tsv
    - docs/checks.md
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-VALIDATION.md
key-decisions:
  - "Keep the local required lane, three-sample throughput measurement, and hosted CI as separate approval windows."
  - "Run future approved local commands from a validated, content-addressed source/package snapshot and refuse symlinked evidence paths."
  - "Do not optimize the production required lane or claim recovery from the 319.13-second overrun before the bounded evidence exists."
patterns-established:
  - "Bind owner approval to one candidate, exact artifacts, host, workload, counts, timeouts, and a single-use receipt."
  - "Use synthetic controls to exercise refusal paths without consuming runtime windows."
requirements-completed: []
coverage:
  - id: D1
    description: "Reviewable local runtime proposal and fail-closed synthetic controls."
    requirement: PRF-10
    verification:
      - kind: other
        ref: "/bin/bash checks/perf-throughput.sh --selftest-math"
        status: pass
      - kind: other
        ref: "/bin/bash scripts/phase4-runtime.sh --plan-check && /bin/bash scripts/phase4-runtime.sh --approval-check"
        status: pass
    human_judgment: false
  - id: D2
    description: "Owner selection of the exact local required-lane and throughput windows for the final candidate."
    requirement: PRF-10
    verification: []
    human_judgment: true
    rationale: "The owner must explicitly authorize real runtime/resource consumption after reviewing the final source, package, workload, and host identities."
duration: 175min
completed: 2026-11-12
status: halted
---

# Phase 4 Plan 08: Runtime proposals and refusal controls prepared; local windows await owner decision

**The local required-lane and throughput entrypoints are bound to exact approval and snapshot checks, while all runtime execution remains stopped.**

## Accomplishments

- Added the fixed-workload throughput probe and an inventoried arithmetic/control
  row. Its report validator accepts the complete 32-field runner schema and
  checks unique fields, derived time/rate, workload identity, and observation
  digests.
- Added separate one-run required-lane and three-sample throughput proposals.
  The gate validates the approval snapshot and candidate/artifact identities,
  runs candidate helpers from the immutable snapshot, and records one-use
  consumption before work begins.
- Added synthetic controls for shell-safe argument passing, malformed or failed
  hashes, stale or reused approvals, source/package/helper drift, throughput
  report errors, and symlinked evidence paths.
- Recorded the original 319.13-second overrun as still above 240 seconds. The
  150/240-second limits, four-job cap, all required rows/controls/timeouts,
  fourteen mutants plus none, and no-retry policy remain unchanged.

## Verification

- Passed `/bin/bash checks/perf-throughput.sh --selftest-math`,
  `/bin/bash scripts/phase4-runtime.sh --plan-check`, and the synthetic
  `--approval-check`.
- The throughput inventory control returned its expected negative-control
  token, `throughput.runtime-control`; inventory lint and Bash 3.2 compatibility
  passed.
- The history rights scan and all 35 rights detector controls passed.
- Independent code review found no remaining critical or warning findings. It
  retains one informational suggestion to split the long replay orchestration.
- After this summary is committed, the focused installed-package selftest and
  read-only `scripts/phase4-runtime.sh --plan` are run to print the final exact
  candidate/artifact/host hashes. That output is shown at the owner checkpoint;
  it is not copied into tracked files because doing so would change the bound
  candidate.

## Not executed

No canonical required lane, throughput sample, hosted run, source upload,
repository creation, or production optimization was performed. The exact local
runtime windows remain unapproved. LLVM/Wasmtime notice review is still required
before any future hosted installation.

## Owner decision still needed

After the final read-only proposal prints the exact commit/tree, package and
workload hashes, and host facts, the owner may separately approve:

1. One `/bin/bash scripts/check.sh --lane required --require-clean` run under
   the unchanged 150-second idle / 240-second loaded targets and four-job cap.
2. Exactly three fresh throughput samples, zero warmups, 60 seconds per sample
   and 180 seconds total.

Either window may remain stopped. A failed or timed-out run consumes its own
window and does not retry. Hosted CI is independently stopped until repository
setup and its separate runtime authority are available.

## Task commits

Review fixes were committed individually: `cd8b6f5`, `ea18ed1`, `5563dc9`,
`273e7a2`, `e235a08`, `f090deb`, `7f2e4f8`, and `f41bed2`. The final Plan 08
source/proposal and planning record commit is added after this summary is
validated.

## Next actor

The assistant runs the focused package check and final read-only proposal after
the clean commit. Then the owner reviews the exact bound local windows and acts
next by approving both, naming a subset, or preserving the stops. No runtime
command runs before that explicit choice.

---
*Phase: 04-headless-runner-and-installed-artifact-proof*
*Updated: 2026-11-12*
