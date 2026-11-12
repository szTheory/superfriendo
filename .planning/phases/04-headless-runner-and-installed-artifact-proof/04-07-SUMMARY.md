---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "07"
subsystem: ci
tags: [github-actions, cmake, macos, wasmtime, evidence]
requires:
  - phase: 04-headless-runner-and-installed-artifact-proof
    provides: canonical required lane, installed runner, local WASI target
provides:
  - locally reviewable macOS required-workflow proposal and fail-closed policy checks
  - explicit native CMake developer path with optional Docker for WASI SDK setup
affects: [04-08, 04-10]
actuals:
  tokens: 16700
  tasks: 2
  commits: 2
tech-stack:
  added: [GitHub Actions workflow proposal, Bash CI policy/preflight checks]
  patterns: [exact event-block validation, repository Actions disabled until runtime-window approval, local-only configuration report]
key-files:
  created:
    - .github/workflows/required.yml
    - checks/ci-workflow.sh
    - scripts/ci-environment.sh
    - docs/decisions/G5-hosting.md
  modified:
    - docs/checks.md
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-SOURCE-AUDIT.md
key-decisions:
  - "Native CMake with host Apple Clang remains the local C path; Docker stays optional for a containerized WASI SDK workflow."
  - "Keep repository Actions disabled until a separate runtime-window approval; enabling the proposed workflow also enables recurring push and pull-request runs."
patterns-established:
  - "The workflow policy checker compares the full trigger block and exact action/tool pins."
  - "Authority and evidence self-tests use synthetic local fixtures; they never create external resources or claim hosted qualification."
requirements-completed: []
coverage:
  - id: D1
    description: "Reviewable local required-workflow proposal with pinned tools/actions and synthetic refusal controls."
    verification:
      - kind: other
        ref: "/bin/bash checks/ci-workflow.sh --selftest"
        status: pass
    human_judgment: false
  - id: D2
    description: "Exact private hosting, source upload and recurring spend authority."
    verification:
      - kind: manual_procedural
        ref: "docs/decisions/G5-hosting.md#decision-record — owner approved exact scope on 2026-11-12"
        status: pass
    human_judgment: false
duration: 85min
completed: 2026-11-12
status: complete
---

# Phase 4 Plan 07: Local CI proposal prepared; G5 private scope approved

**A pinned, locally checked macOS CI proposal is ready; repository creation, upload and hosted execution remain blocked at G5.**

## Accomplishments

- Added a one-job `macos-15` workflow with read-only repository permissions,
  immutable action pins, one canonical required-lane invocation, bounded tool
  acquisition and seven-day failure-evidence retention.
- Added an explicit local toolchain preflight and synthetic policy/evidence
  checks. The full trigger block, job/permission shape, action and tool pins,
  authority fields, license records and missing/skipped/cancelled evidence are
  checked. The local report is configuration-only.
- Recorded the local DX recommendation: native CMake and host Apple Clang are
  the default; Docker is optional for contributors who prefer containerized
  WASI SDK setup.
- Recorded that repository Actions must be disabled before source upload and
  stay disabled until a separate runtime-window approval. This prevents the
  workflow's automatic events from running before that gate.

## Verification

- Passed Bash syntax checks, environment and workflow self-tests, workflow YAML
  parsing, inventory/claim lint, and `git diff --check`.
- Passed the local macOS preflight with Bash 3.2.57, CMake 4.4.3, Apple Clang
  21.0.0, LLVM 21.1.8, Wasmtime 50.0.1, and Node 26.10.0.
- Passed the history rights scan (408 files / 1,001 blobs) and all 35 rights
  detector controls.
- Standards review found no issues. Spec review found three issues: trigger
  widening was not rejected, automatic workflow triggers could precede the
  runtime window, and several pin/license refusal cases lacked fixtures. All
  three were fixed and covered by synthetic controls.
- Confirmed that authority and external-action entrypoints refuse without a
  source commit/tree binding and the separate runtime-window approval; the
  evidence checker rejects a missing evidence directory.

## Not executed

No required lane, acquisition/download, repository creation, source upload,
hosted workflow or hosted evidence collection was run. The old 319.13-second
required-lane result remains over the 240-second ceiling; no full-lane or
throughput window is renewed. LLVM and Wasmtime bundled notice inventories
still need review before hosted installation.

## Approved scope and external status

The owner approved private `szTheory/xkq`, upload of tracked source and full
history, and the recurring trigger exposure: each enabled push, pull-request or
manual run can cost up to $1.24 in listed macOS compute, without a monthly cap;
the account billing plan remains unknown. The G5 approval is recorded in
`docs/decisions/G5-hosting.md`.

The repository endpoint returns 404, and the connected GitHub tools do not
provide repository creation or full-history push. Project policy requires using
that connector for GitHub changes, so creation and upload are approved but have
not happened. Keep Actions disabled until the separate one-run runtime-window
approval. LLVM and Wasmtime bundled notice inventories must be reviewed before
tool installation. Bind the exact source commit/tree and rerun the rights-history
scan against the upload payload immediately before upload.

FND-05/FND-06 and Phase 4 remain incomplete because no remote workflow has run.

## Task commit

1. Task 1 — `ee5c5b0` (`ci: prepare local hosted workflow proposal`)
2. Task 2 — `e495f4c` (`docs: record G5 private CI approval`)

## Next actor

Continue with Plan 04-08's local runtime proposal and controls. The owner does
not need to act again on the G5 scope. Before Plan 04-10 can create/upload, the
GitHub connector needs repository-creation and full-history-push capability; no
hosted run can start before the separate runtime-window approval.

---
*Phase: 04-headless-runner-and-installed-artifact-proof*
*Updated: 2026-11-12*
