# Phase 4 hosted CI review

**Status:** no hosted run exists to review. FND-05 and FND-06 remain open.

## Local policy evidence

`/bin/bash checks/ci-workflow.sh --selftest` passes its synthetic workflow,
authority and evidence controls. The approved workflow file remains at the
G5-bound SHA-256 `d6d3c5c572614aaa33734515588a30386eb593a0d725ef2e7294ee1aa2234609`.
The canonical command named by that workflow is
`/bin/bash scripts/check.sh --lane required --require-clean`.

The authority record still has `source_commit=pending`, so
`/bin/bash checks/ci-workflow.sh --authority-check` fails closed with
`ci.authority.source-commit-unbound`. No source upload, repository creation,
Actions enablement, dispatch or hosted resource use occurred. The connected
GitHub API returned 404 for `szTheory/xkq`; the available connector has no
repository-create or full-history-push operation. G5 scope is approved, but
those operations cannot be completed through the available connector.

## Critical path and limitations

There is no hosted CI critical path to measure and no low-cost duplicate setup
to assess. The only measured path is the separate local required lane recorded
in [`04-RUNTIME.md`](04-RUNTIME.md): it took 555.93 seconds, passed 26/42 rows,
timed out `check-rights` at its 120-second limit, and exceeded the 240-second
loaded aggregate target by 315.93 seconds. That local failure cannot satisfy
FND-05 or FND-06.

The planned hosted job is one `macos-15` job, capped at 20 minutes, invoking the
canonical command once. Its listed compute ceiling is $1.24 per run; enabled
push, pull-request and manual triggers can recur without a monthly cap. Keep
Actions disabled until the separate hosted runtime window is approved. The
LLVM and Wasmtime notice review remains required before any hosted installation.

## Required next evidence

The project owner must make the approved private target available through a
connector that supports repository creation and full-history push, or choose a
different authorized route. Before a hosted run, bind the final reviewed source
commit/tree and payload, repeat the attributable rights-history scan, reconcile
the pinned tool notice inventories, and obtain a distinct exact one-run hosted
window. After that one run, record its actual critical path and any measured
low-risk savings while retaining every distinct check and control. No such run
is authorized or scheduled by this review.
