# WASI acquisition preparation review

Status: SECURED for prepared acquisition guards at 8afc7f4; acquisition remains unauthorized.

## Current independent result — 2026-11-12

Independent gsd-security-auditor (gpt-6.1-sol/high, paired role mapping resolved
before each dispatch) returned SECURED at ASVS L1: three scoped threats closed,
zero open. This is a prepared guard review, not actual SDK notice inspection,
acquisition approval, executable target qualification or Phase 4 security closure.

| Boundary | Current evidence |
|---|---|
| Notice reconciliation before promotion/tools | Verified owned stage is retained until an archive-, inventory- and source-basis-bound engineering receipt exists. Unknown terms keep the stop; actual receipt is still pending. |
| SDK execution only after authority/provenance | Exact approval, retained pinned archive, saved manifest, installed tree and notice receipt validated before any SDK command; CMake validates before compiler selection. Pending/declined/wrong-provenance marker controls refuse without execution. |
| Confined internal aliases | Resolver follows intermediate symlinks before subsequent parent traversal; refuses escaping, missing and non-directory intermediates. Clean contained directory aliases and parent traversal pass. |
| Attributable preparation controls | Exact replay_status field, independent passing approval baseline then one-field license mutation, real notice-stop/resume transaction with one synthetic download, renamed unreferenced file and rewritten manifest refusal. |

The auditor independently exercised the directory-alias escape, missing and
non-directory intermediate paths and accepted safe aliases using tiny in-memory
standard-library fixtures. No new consequential delta issue was found.

### Retained verification and limits

- `guard-directory-alias-red.log`: the exact directory-alias/parent traversal
  was accepted by the old resolver. Regression test preserved in 76faac0.
- `guard-directory-alias-green.log`: final code at 8afc7f4 passes static links,
  clean archives/internal aliases, all attributed refusals, approval/license
  controls, and the real copied-installer synthetic stop/resume transaction.
  Reports `SELFTEST_RESULT=PASS` and `RUN-05=unverified replay_not_executed`.
- 11ae357 corrected resolution but its expanded safe-alias fixture initially
  made the separate rename control fail for a missing link target. 8afc7f4 uses
  an unreferenced header, preserving that control's intended provenance refusal.
  Only the final green log establishes the suite result.
- `guard-fix--approval-check.log`, `guard-fix--install-approved.log`,
  `guard-fix--validate-installed.log`, `guard-fix-cmake-pending.log`: current
  pending record refused before .tools, fake-curl marker or SDK execution.
- `guard-fix-preflight.log`: native tools/versions inspected, pending SDK
  refused without SDK execution. Python 3.14.4 is already installed; inspector
  requires >=3.8 and stdlib only. No new package or runtime dependency.
- `guard-final-rights.log`: clean, four exact historical dispositions retained.
  `guard-final-rights-controls.log`: 35 detector controls, zero misses.

Logs are local ignored evidence under `build/evidence/phase04-wasi-prep/`.
Actual SDK bytes, bundled notices and disk footprint remain uninspected. No SDK
acquisition, native full lane, WASI target, throughput or hosted CI run occurred.

## Historical initial review — OPEN_THREATS at 35a02d1

Independent gsd-security-auditor (gpt-6.1-sol/high) reviewed prepared commit
35a02d1 at ASVS level 1, blocking high findings. This is a scoped review of the
prepared acquisition boundary, not Phase4 security completion or SDK approval.
No SDK archive was acquired and no test/build/target was run by the auditor.

## Blocking findings

- T-04-09: the proposal promises bundled-notice reconciliation before accepting
  installation, but the installer checks only top-level LICENSE phrases and then
  promotes files, executes tools and reports PASS. Actual reconciliation must be
  enforced before promotion, tool execution or installation-success evidence.
  Source license review is not inspection of the unacquired archive.
- T-04-SC: preflight marks symlinked SDK tools rejected/missing, then still invokes
  an executable SDK clang. It must not execute rejected or unapproved bytes;
  approved installation provenance and accepted type/path checks must precede
  SDK tool execution. Missing/unapproved SDKs can be reported without execution.

## Concrete preparation defects

- The blanket link ban contradicts pinned upstream packaging: the SDK preserves
  compiler/binutils aliases on macOS, and wasm-ld is an lld alias. Safe internal
  link support must preserve the owned-root boundary; do not merely remove path
  protections. Actual archive layout is still uninspected.
- The replay plan checker rejects the literal replay_not_executed, now present
  in the honest proposal. The retained PASS predates the current input document;
  correct the status check and verify current code plus final proposal together.
- The license negative-control fixture inherits an already-wrong digest. Start
  from an independently passing synthetic approval baseline, then mutate only
  the license field so its rejection is attributable.

## Existing safeguards retained

The exact actual-owner approval check precedes downloader and .tools creation;
the live decision is pending. Pin, size, path and disk limits, digest-before-
extraction, owned staging/cleanup and no global PATH/package-manager/update
operations exist. Missing prerequisites fail visibly, and recipe output reports
RUN-05 unverified. T-04-10 is closed for that prepared prerequisite boundary;
T-04-09 and T-04-SC remain open pending fixes and focused independent re-review.

## Primary evidence

- [Pinned SDK toolchain recipe](https://raw.githubusercontent.com/WebAssembly/wasi-sdk/wasi-sdk-27/cmake/wasi-sdk-toolchain.cmake)
- [Pinned SDK distribution recipe](https://raw.githubusercontent.com/WebAssembly/wasi-sdk/wasi-sdk-27/cmake/wasi-sdk-dist.cmake)
- [Pinned archive merge recipe](https://raw.githubusercontent.com/WebAssembly/wasi-sdk/wasi-sdk-27/ci/merge-artifacts.sh)
- [Pinned LLVM linker aliases](https://raw.githubusercontent.com/llvm/llvm-project/87f0227cb60147a26a1eeb4fb06e3b505e9c7261/lld/tools/lld/CMakeLists.txt)
- [Official release metadata](https://api.github.com/repos/WebAssembly/wasi-sdk/releases/tags/wasi-sdk-27)
- Retained preparation logs: build/evidence/phase04-wasi-prep/.

## Next action

Executor fixes these prepared-code defects and runs focused synthetic controls,
then an independent auditor rechecks the changed boundary. Parent presents the
exact owner acquisition choice only after that review. No risk acceptance, real
download, installation, target execution or resource window is inferred here.
