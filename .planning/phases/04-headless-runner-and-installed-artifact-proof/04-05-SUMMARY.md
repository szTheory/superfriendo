---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "05"
subsystem: build-tooling
tags: [wasi-sdk, wasm32-wasip1, cmake, portability, licensing]
requires:
  - phase: 04
    provides: C17 runner, parser, core/facade, and the bounded S0 workload
provides:
  - Exact owner-approved wasi-sdk 27.0 installed and provenance-validated locally
  - Corrected pinned license-source basis and archive notice receipt
  - Executable WASI CMake toolchain preflight with linker alias validation
affects: [04-06, phase-04-portability]
actuals:
  tasks: 3
  duration: not recorded
tech-stack:
  added: []
  patterns:
    - Pin build tools by exact archive digest and keep them project-local.
    - Permit an empty bundled notice inventory only for the exact reviewed SDK and receipt.
key-files:
  created: [.planning/phases/04-headless-runner-and-installed-artifact-proof/04-05-SUMMARY.md]
  modified:
    - docs/decisions/phase4-second-target.md
    - docs/decisions/phase4-wasi-license-basis.tsv
    - scripts/wasm-archive.py
    - scripts/wasm-toolchain.sh
    - scripts/tests/wasm-toolchain-transaction.py
    - checks/inventory.tsv
    - .planning/phases/04-headless-runner-and-installed-artifact-proof/04-VALIDATION.md
key-decisions:
  - "Keep the SDK local at .tools/wasi-sdk-27.0; no project license or SDK redistribution is selected."
  - "Keep native CMake as the canonical workflow; Docker stays optional until a matching v27 image digest and concrete contributor/CI need are established."
  - "Installing the SDK does not itself execute a target; plan 04-06 owns the separate focused replay preconditions."
requirements-completed: []
coverage:
  - id: D1
    description: "The exact approved archive is installed at the local path and the full installed tree matches the pinned archive and receipt."
    verification:
      - kind: integration
        ref: "/bin/bash scripts/wasm-toolchain.sh --install-approved"
        status: pass
      - kind: integration
        ref: "/bin/bash scripts/wasm-toolchain.sh --validate-installed"
        status: pass
      - kind: other
        ref: "2-GiB staged peak guard and du -sk installed-tree measurement"
        status: pass
    human_judgment: false
  - id: D2
    description: "The installed host tools, WASI compiler/linker/sysroot and planned target recipe are present without executing a guest."
    verification:
      - kind: integration
        ref: "/bin/bash scripts/wasm-toolchain.sh --preflight"
        status: pass
      - kind: integration
        ref: "/bin/bash checks/wasm-replay.sh --plan-check"
        status: pass
    human_judgment: false
  - id: D3
    description: "Interrupted-stage recovery and wasm-ld alias invocation fail on the old implementation and pass through the installer transaction test."
    verification:
      - kind: integration
        ref: "/bin/bash scripts/wasm-toolchain.sh --selftest-plan"
        status: pass
      - kind: other
        ref: "/bin/bash checks/check-rights.sh --history"
        status: pass
      - kind: other
        ref: "/bin/bash checks/inventory-lint.sh"
        status: pass
    human_judgment: false
duration: not recorded
completed: 2026-11-12
status: complete
---

# Phase 4 Plan 5: Pinned WASI Toolchain and Portability Path

Plan 05 installs the exact approved WASI SDK as a local build tool. The archive
is hash-verified, its empty notice inventory is bound to the corrected pinned
source-license basis, and its installed tree is validated against the retained
archive. The owner left the project license unselected and did not authorize
SDK redistribution.

## Accomplishments

- Recorded the follow-up owner reply authorizing local installation under the
  corrected license basis. The earlier acquisition reply remains preserved.
- Verified the pinned archive identity: 113,649,205 bytes,
  `055c3dc2766772c38e71a05d353e35c322c7b2c6458a36a26a836f9808a550f8`, with
  12,817 members. The bundle contains no license/notice-named files; the empty
  inventory is bound to the corrected source-basis hash
  `a2ba455d6cf27fd9b55a03d5a5dcc6f2b91d29a7ca0e548bc352fcdc4ebf2b10`.
- Installed only to `.tools/wasi-sdk-27.0`, with no global PATH, package-manager,
  shell-profile or auto-update change. The staged peak check passed below 2 GiB;
  the installed tree is 525,709,312 allocated bytes by `du -sk`. The precise
  transient staging peak was not retained in the install output.
- Validated the retained archive, manifest, installed tree and receipt. SDK
  preflight reports wasi-sdk clang 20.1.8, LLD 20.1.8, a present WASI sysroot,
  CMake 4.4.3, Python 3.14.4 and Wasmtime 50.0.1.
- Fixed a resumed-stage bug: an existing archive with no extracted tree now
  gets re-inspected and safely extracted under its owned staging directory. A
  synthetic transaction check reproduces the missing-tree state and proves the
  resume uses one download.
- Fixed the linker version preflight to invoke `bin/wasm-ld` through its
  verified alias. Calling the resolved `lld` target directly selects LLD's
  generic driver, which had produced a blank version line. The synthetic linker
  now rejects invocation under the generic `lld` name.
- Compared local and Docker-based DX. The recommendation is a project-local
  pinned SDK plus plain CMake as the canonical path, with Docker optional if a
  contributor/CI use case emerges and a matching immutable v27 image is
  verified. The upstream offers a Docker image with CMake/Ninja, but this plan
  did not add Docker or treat a mutable latest tag as the pinned SDK.

## Task Commits

- Task 3 follow-up and install receipt: `8cf6985` (`fix(04-05): resume and
  verify pinned WASI SDK install`).
- Plan completion and state update: recorded in the accompanying documentation
  commit.

## Verification Results

- `/bin/bash scripts/wasm-toolchain.sh --approval-check` — passed against the
  exact owner reply, archive, install path, disk cap and corrected source hash.
- `/bin/bash scripts/wasm-toolchain.sh --selftest-plan` — passed all synthetic
  archive, rights, authority, stage-resume, tree-integrity and linker-alias
  controls. The failed pre-fix run reported `wasm.tree_root`; after the fix the
  same missing-extract transaction passed without a second download.
- `/bin/bash scripts/wasm-toolchain.sh --install-approved` — passed; verified
  the owned stage, extracted manifest, empty notice receipt, footprint limit,
  promotion and SDK preflight. No WASI guest was built or run.
- `/bin/bash scripts/wasm-toolchain.sh --validate-installed` — passed.
- `/bin/bash scripts/wasm-toolchain.sh --preflight` — passed and reported the
  expected host and WASI tool versions; it does not execute a target.
- `/bin/bash checks/wasm-replay.sh --plan-check` — passed; reported
  `RUN-05=unverified replay_not_executed` and confirmed canonical C runner,
  parser and core linkage without configuring or building.
- `/bin/bash checks/inventory-lint.sh` — passed.
- `/bin/bash checks/check-rights.sh --history` — passed; four exact
  false-positive dispositions, 401 current files and 977 blobs.
- `git diff --check` — passed.

These checks establish the local SDK installation and recipe readiness. They do
not establish native/WASI replay equivalence, hardware accuracy, a public
distribution right, a project license, a Docker workflow or a browser claim.
Plan 04-06 owns the one scoped native/WASI semantic replay. Full required-lane,
throughput and hosted-CI gates remain unchanged.

## Next

Proceed to `04-06-PLAN.md` for the same-workload native and WASI proof. Keep its
fuel, filesystem, timeout and output checks intact; do not run a full lane,
throughput sample or hosted job under this authorization.
