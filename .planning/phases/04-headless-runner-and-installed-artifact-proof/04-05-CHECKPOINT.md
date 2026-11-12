# 04-05 checkpoint — completed, ready for plan 04-06

Updated 2026-11-12 after completing Phase 4 plan 05.

## Completed work

- The owner confirmed proceeding under the corrected pinned source-license
  basis. The verbatim follow-up reply, original acquisition reply, receipt and
  exact authority fields are in `docs/decisions/phase4-second-target.md`.
- The approved archive remains bound to wasi-sdk 27.0 arm64 macOS, 113,649,205
  bytes, SHA-256
  `055c3dc2766772c38e71a05d353e35c322c7b2c6458a36a26a836f9808a550f8`. Its
  notice inventory is empty and bound to the corrected basis
  `a2ba455d6cf27fd9b55a03d5a5dcc6f2b91d29a7ca0e548bc352fcdc4ebf2b10`.
- The SDK is installed only at `.tools/wasi-sdk-27.0`. Its installed allocated
  footprint is 525,709,312 bytes; the installer's measured peak check passed
  under the 2-GiB limit, though the exact transient peak was not retained.
- Installed tree validation, `--preflight`, `checks/wasm-replay.sh
  --plan-check`, the synthetic installer self-test, inventory lint and rights
  history all passed. The SDK compiler and WASI linker are 20.1.8; Wasmtime is
  50.0.1. No target build or replay has run.
- The installer resume path now revalidates and extracts an already-owned
  staged archive when its extract directory is absent. The test simulates that
  interrupted state and confirms one synthetic download only. The preflight
  invokes `bin/wasm-ld` through its verified alias so LLD selects the WASI
  driver and reports its version.

## Developer workflow recommendation

Keep project-local SDK provisioning and the ordinary CMake command canonical.
It avoids a Docker requirement and preserves the exact reviewed SDK identity.
The upstream wasi-sdk repository also offers a Docker image with CMake/Ninja,
but this review did not verify an immutable v27 image digest. Keep Docker as an
optional future wrapper if contributors or CI need a shared container image;
do not substitute a mutable latest tag. The recommendation and upstream links
are recorded in `docs/decisions/phase4-second-target.md`.

## Resume instructions

Continue `$gsd-autonomous --from 4` at `04-06-PLAN.md`. That plan contains the
separately scoped one-recording native/WASI semantic replay and its exact
preconditions. The SDK-install authorization did not itself authorize target
execution; no full required-lane, throughput or hosted-CI window is renewed.
All other Phase 4 stops remain in force.
