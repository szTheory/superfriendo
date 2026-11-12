---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "02"
subsystem: testing
tags: [installed-package, sha256, cmake, run-identity, s0]

# Dependency graph
requires:
  - phase: 04-headless-runner-and-installed-artifact-proof
    provides: moved xkq-run, S0 fixture, recording, expectation and profile from plan 04-01
provides:
  - Complete relocated package manifest and source identity record
  - Package-bound run completion evidence and explicit focused validator
affects: [04-03, package-install, replay-evidence]

# Actuals (#2632), measured from 84,126 diff characters / 4.
actuals:
  tokens: 21032
  tasks: 2
  commits: 6
commits: 6
plan_head_before: 11e256c433b0bd7f48215fc06d8fa2505d97f5ef
plan_head_after: 347b20baa69ad7a54db0b1ae21ea02b687b11134

# Tech tracking
tech-stack:
  added: []
  patterns:
    - Hash the complete actual installed inventory using stable relative paths and exclude only the manifest itself.
    - Revalidate package and workload bytes before publishing completion after raw files close.
    - Use explicit focused evidence paths rather than selecting unrelated latest lane results.

key-files:
  created: [cmake/package-manifest.cmake]
  modified:
    - CMakeLists.txt
    - consumer/replay.c
    - checks/package-manifest.sh
    - checks/identity-validate.sh
    - checks/runner-output.sh
    - scripts/lib/identity.sh
    - docs/identifiers.tsv
    - docs/runner.md

key-decisions:
  - "Keep package-manifest, package-bound run-manifest and source-tree unbound run-manifest formats distinct; no ABI, release, save-state or accuracy promise is added."
  - "Select the actual CMake export fragment from the active install configuration, including Release, rather than predicting unused multi-config fragments."
patterns-established:
  - "A consumer accepts package evidence only after comparing the full installed file inventory, every listed digest and source identity metadata."
  - "Package-bound raw-output hashes are calculated from closed staging files; the completion record is published last."
requirements-completed: [PKG-01, PKG-03, RUN-03]

coverage:
  - id: D1
    description: "A moved install contains exactly the expected library, header, runner, vectors, exports, profile, source metadata and complete SHA-256 inventory."
    requirement: PKG-01
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-package-postcommit /bin/bash checks/package-manifest.sh --selftest"
        status: pass
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-package-final-release XKQ_PACKAGE_TEST_CONFIG=Release /bin/bash checks/package-manifest.sh --selftest"
        status: pass
    human_judgment: false
  - id: D2
    description: "Package, run, source, fixture, input, profile and raw-output identities stay separate without inventing ABI or state stability."
    requirement: PKG-03
    verification:
      - kind: integration
        ref: "checks/package-manifest.sh --selftest: focused package-evidence validator and independent-destination run comparison"
        status: pass
    human_judgment: false
  - id: D3
    description: "An installed S0 run records semantic success and binds its moved package and exact workload bytes to closed raw outputs and separate replay digests."
    requirement: RUN-03
    verification:
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-package-postcommit /bin/bash checks/package-manifest.sh --selftest"
        status: pass
      - kind: integration
        ref: "CHECK_OUT=build/check/phase04-runner-task2-fixed /bin/bash checks/runner-output.sh --selftest"
        status: pass
    human_judgment: false

# Metrics
duration: 62min
completed: 2026-11-12
status: complete
---

# Phase 4 Plan 2: Package and Run Manifests Summary

**Relocated xkq packages now hash their full installed payload, and package-bound S0 records bind source, fixture, workload and raw output bytes.**

## Performance

- **Duration:** 62 minutes
- **Started:** 2026-11-12T07:20:33Z
- **Completed:** 2026-11-12T08:22:19Z
- **Tasks:** 2
- **Files modified:** 10 implementation and evidence files

## Accomplishments

- Installed packages carry a stable `xkq-package-manifest-v1` inventory of all actual installed files, plus host-path-free source, tree, build, compiler, target, flags, profile and fixture identity. Package generation stages metadata and publishes the manifest last.
- `xkq-run --package-manifest` verifies the complete moved package before replay and rechecks package and input bytes before completion. The completion record binds package, source, fixture ledger, content, recording, expectation, profile and G4 record identities, plus exact closed raw-output lengths and hashes.
- The focused identity validator uses explicit package/run/workload/output paths. The source-tree consumer keeps a separate `xkq-unbound-run-manifest-v1` format. Both formats keep the existing three replay digests separate from artifact identity.
- Package checks proved moved-prefix stability in both default and Release configurations. Applied controls rejected changed runner/library, missing header, extra payload, escape, duplicate, reordered entries, stale inputs, changed or missing raw output, and package payload tampering before replay. Failed semantic assertions published no run manifest.
- The updated runner-output selftest passed output failure, interruption, overwrite, concurrency, repeatability and missing-manifest controls while comparing the distinct package-bound and unbound formats correctly.

## Task Commits

1. **Task 1: Install and validate a complete package** — RED `adc6875`, GREEN `321e198`.
2. **Task 2: Bind completed run evidence to package bytes** — RED `3d3b72e`, GREEN `13914f2`.
3. **Config correction:** `8abddd5` selects the export fragment from the active install configuration.
4. **Integration-test correction:** `347b20b` compares streams and replay digests across the intentionally distinct run-manifest formats.

Plan bookkeeping is committed separately after the summary self-check.

## Files Created/Modified

- `cmake/package-manifest.cmake` — generates host-path-free source identity and the sorted complete installed payload manifest.
- `CMakeLists.txt` — installs vectors/profile/G4/source metadata, serializes same-prefix install, and stages completion-last manifest publication.
- `consumer/replay.c` — validates the moved package, binds exact inputs and source identity, rehashes closed outputs, and keeps unbound output under a distinct format.
- `checks/package-manifest.sh`, `checks/identity-validate.sh`, `checks/runner-output.sh` — exercise moved-package and package-bound identity controls with explicit focused evidence.
- `scripts/lib/identity.sh` — writes focused package/run identity and validates every package, workload and raw-output byte binding.
- `docs/identifiers.tsv`, `docs/runner.md` — distinguish manifest formats and document package-bound runner use.
- `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-SOURCE-AUDIT.md` — inventories the focused identity mode and unbound record format.
- `.planning/phases/04-headless-runner-and-installed-artifact-proof/04-VALIDATION.md` — records current task-scoped evidence.

## Decisions Made

- Package format, package-bound run format, source-tree unbound run format, behavior identity, profile and content identity remain separate. No API/ABI, save/state compatibility or release version is declared.
- The final CMake install script derives the actual export fragment using `CMAKE_INSTALL_CONFIG_NAME`; this accounts for the selected install configuration without adding unused fragments to the manifest.
- Existing source-tree output remains available only under its explicitly unbound manifest marker; installed-runner evidence carries the package manifest hash.

## TDD Gate Compliance

- **Task 1 RED:** `adc6875` added the package selftest before implementation. The checker installed and moved the actual product, ran the S0 fixture and failed at the planned missing package manifest behavior. `321e198` generated the complete package manifest and passed the moved-payload controls.
- **Task 2 RED:** `3d3b72e` added the completion-record assertion first. The real moved runner completed the S0 replay, then the checker failed because the real `run.manifest` lacked `package_manifest_sha256`. `13914f2` added the package-bound run fields and validator.
- The final `runner-output.sh --selftest` exposed a checker assumption that package-bound and unbound manifest files should be byte-identical. `347b20b` changed the test to compare raw streams and replay digests and separately assert both schemas; the focused selftest passed.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Select the installed CMake export for the active configuration**
- **Found during:** Task 1 Release validation.
- **Issue:** A fixed `noconfig` export assumption rejected a valid Release install; configure-time multi-config enumeration could also predict unselected fragments.
- **Fix:** Derive the selected export fragment in the final install script from `CMAKE_INSTALL_CONFIG_NAME` and include that actual file in the inventory.
- **Files modified:** `CMakeLists.txt`, `cmake/package-manifest.cmake`.
- **Verification:** Default/no-config and Release package selftests passed with moved payload and all seven package controls.
- **Committed in:** `8abddd5`.

**2. [Rule 1 - Bug] Compare separate run-manifest schemas in runner-output selftest**
- **Found during:** Post-commit Task 2 integration validation.
- **Issue:** The zero-length source-consumer probe compared its intentionally unbound manifest byte-for-byte to the installed package-bound manifest.
- **Fix:** Compare all four raw stream files and the three replay digests, while requiring the distinct package-bound and unbound schema markers.
- **Files modified:** `checks/runner-output.sh`.
- **Verification:** `CHECK_OUT=build/check/phase04-runner-task2-fixed /bin/bash checks/runner-output.sh --selftest` passed.
- **Committed in:** `347b20b`.

**Total deviations:** 2 auto-fixed bugs. Both were direct package-configuration or test-integration issues; no scope was added.

## Issues Encountered

- The initial package verifier’s config-fragment suffix predicate used an incorrect suffix length; the default moved-package check isolated it, and the corrected predicate passed both configurations.
- The first package-bound completion attempt revalidated the profile path where the installed runner path was required. It failed before publishing a completion record; the call was corrected and all subsequent package-bound runs passed.
- `checks/check-rights.sh --control` emits the single intended `x.bin rights.rom-header` finding and exits 1 because it deliberately exercises the refusal. `--history` passed clean with four exact historical dispositions.

## User Setup Required

None.

## Next Phase Readiness

Plan 04-03 can consume the moved package, package-bound run manifest and focused identity validator. This plan does not close Phase 4: the missing WASI build tool/acquisition gate, G5 hosting decision, RUN-04 audio interpretation, hosted checks and later authorized performance/full-lane windows remain unchanged. S0 remains silent-count/model-not-qualified; these hashes do not establish audio waveform or hardware accuracy.

## Self-Check: PASSED

The summary file exists; all six plan commits are ancestors of `HEAD`; the persisted plan ledger base is `11e256c433b0bd7f48215fc06d8fa2505d97f5ef`; and its measured range contains six commits through `347b20baa69ad7a54db0b1ae21ea02b687b11134`.

---
*Phase: 04-headless-runner-and-installed-artifact-proof*
*Completed: 2026-11-12*
