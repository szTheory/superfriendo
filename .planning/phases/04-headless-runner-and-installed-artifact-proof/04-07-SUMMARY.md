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
  tokens: 16044
  tasks: 1
  commits: 1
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
    verification: []
    human_judgment: true
    rationale: "Repository creation, source/history upload and uncapped recurring hosted billing require the owner's informed decision."
duration: 72min
completed: 2026-11-12
status: halted
---

# Phase 4 Plan 07: Local CI proposal prepared; G5 awaiting owner decision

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
- Confirmed the actual G5 authority check and external-action entrypoint refuse
  while the decision record is pending; the evidence checker rejects a missing
  evidence directory.

## Not executed

No required lane, acquisition/download, repository creation, source upload,
hosted workflow or hosted evidence collection was run. The old 319.13-second
required-lane result remains over the 240-second ceiling; no full-lane or
throughput window is renewed. LLVM and Wasmtime bundled notice inventories
still need review before hosted installation.

## G5 owner decision still needed

The owner said, “I do not see any reason not to; yes, proceed.” This is recorded
as permission to prepare the local proposal. The exact repository, source/history
upload and open-ended recurring trigger costs remain unspecified, so G5 stays
pending. The first uploaded source commit must be bound after local approval and
rechecked for rights immediately before upload.

Recommended target: private `szTheory/xkq`, Actions disabled during upload and
until the separately approved one-run window. Each enabled job has a 20-minute
cap and a maximum currently listed macOS compute cost of $1.24. Push and PR
events can recur without a monthly cap, and the connected account's billing plan
is unknown. Do not enable the workflow until the owner accepts that billing
behavior and the package notices are reviewed.

Plan 07 is halted at its designed blocking-human checkpoint. FND-05/FND-06 and
Phase 4 remain incomplete.

## Task commit

1. Task 1 — `ee5c5b0` (`ci: prepare local hosted workflow proposal`)

## Next actor

The owner chooses the exact hosting/upload scope and recurring spend policy, or
keeps G5 stopped. No external action is authorized while waiting.

---
*Phase: 04-headless-runner-and-installed-artifact-proof*
*Updated: 2026-11-12*
